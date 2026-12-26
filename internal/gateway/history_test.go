package gateway

import (
	"path/filepath"
	"testing"

	"github.com/kanoqwq/e5-sip-gateway/internal/config"
	"github.com/kanoqwq/e5-sip-gateway/internal/e5"
	"github.com/kanoqwq/e5-sip-gateway/internal/phonebook"
)

func TestNativeHistoryWithoutCallOrMediaOwnership(t *testing.T) {
	s, err := New(config.Default())
	if err != nil {
		t.Fatal(err)
	}
	defer s.Close()
	s.Phonebook, err = phonebook.Open(filepath.Join(t.TempDir(), "phonebook.json"))
	if err != nil {
		t.Fatal(err)
	}
	slot := 1
	snapshot := e5.Snapshot{ObserverReady: true, Calls: []e5.Call{{ID: "owner-fixture", Direction: "incoming", State: "ringing-in", Card: &slot, Number: "12345"}}}
	s.ObserveCalls(snapshot)
	s.ObserveCalls(e5.Snapshot{})
	s.ObserveCalls(e5.Snapshot{ObserverReady: true})
	value, err := s.Phonebook.List("history", "", 0)
	if err != nil {
		t.Fatal(err)
	}
	rows := value["entries"].([]phonebook.Call)
	if len(rows) != 1 || rows[0].Result != "missed" || rows[0].Slot == nil || *rows[0].Slot != 1 {
		t.Fatal(rows)
	}
	if s.call != nil {
		t.Fatal("history acquired or controlled a call")
	}
}
func TestInternalHistoryFollowsExistingDialogTransitions(t *testing.T) {
	s, err := New(config.Default())
	if err != nil {
		t.Fatal(err)
	}
	defer s.Close()
	s.Phonebook, err = phonebook.Open(filepath.Join(t.TempDir(), "phonebook.json"))
	if err != nil {
		t.Fatal(err)
	}
	d := &extensionDialog{id: "fixture", routeID: "fixture-key", caller: Registration{Username: "alice"}, callee: Registration{Username: "bob"}, tx: map[string]*extensionTransaction{}}
	s.mu.Lock()
	s.extensions = map[string]*extensionDialog{d.id: d}
	s.signalLocked()
	d.established = true
	s.signalLocked()
	s.removeExtensionLocked(d)
	s.mu.Unlock()
	value, err := s.Phonebook.List("history", "", 0)
	if err != nil {
		t.Fatal(err)
	}
	rows := value["entries"].([]phonebook.Call)
	if len(rows) != 1 || rows[0].Result != "answered" || rows[0].Kind != "internal" || rows[0].Slot != nil {
		t.Fatal(rows)
	}
}
