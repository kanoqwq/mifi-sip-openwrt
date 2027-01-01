// Package mu300audio owns MU300 plugin audio preparation, never the modem.
package mu300audio

import (
	"bytes"
	"encoding/binary"
	"errors"
	"fmt"
	"io/fs"
	"strconv"
	"strings"
)

type Region struct {
	Start    uint64 `json:"start"`
	Size     uint64 `json:"size"`
	Reserved bool   `json:"reserved"`
}
type Report struct {
	ReadOnly          bool     `json:"read_only"`
	HardwareValidated bool     `json:"hardware_validated"`
	Kernel            string   `json:"kernel"`
	Regions           []Region `json:"regions"`
	PCMTable          string   `json:"pcm_table,omitempty"`
	Firmware          []string `json:"firmware_candidates"`
	Issues            []string `json:"issues"`
}

// Inspect never opens a PCM, loads modules, queries AT, or writes registers.
// The candidate memory layout comes from the actual DT's DDR32/command area
// and the historical 6 MiB image. It is a preparation plan, not permission to
// use free System RAM or proof that a supplied firmware has that layout.
func Inspect(root fs.FS) Report {
	r := Report{ReadOnly: true, Firmware: []string{}, Issues: []string{}}
	read := func(path string) []byte { b, _ := fs.ReadFile(root, path); return b }
	r.Kernel = strings.TrimSpace(string(read("proc/sys/kernel/osrelease")))
	compatible := bytes.Split(read("proc/device-tree/compatible"), []byte{0})
	matched := false
	for _, b := range compatible {
		if string(b) == "sprd,ums9620" {
			matched = true
		}
	}
	if !matched {
		r.Issues = append(r.Issues, "mu300_audio_board_mismatch")
		return r
	}
	ddr, cmd := read("proc/device-tree/audio-mem-mgr/sprd,ddr32-dma"), read("proc/device-tree/audio-mem-mgr/sprd,cmdaddr")
	if len(ddr) != 8 || len(cmd) != 8 {
		r.Issues = append(r.Issues, "mu300_audio_memory_layout_missing")
	} else {
		base, size := uint64(binary.BigEndian.Uint32(ddr)), uint64(binary.BigEndian.Uint32(ddr[4:]))
		command, length := uint64(binary.BigEndian.Uint32(cmd)), uint64(binary.BigEndian.Uint32(cmd[4:]))
		// Match the known UMS9620 binding structure, not firmware build IDs.
		end := (command + length + (1 << 20) - 1) &^ uint64((1<<20)-1)
		if base == 0 || size == 0 || command < base+size || end <= base || end-base > 16<<20 || end+6<<20 < end {
			r.Issues = append(r.Issues, "mu300_audio_memory_layout_missing")
		} else {
			r.Regions = []Region{{Start: base, Size: end - base}, {Start: end, Size: 6 << 20}}
			memory := string(read("proc/iomem"))
			for i := range r.Regions {
				r.Regions[i].Reserved = Reserved(memory, r.Regions[i].Start, r.Regions[i].Size)
			}
			if !r.Regions[0].Reserved || !r.Regions[1].Reserved {
				r.Issues = append(r.Issues, "mu300_audio_memory_not_reserved")
			}
		}
	}
	for _, path := range []string{"dev/block/by-name/l_agdsp", "dev/block/by-name/l_agdsp_a", "dev/block/by-name/l_agdsp_b", "usr/lib/e5-sip/mu300-audio/agdsp.bin", "etc/e5-sip/mu300-audio/agdsp.bin"} {
		// Stat only: a partition's presence is not firmware compatibility proof.
		if info, e := fs.Stat(root, path); e == nil && !info.IsDir() {
			r.Firmware = append(r.Firmware, "/"+path)
		}
	}
	if len(r.Firmware) == 0 {
		r.Issues = append(r.Issues, "mu300_audio_firmware_missing")
	}
	r.PCMTable = string(read("proc/asound/pcm"))
	if !strings.Contains(r.PCMTable, "FE_ST_VOICE_PCM_P ") || !strings.Contains(r.PCMTable, "FE_ST_DUMP ") {
		r.Issues = append(r.Issues, "mu300_audio_driver_stack_missing")
	}
	// Hardware acceptance is recorded separately from structural checks. An
	// upstream F50 measurement cannot validate this device's capture path.
	r.Issues = append(r.Issues, "mu300_audio_media_not_validated")
	return r
}

func (r Report) ReadyError() error {
	if len(r.Issues) == 0 {
		return errors.New("mu300_audio_media_not_validated")
	}
	return errors.New(r.Issues[0])
}

// Reserved requires an explicit reservation covering the whole interval.
// "System RAM" itself, a partial overlap, or root's redacted 0-0 ranges do
// not establish ownership. Adjacent reservations may jointly cover a range.
func Reserved(iomem string, start, size uint64) bool {
	if start == 0 || size == 0 || start+size <= start {
		return false
	}
	end := start + size
	for start < end {
		next := start
		for _, line := range strings.Split(iomem, "\n") {
			parts := strings.SplitN(strings.TrimSpace(line), ":", 2)
			if len(parts) != 2 || strings.TrimSpace(parts[1]) != "reserved" {
				continue
			}
			var a, b uint64
			if _, err := fmt.Sscanf(parts[0], "%x-%x", &a, &b); err == nil && a <= start && b >= start && b+1 > next {
				next = b + 1
			}
		}
		if next <= start {
			return false
		}
		start = next
	}
	return true
}

func (r Region) String() string {
	return "0x" + strconv.FormatUint(r.Start, 16) + "+0x" + strconv.FormatUint(r.Size, 16)
}
