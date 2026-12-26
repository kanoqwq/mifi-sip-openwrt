package notifications

import (
	"context"
	"crypto/rand"
	"encoding/hex"
	"errors"
	"net"
	"os/exec"
	"strconv"
	"strings"
	"time"
)

type handoff struct {
	Call    Call
	Expires time.Time
}

func (s *Service) now() time.Time {
	if s.Now != nil {
		return s.Now()
	}
	return time.Now()
}
func (s *Service) incoming(id string, slot int) bool {
	if s.Gateway == nil || id == "" || len(id) > 256 || slot < 0 || slot > 1 {
		return false
	}
	state := s.Gateway.LocalSnapshot()
	if !state.Ready || state.Call != nil && (state.Call.Active || state.Call.Local) {
		return false
	}
	for _, c := range state.Calls {
		if c.ID == id && c.Card != nil && *c.Card == slot && c.Direction == "incoming" && (c.State == "ringing-in" || c.State == "waiting") {
			return true
		}
	}
	return false
}

// Prepare is an ACL-protected POST/RPC user gesture. The fragment carries only
// this short-lived random ticket; an attacker-crafted call-ID link cannot make
// a logged-in browser automatically answer a guessed incoming MM call object.
func (s *Service) Prepare(id string, slot int) (map[string]any, error) {
	if !s.incoming(id, slot) {
		return nil, errors.New("call_no_longer_ringing")
	}
	var random [32]byte
	if _, err := rand.Read(random[:]); err != nil {
		return nil, err
	}
	token := hex.EncodeToString(random[:])
	now := s.now()
	s.mu.Lock()
	defer s.mu.Unlock()
	if s.handoffs == nil {
		s.handoffs = map[string]handoff{}
	}
	for k, v := range s.handoffs {
		if !now.Before(v.Expires) {
			delete(s.handoffs, k)
		}
	}
	if len(s.handoffs) >= 32 {
		return nil, errors.New("incoming_handoff_busy")
	}
	s.handoffs[token] = handoff{Call: Call{ID: id, Slot: slot}, Expires: now.Add(90 * time.Second)}
	return map[string]any{"ok": true, "ticket": token, "https_port": httpsPort()}, nil
}

func httpsPort() string {
	ctx, cancel := context.WithTimeout(context.Background(), 2*time.Second)
	defer cancel()
	raw, err := exec.CommandContext(ctx, "uci", "-q", "get", "uhttpd.main.listen_https").Output()
	if err == nil {
		for _, listener := range strings.Fields(string(raw)) {
			_, port, e := net.SplitHostPort(listener)
			n, p := strconv.Atoi(port)
			if e == nil && p == nil && n > 0 && n <= 65535 {
				return port
			}
		}
	}
	return "443"
}

func (s *Service) Take(token string) (map[string]any, error) {
	if len(token) != 64 {
		return nil, errors.New("incoming_handoff_expired")
	}
	s.mu.Lock()
	value, ok := s.handoffs[token]
	delete(s.handoffs, token)
	s.mu.Unlock()
	if !ok || !s.now().Before(value.Expires) || !s.incoming(value.Call.ID, value.Call.Slot) {
		return nil, errors.New("incoming_handoff_expired")
	}
	return map[string]any{"ok": true, "id": value.Call.ID, "slot": value.Call.Slot}, nil
}
