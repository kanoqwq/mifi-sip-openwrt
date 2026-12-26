//go:build linux

package media

import (
	"context"
	"encoding/json"
	"errors"
	"os"
	"os/exec"
	"strings"
)

type nativeCall struct {
	ID        string `json:"id"`
	State     string `json:"state"`
	Card      *int   `json:"card"`
	Direction string `json:"direction"`
}

func voiceMediaCall(call nativeCall) bool {
	return call.State == "active" || (call.Direction == "outgoing" &&
		(call.State == "dialing" || call.State == "ringing-out"))
}

type nativeStatus struct {
	ObserverReady bool         `json:"observer_ready"`
	Active        bool         `json:"active"`
	Muted         bool         `json:"muted"`
	Card          *int         `json:"card"`
	Calls         []nativeCall `json:"calls"`
}

type nativeVoice struct {
	pro                                  bool
	statusPath, routesPath, card, callID string
	sim                                  int
	reapplyControl                       func(context.Context, string, string, string) (string, error)
}

func reapplyNativeControl(ctx context.Context, card, name, value string) (string, error) {
	executable, err := os.Executable()
	if err != nil {
		return "", err
	}
	raw, err := exec.CommandContext(ctx, executable, "voice-control-reapply", card, name, value).Output()
	if err != nil {
		return "", errors.New("native_voice_control_reapply_failed")
	}
	return strings.TrimSpace(string(raw)), nil
}

func readNativeStatus(path string) (nativeStatus, error) {
	var status nativeStatus
	raw, err := os.ReadFile(path)
	if err != nil {
		return status, errors.New("native_audio_unavailable")
	}
	if json.Unmarshal(raw, &status) != nil {
		return status, errors.New("native_audio_unavailable")
	}
	return status, nil
}

func bindNativeVoice(statusPath, routesPath, card string, sim int) (*nativeVoice, error) {
	return bindVoice(statusPath, routesPath, card, sim, false)
}
func bindVoice(statusPath, routesPath, card string, sim int, pro bool) (*nativeVoice, error) {
	if sim < 0 || sim > 1 {
		return nil, errors.New("invalid_media_sim")
	}
	if statusPath == "" {
		statusPath = "/run/e5-voice-audio/status.json"
	}
	if routesPath == "" {
		routesPath = "/usr/share/e5/voice-routes.json"
	}
	status, err := readNativeStatus(statusPath)
	if err != nil {
		return nil, err
	}
	if pro && !status.ObserverReady {
		return nil, errors.New("pro_call_observer_unavailable")
	}
	if !pro && (!status.Active || status.Card == nil || *status.Card != sim) {
		return nil, errors.New("native_audio_owner_mismatch")
	}
	callID := ""
	for _, call := range status.Calls {
		if !voiceMediaCall(call) || call.Card == nil || *call.Card != sim {
			continue
		}
		if call.ID == "" || callID != "" {
			return nil, errors.New("native_audio_owner_ambiguous")
		}
		callID = call.ID
	}
	if callID == "" {
		return nil, errors.New("native_audio_owner_mismatch")
	}
	return &nativeVoice{statusPath: statusPath, routesPath: routesPath, card: card, callID: callID, sim: sim, pro: pro, reapplyControl: reapplyNativeControl}, nil
}

func (n *nativeVoice) ownsCall() bool {
	status, err := readNativeStatus(n.statusPath)
	if n.pro && !status.ObserverReady {
		return false
	}
	if err != nil || (!n.pro && (!status.Active || status.Card == nil || *status.Card != n.sim)) {
		return false
	}
	for _, call := range status.Calls {
		if call.ID == n.callID && voiceMediaCall(call) && call.Card != nil && *call.Card == n.sim {
			return true
		}
	}
	return false
}

// E5's start_audio() prepares both PCM directions and then reapplies profiles
// and volume. Reuse that order and the current native owner's actual values;
// never synthesize a calibration word, take over its notification pipe or replay
// a profile belonging to a different call/SIM.
func (n *nativeVoice) reapply(ctx context.Context) error {
	if !n.ownsCall() {
		return errors.New("native_audio_owner_mismatch")
	}
	if n.pro {
		return ctx.Err()
	} // Pro owns its hostless path; no E5 profile replay.
	var routes struct {
		Profiles []string `json:"PROFILES"`
	}
	raw, err := os.ReadFile(n.routesPath)
	if err != nil || json.Unmarshal(raw, &routes) != nil {
		return errors.New("native_audio_routes_unavailable")
	}
	allowed := map[string]bool{"DSP VBC Profile Select": true, "Audio Structure Profile Select": true, "NXP Profile Select": true}
	if len(routes.Profiles) != len(allowed) {
		return errors.New("native_audio_routes_unavailable")
	}
	for _, name := range routes.Profiles {
		if !allowed[name] {
			return errors.New("native_audio_routes_unavailable")
		}
		allowed[name] = false
	}
	names := append(append([]string(nil), routes.Profiles...), "VBC_VOLUME")
	values := make([]string, len(names))
	for i, name := range names {
		values[i], err = mixer(ctx, n.card, name, "")
		if err != nil {
			return err
		}
	}
	for i, name := range names {
		if !n.ownsCall() {
			return errors.New("native_audio_owner_mismatch")
		}
		value, err := mixer(ctx, n.card, name, "")
		if err != nil {
			return err
		}
		if value != values[i] {
			return errors.New("native_audio_profile_changed")
		}
		value, err = n.reapplyControl(ctx, n.card, name, values[i])
		if err != nil {
			return err
		}
		if value != values[i] {
			return errors.New("mixer_readback_mismatch")
		}
	}
	if ctx.Err() != nil {
		return ctx.Err()
	}
	if !n.ownsCall() {
		return errors.New("native_audio_owner_mismatch")
	}
	return nil
}
