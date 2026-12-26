package platform

import (
	"bytes"
	"encoding/json"
	"os"
	"strings"
)

type Runtime struct {
	Pro         bool
	MU300       bool
	Model       string
	VoiceStatus string
}

func (r Runtime) NativeOwner() bool { return r.Pro || r.MU300 }
func (r Runtime) Backend() string {
	if r.Pro {
		return "pro"
	}
	if r.MU300 {
		return "mu300"
	}
	return "e5"
}

func Detect() Runtime { return DetectWith(os.ReadFile) }
func DetectWith(read func(string) ([]byte, error)) Runtime {
	marker, _ := read("/etc/mu300/model")
	// Prefer the installed owner/capabilities, not one fork's release-file
	// format. E5 uses the same SoC and must retain its ModemManager owner.
	var release struct {
		Profile string `json:"profile"`
	}
	raw, err := read("/etc/mu300/release.json")
	if err == nil {
		_ = json.Unmarshal(raw, &release)
	}
	_, e5Marker := read("/etc/e5/device-profile")
	_, atClient := read("/opt/mu300/bin/mu300-at")
	_, smsClient := read("/opt/mu300/bin/mu300-sms")
	native := release.Profile != "e5" && e5Marker != nil && (release.Profile == "mu300" || (atClient == nil && smsClient == nil))
	board, boardErr := read("/proc/device-tree/compatible")
	proBoard := false
	for _, value := range bytes.Split(board, []byte{0}) {
		if string(value) == "sprd,ums9632" {
			proBoard = true
		}
	}
	// Product markers can be absent after an update, or stale on another
	// family. Use actual SoC plus independent product evidence as fallback.
	if model := proProduct(string(marker)); model != "" && (boardErr != nil || proBoard) {
		return Runtime{Pro: true, Model: model, VoiceStatus: "/run/e5-sip/pro-voice.json"}
	}
	if proBoard {
		model := proProduct(release.Profile)
		if model == "" {
			if raw, e := read("/proc/device-tree/model"); e == nil {
				model = proProduct(string(raw))
			}
		}
		if model == "" && (e5Marker == nil || atClient != nil || smsClient != nil) {
			return Runtime{VoiceStatus: "/run/e5-voice-audio/status.json"}
		}
		// Known Pro family with an unknown product remains Pro; never route
		// it to E5's ModemManager or guess a product-specific audio profile.
		return Runtime{Pro: true, Model: model, VoiceStatus: "/run/e5-sip/pro-voice.json"}
	}
	if native && boardErr == nil {
		for _, compatible := range bytes.Split(board, []byte{0}) {
			if string(compatible) != "sprd,ums9620" {
				continue
			}
			model := "f50"
			if _, e := read("/proc/device-tree/charger_policy_service/name"); e == nil {
				model = "u30air"
			} else {
				for _, path := range []string{"/proc/device-tree/soc/soc:ap-ahb/i2c@2270000/aw9523b_led@5b/name", "/proc/device-tree/soc/ap-ahb/i2c@2270000/aw9523b_led@5b/name"} {
					if _, e := read(path); e == nil {
						model = "v50"
						break
					}
				}
			}
			return Runtime{MU300: true, Model: model, VoiceStatus: "/run/e5-sip/mu300-voice.json"}
		}
	}
	return Runtime{VoiceStatus: "/run/e5-voice-audio/status.json"}
}

func proProduct(value string) string {
	normal := strings.ToLower(strings.Trim(value, "\x00 \r\n\t"))
	normal = strings.NewReplacer(" ", "", "-", "", "_", "").Replace(normal)
	switch normal {
	case "u30pro", "zteu30pro", "mu5358", "mu5358d", "mu5358e":
		return "u30pro"
	case "f50pro", "ztef50pro", "mu3356":
		return "f50pro"
	}
	return ""
}
