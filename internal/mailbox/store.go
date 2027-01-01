package mailbox

import (
	"bytes"
	"crypto/rand"
	"encoding/binary"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"regexp"
	"sort"
	"strings"
	"sync"
	"syscall"
	"time"
)

const Quota int64 = 64 << 20
const MaxRecordingSeconds = 600
const maxMailboxAudioBytes = Quota - 65536

var validID = regexp.MustCompile(`^[a-f0-9]{32}$`)

type SlotSettings struct {
	Enabled            bool     `json:"enabled"`
	Delay              int      `json:"delay"`
	RingBudget         int      `json:"ring_budget"`
	MaxSeconds         int      `json:"max_seconds"`
	GreetingDelayMS    int      `json:"greeting_delay_ms"`
	GreetingMixPercent int      `json:"greeting_mix_percent"`
	Whitelist          []string `json:"whitelist"`
}

// Missing fields in existing settings use the new default; an explicit zero
// still means play immediately. Keep unknown-field checks in this decoder.
func (s *SlotSettings) UnmarshalJSON(raw []byte) error {
	type plain SlotSettings
	v := plain{GreetingDelayMS: 500, GreetingMixPercent: 5}
	d := json.NewDecoder(bytes.NewReader(raw))
	d.DisallowUnknownFields()
	if err := d.Decode(&v); err != nil {
		return err
	}
	if d.Decode(new(any)) != io.EOF {
		return errors.New("invalid_mailbox_settings")
	}
	*s = SlotSettings(v)
	return nil
}

type Settings struct {
	Slots [2]SlotSettings `json:"slots"`
}

func Defaults() Settings {
	s := Settings{}
	for i := range s.Slots {
		s.Slots[i] = SlotSettings{Delay: 10, RingBudget: 30, MaxSeconds: 120, GreetingDelayMS: 500, GreetingMixPercent: 5}
	}
	return s
}
func (s Settings) Validate() error {
	for _, v := range s.Slots {
		if v.GreetingMixPercent < 0 || v.GreetingMixPercent > 100 {
			return errors.New("invalid_greeting_mix")
		}
		if err := validateWhitelist(v.Whitelist); err != nil {
			return err
		}
		if v.GreetingDelayMS < 0 || v.GreetingDelayMS > 10000 {
			return errors.New("invalid_greeting_delay")
		}
		if v.RingBudget < 10 || v.RingBudget > 60 || v.Delay < 1 || v.Delay > v.RingBudget-5 || v.MaxSeconds < 5 || v.MaxSeconds > MaxRecordingSeconds {
			return errors.New("invalid_mailbox_settings")
		}
	}
	return nil
}

type Entry struct {
	ID      string    `json:"id"`
	Slot    int       `json:"slot"`
	Number  string    `json:"number"`
	Title   string    `json:"title"`
	Note    string    `json:"note"`
	Created time.Time `json:"created"`
	Seconds float64   `json:"seconds"`
	Read    bool      `json:"read"`
	State   string    `json:"state"`
	Error   string    `json:"error,omitempty"`
}
type upload struct {
	slot    int
	created time.Time
}
type Store struct {
	// Changed is configured before starting workers. It must not reenter Store.
	Changed        func(kind, id string, slot int)
	active         string
	Root           string
	RecordingLimit int // zero keeps the voicemail limit; call recordings opt into up to one hour
	mu             sync.Mutex
	uploads        map[string]upload
	reserved       int64
}

