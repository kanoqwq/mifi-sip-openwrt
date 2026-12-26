//go:build linux

package media

import (
	"context"
	"errors"
)

// MU300 shares native call ownership with Pro, but its UMS9620 route names,
// clocks and 48 kHz dump are independent from Pro's codec and direct tap.
func validateMU300Profile(p Profile) error {
	if p.Backend != "mu300" || p.Compatible != "sprd,ums9620" || p.EchoCancellation {
		return errors.New("invalid_mu300_media_profile")
	}
	if p.Playback != "FE_ST_VOICE_PCM_P" || p.PlaybackRate != 16000 || p.PlaybackPeriod != 640 ||
		p.Capture != "FE_ST_DUMP" || p.CaptureRate != 48000 || p.CapturePeriod != 960 {
		return errors.New("unsupported_media_geometry")
	}
	wanted := mu300RouteValues()
	for _, r := range p.Routes {
		if wanted[r.Name] == "" || wanted[r.Name] != r.Value {
			return errors.New("invalid_mu300_media_route")
		}
		delete(wanted, r.Name)
	}
	if len(wanted) != 0 {
		return errors.New("mu300_voice_routes_missing")
	}
	return nil
}

func mu300RouteValues() map[string]string {
	return map[string]string{
		"agdsp_access_en":             "1",
		"VBC_DSP_VOICE_PCM_PLAY_MODE": "VOICE_PCM_PLAY_UPLINK_ONLY",
		"VBC_DSP_VOICE_CAPTURE_TYPE":  "VOICE_CAPTURE_DOWNLINK",
		"VBC_DUMP_POS":                "DUMP_POS_DAC1_E",
		"VBC_IIS_MASTER_ENALBE":       "enable",
		"VBC_IIS_MST_SEL_0_TYPE":      "VBC_MASTER_INTERNAL",
		"VBC_IIS_MST_SEL_1_TYPE":      "VBC_MASTER_INTERNAL",
		"VBC_DL_MUTE":                 "disable",
		"VBC DAC1 DSP MDG Set":        "0,1024",
		"S_VOICE_PCM_P SWITCH":        "1", "S_VOICE_CAP_C SWITCH": "1",
		"S_VBC_DUMP SWITCH": "1", "S_VOICE_P_CODEC SWITCH": "1", "S_VOICE_C_CODEC SWITCH": "1",
	}
}

func MU300Profile(model string) Profile {
	// The route implementation is accepted on F50. Other MU300 devices use
	// the SAME backend when their actual PCM/control capabilities match;
	// this does not claim per-model hardware acceptance or gate model names.
	p := Profile{Backend: "mu300", Version: 1, Validated: true,
		Evidence:   "Shared UMS9620 backend accepted by F50 user 2026-11-18; other models checked by live capabilities, not a model/version/hash allowlist",
		Compatible: "sprd,ums9620", Model: model, Playback: "FE_ST_VOICE_PCM_P", Capture: "FE_ST_DUMP",
		PlaybackRate: 16000, PlaybackPeriod: 640, CaptureRate: 48000, CapturePeriod: 960}
	values := mu300RouteValues()
	for _, name := range []string{"agdsp_access_en", "VBC_DSP_VOICE_PCM_PLAY_MODE", "VBC_DSP_VOICE_CAPTURE_TYPE", "VBC_DUMP_POS",
		"VBC_IIS_MASTER_ENALBE", "VBC_IIS_MST_SEL_0_TYPE", "VBC_IIS_MST_SEL_1_TYPE", "VBC DAC1 DSP MDG Set", "VBC_DL_MUTE",
		"S_VOICE_PCM_P SWITCH", "S_VOICE_CAP_C SWITCH", "S_VOICE_P_CODEC SWITCH", "S_VOICE_C_CODEC SWITCH", "S_VBC_DUMP SWITCH"} {
		p.Routes = append(p.Routes, Route{Name: name, Value: values[name]})
	}
	return p
}

func replayMU300Clock(ctx context.Context, card string, routes []Route) error {
	for _, route := range routes {
		if route.Name != "VBC_IIS_MASTER_ENALBE" && route.Name != "VBC_IIS_MST_SEL_0_TYPE" && route.Name != "VBC_IIS_MST_SEL_1_TYPE" && route.Name != "VBC_DL_MUTE" && route.Name != "VBC DAC1 DSP MDG Set" {
			continue
		}
		// These exact values were already journalled before the first write.
		// Reissue after hostless START without replacing the recovery journal.
		if _, err := mixer(ctx, card, route.Name, route.Value); err != nil {
			return err
		}
	}
	return nil
}
