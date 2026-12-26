package openapi

import (
	"bytes"
	"context"
	"encoding/json"
	"errors"
	"os"
	"path/filepath"
	"sync"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/e5"
	"github.com/kanoqwq/e5-sip-gateway/internal/gateway"
	"github.com/kanoqwq/e5-sip-gateway/internal/mailbox"
	"github.com/kanoqwq/e5-sip-gateway/internal/recordings"
	"github.com/kanoqwq/e5-sip-gateway/internal/webphone"
	"golang.org/x/time/rate"
)

const SocketPath = "/run/e5-sip/api.sock"
const URLPrefix = "/cgi-bin/e5-sip-api"

type Service struct {
	OnSlotsChanged func() error
	Root           string
	Gateway        *gateway.Server
	Web            *webphone.Manager
	Mailbox        *mailbox.Store
	Records        *recordings.Manager
	Controller     *mailbox.Controller
	ReadSMS        func() ([]e5.SMS, error)
	Keys           *Keys
	Ops            *Operations
	Events         *Broker
	ctx            context.Context
	cancel         context.CancelFunc
	mu             sync.Mutex
	workers        sync.WaitGroup
	closing        bool
	sessions       map[string]sessionOwner
	uploads        map[string]uploadOwner
	streams        map[string]bool
	limits         map[string]*rate.Limiter
	seeded         bool
	lastSMS        [2]int64
}
type sessionOwner struct {
	Key  Key
	Slot int
}
type uploadOwner struct {
	Key     Key
	Slot    int
	Created time.Time
}

func (s *Service) Init(ctx context.Context) error {
	s.Keys = &Keys{Path: filepath.Join(s.Root, "keys.json")}
	if e := s.Keys.Init(); e != nil {
		return e
	}
	s.Ops = &Operations{Root: filepath.Join(s.Root, "operations")}
	if e := s.Ops.Init(); e != nil {
		return e
	}
	var e error
	s.Events, e = NewBroker()
	if e != nil {
		return e
	}
	s.ctx, s.cancel = context.WithCancel(ctx)
	s.sessions = map[string]sessionOwner{}
	s.uploads = map[string]uploadOwner{}
	s.streams = map[string]bool{}
	s.limits = map[string]*rate.Limiter{}
	s.Web.OnSessionClosed = func(id string) { s.mu.Lock(); delete(s.sessions, id); s.mu.Unlock() }
	if s.ReadSMS != nil {
		if messages, e := s.ReadSMS(); e == nil || os.IsNotExist(e) {
			s.ObserveSMS(messages)
		}
	}
	s.workers.Add(1)
	go s.observe()
	return nil
}
func (s *Service) Close() { s.mu.Lock(); s.closing = true; s.cancel(); s.mu.Unlock(); s.workers.Wait() }
func (s *Service) addWorker(fn func()) bool {
	s.mu.Lock()
	defer s.mu.Unlock()
	if s.closing {
		return false
	}
	s.workers.Add(1)
	go func() { defer s.workers.Done(); fn() }()
	return true
}

