package pro

import (
	"os"
	"path/filepath"
	"testing"
)

func TestNR0LogUsesOnlyOwnersDeclaredNR0Directory(t *testing.T) {
	p, err := nr0LogPath([]byte(`{"bridge":"connected","brokers":[{"Dev":"/dev/stty_nr1","Dir":"/run/wrong"},{"Dev":"/dev/stty_nr0","Dir":"/run/mu300-at2"}]}`))
	if err != nil || p != "/run/mu300-at2/urc/stty_nr0.log" {
		t.Fatal(p, err)
	}
	for _, dir := range []string{"/tmp/untrusted", "/run/x/../y", "relative", "/run/x\n"} {
		_, err = nr0LogPath([]byte(`{"bridge":"connected","brokers":[{"Dev":"/dev/stty_nr0","Dir":"` + dir + `"}]}`))
		if err == nil {
			t.Fatal("accepted invalid directory")
		}
	}
}

func TestOwnerLogNewLinesRotationAndMissingInitialFile(t *testing.T) {
	p := filepath.Join(t.TempDir(), "nr0.log")
	tail := &ownerLogTail{path: p}
	scan := func(want bool) {
		t.Helper()
		got, err := tail.scan()
		if err != nil || got != want {
			t.Fatalf("voice=%v want=%v err=%v", got, want, err)
		}
	}
	write := func(s string) {
		t.Helper()
		if err := os.WriteFile(p, []byte(s), 0600); err != nil {
			t.Fatal(err)
		}
	}
	scan(false)
	write("^CONN: 1\n")
	scan(true)
	scan(false)
	f, _ := os.OpenFile(p, os.O_APPEND|os.O_WRONLY, 0600)
	f.WriteString("^CEND:")
	scan(false)
	f.WriteString(" 1\nOK\n")
	scan(true)
	f.Close()
	scan(false)
	// Truncate and regrow beyond the previous cursor in a single event batch.
	write("^CONN: 2\n" + string(make([]byte, 100)) + "\n")
	scan(true)
	scan(false)
	os.Rename(p, p+".old")
	write("^CEND: 2\n")
	scan(true)
	os.Remove(p)
	scan(false)
	write("^CONN: 3\n")
	scan(true)
	if err := os.Remove(p); err != nil {
		t.Fatal(err)
	}
	if err := os.Symlink(p+".old", p); err != nil {
		t.Fatal(err)
	}
	if _, err := tail.scan(); err == nil {
		t.Fatal("followed symlink")
	}
}

func TestOwnerLogSkipsHistoryAndNonVoiceResponses(t *testing.T) {
	p := filepath.Join(t.TempDir(), "nr0.log")
	os.WriteFile(p, []byte("^CONN: old\n"), 0600)
	tail := &ownerLogTail{path: p}
	if got, err := tail.scan(); got || err != nil {
		t.Fatal(got, err)
	}
	f, _ := os.OpenFile(p, os.O_APPEND|os.O_WRONLY, 0600)
	f.WriteString("+CLCC: 1,0,0,0,0\nOK\n")
	f.Close()
	if got, err := tail.scan(); got || err != nil {
		t.Fatal("query response caused feedback loop", got, err)
	}
}
