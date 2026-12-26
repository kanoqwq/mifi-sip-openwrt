// Package phonebook stores private contacts and event-driven call history.
// It never opens a modem channel or controls a call.
package phonebook

import (
	"crypto/rand"
	"encoding/hex"
	"encoding/json"
	"errors"
	"io"
	"os"
	"path/filepath"
	"regexp"
	"sort"
	"strings"
	"sync"
	"time"
	"unicode"
	"unicode/utf8"

	"github.com/kanoqwq/e5-sip-gateway/internal/e5"
)

const MaxContacts = 500
const MaxCalls = 2000
const PageSize = 25

type Contact struct {
	ID     string `json:"id"`
	Name   string `json:"name"`
	Number string `json:"number"`
	Note   string `json:"note"`
}
type Call struct {
	ID        string     `json:"id"`
	Source    string     `json:"source"`
	Kind      string     `json:"kind"`
	Slot      *int       `json:"slot"`
	Direction string     `json:"direction"`
	Number    string     `json:"number"`
	Peer      string     `json:"peer,omitempty"`
	Started   time.Time  `json:"started"`
	Connected *time.Time `json:"connected,omitempty"`
	Ended     *time.Time `json:"ended,omitempty"`
	Result    string     `json:"result"`
	Seconds   int64      `json:"seconds"`
	Name      string     `json:"name,omitempty"`
}
type document struct {
	Version  int       `json:"version"`
	Contacts []Contact `json:"contacts"`
	Calls    []Call    `json:"calls"`
}
type Store struct {
	mu      sync.Mutex
	path    string
	data    document
	warning string
	Now     func() time.Time
}

func Open(path string) (*Store, error) {
	s := &Store{path: path, data: document{Version: 1, Contacts: []Contact{}, Calls: []Call{}}, Now: time.Now}
	f, err := os.Open(path)
	if err == nil {
		defer f.Close()
		d := json.NewDecoder(io.LimitReader(f, 4<<20))
		if d.Decode(&s.data) != nil || d.Decode(new(any)) != io.EOF || s.data.Version != 1 || len(s.data.Contacts) > MaxContacts || len(s.data.Calls) > MaxCalls {
			return nil, errors.New("phonebook_storage_invalid")
		}
	} else if !os.IsNotExist(err) {
		return nil, err
	}
	// A service restart is not evidence of a missed call or a normal hangup.
	err = s.change(func(d *document) error {
		for i := range d.Calls {
			if d.Calls[i].Ended == nil {
				d.Calls[i].Result = "interrupted"
				now := s.Now()
				d.Calls[i].Ended = &now
			}
		}
		return nil
	})
	if err != nil {
		return nil, err
	}
	return s, nil
}

func (s *Store) change(fn func(*document) error) error {
	next := s.data
	next.Contacts = append([]Contact{}, s.data.Contacts...)
	next.Calls = append([]Call{}, s.data.Calls...)
	if err := fn(&next); err != nil {
		return err
	}
	before, _ := json.Marshal(s.data)
	after, err := json.Marshal(next)
	if err != nil {
		return err
	}
	if string(before) == string(after) {
		return nil
	}
	if err = os.MkdirAll(filepath.Dir(s.path), 0700); err != nil {
		return err
	}
	f, err := os.CreateTemp(filepath.Dir(s.path), ".phonebook-*")
	if err != nil {
		return err
	}
	defer os.Remove(f.Name())
	if _, err = f.Write(after); err == nil {
		err = f.Sync()
	}
	if e := f.Close(); err == nil {
		err = e
	}
	if err != nil {
		return err
	}
	if err = os.Rename(f.Name(), s.path); err != nil {
		return err
	}
	s.data = next
	return nil
}

func id() string {
	var b [16]byte
	if _, err := rand.Read(b[:]); err != nil {
		panic(err)
	}
	return hex.EncodeToString(b[:])
}

var phone = regexp.MustCompile(`^\+?[0-9]{3,20}$`)
var validID = regexp.MustCompile(`^[a-f0-9]{32}$`)

