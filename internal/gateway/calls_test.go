package gateway

import (
	"context"
	"fmt"
	"github.com/kanoqwq/e5-sip-gateway/internal/e5"
	"github.com/kanoqwq/e5-sip-gateway/internal/media"
	"github.com/kanoqwq/e5-sip-gateway/internal/sip"
	"net"
	"strings"
	"sync"
	"testing"
	"time"
)

type fakeCalls struct {
	mu       sync.Mutex
	dials    int
	sim      int
	actions  []string
	gate     chan struct{}
	snapshot e5.Snapshot
	tones    []string
}

func (f *fakeCalls) Snapshot() (e5.Snapshot, error) {
	f.mu.Lock()
	defer f.mu.Unlock()
	return f.snapshot, nil
}
func (f *fakeCalls) Dial(ctx context.Context, n string, sim int) (string, error) {
	f.mu.Lock()
	f.dials++
	f.sim = sim
	f.mu.Unlock()
	if f.gate != nil {
		<-f.gate
	}
	return "42", nil
}
func (f *fakeCalls) Action(_ context.Context, id, action string) error {
	f.mu.Lock()
	defer f.mu.Unlock()
	f.actions = append(f.actions, id+":"+action)
	return nil
}
func (f *fakeCalls) DTMF(_ context.Context, id, tone string) error {
	f.mu.Lock()
	defer f.mu.Unlock()
	f.tones = append(f.tones, id+":"+tone)
	return nil
}

type fakeMedia struct{ stream *fakeStream }

func (f fakeMedia) Ready() error                                               { return nil }
func (f fakeMedia) Reserve(context.Context, int, net.IP) (media.Stream, error) { return f.stream, nil }

type fakeStream struct {
	mu              sync.Mutex
	started, closed int
	offer           media.Offer
}

