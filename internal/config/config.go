package config

import (
	"crypto/rand"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net"
	"os"
	"path/filepath"
	"regexp"
	"strings"
)

type Account struct {
	Username string `json:"username"`
	Password string `json:"password,omitempty"`
	Enabled  bool   `json:"enabled"`
	SIM      int    `json:"sim"`
	Incoming bool   `json:"incoming"`
}

type YakPush struct {
	Enabled bool   `json:"enabled"`
	Token   string `json:"token,omitempty"`
	Mode    string `json:"mode,omitempty"`
	URL     string `json:"url,omitempty"`
	APIKey  string `json:"api_key,omitempty"`
}

type Config struct {
	Version        int                `json:"version"`
	Enabled        bool               `json:"enabled"`
	Listen         string             `json:"listen"`
	AdvertiseIP    string             `json:"advertise_ip"`
	Realm          string             `json:"realm"`
	VoiceStatus    string             `json:"voice_status"`
	PreferWideband bool               `json:"prefer_wideband,omitempty"`
	MuteE5Receiver bool               `json:"mute_e5_receiver,omitempty"`
	Accounts       []Account          `json:"accounts"`
	YakPush        map[string]YakPush `json:"yak_push,omitempty"`
}

func Default() Config {
	return Config{Version: 1, Listen: "192.168.9.1:5060", Realm: "e5.local",
		VoiceStatus: "/run/e5-voice-audio/status.json", Accounts: []Account{}}
}

var usernamePattern = regexp.MustCompile(`^[A-Za-z0-9][A-Za-z0-9_.-]{0,31}$`)
var realmPattern = regexp.MustCompile(`^[A-Za-z0-9][A-Za-z0-9.-]{0,63}$`)

func (c Config) Validate() error {
	if c.Version != 1 {
		return errors.New("unsupported_config_version")
	}
	host, port, err := net.SplitHostPort(c.Listen)
	if err != nil {
		return errors.New("invalid_listen_address")
	}
	ip := net.ParseIP(host)
	if ip == nil || ip.To4() == nil || ip.IsUnspecified() || !(ip.IsPrivate() || ip.IsLoopback()) {
		return errors.New("listen_must_be_a_lan_ipv4_address")
	}
	var n int
	if _, err := fmt.Sscanf(port, "%d", &n); err != nil || n < 1024 || n > 65535 || fmt.Sprint(n) != port {
		return errors.New("invalid_sip_port")
	}
	if c.AdvertiseIP != "" {
		a := net.ParseIP(c.AdvertiseIP)
		if a == nil || a.To4() == nil || a.IsUnspecified() || !(a.IsPrivate() || a.IsLoopback()) {
			return errors.New("invalid_advertise_address")
		}
	}
	if !realmPattern.MatchString(c.Realm) {
		return errors.New("invalid_realm")
	}
	if c.VoiceStatus != "/run/e5-voice-audio/status.json" {
		return errors.New("invalid_voice_status_path")
	}
	if len(c.Accounts) > 16 {
		return errors.New("too_many_accounts")
	}
	seen := map[string]bool{}
	for _, a := range c.Accounts {
		if !usernamePattern.MatchString(a.Username) || seen[a.Username] {
			return errors.New("invalid_or_duplicate_account")
		}
		seen[a.Username] = true
		if len(a.Password) < 12 || len(a.Password) > 128 || strings.ContainsAny(a.Password, "\x00\r\n") {
			return errors.New("password_must_be_12_to_128_characters")
		}
		if a.SIM != 0 && a.SIM != 1 {
			return errors.New("invalid_sim")
		}
	}
	for user, push := range c.YakPush {
		if !seen[user] {
			return errors.New("account_not_found")
		}
		if err := push.Validate(); err != nil {
			return err
		}
	}
	return nil
}

func Load(path string) (Config, error) {
	f, err := os.Open(path)
	if err != nil {
		return Config{}, err
	}
	defer f.Close()
	d := json.NewDecoder(io.LimitReader(f, 128*1024+1))
	d.DisallowUnknownFields()
	var c Config
	if err := d.Decode(&c); err != nil {
		return c, err
	}
	if err := d.Decode(new(any)); err != io.EOF {
		return c, errors.New("invalid_config_document")
	}
	return c, c.Validate()
}

func Save(path string, c Config) error {
	if err := c.Validate(); err != nil {
		return err
	}
	directory := filepath.Dir(path)
	if err := os.MkdirAll(directory, 0700); err != nil {
		return err
	}
	f, err := os.CreateTemp(directory, ".config-*")
	if err != nil {
		return err
	}
	defer os.Remove(f.Name())
	if err := f.Chmod(0600); err != nil {
		f.Close()
		return err
	}
	err = json.NewEncoder(f).Encode(c)
	if err == nil {
		err = f.Sync()
	}
	if closeErr := f.Close(); err == nil {
		err = closeErr
	}
	if err != nil {
		return err
	}
	if err = os.Rename(f.Name(), path); err != nil {
		return err
	}
	dir, err := os.Open(directory)
	if err != nil {
		return err
	}
	defer dir.Close()
	return dir.Sync()
}

func NewPassword() (string, error) {
	b := make([]byte, 18)
	if _, err := rand.Read(b); err != nil {
		return "", err
	}
	return hex.EncodeToString(b), nil
}

func (c Config) Redacted() Config {
	c.YakPush = nil
	c.Accounts = append([]Account{}, c.Accounts...)
	for i := range c.Accounts {
		c.Accounts[i].Password = ""
	}
	return c
}
