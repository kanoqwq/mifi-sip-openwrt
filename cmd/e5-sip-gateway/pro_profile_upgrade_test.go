package main

import (
	"os"
	"path/filepath"
	"testing"
)

func TestProInitKeepsExistingProfileRegardlessOfAcceptanceMetadata(t *testing.T) {
	for _, before := range []string{
		`{"model":"u30pro","validated":false}`,
		`{"model":"f50pro","validated":false,"evidence":""}`,
		`{"model":"f50pro","validated":true,"custom_setting":"preserve"}`,
	} {
		dir := t.TempDir()
		path := filepath.Join(dir, "media.json")
		if err := os.WriteFile(path, []byte(before), 0400); err != nil {
			t.Fatal(err)
		}
		if err := initProProfile(dir); err != nil {
			t.Fatal(err)
		}
		after, err := os.ReadFile(path)
		if err != nil || string(after) != before {
			t.Fatalf("existing profile changed: %s (%v)", after, err)
		}
	}
}
