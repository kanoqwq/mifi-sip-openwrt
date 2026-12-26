package delivery

import (
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"errors"
	"os"
	"path/filepath"
	"sync"
	"syscall"
	"time"
)

type Record struct {
	State   string    `json:"state"`
	Status  int       `json:"status"`
	Reason  string    `json:"reason"`
	Updated time.Time `json:"updated"`
	Error   string    `json:"error,omitempty"`
}
type Store struct {
	Root string
	mu   sync.Mutex
}

func key(id string) string { sum := sha256.Sum256([]byte(id)); return hex.EncodeToString(sum[:]) }
func (s *Store) Read(id string) (Record, bool) {
	raw, e := os.ReadFile(filepath.Join(s.Root, key(id)+".json"))
	if e != nil {
		if os.IsNotExist(e) {
			return Record{}, false
		}
		return Record{State: "uncertain", Status: 503, Reason: "Previous result unknown"}, true
	}
	var r Record
	if json.Unmarshal(raw, &r) != nil {
		return Record{State: "uncertain", Status: 503, Reason: "Previous result unknown"}, true
	}
	return r, true
}
func (s *Store) Put(id string, r Record) error {
	if e := os.MkdirAll(s.Root, 0700); e != nil {
		return e
	}
	if e := os.Chmod(s.Root, 0700); e != nil {
		return e
	}
	f, e := os.CreateTemp(s.Root, ".record-*")
	if e != nil {
		return e
	}
	defer os.Remove(f.Name())
	r.Updated = time.Now()
	if e = json.NewEncoder(f).Encode(r); e == nil {
		e = f.Sync()
	}
	if c := f.Close(); e == nil {
		e = c
	}
	if e != nil {
		return e
	}
	if e = os.Rename(f.Name(), filepath.Join(s.Root, key(id)+".json")); e != nil {
		return e
	}
	dir, e := os.Open(s.Root)
	if e != nil {
		return e
	}
	defer dir.Close()
	return dir.Sync()
}

// Once durably marks intent BEFORE invoking the modem. A crash or unknown send
// result will never turn the same SIP transaction into a second carrier SMS.
func (s *Store) Once(id string, submit func() error) (Record, error) {
	var previous Record
	exists := false
	err := s.locked(func() error {
		previous, exists = s.Read(id)
		if exists {
			return nil
		}
		return s.Put(id, Record{State: "pending", Status: 503, Reason: "Submission pending"})
	})
	if err != nil {
		return Record{}, err
	}
	if exists {
		if previous.State == "pending" {
			previous.Status = 503
			previous.Reason = "Previous result unknown"
		}
		return previous, nil
	}
	result := Record{State: "done", Status: 200, Reason: "OK"}
	if e := submit(); e != nil {
		result.Status = 503
		result.Reason = "SMS submission failed or unknown"
		result.Error = e.Error()
	}
	if e := s.locked(func() error { return s.Put(id, result) }); e != nil {
		return Record{}, errors.New("sms_result_not_persisted")
	}
	return result, nil
}
func (s *Store) locked(fn func() error) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	if err := os.MkdirAll(s.Root, 0700); err != nil {
		return err
	}
	f, err := os.OpenFile(filepath.Join(s.Root, ".lock"), os.O_CREATE|os.O_RDWR, 0600)
	if err != nil {
		return err
	}
	defer f.Close()
	if err = syscall.Flock(int(f.Fd()), syscall.LOCK_EX); err != nil {
		return err
	}
	defer syscall.Flock(int(f.Fd()), syscall.LOCK_UN)
	return fn()
}

func (s *Store) Summary() map[string]any {
	result := map[string]any{"submitted": 0, "failed": 0, "uncertain": 0}
	entries, err := os.ReadDir(s.Root)
	if err != nil {
		return result
	}
	for _, entry := range entries {
		if entry.IsDir() || filepath.Ext(entry.Name()) != ".json" {
			continue
		}
		raw, e := os.ReadFile(filepath.Join(s.Root, entry.Name()))
		if e != nil {
			continue
		}
		var r Record
		if json.Unmarshal(raw, &r) != nil {
			continue
		}
		key := "submitted"
		if r.State != "done" {
			key = "uncertain"
		} else if r.Status >= 300 {
			key = "failed"
		}
		result[key] = result[key].(int) + 1
	}
	return result
}

// Completed receipts outlive SIP transaction timers by a wide margin, but do
// not grow forever. Uncertain intents require review and are never auto-removed.
func (s *Store) Prune(now time.Time) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	entries, e := os.ReadDir(s.Root)
	if os.IsNotExist(e) {
		return nil
	}
	if e != nil {
		return e
	}
	lock, e := os.OpenFile(filepath.Join(s.Root, ".lock"), os.O_CREATE|os.O_RDWR, 0600)
	if e != nil {
		return e
	}
	defer lock.Close()
	if e = syscall.Flock(int(lock.Fd()), syscall.LOCK_EX|syscall.LOCK_NB); e == syscall.EWOULDBLOCK {
		return nil
	} else if e != nil {
		return e
	}
	defer syscall.Flock(int(lock.Fd()), syscall.LOCK_UN)
	for _, entry := range entries {
		if entry.IsDir() || filepath.Ext(entry.Name()) != ".json" {
			continue
		}
		path := filepath.Join(s.Root, entry.Name())
		raw, e := os.ReadFile(path)
		if e != nil {
			continue
		}
		var r Record
		if json.Unmarshal(raw, &r) == nil && r.State == "done" && !r.Updated.IsZero() && now.Sub(r.Updated) > 30*24*time.Hour {
			if e = os.Remove(path); e != nil {
				return e
			}
		}
	}
	return nil
}
