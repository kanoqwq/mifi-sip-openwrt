package mailbox

import (
	"bytes"
	"errors"
	"io"
	"os"
	"strings"
)

type privateSection struct {
	*io.SectionReader
	io.Closer
}

// OpenGreetingSource pins one immutable uploaded file for the entire download;
// replacing an equally sized greeting cannot splice two originals together.
func (s *Store) OpenGreetingSource(slot int) (io.ReadCloser, int64, string, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if slot < 0 || slot > 1 {
		return nil, 0, "", errors.New("invalid_slot")
	}
	f, size, e := s.openGreetingLocked(slot)
	if os.IsNotExist(e) {
		pcm := DefaultGreeting()
		data := append(Header(uint32(len(pcm))), pcm...)
		return io.NopCloser(bytes.NewReader(data)), int64(len(data)), "audio/wav", nil
	}
	if e != nil {
		return nil, 0, "", e
	}
	_, source, e := greetingParts(f, size, false)
	if e != nil {
		f.Close()
		return nil, 0, "", e
	}
	return &privateSection{io.NewSectionReader(f, source.offset, source.size), f}, source.size, source.mime, nil
}
func (s *Store) OpenAudio(id string) (io.ReadCloser, int64, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if !validID.MatchString(id) {
		return nil, 0, errors.New("invalid_mailbox_id")
	}
	info, e := regular(s.audio(id))
	if e != nil {
		return nil, 0, e
	}
	f, e := os.Open(s.audio(id))
	if e != nil {
		return nil, 0, e
	}
	if _, e = Inspect(f, info.Size(), maxMailboxAudioBytes); e != nil {
		f.Close()
		return nil, 0, e
	}
	return f, info.Size(), nil
}
func (s *Store) PatchEntry(id string, title, note *string, read *bool) (Entry, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if !validID.MatchString(id) {
		return Entry{}, errors.New("invalid_mailbox_id")
	}
	var v Entry
	if e := readJSON(s.meta(id), &v); e != nil {
		return Entry{}, e
	}
	if title != nil {
		v.Title = *title
	}
	if note != nil {
		v.Note = *note
	}
	if read != nil {
		v.Read = *read
	}
	if len(v.Title) > 256 || len(v.Note) > 4096 || strings.ContainsAny(v.Title, "\x00\r\n") || strings.ContainsRune(v.Note, 0) {
		return Entry{}, errors.New("invalid_mailbox_edit")
	}
	if e := atomic(s.meta(id), v); e != nil {
		return Entry{}, e
	}
	s.signal("message.updated", id, v.Slot)
	return v, nil
}