func (f *fakeStream) Port() int             { return 19000 }
func (f *fakeStream) SetPeer(o media.Offer) { f.mu.Lock(); f.offer = o; f.mu.Unlock() }
func (f *fakeStream) Start(context.Context) error {
	f.mu.Lock()
	f.started++
	f.mu.Unlock()
	return nil
}
func (f *fakeStream) Close() { f.mu.Lock(); f.closed++; f.mu.Unlock() }
func callServer(t *testing.T) (*Server, *fakeCalls, *fakeStream, chan *sip.Message) {
	s := server(t)
	t.Cleanup(s.Close)
	s.Config.Accounts[0].Incoming = true
	register(t, s)
	f := &fakeCalls{}
	stream := &fakeStream{}
	s.Calls = f
	s.Media = fakeMedia{stream}
	sent := make(chan *sip.Message, 128)
	s.Send = func(raw []byte, _, _ string) {
		m, err := sip.ParseMessage(raw)
		if err == nil {
			sent <- m
		}
	}
	return s, f, stream, sent
}
func until(t *testing.T, fn func() bool) {
	t.Helper()
	deadline := time.Now().Add(2 * time.Second)
	for time.Now().Before(deadline) {
		if fn() {
			return
		}
		time.Sleep(time.Millisecond)
	}
	t.Fatal("condition timed out")
}
func sentMessage(t *testing.T, ch chan *sip.Message, match func(*sip.Message) bool) *sip.Message {
	t.Helper()
	timer := time.NewTimer(2 * time.Second)
	defer timer.Stop()
	for {
		select {
		case m := <-ch:
			if match(m) {
				return m
			}
		case <-timer.C:
			t.Fatal("SIP response timed out")
			return nil
		}
	}
}
func signedRequest(t *testing.T, s *Server, m *sip.Message) *sip.Message {
	t.Helper()
	r := parsed(t, s.Handle(m.Bytes(), "127.0.0.1:29000", "udp"))
	if r.Status != 401 {
		t.Fatal("expected authentication challenge", r.Status)
	}
	nonce := sip.DigestFields(r.Get("WWW-Authenticate"))["nonce"]
	digest := md5sum(md5sum("phone:e5.local:test-password-1234") + ":" + nonce + ":00000001:requests:auth:" + md5sum(m.Method+":"+m.RequestURI))
	m.Set("Authorization", fmt.Sprintf("Digest username=\"phone\", realm=\"e5.local\", uri=%q, nonce=%q, nc=00000001, cnonce=\"requests\", qop=auth, response=%q", m.RequestURI, nonce, digest))
	return m
}
func invite(t *testing.T, s *Server) *sip.Message {
	m := parsed(t, request("INVITE", 3, ""))
	m.Set("Call-ID", "call-outbound")
	m.Set("Content-Type", "application/sdp")
	m.Body = media.SDP("127.0.0.1", 29002, 103)
	return signedRequest(t, s, m)
}
func dialogRequest(t *testing.T, original, answer *sip.Message, method string, seq int) *sip.Message {
	m := parsed(t, request(method, seq, ""))
	m.Set("Call-ID", original.Get("Call-ID"))
	m.Set("From", original.Get("From"))
	m.Set("To", answer.Get("To"))
	return m
}
func TestOutgoingCallPinningRetransmissionHangup(t *testing.T) {
	s, f, stream, sent := callServer(t)
	m := invite(t, s)
	if r := parsed(t, s.Handle(m.Bytes(), "127.0.0.1:29000", "udp")); r.Status != 100 {
		t.Fatal(r.Status)
	}
	until(t, func() bool { f.mu.Lock(); defer f.mu.Unlock(); return f.dials == 1 })
	s.Handle(m.Bytes(), "127.0.0.1:29000", "udp")
	modified := parsed(t, m.Bytes())
	modified.Add("User-Agent", "retransmitted")
	s.Handle(modified.Bytes(), "127.0.0.1:29000", "udp")
	sim := 1
	s.ObserveCalls(e5.Snapshot{ObserverReady: true, AudioActive: true, Calls: []e5.Call{{ID: "42", State: "active", Card: &sim}}})
	answer := sentMessage(t, sent, func(m *sip.Message) bool { return m.IsResponse && m.Status == 200 })
	if !strings.Contains(string(answer.Body), "telephone-event/8000") || !strings.Contains(string(answer.Body), "a=rtpmap:103") {
		t.Fatal("SDP answer changed negotiated DTMF payload")
	}
	ack := dialogRequest(t, m, answer, "ACK", 3)
	s.Handle(ack.Bytes(), "127.0.0.1:29000", "udp")
	bye := dialogRequest(t, m, answer, "BYE", 4)
	if r := parsed(t, s.Handle(bye.Bytes(), "127.0.0.1:29000", "udp")); r.Status != 200 {
		t.Fatal(r.Status)
	}
	until(t, func() bool { f.mu.Lock(); defer f.mu.Unlock(); return len(f.actions) == 1 })
	f.mu.Lock()
	defer f.mu.Unlock()
	if f.dials != 1 || f.sim != 1 || f.actions[0] != "42:hangup" {
		t.Fatal(f.dials, f.sim, f.actions)
	}
	until(t, func() bool { stream.mu.Lock(); defer stream.mu.Unlock(); return stream.closed == 1 })
}

