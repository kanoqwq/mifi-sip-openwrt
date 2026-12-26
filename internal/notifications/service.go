// Package notifications delivers the existing call observer to logged-in LuCI
// pages. It never owns a modem port, polls AT or creates a WebRTC microphone.
package notifications

import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"net"
	"net/http"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"strings"
	"sync"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/gateway"
)

const SocketPath = "/run/e5-sip/notifications.sock"
const URLPrefix = "/cgi-bin/e5-sip-notifications"

var sessionID = regexp.MustCompile(`^[a-f0-9]{32}$`)

type Authorizer func(context.Context, string, string) bool

// SessionAccess asks rpcd about its actual live session and ACL. Neither a
// cookie's presence nor knowledge of the device address grants access.
func SessionAccess(ctx context.Context, session, method string) bool {
	if !sessionID.MatchString(session) || session == strings.Repeat("0", 32) {
		return false
	}
	ctx, cancel := context.WithTimeout(ctx, 3*time.Second)
	defer cancel()
	request, _ := json.Marshal(map[string]string{"ubus_rpc_session": session, "scope": "ubus", "object": "e5-sip", "function": method})
	raw, err := exec.CommandContext(ctx, "ubus", "-S", "-t", "2", "call", "session", "access", string(request)).Output()
	var reply struct {
		Access bool `json:"access"`
	}
	return err == nil && len(raw) < 4096 && json.Unmarshal(raw, &reply) == nil && reply.Access
}

type Service struct {
	Gateway              *gateway.Server
	Authorize            Authorizer
	Activate             func()
	SessionCheckInterval time.Duration
	mu                   sync.Mutex
	streams              int
	sessions             map[string]bool
	activation           sync.Once
	handoffs             map[string]handoff
	Now                  func() time.Time
}

type Call struct {
	ID     string `json:"id"`
	Slot   int    `json:"slot"`
	Number string `json:"number"`
	Name   string `json:"name,omitempty"`
}
type State struct {
	Calls     []Call `json:"calls"`
	Ready     bool   `json:"ready"`
	CanAnswer bool   `json:"can_answer"`
	CanReject bool   `json:"can_reject"`
}

func (s *Service) authorize(ctx context.Context, session, method string) bool {
	if !sessionID.MatchString(session) || session == strings.Repeat("0", 32) {
		return false
	}
	check := s.Authorize
	if check == nil {
		check = SessionAccess
	}
	return check(ctx, session, method)
}

