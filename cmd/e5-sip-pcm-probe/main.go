//go:build linux && (arm64 || amd64)

// SPDX-License-Identifier: GPL-3.0-only
// A bounded diagnostic for the reference writer, not a SIP or AT service.
package main

import (
	"encoding/binary"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"strings"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/voicepcm"
)

func nativeCallReady() error {
	model, err := os.ReadFile("/etc/e5/device-profile")
	if err != nil || strings.TrimSpace(string(model)) != "t551m" {
		return errors.New("diagnostic requires T551M")
	}
	raw, err := os.ReadFile("/run/e5-voice-audio/status.json")
	if err != nil {
		return err
	}
	var state struct {
		Active bool `json:"active"`
		Calls  []struct {
			State string `json:"state"`
		} `json:"calls"`
	}
	if err = json.Unmarshal(raw, &state); err != nil {
		return err
	}
	for _, call := range state.Calls {
		if state.Active && call.State == "active" {
			return nil
		}
	}
	return errors.New("active native call required; no PCM opened")
}

func run() error {
	// Read the complete, bounded 8-kHz mono S16LE test signal before opening
	// PCM. No generated loud tone, microphone recording or mixer changes.
	const maximum = 4 * 8000 * 2
	raw, err := io.ReadAll(io.LimitReader(os.Stdin, maximum+1))
	if err != nil {
		return err
	}
	if len(raw) == 0 || len(raw) > maximum || len(raw)%320 != 0 {
		return errors.New("supply at most four seconds of whole 20-ms S16LE frames")
	}
	if err = nativeCallReady(); err != nil {
		return err
	}
	writer, err := voicepcm.OpenVoiceInject()
	if err != nil {
		return err
	}
	defer writer.Close()
	for offset := 0; offset < len(raw); offset += 320 {
		if err = nativeCallReady(); err != nil {
			return err
		}
		frame := make([]int16, 160)
		for i := range frame {
			frame[i] = int16(binary.LittleEndian.Uint16(raw[offset+i*2:]))
		}
		// The reference blocks on the DSP, rather than imposing a second clock.
		if _, err = writer.Write(frame); err != nil {
			return err
		}
	}
	fmt.Printf("reference PCM completed: samples=%d xruns=%d\n", len(raw)/2, writer.XRuns())
	return nil
}

func main() {
	// A wedged kernel ioctl must not leave this diagnostic running forever.
	// Process exit closes the PCM; the invoking trial restores its mixer snapshot.
	watchdog := time.AfterFunc(8*time.Second, func() { os.Exit(124) })
	defer watchdog.Stop()
	if err := run(); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
