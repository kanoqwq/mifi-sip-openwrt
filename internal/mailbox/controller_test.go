package mailbox

import (
	"context"
	"encoding/binary"
	"net"
	"os"
	"sync"
	"testing"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/config"
	"github.com/kanoqwq/e5-sip-gateway/internal/e5"
	"github.com/kanoqwq/e5-sip-gateway/internal/gateway"
	"github.com/kanoqwq/e5-sip-gateway/internal/media"
)

func TestVoicemailPadsPromptAndCapturesDownlinkDuringGreeting(t *testing.T) {
	store := testStore(t)
	// Same non-frame-aligned length as the failing six-second prompt. The fake
	// capture supplies the hardware clock, so the test needs no real-time sleep.
	prompt := make([]int16, 49111)
	rec, err := store.BeginAt(1, "12345", 5, SampleRate, int64(len(prompt)+SampleRate)*2)
	if err != nil {
		t.Fatal(err)
	}
	for i := range prompt {
		prompt[i] = int16(i%1000 + 1)
	}
	peer := &recordPeer{rec: rec, greeting: prompt, greetingMixPercent: 5, maxSeconds: 5}
	stream := &testPCM{media.NewPCMSession()}
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()
	if err = peer.Attach(ctx, stream); err != nil {
		t.Fatal(err)
	}
	t.Cleanup(peer.Close)
	select {
	case <-stream.FromClient:
		t.Fatal("prompt must be paced by capture, not an idle ticker")
	case <-time.After(30 * time.Millisecond):
	}
	position := 0
	for position < len(prompt) {
		stream.ToClient <- make([]int16, 160)
		select {
		case frame := <-stream.FromClient:
			if len(frame) != 160 {
				t.Fatal("partial frame would stall voice-play", len(frame))
			}
			for _, sample := range frame {
				want := int16(0)
				if position < len(prompt) {
					want = prompt[position]
				}
				if sample != want {
					t.Fatal("prompt truncated, reordered or unpadded", position)
				}
				position++
			}
		case <-time.After(time.Second):
			t.Fatal("prompt stopped early")
		}
	}
	for i := 0; i < 120; i++ {
		down := make([]int16, 160)
		for j := range down {
			down[j] = 2345
		}
		stream.ToClient <- down
		select {
		case silence := <-stream.FromClient:
			if len(silence) != 160 {
				t.Fatal("recording stopped the playback stream")
			}
			for _, v := range silence {
				if v != 0 {
					t.Fatal("caller audio looped back to uplink")
				}
			}
		case <-time.After(time.Second):
			t.Fatal("playback starved during recording")
		}
	}
	peer.Close()
	rows, err := store.List()
	wantSamples := ((len(prompt)+159)/160)*160 + 120*160
	if err != nil || len(rows) != 1 || rows[0].State != "saved" || rows[0].Seconds != float64(wantSamples)/SampleRate {
		t.Fatal("overlap capture was truncated or prompt uplink was mixed into message", rows, err)
	}
	raw, err := os.ReadFile(store.audio(rec.ID))
	if err != nil {
		t.Fatal(err)
	}
	for i := 44; i+1 < len(raw); i += 2 {
		sample := int16(binary.LittleEndian.Uint16(raw[i:]))
		index := (i - 44) / 2
		promptFrameBytes := ((len(prompt) + 159) / 160) * 160 * 2
		if index < len(prompt) {
			want := int16(int32(prompt[index]) * 5 / 100)
			if sample != want {
				t.Fatal("prompt should be mixed into the recording at reduced level", index, sample, want)
			}
		} else if i < 44+promptFrameBytes {
			if sample != 0 {
				t.Fatal("unexpected sample in final padded prompt frame")
			}
		} else if sample != 2345 {
			t.Fatal("post-prompt downlink missing from message")
		}
	}
}

