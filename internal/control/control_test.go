package control

import (
	"encoding/json"
	"github.com/kanoqwq/e5-sip-gateway/internal/config"
	"github.com/kanoqwq/e5-sip-gateway/internal/gateway"
	"github.com/kanoqwq/e5-sip-gateway/internal/provision"
	"net"
	"net/url"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"testing"
	"time"
)

func TestStatusUsesDeviceClockToFilterRegistrationExpiry(t *testing.T) {
	dir := t.TempDir()
	s := Service{ConfigPath: filepath.Join(dir, "config.json"), StatusPath: filepath.Join(dir, "status.json")}
	if err := config.Save(s.ConfigPath, config.Default()); err != nil {
		t.Fatal(err)
	}
	now := time.Now()
	state := Runtime{Running: true, Updated: now, Registrations: []gateway.Registration{
		{Username: "live", Expires: now.Add(time.Minute)},
		{Username: "expired", Expires: now.Add(-time.Second)},
	}}
	if err := atomicJSON(s.StatusPath, state); err != nil {
		t.Fatal(err)
	}
	status := s.Status()
	clock, err := time.Parse(time.RFC3339Nano, status["server_time"].(string))
	if err != nil || clock.Before(now) || clock.After(time.Now()) {
		t.Fatal("invalid device clock", clock, err)
	}
	rows := status["registrations"].([]gateway.Registration)
	if len(rows) != 1 || rows[0].Username != "live" {
		t.Fatal("registration validity was not decided on device", rows)
	}
	state.Updated = now.Add(-2 * time.Minute)
	if err := atomicJSON(s.StatusPath, state); err != nil {
		t.Fatal(err)
	}
	if rows = s.Status()["registrations"].([]gateway.Registration); len(rows) != 0 {
		t.Fatal("stale runtime retained online accounts", rows)
	}
}

func TestPasswordRotationPreservesAccountAndRevokesBinding(t *testing.T) {
	dir := t.TempDir()
	store := provision.Store{Dir: filepath.Join(dir, "grants")}
	s := Service{ConfigPath: filepath.Join(dir, "config.json"), StatusPath: filepath.Join(dir, "status.json"), Provision: &store}
	c := config.Default()
	c.Enabled = true
	c.Accounts = []config.Account{{Username: "phone", Password: "old-password-1234", Enabled: true, Incoming: true, SIM: 1}}
	if err := config.Save(s.ConfigPath, c); err != nil {
		t.Fatal(err)
	}
	grant, err := store.Create(c, "phone", "http://router.lan")
	if err != nil {
		t.Fatal(err)
	}
	u, _ := url.Parse(grant.URL)
	token := u.Query().Get("token")
	result, err := s.Invoke("rotate", json.RawMessage(`{"username":"phone"}`))
	if err != nil {
		t.Fatal(err)
	}
	password := result.(map[string]any)["password"].(string)
	if password == c.Accounts[0].Password || len(password) < 12 {
		t.Fatal("password was not rotated")
	}
	saved, err := config.Load(s.ConfigPath)
	if err != nil {
		t.Fatal(err)
	}
	expected := c.Accounts[0]
	expected.Password = password
	if saved.Accounts[0] != expected {
		t.Fatal("rotation changed other account properties")
	}
	if _, err := store.Read(saved, token); err == nil {
		t.Fatal("old binding survived rotation")
	}
	// Restoring an old config must not resurrect its previous binding token.
	if err := config.Save(s.ConfigPath, c); err != nil {
		t.Fatal(err)
	}
	if _, err := store.Read(c, token); err == nil {
		t.Fatal("old binding was resurrected")
	}
	for _, method := range []string{"config", "status"} {
		result, err := s.Invoke(method, nil)
		raw, _ := json.Marshal(result)
		if err != nil || strings.Contains(string(raw), password) || strings.Contains(string(raw), c.Accounts[0].Password) {
			t.Fatal("password escaped through", method)
		}
	}
	before, _ := os.ReadFile(s.ConfigPath)
	if _, err := s.Invoke("rotate", json.RawMessage(`{"username":"missing"}`)); err == nil || err.Error() != "account_not_found" {
		t.Fatal("missing account was accepted", err)
	}
	after, _ := os.ReadFile(s.ConfigPath)
	if string(before) != string(after) {
		t.Fatal("missing account rotation mutated config")
	}
}

func TestAddressDiscoveryDoesNotExposeSecretsOrMutateConfig(t *testing.T) {
	s := Service{ConfigPath: filepath.Join(t.TempDir(), "config.json")}
	if err := config.Save(s.ConfigPath, config.Default()); err != nil {
		t.Fatal(err)
	}
	before, _ := os.ReadFile(s.ConfigPath)
	result, err := s.Invoke("addresses", nil)
	if err != nil {
		t.Fatal(err)
	}
	rows := result.(map[string]any)["addresses"].([]map[string]string)
	for _, row := range rows {
		ip := net.ParseIP(row["address"])
		if ip == nil || ip.To4() == nil || !ip.IsPrivate() || row["interface"] == "" || len(row) != 2 {
			t.Fatal("non-private or unexpected interface data", row)
		}
	}
	after, _ := os.ReadFile(s.ConfigPath)
	if string(before) != string(after) {
		t.Fatal("discovery mutated config")
	}
}

