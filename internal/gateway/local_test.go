package gateway

import (
	"context"
	"errors"
	"sync"
	"testing"

	"github.com/kanoqwq/e5-sip-gateway/internal/e5"
	"github.com/kanoqwq/e5-sip-gateway/internal/media"
)

type localPCM struct {
	fakeStream
	pcm *media.RTPSession
}

func (p *localPCM) Uplink() chan<- []int16   { return p.pcm.Uplink() }
func (p *localPCM) Downlink() <-chan []int16 { return p.pcm.Downlink() }

type localProvider struct {
	fakeMedia
	pcm  *localPCM
	fail bool
}

func (p localProvider) ReservePCM(context.Context, int) (media.PCMStream, error) {
	if p.fail {
		return nil, errors.New("no_audio")
	}
	return p.pcm, nil
}

type localPeer struct {
	mu               sync.Mutex
	attached, closed int
	fail             bool
}

func (p *localPeer) Ready() error {
	if p.fail {
		return errors.New("not_connected")
	}
	return nil
}
func (p *localPeer) Attach(context.Context, media.PCMStream) error {
	p.mu.Lock()
	defer p.mu.Unlock()
	p.attached++
	return nil
}
func (p *localPeer) Close() { p.mu.Lock(); defer p.mu.Unlock(); p.closed++ }
func setupLocal(t *testing.T) (*Server, *fakeCalls, *localPeer) {
	s := server(t)
	calls := &fakeCalls{}
	s.Calls = calls
	s.Media = localProvider{pcm: &localPCM{pcm: media.NewPCMSession()}}
	return s, calls, &localPeer{}
}

func TestLocalCallNumberIsPinnedToNativeIDAndSlot(t *testing.T) {
	zero, one := 0, 1
	s := &Server{call: &dialog{id: "web-call", cellID: "native-call", sim: 1}, lastSnapshot: e5.Snapshot{Calls: []e5.Call{
		{ID: "native-call", Card: &zero, Number: "wrong-slot"},
		{ID: "other-call", Card: &one, Number: "wrong-call"},
		{ID: "native-call", Card: &one, Number: "12345"},
	}}}
	if got := s.localStateLocked().Call.Number; got != "12345" {
		t.Fatal("wrong caller identity", got)
	}
	s.lastSnapshot.Calls = s.lastSnapshot.Calls[:2]
	if got := s.localStateLocked().Call.Number; got != "" {
		t.Fatal("borrowed another call or slot's number", got)
	}
}
func TestLocalDialOwnsSameArbiterAndExactSlot(t *testing.T) {
	s, calls, peer := setupLocal(t)
	id, err := s.LocalDial("web-fixture", 0, "12345", peer)
	if err != nil {
		t.Fatal(err)
	}
	until(t, func() bool { calls.mu.Lock(); defer calls.mu.Unlock(); return calls.dials == 1 })
	if _, err = s.LocalDial("another-web", 1, "12345", peer); err == nil {
		t.Fatal("allowed concurrent dial")
	}
	if err = s.LocalHangup("another-web", id); err == nil {
		t.Fatal("other owner hung up call")
	}
	calls.mu.Lock()
	calls.snapshot = e5.Snapshot{ObserverReady: true, AudioActive: true, Calls: []e5.Call{{ID: "42", State: "active"}}}
	calls.mu.Unlock()
	s.reconcile()
	until(t, func() bool { s.mu.Lock(); defer s.mu.Unlock(); return s.call != nil && s.call.active })
	if err = s.LocalDTMF("web-fixture", id, "5"); err != nil {
		t.Fatal(err)
	}
	if err = s.LocalDTMF("web-fixture", id, "ATD"); err == nil {
		t.Fatal("invalid tone")
	}
	if err = s.LocalHangup("web-fixture", id); err != nil {
		t.Fatal(err)
	}
	until(t, func() bool { peer.mu.Lock(); defer peer.mu.Unlock(); return peer.closed == 1 })
	calls.mu.Lock()
	defer calls.mu.Unlock()
	if calls.sim != 0 || calls.dials != 1 {
		t.Fatal("slot changed", calls.sim, calls.dials)
	}
}
func TestNoMediaOrPermissionNeverDials(t *testing.T) {
	s, calls, peer := setupLocal(t)
	peer.fail = true
	if _, err := s.LocalDial("web", 0, "12345", peer); err == nil {
		t.Fatal("dialed before peer readiness")
	}
	peer.fail = false
	s.Media = localProvider{fail: true}
	if _, err := s.LocalDial("web", 0, "12345", peer); err != nil {
		t.Fatal(err)
	}
	until(t, func() bool { s.mu.Lock(); defer s.mu.Unlock(); return s.call == nil })
	calls.mu.Lock()
	defer calls.mu.Unlock()
	if calls.dials != 0 {
		t.Fatal("charged call before audio reservation")
	}
}
func TestLocalAnswerRequiresLiveCallAndItsSlot(t *testing.T) {
	s, calls, peer := setupLocal(t)
	slot := 1
	calls.snapshot = e5.Snapshot{ObserverReady: true, Calls: []e5.Call{{ID: "incoming-unique", Direction: "incoming", State: "ringing-in", Card: &slot}}}
	if _, err := s.LocalAccept("web", "incoming-unique", 0, peer); err == nil {
		t.Fatal("wrong slot accepted")
	}
	if _, err := s.LocalAccept("web", "old-id", 1, peer); err == nil {
		t.Fatal("old call accepted")
	}
	id, err := s.LocalAccept("web", "incoming-unique", 1, peer)
	if err != nil {
		t.Fatal(err)
	}
	until(t, func() bool { calls.mu.Lock(); defer calls.mu.Unlock(); return len(calls.actions) == 1 })
	if err = s.LocalHangup("web", id); err != nil {
		t.Fatal(err)
	}
}

type refusingDTMF struct{ *fakeCalls }

func (r refusingDTMF) DTMF(context.Context, string, string) error {
	return errors.New("modem rejected")
}
func TestLocalDTMFFailureIsNotAcknowledgedAsSuccess(t *testing.T) {
	s, calls, peer := setupLocal(t)
	id, err := s.LocalDial("web", 0, "12345", peer)
	if err != nil {
		t.Fatal(err)
	}
	until(t, func() bool { calls.mu.Lock(); defer calls.mu.Unlock(); return calls.dials == 1 })
	calls.mu.Lock()
	calls.snapshot = e5.Snapshot{ObserverReady: true, AudioActive: true, Calls: []e5.Call{{ID: "42", State: "active"}}}
	calls.mu.Unlock()
	s.reconcile()
	until(t, func() bool { s.mu.Lock(); defer s.mu.Unlock(); return s.call != nil && s.call.active })
	s.mu.Lock()
	s.Calls = refusingDTMF{calls}
	s.mu.Unlock()
	if err = s.LocalDTMF("web", id, "#"); err == nil || err.Error() != "dtmf_failed" {
		t.Fatal("false success", err)
	}
}