func TestGreetingDelayUsesAudioClockWithoutRecordingWaitingOrLosingPrompt(t *testing.T) {
	for _, ms := range []int{0, 1, 499, 500, 10000} {
		t.Run((time.Duration(ms) * time.Millisecond).String(), func(t *testing.T) {
			store := testStore(t)
			c := NewController(&gateway.Server{Media: recordingProvider{}}, store)
			settings := Defaults().Slots[1]
			settings.GreetingDelayMS = ms
			peer, err := c.prepare(1, "fixture", settings)
			if err != nil {
				t.Fatal(err)
			}
			peer.greeting = make([]int16, 321)
			for i := range peer.greeting {
				peer.greeting[i] = int16(i + 1)
			}
			stream := &testPCM{media.NewPCMSession()}
			ctx, cancel := context.WithCancel(context.Background())
			defer cancel()
			if err = peer.Attach(ctx, stream); err != nil {
				t.Fatal(err)
			}
			t.Cleanup(peer.Close)
			silence := ms * SampleRate / 1000
			end := ((silence + len(peer.greeting) + 159) / 160) * 160
			for position := 0; position < end; position += 160 {
				down := make([]int16, 160)
				for i := range down {
					down[i] = -2222
				}
				stream.ToClient <- down
				select {
				case out := <-stream.FromClient:
					if len(out) != 160 {
						t.Fatal("partial audio frame")
					}
					for i, sample := range out {
						index := position + i - silence
						want := int16(0)
						if index >= 0 && index < len(peer.greeting) {
							want = peer.greeting[index]
						}
						if sample != want {
							t.Fatal("delay/prompt discontinuity", ms, position+i, sample, want)
						}
					}
				case <-time.After(time.Second):
					t.Fatal("waiting starved duplex PCM")
				}
			}
			down := make([]int16, 160)
			for i := range down {
				down[i] = 1234
			}
			stream.ToClient <- down
			select {
			case <-stream.FromClient:
			case <-time.After(time.Second):
				t.Fatal("recording did not start after prompt")
			}
			peer.Close()
			rows, err := store.List()
			wantSamples := end - silence + 160
			if err != nil || len(rows) != 1 || rows[0].Seconds != float64(wantSamples)/SampleRate || rows[0].State != "saved" {
				t.Fatal("greeting-period downlink was not recorded, or waiting audio was included", rows, err)
			}
			data, err := os.ReadFile(store.audio(peer.rec.ID))
			if err != nil {
				t.Fatal(err)
			}
			for i := 44; i < len(data); i += 2 {
				absoluteSample := silence + (i-44)/2
				want := int16(-2222)
				if absoluteSample < silence+len(peer.greeting) {
					want = int16(int32(want) + int32(peer.greeting[absoluteSample-silence])*5/100)
				} else if absoluteSample >= end {
					want = 1234
				}
				if got := int16(binary.LittleEndian.Uint16(data[i:])); got != want {
					t.Fatal("wrong captured downlink sample", ms, absoluteSample, got, want)
				}
			}
		})
	}
}

func TestHangupDuringGreetingDelayStopsImmediately(t *testing.T) {
	store := testStore(t)
	c := NewController(&gateway.Server{Media: recordingProvider{}}, store)
	settings := Defaults().Slots[0]
	settings.GreetingDelayMS = 10000
	peer, err := c.prepare(0, "fixture", settings)
	if err != nil {
		t.Fatal(err)
	}
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()
	stream := &testPCM{media.NewPCMSession()}
	if err = peer.Attach(ctx, stream); err != nil {
		t.Fatal(err)
	}
	stream.ToClient <- make([]int16, 160)
	select {
	case <-stream.FromClient:
	case <-time.After(time.Second):
		t.Fatal("no silent frame")
	}
	done := make(chan struct{})
	go func() { peer.Close(); close(done) }()
	select {
	case <-done:
	case <-time.After(time.Second):
		t.Fatal("hangup waited for the ten-second greeting delay")
	}
}

type fakeOwner struct {
	mu       sync.Mutex
	snapshot e5.Snapshot
	accepted int
}

func (o *fakeOwner) Snapshot() (e5.Snapshot, error) {
	o.mu.Lock()
	defer o.mu.Unlock()
	s := o.snapshot
	s.Calls = append([]e5.Call{}, s.Calls...)
	return s, nil
}
func (o *fakeOwner) Dial(context.Context, string, int) (string, error) {
	panic("voicemail must never dial")
}
func (o *fakeOwner) Action(_ context.Context, _ string, action string) error {
	o.mu.Lock()
	defer o.mu.Unlock()
	if action == "accept" {
		o.accepted++
	}
	return nil
}
func (*fakeOwner) DTMF(context.Context, string, string) error { return nil }

type testPCM struct{ *media.RTPSession }

func (*testPCM) Start(context.Context) error { return nil }

type recordingProvider struct{ stream *testPCM }

