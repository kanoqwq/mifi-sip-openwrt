package openapi

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

func testKeys(t *testing.T) *Keys {
	t.Helper()
	s := &Keys{Path: filepath.Join(t.TempDir(), "api", "keys.json")}
	if e := s.Init(); e != nil {
		t.Fatal(e)
	}
	return s
}
func TestKeysAreScopedHashedRevocableAndDisabledByDefault(t *testing.T) {
	s := testKeys(t)
	k, token, e := s.Create(Key{Name: "fixture", Scopes: []string{"events.read", "sms.read"}, Slots: []int{1}})
	if e != nil {
		t.Fatal(e)
	}
	if _, e = s.Authenticate(token); e == nil {
		t.Fatal("API enabled by creating a key")
	}
	if e = s.Enable(true); e != nil {
		t.Fatal(e)
	}
	p, e := s.Authenticate(token)
	if e != nil || !p.Slot(1) || p.Slot(0) || !p.Allows("sms.read") || p.Allows("sms.write") {
		t.Fatal("incorrect grants", e)
	}
	raw, e := os.ReadFile(s.Path)
	if e != nil || strings.Contains(string(raw), token) {
		t.Fatal("plaintext key persisted")
	}
	info, _ := os.Stat(s.Path)
	if info.Mode().Perm() != 0600 {
		t.Fatal("key metadata is public")
	}
	_, list := s.List()
	if len(list) != 1 || list[0].Hash != "" || list[0].LastUsed == nil {
		t.Fatal("unsafe list or missing runtime usage")
	}
	watch := s.Watch()
	_, replacement, e := s.Rotate(k.ID)
	if e != nil {
		t.Fatal(e)
	}
	select {
	case <-watch:
	default:
		t.Fatal("rotation did not wake listeners")
	}
	if s.Live(p) {
		t.Fatal("old principal survived rotation")
	}
	if _, e = s.Authenticate(token); e == nil {
		t.Fatal("old token accepted")
	}
	if _, e = s.Authenticate(replacement); e != nil {
		t.Fatal(e)
	}
	fresh := &Keys{Path: s.Path}
	if e = fresh.Init(); e != nil {
		t.Fatal(e)
	}
	if _, e = fresh.Authenticate(replacement); e != nil {
		t.Fatal("key lost after restart", e)
	}
	if e = s.Update(k.ID, false); e != nil {
		t.Fatal(e)
	}
	if _, e = s.Authenticate(replacement); e == nil {
		t.Fatal("disabled key accepted")
	}
	if e = s.Delete(k.ID); e != nil {
		t.Fatal(e)
	}
	past := time.Now().Add(-time.Second)
	if _, _, e = s.Create(Key{Name: "expired", Scopes: []string{"status.read"}, Slots: []int{0}, Expires: &past}); e == nil {
		t.Fatal("expired key accepted")
	}
}
func TestOperationIntentPreventsRetriesAndRecoversUncertainAfterRestart(t *testing.T) {
	s := &Operations{Root: filepath.Join(t.TempDir(), "ops")}
	if e := s.Init(); e != nil {
		t.Fatal(e)
	}
	owner := strings.Repeat("a", 32)
	op, fresh, e := s.Start(owner, "fixture-request-1", "sms.send", 1, []byte(`{"text":"hi"}`))
	if e != nil || !fresh {
		t.Fatal(e)
	}
	if again, new, e := s.Start(owner, "fixture-request-1", "sms.send", 1, []byte(`{"text":"hi"}`)); e != nil || new || again.ID != op.ID {
		t.Fatal("duplicate intent", e)
	}
	if _, _, e = s.Start(owner, "fixture-request-1", "sms.send", 1, []byte(`{"text":"different"}`)); e == nil {
		t.Fatal("conflicting request accepted")
	}
	if _, e = s.Get(strings.Repeat("b", 32), op.ID); e == nil {
		t.Fatal("another key read operation")
	}
	restarted := &Operations{Root: s.Root}
	if e = restarted.Init(); e != nil {
		t.Fatal(e)
	}
	if value, e := restarted.Get(owner, op.ID); e != nil || value.State != "uncertain" {
		t.Fatal(value, e)
	}
	if _, fresh, e = restarted.Start(owner, "fixture-request-1", "sms.send", 1, []byte(`{"text":"hi"}`)); e != nil || fresh {
		t.Fatal("uncertain submission repeated", e)
	}
}
func TestEventReplayGapAndScopeIsolation(t *testing.T) {
	b, e := NewBroker()
	if e != nil {
		t.Fatal(e)
	}
	slot := 1
	b.Publish("sms.received", "sms.read", &slot, map[string]int{"id": 1})
	first := b.ring[0].ID
	b.Publish("sms.received", "sms.read", &slot, map[string]int{"id": 2})
	replay, ch, cancel, reset, e := b.Subscribe(first)
	if e != nil || reset || len(replay) != 1 {
		t.Fatal(e)
	}
	defer cancel()
	k := Key{Scopes: []string{"events.read", "sms.read"}, Slots: []int{0}}
	if eventAllowed(k, replay[0]) {
		t.Fatal("wrong slot event visible")
	}
	k.ID = "a"
	k.Scopes = []string{"events.read", "sms.write"}
	k.Slots = []int{1}
	target := Event{TargetKey: "b", Scope: "sms.write", Slot: &slot}
	if eventAllowed(k, target) {
		t.Fatal("operation event leaked across keys")
	}
	target.TargetKey = "a"
	if !eventAllowed(k, target) {
		t.Fatal("own operation hidden")
	}
	k.Scopes = []string{"events.read", "sms.read"}
	if !eventAllowed(k, replay[0]) {
		t.Fatal("correct slot hidden")
	}
	k.Scopes = []string{"events.read"}
	if eventAllowed(k, replay[0]) {
		t.Fatal("events.read bypassed data scope")
	}
	b.Publish("call.changed", "calls.read", &slot, map[string]bool{"active": true})
	if (<-ch).Type != "call.changed" {
		t.Fatal("live event missing")
	}
	for i := 0; i < 520; i++ {
		b.Publish("sms.received", "sms.read", &slot, i)
	}
	_, _, stop, gap, e := b.Subscribe(first)
	if e != nil || !gap {
		t.Fatal("lost history not reported", e)
	}
	stop()
}