func (s *Service) ServeHTTP(w http.ResponseWriter, r *http.Request) {
	w.Header().Set("Cache-Control", "no-store")
	w.Header().Set("X-Content-Type-Options", "nosniff")
	if r.Method != http.MethodGet || r.URL.Path != "/events" || r.URL.RawQuery != "" {
		http.Error(w, "invalid_request", http.StatusBadRequest)
		return
	}
	if !strings.HasPrefix(r.Header.Get("Authorization"), "Bearer ") {
		http.Error(w, "login_required", http.StatusUnauthorized)
		return
	}
	session := strings.TrimPrefix(r.Header.Get("Authorization"), "Bearer ")
	if !s.authorize(r.Context(), session, "incoming_events") {
		http.Error(w, "login_required", http.StatusUnauthorized)
		return
	}
	if origin := r.Header.Get("Origin"); origin != "" {
		scheme := "http"
		if r.Header.Get("X-E5-SIP-HTTPS") == "1" {
			scheme = "https"
		}
		if origin != scheme+"://"+r.Header.Get("X-E5-SIP-Host") {
			http.Error(w, "forbidden", http.StatusForbidden)
			return
		}
	}
	if s.Gateway == nil {
		http.Error(w, "gateway_unavailable", http.StatusServiceUnavailable)
		return
	}
	s.mu.Lock()
	if s.streams >= 8 || s.sessions[session] {
		s.mu.Unlock()
		http.Error(w, "stream_limit", http.StatusTooManyRequests)
		return
	}
	s.streams++
	if s.sessions == nil {
		s.sessions = map[string]bool{}
	}
	s.sessions[session] = true
	s.mu.Unlock()
	defer func() { s.mu.Lock(); s.streams--; delete(s.sessions, session); s.mu.Unlock() }()
	s.activation.Do(func() {
		if s.Activate != nil {
			s.Activate()
		}
	})
	events, unsubscribe := s.Gateway.SubscribeLocal()
	defer unsubscribe()
	flusher, ok := w.(http.Flusher)
	if !ok {
		http.Error(w, "stream_unavailable", http.StatusServiceUnavailable)
		return
	}
	w.Header().Set("Content-Type", "text/event-stream")
	w.Header().Set("X-Accel-Buffering", "no")
	send := func(name string, value any) bool {
		raw, _ := json.Marshal(value)
		_ = http.NewResponseController(w).SetWriteDeadline(time.Now().Add(5 * time.Second))
		_, err := fmt.Fprintf(w, "event: %s\ndata: %s\n\n", name, raw)
		flusher.Flush()
		return err == nil
	}
	interval := s.SessionCheckInterval
	if interval <= 0 {
		interval = 20 * time.Second
	}
	// Lease/ACL validation and SSE keepalive only; no modem state queries.
	lease := time.NewTicker(interval)
	defer lease.Stop()
	var previous string
	for {
		select {
		case <-r.Context().Done():
			return
		case <-lease.C:
			if !s.authorize(r.Context(), session, "incoming_events") {
				send("expired", struct{}{})
				return
			}
			if !send("keepalive", struct{}{}) {
				return
			}
		case observed := <-events:
			if !s.authorize(r.Context(), session, "incoming_events") {
				send("expired", struct{}{})
				return
			}
			state := State{Calls: []Call{}, Ready: observed.Ready, CanAnswer: s.authorize(r.Context(), session, "web_offer") && s.authorize(r.Context(), session, "incoming_prepare") && s.authorize(r.Context(), session, "incoming_take"), CanReject: s.authorize(r.Context(), session, "incoming_reject")}
			readNames := observed.Ready && len(observed.Calls) != 0 && s.Gateway.Phonebook != nil && s.authorize(r.Context(), session, "contacts_lookup")
			if observed.Ready {
				for _, call := range observed.Calls {
					if call.Card == nil || *call.Card < 0 || *call.Card > 1 || call.Direction != "incoming" || (call.State != "ringing-in" && call.State != "waiting") {
						continue
					}
					// An answered/in-progress bridge is no longer an incoming offer.
					if observed.Call != nil && (observed.Call.NativeID == call.ID || observed.Call.Slot == *call.Card && observed.Call.Active) && (observed.Call.Active || observed.Call.Local) {
						continue
					}
					entry := Call{ID: call.ID, Slot: *call.Card, Number: call.Number}
					if readNames {
						entry.Name = s.Gateway.Phonebook.Name(call.Number)
					}
					state.Calls = append(state.Calls, entry)
				}
			}
			raw, _ := json.Marshal(state)
			if previous == string(raw) {
				continue
			}
			previous = string(raw)
			if !send("incoming", state) {
				return
			}
		}
	}
}

func (s *Service) Serve(ctx context.Context, path string) error {
	if err := os.MkdirAll(filepath.Dir(path), 0700); err != nil {
		return err
	}
	dir, err := os.Lstat(filepath.Dir(path))
	if err != nil || !dir.IsDir() || dir.Mode().Perm()&0077 != 0 {
		return errors.New("unsafe_notifications_directory")
	}
	if info, e := os.Lstat(path); e == nil {
		if info.Mode()&os.ModeSocket == 0 {
			return errors.New("unsafe_notifications_socket")
		}
		conn, e := net.DialTimeout("unix", path, 200*time.Millisecond)
		if e == nil {
			conn.Close()
			return errors.New("notifications_socket_busy")
		}
		if e = os.Remove(path); e != nil {
			return e
		}
	} else if !os.IsNotExist(e) {
		return e
	}
	listener, err := net.Listen("unix", path)
	if err != nil {
		return err
	}
	defer listener.Close()
	defer os.Remove(path)
	if err = os.Chmod(path, 0600); err != nil {
		return err
	}
	server := &http.Server{Handler: s, ReadHeaderTimeout: 3 * time.Second, IdleTimeout: 10 * time.Second, MaxHeaderBytes: 8192}
	done := make(chan struct{})
	defer close(done)
	go func() {
		select {
		case <-ctx.Done():
			server.Close()
		case <-done:
		}
	}()
	err = server.Serve(listener)
	if ctx.Err() != nil || errors.Is(err, http.ErrServerClosed) {
		return nil
	}
	return err
}
