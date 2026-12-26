// Package proaudio owns the Pro plugin audio adapter. It does not own NR0,
// modem boot, NV or Android slot selection.
package proaudio

import (
	"bytes"
	"errors"
	"io"
	"io/fs"
	"strings"
)

var ErrFirmwareUnavailable = errors.New("pro_audio_firmware_unavailable")
var ErrFirmwareHeader = errors.New("pro_audio_firmware_header_unsupported")
var ErrFirmwareChoice = errors.New("invalid_pro_audio_firmware_choice")

type Firmware struct {
	Path       string `json:"path"`
	Version    string `json:"version"`
	SelectedBy string `json:"selected_by"`
}

// SelectFirmware only reads the DSP header. Recognizing its format is not a
// claim that firmware has booted or media has been hardware validated. There
// is no version/hash allowlist and the optional Android record is not a gate.
// An explicit choice, unlike a preference, is never silently substituted.
func SelectFirmware(root fs.FS, choice string) (Firmware, error) {
	if choice != "" && choice != "a" && choice != "b" {
		return Firmware{}, ErrFirmwareChoice
	}
	if choice != "" {
		return readFirmware(root, "dev/block/by-name/l_agdsp_"+choice, "configured")
	}
	type candidate struct{ path, reason string }
	list := []candidate{{"dev/block/by-name/l_agdsp", "existing-alias"}}
	if raw, err := fs.ReadFile(root, "run/mu300/android-slot"); err == nil {
		slot := strings.TrimPrefix(strings.TrimSpace(string(raw)), "_")
		if slot == "a" || slot == "b" {
			list = append(list, candidate{"dev/block/by-name/l_agdsp_" + slot, "preferred"})
		}
	}
	list = append(list, candidate{"dev/block/by-name/l_agdsp_a", "available"},
		candidate{"dev/block/by-name/l_agdsp_b", "available"})
	seen := make(map[string]bool)
	for _, c := range list {
		if seen[c.path] {
			continue
		}
		seen[c.path] = true
		image, err := readFirmware(root, c.path, c.reason)
		if err == nil {
			return image, nil
		}
	}
	return Firmware{}, ErrFirmwareUnavailable
}

func readFirmware(root fs.FS, path, reason string) (Firmware, error) {
	f, err := root.Open(path)
	if err != nil {
		return Firmware{}, ErrFirmwareUnavailable
	}
	defer f.Close()
	var header [64]byte
	if _, err = io.ReadFull(f, header[:]); err != nil {
		return Firmware{}, ErrFirmwareHeader
	}
	// The stock DSP image puts a zero-padded build string in its first 32
	// bytes, then executable/load data. Do not strip a made-up 512-byte header.
	name := header[:32]
	if end := bytes.IndexByte(name, 0); end >= 0 {
		name = name[:end]
	}
	if !bytes.HasPrefix(name, []byte("audio_dsp_image_")) || len(name) <= len("audio_dsp_image_") {
		return Firmware{}, ErrFirmwareHeader
	}
	for _, c := range name {
		if !(c >= 'a' && c <= 'z' || c >= 'A' && c <= 'Z' || c >= '0' && c <= '9' || c == '_' || c == '-' || c == '.') {
			return Firmware{}, ErrFirmwareHeader
		}
	}
	return Firmware{Path: "/" + path, Version: string(name), SelectedBy: reason}, nil
}