func (s *Service) observe() {
	defer s.workers.Done()
	events, stop := s.Gateway.SubscribeLocal()
	defer stop()
	var previous []byte
	var expiry *time.Timer
	var expired <-chan time.Time
	scheduleExpiry := func() {
		if expiry != nil {
			expiry.Stop()
		}
		expired = nil
		enabled, keys := s.Keys.List()
		if !enabled {
			return
		}
		var first time.Time
		for _, k := range keys {
			if k.active(time.Now()) && k.Expires != nil && (first.IsZero() || k.Expires.Before(first)) {
				first = *k.Expires
			}
		}
		if !first.IsZero() {
			expiry = time.NewTimer(time.Until(first))
			expired = expiry.C
		}
	}
	changed := s.Keys.Watch()
	scheduleExpiry()
	defer func() {
		if expiry != nil {
			expiry.Stop()
		}
	}()
	for {
		select {
		case <-s.ctx.Done():
			s.closeExpiredSessions(true)
			return
		case <-changed:
			// Subscribe before reconciliation/callbacks. A second revocation
			// during an owner refresh must not disappear between iterations.
			changed = s.Keys.Watch()
			s.closeExpiredSessions(false)
			if s.OnSlotsChanged != nil {
				_ = s.OnSlotsChanged()
			}
			scheduleExpiry()
		case <-expired:
			s.closeExpiredSessions(false)
			if s.OnSlotsChanged != nil {
				_ = s.OnSlotsChanged()
			}
			scheduleExpiry()
		case v := <-events:
			raw, _ := json.Marshal(v)
			if bytes.Equal(raw, previous) {
				continue
			}
			previous = raw
			for slot := 0; slot < 2; slot++ {
				state := s.callsForSlot(v, slot, "")
				s.Events.Publish("calls.changed", "calls.read", &slot, state)
			}
		}
	}
}
func (s *Service) Slots() []int {
	enabled, keys := s.Keys.List()
	if !enabled {
		return nil
	}
	seen := [2]bool{}
	for _, k := range keys {
		if k.active(time.Now()) && (k.Allows("calls.read") || k.Allows("calls.write")) {
			for _, slot := range k.Slots {
				seen[slot] = true
			}
		}
	}
	out := []int{}
	for slot, v := range seen {
		if v {
			out = append(out, slot)
		}
	}
	return out
}
func (s *Service) closeExpiredSessions(all bool) {
	s.mu.Lock()
	ids := []string{}
	for id, v := range s.sessions {
		if all || !s.Keys.Live(v.Key) {
			ids = append(ids, id)
			delete(s.sessions, id)
		}
	}
	uploads := []string{}
	for id, v := range s.uploads {
		if all || !s.Keys.Live(v.Key) {
			uploads = append(uploads, id)
			delete(s.uploads, id)
		}
	}
	s.mu.Unlock()
	for _, id := range ids {
		_ = s.Web.CloseSession(id)
	}
	for _, id := range uploads {
		_ = s.Mailbox.UploadCancel(id)
	}
}
func (s *Service) ObserveSMS(messages []e5.SMS) {
	s.mu.Lock()
	fresh := []e5.SMS{}
	next := s.lastSMS
	for _, m := range messages {
		if m.Card < 0 || m.Card > 1 {
			continue
		}
		if s.seeded && m.ID > s.lastSMS[m.Card] && m.Direction == "in" {
			fresh = append(fresh, m)
		}
		if m.ID > next[m.Card] {
			next[m.Card] = m.ID
		}
	}
	s.lastSMS = next
	s.seeded = true
	s.mu.Unlock()
	enabled, _ := s.Keys.List()
	if !enabled {
		return
	}
	for _, m := range fresh {
		slot := m.Card
		s.Events.Publish("sms.received", "sms.read", &slot, m)
	}
}
func (s *Service) Notify(kind, id string, slot int) {
	if slot < 0 || slot > 1 {
		return
	}
	scope := "mailbox.read"
	if len(kind) >= 10 && kind[:10] == "recordings" {
		scope = "recordings.read"
	}
	s.Events.Publish(kind, scope, &slot, map[string]any{"id": id, "slot": slot})
}
func (s *Service) callsForSlot(v gateway.LocalState, slot int, keyID string) map[string]any {
	calls := []e5.Call{}
	for _, c := range v.Calls {
		if c.Card != nil && *c.Card == slot {
			calls = append(calls, c)
		}
	}
	var call any
	if v.Call != nil && v.Call.Slot == slot {
		call = map[string]any{"id": v.Call.ID, "slot": slot, "incoming": v.Call.Incoming, "active": v.Call.Active, "local": v.Call.Local}
	}
	return map[string]any{"slot": slot, "ready": v.Ready, "calls": calls, "call": call, "error": v.Error}
}
func (s *Service) Snapshot(k Key) map[string]any {
	result := map[string]any{"api_version": "1", "key_id": k.ID, "scopes": k.Scopes, "slots": k.Slots}
	if k.Allows("status.read") {
		result["running"] = true
		result["voice_ready"] = s.Gateway.LocalSnapshot().Ready
		result["audio_ready"] = s.Gateway.Media != nil && s.Gateway.Media.Ready() == nil
	}
	if k.Allows("calls.read") {
		state := s.Gateway.LocalSnapshot()
		rows := []any{}
		for _, slot := range k.Slots {
			rows = append(rows, s.callsForSlot(state, slot, k.ID))
		}
		result["calls"] = rows
	}
	return result
}
func (s *Service) session(k Key, id string) (sessionOwner, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	v, ok := s.sessions[id]
	if !ok || v.Key.ID != k.ID || v.Key.Revision != k.Revision || !k.Slot(v.Slot) {
		return sessionOwner{}, errors.New("not_found")
	}
	return v, nil
}
func (s *Service) launch(k Key, rid, kind string, slot int, request any, fn func(context.Context) (any, error)) (Operation, error) {
	canonical, e := json.Marshal(request)
	if e != nil {
		return Operation{}, e
	}
	op, fresh, e := s.Ops.Start(k.ID, rid, kind, slot, canonical)
	if e != nil || !fresh {
		return op, e
	}
	if !s.addWorker(func() {
		ctx, cancel := context.WithTimeout(s.ctx, 190*time.Second)
		defer cancel()
		var result any
		var err error
		if !s.Keys.Live(k) {
			err = errors.New("api_key_revoked")
		} else {
			result, err = fn(ctx)
		}
		uncertain := err != nil && (kind == "sms.send" || ctx.Err() != nil)
		completed, _ := s.Ops.Finish(k.ID, op.ID, result, err, uncertain)
		if completed.ID != "" {
			s.Events.PublishFor(k.ID, "operation.completed", operationScope(kind), &slot, completed)
		}
	}) {
		_, _ = s.Ops.Finish(k.ID, op.ID, nil, errors.New("service_stopping"), false)
		return Operation{}, errors.New("service_stopping")
	}
	return op, nil
}
func operationScope(kind string) string {
	if kind == "sms.send" {
		return "sms.write"
	}
	return "calls.write"
}
