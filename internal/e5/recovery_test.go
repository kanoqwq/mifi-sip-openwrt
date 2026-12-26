package e5

import (
	"context"
	"encoding/json"
	"os"
	"path/filepath"
	"testing"
	"time"
)

func TestCallRecoveryChecksOwnerSIMNumberAndExactID(t *testing.T) {
	for _, test := range []struct {
		name       string
		owner      string
		sim        int
		number     string
		wantAction bool
		wantError  bool
	}{
		{"owned", "boot|bus|mm", 1, "12345", true, false}, {"modem-restarted", "other", 1, "12345", false, false}, {"wrong-sim", "boot|bus|mm", 0, "12345", false, true}, {"reused-id", "boot|bus|mm", 1, "54321", false, true},
	} {
		t.Run(test.name, func(t *testing.T) {
			dir := t.TempDir()
			j := &CallJournal{Path: filepath.Join(dir, "owned.json"), Identity: func(context.Context) (string, error) { return "boot|bus|mm", nil }}
			if err := j.Claim(context.Background(), "42", "12345", 1); err != nil {
				t.Fatal(err)
			}
			j.Identity = func(context.Context) (string, error) { return test.owner, nil }
			path := filepath.Join(dir, "status.json")
			data, _ := json.Marshal(Snapshot{ObserverReady: true, Updated: float64(time.Now().UnixNano()) / 1e9, Calls: []Call{{ID: "42", Card: &test.sim, Number: test.number, State: "active"}}})
			os.WriteFile(path, data, 0600)
			acted := false
			b := Backend{StatusPath: path, Journal: j, Run: func(_ context.Context, args ...string) ([]byte, error) {
				acted = true
				if len(args) != 4 || args[2] != "42" || args[3] != "--hangup" {
					t.Fatal(args)
				}
				return nil, nil
			}}
			err := b.Recover(context.Background())
			if (err != nil) != test.wantError || acted != test.wantAction {
				t.Fatal(acted, err)
			}
		})
	}
}
func TestClaimMustPersistBeforeModemStart(t *testing.T) {
	ctx := context.Background()
	j := &CallJournal{Path: filepath.Join(t.TempDir(), "owned.json"), Identity: func(context.Context) (string, error) { return "owner", nil }}
	count := 0
	b := Backend{StatusPath: fixture(t), Journal: j, Run: func(_ context.Context, args ...string) ([]byte, error) {
		count++
		if count == 1 {
			return []byte("/org/freedesktop/ModemManager1/Call/7"), nil
		}
		if _, err := os.Stat(j.Path); err != nil {
			t.Fatal("modem started before journal was saved")
		}
		return nil, nil
	}}
	if id, err := b.Dial(ctx, "12345", 0); err != nil || id != "7" {
		t.Fatal(id, err)
	}
}
