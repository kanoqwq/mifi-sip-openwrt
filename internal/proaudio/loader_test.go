package proaudio

import (
	"bytes"
	"context"
	"encoding/binary"
	"errors"
	"hash/crc32"
	"io"
	"os"
	"path/filepath"
	"testing"
)

type upload struct {
	bytes.Buffer
	limit  int
	fail   bool
	closed bool
	cancel context.CancelFunc
}

func (u *upload) Write(b []byte) (int, error) {
	if u.fail {
		return 0, io.ErrShortWrite
	}
	if u.limit > 0 && len(b) > u.limit {
		b = b[:u.limit]
	}
	n, err := u.Buffer.Write(b)
	if u.cancel != nil {
		u.cancel()
	}
	return n, err
}
func (u *upload) Close() error { u.closed = true; return nil }

type fakeDSP struct {
	descriptor []byte
	image      []byte
	upload     upload
	stops      int
	starts     int
	failStop   bool
	failStart  bool
	failCRC    bool
	corruptCRC bool
}

func dspFixture() *fakeDSP {
	d := &fakeDSP{descriptor: make([]byte, 40), image: bytes.Repeat([]byte{0x53}, 8192)}
	copy(d.descriptor, "agdsp")
	binary.LittleEndian.PutUint32(d.descriptor[32:36], 0x46000000)
	binary.LittleEndian.PutUint32(d.descriptor[36:40], 8192)
	copy(d.image, make([]byte, 64))
	copy(d.image, "audio_dsp_image_any_version")
	return d
}
func (d *fakeDSP) Descriptor() ([]byte, error) { return d.descriptor, nil }
func (d *fakeDSP) OpenImage(Firmware) (io.ReadCloser, error) {
	return io.NopCloser(bytes.NewReader(d.image)), nil
}
func (d *fakeDSP) OpenUpload() (io.WriteCloser, error) { return &d.upload, nil }
func (d *fakeDSP) UploadCRC32() (uint32, error) {
	if !d.upload.closed {
		return 0, errors.New("upload still open")
	}
	if d.failCRC {
		return 0, errors.New("readback failed")
	}
	value := crc32.ChecksumIEEE(d.upload.Bytes())
	if d.corruptCRC {
		value ^= 1
	}
	return value, nil
}
func (d *fakeDSP) Stop() error {
	d.stops++
	if d.failStop {
		return errors.New("fixture stop failed")
	}
	return nil
}
func (d *fakeDSP) Start() error {
	d.starts++
	if d.failStart {
		return errors.New("fixture start failed")
	}
	return nil
}

func TestDSPUploadHandlesShortWritesWithoutSkippingBytes(t *testing.T) {
	d := dspFixture()
	d.upload.limit = 7
	r, err := LoadDSP(context.Background(), d, Firmware{})
	if err != nil || !r.BootRequested || r.MediaValidated || r.Bytes != 8192 {
		t.Fatalf("invalid result: %#v %v", r, err)
	}
	if !bytes.Equal(d.image, d.upload.Bytes()) || d.stops != 1 || d.starts != 1 || !d.upload.closed {
		t.Fatal("firmware upload was not exact or correctly sequenced")
	}
}

func TestFailedUploadsNeverStartIncompleteDSP(t *testing.T) {
	for _, failure := range []string{"short image", "write", "cancel during upload", "readback", "corrupt readback", "start"} {
		t.Run(failure, func(t *testing.T) {
			d := dspFixture()
			ctx, cancel := context.WithCancel(context.Background())
			defer cancel()
			switch failure {
			case "short image":
				d.image = d.image[:6000]
			case "write":
				d.upload.fail = true
			case "cancel during upload":
				d.upload.cancel = cancel
			case "start":
				d.failStart = true
			case "readback":
				d.failCRC = true
			case "corrupt readback":
				d.corruptCRC = true
			}
			if _, err := LoadDSP(ctx, d, Firmware{}); err == nil {
				t.Fatal("failed upload reported success")
			}
			if failure != "start" && d.starts != 0 || d.stops != 2 || !d.upload.closed {
				t.Fatalf("failed upload did not close and stop: starts=%d stops=%d", d.starts, d.stops)
			}
		})
	}
}

func TestSysfsChecksumIsBoundedAndReadOnly(t *testing.T) {
	dir := t.TempDir()
	d := SysfsDSP{BootDir: dir}
	if _, err := d.UploadCRC32(); err == nil {
		t.Fatal("missing readback accepted")
	}
	for _, raw := range []string{"abcdef01\n", "123", "abcdef01\nextra", "zzzzzzzz\n"} {
		if err := os.WriteFile(filepath.Join(dir, "checksum"), []byte(raw), 0600); err != nil {
			t.Fatal(err)
		}
		value, err := d.UploadCRC32()
		if raw == "abcdef01\n" {
			if err != nil || value != 0xabcdef01 {
				t.Fatal(value, err)
			}
		} else if err == nil {
			t.Fatalf("invalid checksum accepted: %q", raw)
		}
	}
}

func TestInvalidDSPInputsDoNotResetHardware(t *testing.T) {
	for _, failure := range []string{"descriptor", "range", "header", "cancel"} {
		t.Run(failure, func(t *testing.T) {
			d := dspFixture()
			ctx, cancel := context.WithCancel(context.Background())
			defer cancel()
			switch failure {
			case "descriptor":
				d.descriptor = nil
			case "range":
				binary.LittleEndian.PutUint32(d.descriptor[32:36], 0xfffff000)
			case "header":
				d.image[0] = 'x'
			case "cancel":
				cancel()
			}
			if _, err := LoadDSP(ctx, d, Firmware{}); err == nil || d.stops != 0 || d.starts != 0 {
				t.Fatal("invalid input caused hardware control or fake success")
			}
		})
	}
}

func TestSysfsAdapterDoesNotCreateMissingAttributesOrWritePartitions(t *testing.T) {
	dir := t.TempDir()
	d := SysfsDSP{BootDir: dir}
	if d.Stop() == nil || d.Start() == nil {
		t.Fatal("missing control accepted")
	}
	if _, err := d.OpenUpload(); err == nil {
		t.Fatal("missing upload created")
	}
	if _, err := d.OpenImage(Firmware{Path: "/dev/block/by-name/nr_runtimenv1"}); !errors.Is(err, ErrFirmwareChoice) {
		t.Fatal("unexpected partition accepted")
	}
	if entries, err := os.ReadDir(filepath.Clean(dir)); err != nil || len(entries) != 0 {
		t.Fatal("sysfs adapter created files")
	}
}
