package mailbox

import (
	"bytes"
	"encoding/binary"
	"testing"
)

func TestWAVAcceptsBoundedSpeechAndMetadata(t *testing.T) {
	wave := append(Header(320), make([]byte, 320)...)
	info, err := Inspect(bytes.NewReader(wave), int64(len(wave)), BytesPerSecond)
	if err != nil || info.Offset != 44 || info.Bytes != 320 {
		t.Fatal(info, err)
	}
	// WAV metadata is legal and must not be interpreted as speech samples.
	meta := append(append([]byte{}, wave[:36]...), []byte{'J', 'U', 'N', 'K', 3, 0, 0, 0, 1, 2, 3, 0}...)
	meta = append(meta, wave[36:]...)
	binary.LittleEndian.PutUint32(meta[4:], uint32(len(meta)-8))
	info, err = Inspect(bytes.NewReader(meta), int64(len(meta)), BytesPerSecond)
	if err != nil || info.Offset != 56 || info.Bytes != 320 {
		t.Fatal(info, err)
	}
}

func TestWAVRejectsDamagedOrUnsupportedAudio(t *testing.T) {
	base := append(Header(320), make([]byte, 320)...)
	for _, mutate := range []func([]byte) []byte{
		func(b []byte) []byte { b[20] = 3; return b }, // float PCM
		func(b []byte) []byte { b[22] = 2; return b }, // stereo
		func(b []byte) []byte { b[24] = 0; return b },
		func(b []byte) []byte { b[32] = 4; return b },
		func(b []byte) []byte { b[34] = 8; return b },
		func(b []byte) []byte { b[40] = 255; return b },
		func(b []byte) []byte { return b[:len(b)-1] },
		func(b []byte) []byte { return append(b, 1) },
	} {
		b := mutate(append([]byte{}, base...))
		if _, err := Inspect(bytes.NewReader(b), int64(len(b)), BytesPerSecond); err == nil {
			t.Fatal("invalid WAV accepted")
		}
	}
	for _, n := range []int64{-1, 0, 43, 1 << 33} {
		if _, err := Inspect(bytes.NewReader(base), n, BytesPerSecond); err == nil {
			t.Fatal("invalid size accepted")
		}
	}
	long := append(Header(31*BytesPerSecond), make([]byte, 31*BytesPerSecond)...)
	if _, err := Inspect(bytes.NewReader(long), int64(len(long)), Quota); err != nil {
		t.Fatal("valid greeting longer than 30 seconds rejected", err)
	}
	if _, err := Inspect(bytes.NewReader(long), int64(len(long)), 30*BytesPerSecond); err == nil {
		t.Fatal("audio byte limit ignored")
	}
}