func (p recordingProvider) Ready() error          { return nil }
func (p recordingProvider) RecordingReady() error { return nil }
func (p recordingProvider) Reserve(context.Context, int, net.IP) (media.Stream, error) {
	return p.stream, nil
}
func (p recordingProvider) ReservePCM(context.Context, int) (media.PCMStream, error) {
	return p.stream, nil
}
func controlFixture(t *testing.T) (*Store, *gateway.Server, *fakeOwner, *testPCM, *Controller, context.CancelFunc) {
	t.Helper()
	store := testStore(t)
	cfg := config.Default()
	cfg.Enabled = true
	g, err := gateway.New(cfg)
	if err != nil {
		t.Fatal(err)
	}
	owner := &fakeOwner{}
	stream := &testPCM{media.NewPCMSession()}
	g.Calls = owner
	g.Media = recordingProvider{stream}
	c := NewController(g, store)
	ctx, cancel := context.WithCancel(context.Background())
	go c.Run(ctx)
	t.Cleanup(func() { cancel(); g.Close() })
	return store, g, owner, stream, c, cancel
}
func TestVoicemailReceivesOnlyAfterRealRingAndRecordsOnlyDownlink(t *testing.T) {
	store, g, owner, stream, controller, _ := controlFixture(t)
	settings := Defaults()
	settings.Slots[1] = SlotSettings{Enabled: true, Delay: 1, RingBudget: 10, MaxSeconds: 5, GreetingMixPercent: 5}
	if err := store.SaveSettings(settings); err != nil {
		t.Fatal(err)
	}
	controller.Changed()
	slot := 1
	snapshot := e5.Snapshot{ObserverReady: true, Calls: []e5.Call{{ID: "unique-incoming", Direction: "incoming", State: "ringing-in", Card: &slot, Number: "12345"}}}
	owner.mu.Lock()
	owner.snapshot = snapshot
	owner.mu.Unlock()
	start := time.Now()
	g.ObserveCalls(snapshot)
	// Repeated snapshots do not move the original one-shot answer deadline.
	for i := 0; i < 8; i++ {
		time.Sleep(40 * time.Millisecond)
		g.ObserveCalls(snapshot)
	}
	deadline := start.Add(2 * time.Second)
	for time.Now().Before(deadline) {
		owner.mu.Lock()
		n := owner.accepted
		owner.mu.Unlock()
		if n == 1 {
			break
		}
		time.Sleep(5 * time.Millisecond)
	}
	owner.mu.Lock()
	if owner.accepted != 1 {
		t.Fatal("no answer or duplicate answer", owner.accepted)
	}
	snapshot.Calls[0].State = "active"
	snapshot.AudioActive = true
	owner.snapshot = snapshot
	owner.mu.Unlock()
	g.ObserveCalls(snapshot)
	// The default half-second prompt is clocked while distinct downlink speech
	// is captured; a later frame proves recording continues after the prompt.
	for i := 0; i < len(DefaultGreeting())/2/160; i++ {
		down := make([]int16, 160)
		for j := range down {
			down[j] = -2222
		}
		stream.ToClient <- down
		select {
		case first := <-stream.FromClient:
			if len(first) != 160 {
				t.Fatal("bad prompt PCM frame")
			}
		case <-time.After(time.Second):
			t.Fatal("greeting did not play")
		}
	}
	postPrompt := make([]int16, 160)
	for i := range postPrompt {
		postPrompt[i] = 1234
	}
	stream.ToClient <- postPrompt
	select {
	case <-stream.FromClient:
	case <-time.After(time.Second):
		t.Fatal("duplex PCM stopped after greeting")
	}
	snapshot.Calls = nil
	owner.mu.Lock()
	owner.snapshot = snapshot
	owner.mu.Unlock()
	g.ObserveCalls(snapshot)
	deadline = time.Now().Add(time.Second)
	var rows []Entry
	for time.Now().Before(deadline) {
		rows, _ = store.List()
		if len(rows) == 1 && rows[0].State != "recording" {
			break
		}
		time.Sleep(5 * time.Millisecond)
	}
	if len(rows) != 1 || rows[0].Slot != 1 || rows[0].State != "saved" || rows[0].Seconds != 0.52 {
		t.Fatal("greeting-period caller audio was not captured or wrong slot", rows)
	}
	audio, err := os.ReadFile(store.audio(rows[0].ID))
	if err != nil {
		t.Fatal(err)
	}
	greeting, _, err := store.Greeting(1)
	if err != nil {
		t.Fatal(err)
	}
	for i := 44; i < len(audio); i += 2 {
		index := (i - 44) / 2
		want := int16(1234)
		if index < len(greeting)/2 {
			promptSample := int16(binary.LittleEndian.Uint16(greeting[index*2:]))
			want = int16(int32(-2222) + int32(promptSample)*5/100)
		} else {
			want = 1234
		}
		if got := int16(binary.LittleEndian.Uint16(audio[i:])); got != want {
			t.Fatal("reduced-level prompt mix or caller downlink is wrong", i, got, want)
		}
	}
}
func TestEndedOrUnobservedCallsCannotBeAnsweredByOldTimer(t *testing.T) {
	store, g, owner, _, controller, _ := controlFixture(t)
	cfg := Defaults()
	cfg.Slots[0] = SlotSettings{Enabled: true, Delay: 1, RingBudget: 10, MaxSeconds: 5, GreetingMixPercent: 5}
	if err := store.SaveSettings(cfg); err != nil {
		t.Fatal(err)
	}
	controller.Changed()
	slot := 0
	ring := e5.Snapshot{ObserverReady: true, Calls: []e5.Call{{ID: "old-id", Direction: "incoming", State: "ringing-in", Card: &slot}}}
	owner.mu.Lock()
	owner.snapshot = ring
	owner.mu.Unlock()
	g.ObserveCalls(ring)
	time.Sleep(50 * time.Millisecond)
	g.ObserveCalls(e5.Snapshot{ObserverReady: false})
	time.Sleep(1100 * time.Millisecond)
	owner.mu.Lock()
	defer owner.mu.Unlock()
	if owner.accepted != 0 {
		t.Fatal("old timer answered", owner.accepted)
	}
	rows, err := store.List()
	if err != nil || len(rows) != 0 {
		t.Fatal(rows, err)
	}
}

