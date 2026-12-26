//go:build linux

package media

import (
	"context"
	"os"
	"strings"
)

// Probe reads capabilities only. It never opens a PCM stream or writes mixers.
func Probe() map[string]any {
	result := map[string]any{"read_only": true, "hardware_validated": false}
	if raw, err := os.ReadFile("/etc/e5/device-profile"); err == nil {
		result["model"] = strings.TrimSpace(string(raw))
	}
	if raw, err := os.ReadFile("/proc/device-tree/compatible"); err == nil {
		result["compatible"] = strings.Split(strings.TrimRight(string(raw), "\x00"), "\x00")
	}
	if raw, err := os.ReadFile("/proc/asound/pcm"); err == nil {
		result["pcm_table"] = string(raw)
	}
	p := Profile{Playback: "FE_ST_VOICE_PCM_P", Capture: "FE_ST_VOICE_C"}
	play, capture, err := resolveEndpoints(p, "/proc/asound/pcm")
	if err != nil {
		result["error"] = "voice_pcm_endpoints_missing"
		return result
	}
	result["playback"] = play
	result["capture"] = capture
	card := strings.Split(strings.TrimPrefix(play, "hw:"), ",")[0]
	controls := map[string]any{}
	for _, name := range []string{"S_VOICE_PCM_P SWITCH", "S_VOICE_CAP_C SWITCH", "VBC_DSP_VOICE_PCM_PLAY_MODE", "VBC_DSP_VOICE_CAPTURE_TYPE"} {
		value, err := mixer(context.Background(), card, name, "")
		if err != nil {
			controls[name] = map[string]any{"available": false}
		} else {
			controls[name] = map[string]any{"available": true, "value": value}
		}
	}
	result["controls"] = controls
	return result
}