func token() (string, error) {
	var b [16]byte
	_, err := rand.Read(b[:])
	return hex.EncodeToString(b[:]), err
}
func privateDir(path string) error {
	if err := os.MkdirAll(path, 0700); err != nil {
		return err
	}
	f, err := os.Lstat(path)
	if err != nil {
		return err
	}
	if !f.IsDir() || f.Mode()&os.ModeSymlink != 0 {
		return errors.New("unsafe_mailbox_path")
	}
	return os.Chmod(path, 0700)
}
func regular(path string) (os.FileInfo, error) {
	f, err := os.Lstat(path)
	if err != nil {
		return nil, err
	}
	if !f.Mode().IsRegular() || f.Mode()&os.ModeSymlink != 0 {
		return nil, errors.New("unsafe_mailbox_file")
	}
	return f, nil
}
func syncDir(path string) error {
	f, e := os.Open(path)
	if e != nil {
		return e
	}
	defer f.Close()
	return f.Sync()
}
func atomic(path string, value any) error {
	f, err := os.CreateTemp(filepath.Dir(path), ".json-*")
	if err != nil {
		return err
	}
	defer os.Remove(f.Name())
	err = json.NewEncoder(f).Encode(value)
	if err == nil {
		err = f.Sync()
	}
	if e := f.Close(); err == nil {
		err = e
	}
	if err != nil {
		return err
	}
	if err = os.Rename(f.Name(), path); err != nil {
		return err
	}
	return syncDir(filepath.Dir(path))
}
func readJSON(path string, value any) error {
	info, err := regular(path)
	if err != nil {
		return err
	}
	if info.Size() > 16384 {
		return errors.New("invalid_mailbox_json")
	}
	f, err := os.Open(path)
	if err != nil {
		return err
	}
	defer f.Close()
	d := json.NewDecoder(io.LimitReader(f, 16385))
	d.DisallowUnknownFields()
	if err = d.Decode(value); err != nil {
		return err
	}
	if d.Decode(new(any)) != io.EOF {
		return errors.New("invalid_mailbox_json")
	}
	return nil
}
func (s *Store) recordingLimit() int {
	if s.RecordingLimit > 0 && s.RecordingLimit <= 3600 {
		return s.RecordingLimit
	}
	return MaxRecordingSeconds
}
func (s *Store) CapacitySeconds(rate int) (int, error) {
	if !validRate(rate) {
		return 0, errors.New("invalid_recording")
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	// Reserve only available quota, with filesystem free-space validation in Begin.
	used, err := s.usedLocked()
	if err != nil {
		return 0, err
	}
	available := Quota - used - s.reserved - 65536
	var fs syscall.Statfs_t
	if err = syscall.Statfs(s.Root, &fs); err != nil {
		return 0, err
	}
	free := int64(fs.Bavail)*int64(fs.Bsize) - s.reserved - 65536 - (1 << 20)
	if free < available {
		available = free
	}
	seconds := int(available / int64(rate*2))
	if seconds > s.recordingLimit() {
		seconds = s.recordingLimit()
	}
	if seconds < 5 {
		return 0, fmt.Errorf("mailbox_quota_exceeded")
	}
	return seconds, nil
}
func (s *Store) Init() error {
	s.mu.Lock()
	defer s.mu.Unlock()
	if err := privateDir(s.Root); err != nil {
		return err
	}
	if err := privateDir(filepath.Join(s.Root, "messages")); err != nil {
		return err
	}
	s.uploads = map[string]upload{}
	s.reserved = 0
	s.active = ""
	if err := s.cleanupUploadsLocked(); err != nil {
		return err
	}
	// Recover only our interrupted recordings; never sweep arbitrary backups.
	entries, err := os.ReadDir(filepath.Join(s.Root, "messages"))
	if err != nil {
		return err
	}
	for _, f := range entries {
		if !strings.HasSuffix(f.Name(), ".json") {
			continue
		}
		id := strings.TrimSuffix(f.Name(), ".json")
		if !validID.MatchString(id) {
			continue
		}
		var entry Entry
		if readJSON(s.meta(id), &entry) != nil || entry.State != "recording" {
			continue
		}
		state, why := "interrupted", "service_interrupted"
		part := s.audio(id) + ".part"
		info, e := regular(part)
		if os.IsNotExist(e) {
			// A reset can occur after the audio rename but before its index.
			finalInfo, statError := regular(s.audio(id))
			var final *os.File
			if statError == nil {
				final, _ = os.Open(s.audio(id))
			}
			if final != nil {
				wave, checkError := Inspect(final, finalInfo.Size(), maxMailboxAudioBytes)
				if checkError == nil {
					entry.Seconds = float64(wave.Bytes) / float64(wave.Rate*2)
					entry.State, entry.Error = state, why
					final.Close()
					if err = atomic(s.meta(id), entry); err != nil {
						return err
					}
					continue
				}
			}
			if final != nil {
				final.Close()
			}
		}
		if e == nil && info.Size() >= 46 && info.Size() <= maxMailboxAudioBytes+44 {
			n := (info.Size() - 44) / 2 * 2
			rate := SampleRate
			file, e := os.OpenFile(part, os.O_RDWR, 0600)
			if e == nil {
				// The initial header records the rate even before lengths are
				// committed. Repair the lengths and preserve that rate on restart.
				var header [44]byte
				if _, e = file.ReadAt(header[:], 0); e == nil {
					rate = int(binary.LittleEndian.Uint32(header[24:28]))
					if !validRate(rate) {
						e = errors.New("invalid_voicemail_wav")
					} else {
						_, e = file.WriteAt(headerAt(uint32(n), rate), 0)
					}
				}
				if e == nil {
					e = file.Truncate(n + 44)
				}
				if e == nil {
					e = file.Sync()
				}
				file.Close()
			}
			if e == nil {
				e = os.Rename(part, s.audio(id))
			}
			if e == nil {
				entry.Seconds = float64(n) / float64(rate*2)
			} else {
				state, why = "error", "recording_recovery_failed"
			}
		} else {
			state, why = "error", "recording_empty_or_invalid"
		}
		entry.State, entry.Error = state, why
		if err = atomic(s.meta(id), entry); err != nil {
			return err
		}
	}
	return syncDir(filepath.Join(s.Root, "messages"))
}
func (s *Store) meta(id string) string  { return filepath.Join(s.Root, "messages", id+".json") }
func (s *Store) audio(id string) string { return filepath.Join(s.Root, "messages", id+".wav") }
func (s *Store) Settings() (Settings, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	return s.settingsLocked()
}
func (s *Store) settingsLocked() (Settings, error) {
	var v Settings
	err := readJSON(filepath.Join(s.Root, "settings.json"), &v)
	if os.IsNotExist(err) {
		return Defaults(), nil
	}
	if err == nil {
		err = v.Validate()
	}
	return v, err
}
func (s *Store) SaveSettings(v Settings) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	if err := v.Validate(); err != nil {
		return err
	}
	if e := atomic(filepath.Join(s.Root, "settings.json"), v); e != nil {
		return e
	}
	for slot := 0; slot < 2; slot++ {
		s.signal("settings.changed", "", slot)
	}
	return nil
}
func (s *Store) UpdateSlot(slot int, value SlotSettings) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	if slot < 0 || slot > 1 {
		return errors.New("invalid_slot")
	}
	v, e := s.settingsLocked()
	if e != nil {
		return e
	}
	v.Slots[slot] = value
	if e = v.Validate(); e != nil {
		return e
	}
	if e = atomic(filepath.Join(s.Root, "settings.json"), v); e != nil {
		return e
	}
	s.signal("settings.changed", "", slot)
	return nil
}
func (s *Store) signal(kind, id string, slot int) {
	if s.Changed != nil {
		s.Changed(kind, id, slot)
	}
}
func (s *Store) listLocked() ([]Entry, error) {
	files, err := os.ReadDir(filepath.Join(s.Root, "messages"))
	if err != nil {
		return nil, err
	}
	rows := []Entry{}
	for _, f := range files {
		if !strings.HasSuffix(f.Name(), ".json") {
			continue
		}
		id := strings.TrimSuffix(f.Name(), ".json")
		if !validID.MatchString(id) {
			continue
		}
		var v Entry
		if readJSON(s.meta(id), &v) != nil || v.ID != id || v.Slot < 0 || v.Slot > 1 {
			info, e := regular(s.meta(id))
			if e != nil {
				return nil, e
			}
			v = Entry{ID: id, Slot: -1, Created: info.ModTime(), State: "error", Error: "invalid_mailbox_record"}
			if audio, e := regular(s.audio(id)); e == nil && audio.Size() > 44 && audio.Size() <= maxMailboxAudioBytes+44 {
				v.Seconds = float64(audio.Size()-44) / BytesPerSecond
			}
		} else if v.State == "recording" && s.active != id {
			v.State, v.Error = "interrupted", "recording_index_not_finalized"
		}
		rows = append(rows, v)
	}
	sort.Slice(rows, func(i, j int) bool { return rows[i].Created.After(rows[j].Created) })
	return rows, nil
}
func (s *Store) List() ([]Entry, error) { s.mu.Lock(); defer s.mu.Unlock(); return s.listLocked() }
func (s *Store) Edit(id, title, note string, read bool) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	if !validID.MatchString(id) || len(title) > 256 || len(note) > 4096 || strings.ContainsAny(title, "\x00\r\n") || strings.ContainsRune(note, 0) {
		return errors.New("invalid_mailbox_edit")
	}
	var v Entry
	if err := readJSON(s.meta(id), &v); err != nil {
		return err
	}
	v.Title, v.Note, v.Read = title, note, read
	if e := atomic(s.meta(id), v); e != nil {
		return e
	}
	s.signal("message.updated", id, v.Slot)
	return nil
}
func (s *Store) Delete(id string) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	if !validID.MatchString(id) {
		return errors.New("invalid_mailbox_id")
	}
	if _, err := regular(s.meta(id)); err != nil {
		return err
	}
	if s.active == id {
		return errors.New("recording_busy")
	}
	entry := Entry{Slot: -1}
	_ = readJSON(s.meta(id), &entry)
	// Remove the index last. A failed audio delete remains visible/retryable.
	for _, path := range []string{s.audio(id), s.audio(id) + ".part"} {
		if _, err := regular(path); err == nil {
			if err = os.Remove(path); err != nil {
				return err
			}
		} else if !os.IsNotExist(err) {
			return err
		}
	}
	if err := os.Remove(s.meta(id)); err != nil {
		return err
	}
	if e := syncDir(filepath.Dir(s.meta(id))); e != nil {
		return e
	}
	s.signal("message.deleted", id, entry.Slot)
	return nil
}
func (s *Store) usedLocked() (int64, error) {
	var used int64
	err := filepath.Walk(s.Root, func(path string, f os.FileInfo, e error) error {
		if e != nil {
			return e
		}
		if f.Mode()&os.ModeSymlink != 0 {
			return errors.New("unsafe_mailbox_file")
		}
		if f.Mode().IsRegular() {
			used += f.Size()
		}
		return nil
	})
	if err != nil {
		return 0, err
	}
	return used, nil
}
func (s *Store) spaceLocked(reserve int64) error {
	used, err := s.usedLocked()
	if err != nil {
		return err
	}
	if used+s.reserved+reserve > Quota {
		return errors.New("mailbox_quota_exceeded")
	}
	var fs syscall.Statfs_t
	if err = syscall.Statfs(s.Root, &fs); err != nil {
		return err
	}
	if uint64(fs.Bavail)*uint64(fs.Bsize) < uint64(s.reserved+reserve+(1<<20)) {
		return errors.New("mailbox_storage_full")
	}
	return nil
}
func (s *Store) Greeting(slot int) ([]byte, int, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if slot < 0 || slot > 1 {
		return nil, 0, errors.New("invalid_slot")
	}
	f, size, err := s.openGreetingLocked(slot)
	if os.IsNotExist(err) {
		return DefaultGreeting(), SampleRate, nil
	}
	if err != nil {
		return nil, 0, err
	}
	defer f.Close()
	part, _, err := greetingParts(f, size, false)
	if err != nil {
		return nil, 0, err
	}
	data := make([]byte, part.wave.Bytes)
	_, err = f.ReadAt(data, part.offset+part.wave.Offset)
	return data, part.wave.Rate, err
}
func (s *Store) DeleteGreeting(slot int) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	if slot < 0 || slot > 1 {
		return errors.New("invalid_slot")
	}
	paths := []string{}
	for _, ext := range []string{"wav", "audio"} {
		path := filepath.Join(s.Root, fmt.Sprintf("greeting-%d.%s", slot, ext))
		if _, err := regular(path); os.IsNotExist(err) {
			continue
		} else if err != nil {
			return err
		}
		paths = append(paths, path)
	}
	for _, path := range paths {
		if err := os.Remove(path); err != nil {
			return err
		}
	}
	if e := syncDir(s.Root); e != nil {
		return e
	}
	s.signal("greeting.changed", "", slot)
	return nil
}

