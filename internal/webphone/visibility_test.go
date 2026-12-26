package webphone

import (
	"encoding/json"
	"errors"
	"strings"
	"testing"

	"github.com/kanoqwq/e5-sip-gateway/internal/e5"
	"github.com/kanoqwq/e5-sip-gateway/internal/gateway"
	"github.com/kanoqwq/e5-sip-gateway/internal/recordings"
)

func TestAPIDataChannelCannotReadAnotherSlotOrBypassReadPermission(t *testing.T) {
	zero, one := 0, 1
	state := gateway.LocalState{Ready: true, Calls: []e5.Call{{ID: "private-zero", Number: "secret-zero", Card: &zero}, {ID: "allowed-one", Number: "allowed-number", Card: &one}, {ID: "unknown-slot", Number: "unattributed"}}, Call: &gateway.LocalCall{ID: "private-bridge", Slot: 0, Owner: "private-owner"}}
	s := &Session{slot: 1, owner: "own", policy: func(string) error { return nil }}
	got := s.visibleState(state)
	raw, _ := json.Marshal(got)
	if len(got.Calls) != 1 || got.Calls[0].ID != "allowed-one" || got.Call != nil || strings.Contains(string(raw), "secret-zero") || strings.Contains(string(raw), "private-owner") {
		t.Fatal("cross-slot data channel leak", string(raw))
	}
	s.policy = func(method string) error {
		if method == "calls.read" || method == "recordings.read" {
			return errors.New("forbidden")
		}
		return nil
	}
	got = s.visibleState(state)
	if len(got.Calls) != 0 || got.Call != nil {
		t.Fatal("calls.write bypassed calls.read", got)
	}
	state.Call = &gateway.LocalCall{ID: "own-bridge", Slot: 1, Owner: "own", NativeID: "native-private"}
	got = s.visibleState(state)
	if got.Call == nil || got.Call.ID != "own-bridge" || got.Call.Owner != "" || got.Call.NativeID != "" || len(got.Calls) != 0 {
		t.Fatal("own control lifetime or private fields", got)
	}
	if state.Call.Owner != "own" {
		t.Fatal("filter mutated shared snapshot")
	}
	if _, ok := s.visibleRecording(recordings.Status{CallID: "foreign", ID: "private-recording", Active: true}); ok {
		t.Fatal("recording read permission bypass")
	}
	s.callID = "own-bridge"
	s.policy = func(string) error { return nil }
	if _, ok := s.visibleRecording(recordings.Status{CallID: "foreign", ID: "private-recording", Active: true}); ok {
		t.Fatal("another owner recording leaked")
	}
	if got, ok := s.visibleRecording(recordings.Status{CallID: "own-bridge", ID: "own-recording", Active: true}); !ok || got.ID != "own-recording" {
		t.Fatal("own recording hidden")
	}
	if got, ok := s.visibleRecording(recordings.Status{Error: "foreign-failure"}); !ok || got.Error != "" {
		t.Fatal("global recording error disclosed")
	}
	s.policy = nil
	if got := s.visibleState(state); len(got.Calls) != 3 {
		t.Fatal("LuCI device-wide view changed")
	}
}
