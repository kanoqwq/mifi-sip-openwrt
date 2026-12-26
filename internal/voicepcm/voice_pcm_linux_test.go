//go:build linux && (arm64 || amd64)

// SPDX-License-Identifier: GPL-3.0-only
// Adapted from the reference recorded in ORIGIN.json.
package voicepcm

import (
	"bufio"
	"errors"
	"io"
	"strings"
	"syscall"
	"testing"
	"unsafe"
)

func TestParseVoicePCMScanner(t *testing.T) {
	tests := []struct {
		name  string
		table string
		want  string
	}{
		{
			name:  "older Unisoc device 18",
			table: "00-18: FE_ST_VOICE_PCM_P (*) :  : playback 1\n",
			want:  "/dev/snd/pcmC0D18p",
		},
		{
			name: "E5 device 53",
			table: "00-09: FE_ST_VOICE_C (*) :  : capture 1\n" +
				"00-53: FE_ST_VOICE_PCM_P (*) :  : playback 1\n",
			want: "/dev/snd/pcmC0D53p",
		},
		{
			name:  "nonzero card",
			table: "02-07: FE_ST_VOICE_PCM_P (*) :  : playback 1\n",
			want:  "/dev/snd/pcmC2D7p",
		},
	}

	for _, tt := range tests {
		t.Run(tt.name, func(t *testing.T) {
			got, err := parseVoicePCMScanner(bufio.NewScanner(strings.NewReader(tt.table)))
			if err != nil {
				t.Fatalf("parseVoicePCMScanner: %v", err)
			}
			if got != tt.want {
				t.Fatalf("parseVoicePCMScanner = %q, want %q", got, tt.want)
			}
		})
	}
}

func TestPlaybackTransfersPartialFramesAndRejectsFalseAcknowledgements(t *testing.T) {
	for _, result := range []int64{0, 641, -int64(syscall.EIO), 160} {
		calls := 0
		v := &VoiceInject{channels: 1, control: func(req uintptr, ptr unsafe.Pointer) error {
			if req != iocWriteI {
				t.Fatal("transfer unexpectedly changed PCM state")
			}
			calls++
			x := (*sndXferi)(ptr)
			if result == 160 && x.Frames != uint64(640-(calls-1)*160) {
				t.Fatal("partial write replayed accepted data", x.Frames)
			}
			x.Result = result
			return nil
		}}
		err := v.transfer(make([]int16, 640))
		if result == 160 {
			if err != nil || calls != 4 {
				t.Fatal("partial period was dropped", err, calls)
			}
		} else if result < 0 {
			if !errors.Is(err, syscall.EIO) {
				t.Fatal("negative transfer result was acknowledged", err)
			}
		} else if !errors.Is(err, io.ErrNoProgress) {
			t.Fatal("unqueued data was acknowledged", result, err)
		}
	}
}

func TestPlaybackTimeoutRecoveryDropsRunningPCMBeforePrepare(t *testing.T) {
	state, writes := "running", 0
	v := &VoiceInject{channels: 1, periodFrames: 640, control: func(req uintptr, ptr unsafe.Pointer) error {
		switch req {
		case iocWriteI:
			writes++
			if writes == 1 {
				return syscall.EIO
			}
			x := (*sndXferi)(ptr)
			x.Result = int64(x.Frames)
		case iocDrop:
			state = "setup"
		case iocPrepare:
			if state == "running" {
				return syscall.EBUSY
			}
			state = "prepared"
		case iocStart:
			state = "running"
		}
		return nil
	}}
	if wrote, err := v.writePeriod(make([]int16, 640)); wrote || err != nil || state != "running" || v.XRuns() != 1 || writes != 3 {
		t.Fatal("timeout recovery failed or falsely acknowledged discarded audio", wrote, err, state, writes)
	}
}

func TestParseVoicePCMScannerRejectsCaptureOnly(t *testing.T) {
	_, err := parseVoicePCMScanner(bufio.NewScanner(strings.NewReader(
		"00-53: FE_ST_VOICE_PCM_P (*) :  : capture 1\n")))
	if err == nil {
		t.Fatal("capture-only endpoint must not be selected for playback")
	}
}

func TestParseVoicePCMScannerRejectsSimilarAndAmbiguousNames(t *testing.T) {
	for _, table := range []string{
		"00-53: FE_ST_VOICE_PCM_P_OTHER (*) :  : playback 1\n",
		"00-18: FE_ST_VOICE_PCM_P (*) :  : playback 1\n01-18: FE_ST_VOICE_PCM_P (*) :  : playback 1\n",
	} {
		if _, err := parseVoicePCMScanner(bufio.NewScanner(strings.NewReader(table))); err == nil {
			t.Fatal("unsafe endpoint accepted", table)
		}
	}
}
