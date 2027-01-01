//go:build linux && (arm64 || amd64)

package media

import (
	"encoding/binary"
	"errors"
	"fmt"
	"io"

	"github.com/kanoqwq/e5-sip-gateway/internal/voicepcm"
)

const voicePlaybackReady = "E5-SIP-VOICE-PCM-READY"

type voicePCMWriter interface {
	Write([]int16) (bool, error)
	Close()
	XRuns() int
}

// RunVoicePlayback is the child-process boundary around the reference writer.
// The gateway owns routing and lifecycle. Killing the child also closes PCM if
// a kernel ioctl blocks, without stranding the gateway's cleanup goroutine.
func RunVoicePlayback(input io.Reader, ready io.Writer) error {
	return RunVoicePlaybackAt(input, ready, 8000)
}

func RunVoicePlaybackAt(input io.Reader, ready io.Writer, rate int) error {
	return runVoicePlaybackAt(input, ready, rate, func() (voicePCMWriter, error) {
		return voicepcm.OpenVoiceInjectAt(uint32(rate))
	})
}

func runVoicePlayback(input io.Reader, ready io.Writer, open func() (voicePCMWriter, error)) error {
	return runVoicePlaybackAt(input, ready, 8000, open)
}

func runVoicePlaybackAt(input io.Reader, ready io.Writer, rate int, open func() (voicePCMWriter, error)) error {
	writer, err := open()
	if err != nil {
		return err
	}
	defer writer.Close()
	// OpenVoiceInject returns after HW/SW parameters, buffer priming and START.
	if _, err = fmt.Fprintln(ready, voicePlaybackReady); err != nil {
		return err
	}
	raw := make([]byte, 2*rate/50)
	var pendingReference []int16
	for {
		n, err := io.ReadFull(input, raw)
		if err != nil {
			if err == io.EOF && n == 0 {
				return nil
			}
			return errors.New("incomplete_voice_pcm_frame")
		}
		frame := make([]int16, rate/50)
		for i := range frame {
			frame[i] = int16(binary.LittleEndian.Uint16(raw[i*2:]))
		}
		// The reference accumulates/resamples frames and blocks on the DSP.
		// Do not pace it using another wall-clock timer.
		pendingReference = append(pendingReference, ConvertPCMRate(frame, rate, 8000)...)
		xruns := writer.XRuns()
		wrote, err := writer.Write(frame)
		if err != nil {
			return err
		}
		if writer.XRuns() != xruns {
			pendingReference = nil
			if err = writePlaybackEvent(ready, 'R', nil); err != nil {
				return err
			}
		} else if wrote {
			// Acknowledge accepted PCM, not network enqueue or pipe write time.
			for len(pendingReference) > 0 {
				chunk := min(len(pendingReference), 320)
				if err = writePlaybackEvent(ready, 'P', pendingReference[:chunk]); err != nil {
					return err
				}
				pendingReference = pendingReference[chunk:]
			}
			pendingReference = nil
		}
	}
}

func writePlaybackEvent(output io.Writer, kind byte, samples []int16) error {
	if len(samples) > 320 {
		return errors.New("invalid_playback_reference_size")
	}
	raw := make([]byte, 3+2*len(samples))
	raw[0] = kind
	binary.LittleEndian.PutUint16(raw[1:3], uint16(len(samples)))
	for i, v := range samples {
		binary.LittleEndian.PutUint16(raw[3+i*2:], uint16(v))
	}
	for len(raw) > 0 {
		n, err := output.Write(raw)
		if err != nil {
			return err
		}
		if n == 0 {
			return io.ErrShortWrite
		}
		raw = raw[n:]
	}
	return nil
}

func readPlaybackEvent(input io.Reader) ([]int16, bool, error) {
	var header [3]byte
	if _, err := io.ReadFull(input, header[:]); err != nil {
		return nil, false, err
	}
	count := int(binary.LittleEndian.Uint16(header[1:]))
	if header[0] == 'R' && count == 0 {
		return nil, true, nil
	}
	if header[0] != 'P' || count < 1 || count > 320 {
		return nil, false, errors.New("invalid_playback_reference")
	}
	raw := make([]byte, count*2)
	if _, err := io.ReadFull(input, raw); err != nil {
		return nil, false, err
	}
	pcm := make([]int16, count)
	for i := range pcm {
		pcm[i] = int16(binary.LittleEndian.Uint16(raw[i*2:]))
	}
	return pcm, false, nil
}
