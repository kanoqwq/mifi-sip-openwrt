package mailbox

import (
	"encoding/binary"
	"errors"
	"math"
	"os"
	"sync"
	"time"
)

// DefaultGreeting is a short bounded beep, not a fabricated speech prompt.
// Users can replace it with a spoken WAV converted locally by the browser.
func DefaultGreeting() []byte {
	pcm := make([]byte, SampleRate*2/2)
	for i := 0; i < len(pcm)/2; i++ {
		v := int16(3000 * math.Sin(2*math.Pi*880*float64(i)/SampleRate))
		binary.LittleEndian.PutUint16(pcm[i*2:], uint16(v))
	}
	return pcm
}

type Recorder struct {
	store    *Store
	ID       string
	slot     int
	mu       sync.Mutex
	file     *os.File
	bytes    int64
	max      int64
	reserved int64
	rate     int
	finished bool
}

func (s *Store) Begin(slot int, number string, maxSeconds int) (*Recorder, error) {
	return s.BeginAt(slot, number, maxSeconds, SampleRate, 0)
}

// BeginWithExtraBytes reserves additional audio capacity before the configured
// recording window. Voicemail uses this for caller audio captured while its
// greeting is playing; ordinary call recordings pass no extra bytes.
func (s *Store) BeginAt(slot int, number string, maxSeconds, rate int, extraBytes int64) (*Recorder, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if s.active != "" {
		return nil, errors.New("recording_busy")
	}
	if !validRate(rate) || slot < 0 || slot > 1 || maxSeconds < 5 || maxSeconds > s.recordingLimit() || len(number) > 128 || extraBytes < 0 {
		return nil, errors.New("invalid_recording")
	}
	base := int64(maxSeconds) * int64(rate*2)
	if extraBytes > maxMailboxAudioBytes-base {
		return nil, errors.New("mailbox_quota_exceeded")
	}
	max := base + extraBytes
	rows, err := s.listLocked()
	if err != nil {
		return nil, err
	}
	for _, r := range rows {
		if r.State == "recording" {
			return nil, errors.New("recording_busy")
		}
	}
	reserve := max + 65536
	if err = s.spaceLocked(reserve); err != nil {
		return nil, err
	}
	id, err := token()
	if err != nil {
		return nil, err
	}
	path := s.audio(id) + ".part"
	f, err := os.OpenFile(path, os.O_CREATE|os.O_EXCL|os.O_RDWR, 0600)
	if err != nil {
		return nil, err
	}
	if _, err = f.Write(headerAt(0, rate)); err != nil {
		f.Close()
		os.Remove(path)
		return nil, err
	}
	entry := Entry{ID: id, Slot: slot, Number: number, Created: time.Now(), State: "recording"}
	if err = atomic(s.meta(id), entry); err != nil {
		f.Close()
		os.Remove(path)
		return nil, err
	}
	s.reserved += reserve
	s.active = id
	s.signal("recording.started", id, slot)
	return &Recorder{store: s, ID: id, slot: slot, file: f, max: max, reserved: reserve, rate: rate}, nil
}

// setRate may narrow a reserved recording before its first sample. The byte
// reservation remains valid until the file and its index are finalized.
func (r *Recorder) setRate(rate int) error {
	r.mu.Lock()
	defer r.mu.Unlock()
	if r.finished || r.bytes != 0 || !validRate(rate) || rate > r.rate {
		return errors.New("invalid_recording")
	}
	if r.rate == rate {
		return nil
	}
	if _, err := r.file.WriteAt(headerAt(0, rate), 0); err != nil {
		return err
	}
	r.max = r.max * int64(rate) / int64(r.rate)
	r.rate = rate
	return nil
}

func (r *Recorder) Write(pcm []int16) error {
	r.mu.Lock()
	defer r.mu.Unlock()
	if r.finished {
		return errors.New("recording_closed")
	}
	if len(pcm) > r.rate || r.bytes+int64(len(pcm)*2) > r.max {
		return errors.New("recording_limit")
	}
	b := make([]byte, len(pcm)*2)
	for i, sample := range pcm {
		binary.LittleEndian.PutUint16(b[i*2:], uint16(sample))
	}
	n, err := r.file.Write(b)
	r.bytes += int64(n)
	if err == nil && n != len(b) {
		err = errors.New("recording_short_write")
	}
	return err
}
func (r *Recorder) Finish(reason string) error {
	r.mu.Lock()
	defer r.mu.Unlock()
	if r.finished {
		return nil
	}
	r.finished = true
	n := r.bytes / 2 * 2
	_, err := r.file.WriteAt(headerAt(uint32(n), r.rate), 0)
	if err == nil {
		err = r.file.Truncate(n + 44)
	}
	if err == nil {
		err = r.file.Sync()
	}
	if e := r.file.Close(); err == nil {
		err = e
	}
	if err == nil {
		err = os.Rename(r.store.audio(r.ID)+".part", r.store.audio(r.ID))
	}
	r.store.mu.Lock()
	defer r.store.mu.Unlock()
	r.store.reserved -= r.reserved
	if r.store.active == r.ID {
		r.store.active = ""
	}
	var entry Entry
	if e := readJSON(r.store.meta(r.ID), &entry); e != nil {
		return e
	}
	entry.Seconds = float64(n) / float64(r.rate*2)
	entry.State = "saved"
	entry.Error = reason
	if reason != "" {
		entry.State = "interrupted"
	}
	if err != nil || n == 0 {
		entry.State = "error"
		entry.Error = "recording_not_saved"
	}
	if e := atomic(r.store.meta(r.ID), entry); e != nil {
		return e
	}
	r.store.signal("recording.finished", entry.ID, entry.Slot)
	return err
}

// Cancel removes a prepared recording only when no audio was committed. A
// partially captured message is always retained as interrupted evidence.
func (r *Recorder) Cancel() error {
	r.mu.Lock()
	if r.finished {
		r.mu.Unlock()
		return nil
	}
	if r.bytes != 0 {
		r.mu.Unlock()
		return r.Finish("call_interrupted")
	}
	r.finished = true
	r.file.Close()
	r.mu.Unlock()
	r.store.mu.Lock()
	defer r.store.mu.Unlock()
	r.store.reserved -= r.reserved
	if r.store.active == r.ID {
		r.store.active = ""
	}
	if err := os.Remove(r.store.audio(r.ID) + ".part"); err != nil && !os.IsNotExist(err) {
		return err
	}
	if err := os.Remove(r.store.meta(r.ID)); err != nil && !os.IsNotExist(err) {
		return err
	}
	if err := syncDir(r.store.Root + "/messages"); err != nil {
		return err
	}
	r.store.signal("message.deleted", r.ID, r.slot)
	return nil
}
