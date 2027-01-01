//go:build linux && (arm64 || amd64)

package media

import (
	"io"

	"github.com/kanoqwq/e5-sip-gateway/internal/voicepcm"
)

// Explicit MU300 worker; E5/Pro keep their existing direct voice capture.
// The caller must own the main voice scene and the dump routes before START.
func RunMU300VoiceCapture(control io.Reader, output io.Writer) error {
	return RunMU300VoiceCaptureAt(control, output, 8000)
}

func RunMU300VoiceCaptureAt(control io.Reader, output io.Writer, rate int) error {
	return runVoiceCaptureAt(control, output, rate, func(rate int) (voicePCMReader, error) {
		return voicepcm.OpenMU300DumpCaptureAt(rate)
	}, false)
}
