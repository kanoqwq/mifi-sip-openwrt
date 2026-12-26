package proaudio

import (
	"encoding/binary"
	"os"
	"path/filepath"
	"testing"
)

// Minimal ELF fixture, not loadable code. Test the real ELF parser without a
// kernel build, device access, forced loading or a predetermined release.
func moduleELF(release string) []byte {
	names := []byte("\x00.shstrtab\x00.modinfo\x00")
	info := []byte("license=GPL\x00vermagic=" + release + " SMP mod_unload aarch64\x00")
	const table = 64
	namesOffset := table + 3*64
	infoOffset := namesOffset + len(names)
	raw := make([]byte, infoOffset+len(info))
	copy(raw, []byte{0x7f, 'E', 'L', 'F', 2, 1, 1})
	put16 := func(p int, v uint16) { binary.LittleEndian.PutUint16(raw[p:], v) }
	put32 := func(p int, v uint32) { binary.LittleEndian.PutUint32(raw[p:], v) }
	put64 := func(p int, v uint64) { binary.LittleEndian.PutUint64(raw[p:], v) }
	put16(16, 1)
	put16(18, 183)
	put32(20, 1)
	put64(40, table)
	put16(52, 64)
	put16(58, 64)
	put16(60, 3)
	put16(62, 1)
	put32(table+64, 1)
	put32(table+64+4, 3)
	put64(table+64+24, uint64(namesOffset))
	put64(table+64+32, uint64(len(names)))
	put32(table+128, 11)
	put32(table+128+4, 1)
	put64(table+128+24, uint64(infoOffset))
	put64(table+128+32, uint64(len(info)))
	copy(raw[namesOffset:], names)
	copy(raw[infoOffset:], info)
	return raw
}

func TestModuleCompatibilityComesFromActualELFAndRunningKernel(t *testing.T) {
	for _, release := range []string{"6.12.94-u30pro-p1", "6.12.999-custom", "7.8.1-another-build"} {
		path := filepath.Join(t.TempDir(), "audio.ko")
		if err := os.WriteFile(path, moduleELF(release), 0600); err != nil {
			t.Fatal(err)
		}
		if err := CheckModule(path, release); err != nil {
			t.Fatal("release was treated as an allowlist", release, err)
		}
		if err := CheckModule(path, release+"-different"); err == nil || err.Error() != "pro_audio_module_kernel_mismatch" {
			t.Fatal("actual vermagic mismatch was hidden", err)
		}
	}
}

func TestModuleRejectsInvalidArchitectureOrMetadata(t *testing.T) {
	for _, fault := range []string{"invalid", "architecture", "executable", "missing-metadata", "truncated"} {
		t.Run(fault, func(t *testing.T) {
			raw := moduleELF("fixture")
			switch fault {
			case "invalid":
				raw = []byte("not a module")
			case "architecture":
				binary.LittleEndian.PutUint16(raw[18:], 62)
			case "executable":
				binary.LittleEndian.PutUint16(raw[16:], 2)
			case "missing-metadata":
				binary.LittleEndian.PutUint16(raw[60:], 2)
			case "truncated":
				raw = raw[:70]
			}
			path := filepath.Join(t.TempDir(), "audio.ko")
			_ = os.WriteFile(path, raw, 0600)
			if CheckModule(path, "fixture") == nil {
				t.Fatal("invalid module accepted")
			}
		})
	}
}
