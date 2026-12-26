// Package openapi exposes scoped application capabilities through the existing
// HTTPS CGI entry point. Its HTTP and administration sockets remain private.
package openapi

import (
	"bytes"
	"crypto/rand"
	"crypto/sha256"
	"crypto/subtle"
	"encoding/base64"
	"encoding/hex"
	"encoding/json"
	"errors"
	"io"
	"os"
	"path/filepath"
	"sort"
	"strings"
	"sync"
	"time"
	"unicode/utf8"
)

var Scopes = []string{"status.read", "events.read", "sms.read", "sms.write", "calls.read", "calls.write", "mailbox.read", "mailbox.write", "recordings.read", "recordings.write"}

type Key struct {
	ID       string     `json:"id"`
	Name     string     `json:"name"`
	Enabled  bool       `json:"enabled"`
	Scopes   []string   `json:"scopes"`
	Slots    []int      `json:"slots"`
	Created  time.Time  `json:"created"`
	Expires  *time.Time `json:"expires,omitempty"`
	Revision uint64     `json:"revision"`
	Hash     string     `json:"hash,omitempty"`
	LastUsed *time.Time `json:"last_used,omitempty"`
}

func (k Key) Allows(scope string) bool {
	for _, s := range k.Scopes {
		if s == scope {
			return true
		}
	}
	return false
}
func (k Key) Slot(slot int) bool {
	for _, s := range k.Slots {
		if s == slot {
			return true
		}
	}
	return false
}
func copyKey(k Key) Key {
	k.Scopes = append([]string{}, k.Scopes...)
	k.Slots = append([]int{}, k.Slots...)
	if k.Expires != nil {
		t := *k.Expires
		k.Expires = &t
	}
	return k
}
func (k Key) active(now time.Time) bool {
	return k.Enabled && (k.Expires == nil || now.Before(*k.Expires))
}

type keyFile struct {
	Version int   `json:"version"`
	Enabled bool  `json:"enabled"`
	Keys    []Key `json:"keys"`
}
type Keys struct {
	Path    string
	mu      sync.Mutex
	state   keyFile
	changed chan struct{}
	used    map[string]time.Time
}

