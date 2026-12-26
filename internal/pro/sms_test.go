package pro

import (
	"context"
	"errors"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestSMSUsesLogicalSIMScopedNativePoolAndCleanEnvironment(t *testing.T) {
	for _, sim := range []int{0, 1} {
		s := SMS{Root: "/configured/native pool", Owner: testSMSOwner(), Run: func(_ context.Context, env []string, args ...string) ([]byte, error) {
			if len(args) != 4 || args[1] != "send" || args[2] != "+12345" || args[3] != "中文\nline\r\n" {
				t.Fatal("message body was flattened or shell-encoded", args)
			}
			want := "MU300_SMS_POOL=/configured/native pool"
			if sim == 1 {
				want += "/sim1"
			}
			joined := "\n" + strings.Join(env, "\n") + "\n"
			if !strings.Contains(joined, "\nMU300_AT_DIR="+[]string{"/run/native-bank-zero", "/run/native-bank-one"}[sim]+"\n") || !strings.Contains(joined, "\n"+want+"\n") || !strings.Contains(joined, []string{"MU300_SIM_SLOT=0", "MU300_SIM_SLOT=1"}[sim]) || strings.Contains(joined, "MU300_AT_LOCK_HELD=") {
				t.Fatal("wrong card pool or inherited AT lock", env)
			}
			return []byte("submitting ...\nsent (7)\n"), nil
		}}
		if err := s.SendSMS(context.Background(), "+12345", "中文\nline\r\n", sim); err != nil {
			t.Fatal(err)
		}
	}
	s := SMS{Owner: testSMSOwner(), Run: func(context.Context, []string, ...string) ([]byte, error) {
		return []byte("submitting ..."), errors.New("timeout")
	}}
	if s.SendSMS(context.Background(), "12345", "hello", 0) == nil {
		t.Fatal("unknown submit reported delivered")
	}
}
func TestNativeInboxPreservesMultilineWithoutMarkingRead(t *testing.T) {
	dir := t.TempDir()
	s := SMS{Root: dir}
	pool := filepath.Join(dir, "sim1/msg")
	os.MkdirAll(pool, 0700)
	raw := "id: 000001\ndir: mt\nstatus: unread\nfrom: +12345\nscts: 2026-11-09 12:00:00+08:00\n\n中文\nsecond\r\n\n"
	p := filepath.Join(pool, "000001")
	os.WriteFile(p, []byte(raw), 0600)
	rows, err := s.ReadInbox()
	if err != nil || len(rows) != 1 || rows[0].Card != 1 || rows[0].ID != 1 || rows[0].Text != "中文\nsecond\r\n" {
		t.Fatal(rows, err)
	}
	after, _ := os.ReadFile(p)
	if string(after) != raw {
		t.Fatal("read marked message or modified pool")
	}
	os.Symlink(p, filepath.Join(pool, "000002"))
	if _, err = s.ReadInbox(); err == nil {
		t.Fatal("followed a non-native pool symlink")
	}
}

func TestNativeInboxKeepsEqualIDsAndBodiesInSeparateSlots(t *testing.T) {
	root := t.TempDir()
	raw := "id: 000001\ndir: mt\nstatus: unread\nfrom: +12345\nscts: old\nsource: stored-live\n\nsame body\n"
	for _, dir := range []string{"msg", "sim1/msg"} {
		pool := filepath.Join(root, dir)
		if err := os.MkdirAll(pool, 0700); err != nil {
			t.Fatal(err)
		}
		if err := os.WriteFile(filepath.Join(pool, "000001"), []byte(raw), 0600); err != nil {
			t.Fatal(err)
		}
	}
	rows, err := (SMS{Root: root}).ReadInbox()
	if err != nil || len(rows) != 2 || rows[0].Card != 0 || rows[1].Card != 1 || rows[0].ID != rows[1].ID || rows[0].Text != rows[1].Text {
		t.Fatal(rows, err)
	}
}
