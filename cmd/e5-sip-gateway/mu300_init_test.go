package main

import (
	"bytes"
	"encoding/json"
	"os"
	"path/filepath"
	"testing"

	"github.com/kanoqwq/e5-sip-gateway/internal/media"
)

func TestMU300DefaultMigrationAcceptsSharedBackendWithoutModelAllowlist(t *testing.T) {
	dir := t.TempDir()
	p := media.MU300Profile("f50")
	p.Validated = false
	p.Evidence = "F50 plugin-owned DSP and simultaneous 16k uplink/48k stereo dump measured 2026-11-18; end-to-end speech pending"
	old, _ := json.Marshal(p)
	path := filepath.Join(dir, "media.json")
	os.WriteFile(path, old, 0600)
	if err := initMU300Profile(dir, "v50"); err != nil {
		t.Fatal(err)
	}
	raw, _ := os.ReadFile(path)
	var current media.Profile
	json.Unmarshal(raw, &current)
	if !current.Validated || current.Backend != "mu300" || current.Model != "v50" {
		t.Fatal("model label became an acceptance gate", current)
	}
	for _, model := range []string{"f50", "u30air", "v50", "future-mu300-label"} {
		if !media.MU300Profile(model).Validated {
			t.Fatal("model allowlist", model)
		}
	}
}

func TestMU300MigrationKeepsCustomMetadataAndExplicitProfileOverrides(t *testing.T) {
	dir := t.TempDir()
	p := media.MU300Profile("f50")
	p.Validated = false
	p.Evidence = "F50 plugin-owned DSP and simultaneous 16k uplink/48k stereo dump measured 2026-11-18; end-to-end speech pending"
	raw, _ := json.Marshal(p)
	var customized map[string]any
	json.Unmarshal(raw, &customized)
	customized["operator_note"] = "preserve me"
	raw, _ = json.Marshal(customized)
	path := filepath.Join(dir, "media.json")
	os.WriteFile(path, raw, 0600)
	if err := initMU300Profile(dir, "f50"); err != nil {
		t.Fatal(err)
	}
	after, _ := os.ReadFile(path)
	if !bytes.Equal(raw, after) {
		t.Fatal("customized profile overwritten")
	}
}
