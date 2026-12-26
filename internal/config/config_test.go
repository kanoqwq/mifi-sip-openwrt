package config

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestValidationAndPrivateAtomicStore(t *testing.T) {
	c := Default()
	c.Accounts = []Account{{Username: "phone", Password: "long-random-password", Enabled: true, SIM: 1}}
	path := filepath.Join(t.TempDir(), "settings/config.json")
	if err := Save(path, c); err != nil {
		t.Fatal(err)
	}
	if mode, _ := os.Stat(path); mode.Mode().Perm() != 0600 {
		t.Fatal("credentials not private")
	}
	got, err := Load(path)
	if err != nil || got.Accounts[0].SIM != 1 {
		t.Fatal(got, err)
	}
	redacted := got.Redacted()
	if redacted.Accounts[0].Password != "" || got.Accounts[0].Password == "" {
		t.Fatal("redaction mutated the secret store")
	}
	got.Accounts[0].SIM = 3
	if Save(path, got) == nil {
		t.Fatal("invalid SIM accepted")
	}
	kept, _ := Load(path)
	if kept.Accounts[0].SIM != 1 {
		t.Fatal("failed save damaged the store")
	}
	for _, address := range []string{"0.0.0.0:5060", "8.8.8.8:5060", "[::]:5060", "192.168.9.1:0", "192.168.9.1:5060oops"} {
		bad := c
		bad.Listen = address
		if bad.Validate() == nil {
			t.Fatal(address)
		}
	}
	c.Accounts = append(c.Accounts, c.Accounts[0])
	if c.Validate() == nil {
		t.Fatal("duplicate user accepted")
	}
}
func TestConfigDoesNotAcceptTrailingDocuments(t *testing.T) {
	path := filepath.Join(t.TempDir(), "c.json")
	if err := Save(path, Default()); err != nil {
		t.Fatal(err)
	}
	f, _ := os.OpenFile(path, os.O_APPEND|os.O_WRONLY, 0600)
	f.WriteString("{}")
	f.Close()
	if _, err := Load(path); err == nil {
		t.Fatal("trailing object accepted")
	}
}
func TestRandomPasswords(t *testing.T) {
	a, e := NewPassword()
	b, f := NewPassword()
	if e != nil || f != nil || a == b || len(a) != 36 || strings.ContainsAny(a, "\n\r") {
		t.Fatal("password generation failed")
	}
}
