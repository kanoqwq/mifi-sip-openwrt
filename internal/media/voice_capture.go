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
	return RunVoiceCaptureAt(control, output, 8000)
}

func RunVoiceCaptureAt(control io.Reader, output io.Writer, rate int) error {
	return runVoiceCaptureAt(control, output, rate, func(rate int) (voicePCMReader, error) {
		return voicepcm.OpenVoiceCaptureAt(uint32(rate))
	}, true)
}

func runVoiceCapture(control io.Reader, output io.Writer, open func() (voicePCMReader, error)) error {
	return runVoiceCaptureAt(control, output, 8000, func(int) (voicePCMReader, error) { return open() }, false)
}

func runVoiceCaptureAt(control io.Reader, output io.Writer, rate int, open func(int) (voicePCMReader, error), fallback bool) error {
	actual := rate
	reader, err := open(actual)
	if err != nil && fallback && actual == 16000 {
		actual = 8000
		reader, err = open(actual)
	}
	if err != nil {
		return err
	}
	defer func() {
		if reader != nil {
			reader.Close()
		}
	}()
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
	start := func() error {
		if command[0] == 2 {
			waiter, ok := reader.(interface{ WaitForSamples() error })
			if !ok {
				return errors.New("capture_event_wait_unavailable")
			}
			if err := waiter.WaitForSamples(); err != nil {
				return err
			}
		}
		return reader.Start()
	}
	err = start()
	if err != nil && fallback && actual == 16000 {
		reader.Close()
		actual = 8000
		reader, err = open(actual)
		if err != nil {
			return err
		}
		err = start()
	}
	if err != nil {
		return err
	}
	if rate == 16000 {
		if _, err := fmt.Fprintln(output, actual); err != nil {
			return err
		}
	}
	if command[0] == 2 {
		if _, err := fmt.Fprintln(output, voiceCaptureStarted); err != nil {
			return err
		}
	}
	samples := make([]int16, 960)
	raw := make([]byte, len(samples)*4)
	for {
		n, err := reader.Read(samples)
		if err != nil {
			return err
		}
		if n <= 0 || n > len(samples) {
			return io.ErrNoProgress
		}
		frame := ConvertPCMRate(samples[:n], actual, rate)
		for i, sample := range frame {
			binary.LittleEndian.PutUint16(raw[2*i:], uint16(sample))
		}
		for pending := raw[:len(frame)*2]; len(pending) > 0; {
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
