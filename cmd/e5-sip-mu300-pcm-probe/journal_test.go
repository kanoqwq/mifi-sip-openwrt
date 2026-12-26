//go:build linux && (arm64 || amd64)

package main

import (
	"encoding/json"
	"errors"
	"os"
	"path/filepath"
	"testing"
)

func TestInterruptedProbeJournalRetainsRecoveryUntilEveryControlRestored(t *testing.T) {
	path := filepath.Join(t.TempDir(), "journal.json")
	j := routeJournal{Card: 3, BootID: "fixture-boot", Controls: []saved{{"agdsp_access_en", "off"}, {"VBC_IIS_MASTER_ENALBE", "0"}}}
	if err := j.save(path); err != nil {
		t.Fatal(err)
	}
	var order []string
	err := j.restore(path, "fixture-boot", func(card int, name, value string) (string, error) {
		if card != 3 {
			t.Fatal(card)
		}
		order = append(order, name)
		if name == "VBC_IIS_MASTER_ENALBE" {
			return "", errors.New("injected write failure")
		}
		return "", nil
	})
	if err == nil || len(order) != 2 || order[0] != "VBC_IIS_MASTER_ENALBE" {
		t.Fatal(err, order)
	}
	raw, err := os.ReadFile(path)
	if err != nil {
		t.Fatal("lost recovery record", err)
	}
	var recovered routeJournal
	if json.Unmarshal(raw, &recovered) != nil {
		t.Fatal("torn recovery record")
	}
	if err = recovered.restore(path, "another-boot", func(int, string, string) (string, error) { t.Fatal("stale record wrote hardware"); return "", nil }); err == nil {
		t.Fatal("accepted stale boot")
	}
	if err = recovered.restore(path, "fixture-boot", func(int, string, string) (string, error) { return "", nil }); err != nil {
		t.Fatal(err)
	}
	if _, err = os.Stat(path); !os.IsNotExist(err) {
		t.Fatal("completed record left behind", err)
	}
}
