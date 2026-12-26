//go:build linux && (arm64 || amd64)

package media

import (
	"encoding/binary"
	"errors"
	"fmt"
	"io"

	"github.com/kanoqwq/e5-sip-gateway/internal/voicepcm"
)

const voiceCaptureReady = "E5-SIP-VOICE-CAPTURE-PREPARED"
const voiceCaptureStarted = "E5-SIP-VOICE-CAPTURE-STARTED"

type voicePCMReader interface {
	Start() error
	Read([]int16) (int, error)
	Close()
}

func RunVoiceCapture(control io.Reader, output io.Writer) error {
	return runVoiceCapture(control, output, func() (voicePCMReader, error) {
		return voicepcm.OpenVoiceCapture()
	})
}

func runVoiceCapture(control io.Reader, output io.Writer, open func() (voicePCMReader, error)) error {
	reader, err := open()
	if err != nil {
		return err
	}
	defer reader.Close()
	if _, err := fmt.Fprintln(output, voiceCaptureReady); err != nil {
		return err
	}
	var command [1]byte
	if _, err := io.ReadFull(control, command[:]); err != nil {
		return err
	}
	if command[0] != 1 && command[0] != 2 {
		return errors.New("invalid_capture_start_command")
	}
	if command[0] == 2 {
		waiter, ok := reader.(interface{ WaitForSamples() error })
		if !ok {
			return errors.New("capture_event_wait_unavailable")
		}
		if err := waiter.WaitForSamples(); err != nil {
			return err
		}
	}
	if err := reader.Start(); err != nil {
		return err
	}
	if command[0] == 2 {
		if _, err := fmt.Fprintln(output, voiceCaptureStarted); err != nil {
			return err
		}
	}
	samples := make([]int16, 960)
	raw := make([]byte, len(samples)*2)
	for {
		n, err := reader.Read(samples)
		if err != nil {
			return err
		}
		if n <= 0 || n > len(samples) {
			return io.ErrNoProgress
		}
		for i, sample := range samples[:n] {
			binary.LittleEndian.PutUint16(raw[2*i:], uint16(sample))
		}
		for pending := raw[:n*2]; len(pending) > 0; {
			n, err := output.Write(pending)
			if err != nil {
				return err
			}
			if n == 0 {
				return io.ErrShortWrite
			}
			pending = pending[n:]
		}
	}
}
