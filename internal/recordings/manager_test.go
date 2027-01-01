package recordings

import (
	"context"
	"encoding/binary"
	"github.com/kanoqwq/e5-sip-gateway/internal/config"
	"github.com/kanoqwq/e5-sip-gateway/internal/e5"
	"github.com/kanoqwq/e5-sip-gateway/internal/gateway"
	"github.com/kanoqwq/e5-sip-gateway/internal/mailbox"
	"github.com/kanoqwq/e5-sip-gateway/internal/media"
	"net"
	"path/filepath"
	"sync/atomic"
	"testing"
	"time"
)

type owner struct{ dialed atomic.Bool }

func (o *owner) Snapshot() (e5.Snapshot, error) { return e5.Snapshot{ObserverReady: true}, nil }
func (o *owner) Dial(context.Context, string, int) (string, error) {
	o.dialed.Store(true)
	return "native42", nil
}
func (o *owner) Action(context.Context, string, string) error { return nil }
func (o *owner) DTMF(context.Context, string, string) error   { return nil }

type pcm struct {
	*media.RTPSession
	captureRate int
}

func (p *pcm) CaptureRate() int { return p.captureRate }

func (p *pcm) Start(context.Context) error { return nil }

type provider struct{ p *pcm }

func (p provider) Ready() error                                               { return nil }
func (p provider) RecordingReady() error                                      { return nil }
func (p provider) Reserve(context.Context, int, net.IP) (media.Stream, error) { return p.p, nil }
func (p provider) ReservePCM(context.Context, int) (media.PCMStream, error)   { return p.p, nil }

type peer struct{}

func (*peer) Ready() error                                  { return nil }
func (*peer) Attach(context.Context, media.PCMStream) error { return nil }
func (*peer) Close()                                        {}
func wait(t *testing.T, f func() bool) {
	t.Helper()
	until := time.Now().Add(3 * time.Second)
	for !f() {
		if time.Now().After(until) {
			t.Fatal("condition timed out")
		}
		time.Sleep(time.Millisecond)
	}
}
func setup(t *testing.T, captureRates ...int) (*Manager, string, context.CancelFunc) {
	c := config.Default()
	c.Enabled = true
	g, e := gateway.New(c)
	if e != nil {
		t.Fatal(e)
	}
	o := &owner{}
	g.Calls = o
	p := &pcm{RTPSession: media.NewPCMSession()}
	if len(captureRates) > 0 {
		p.captureRate = captureRates[0]
	}
	g.Media = provider{p}
	id, e := g.LocalDial("browser", 1, "12345", &peer{})
	if e != nil {
		t.Fatal(e)
	}
	// The fake owner's flag is set before Dial returns. Wait until the
	// gateway has committed its returned native ID before injecting the next
	// active-call snapshot, rather than racing that asynchronous transition.
	wait(t, func() bool {
		call := g.LocalSnapshot().Call
		return o.dialed.Load() && call != nil && call.NativeID == "native42"
	})
	slot := 1
	g.ObserveCalls(e5.Snapshot{ObserverReady: true, AudioActive: true, Calls: []e5.Call{{ID: "native42", Number: "12345", State: "active", Card: &slot}}})
	wait(t, func() bool { c := g.LocalSnapshot().Call; return c != nil && c.Active })
	store := &mailbox.Store{Root: filepath.Join(t.TempDir(), "recordings"), RecordingLimit: 3600}
	if e = store.Init(); e != nil {
		t.Fatal(e)
	}
	m := &Manager{Store: store, Gateway: g}
	ctx, cancel := context.WithCancel(context.Background())
	go m.Run(ctx)
	t.Cleanup(func() { cancel(); m.Close(); g.Close() })
	return m, id, cancel
}
func TestDuplexRecordingOwnershipPlaybackAndCallSurvivesStop(t *testing.T) {
	m, id, _ := setup(t)
	if _, e := m.Start(id, "other-browser"); e == nil {
		t.Fatal("foreign call recorded")
	}
	rid, e := m.Start(id, "browser")
	if e != nil {
		t.Fatal(e)
	}
	if e = m.Store.Delete(rid); e == nil {
		t.Fatal("deleted active recording")
	}
	m.Tap(0, false, []int16{10000}, mailbox.SampleRate)
	m.Tap(1, true, []int16{2000, 4000}, mailbox.SampleRate)
	m.Tap(1, false, []int16{1000, -2000}, mailbox.SampleRate)
	if e = m.Stop(id, "other-browser"); e == nil {
		t.Fatal("foreign recording stopped")
	}
	if e = m.Stop(id, "browser"); e != nil {
		t.Fatal(e)
	}
	if !m.Gateway.LocalSnapshot().Call.Active {
		t.Fatal("stopping recording ended the call")
	}
	data, total, e := m.Store.AudioChunk(rid, 0)
	if e != nil || total != 48 {
		t.Fatal(total, e)
	}
	if int16(binary.LittleEndian.Uint16(data[44:])) != 1500 || int16(binary.LittleEndian.Uint16(data[46:])) != 1000 {
		t.Fatal("duplex mix or wrong-slot isolation failed")
	}
	if e = m.Store.Edit(rid, "Call title", "notes", true); e != nil {
		t.Fatal(e)
	}
	rows, e := m.Store.List()
	if e != nil || len(rows) != 1 || rows[0].Title != "Call title" || rows[0].Number != "12345" || rows[0].Slot != 1 {
		t.Fatal(rows, e)
	}
	if e = m.Store.Delete(rid); e != nil {
		t.Fatal(e)
	}
}
func TestCallEndFinalizesAndAudioTapNeverWaitsForManagement(t *testing.T) {
	m, id, _ := setup(t)
	_, e := m.Start(id, "browser")
	if e != nil {
		t.Fatal(e)
	}
	m.mu.Lock()
	done := make(chan struct{})
	go func() {
		m.Tap(1, true, []int16{50}, mailbox.SampleRate)
		m.Tap(1, false, []int16{100}, mailbox.SampleRate)
		close(done)
	}()
	select {
	case <-done:
	case <-time.After(time.Second):
		m.mu.Unlock()
		t.Fatal("management blocked the audio callback")
	}
	m.mu.Unlock()
	m.Gateway.ObserveCalls(e5.Snapshot{ObserverReady: true})
	wait(t, func() bool { return !m.Status().Busy })
	rows, e := m.Store.List()
	if e != nil || len(rows) != 1 || rows[0].State != "saved" {
		t.Fatal(rows, e)
	}
}

func TestDuplexRecordingUsesWidebandCaptureRate(t *testing.T) {
	m, id, _ := setup(t, mailbox.WidebandSampleRate)
	rid, err := m.Start(id, "browser")
	if err != nil {
		t.Fatal(err)
	}
	m.Tap(1, true, make([]int16, 320), mailbox.WidebandSampleRate)
	m.Tap(1, false, make([]int16, 320), mailbox.WidebandSampleRate)
	if err := m.Stop(id, "browser"); err != nil {
		t.Fatal(err)
	}
	audio, size, err := m.Store.AudioChunk(rid, 0)
	if err != nil || size != 684 || binary.LittleEndian.Uint32(audio[24:28]) != mailbox.WidebandSampleRate {
		t.Fatal("wideband call was not saved at 16 kHz", err, size)
	}
}
