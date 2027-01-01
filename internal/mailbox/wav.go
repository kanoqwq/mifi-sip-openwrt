// Package mailbox owns private, bounded voicemail recordings and greetings.
// Audio never lives in the public web root or in the modem's SMS/NV storage.
package mailbox

import (
	"encoding/binary"
	"errors"
	"io"
)

const SampleRate = 8000
const WidebandSampleRate = 16000
const BytesPerSecond = SampleRate * 2

type WAV struct {
	Offset, Bytes int64
	Rate          int
}

func validRate(rate int) bool { return rate == SampleRate || rate == WidebandSampleRate }

// Inspect accepts PCM16 mono at 8 or 16 kHz, including valid RIFF metadata chunks.
// It rejects truncated chunks, arithmetic wraparound and extra hidden audio.
func Inspect(r io.ReaderAt, size, maxAudioBytes int64) (WAV, error) {
	bad := errors.New("invalid_voicemail_wav")
	if size < 44 || maxAudioBytes < 1 || size > maxAudioBytes+65536 {
		return WAV{}, bad
	}
	var head [12]byte
	if _, err := r.ReadAt(head[:], 0); err != nil || string(head[:4]) != "RIFF" || string(head[8:]) != "WAVE" || int64(binary.LittleEndian.Uint32(head[4:8]))+8 != size {
		return WAV{}, bad
	}
	format, data := false, false
	var wave WAV
	for offset := int64(12); offset < size; {
		var chunk [8]byte
		if size-offset < 8 {
			return WAV{}, bad
		}
		if _, err := r.ReadAt(chunk[:], offset); err != nil {
			return WAV{}, bad
		}
		n := int64(binary.LittleEndian.Uint32(chunk[4:]))
		start := offset + 8
		if n > size-start || n+(n&1) > size-start {
			return WAV{}, bad
		}
		switch string(chunk[:4]) {
		case "fmt ":
			var f [16]byte
			if format || n < 16 || n > 40 {
				return WAV{}, bad
			}
			if _, err := r.ReadAt(f[:], start); err != nil {
				return WAV{}, bad
			}
			rate := int(binary.LittleEndian.Uint32(f[4:8]))
			if binary.LittleEndian.Uint16(f[:2]) != 1 || binary.LittleEndian.Uint16(f[2:4]) != 1 || !validRate(rate) || binary.LittleEndian.Uint32(f[8:12]) != uint32(rate*2) || binary.LittleEndian.Uint16(f[12:14]) != 2 || binary.LittleEndian.Uint16(f[14:16]) != 16 {
				return WAV{}, bad
			}
			format = true
			wave.Rate = rate
		case "data":
			if data || n < 2 || n%2 != 0 || n > maxAudioBytes {
				return WAV{}, bad
			}
			data = true
			wave.Offset, wave.Bytes = start, n
		}
		offset = start + n + (n & 1)
	}
	if !format || !data {
		return WAV{}, bad
	}
	return wave, nil
}

func Header(bytes uint32) []byte { return headerAt(bytes, SampleRate) }

func headerAt(bytes uint32, rate int) []byte {
	b := make([]byte, 44)
	copy(b, "RIFF")
	binary.LittleEndian.PutUint32(b[4:], bytes+36)
	copy(b[8:], "WAVEfmt ")
	binary.LittleEndian.PutUint32(b[16:], 16)
	binary.LittleEndian.PutUint16(b[20:], 1)
	binary.LittleEndian.PutUint16(b[22:], 1)
	binary.LittleEndian.PutUint32(b[24:], uint32(rate))
	binary.LittleEndian.PutUint32(b[28:], uint32(rate*2))
	binary.LittleEndian.PutUint16(b[32:], 2)
	binary.LittleEndian.PutUint16(b[34:], 16)
	copy(b[36:], "data")
	binary.LittleEndian.PutUint32(b[40:], bytes)
	return b
}
