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
	samples := make([]int16, 960)
	raw := make([]byte, len(samples)*4)
	var n int
	var early bool
	for {
		if _, err := fmt.Fprintln(output, voiceCaptureReady); err != nil {
			return err
		}
		var command [1]byte
		if _, err := io.ReadFull(control, command[:]); err != nil {
			return err
		}
		switch command[0] {
		case 1:
			early = false
		case 2:
			early = true
			waiter, ok := reader.(interface{ WaitForSamples() error })
			if ok {
				err = waiter.WaitForSamples()
			} else {
				err = errors.New("capture_event_wait_unavailable")
			}
		default:
			return errors.New("invalid_capture_start_command")
		}
		if err == nil {
			err = reader.Start()
		}
		if err == nil && !early && fallback && actual == 16000 {
			// Some drivers accept START but reject the first transfer. Check
			// before publishing the rate. Early media must acknowledge START
			// without waiting for the baseband to deliver its first frame.
			n, err = reader.Read(samples)
			if err == nil && (n <= 0 || n > len(samples)) {
				err = io.ErrNoProgress
			}
		}
		if err == nil {
			break
		}
		if !fallback || actual != 16000 {
			return err
		}
		reader.Close()
		n = 0
		actual = 8000
		reader, err = open(actual)
		if err != nil {
			return err
		}
		// Reopening changes the prepared endpoint. Wait for the parent
		// to replay the native voice parameters before starting again.
	}
	if rate == 16000 {
		if _, err := fmt.Fprintln(output, actual); err != nil {
			return err
		}
	}
	if early {
		if _, err := fmt.Fprintln(output, voiceCaptureStarted); err != nil {
			return err
		}
	}
	for {
		if n == 0 {
			n, err = reader.Read(samples)
			if err != nil {
				return err
			}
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
		n = 0
	}
}