func TestUntrustedObservationDoesNotStartMediaOrEndExistingCall(t *testing.T) {
	s, f, _, _ := callServer(t)
	m := invite(t, s)
	s.Handle(m.Bytes(), "127.0.0.1:29000", "udp")
	until(t, func() bool {
		s.mu.Lock()
		defer s.mu.Unlock()
		return s.call != nil && s.call.cellID == "42"
	})
	slot := 1
	for _, state := range []string{"active", "terminated"} {
		s.ObserveCalls(e5.Snapshot{ObserverReady: false, RequiresAudioStart: true, Calls: []e5.Call{{ID: "42", Card: &slot, State: state}}})
		s.mu.Lock()
		unsafe := s.call == nil || s.call.starting || s.call.active || s.call.closed
		s.mu.Unlock()
		if unsafe {
			t.Fatal("untrusted snapshot triggered media/call cleanup", state)
		}
	}
	s.ObserveCalls(e5.Snapshot{})
	if s.LocalSnapshot().Ready {
		t.Fatal("UI retained readiness after observation failed")
	}
	f.mu.Lock()
	defer f.mu.Unlock()
	if len(f.actions) != 0 {
		t.Fatal("unavailable observation hung up the cellular call", f.actions)
	}
}
func TestCancelBeforeModemReturnsNeverLeavesCall(t *testing.T) {
	s, f, _, sent := callServer(t)
	f.gate = make(chan struct{})
	m := invite(t, s)
	s.Handle(m.Bytes(), "127.0.0.1:29000", "udp")
	until(t, func() bool { f.mu.Lock(); defer f.mu.Unlock(); return f.dials == 1 })
	cancel := parsed(t, m.Bytes())
	cancel.Method = "CANCEL"
	cancel.Set("CSeq", "3 CANCEL")
	cancel.Body = nil
	if r := parsed(t, s.Handle(cancel.Bytes(), "127.0.0.1:29000", "udp")); r.Status != 200 {
		t.Fatal(r.Status)
	}
	close(f.gate)
	sentMessage(t, sent, func(m *sip.Message) bool { return m.Status == 487 })
	until(t, func() bool { f.mu.Lock(); defer f.mu.Unlock(); return len(f.actions) == 1 })
	f.mu.Lock()
	defer f.mu.Unlock()
	if f.actions[0] != "42:hangup" {
		t.Fatal(f.actions)
	}
}
func TestIncomingAnswerAndRemovedCallObject(t *testing.T) {
	s, f, stream, sent := callServer(t)
	sim := 1
	s.ObserveCalls(e5.Snapshot{ObserverReady: true, Calls: []e5.Call{{ID: "71", State: "ringing-in", Direction: "incoming", Card: &sim, Number: "123456789"}}})
	m := sentMessage(t, sent, func(m *sip.Message) bool { return m.Method == "INVITE" })
	answer := m.Response(200, "OK")
	answer.Set("To", m.Get("To")+";tag=client")
	answer.Set("Via", m.Get("Via")+";received=127.0.0.1")
	answer.Set("Contact", "<sip:phone@127.0.0.1:29000>")
	answer.Set("Content-Type", "application/sdp")
	answer.Body = media.SDP("127.0.0.1", 29002, 101)
	s.Handle(answer.Bytes(), "127.0.0.1:29000", "udp")
	sentMessage(t, sent, func(m *sip.Message) bool { return m.Method == "ACK" })
	until(t, func() bool { f.mu.Lock(); defer f.mu.Unlock(); return len(f.actions) == 1 })
	until(t, func() bool { s.mu.Lock(); defer s.mu.Unlock(); return s.call != nil && !s.call.starting })
	s.ObserveCalls(e5.Snapshot{ObserverReady: true, AudioActive: true, Calls: []e5.Call{{ID: "71", State: "active", Direction: "incoming", Card: &sim}}})
	until(t, func() bool { stream.mu.Lock(); defer stream.mu.Unlock(); return stream.started == 1 })
	s.ObserveCalls(e5.Snapshot{ObserverReady: true})
	sentMessage(t, sent, func(m *sip.Message) bool { return m.Method == "BYE" })
	f.mu.Lock()
	defer f.mu.Unlock()
	if len(f.actions) != 1 || f.actions[0] != "71:accept" {
		t.Fatal(f.actions)
	}
}
func TestForeignDialogCannotHangupAndAccountRevocation(t *testing.T) {
	s, f, _, sent := callServer(t)
	m := invite(t, s)
	s.Handle(m.Bytes(), "127.0.0.1:29000", "udp")
	until(t, func() bool { f.mu.Lock(); defer f.mu.Unlock(); return f.dials == 1 })
	sim := 1
	s.ObserveCalls(e5.Snapshot{ObserverReady: true, AudioActive: true, Calls: []e5.Call{{ID: "42", State: "active", Card: &sim}}})
	answer := sentMessage(t, sent, func(m *sip.Message) bool { return m.Status == 200 })
	bye := dialogRequest(t, m, answer, "BYE", 4)
	bye.Set("From", "<sip:phone@e5.local>;tag=wrong")
	if r := parsed(t, s.Handle(bye.Bytes(), "127.0.0.1:29000", "udp")); r.Status != 481 {
		t.Fatal(r.Status)
	}
	c := s.Config
	c.Accounts = append(c.Accounts[:0:0], c.Accounts...)
	c.Accounts[0].Enabled = false
	if err := s.ApplyConfig(c); err != nil {
		t.Fatal(err)
	}
	if len(s.Registrations()) != 0 {
		t.Fatal("revoked registration remains")
	}
	until(t, func() bool { f.mu.Lock(); defer f.mu.Unlock(); return len(f.actions) == 1 })
}

