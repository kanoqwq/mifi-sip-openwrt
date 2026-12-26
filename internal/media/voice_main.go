//go:build linux && (arm64 || amd64)

package media

import (
	"context"
	"errors"
	"fmt"
	"github.com/kanoqwq/e5-sip-gateway/internal/voicepcm"
	"io"
	"os/signal"
	"syscall"
)

const voiceMainReady = "E5-SIP-PRO-MAIN-VOICE-READY"

// Parent owns the route journal; this child owns only hostless PCM handles.
func RunMainVoice(input io.Reader, output io.Writer) (result error) {
	ctx, cancel := signal.NotifyContext(context.Background(), syscall.SIGTERM, syscall.SIGINT)
	defer cancel()
	main, err := voicepcm.OpenHostlessVoice()
	if err != nil {
		return err
	}
	defer func() { result = errors.Join(result, main.Close()) }()
	if _, err = fmt.Fprintln(output, voiceMainReady); err != nil {
		return err
	}
	ended := make(chan error, 1)
	go func() {
		var value [1]byte
		n, e := input.Read(value[:])
		if n != 0 {
			e = errors.New("unexpected_main_voice_control")
		}
		ended <- e
	}()
	select {
	case <-ctx.Done():
		return nil
	case err := <-ended:
		if errors.Is(err, io.EOF) {
			return nil
		}
		return err
	}
}
