package recordings

import (
	"context"
	"github.com/kanoqwq/e5-sip-gateway/internal/mailbox"
	"os"
	"path/filepath"
	"testing"
	"time"
)

func TestAutomaticRecordingPersistenceManualStopAndNoRestart(t *testing.T) {
	m, id, _ := setup(t)
	if m.Status().Automatic || m.Status().Active {
		t.Fatal("automatic recording must default off")
	}
	if err := m.SaveSettings(Settings{Automatic: true}); err != nil {
		t.Fatal(err)
	}
	wait(t, func() bool { return m.Status().Active })
	m.Tap(1, true, []int16{2000, 4000}, mailbox.SampleRate)
	m.Tap(1, false, []int16{1000, -2000}, mailbox.SampleRate)
	if err := m.Stop(id, ""); err != nil {
		t.Fatal(err)
	}
	if err := m.SaveSettings(Settings{Automatic: true}); err != nil {
		t.Fatal(err)
	}
	time.Sleep(30 * time.Millisecond)
	if m.Status().Active {
		t.Fatal("manual stop restarted recording during same call")
	}
	rows, err := m.Store.List()
	if err != nil || len(rows) != 1 || rows[0].Seconds <= 0 {
		t.Fatal(rows, err)
	}
	fresh := &Manager{Store: m.Store, Gateway: m.Gateway}
	if err := fresh.Init(); err != nil || !fresh.Status().Automatic {
		t.Fatal(fresh.Status(), err)
	}
	info, err := os.Stat(filepath.Join(m.Store.Root, "recording-settings.json"))
	if err != nil || info.Mode().Perm() != 0600 {
		t.Fatal(info, err)
	}
	if err := fresh.SaveSettings(Settings{}); err != nil {
		t.Fatal(err)
	}
	again := &Manager{Store: m.Store, Gateway: m.Gateway}
	if err := again.Init(); err != nil || again.Status().Automatic {
		t.Fatal(again.Status(), err)
	}
}

func TestAutomaticRecordingFinishesOnCallEnd(t *testing.T) {
	m, id, _ := setup(t)
	if err := m.SaveSettings(Settings{Automatic: true}); err != nil {
		t.Fatal(err)
	}
	wait(t, func() bool { return m.Status().Active })
	m.Tap(1, false, []int16{1000, 2000}, mailbox.SampleRate)
	if err := m.Gateway.LocalHangup("browser", id); err != nil {
		t.Fatal(err)
	}
	wait(t, func() bool { return !m.Status().Busy })
	rows, err := m.Store.List()
	if err != nil || len(rows) != 1 || rows[0].State != "saved" {
		t.Fatal(rows, err)
	}
}

func TestInvalidAutomaticSettingsAreNotSilentlyEnabled(t *testing.T) {
	m, _, cancel := setup(t)
	cancel()
	m.Close()
	if err := os.WriteFile(filepath.Join(m.Store.Root, "recording-settings.json"), []byte(`{"automatic":true,"unknown":true}`), 0600); err != nil {
		t.Fatal(err)
	}
	fresh := &Manager{Store: m.Store, Gateway: m.Gateway}
	if err := fresh.Init(); err == nil {
		t.Fatal("invalid settings accepted")
	}
	ctx, stop := context.WithCancel(context.Background())
	stop()
	fresh.Run(ctx)
	if fresh.Status().Active {
		t.Fatal("invalid settings started capture")
	}
}

func TestAutomaticRecordingWaitsForPriorFileFinalization(t *testing.T) {
	m, id, _ := setup(t)
	// The previous call has ended, but its writer still owns the manager.
	// Its completion must wake the new call without marking it already tried.
	old := &capture{callID: "prior-call", stopping: true, done: make(chan struct{})}
	m.mu.Lock()
	m.current = old
	m.mu.Unlock()
	t.Cleanup(func() {
		m.mu.Lock()
		if m.current == old {
			m.current = nil
		}
		m.mu.Unlock()
	})
	if err := m.SaveSettings(Settings{Automatic: true}); err != nil {
		t.Fatal(err)
	}
	wait(t, func() bool { return len(m.settingsChanged) == 0 })
	time.Sleep(30 * time.Millisecond)
	m.mu.Lock()
	m.current = nil
	close(old.done)
	m.settingsChanged <- struct{}{}
	m.mu.Unlock()
	wait(t, func() bool { return m.Status().Active })
	if m.Status().CallID != id {
		t.Fatal(m.Status())
	}
}
