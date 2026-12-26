package phonebook

import (
	"encoding/json"
	"fmt"
	"os"
	"path/filepath"
	"sync"
	"testing"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/e5"
)

func fixture(t *testing.T) *Store {
	t.Helper()
	s, err := Open(filepath.Join(t.TempDir(), "phonebook.json"))
	if err != nil {
		t.Fatal(err)
	}
	return s
}
func observe(s *Store, slot int, state, direction string) e5.Snapshot {
	return e5.Snapshot{ObserverReady: true, Calls: []e5.Call{{ID: "fixture", Card: &slot, Number: "<sip:+123456@fixture.test>", State: state, Direction: direction}}}
}
func rows(t *testing.T, s *Store) []Call {
	t.Helper()
	v, err := s.List("history", "", 0)
	if err != nil {
		t.Fatal(err)
	}
	return v["entries"].([]Call)
}

func TestTelephoneNormalization(t *testing.T) {
	for input, want := range map[string]string{" sip:+12345@server:5060;user=phone ": "+12345", "\"Name\" <sips:12345@host>": "12345", "tel:+1 (234) 567-890;ext=5": "+1234567890", "sip:alice@12345": "", "<img src=x>": "", "123\n456": "123456", "12345;foo=9": "12345"} {
		if got := Number(input); got != want {
			t.Errorf("Number(%q)=%q; want %q", input, got, want)
		}
	}
}
func TestContactPersistencePaginationAndDuplicate(t *testing.T) {
	s := fixture(t)
	for i := 0; i < 31; i++ {
		if _, err := s.Save(Contact{Name: fmt.Sprintf("Contact %02d", i), Number: fmt.Sprintf("1234%03d", i)}); err != nil {
			t.Fatal(err)
		}
	}
	c, err := s.Save(Contact{Name: "张三", Number: "sip:+987654@fixture.test", Note: "fixture\n第二行备注"})
	if err != nil {
		t.Fatal(err)
	}
	if _, err = s.Save(Contact{Name: "Other", Number: "+987654"}); err == nil {
		t.Fatal("duplicate accepted")
	}
	v, err := s.List("contacts", "", 25)
	if err != nil || v["total"] != 32 || len(v["entries"].([]Contact)) != 7 {
		t.Fatal(v, err)
	}
	v, err = s.List("contacts", "张三", 0)
	if err != nil || v["total"] != 1 {
		t.Fatal(v, err)
	}
	c.Name = "李四"
	if _, err = s.Save(c); err != nil {
		t.Fatal(err)
	}
	reopened, err := Open(s.path)
	if err != nil {
		t.Fatal(err)
	}
	v, _ = reopened.List("contacts", "李四", 0)
	if v["total"] != 1 {
		t.Fatal(v)
	}
	info, err := os.Stat(s.path)
	if err != nil || info.Mode().Perm() != 0600 {
		t.Fatal(info, err)
	}
	if err = s.Delete("contacts", c.ID); err != nil {
		t.Fatal(err)
	}
	if _, err = s.Save(c); err == nil {
		t.Fatal("edit silently recreated deleted contact")
	}
	for _, bad := range []Contact{{Name: "", Number: "12345"}, {Name: "invalid", Number: "abc"}, {ID: "../escape", Name: "invalid", Number: "12345"}} {
		if _, err = s.Save(bad); err == nil {
			t.Fatal("invalid accepted", bad)
		}
	}
}
func TestCallLifecycleUsesEventsAndAnsweredDuration(t *testing.T) {
	s := fixture(t)
	now := time.Date(2026, 11, 23, 0, 0, 0, 0, time.UTC)
	s.Now = func() time.Time { return now }
	if _, err := s.Save(Contact{Name: "Known caller", Number: "+123456"}); err != nil {
		t.Fatal(err)
	}
	if err := s.Observe(observe(s, 1, "ringing-in", "incoming")); err != nil {
		t.Fatal(err)
	}
	now = now.Add(5 * time.Second)
	if err := s.Observe(observe(s, 1, "active", "incoming")); err != nil {
		t.Fatal(err)
	}
	if err := s.Observe(e5.Snapshot{}); err != nil {
		t.Fatal(err)
	} // Failed observation must not finish a call.
	if got := rows(t, s); len(got) != 1 || got[0].Ended != nil || got[0].Name != "Known caller" || *got[0].Slot != 1 {
		t.Fatal(got)
	}
	before, _ := os.ReadFile(s.path)
	for range 20 {
		if err := s.Observe(observe(s, 1, "active", "incoming")); err != nil {
			t.Fatal(err)
		}
	}
	after, _ := os.ReadFile(s.path)
	if string(before) != string(after) {
		t.Fatal("duplicate events rewrote data")
	}
	now = now.Add(42 * time.Second)
	if err := s.Observe(e5.Snapshot{ObserverReady: true}); err != nil {
		t.Fatal(err)
	}
	if got := rows(t, s); len(got) != 1 || got[0].Seconds != 42 || got[0].Result != "answered" {
		t.Fatal(got)
	}
	if err := s.Observe(observe(s, 1, "terminated", "incoming")); err != nil {
		t.Fatal(err)
	}
	if len(rows(t, s)) != 1 {
		t.Fatal("duplicate terminal event")
	}
}
func TestMissedOutgoingUnknownSlotAndRestart(t *testing.T) {
	s := fixture(t)
	if err := s.Observe(observe(s, 0, "ringing-in", "incoming")); err != nil {
		t.Fatal(err)
	}
	if err := s.Observe(observe(s, 0, "terminated", "incoming")); err != nil {
		t.Fatal(err)
	}
	if rows(t, s)[0].Result != "missed" {
		t.Fatal(rows(t, s))
	}
	v := observe(s, 1, "dialing", "outgoing")
	v.Calls[0].Card = nil
	if err := s.Observe(v); err != nil {
		t.Fatal(err)
	}
	if got := rows(t, s); got[0].Slot != nil {
		t.Fatal("invented slot", got)
	}
	v.Calls[0].State = "active"
	if err := s.Observe(v); err != nil {
		t.Fatal(err)
	}
	active := rows(t, s)[0]
	if err := s.Delete("history", active.ID); err == nil {
		t.Fatal("deleted active call")
	}
	if err := s.Clear(); err != nil {
		t.Fatal(err)
	}
	if len(rows(t, s)) != 1 {
		t.Fatal("clear lost ongoing call")
	}
	restarted, err := Open(s.path)
	if err != nil {
		t.Fatal(err)
	}
	got := rows(t, restarted)
	if got[0].Result != "interrupted" || got[0].Ended == nil || got[0].Seconds != 0 {
		t.Fatal(got)
	}
	if err = restarted.Clear(); err != nil || len(rows(t, restarted)) != 0 {
		t.Fatal(err)
	}
}
func TestInternalCallsAndRetention(t *testing.T) {
	s := fixture(t)
	now := time.Now()
	s.Now = func() time.Time { return now }
	for _, state := range []string{"ringing", "active", "terminated", "terminated"} {
		if err := s.Internal("internal-fixture", "alice", "bob", state); err != nil {
			t.Fatal(err)
		}
		now = now.Add(time.Second)
	}
	got := rows(t, s)
	if len(got) != 1 || got[0].Slot != nil || got[0].Result != "answered" || got[0].Kind != "internal" || got[0].Peer != "bob" {
		t.Fatal(got)
	}
	d := document{Calls: []Call{{ID: "active"}}}
	for i := 0; i < MaxCalls+2; i++ {
		end := now
		d.Calls = append(d.Calls, Call{ID: fmt.Sprint(i), Ended: &end})
	}
	trim(&d)
	if len(d.Calls) != MaxCalls || d.Calls[0].ID != "active" {
		t.Fatal("retention removed active call")
	}
}
func TestStorageFaultKeepsStateAndCorruption(t *testing.T) {
	s := fixture(t)
	c, err := s.Save(Contact{Name: "Keep", Number: "12345"})
	if err != nil {
		t.Fatal(err)
	}
	original, _ := os.ReadFile(s.path)
	savedPath := s.path
	s.path = filepath.Dir(savedPath)
	c.Name = "Lost"
	if _, err = s.Save(c); err == nil {
		t.Fatal("write unexpectedly succeeded")
	}
	if err = s.Observe(observe(s, 0, "ringing-in", "incoming")); err == nil {
		t.Fatal("history write unexpectedly succeeded")
	}
	v, err := s.List("history", "", 0)
	if err != nil || v["warning"] != "call_history_write_failed" {
		t.Fatal("history fault not visible", v, err)
	}
	s.path = savedPath
	v, _ = s.List("contacts", "Keep", 0)
	if v["total"] != 1 {
		t.Fatal("failed save changed state")
	}
	if got, _ := os.ReadFile(savedPath); string(got) != string(original) {
		t.Fatal("failed save changed disk")
	}
	if err = os.WriteFile(savedPath, []byte("corrupt fixture"), 0600); err != nil {
		t.Fatal(err)
	}
	if _, err = Open(savedPath); err == nil {
		t.Fatal("corruption overwritten")
	}
	if raw, _ := os.ReadFile(savedPath); string(raw) != "corrupt fixture" {
		t.Fatal("corrupt data discarded")
	}
}
func TestConcurrentEditingListingAndCallEvents(t *testing.T) {
	s := fixture(t)
	var wg sync.WaitGroup
	for i := range 12 {
		wg.Add(1)
		go func(i int) {
			defer wg.Done()
			for j := range 5 {
				_, err := s.Save(Contact{Name: fmt.Sprintf("Contact %d/%d", i, j), Number: fmt.Sprintf("123%03d%03d", i, j)})
				if err != nil {
					t.Error(err)
				}
				if _, err = s.List("history", "", 0); err != nil {
					t.Error(err)
				}
			}
		}(i)
	}
	wg.Add(1)
	go func() {
		defer wg.Done()
		for _, state := range []string{"ringing-in", "active", "terminated"} {
			if err := s.Observe(observe(s, 1, state, "incoming")); err != nil {
				t.Error(err)
			}
		}
	}()
	wg.Wait()
	raw, err := os.ReadFile(s.path)
	var d document
	if err != nil || json.Unmarshal(raw, &d) != nil || len(d.Contacts) != 60 || len(d.Calls) != 1 {
		t.Fatal("concurrent updates lost", err)
	}
}
