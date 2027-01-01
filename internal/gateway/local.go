package gateway

import (
	"context"
	"errors"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/e5"
	"github.com/kanoqwq/e5-sip-gateway/internal/media"
)

// LocalPeer is an authenticated web peer or preflighted mailbox. It shares
// s.call, the authoritative modem owner and the exclusive ALSA provider.
type LocalPeer interface {
	Ready() error
	Attach(context.Context, media.PCMStream) error
	Close()
}
type LocalCall struct {
	NativeID    string `json:"-"`
	Local       bool   `json:"local"`
	ID          string `json:"id"`
	Owner       string `json:"owner"`
	Slot        int    `json:"slot"`
	Incoming    bool   `json:"incoming"`
	CaptureRate int    `json:"capture_rate,omitempty"`
	Active      bool   `json:"active"`
	EarlyMedia  bool   `json:"early_media,omitempty"`
	Number      string `json:"number,omitempty"`
}
type LocalState struct {
	Calls []e5.Call  `json:"calls"`
	Call  *LocalCall `json:"call"`
	Ready bool       `json:"ready"`
	Error string     `json:"error,omitempty"`
}

func (s *Server) localStateLocked() LocalState {
	state := LocalState{Calls: append([]e5.Call{}, s.lastSnapshot.Calls...), Ready: s.lastSnapshot.ObserverReady, Error: s.localError}
	if d := s.call; d != nil {
		state.Call = &LocalCall{NativeID: d.cellID, ID: d.id, Owner: d.username, Slot: d.sim, Incoming: d.incoming, Active: d.active, EarlyMedia: d.earlyMedia, Local: d.local != nil}
		if capture, ok := d.stream.(interface{ CaptureRate() int }); ok {
			state.Call.CaptureRate = capture.CaptureRate()
		}
		for _, call := range s.lastSnapshot.Calls {
			if call.ID == d.cellID && call.Card != nil && *call.Card == d.sim {
				state.Call.Number = call.Number
				break
			}
		}
	}
	return state
}
func (s *Server) publishLocalLocked() {
	state := s.localStateLocked()
	for ch := range s.localSubscribers {
		select {
		case ch <- state:
		default:
			select {
			case <-ch:
			default:
			}
			select {
			case ch <- state:
			default:
			}
		}
	}
}