// Normalize only the telephone user part, never digits in a SIP host/port.
func Number(value string) string {
	value = strings.TrimSpace(value)
	if start := strings.IndexByte(value, '<'); start >= 0 {
		if end := strings.IndexByte(value[start:], '>'); end >= 0 {
			value = value[start+1 : start+end]
		}
	}
	lower := strings.ToLower(value)
	for _, prefix := range []string{"sips:", "sip:", "tel:"} {
		if strings.HasPrefix(lower, prefix) {
			value = value[len(prefix):]
			break
		}
	}
	if i := strings.IndexAny(value, "@;?"); i >= 0 {
		value = value[:i]
	}
	value = strings.Map(func(r rune) rune {
		if unicode.IsSpace(r) || strings.ContainsRune("()-", r) {
			return -1
		}
		return r
	}, value)
	if !phone.MatchString(value) {
		return ""
	}
	return value
}
func clean(value string, limit int) bool {
	return len(value) <= limit && !strings.ContainsFunc(value, unicode.IsControl)
}

// Name resolves the same canonical telephone identity used by storage/history.
// It never matches subscriber digits taken from a SIP domain or a partial number.
func (s *Store) Name(number string) string {
	number = Number(number)
	if number == "" {
		return ""
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	for _, contact := range s.data.Contacts {
		if contact.Number == number {
			return contact.Name
		}
	}
	return ""
}

func (s *Store) Save(c Contact) (Contact, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	c.Name = strings.TrimSpace(c.Name)
	c.Note = strings.TrimSpace(c.Note)
	c.Number = Number(c.Number)
	validNote := utf8.ValidString(c.Note) && utf8.RuneCountInString(c.Note) <= 1000 && !strings.ContainsFunc(c.Note, func(r rune) bool { return unicode.IsControl(r) && r != '\n' && r != '\r' && r != '\t' })
	if c.Name == "" || !utf8.ValidString(c.Name) || utf8.RuneCountInString(c.Name) > 80 || !clean(c.Name, 320) || !validNote || c.Number == "" || c.ID != "" && !validID.MatchString(c.ID) {
		return c, errors.New("invalid_contact")
	}
	err := s.change(func(d *document) error {
		index := -1
		for i, old := range d.Contacts {
			if old.ID == c.ID {
				index = i
			}
			if old.Number == c.Number && old.ID != c.ID {
				return errors.New("contact_number_exists")
			}
		}
		if c.ID != "" && index < 0 {
			return errors.New("contact_not_found")
		}
		if index < 0 {
			if len(d.Contacts) >= MaxContacts {
				return errors.New("contacts_full")
			}
			c.ID = id()
			d.Contacts = append(d.Contacts, c)
		} else {
			d.Contacts[index] = c
		}
		return nil
	})
	return c, err
}
func (s *Store) Delete(kind, key string) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	if !validID.MatchString(key) {
		return errors.New("invalid_request")
	}
	return s.change(func(d *document) error {
		if kind == "contacts" {
			for i, c := range d.Contacts {
				if c.ID == key {
					d.Contacts = append(d.Contacts[:i], d.Contacts[i+1:]...)
					return nil
				}
			}
		} else if kind == "history" {
			for i, c := range d.Calls {
				if c.ID == key {
					if c.Ended == nil {
						return errors.New("history_call_active")
					}
					d.Calls = append(d.Calls[:i], d.Calls[i+1:]...)
					return nil
				}
			}
		}
		return errors.New("entry_not_found")
	})
}
func (s *Store) Clear() error {
	s.mu.Lock()
	defer s.mu.Unlock()
	return s.change(func(d *document) error {
		keep := []Call{}
		for _, c := range d.Calls {
			if c.Ended == nil {
				keep = append(keep, c)
			}
		}
		d.Calls = keep
		return nil
	})
}
func bounds(offset, total int) (int, int) {
	if offset > total {
		offset = total
	}
	end := offset + PageSize
	if end > total {
		end = total
	}
	return offset, end
}
func (s *Store) List(kind, query string, offset int) (map[string]any, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if offset < 0 || len(query) > 256 {
		return nil, errors.New("invalid_request")
	}
	query = strings.ToLower(strings.TrimSpace(query))
	if kind == "contacts" {
		rows := []Contact{}
		for _, c := range s.data.Contacts {
			if strings.Contains(strings.ToLower(c.Name+" "+c.Number+" "+c.Note), query) {
				rows = append(rows, c)
			}
		}
		sort.Slice(rows, func(i, j int) bool { return strings.ToLower(rows[i].Name) < strings.ToLower(rows[j].Name) })
		a, b := bounds(offset, len(rows))
		return map[string]any{"ok": true, "entries": rows[a:b], "offset": a, "total": len(rows)}, nil
	}
	if kind != "history" {
		return nil, errors.New("invalid_request")
	}
	rows := []Call{}
	names := map[string]string{}
	for _, c := range s.data.Contacts {
		names[c.Number] = c.Name
	}
	for _, c := range s.data.Calls {
		if c.Kind != "internal" {
			c.Name = names[Number(c.Number)]
		}
		if !strings.Contains(strings.ToLower(c.Name+" "+c.Number+" "+c.Peer), query) {
			continue
		}
		if c.Connected != nil && c.Result != "interrupted" {
			end := s.Now()
			if c.Ended != nil {
				end = *c.Ended
			}
			c.Seconds = max(0, int64(end.Sub(*c.Connected).Seconds()))
		}
		rows = append(rows, c)
	}
	sort.SliceStable(rows, func(i, j int) bool { return rows[i].Started.After(rows[j].Started) })
	a, b := bounds(offset, len(rows))
	return map[string]any{"ok": true, "entries": rows[a:b], "offset": a, "total": len(rows), "warning": s.warning}, nil
}

