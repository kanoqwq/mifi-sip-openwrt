package mu300audio

import (
	"encoding/binary"
	"testing"
	"testing/fstest"
)

func TestF50CurrentImageCannotUseUnreservedAudioRAM(t *testing.T) {
	pair := func(a, b uint32) []byte {
		v := make([]byte, 8)
		binary.BigEndian.PutUint32(v, a)
		binary.BigEndian.PutUint32(v[4:], b)
		return v
	}
	root := fstest.MapFS{
		"proc/device-tree/compatible":                   {Data: []byte("sprd,ums9620\x00")},
		"proc/device-tree/audio-mem-mgr/sprd,ddr32-dma": {Data: pair(0xaf700000, 0x200000)},
		"proc/device-tree/audio-mem-mgr/sprd,cmdaddr":   {Data: pair(0xaf980000, 0x400)},
		"proc/iomem": {Data: []byte("80000000-fff6ffff : System RAM\n  ae600000-ae8fffff : reserved\n")},
	}
	r := Inspect(root)
	if r.ReadyError().Error() != "mu300_audio_memory_not_reserved" || len(r.Regions) != 2 || r.Regions[0].Start != 0xaf700000 || r.Regions[1].Start != 0xafa00000 {
		t.Fatal(r)
	}
	if r.HardwareValidated || !r.ReadOnly {
		t.Fatal("read-only probe claimed acceptance")
	}
	root["proc/iomem"] = &fstest.MapFile{Data: []byte("af700000-af9fffff : reserved\nafa00000-afffffff : reserved\n")}
	if got := Inspect(root).ReadyError().Error(); got != "mu300_audio_firmware_missing" {
		t.Fatal(got)
	}
	root["usr/lib/e5-sip/mu300-audio/agdsp.bin"] = &fstest.MapFile{Data: []byte("fixture")}
	root["proc/asound/pcm"] = &fstest.MapFile{Data: []byte("01-53: FE_ST_VOICE_PCM_P : playback 1\n01-16: FE_ST_DUMP : capture 1\n")}
	if got := Inspect(root).ReadyError().Error(); got != "mu300_audio_media_not_validated" {
		t.Fatal(got)
	}
}

func TestReservationCoverage(t *testing.T) {
	for _, tc := range []struct {
		text string
		want bool
	}{
		{"1000-3fff : System RAM", false},
		{"1000-1fff : reserved", false},
		{"1000-2fff : reserved", true},
		{"1000-1fff : reserved\n2000-2fff : reserved", true},
		{"0000-0000 : reserved", false},
		{"1000-1fff : reserved\n2100-2fff : reserved", false},
		{"1000-2fff : other device", false},
	} {
		if got := Reserved(tc.text, 0x1000, 0x2000); got != tc.want {
			t.Fatal(tc, got)
		}
	}
}

func TestUnknownBoardNeverGetsCandidatePhysicalRegions(t *testing.T) {
	r := Inspect(fstest.MapFS{"proc/device-tree/compatible": {Data: []byte("sprd,ums9632\x00")}})
	if r.ReadyError().Error() != "mu300_audio_board_mismatch" || len(r.Regions) != 0 {
		t.Fatal(r)
	}
}