// LocalSnapshot reads the existing owner snapshot; it performs no AT queries.
func (s *Server) LocalSnapshot() LocalState {
	s.mu.Lock()
	defer s.mu.Unlock()
	return s.localStateLocked()
}
func (s *Server) SubscribeLocal() (<-chan LocalState, func()) {
	s.mu.Lock()
	defer s.mu.Unlock()
	ch := make(chan LocalState, 1)
	if s.localSubscribers == nil {
		s.localSubscribers = map[chan LocalState]struct{}{}
	}
	s.localSubscribers[ch] = struct{}{}
	ch <- s.localStateLocked()
	return ch, func() { s.mu.Lock(); defer s.mu.Unlock(); delete(s.localSubscribers, ch) }
}
func (s *Server) LocalDial(owner string, slot int, number string, peer LocalPeer) (string, error) {
	if owner == "" || slot < 0 || slot > 1 || !smsNumber.MatchString(number) || peer == nil {
		return "", errors.New("invalid_call_target")
	}
	if err := peer.Ready(); err != nil {
		return "", err
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	if s.closed || !s.Config.Enabled || s.Calls == nil || s.Media == nil {
		return "", errors.New("service_unavailable")
	}
	if s.call != nil {
		return "", errors.New("call_busy")
	}
	if err := s.Media.Ready(); err != nil {
		return "", err
	}
	provider, ok := s.Media.(media.PCMProvider)
	if !ok {
		return "", errors.New("pcm_backend_unavailable")
	}
	ctx, cancel := context.WithCancel(s.ctx)
	d := &dialog{id: randomID(), username: owner, sim: slot, local: peer, ctx: ctx, cancel: cancel}
	s.call = d
	s.localError = ""
	s.signalLocked()
	s.workers.Add(1)
	go func() {
		defer s.workers.Done()
		stream, err := provider.ReservePCM(ctx, slot)
		s.mu.Lock()
		if d.closed {
			s.mu.Unlock()
			if stream != nil {
				stream.Close()
			}
			return
		}
		if err != nil {
			s.localError = "media_unavailable"
			s.endLocked(d, false)
			s.mu.Unlock()
			return
		}
		if peerRate, ok := peer.(interface{ Wideband() bool }); ok {
			if streamRate, ok := stream.(interface{ SetWideband(bool) }); ok {
				streamRate.SetWideband(peerRate.Wideband())
			}
		}
		d.stream = stream
		s.mu.Unlock()
		id, err := s.Calls.Dial(ctx, number, slot)
		s.mu.Lock()
		d.cellID = id
		if d.closed {
			s.mu.Unlock()
			if id != "" {
				s.hangup(id)
			}
			return
		}
		if err != nil {
			s.localError = "cellular_call_failed"
			s.endLocked(d, id != "")
			s.mu.Unlock()
			return
		}
		s.signalLocked()
		s.mu.Unlock()
		s.reconcile()
	}()
	s.expireDialog(d, 90*time.Second)
	return d.id, nil
}
func (s *Server) LocalAccept(owner, cellID string, slot int, peer LocalPeer) (string, error) {
	if peer == nil || owner == "" || cellID == "" || slot < 0 || slot > 1 {
		return "", errors.New("invalid_call_target")
	}
	if err := peer.Ready(); err != nil {
		return "", err
	}
	if s.Calls == nil {
		return "", errors.New("service_unavailable")
	}
	// Snapshot is maintained by the existing observer, not another AT reader.
	snapshot, err := s.Calls.Snapshot()
	if err != nil {
		return "", err
	}
	found := false
	for _, call := range snapshot.Calls {
		if call.ID == cellID && call.Card != nil && *call.Card == slot && call.Direction == "incoming" && (call.State == "ringing-in" || call.State == "waiting") {
			found = true
		}
	}
	if !found || !snapshot.ObserverReady {
		return "", errors.New("call_no_longer_ringing")
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	if s.closed || !s.Config.Enabled || s.Media == nil {
		return "", errors.New("service_unavailable")
	}
	if err := s.Media.Ready(); err != nil {
		return "", err
	}
	provider, ok := s.Media.(media.PCMProvider)
	if !ok {
		return "", errors.New("pcm_backend_unavailable")
	}
	var cleanup <-chan struct{}
	if old := s.call; old != nil {
		if old.local != nil || !old.incoming || old.cellID != cellID || old.answered || old.starting {
			return "", errors.New("call_busy")
		}
		if old.invite != nil {
			s.notifyLocked(s.dialogRequest(old, "CANCEL").Bytes(), old)
		}
		s.endLocked(old, false)
		cleanup = old.cleaned
	}
	ctx, cancel := context.WithCancel(s.ctx)
	d := &dialog{id: randomID(), cellID: cellID, username: owner, sim: slot, local: peer, incoming: true, answered: true, starting: true, seenCell: true, ctx: ctx, cancel: cancel}
	s.call = d
	s.localError = ""
	s.signalLocked()
	s.workers.Add(1)
	go func() {
		defer s.workers.Done()
		if cleanup != nil {
			select {
			case <-cleanup:
			case <-ctx.Done():
				return
			}
		}
		stream, err := provider.ReservePCM(ctx, slot)
		s.mu.Lock()
		if d.closed {
			s.mu.Unlock()
			if stream != nil {
				stream.Close()
			}
			return
		}
		if err != nil {
			s.localError = "media_unavailable"
			s.endLocked(d, false)
			s.mu.Unlock()
			return
		}
		if peerRate, ok := peer.(interface{ Wideband() bool }); ok {
			if streamRate, ok := stream.(interface{ SetWideband(bool) }); ok {
				streamRate.SetWideband(peerRate.Wideband())
			}
		}
		d.stream = stream
		s.mu.Unlock()
		s.startMedia(d, true)
	}()
	return d.id, nil
}
func (s *Server) LocalHangup(owner, id string) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	d := s.call
	if d == nil || d.local == nil || d.username != owner || d.id != id {
		return errors.New("call_not_owned")
	}
	s.endLocked(d, true)
	return nil
}

// RejectIncoming is an explicit authenticated UI rejection, independent of a
// microphone or WebRTC session. Only the identified still-ringing native call
// may be affected; active/outgoing calls and other slots are never adopted.
func (s *Server) RejectIncoming(ctx context.Context, id string, slot int) error {
	if id == "" || len(id) > 256 || slot < 0 || slot > 1 {
		return errors.New("invalid_call_target")
	}
	s.mu.Lock()
	backend, enabled := s.Calls, !s.closed && s.Config.Enabled
	if !enabled || backend == nil {
		s.mu.Unlock()
		return errors.New("service_unavailable")
	}
	if d := s.call; d != nil && (d.cellID != id || !d.incoming || d.answered || d.starting || d.local != nil) {
		s.mu.Unlock()
		return errors.New("call_busy")
	}
	reject, ok := backend.(interface {
		RejectIncoming(context.Context, string, int) error
	})
	if !ok {
		s.mu.Unlock()
		return errors.New("incoming_reject_unavailable")
	}
	if err := reject.RejectIncoming(ctx, id, slot); err != nil {
		s.mu.Unlock()
		return err
	}
	s.mu.Unlock()
	s.reconcile()
	return nil
}
func (s *Server) LocalDTMF(owner, id, tone string) error {
	s.mu.Lock()
	d := s.call
	if s.closed || s.Calls == nil || d == nil || d.local == nil || d.username != owner || d.id != id || !d.active {
		s.mu.Unlock()
		return errors.New("call_not_owned")
	}
	if len(tone) != 1 || !containsTone(tone[0]) {
		s.mu.Unlock()
		return errors.New("invalid_dtmf")
	}
	ctx, cancel := context.WithTimeout(d.ctx, 6*time.Second)
	backend, cellID := s.Calls, d.cellID
	s.workers.Add(1)
	s.mu.Unlock()
	defer s.workers.Done()
	defer cancel()
	// A data-channel result must reflect the existing owner's actual response.
	// Session.control serializes keys; no second AT queue or automatic resubmit.
	if err := backend.DTMF(ctx, cellID, tone); err != nil {
		return errors.New("dtmf_failed")
	}
	return nil
}
func containsTone(t byte) bool { return t >= '0' && t <= '9' || t == '*' || t == '#' }