func TestAuthenticatedBindingIsRevokedByUnbindAndConfigEdit(t *testing.T) {
	dir := t.TempDir()
	store := provision.Store{Dir: filepath.Join(dir, "grants")}
	s := Service{ConfigPath: filepath.Join(dir, "config.json"), Provision: &store}
	c := config.Default()
	c.Enabled = true
	c.Accounts = []config.Account{{Username: "phone", Password: "valid-password-1234", Enabled: true}}
	if err := config.Save(s.ConfigPath, c); err != nil {
		t.Fatal(err)
	}
	makeCode := func() string {
		t.Helper()
		v, err := s.Invoke("provision", json.RawMessage(`{"username":"phone","origin":"http://router.lan"}`))
		if err != nil {
			t.Fatal(err)
		}
		u, _ := url.Parse(v.(provision.Code).URL)
		return u.Query().Get("token")
	}
	token := makeCode()
	if _, e := s.Invoke("account", json.RawMessage(`{"username":"phone","sim":0,"enabled":false}`)); e != nil {
		t.Fatal(e)
	}
	// Even restoring the exact old configuration must not resurrect a code.
	if err := config.Save(s.ConfigPath, c); err != nil {
		t.Fatal(err)
	}
	if _, e := store.Read(c, token); e == nil {
		t.Fatal("unbind did not revoke")
	}
	token = makeCode()
	if _, e := s.Invoke("revoke", json.RawMessage(`{"username":"phone"}`)); e != nil {
		t.Fatal(e)
	}
	if _, e := store.Read(c, token); e == nil {
		t.Fatal("RPC revocation failed")
	}
}

func TestPairedBindingRPCAndCompanionUnbind(t *testing.T) {
	dir := t.TempDir()
	store := provision.Store{Dir: filepath.Join(dir, "grants")}
	s := Service{ConfigPath: filepath.Join(dir, "config.json"), Provision: &store}
	c := config.Default()
	c.Enabled = true
	c.Accounts = []config.Account{
		{Username: "slot-zero", Password: "zero-private-password", SIM: 0, Enabled: true},
		{Username: "slot-one", Password: "one-private-password", SIM: 1, Enabled: true},
	}
	if err := config.Save(s.ConfigPath, c); err != nil {
		t.Fatal(err)
	}
	value, err := s.Invoke("provision", json.RawMessage(`{"username":"slot-zero","companion":"slot-one","origin":"https://router.lan"}`))
	if err != nil {
		t.Fatal(err)
	}
	u, _ := url.Parse(value.(provision.Code).URL)
	token := u.Query().Get("token")
	raw, err := store.Read(c, token)
	if err != nil || !strings.Contains(string(raw), "auth_info_1") || !strings.Contains(string(raw), "one-private-password") {
		t.Fatal("RPC dropped paired account", err)
	}
	if _, err = s.Invoke("account", json.RawMessage(`{"username":"slot-one","sim":1,"enabled":false}`)); err != nil {
		t.Fatal(err)
	}
	// Restoring old account data must not resurrect a revoked paired token.
	if err = config.Save(s.ConfigPath, c); err != nil {
		t.Fatal(err)
	}
	if _, err = store.Read(c, token); err == nil {
		t.Fatal("companion unbind left paired credential download valid")
	}
}

func TestAccountLifecycleNeverReturnsSavedSecrets(t *testing.T) {
	s := Service{ConfigPath: filepath.Join(t.TempDir(), "c.json"), StatusPath: "/nonexistent"}
	if e := config.Save(s.ConfigPath, config.Default()); e != nil {
		t.Fatal(e)
	}
	result, e := s.Invoke("account", json.RawMessage(`{"username":"phone","sim":1,"enabled":true}`))
	if e != nil {
		t.Fatal(e)
	}
	secret := result.(map[string]any)["password"].(string)
	for _, method := range []string{"config", "status"} {
		r, e := s.Invoke(method, nil)
		raw, _ := json.Marshal(r)
		if e != nil || strings.Contains(string(raw), secret) {
			t.Fatal("secret escaped", method, e)
		}
	}
	_, e = s.Invoke("account", json.RawMessage(`{"username":"phone","sim":0,"enabled":true}`))
	if e != nil {
		t.Fatal(e)
	}
	saved, _ := config.Load(s.ConfigPath)
	if len(saved.Accounts) != 1 || saved.Accounts[0].Password != secret || saved.Accounts[0].SIM != 0 {
		t.Fatal(saved.Redacted())
	}
	_, e = s.Invoke("delete", json.RawMessage(`{"username":"phone"}`))
	if e != nil {
		t.Fatal(e)
	}
	saved, _ = config.Load(s.ConfigPath)
	if len(saved.Accounts) != 0 {
		t.Fatal("delete failed")
	}
}
func TestConcurrentEditsPreserveBothAccounts(t *testing.T) {
	s := Service{ConfigPath: filepath.Join(t.TempDir(), "c.json")}
	config.Save(s.ConfigPath, config.Default())
	var wg sync.WaitGroup
	for _, name := range []string{"one", "two"} {
		wg.Add(1)
		go func(name string) {
			defer wg.Done()
			raw, _ := json.Marshal(config.Account{Username: name, Enabled: true})
			if _, e := s.Invoke("account", raw); e != nil {
				t.Error(e)
			}
		}(name)
	}
	wg.Wait()
	c, e := config.Load(s.ConfigPath)
	if e != nil || len(c.Accounts) != 2 {
		t.Fatal(c.Redacted(), e)
	}
	raw, _ := os.ReadFile(s.ConfigPath)
	if strings.Contains(string(raw), "/dev/") {
		t.Fatal("unexpected device dependency")
	}
}