func (s *Store) UploadStart(slot int) (string, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if slot < 0 || slot > 1 {
		return "", errors.New("invalid_slot")
	}
	if err := s.cleanupUploadsLocked(); err != nil {
		return "", err
	}
	if err := s.spaceLocked(0); err != nil {
		return "", err
	}
	if len(s.uploads) >= 4 {
		return "", errors.New("upload_busy")
	}
	id, err := token()
	if err != nil {
		return "", err
	}
	f, err := os.OpenFile(filepath.Join(s.Root, ".upload-"+id), os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0600)
	if err != nil {
		return "", err
	}
	f.Close()
	s.uploads[id] = upload{slot: slot, created: time.Now()}
	return id, nil
}

func (s *Store) cleanupUploadsLocked() error {
	entries, err := os.ReadDir(s.Root)
	if err != nil {
		return err
	}
	for _, entry := range entries {
		id := strings.TrimPrefix(entry.Name(), ".upload-")
		if id == entry.Name() || !validID.MatchString(id) {
			continue
		}
		path := filepath.Join(s.Root, entry.Name())
		info, err := regular(path)
		if err != nil {
			return err
		}
		age := time.Since(info.ModTime())
		if u, exists := s.uploads[id]; exists {
			age = time.Since(u.created)
		}
		if age <= 15*time.Minute {
			continue
		}
		if err = os.Remove(path); err != nil {
			return err
		}
		delete(s.uploads, id)
	}
	return nil
}
func (s *Store) UploadCancel(id string) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	if _, ok := s.uploads[id]; !ok {
		return errors.New("upload_not_found")
	}
	if err := os.Remove(filepath.Join(s.Root, ".upload-"+id)); err != nil && !os.IsNotExist(err) {
		return err
	}
	delete(s.uploads, id)
	return nil
}
func (s *Store) UploadChunk(id string, offset int64, data []byte, final bool) (int64, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	u, ok := s.uploads[id]
	if !ok || !validID.MatchString(id) || time.Since(u.created) > 15*time.Minute {
		return 0, errors.New("upload_not_found")
	}
	path := filepath.Join(s.Root, ".upload-"+id)
	info, err := regular(path)
	if err != nil {
		return 0, err
	}
	if offset != info.Size() || len(data) > 24576 || offset > maxGreetingUploadBytes-int64(len(data)) {
		return 0, errors.New("invalid_upload_chunk")
	}
	if err := s.spaceLocked(int64(len(data))); err != nil {
		return 0, err
	}
	f, err := os.OpenFile(path, os.O_RDWR|os.O_APPEND, 0600)
	if err != nil {
		return 0, err
	}
	defer f.Close()
	if _, err = f.Write(data); err != nil {
		return 0, err
	}
	next := offset + int64(len(data))
	if !final {
		return next, nil
	}
	if _, _, err = greetingParts(f, next, true); err != nil {
		return next, err
	}
	if err = f.Sync(); err != nil {
		return next, err
	}
	if err = os.Rename(path, filepath.Join(s.Root, fmt.Sprintf("greeting-%d.audio", u.slot))); err != nil {
		return next, err
	}
	delete(s.uploads, id)
	if e := syncDir(s.Root); e != nil {
		return next, e
	}
	s.signal("greeting.changed", "", u.slot)
	return next, nil
}
func (s *Store) AudioChunk(id string, offset int64) ([]byte, int64, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if !validID.MatchString(id) || offset < 0 {
		return nil, 0, errors.New("invalid_mailbox_id")
	}
	if _, err := regular(s.meta(id)); err != nil {
		return nil, 0, err
	}
	if s.active == id {
		return nil, 0, errors.New("recording_busy")
	}
	info, err := regular(s.audio(id))
	if err != nil {
		return nil, 0, err
	}
	f, err := os.Open(s.audio(id))
	if err != nil {
		return nil, 0, err
	}
	defer f.Close()
	if _, err = Inspect(f, info.Size(), maxMailboxAudioBytes); err != nil {
		return nil, 0, err
	}
	if offset > info.Size() {
		return nil, 0, errors.New("invalid_audio_offset")
	}
	n := info.Size() - offset
	if n > 24576 {
		n = 24576
	}
	data := make([]byte, n)
	_, err = f.ReadAt(data, offset)
	return data, info.Size(), err
}
