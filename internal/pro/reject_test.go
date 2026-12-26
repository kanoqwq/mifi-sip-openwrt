package pro

import (
	"context"
	"strings"
	"testing"
)

func TestExplicitIncomingRejectPinsSlotAndCannotHangupAnotherCall(t *testing.T) {
	for _, slot := range []int{0, 1} {
		m := &modemFixture{failSIM: -1}
		m.calls[slot] = []Call{{Index: 1, SIM: slot, Direction: "incoming", State: "ringing-in", Number: "12345"}}
		b := fixtureBackend(t, m)
		ctx := context.Background()
		if err := b.Refresh(ctx); err != nil {
			t.Fatal(err)
		}
		snapshot, _ := b.Snapshot()
		id := snapshot.Calls[0].ID
		if err := b.RejectIncoming(ctx, id, 1-slot); err == nil {
			t.Fatal("rejection crossed slots")
		}
		if len(m.calls[slot]) != 1 {
			t.Fatal("wrong slot terminated a call")
		}
		m.calls[slot][0].State = "active"
		if err := b.RejectIncoming(ctx, id, slot); err == nil {
			t.Fatal("rejected an answered call")
		}
		m.calls[slot][0].State = "ringing-in"
		m.callMode = 3
		if err := b.RejectIncoming(ctx, id, slot); err != nil {
			t.Fatal(err)
		}
		if len(m.calls[slot]) != 0 || b.owned != "" {
			t.Fatal("rejection left a call or ownership behind")
		}
		for _, cmd := range m.commands {
			if strings.HasSuffix(cmd, ";+CHUP") && !strings.HasPrefix(cmd, []string{"AT+SPACTCARD=0;", "AT+SPACTCARD=1;"}[slot]) {
				t.Fatal("CHUP crossed owner")
			}
		}
		if err := b.RejectIncoming(ctx, id, slot); err == nil {
			t.Fatal("stale call ID accepted")
		}
	}
}

func TestRejectDoesNotCHUPAmbiguousCalls(t *testing.T) {
	m := &modemFixture{failSIM: -1}
	m.calls[0] = []Call{{Index: 1, SIM: 0, Direction: "incoming", State: "waiting"}, {Index: 2, SIM: 0, Direction: "outgoing", State: "active"}}
	b := fixtureBackend(t, m)
	ctx := context.Background()
	_ = b.Refresh(ctx)
	snapshot, _ := b.Snapshot()
	for _, call := range snapshot.Calls {
		if call.Direction == "incoming" {
			if err := b.RejectIncoming(ctx, call.ID, 0); err == nil {
				t.Fatal("CHUP would end a separate active call")
			}
		}
	}
	for _, cmd := range m.commands {
		if strings.HasSuffix(cmd, ";+CHUP") {
			t.Fatal("sent ambiguous hangup")
		}
	}
}
