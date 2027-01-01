package main

import (
	"bytes"
	"encoding/json"
	"os"
	"path/filepath"
	"testing"

	"github.com/kanoqwq/e5-sip-gateway/internal/media"
)

func TestMU300InstallsDefaultForAnyModelAndRetainsIt(t *testing.T) {
	dir := t.TempDir()
	const model = "future-mu300-label"
	if err := initMU300Profile(dir, model); err != nil {
		t.Fatal(err)
	}
	path := filepath.Join(dir, "media.json")
	raw, err := os.ReadFile(path)
	if err != nil {
		t.Fatal(err)
	}
	var current media.Profile
	if err := json.Unmarshal(raw, &current); err != nil {
		t.Fatal(err)
	}
	if current.Backend != "mu300" || current.Model != model {
		t.Fatal("incorrect default profile", current)
	}
	current.Validated = false
	current.Evidence = ""
	before, err := json.Marshal(current)
	if err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(path, before, 0600); err != nil {
		t.Fatal(err)
	}
	if err := initMU300Profile(dir, "v50"); err != nil {
		t.Fatal(err)
	}
	after, err := os.ReadFile(path)
	if err != nil || !bytes.Equal(before, after) {
		t.Fatalf("existing profile changed: %s (%v)", after, err)
	}
}

func TestMU300InitKeepsCustomMetadataAndExplicitProfileOverrides(t *testing.T) {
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
