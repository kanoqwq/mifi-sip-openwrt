package proaudio

import (
	"bytes"
	"context"
	"encoding/binary"
	"errors"
	"hash/crc32"
	"io"
)

type DSPIO interface {
	Descriptor() ([]byte, error)
	OpenImage(Firmware) (io.ReadCloser, error)
	Stop() error
	OpenUpload() (io.WriteCloser, error)
	UploadCRC32() (uint32, error)
	Start() error
}

type LoadResult struct {
	Firmware      Firmware `json:"firmware"`
	Bytes         uint32   `json:"bytes"`
	BootRequested bool     `json:"boot_requested"`
	// A successful firmware upload is not proof of a ready media backend.
	MediaValidated bool `json:"media_validated"`
}

// LoadDSP writes only through the plugin driver's bounded RAM upload endpoint.
// The image partition is opened read-only; addresses and size come from the
// live driver's DT-derived descriptor, never hardcoded physical addresses.
func LoadDSP(ctx context.Context, device DSPIO, image Firmware) (result LoadResult, err error) {
	raw, err := device.Descriptor()
	if err != nil || len(raw) != 40 || string(bytes.TrimRight(raw[:min(len(raw), 32)], "\x00")) != "agdsp" {
		return result, errors.New("pro_audio_load_descriptor_unavailable")
	}
	address := uint64(binary.LittleEndian.Uint32(raw[32:36]))
	size := binary.LittleEndian.Uint32(raw[36:40])
	if address == 0 || size == 0 || size%4096 != 0 || size > 64<<20 || address+uint64(size) > 1<<32 {
		return result, errors.New("pro_audio_load_range_invalid")
	}
	source, err := device.OpenImage(image)
	if err != nil {
		return result, ErrFirmwareUnavailable
	}
	defer source.Close()
	// Check the selected image again on the same open handle used for upload.
	_, _, payloadSize, header, err := parseDSPHeader(source)
	if err != nil {
		return result, ErrFirmwareHeader
	}
	if payloadSize > 0 && payloadSize > size {
		return result, ErrFirmwareHeader
	}
	if err = ctx.Err(); err != nil {
		return result, err
	}
	if err = device.Stop(); err != nil {
		return result, errors.New("pro_audio_stop_failed")
	}
	complete := false
	defer func() {
		if !complete {
			if cleanup := device.Stop(); cleanup != nil {
				err = errors.Join(err, errors.New("pro_audio_stop_recovery_failed"))
			}
		}
	}()
	upload, err := device.OpenUpload()
	if err != nil {
		return result, errors.New("pro_audio_upload_unavailable")
	}
	var stream io.Reader = io.MultiReader(bytes.NewReader(header[:]), source)
	if payloadSize > 0 && payloadSize < size {
		stream = io.MultiReader(
			io.LimitReader(stream, int64(payloadSize)),
			io.LimitReader(zeroReader{}, int64(size-payloadSize)),
		)
	}
	checksum := crc32.NewIEEE()
	var block [4096]byte
	for done := uint32(0); done < size; done += uint32(len(block)) {
		if err = ctx.Err(); err != nil {
			upload.Close()
			return result, err
		}
		if _, err = io.ReadFull(stream, block[:]); err != nil {
			upload.Close()
			return result, errors.New("pro_audio_firmware_short_read")
		}
		_, _ = checksum.Write(block[:])
		for remaining := block[:]; len(remaining) > 0; {
			if err = ctx.Err(); err != nil {
				upload.Close()
				return result, err
			}
			n, writeErr := upload.Write(remaining)
			if writeErr != nil || n <= 0 || n > len(remaining) {
				upload.Close()
				return result, errors.New("pro_audio_firmware_write_failed")
			}
			remaining = remaining[n:]
		}
	}
	if err = upload.Close(); err != nil {
		return result, errors.New("pro_audio_upload_close_failed")
	}
	if err = ctx.Err(); err != nil {
		return result, err
	}
	actual, verifyErr := device.UploadCRC32()
	if verifyErr != nil {
		return result, errors.New("pro_audio_firmware_readback_failed")
	}
	if actual != checksum.Sum32() {
		return result, errors.New("pro_audio_firmware_readback_mismatch")
	}
	if err = ctx.Err(); err != nil {
		return result, err
	}
	if err = device.Start(); err != nil {
		return result, errors.New("pro_audio_start_failed")
	}
	complete = true
	return LoadResult{Firmware: image, Bytes: size, BootRequested: true}, nil
}

type zeroReader struct{}

func (zeroReader) Read(p []byte) (int, error) {
	clear(p)
	return len(p), nil
}