func TestLateIncomingAnswerIsACKedAndEndedWithoutReaccepting(t *testing.T) {
	s, f, _, sent := callServer(t)
	sim := 1
	snapshot := e5.Snapshot{ObserverReady: true, Calls: []e5.Call{{ID: "71", State: "ringing-in", Direction: "incoming", Card: &sim, Number: "12345"}}}
	s.ObserveCalls(snapshot)
	m := sentMessage(t, sent, func(m *sip.Message) bool { return m.Method == "INVITE" })
	s.ObserveCalls(e5.Snapshot{ObserverReady: true})
	sentMessage(t, sent, func(m *sip.Message) bool { return m.Method == "CANCEL" })
	answer := m.Response(200, "OK")
	answer.Set("To", m.Get("To")+";tag=late")
	answer.Set("Contact", "<sip:phone@127.0.0.1:29000>")
	answer.Set("Content-Type", "application/sdp")
	answer.Body = media.SDP("127.0.0.1", 29002, 101)
	s.Handle(answer.Bytes(), "127.0.0.1:29000", "udp")
	sentMessage(t, sent, func(m *sip.Message) bool { return m.Method == "ACK" })
	sentMessage(t, sent, func(m *sip.Message) bool { return m.Method == "BYE" })
	f.mu.Lock()
	defer f.mu.Unlock()
	if len(f.actions) != 0 {
		t.Fatal("late answer altered cellular call", f.actions)
	}
}

func TestModemActiveWaitsForNativeAudioOwner(t *testing.T) {
	s, f, stream, sent := callServer(t)
	m := invite(t, s)
	s.Handle(m.Bytes(), "127.0.0.1:29000", "udp")
	until(t, func() bool { f.mu.Lock(); defer f.mu.Unlock(); return f.dials == 1 })
	until(t, func() bool { s.mu.Lock(); defer s.mu.Unlock(); return s.call != nil && s.call.cellID != "" })
	sim := 1
	snapshot := e5.Snapshot{ObserverReady: true, Calls: []e5.Call{{ID: "42", State: "active", Card: &sim}}}
	s.ObserveCalls(snapshot)
	stream.mu.Lock()
	starts := stream.started
	stream.mu.Unlock()
	if starts != 0 {
		t.Fatal("PCM started before the native audio owner")
	}
	snapshot.AudioActive = true
	s.ObserveCalls(snapshot)
	sentMessage(t, sent, func(m *sip.Message) bool { return m.Status == 200 })
	stream.mu.Lock()
	defer stream.mu.Unlock()
	if stream.started != 1 {
		t.Fatal(stream.started)
	}
}

func TestHandsetAnswerCancelsSIPBeforeNativeAudioIsReady(t *testing.T) {
	s, f, stream, sent := callServer(t)
	sim := 1
	s.ObserveCalls(e5.Snapshot{ObserverReady: true, Calls: []e5.Call{{ID: "71", State: "ringing-in", Direction: "incoming", Card: &sim}}})
	sentMessage(t, sent, func(m *sip.Message) bool { return m.Method == "INVITE" })
	s.ObserveCalls(e5.Snapshot{ObserverReady: true, Calls: []e5.Call{{ID: "71", State: "active", Direction: "incoming", Card: &sim}}})
	sentMessage(t, sent, func(m *sip.Message) bool { return m.Method == "CANCEL" })
	s.mu.Lock()
	remaining := s.call != nil
	s.mu.Unlock()
	if remaining {
		t.Fatal("handset call remains owned by SIP")
	}
	s.Close()
	// Close starts asynchronous media cleanup; wait for its worker before
	// asserting restoration. The handset call must remain untouched throughout.
	ctx, cancel := context.WithTimeout(context.Background(), 2*time.Second)
	defer cancel()
	if err := s.Wait(ctx); err != nil {
		t.Fatal(err)
	}
	f.mu.Lock()
	defer f.mu.Unlock()
	if len(f.actions) != 0 {
		t.Fatal("handset answer changed cellular call", f.actions)
	}
	stream.mu.Lock()
	defer stream.mu.Unlock()
	if stream.started != 0 || stream.closed != 1 {
		t.Fatal("unexpected PCM state", stream.started, stream.closed)
	}
}
