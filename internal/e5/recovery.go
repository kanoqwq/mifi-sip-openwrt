package e5

import (
	"context"
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"errors"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"strings"
	"sync"
	"time"
)

type ownedCall struct {
	ID, Owner, NumberHash string
	SIM                   int
}
type CallJournal struct {
	Path     string
	Identity func(context.Context) (string, error)
	mu       sync.Mutex
}

var dbusString = regexp.MustCompile(`string "([A-Za-z0-9:._-]+)"`)

func ModemIdentity(ctx context.Context) (string, error) {
	boot, err := os.ReadFile("/proc/sys/kernel/random/boot_id")
	if err != nil {
		return "", err
	}
	parts := []string{strings.TrimSpace(string(boot))}
	for _, method := range []string{"GetId", "GetNameOwner"} {
		args := []string{"--system", "--type=method_call", "--print-reply", "--reply-timeout=3000", "--dest=org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus." + method}
		if method == "GetNameOwner" {
			args = append(args, "string:org.freedesktop.ModemManager1")
		}
		c, cancel := context.WithTimeout(ctx, 4*time.Second)
		raw, e := exec.CommandContext(c, "dbus-send", args...).Output()
		cancel()
		if e != nil {
			return "", errors.New("modem_identity_unavailable")
		}
		match := dbusString.FindSubmatch(raw)
		if len(match) != 2 {
			return "", errors.New("modem_identity_unavailable")
		}
		parts = append(parts, string(match[1]))
	}
	return strings.Join(parts, "|"), nil
}
func (j *CallJournal) identity(ctx context.Context) (string, error) {
	if j.Identity != nil {
		return j.Identity(ctx)
	}
	return ModemIdentity(ctx)
}
func numberHash(number string) string {
	sum := sha256.Sum256([]byte(number))
	return hex.EncodeToString(sum[:])
}
func (j *CallJournal) Claim(ctx context.Context, id, number string, sim int) error {
	j.mu.Lock()
	defer j.mu.Unlock()
	owner, e := j.identity(ctx)
	if e != nil {
		return e
	}
	if raw, e := os.ReadFile(j.Path); e == nil {
		var old ownedCall
		if json.Unmarshal(raw, &old) != nil || old.ID != id || old.Owner != owner {
			return errors.New("previous_gateway_call_pending")
		}
	} else if !os.IsNotExist(e) {
		return e
	}
	if e = os.MkdirAll(filepath.Dir(j.Path), 0700); e != nil {
		return e
	}
	f, e := os.CreateTemp(filepath.Dir(j.Path), ".owned-*")
	if e != nil {
		return e
	}
	defer os.Remove(f.Name())
	if e = json.NewEncoder(f).Encode(ownedCall{ID: id, Owner: owner, NumberHash: numberHash(number), SIM: sim}); e == nil {
		e = f.Sync()
	}
	if err := f.Close(); e == nil {
		e = err
	}
	if e != nil {
		return e
	}
	return os.Rename(f.Name(), j.Path)
}
func (j *CallJournal) Clear(id string) error {
	j.mu.Lock()
	defer j.mu.Unlock()
	raw, err := os.ReadFile(j.Path)
	if os.IsNotExist(err) {
		return nil
	}
	if err != nil {
		return err
	}
	var old ownedCall
	if json.Unmarshal(raw, &old) != nil {
		return errors.New("invalid_call_recovery")
	}
	if old.ID != id {
		return nil
	}
	return os.Remove(j.Path)
}

// Recovery never adopts an arbitrary active call. The boot, D-Bus instance,
// modem owner, exact call ID, SIM and number digest must all still match.
func (b Backend) Recover(ctx context.Context) error {
	j := b.Journal
	if j == nil {
		return nil
	}
	raw, err := os.ReadFile(j.Path)
	if os.IsNotExist(err) {
		return nil
	}
	if err != nil {
		return err
	}
	var old ownedCall
	if json.Unmarshal(raw, &old) != nil {
		return errors.New("invalid_call_recovery")
	}
	owner, err := j.identity(ctx)
	if err != nil {
		return err
	}
	if owner != old.Owner {
		return j.Clear(old.ID)
	}
	snapshot, err := b.Snapshot()
	if err != nil {
		return err
	}
	for _, call := range snapshot.Calls {
		if call.ID != old.ID {
			continue
		}
		if call.Card == nil || *call.Card != old.SIM || numberHash(call.Number) != old.NumberHash {
			return errors.New("owned_call_identity_mismatch")
		}
		return b.Action(ctx, old.ID, "hangup")
	}
	return j.Clear(old.ID)
}
