package main

import (
	"context"
	"encoding/json"
	"errors"
	"net"
	"os"
	"os/exec"
	"path/filepath"
	"reflect"
	"syscall"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/config"
	"github.com/kanoqwq/e5-sip-gateway/internal/platform"
)

func accountSIMs(cfg config.Config) []int {
	var sims []int
	seen := map[int]bool{}
	for _, a := range cfg.Accounts {
		if a.Enabled && !seen[a.SIM] {
			seen[a.SIM] = true
			sims = append(sims, a.SIM)
		}
	}
	return sims
}
func initialConfig(pro bool) config.Config {
	cfg := config.Default()
	if !pro {
		return cfg
	}
	cfg.Listen = "192.168.77.1:5060"
	ctx, cancel := context.WithTimeout(context.Background(), 4*time.Second)
	defer cancel()
	raw, err := exec.CommandContext(ctx, "ubus", "call", "network.interface.lan", "status").Output()
	if err == nil {
		var status struct {
			Addresses []struct {
				Address string `json:"address"`
			} `json:"ipv4-address"`
		}
		if json.Unmarshal(raw, &status) == nil {
			for _, a := range status.Addresses {
				ip := net.ParseIP(a.Address)
				if ip != nil && ip.To4() != nil && ip.IsPrivate() {
					cfg.Listen = net.JoinHostPort(ip.String(), "5060")
					break
				}
			}
		}
	}
	return cfg
}
func initProProfile(dir string) error {
	path := filepath.Join(dir, "media.json")
	name := platform.Detect().Model
	if name == "" {
		if _, err := os.Stat(path); err == nil {
			return nil
		} else if !os.IsNotExist(err) {
			return err
		}
	}
	if name != "u30pro" && name != "f50pro" {
		return errors.New("pro_model_unknown")
	}
	raw, err := os.ReadFile("/usr/share/e5-sip/media/" + name + ".json")
	if err != nil {
		return err
	}
	if _, err := os.Stat(path); err == nil {
		return upgradeAcceptedProProfile(dir, raw)
	} else if !os.IsNotExist(err) {
		return err
	}
	return installMediaProfile(dir, raw)
}

// Migrate only the exact historical U30 Pro trial default after the same
// routing profile passed real duplex/voicemail acceptance. Never promote F50
// Pro or a user's modified/unrecognized media profile merely to hide an error.
func upgradeAcceptedProProfile(dir string, target []byte) error {
	var wanted, previous map[string]any
	if json.Unmarshal(target, &wanted) != nil || wanted["model"] != "u30pro" || wanted["validated"] != true {
		return nil
	}
	lock, err := os.OpenFile(filepath.Join(dir, ".media-upgrade.lock"), os.O_CREATE|os.O_RDWR, 0600)
	if err != nil {
		return err
	}
	defer lock.Close()
	if err = syscall.Flock(int(lock.Fd()), syscall.LOCK_EX); err != nil {
		return err
	}
	defer syscall.Flock(int(lock.Fd()), syscall.LOCK_UN)
	path := filepath.Join(dir, "media.json")
	raw, err := os.ReadFile(path)
	if err != nil {
		return err
	}
	if json.Unmarshal(raw, &previous) != nil || previous["validated"] != false ||
		previous["evidence"] != "U30 Pro DSP handshake and native PCM verified 2026-11-09; Linphone end-to-end acceptance pending" {
		return nil
	}
	wanted["validated"] = false
	wanted["evidence"] = previous["evidence"]
	if !reflect.DeepEqual(previous, wanted) {
		return nil
	}
	f, err := os.CreateTemp(dir, ".media-accepted-*")
	if err != nil {
		return err
	}
	defer os.Remove(f.Name())
	if _, err = f.Write(target); err == nil {
		err = f.Sync()
	}
	if e := f.Close(); err == nil {
		err = e
	}
	if err != nil {
		return err
	}
	return os.Rename(f.Name(), path)
}

// Link a fully written profile without replacing a user's existing settings,
// including another init process that completed while this one was writing.
func installMediaProfile(dir string, raw []byte) error {
	path := filepath.Join(dir, "media.json")
	if err := os.MkdirAll(dir, 0700); err != nil {
		return err
	}
	f, err := os.CreateTemp(dir, ".media-*")
	if err != nil {
		return err
	}
	defer os.Remove(f.Name())
	if _, err = f.Write(raw); err == nil {
		err = f.Sync()
	}
	if e := f.Close(); err == nil {
		err = e
	}
	if err != nil {
		return err
	}
	if err = os.Link(f.Name(), path); err != nil && !os.IsExist(err) {
		return err
	}
	return nil
}