type ratedVoicemailPCM struct {
	*testPCM
	actual int
}

func (p *ratedVoicemailPCM) CaptureRate() int { return p.actual }

func TestVoicemailRecordsNativeRateAndPreservesGreetingTiming(t *testing.T) {
	for _, tc := range []struct {
		name                         string
		prefer                       bool
		actual, streamRate, waveRate int
	}{
		{"default", false, 8000, 8000, 8000},
		{"wideband", true, 16000, 16000, 16000},
		{"device fallback", true, 8000, 16000, 8000},
	} {
		t.Run(tc.name, func(t *testing.T) {
			store := testStore(t)
			cfg := config.Default()
			cfg.PreferWideband = tc.prefer
			c := NewController(&gateway.Server{Config: cfg, Media: recordingProvider{}}, store)
			settings := Defaults().Slots[0]
			settings.GreetingDelayMS = 20
			peer, err := c.prepare(0, "fixture", settings)
			if err != nil {
				t.Fatal(err)
			}
			t.Cleanup(peer.Close)
			stream := &ratedVoicemailPCM{&testPCM{media.NewPCMSession()}, tc.actual}
			stream.SetWideband(peer.Wideband())
			if stream.SampleRate() != tc.streamRate {
				t.Fatal("incorrect voicemail PCM request", stream.SampleRate())
			}
			if err := peer.Attach(context.Background(), stream); err != nil {
				t.Fatal(err)
			}
			for i := 0; i < 2; i++ {
				stream.ToClient <- make([]int16, tc.streamRate/50)
				select {
				case pcm := <-stream.FromClient:
					if len(pcm) != tc.streamRate/50 || (i == 0 && pcm[1] != 0) || (i == 1 && pcm[1] == 0) {
						t.Fatal("greeting timing or rate changed", i, len(pcm))
					}
				case <-time.After(time.Second):
					t.Fatal("missing greeting PCM")
				}
			}
			peer.Close()
			raw, size, err := store.AudioChunk(peer.rec.ID, 0)
			if err != nil || size != int64(44+tc.waveRate/25) ||
				int(binary.LittleEndian.Uint32(raw[24:])) != tc.waveRate {
				t.Fatal("incorrect playable voicemail header or duration", size, err)
			}
			rows, err := store.List()
			if err != nil || len(rows) != 1 || rows[0].Seconds != 0.02 {
				t.Fatal("greeting wait recorded or sample duration miscalculated", rows, err)
			}
		})
	}
}
