package mu300audio

import (
	"context"
	"encoding/json"
	"errors"
	"io/fs"
	"os/exec"
	"strconv"
	"strings"
	"time"
)

// Manager initializes the plugin's audio bundle or adopts working audio. It
// does not flash partitions or reserve RAM at runtime.
// Readiness follows live devices, never bundle hashes, module names, kernel
// release strings or plugin ownership of an already working driver stack.
type Manager struct{ Root fs.FS }

func (m Manager) Prepare(ctx context.Context) error {
	if m.Ready() == nil {
		return nil
	}
	ctx, cancel := context.WithTimeout(ctx, 90*time.Second)
	defer cancel()
	if err := exec.CommandContext(ctx, "python3", "/usr/libexec/e5-sip-mu300-audio", "prepare").Run(); err != nil {
		return errors.New("mu300_audio_not_initialized")
	}
	return m.Ready()
}

func (m Manager) Ready() error {
	read := func(path string) []byte { b, _ := fs.ReadFile(m.Root, path); return b }
	var state struct {
		BootID      string `json:"boot_id"`
		Initialized bool   `json:"initialized"`
	}
	if json.Unmarshal(read("run/e5-sip/mu300-audio.json"), &state) != nil || !state.Initialized ||
		state.BootID != strings.TrimSpace(string(read("proc/sys/kernel/random/boot_id"))) {
		return errors.New("mu300_audio_not_initialized")
	}
	_, err := PCMCard(read("proc/asound/pcm"))
	return err
}

// Resolve actual duplex/tap capabilities, including built-in or externally
// loaded drivers. ALSA card/device numbering may differ across kernels.
func PCMCard(table []byte) (int, error) {
	wanted := map[string][]string{"FE_ST_VOICE": {"playback", "capture"}, "FE_ST_VOICE_PCM_P": {"playback"}, "FE_ST_DUMP": {"capture"}}
	seen := map[string]bool{}
	card := -1
	for _, line := range strings.Split(string(table), "\n") {
		parts := strings.SplitN(line, ":", 3)
		if len(parts) != 3 {
			continue
		}
		names := strings.Fields(parts[1])
		if len(names) == 0 {
			continue
		}
		directions, ok := wanted[names[0]]
		if !ok {
			continue
		}
		if seen[names[0]] {
			return -1, errors.New("mu300_audio_pcm_ambiguous")
		}
		for _, direction := range directions {
			if !strings.Contains(parts[2], direction) {
				return -1, errors.New("mu300_audio_pcm_direction_missing")
			}
		}
		n, err := strconv.Atoi(strings.Split(strings.TrimSpace(parts[0]), "-")[0])
		if err != nil || n < 0 || (card >= 0 && card != n) {
			return -1, errors.New("mu300_audio_pcm_card_mismatch")
		}
		card = n
		seen[names[0]] = true
	}
	if len(seen) != len(wanted) || card < 0 {
		return -1, errors.New("mu300_audio_driver_stack_missing")
	}
	return card, nil
}
