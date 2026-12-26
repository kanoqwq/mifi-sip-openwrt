package pro

import (
	"context"
	"net"
	"path/filepath"
	"testing"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/config"
	"github.com/kanoqwq/e5-sip-gateway/internal/gateway"
	"github.com/kanoqwq/e5-sip-gateway/internal/mailbox"
	"github.com/kanoqwq/e5-sip-gateway/internal/media"
)

func TestCallNumberFormatMatchingIsNotSuffixMatching(t *testing.T) {
	for _, v := range []struct {
		a, b  string
		equal bool
	}{
		{"13800138000", "+8613800138000", true},
		{"008613800138000", "13800138000", true},
		{"+12125550123", "0012125550123", true},
		{"13800138000", "+8613800138001", false},
		{"13800138000", "+113800138000", false},
		{"10086", "+8610086", false},
		{"38000", "13800138000", false},
		{"12000138000", "+8612000138000", false},
	} {
		if got := sameCallNumber(v.a, v.b); got != v.equal {
			t.Fatalf("number presentation equivalence = %v, want %v", got, v.equal)
		}
	}
}

type voicemailPCM struct{ *media.RTPSession }

func (*voicemailPCM) Start(context.Context) error { return nil }

type voicemailMedia struct{ stream *voicemailPCM }

func (voicemailMedia) Ready() error          { return nil }
func (voicemailMedia) RecordingReady() error { return nil }
func (p voicemailMedia) Reserve(context.Context, int, net.IP) (media.Stream, error) {
	return p.stream, nil
}
func (p voicemailMedia) ReservePCM(context.Context, int) (media.PCMStream, error) {
	return p.stream, nil
}

// Exercise the real Pro owner adapter -> gateway -> automatic answer -> prompt
// -> recording chain. A direct PCM unit fixture missed the call-ID replacement.
func TestVoicemailSurvivesCallerNumberPresentationChange(t *testing.T) {
	m := &modemFixture{failSIM: -1, answerNumber: "+8613800138000"}
	m.calls[1] = []Call{{Index: 1, SIM: 1, Number: "13800138000", Direction: "incoming", State: "ringing-in"}}
	b := fixtureBackend(t, m)
	cfg := config.Default()
	cfg.Enabled = true
	g, err := gateway.New(cfg)
	if err != nil {
		t.Fatal(err)
	}
	stream := &voicemailPCM{media.NewPCMSession()}
	g.Calls = b
	g.Media = voicemailMedia{stream}
	store := &mailbox.Store{Root: filepath.Join(t.TempDir(), "mailbox")}
	if err = store.Init(); err != nil {
		t.Fatal(err)
	}
	settings := mailbox.Defaults()
	settings.Slots[1] = mailbox.SlotSettings{Enabled: true, Delay: 1, RingBudget: 10, MaxSeconds: 5}
	if err = store.SaveSettings(settings); err != nil {
		t.Fatal(err)
	}
	ctx, cancel := context.WithCancel(context.Background())
	defer func() {
		cancel()
		g.Close()
		drain, stop := context.WithTimeout(context.Background(), time.Second)
		defer stop()
		if err := g.Wait(drain); err != nil {
			t.Error(err)
		}
	}()
	go mailbox.NewController(g, store).Run(ctx)
	if err = b.Refresh(ctx); err != nil {
		t.Fatal(err)
	}
	snapshot, _ := b.Snapshot()
	originalID := snapshot.Calls[0].ID
	go func() {
		for {
			select {
			case <-ctx.Done():
				return
			case <-b.Changes():
				if s, e := b.Snapshot(); e == nil {
					g.ObserveCalls(s)
				}
			}
		}
	}()
	deadline := time.Now().Add(3 * time.Second)
	for time.Now().Before(deadline) {
		if c := g.LocalSnapshot().Call; c != nil && c.Active {
			break
		}
		time.Sleep(5 * time.Millisecond)
	}
	call := g.LocalSnapshot().Call
	if call == nil || !call.Active || call.NativeID != originalID {
		t.Fatal("same call was replaced while answering; voicemail lost its bridge")
	}
	b.mu.Lock()
	owned := b.owned
	b.mu.Unlock()
	if owned != originalID {
		t.Fatal("format change released the owned call")
	}
	for i := 0; i < 75; i++ {
		down := make([]int16, 160)
		for j := range down {
			down[j] = 321
		}
		select {
		case stream.ToClient <- down:
		case <-time.After(time.Second):
			t.Fatal("capture stopped")
		}
		select {
		case out := <-stream.FromClient:
			if len(out) != 160 {
				t.Fatal("partial audio")
			}
		case <-time.After(time.Second):
			t.Fatal("prompt or recording stopped after number format changed")
		}
	}
	if err = g.LocalHangup(call.Owner, call.ID); err != nil {
		t.Fatal(err)
	}
	deadline = time.Now().Add(time.Second)
	for time.Now().Before(deadline) {
		rows, e := store.List()
		if e != nil {
			t.Fatal(e)
		}
		if len(rows) == 1 && rows[0].State != "recording" {
			if rows[0].State != "saved" || rows[0].Seconds != 1.5 {
				t.Fatal("zero-second/truncated message after automatic answer", rows[0].State, rows[0].Seconds)
			}
			return
		}
		time.Sleep(5 * time.Millisecond)
	}
	t.Fatal("voicemail did not finish")
}
