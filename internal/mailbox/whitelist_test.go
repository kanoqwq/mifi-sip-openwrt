package mailbox

import (
	"encoding/json"
	"github.com/kanoqwq/e5-sip-gateway/internal/e5"
	"testing"
	"time"
)

func TestGreetingMixDefaultsZeroBoundsAndSaturation(t *testing.T) {
	var legacy SlotSettings
	if err := json.Unmarshal([]byte(`{"enabled":false,"delay":10,"ring_budget":30,"max_seconds":120}`), &legacy); err != nil || legacy.GreetingMixPercent != 5 {
		t.Fatal(legacy, err)
	}
	for _, v := range []int{0, 5, 100} {
		s := Defaults()
		s.Slots[0].GreetingMixPercent = v
		if err := s.Validate(); err != nil {
			t.Fatal(v, err)
		}
	}
	for _, v := range []int{-1, 101} {
		s := Defaults()
		s.Slots[0].GreetingMixPercent = v
		if s.Validate() == nil {
			t.Fatal(v)
		}
	}
	for _, v := range []struct {
		caller, greeting int16
		gain             int
		want             int16
	}{
		{1000, 20000, 0, 1000}, {1000, 20000, 5, 2000}, {-1000, -20000, 5, -2000}, {32000, 32000, 100, 32767}, {-32000, -32000, 100, -32768},
	} {
		if got := mixGreetingSample(v.caller, v.greeting, v.gain); got != v.want {
			t.Fatal(v, got)
		}
	}
	s := testStore(t)
	settings := Defaults()
	settings.Slots[0].GreetingMixPercent = 0
	if err := s.SaveSettings(settings); err != nil {
		t.Fatal(err)
	}
	got, err := s.Settings()
	if err != nil || got.Slots[0].GreetingMixPercent != 0 {
		t.Fatal(got, err)
	}
}

func TestLateCallerIDWhitelistCancelsScheduledAnswer(t *testing.T) {
	store, g, owner, _, controller, _ := controlFixture(t)
	settings := Defaults()
	settings.Slots[0].Enabled = true
	settings.Slots[0].Delay = 1
	settings.Slots[0].Whitelist = []string{"138*"}
	if err := store.SaveSettings(settings); err != nil {
		t.Fatal(err)
	}
	controller.Changed()
	slot := 0
	snapshot := e5.Snapshot{ObserverReady: true, Calls: []e5.Call{{ID: "late-caller", Direction: "incoming", State: "ringing-in", Card: &slot}}}
	owner.mu.Lock()
	owner.snapshot = snapshot
	owner.mu.Unlock()
	g.ObserveCalls(snapshot)
	time.Sleep(100 * time.Millisecond)
	snapshot.Calls[0].Number = "sip:13812345678@ims.example"
	owner.mu.Lock()
	owner.snapshot = snapshot
	owner.mu.Unlock()
	g.ObserveCalls(snapshot)
	time.Sleep(1100 * time.Millisecond)
	owner.mu.Lock()
	defer owner.mu.Unlock()
	if owner.accepted != 0 {
		t.Fatal("whitelisted caller was answered", owner.accepted)
	}
	rows, err := store.List()
	if err != nil || len(rows) != 0 {
		t.Fatal(rows, err)
	}
}

func TestWhitelistNormalizationWholeNumberGlobsAndSlotIsolation(t *testing.T) {
	for _, v := range []struct {
		pattern, number string
		match           bool
	}{
		{"138*", "13812345678", true}, {"138*", "9138123", false}, {"*1234*", "99123488", true},
		{"12?4", "1234", true}, {"12?4", "12334", false}, {"+86138*", "<sip:+8613812345678@ims.example;user=phone>", true},
		{"+86138*", "sip:%2B8613812345678@ims.example", true}, {"12345", "tel:12345", true},
		{"*", "", false}, {"*", "anonymous", false}, {"12345", "12 3-45", true}, {"138*", "+86138123", false},
	} {
		s := SlotSettings{Whitelist: []string{v.pattern}}
		if s.Bypasses(v.number) != v.match {
			t.Fatal(v)
		}
	}
	for _, bad := range []string{"[123]", "abc", "123/45", "", "++1", "1+2"} {
		if validateWhitelist([]string{bad}) == nil {
			t.Fatal(bad)
		}
	}
	s := testStore(t)
	cfg := Defaults()
	cfg.Slots[1].Whitelist = []string{"138*"}
	if err := s.SaveSettings(cfg); err != nil {
		t.Fatal(err)
	}
	got, err := s.Settings()
	if err != nil || !got.Slots[1].Bypasses("138123") || got.Slots[0].Bypasses("138123") {
		t.Fatal(got, err)
	}
}
