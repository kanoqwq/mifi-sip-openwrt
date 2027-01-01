//go:build linux || proaudio_offline

package proaudio

import (
	"errors"
	"io"
	"os"
	"path/filepath"
	"strconv"
)

// SysfsDSP is intentionally limited to the stock audio driver's attributes.
// It never opens a block device for writing and has no /dev/mem interface.
type SysfsDSP struct {
	BootDir string
}

func (d SysfsDSP) Descriptor() ([]byte, error) {
	f, err := os.Open(filepath.Join(d.BootDir, "ldinfo"))
	if err != nil {
		return nil, err
	}
	defer f.Close()
	return io.ReadAll(io.LimitReader(f, 41))
}
func (d SysfsDSP) OpenImage(image Firmware) (io.ReadCloser, error) {
	if image.Path != "/dev/block/by-name/l_agdsp" && image.Path != "/dev/block/by-name/l_agdsp_a" && image.Path != "/dev/block/by-name/l_agdsp_b" {
		return nil, ErrFirmwareChoice
	}
	return os.Open(image.Path)
}
func (d SysfsDSP) control(name string) error {
	f, err := os.OpenFile(filepath.Join(d.BootDir, name), os.O_WRONLY, 0)
	if err != nil {
		return err
	}
	n, writeErr := f.Write([]byte("1"))
	closeErr := f.Close()
	if writeErr != nil || closeErr != nil || n != 1 {
		return errors.New("pro_audio_control_failed")
	}
	return nil
}
func (d SysfsDSP) Stop() error     { return d.control("stop") }
func (d SysfsDSP) Start() error    { return d.control("start") }
func (d SysfsDSP) Attach() error   { return d.control("attach") }
func (d SysfsDSP) Exchange() error { return d.control("exchange") }
func (d SysfsDSP) OpenUpload() (io.WriteCloser, error) {
	return os.OpenFile(filepath.Join(d.BootDir, "agdsp"), os.O_WRONLY, 0)
}

func (d SysfsDSP) UploadCRC32() (uint32, error) {
	f, err := os.Open(filepath.Join(d.BootDir, "checksum"))
	if err != nil {
		return 0, err
	}
	defer f.Close()
	raw, err := io.ReadAll(io.LimitReader(f, 10))
	if err != nil || len(raw) != 9 || raw[8] != '\n' {
		return 0, errors.New("pro_audio_checksum_invalid")
	}
	value, err := strconv.ParseUint(string(raw[:8]), 16, 32)
	return uint32(value), err
}
