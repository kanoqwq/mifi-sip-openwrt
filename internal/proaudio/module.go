package proaudio

import (
	"bytes"
	"debug/elf"
	"errors"
	"strings"
)

// CheckModule examines the actual supplied module against the running kernel.
// Build IDs and whole-source hashes are provenance, not interface allowlists.
// insmod still performs the kernel's full vermagic/symbol-version validation;
// this function never edits a module or enables a force-loading option.
func CheckModule(path, release string) error {
	f, err := elf.Open(path)
	if err != nil {
		return errors.New("pro_audio_module_invalid")
	}
	defer f.Close()
	if f.Type != elf.ET_REL || f.Class != elf.ELFCLASS64 || f.Data != elf.ELFDATA2LSB || f.Machine != elf.EM_AARCH64 {
		return errors.New("pro_audio_module_invalid")
	}
	info := f.Section(".modinfo")
	if info == nil || info.Size > 65536 {
		return errors.New("pro_audio_module_invalid")
	}
	raw, err := info.Data()
	if err != nil {
		return errors.New("pro_audio_module_invalid")
	}
	magic := ""
	for _, line := range bytes.Split(raw, []byte{0}) {
		if bytes.HasPrefix(line, []byte("vermagic=")) {
			if magic != "" {
				return errors.New("pro_audio_module_invalid")
			}
			magic = strings.TrimPrefix(string(line), "vermagic=")
		}
	}
	fields := strings.Fields(magic)
	if len(fields) == 0 || release == "" {
		return errors.New("pro_audio_module_invalid")
	}
	if fields[0] != release {
		return errors.New("pro_audio_module_kernel_mismatch")
	}
	return nil
}
