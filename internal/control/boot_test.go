package control

import (
	"context"
	"encoding/json"
	"errors"
	"github.com/kanoqwq/e5-sip-gateway/internal/config"
	"os"
	"path/filepath"
	"testing"
)

func TestSavedEnableChoiceAlwaysSynchronizesBootRegistration(t *testing.T) {
	s := Service{ConfigPath: filepath.Join(t.TempDir(), "config.json")}
	cfg := config.Default()
	if err := config.Save(s.ConfigPath, cfg); err != nil {
		t.Fatal(err)
	}
	var events []bool
	s.Boot = func(_ context.Context, on bool) error { events = append(events, on); return nil }
	for _, on := range []bool{true, true, false} {
		request := map[string]any{"enabled": on, "listen": cfg.Listen, "realm": cfg.Realm}
		raw, _ := json.Marshal(request)
		if _, err := s.Invoke("save", raw); err != nil {
			t.Fatal(err)
		}
		saved, _ := config.Load(s.ConfigPath)
		if saved.Enabled != on {
			t.Fatal("choice lost")
		}
	}
	if len(events) != 3 || !events[0] || !events[1] || events[2] {
		t.Fatal(events)
	}
	before, _ := os.ReadFile(s.ConfigPath)
	s.Boot = func(context.Context, bool) error { return errors.New("rc.common failed") }
	raw, _ := json.Marshal(map[string]any{"enabled": true, "listen": cfg.Listen, "realm": cfg.Realm})
	if _, err := s.Invoke("save", raw); err == nil || err.Error() != "service_boot_sync_failed" {
		t.Fatal(err)
	}
	after, _ := os.ReadFile(s.ConfigPath)
	if string(before) != string(after) {
		t.Fatal("failed boot registration reported a saved enable")
	}
}

func TestStartRepairsMissingBootLinkButStopKeepsSavedAutostartChoice(t *testing.T) {
	s := Service{ConfigPath: filepath.Join(t.TempDir(), "config.json")}
	cfg := config.Default()
	cfg.Enabled = true
	if err := config.Save(s.ConfigPath, cfg); err != nil {
		t.Fatal(err)
	}
	var events []string
	s.Boot = func(_ context.Context, on bool) error {
		if !on {
			t.Fatal("disabled by temporary stop")
		}
		events = append(events, "enable")
		return nil
	}
	s.Action = func(_ context.Context, action string) error { events = append(events, action); return nil }
	for _, action := range []string{"start", "stop"} {
		raw, _ := json.Marshal(map[string]string{"action": action})
		if _, err := s.Invoke("service", raw); err != nil {
			t.Fatal(err)
		}
	}
	if len(events) != 3 || events[0] != "enable" || events[1] != "start" || events[2] != "stop" {
		t.Fatal(events)
	}
}
