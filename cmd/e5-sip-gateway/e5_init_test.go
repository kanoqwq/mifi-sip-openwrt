package main

import (
	"encoding/json"
	"os"
	"path/filepath"
	"sync"
	"testing"
)

func TestE5ProfileInitialization(t *testing.T) {
	template, err := os.ReadFile("../../openwrt/root/usr/share/e5-sip/media/t551m.json")
	if err != nil {
		t.Fatal(err)
	}
	for _, scenario := range []string{"install", "preserve", "other-model", "no-model", "wrong-board", "similar-board", "unvalidated", "wrong-template-model", "concurrent"} {
		t.Run(scenario, func(t *testing.T) {
			root := t.TempDir()
			dir := filepath.Join(root, "config")
			profiles := filepath.Join(root, "profiles")
			model := filepath.Join(root, "model")
			board := filepath.Join(root, "compatible")
			write := func(path string, data []byte) {
				t.Helper()
				if err := os.WriteFile(path, data, 0600); err != nil {
					t.Fatal(err)
				}
			}
			if err := os.Mkdir(profiles, 0700); err != nil {
				t.Fatal(err)
			}
			write(model, []byte("t551m\n"))
			write(board, []byte("sprd,ums512-base\x00sprd,ums9621\x00"))
			raw := append([]byte(nil), template...)
			switch scenario {
			case "preserve":
				if err := os.Mkdir(dir, 0700); err != nil {
					t.Fatal(err)
				}
				write(filepath.Join(dir, "media.json"), []byte("user profile retained"))
			case "other-model":
				write(model, []byte("yuanhang41s"))
			case "no-model":
				if err := os.Remove(model); err != nil {
					t.Fatal(err)
				}
			case "wrong-board":
				write(board, []byte("sprd,ums9620\x00"))
			case "similar-board":
				write(board, []byte("sprd,ums96210\x00"))
			case "unvalidated", "wrong-template-model":
				var p map[string]any
				if err := json.Unmarshal(raw, &p); err != nil {
					t.Fatal(err)
				}
				if scenario == "unvalidated" {
					p["validated"] = false
				} else {
					p["model"] = "yuanhang41s"
				}
				raw, err = json.Marshal(p)
				if err != nil {
					t.Fatal(err)
				}
			}
			write(filepath.Join(profiles, "t551m.json"), raw)
			initialize := func() error { return initE5ProfileFrom(dir, model, board, profiles) }
			var initErr error
			if scenario == "concurrent" {
				var wg sync.WaitGroup
				errors := make(chan error, 8)
				for i := 0; i < 8; i++ {
					wg.Add(1)
					go func() { defer wg.Done(); errors <- initialize() }()
				}
				wg.Wait()
				close(errors)
				for e := range errors {
					if e != nil {
						t.Fatal(e)
					}
				}
			} else {
				initErr = initialize()
			}
			wantError := scenario == "wrong-board" || scenario == "similar-board" || scenario == "unvalidated" || scenario == "wrong-template-model"
			if (initErr != nil) != wantError {
				t.Fatalf("initialization error: %v", initErr)
			}
			actual, readErr := os.ReadFile(filepath.Join(dir, "media.json"))
			if wantError || scenario == "other-model" || scenario == "no-model" {
				if !os.IsNotExist(readErr) {
					t.Fatalf("unexpected destination: %v", readErr)
				}
			} else if scenario == "preserve" {
				if readErr != nil || string(actual) != "user profile retained" {
					t.Fatal("existing profile changed")
				}
			} else {
				if readErr != nil || string(actual) != string(template) {
					t.Fatal("incomplete or wrong installed template")
				}
				info, err := os.Stat(filepath.Join(dir, "media.json"))
				if err != nil || info.Mode().Perm() != 0600 {
					t.Fatal("profile is not private")
				}
				left, err := filepath.Glob(filepath.Join(dir, ".media-*"))
				if err != nil || len(left) != 0 {
					t.Fatal("temporary profiles left behind")
				}
			}
		})
	}
}
