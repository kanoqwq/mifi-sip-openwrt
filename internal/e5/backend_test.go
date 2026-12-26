package e5

import (
	"context"
	"encoding/json"
	"errors"
	"os"
	"path/filepath"
	"reflect"
	"testing"
	"time"
)

func fixture(t *testing.T) string {
	t.Helper()
	path := filepath.Join(t.TempDir(), "status.json")
	data, _ := json.Marshal(Snapshot{ObserverReady: true, Updated: float64(time.Now().UnixNano()) / 1e9, Calls: []Call{}})
	os.WriteFile(path, data, 0600)
	return path
}

func TestIncomingRejectRequiresCurrentSlotAndRingingState(t *testing.T) {
	path := fixture(t)
	slot := 1
	write := func(state, direction string) {
		raw, _ := json.Marshal(Snapshot{ObserverReady: true, Updated: float64(time.Now().UnixNano()) / 1e9, Calls: []Call{{ID: "17", Card: &slot, State: state, Direction: direction}}})
		if err := os.WriteFile(path, raw, 0600); err != nil {
			t.Fatal(err)
		}
	}
	var commands [][]string
	b := Backend{StatusPath: path, Run: func(_ context.Context, args ...string) ([]byte, error) {
		commands = append(commands, args)
		return nil, nil
	}}
	ctx := context.Background()
	write("ringing-in", "incoming")
	if err := b.RejectIncoming(ctx, "17", 0); err == nil {
		t.Fatal("wrong slot rejected")
	}
	write("active", "incoming")
	if err := b.RejectIncoming(ctx, "17", 1); err == nil {
		t.Fatal("active call rejected")
	}
	write("ringing-out", "outgoing")
	if err := b.RejectIncoming(ctx, "17", 1); err == nil {
		t.Fatal("outgoing call rejected")
	}
	if len(commands) != 0 {
		t.Fatal("invalid notification changed modem")
	}
	write("ringing-in", "incoming")
	if err := b.RejectIncoming(ctx, "17", 1); err != nil {
		t.Fatal(err)
	}
	if len(commands) != 1 || !reflect.DeepEqual(commands[0], []string{"--timeout=15", "-o", "17", "--hangup"}) {
		t.Fatal(commands)
	}
}
func TestDualSIMCallUsesReturnedCallIDOnly(t *testing.T) {
	path := fixture(t)
	calls := [][]string{}
	b := Backend{StatusPath: path, Run: func(_ context.Context, args ...string) ([]byte, error) {
		calls = append(calls, args)
		if len(calls) == 1 {
			return []byte("Successfully created new call: /org/freedesktop/ModemManager1/Call/17"), nil
		}
		return nil, nil
	}}
	id, e := b.Dial(context.Background(), "+8612345", 1)
	if e != nil || id != "17" {
		t.Fatal(id, e)
	}
	if calls[0][3] != "--voice-create-call=number=+8612345,sim-slot=2" || !reflect.DeepEqual(calls[1], []string{"--timeout=15", "-o", "17", "--start"}) {
		t.Fatal(calls)
	}
	before := len(calls)
	if _, e := b.Dial(context.Background(), "123;reboot", 0); e == nil || len(calls) != before {
		t.Fatal("invalid number reached command runner")
	}
}
func TestUnknownStartIsNeverRetried(t *testing.T) {
	calls := 0
	b := Backend{StatusPath: fixture(t), Run: func(_ context.Context, args ...string) ([]byte, error) {
		calls++
		if calls == 1 {
			return []byte("/org/freedesktop/ModemManager1/Call/2"), nil
		}
		return nil, errors.New("timeout")
	}}
	id, e := b.Dial(context.Background(), "12345", 0)
	if e == nil || id != "2" || calls != 2 {
		t.Fatal(id, e, calls)
	}
}
func TestStaleSnapshotAndInvalidDTMF(t *testing.T) {
	path := fixture(t)
	if _, e := ReadSnapshot(path, time.Now().Add(time.Minute)); e == nil {
		t.Fatal("stale observer accepted")
	}
	b := Backend{Run: func(context.Context, ...string) ([]byte, error) { t.Fatal("invalid command executed"); return nil, nil }}
	if b.DTMF(context.Background(), "1", "12") == nil || b.Action(context.Background(), "../1", "accept") == nil {
		t.Fatal("validation missing")
	}
}
