package mailbox

import (
	"archive/zip"
	"bytes"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"regexp"
)

const maxGreetingSourceBytes = 10 << 20
const maxGreetingUploadBytes = Quota

var validGreetingMIME = regexp.MustCompile(`^(audio/[a-z0-9][a-z0-9.+-]{0,63}|application/octet-stream)$`)

type greetingPart struct {
	offset, size int64
	wave         WAV
	mime         string
	original     bool
}
type greetingMeta struct {
	Version int    `json:"version"`
	MIME    string `json:"mime"`
}

// One atomic, stored ZIP holds unchanged source bytes plus the browser-rendered
// telephone PCM. Nothing is extracted or decoded by the gateway. Legacy PCM WAV
// uploads remain valid, and callers never receive the unvalidated source bytes.
func greetingParts(r io.ReaderAt, size int64, verify bool) (call, source greetingPart, err error) {
	bad := errors.New("invalid_voicemail_wav")
	if size < 4 || size > maxGreetingUploadBytes {
		return call, source, bad
	}
	var head [4]byte
	if _, e := r.ReadAt(head[:], 0); e != nil {
		return call, source, bad
	}
	if string(head[:]) == "RIFF" {
		w, e := Inspect(r, size, maxGreetingUploadBytes)
		if e != nil {
			return call, source, e
		}
		call = greetingPart{size: size, wave: w, mime: "audio/wav"}
		return call, call, nil
	}
	z, e := zip.NewReader(r, size)
	if e != nil || len(z.File) != 3 {
		return call, source, bad
	}
	seen := map[string]bool{}
	var meta greetingMeta
	var ranges [][2]int64
	for _, f := range z.File {
		if seen[f.Name] || f.Method != zip.Store || f.Flags&1 != 0 || !f.Mode().IsRegular() || f.CompressedSize64 != f.UncompressedSize64 {
			return call, source, bad
		}
		seen[f.Name] = true
		limit := uint64(1024)
		switch f.Name {
		case "call.wav":
			limit = uint64(maxGreetingUploadBytes)
		case "source":
			limit = maxGreetingSourceBytes
		case "meta.json":
		default:
			return call, source, bad
		}
		if f.UncompressedSize64 == 0 || f.UncompressedSize64 > limit {
			return call, source, bad
		}
		off, e := f.DataOffset()
		n := int64(f.UncompressedSize64)
		if e != nil || off < 0 || off > size || n > size-off {
			return call, source, bad
		}
		for _, other := range ranges {
			if off < other[1] && other[0] < off+n {
				return call, source, bad
			}
		}
		ranges = append(ranges, [2]int64{off, off + n})
		if verify || f.Name == "meta.json" {
			reader, e := f.Open()
			if e != nil {
				return call, source, bad
			}
			if f.Name == "meta.json" {
				raw, e := io.ReadAll(io.LimitReader(reader, 1025))
				closeErr := reader.Close()
				if e != nil || closeErr != nil || len(raw) > 1024 {
					return call, source, bad
				}
				d := json.NewDecoder(bytes.NewReader(raw))
				d.DisallowUnknownFields()
				if d.Decode(&meta) != nil || d.Decode(new(any)) != io.EOF {
					return call, source, bad
				}
			} else {
				count, e := io.Copy(io.Discard, io.LimitReader(reader, int64(limit)+1))
				closeErr := reader.Close()
				if e != nil || closeErr != nil || count != n {
					return call, source, bad
				}
			}
		}
		switch f.Name {
		case "call.wav":
			w, e := Inspect(io.NewSectionReader(r, off, n), n, maxGreetingUploadBytes)
			if e != nil {
				return call, source, e
			}
			call = greetingPart{offset: off, size: n, wave: w, mime: "audio/wav"}
		case "source":
			source = greetingPart{offset: off, size: n, original: true}
		}
	}
	if meta.Version != 1 || !validGreetingMIME.MatchString(meta.MIME) {
		return call, source, bad
	}
	source.mime = meta.MIME
	return call, source, nil
}

func (s *Store) openGreetingLocked(slot int) (*os.File, int64, error) {
	for _, ext := range []string{"audio", "wav"} {
		path := filepath.Join(s.Root, fmt.Sprintf("greeting-%d.%s", slot, ext))
		info, e := regular(path)
		if os.IsNotExist(e) {
			continue
		}
		if e != nil {
			return nil, 0, e
		}
		f, e := os.Open(path)
		return f, info.Size(), e
	}
	return nil, 0, os.ErrNotExist
}

// The new UI requests the original; old clients keep getting telephone WAV.
func (s *Store) GreetingAudioChunk(slot int, offset int64, original bool) ([]byte, int64, string, bool, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if slot < 0 || slot > 1 || offset < 0 {
		return nil, 0, "", false, errors.New("invalid_audio_offset")
	}
	f, size, e := s.openGreetingLocked(slot)
	var r io.ReaderAt
	var part greetingPart
	if os.IsNotExist(e) {
		pcm := DefaultGreeting()
		wave := append(Header(uint32(len(pcm))), pcm...)
		r = bytes.NewReader(wave)
		part = greetingPart{size: int64(len(wave)), mime: "audio/wav"}
	} else {
		if e != nil {
			return nil, 0, "", false, e
		}
		defer f.Close()
		call, source, e := greetingParts(f, size, false)
		if e != nil {
			return nil, 0, "", false, e
		}
		part = call
		if original {
			part = source
		}
		r = f
	}
	if offset > part.size {
		return nil, 0, "", false, errors.New("invalid_audio_offset")
	}
	n := part.size - offset
	if n > 24576 {
		n = 24576
	}
	data := make([]byte, n)
	_, e = r.ReadAt(data, part.offset+offset)
	return data, part.size, part.mime, part.original, e
}
