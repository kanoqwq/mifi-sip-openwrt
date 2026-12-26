//go:build linux && (arm64 || amd64)

package media

import (
	"io"

	"github.com/kanoqwq/e5-sip-gateway/internal/voicepcm"
)

// Explicit MU300 worker; E5/Pro keep their existing direct voice capture.
// The caller must own the main voice scene and the dump routes before START.
func RunMU300VoiceCapture(control io.Reader, output io.Writer) error {
	return runVoiceCapture(control, output, func() (voicePCMReader, error) {
		return voicepcm.OpenMU300DumpCapture()
	})
}
