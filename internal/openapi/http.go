package openapi

import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net"
	"net/http"
	"net/url"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"time"

	"golang.org/x/time/rate"
)

type principalKey struct{}

func principal(r *http.Request) Key { return r.Context().Value(principalKey{}).(Key) }
func fail(w http.ResponseWriter, status int, code string) {
	w.Header().Set("Content-Type", "application/json")
	w.WriteHeader(status)
	_ = json.NewEncoder(w).Encode(map[string]any{"ok": false, "error": map[string]string{"code": code}})
}
func reply(w http.ResponseWriter, status int, v any) {
	w.Header().Set("Content-Type", "application/json")
	w.WriteHeader(status)
	_ = json.NewEncoder(w).Encode(v)
}
func (s *Service) readBody(w http.ResponseWriter, r *http.Request, v any) error {
	if r.Header.Get("Content-Type") != "application/json" && !strings.HasPrefix(r.Header.Get("Content-Type"), "application/json;") {
		return errors.New("json_required")
	}
	raw, e := io.ReadAll(http.MaxBytesReader(w, r.Body, 128*1024))
	if e != nil {
		return errors.New("body_too_large")
	}
	if e := strictJSON(raw, v); e != nil {
		return e
	}
	// The body may have arrived slowly, after the key was revoked or its
	// grants changed. Authenticate the captured revision again before use.
	if !s.Keys.Live(principal(r)) {
		return errors.New("api_key_revoked")
	}
	return nil
}
func statusFor(e error) int {
	if os.IsNotExist(e) {
		return 404
	}
	switch e.Error() {
	case "api_key_revoked":
		return 401
	case "body_too_large":
		return 413
	case "not_found", "webphone_not_found", "api_key_not_found":
		return 404
	case "forbidden":
		return 403
	case "request_id_conflict", "call_busy", "call_not_owned", "recording_busy":
		return 409
	case "api_operation_queue_busy", "event_stream_limit", "rate_limited":
		return 429
	case "api_operation_storage_full", "mailbox_quota_exceeded", "mailbox_storage_full":
		return 507
	}
	if strings.HasPrefix(e.Error(), "invalid_") || e.Error() == "request_id_required" || e.Error() == "json_required" {
		return 400
	}
	return 503
}
func handleError(w http.ResponseWriter, e error) { fail(w, statusFor(e), e.Error()) }
func (s *Service) Handler() http.Handler {
	mux := http.NewServeMux()
	s.routes(mux)
	return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Cache-Control", "no-store")
		w.Header().Set("X-Content-Type-Options", "nosniff")
		if r.Header.Get("X-E5-SIP-HTTPS") != "1" {
			fail(w, 426, "https_required")
			return
		}
		if r.Header.Get("Origin") != "" {
			u, e := url.Parse(r.Header.Get("Origin"))
			if e != nil || u.Scheme != "https" || u.Host != r.Header.Get("X-E5-SIP-Host") {
				fail(w, 403, "origin_not_allowed")
				return
			}
		}
		parts := strings.Fields(r.Header.Get("Authorization"))
		if len(parts) != 2 || !strings.EqualFold(parts[0], "Bearer") {
			w.Header().Set("WWW-Authenticate", `Bearer realm="e5-sip-api"`)
			fail(w, 401, "unauthorized")
			return
		}
		k, e := s.Keys.Authenticate(parts[1])
		if e != nil {
			w.Header().Set("WWW-Authenticate", `Bearer realm="e5-sip-api"`)
			fail(w, 401, "unauthorized")
			return
		}
		s.mu.Lock()
		lim := s.limits[k.ID]
		if lim == nil {
			lim = rate.NewLimiter(10, 20)
			s.limits[k.ID] = lim
		}
		allowed := lim.Allow()
		s.mu.Unlock()
		if !allowed {
			w.Header().Set("Retry-After", "2")
			fail(w, 429, "rate_limited")
			return
		}
		mux.ServeHTTP(w, r.WithContext(context.WithValue(r.Context(), principalKey{}, k)))
	})
}
func (s *Service) require(w http.ResponseWriter, k Key, scope string, slot int) bool {
	if !s.Keys.Live(k) {
		fail(w, 401, "api_key_revoked")
		return false
	}
	if !k.Allows(scope) || (slot >= 0 && !k.Slot(slot)) {
		fail(w, 403, "forbidden")
		return false
	}
	return true
}
func slotPath(r *http.Request) (int, error) {
	v, e := strconv.Atoi(r.PathValue("slot"))
	if e != nil || v < 0 || v > 1 {
		return 0, errors.New("invalid_slot")
	}
	return v, nil
}
func (s *Service) stream(w http.ResponseWriter, r *http.Request) {
	k := principal(r)
	if !s.require(w, k, "events.read", -1) {
		return
	}
	s.mu.Lock()
	if s.streams[k.ID] {
		s.mu.Unlock()
		fail(w, 429, "event_stream_limit")
		return
	}
	s.streams[k.ID] = true
	s.mu.Unlock()
	defer func() { s.mu.Lock(); delete(s.streams, k.ID); s.mu.Unlock() }()
	last := r.URL.Query().Get("last_event_id")
	if last == "" {
		last = r.Header.Get("Last-Event-ID")
	}
	replay, events, stop, reset, e := s.Events.Subscribe(last)
	if e != nil {
		handleError(w, e)
		return
	}
	defer stop()
	w.Header().Set("Content-Type", "text/event-stream")
	w.Header().Set("X-Accel-Buffering", "no")
	w.Header().Set("Cache-Control", "no-store, no-transform")
	controller := http.NewResponseController(w)
	send := func(kind, id string, value any) error {
		raw, _ := json.Marshal(value)
		_ = controller.SetWriteDeadline(time.Now().Add(5 * time.Second))
		if id != "" {
			if _, e = fmt.Fprintf(w, "id: %s\n", id); e != nil {
				return e
			}
		}
		if _, e = fmt.Fprintf(w, "event: %s\ndata: %s\n\n", kind, raw); e != nil {
			return e
		}
		return controller.Flush()
	}
	if e = send("ready", "", map[string]any{"retry_ms": 2000, "state": s.Snapshot(k), "resync": reset}); e != nil {
		return
	}
	if reset {
		if send("reset", "", map[string]string{"reason": "event_history_unavailable"}) != nil {
			return
		}
	}
	for _, v := range replay {
		if !s.Keys.Live(k) {
			return
		}
		if eventAllowed(k, v) && send(v.Type, v.ID, v) != nil {
			return
		}
	}
	// Bounded CGI streams leave room for LuCI, survive stock script timeouts,
	// and resume with the last ID. No status, modem or filesystem polling.
	end := time.NewTimer(40 * time.Second)
	defer end.Stop()
	heartbeat := time.NewTimer(25 * time.Second)
	defer heartbeat.Stop()
	var expires <-chan time.Time
	var expiry *time.Timer
	if k.Expires != nil {
		expiry = time.NewTimer(time.Until(*k.Expires))
		expires = expiry.C
		defer expiry.Stop()
	}
	for {
		changed := s.Keys.Watch()
		if !s.Keys.Live(k) {
			_ = send("revoked", "", map[string]string{"reason": "key_revoked"})
			return
		}
		select {
		case <-r.Context().Done():
			return
		case <-s.ctx.Done():
			return
		case <-expires:
			_ = send("revoked", "", map[string]string{"reason": "key_expired"})
			return
		case <-changed:
			continue
		case <-end.C:
			_ = send("reconnect", "", map[string]int{"retry_ms": 1000})
			return
		case <-heartbeat.C:
			_ = controller.SetWriteDeadline(time.Now().Add(5 * time.Second))
			if _, e = io.WriteString(w, ": keepalive\n\n"); e != nil {
				return
			}
			if controller.Flush() != nil {
				return
			}
		case v, ok := <-events:
			if !ok {
				return
			}
			if !s.Keys.Live(k) {
				_ = send("revoked", "", map[string]string{"reason": "key_revoked"})
				return
			}
			if eventAllowed(k, v) && send(v.Type, v.ID, v) != nil {
				return
			}
		}
	}
}
func (s *Service) Serve(ctx context.Context, path string) error {
	if e := privateRoot(filepath.Dir(path)); e != nil {
		return e
	}
	if info, e := os.Lstat(path); e == nil {
		if info.Mode()&os.ModeSocket == 0 {
			return errors.New("unsafe_api_socket")
		}
		c, e := net.DialTimeout("unix", path, 200*time.Millisecond)
		if e == nil {
			c.Close()
			return errors.New("api_socket_busy")
		}
		if e = os.Remove(path); e != nil {
			return e
		}
	} else if !os.IsNotExist(e) {
		return e
	}
	listener, e := net.Listen("unix", path)
	if e != nil {
		return e
	}
	defer listener.Close()
	if e = os.Chmod(path, 0600); e != nil {
		return e
	}
	server := &http.Server{Handler: s.Handler(), ReadHeaderTimeout: 5 * time.Second, ReadTimeout: 10 * time.Second, MaxHeaderBytes: 8192, BaseContext: func(net.Listener) context.Context { return ctx }}
	done := make(chan struct{})
	defer close(done)
	go func() {
		select {
		case <-ctx.Done():
			c, cancel := context.WithTimeout(context.Background(), 5*time.Second)
			defer cancel()
			_ = server.Shutdown(c)
			_ = server.Close()
		case <-done:
		}
	}()
	e = server.Serve(listener)
	if e == http.ErrServerClosed {
		return nil
	}
	return e
}