func randomID(n int) (string, error) {
	b := make([]byte, n)
	_, e := rand.Read(b)
	return hex.EncodeToString(b), e
}
func strictJSON(raw []byte, v any) error {
	if !utf8.Valid(raw) {
		return errors.New("invalid_request")
	}
	d := json.NewDecoder(bytes.NewReader(raw))
	d.DisallowUnknownFields()
	if d.Decode(v) != nil || d.Decode(new(any)) != io.EOF {
		return errors.New("invalid_request")
	}
	return nil
}
func privateRoot(path string) error {
	if e := os.MkdirAll(path, 0700); e != nil {
		return e
	}
	info, e := os.Lstat(path)
	if e != nil {
		return e
	}
	if !info.IsDir() || info.Mode()&os.ModeSymlink != 0 {
		return errors.New("unsafe_api_storage")
	}
	return os.Chmod(path, 0700)
}
func privateRead(path string, max int64) ([]byte, error) {
	info, e := os.Lstat(path)
	if e != nil {
		return nil, e
	}
	if !info.Mode().IsRegular() || info.Size() > max || info.Mode()&os.ModeSymlink != 0 {
		return nil, errors.New("unsafe_api_storage")
	}
	return os.ReadFile(path)
}
func saveJSON(path string, value any) error {
	if e := privateRoot(filepath.Dir(path)); e != nil {
		return e
	}
	if info, e := os.Lstat(path); e == nil && !info.Mode().IsRegular() {
		return errors.New("unsafe_api_storage")
	} else if e != nil && !os.IsNotExist(e) {
		return e
	}
	f, e := os.CreateTemp(filepath.Dir(path), ".api-*")
	if e != nil {
		return e
	}
	defer os.Remove(f.Name())
	e = json.NewEncoder(f).Encode(value)
	if e == nil {
		e = f.Sync()
	}
	if c := f.Close(); e == nil {
		e = c
	}
	if e != nil {
		return e
	}
	if e = os.Rename(f.Name(), path); e != nil {
		return e
	}
	d, e := os.Open(filepath.Dir(path))
	if e != nil {
		return e
	}
	defer d.Close()
	return d.Sync()
}
func validKey(k Key) bool {
	if strings.TrimSpace(k.Name) == "" || len(k.Name) > 128 || strings.ContainsAny(k.Name, "\x00\r\n") || len(k.Scopes) == 0 || len(k.Slots) == 0 {
		return false
	}
	seen := map[string]bool{}
	for _, s := range k.Scopes {
		ok := false
		for _, v := range Scopes {
			if s == v {
				ok = true
			}
		}
		if !ok || seen[s] {
			return false
		}
		seen[s] = true
	}
	slots := map[int]bool{}
	for _, s := range k.Slots {
		if s < 0 || s > 1 || slots[s] {
			return false
		}
		slots[s] = true
	}
	return true
}
func (s *Keys) Init() error {
	s.mu.Lock()
	defer s.mu.Unlock()
	if e := privateRoot(filepath.Dir(s.Path)); e != nil {
		return e
	}
	s.state = keyFile{Version: 1, Keys: []Key{}}
	raw, e := privateRead(s.Path, 65536)
	if e == nil {
		if e = strictJSON(raw, &s.state); e != nil {
			return e
		}
	} else if !os.IsNotExist(e) {
		return e
	}
	if s.state.Version != 1 || len(s.state.Keys) > 32 {
		return errors.New("invalid_api_keys")
	}
	seen := map[string]bool{}
	for _, k := range s.state.Keys {
		b, e := hex.DecodeString(k.Hash)
		if !validKey(k) || len(k.ID) != 32 || k.Revision == 0 || e != nil || len(b) != 32 || seen[k.ID] {
			return errors.New("invalid_api_keys")
		}
		if _, e = hex.DecodeString(k.ID); e != nil {
			return errors.New("invalid_api_keys")
		}
		seen[k.ID] = true
	}
	s.changed = make(chan struct{})
	s.used = map[string]time.Time{}
	return nil
}
func (s *Keys) watchLocked()           { close(s.changed); s.changed = make(chan struct{}) }
func (s *Keys) Watch() <-chan struct{} { s.mu.Lock(); defer s.mu.Unlock(); return s.changed }
func (s *Keys) List() (bool, []Key) {
	s.mu.Lock()
	defer s.mu.Unlock()
	out := make([]Key, len(s.state.Keys))
	for i, k := range s.state.Keys {
		k = copyKey(k)
		k.Hash = ""
		if t, ok := s.used[k.ID]; ok {
			k.LastUsed = &t
		}
		out[i] = k
	}
	return s.state.Enabled, out
}
func (s *Keys) Enable(enabled bool) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	next := s.state
	next.Enabled = enabled
	if e := saveJSON(s.Path, next); e != nil {
		return e
	}
	s.state = next
	s.watchLocked()
	return nil
}
func (s *Keys) Create(k Key) (Key, string, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if !validKey(k) || (k.Expires != nil && !time.Now().Before(*k.Expires)) {
		return Key{}, "", errors.New("invalid_api_key")
	}
	if len(s.state.Keys) >= 32 {
		return Key{}, "", errors.New("too_many_api_keys")
	}
	id, e := randomID(16)
	if e != nil {
		return Key{}, "", e
	}
	k.ID = id
	k.Created = time.Now().UTC()
	k.Revision = 1
	k.Enabled = true
	return s.saveSecretLocked(k, false)
}
func (s *Keys) saveSecretLocked(k Key, replace bool) (Key, string, error) {
	k = copyKey(k)
	b := make([]byte, 32)
	if _, e := rand.Read(b); e != nil {
		return Key{}, "", e
	}
	token := "e5api_" + k.ID + "_" + base64.RawURLEncoding.EncodeToString(b)
	sum := sha256.Sum256([]byte(token))
	k.Hash = hex.EncodeToString(sum[:])
	sort.Strings(k.Scopes)
	sort.Ints(k.Slots)
	next := s.state
	next.Keys = append([]Key{}, s.state.Keys...)
	if replace {
		for i, v := range next.Keys {
			if v.ID == k.ID {
				next.Keys[i] = k
			}
		}
	} else {
		next.Keys = append(next.Keys, k)
	}
	if e := saveJSON(s.Path, next); e != nil {
		return Key{}, "", e
	}
	s.state = next
	s.watchLocked()
	k.Hash = ""
	return k, token, nil
}
func (s *Keys) Update(id string, enabled bool) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	next := s.state
	next.Keys = append([]Key{}, s.state.Keys...)
	for i, k := range next.Keys {
		if k.ID == id {
			next.Keys[i].Enabled = enabled
			next.Keys[i].Revision++
			if e := saveJSON(s.Path, next); e != nil {
				return e
			}
			s.state = next
			s.watchLocked()
			return nil
		}
	}
	return errors.New("api_key_not_found")
}
func (s *Keys) Edit(value Key) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	if !validKey(value) || (value.Expires != nil && !time.Now().Before(*value.Expires)) {
		return errors.New("invalid_api_key")
	}
	next := s.state
	next.Keys = append([]Key{}, s.state.Keys...)
	for i, k := range next.Keys {
		if k.ID == value.ID {
			k.Name = value.Name
			k.Scopes = append([]string{}, value.Scopes...)
			k.Slots = append([]int{}, value.Slots...)
			k.Expires = value.Expires
			k.Revision++
			next.Keys[i] = k
			if e := saveJSON(s.Path, next); e != nil {
				return e
			}
			s.state = next
			s.watchLocked()
			return nil
		}
	}
	return errors.New("api_key_not_found")
}
func (s *Keys) Rotate(id string) (Key, string, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	for _, k := range s.state.Keys {
		if k.ID == id {
			k.Revision++
			return s.saveSecretLocked(k, true)
		}
	}
	return Key{}, "", errors.New("api_key_not_found")
}
func (s *Keys) Delete(id string) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	next := s.state
	next.Keys = []Key{}
	found := false
	for _, k := range s.state.Keys {
		if k.ID == id {
			found = true
		} else {
			next.Keys = append(next.Keys, k)
		}
	}
	if !found {
		return errors.New("api_key_not_found")
	}
	if e := saveJSON(s.Path, next); e != nil {
		return e
	}
	s.state = next
	delete(s.used, id)
	s.watchLocked()
	return nil
}
func (s *Keys) Authenticate(token string) (Key, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if !s.state.Enabled || len(token) != 6+32+1+43 {
		return Key{}, errors.New("unauthorized")
	}
	sum := sha256.Sum256([]byte(token))
	for _, k := range s.state.Keys {
		b, _ := hex.DecodeString(k.Hash)
		if subtle.ConstantTimeCompare(sum[:], b) == 1 && k.active(time.Now()) {
			s.used[k.ID] = time.Now().UTC()
			k.Hash = ""
			return copyKey(k), nil
		}
	}
	return Key{}, errors.New("unauthorized")
}
func (s *Keys) Live(k Key) bool {
	s.mu.Lock()
	defer s.mu.Unlock()
	if !s.state.Enabled {
		return false
	}
	for _, v := range s.state.Keys {
		if v.ID == k.ID {
			return v.Revision == k.Revision && v.active(time.Now())
		}
	}
	return false
}
