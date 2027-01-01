package proaudio

import (
	"bytes"
	"debug/elf"
	"errors"
	"io/fs"
	"os"
	"path/filepath"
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

func moduleStructSize(path string) (uint64, error) {
	f, err := elf.Open(path)
	if err != nil {
		return 0, err
	}
	defer f.Close()
	sec := f.Section(".gnu.linkonce.this_module")
	if sec == nil || sec.Size == 0 {
		return 0, errors.New("this_module_missing")
	}
	return sec.Size, nil
}

func runningKernelModuleStructSize(modulesRoot, release string) (uint64, bool) {
	if release == "" {
		return 0, false
	}
	var found uint64
	_ = filepath.WalkDir(filepath.Join(modulesRoot, release), func(path string, d fs.DirEntry, err error) error {
		if err != nil || d.IsDir() || !strings.HasSuffix(d.Name(), ".ko") {
			return nil
		}
		if sz, e := moduleStructSize(path); e == nil && sz > 0 {
			found = sz
			return filepath.SkipAll
		}
		return nil
	})
	return found, found > 0
}

// SelectBundleDir picks the bundle whose pro_audio_pm.ko matches the running
// kernel's release and struct module size (.gnu.linkonce.this_module), allowing
// one all-in-one package to carry separate Pro and V610 module sets without
// interfering with each other or using Build ID allowlists.
func SelectBundleDir(primary string, extras ...string) string {
	raw, err := os.ReadFile("/proc/sys/kernel/osrelease")
	if err != nil {
		return primary
	}
	release := strings.TrimSpace(string(raw))
	targetSize, ok := runningKernelModuleStructSize("/lib/modules", release)
	if !ok {
		return primary
	}
	candidates := append([]string{primary}, extras...)
	for _, dir := range candidates {
		ko := filepath.Join(dir, "modules", "pro_audio_pm.ko")
		if CheckModule(ko, release) != nil {
			continue
		}
		if sz, e := moduleStructSize(ko); e == nil && sz == targetSize {
			return dir
		}
	}
	return primary
}
