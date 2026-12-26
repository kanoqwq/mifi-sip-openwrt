package openapi

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestResultPersistenceFailureCannotFreezeQueueOrResend(t *testing.T) {
	root := t.TempDir()
	s := &Operations{Root: filepath.Join(root, "operations")}
	if err := s.Init(); err != nil {
		t.Fatal(err)
	}
	owner := strings.Repeat("a", 32)
	body := []byte(`{"slot":1}`)
	op, fresh, err := s.Start(owner, "test-failed-storage", "sms.send", 1, body)
	if err != nil || !fresh {
		t.Fatal(err)
	}
	// Keep the original intent, but make this fixture directory unavailable.
	backup := s.Root + ".saved"
	if err = os.Rename(s.Root, backup); err != nil {
		t.Fatal(err)
	}
	if err = os.WriteFile(s.Root, []byte("blocked fixture path"), 0600); err != nil {
		t.Fatal(err)
	}
	completed, err := s.Finish(owner, op.ID, map[string]bool{"sent": true}, nil, false)
	if err == nil || completed.State != "uncertain" || s.pending != 0 {
		t.Fatal("finished worker stayed pending", completed, err, s.pending)
	}
	if got, err := s.Get(owner, op.ID); err != nil || got.State != "uncertain" {
		t.Fatal(got, err)
	}
	if _, new, err := s.Start(owner, "test-failed-storage", "sms.send", 1, body); err != nil || new {
		t.Fatal("same intent was resubmitted", err)
	}
	if err = os.Remove(s.Root); err != nil {
		t.Fatal(err)
	}
	if err = os.Rename(backup, s.Root); err != nil {
		t.Fatal(err)
	}
	restarted := &Operations{Root: s.Root}
	if err = restarted.Init(); err != nil {
		t.Fatal(err)
	}
	if got, err := restarted.Get(owner, op.ID); err != nil || got.State != "uncertain" {
		t.Fatal("durable intent lost after restart", got, err)
	}
}
