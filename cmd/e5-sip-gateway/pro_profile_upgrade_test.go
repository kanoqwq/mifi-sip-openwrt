package main

import (
	"encoding/json"
	"os"
	"path/filepath"
	"testing"
)

func TestOnlyAcceptedUnchangedU30TrialProfileIsMigrated(t *testing.T) {
	raw, err := os.ReadFile("../../openwrt/root/usr/share/e5-sip/media/u30pro.json")
	if err != nil {
		t.Fatal(err)
	}
	for _, scenario := range []string{"legacy-default", "custom-route", "different-evidence", "already-accepted", "f50pro"} {
		t.Run(scenario, func(t *testing.T) {
			dir := t.TempDir()
			var old map[string]any
			_ = json.Unmarshal(raw, &old)
			old["validated"] = false
			old["evidence"] = "U30 Pro DSP handshake and native PCM verified 2026-11-09; Linphone end-to-end acceptance pending"
			switch scenario {
			case "custom-route":
				old["capture_rate"] = float64(16000)
			case "different-evidence":
				old["evidence"] = "user profile pending validation"
			case "already-accepted":
				old["validated"] = true
			case "f50pro":
				old["model"] = "f50pro"
			}
			before, _ := json.Marshal(old)
			path := filepath.Join(dir, "media.json")
			_ = os.WriteFile(path, before, 0600)
			if err := upgradeAcceptedProProfile(dir, raw); err != nil {
				t.Fatal(err)
			}
			after, _ := os.ReadFile(path)
			if scenario == "legacy-default" {
				if string(after) != string(raw) {
					t.Fatal("accepted template not installed")
				}
				if err := upgradeAcceptedProProfile(dir, raw); err != nil {
					t.Fatal("not idempotent", err)
				}
			} else if string(after) != string(before) {
				t.Fatal("custom or other model profile overwritten")
			}
		})
	}
}
