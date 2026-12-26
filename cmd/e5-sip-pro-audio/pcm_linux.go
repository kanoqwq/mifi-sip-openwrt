package main

import (
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/voicepcm"
)

// Explicit diagnostic, not automatic startup or end-to-end SIP validation.
// It owns/restores native Lark routes and the hostless main speech path,
// queues only silence and discards captured audio after counting real frames.
// No AT command, call, recording file or firmware reset is involved.
func checkPCM() (result error) {
	watchdog := time.AfterFunc(12*time.Second, func() { os.Exit(124) })
	defer watchdog.Stop()
	path, err := voicepcm.OpenProVoicePath()
	if err != nil {
		return fmt.Errorf("pro_audio_main_voice_path: %w", err)
	}
	defer func() { result = errors.Join(result, path.Close()) }()
	inject, err := voicepcm.OpenVoiceInject()
	if err != nil {
		return fmt.Errorf("pro_audio_pcm_playback: %w", err)
	}
	defer inject.Close()
	capture, err := voicepcm.OpenVoiceCapture()
	if err != nil {
		return fmt.Errorf("pro_audio_pcm_capture: %w", err)
	}
	defer capture.Close()
	if err := capture.Start(); err != nil {
		return fmt.Errorf("pro_audio_pcm_capture_start: %w", err)
	}
	// Let each direction block on its own DSP clock. Alternating a 120-ms
	// capture read with writes would starve the 80-ms injection buffer.
	written := make(chan error, 1)
	go func() {
		silence := make([]int16, 320)
		for block := 0; block < 48; block++ {
			if wrote, err := inject.Write(silence); err != nil || !wrote {
				written <- errors.Join(err, errors.New("playback_not_confirmed"))
				return
			}
		}
		written <- nil
	}()
	var writeError error
	joined := false
	joinWriter := func() error {
		if !joined {
			writeError = <-written
			joined = true
		}
		return writeError
	}
	// Wait before closing either PCM, including on an early capture error.
	defer func() { result = errors.Join(result, joinWriter()) }()
	samples := make([]int16, 960)
	total, nonzero := 0, 0
	for block := 0; block < 16; block++ {
		n, err := capture.Read(samples)
		if err != nil {
			if snapshot, readErr := os.ReadFile("/sys/module/pro_audio_stack/parameters/pcm_state"); readErr == nil {
				fmt.Fprint(os.Stderr, string(snapshot))
			}
			return fmt.Errorf("pro_audio_pcm_capture_read: %w", err)
		}
		total += n
		for _, sample := range samples[:n] {
			if sample != 0 {
				nonzero++
			}
		}
	}
	if err := joinWriter(); err != nil {
		return fmt.Errorf("pro_audio_pcm_silence_write: %w", err)
	}
	if inject.XRuns() != 0 {
		return fmt.Errorf("pro_audio_pcm_playback_xruns: %d", inject.XRuns())
	}
	return json.NewEncoder(os.Stdout).Encode(struct {
		PlaybackStarted bool `json:"playback_started"`
		CaptureFrames   int  `json:"capture_frames"`
		NonzeroSamples  int  `json:"nonzero_samples"`
		PlaybackXRuns   int  `json:"playback_xruns"`
		MediaValidated  bool `json:"media_validated"`
	}{true, total, nonzero, inject.XRuns(), false})
}