func finish(c *Call, now time.Time) {
	c.Ended = &now
	if c.Connected != nil {
		c.Result = "answered"
	} else if c.Direction == "incoming" {
		c.Result = "missed"
	} else {
		c.Result = "not_answered"
	}
}
func update(d *document, key, kind, direction, number, peer string, slot *int, state string, now time.Time) {
	index := -1
	for i := range d.Calls {
		if d.Calls[i].Source == key && d.Calls[i].Ended == nil {
			index = i
			break
		}
	}
	if index < 0 {
		if state == "terminated" {
			return
		}
		d.Calls = append(d.Calls, Call{ID: id(), Source: key, Kind: kind, Slot: slot, Direction: direction, Number: number, Peer: peer, Started: now, Result: "ringing"})
		index = len(d.Calls) - 1
	}
	c := &d.Calls[index]
	if number != "" {
		c.Number = number
	}
	if slot != nil {
		v := *slot
		c.Slot = &v
	}
	if state == "active" || state == "held" {
		if c.Connected == nil {
			c.Connected = &now
		}
		c.Result = "active"
	}
	if state == "terminated" {
		finish(c, now)
	}
}
func trim(d *document) {
	for len(d.Calls) > MaxCalls {
		index := -1
		for i, c := range d.Calls {
			if c.Ended != nil {
				index = i
				break
			}
		}
		if index < 0 {
			break
		}
		d.Calls = append(d.Calls[:index], d.Calls[index+1:]...)
	}
}
func (s *Store) Observe(snapshot e5.Snapshot) error {
	if !snapshot.ObserverReady {
		return nil
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	return s.historyChange(func(d *document) error {
		now := s.Now()
		seen := map[string]bool{}
		for _, c := range snapshot.Calls {
			if c.ID == "" || c.Card != nil && (*c.Card < 0 || *c.Card > 1) {
				continue
			}
			key := "cellular:" + c.ID
			seen[key] = true
			if c.Direction != "incoming" && c.Direction != "outgoing" {
				continue
			}
			if c.State != "active" && c.State != "held" && c.State != "terminated" && c.State != "ringing-in" && c.State != "ringing-out" && c.State != "dialing" && c.State != "waiting" {
				continue
			}
			number := Number(c.Number)
			if number == "" {
				number = strings.TrimSpace(c.Number)
				if !clean(number, 160) {
					number = ""
				}
			}
			update(d, key, "cellular", c.Direction, number, "", c.Card, c.State, now)
		}
		for i := range d.Calls {
			c := &d.Calls[i]
			if c.Kind == "cellular" && c.Ended == nil && !seen[c.Source] {
				finish(c, now)
			}
		}
		trim(d)
		return nil
	})
}
func (s *Store) Internal(key, caller, callee, state string) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	return s.historyChange(func(d *document) error {
		update(d, "internal:"+key, "internal", "internal", caller, callee, nil, state, s.Now())
		trim(d)
		return nil
	})
}

func (s *Store) historyChange(fn func(*document) error) error {
	err := s.change(fn)
	s.warning = ""
	if err != nil {
		s.warning = "call_history_write_failed"
	}
	return err
}
