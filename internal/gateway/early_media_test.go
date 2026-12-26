package gateway

import (
	"github.com/kanoqwq/e5-sip-gateway/internal/e5"
	"github.com/kanoqwq/e5-sip-gateway/internal/sip"
	"testing"
)

func TestOutgoingEarlyMediaDoesNotAnswerOrRestartPCM(t *testing.T) {
	for _, finish := range []string{"active", "terminated"} {
		t.Run(finish, func(t *testing.T) {
			s, f, stream, sent := callServer(t)
			m := invite(t, s)
			s.Handle(m.Bytes(), "127.0.0.1:29000", "udp")
			until(t, func() bool { s.mu.Lock(); defer s.mu.Unlock(); return s.call != nil && s.call.cellID != "" })
			slot := 1
			snapshot := e5.Snapshot{ObserverReady: true, AudioActive: true, Calls: []e5.Call{{ID: "42", State: "ringing-out", Direction: "outgoing", Card: &slot}}}
			s.ObserveCalls(snapshot)
			progress := sentMessage(t, sent, func(m *sip.Message) bool { return m.Status == 183 })
			if len(progress.Body) == 0 {
				t.Fatal("early media needs SDP")
			}
			state := s.LocalSnapshot()
			if state.Call == nil || state.Call.Active || !state.Call.EarlyMedia {
				t.Fatal(state)
			}
			s.mu.Lock()
			answered := s.call.answered
			s.mu.Unlock()
			if answered {
				t.Fatal("183 answered the call")
			}
			s.ObserveCalls(snapshot)
			snapshot.Calls[0].State = finish
			s.ObserveCalls(snapshot)
			want := 200
			if finish == "terminated" {
				want = 480
			}
			sentMessage(t, sent, func(m *sip.Message) bool { return m.Status == want })
			stream.mu.Lock()
			starts := stream.started
			stream.mu.Unlock()
			if starts != 1 {
				t.Fatal("PCM restarted", starts)
			}
			f.mu.Lock()
			actions := len(f.actions)
			f.mu.Unlock()
			if actions != 0 {
				t.Fatal("early media changed cellular control")
			}
		})
	}
}

func TestLocalEarlyMediaAttachesBeforeAnswer(t *testing.T) {
	s, _, peer := setupLocal(t)
	if _, err := s.LocalDial("browser", 1, "10010", peer); err != nil {
		t.Fatal(err)
	}
	until(t, func() bool { s.mu.Lock(); defer s.mu.Unlock(); return s.call != nil && s.call.cellID != "" })
	slot := 1
	snapshot := e5.Snapshot{ObserverReady: true, RequiresAudioStart: true, Calls: []e5.Call{{ID: "42", State: "dialing", Direction: "outgoing", Card: &slot}}}
	s.ObserveCalls(snapshot)
	until(t, func() bool { st := s.LocalSnapshot(); return st.Call != nil && st.Call.EarlyMedia })
	if s.LocalSnapshot().Call.Active {
		t.Fatal("dialing marked connected")
	}
	snapshot.Calls[0].State = "active"
	s.ObserveCalls(snapshot)
	if st := s.LocalSnapshot(); !st.Call.Active || st.Call.EarlyMedia {
		t.Fatal(st)
	}
	peer.mu.Lock()
	defer peer.mu.Unlock()
	if peer.attached != 1 {
		t.Fatal("peer reattached", peer.attached)
	}
}
