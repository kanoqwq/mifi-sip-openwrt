package proaudio

import (
	"context"
	"errors"
)

// AttachIO deliberately cannot stop a DSP or open firmware/partition files.
// The kernel endpoint succeeds only after both native MISC replies arrive.
type AttachIO interface {
	Attach() error
}

type InitResult struct {
	Source                    string `json:"source"`
	InitialHandshakeConfirmed bool   `json:"initial_handshake_confirmed"`
	MediaValidated            bool   `json:"media_validated"`
}

// InitDSP follows stock startup: adopt the bootloader-started DSP instead of
// resetting and reloading an already initialized image. Failure never falls
// through to a destructive reset or claims that PCM has been validated.
func InitDSP(ctx context.Context, device AttachIO) (InitResult, error) {
	if err := ctx.Err(); err != nil {
		return InitResult{}, err
	}
	if err := device.Attach(); err != nil {
		return InitResult{}, errors.Join(errors.New("pro_audio_existing_dsp_unresponsive"), err)
	}
	if err := ctx.Err(); err != nil {
		return InitResult{}, err
	}
	return InitResult{Source: "bootloader", InitialHandshakeConfirmed: true}, nil
}
