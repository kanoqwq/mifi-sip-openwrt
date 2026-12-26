package platform

import (
	"errors"
	"testing"
)

func TestOnlyExplicitProModelUsesProAdapter(t *testing.T) {
	for _, model := range []string{"u30pro", "f50pro", "mu300", "u30air", "t551m", ""} {
		r := DetectWith(func(path string) ([]byte, error) {
			if model == "" || path != "/etc/mu300/model" {
				return nil, errors.New("missing")
			}
			return []byte(model + "\n"), nil
		})
		if r.Pro != (model == "u30pro" || model == "f50pro") {
			t.Fatal("model crossed adapters", model, r)
		}
	}
}

func TestDetectionKeepsE5AndProOwnersSeparate(t *testing.T) {
	for _, test := range []struct {
		model string
		pro   bool
		path  string
	}{
		{"t551m", false, "/run/e5-voice-audio/status.json"},
		{"yuanhang41s", false, "/run/e5-voice-audio/status.json"},
		{"u30pro", true, "/run/e5-sip/pro-voice.json"},
		{"f50pro", true, "/run/e5-sip/pro-voice.json"},
	} {
		r := DetectWith(func(path string) ([]byte, error) {
			if path != "/etc/mu300/model" {
				return nil, errors.New("missing fixture file")
			}
			if !test.pro {
				return nil, errors.New("E5 has no Pro model marker")
			}
			return []byte(test.model + "\n"), nil
		})
		if r.Pro != test.pro || r.VoiceStatus != test.path {
			t.Fatalf("%s chose wrong owner: %+v", test.model, r)
		}
	}
}

func TestMU300WithoutProMarkerUsesNativeOwner(t *testing.T) {
	for _, model := range []string{"f50", "v50", "u30air"} {
		files := map[string]string{
			"/etc/mu300/release.json":      `{"profile":"mu300","kernel_release":"future-kernel"}`,
			"/proc/device-tree/compatible": "sprd,ums9620\x00",
		}
		if model == "u30air" {
			files["/proc/device-tree/charger_policy_service/name"] = "charger_policy_service\x00"
		}
		if model == "v50" {
			files["/proc/device-tree/soc/ap-ahb/i2c@2270000/aw9523b_led@5b/name"] = "aw9523b_led\x00"
		}
		r := DetectWith(func(path string) ([]byte, error) {
			if v, ok := files[path]; ok {
				return []byte(v), nil
			}
			return nil, errors.New("missing")
		})
		if !r.MU300 || r.Pro || !r.NativeOwner() || r.Backend() != "mu300" || r.Model != model || r.VoiceStatus != "/run/e5-sip/mu300-voice.json" {
			t.Fatal(model, r)
		}
		files["/etc/mu300/release.json"] = `{"profile":"e5"}`
		if r = DetectWith(func(path string) ([]byte, error) {
			if v, ok := files[path]; ok {
				return []byte(v), nil
			}
			return nil, errors.New("missing")
		}); r.NativeOwner() {
			t.Fatal("E5 crossed owners", r)
		}
	}
}

func TestMU300NativeOwnerDoesNotRequireOurReleaseMetadata(t *testing.T) {
	files := map[string]string{"/proc/device-tree/compatible": "sprd,ums9620\x00", "/opt/mu300/bin/mu300-at": "native client", "/opt/mu300/bin/mu300-sms": "native client"}
	read := func(path string) ([]byte, error) {
		if v, ok := files[path]; ok {
			return []byte(v), nil
		}
		return nil, errors.New("absent")
	}
	if r := DetectWith(read); !r.MU300 || !r.NativeOwner() {
		t.Fatal("legacy/native stack blocked without release JSON", r)
	}
	files["/etc/mu300/release.json"] = `{"profile":"different-fork","version":"anything","hash":"anything"}`
	if r := DetectWith(read); !r.MU300 {
		t.Fatal("fork/version metadata blocked native stack", r)
	}
	files["/etc/e5/device-profile"] = "t551m"
	if r := DetectWith(read); r.NativeOwner() {
		t.Fatal("E5 stole another owner's modem", r)
	}
}

func TestProMissingMarkerStillKeepsItsNativeOwner(t *testing.T) {
	for _, model := range []string{"u30pro", "f50pro"} {
		files := map[string]string{"/proc/device-tree/compatible": "sprd,ums9632\x00", "/etc/mu300/release.json": `{"profile":"` + model + `","version":"arbitrary"}`}
		read := func(path string) ([]byte, error) {
			if v, ok := files[path]; ok {
				return []byte(v), nil
			}
			return nil, errors.New("absent")
		}
		if r := DetectWith(read); !r.Pro || r.MU300 || r.Model != model {
			t.Fatal("lost product marker selected E5", model, r)
		}
		delete(files, "/etc/mu300/release.json")
		if model == "u30pro" {
			files["/proc/device-tree/model"] = "ZTE U30 Pro\x00"
		} else {
			files["/proc/device-tree/model"] = "MU3356\x00"
		}
		if r := DetectWith(read); !r.Pro || r.Model != model {
			t.Fatal("stock product evidence ignored", model, r)
		}
	}
}

func TestStaleProMarkerCannotOverrideAnE5OrMU300SoC(t *testing.T) {
	files := map[string]string{"/etc/mu300/model": "u30pro", "/proc/device-tree/compatible": "sprd,ums9620\x00", "/etc/mu300/release.json": `{"profile":"mu300"}`}
	read := func(path string) ([]byte, error) {
		if v, ok := files[path]; ok {
			return []byte(v), nil
		}
		return nil, errors.New("absent")
	}
	if r := DetectWith(read); r.Pro || !r.MU300 {
		t.Fatal("stale marker overrode physical family", r)
	}
	files["/etc/e5/device-profile"] = "t551m"
	if r := DetectWith(read); r.NativeOwner() {
		t.Fatal("E5's ModemManager owner was replaced", r)
	}
}

func TestUnknownProProductDoesNotFallBackToE5(t *testing.T) {
	files := map[string]string{"/proc/device-tree/compatible": "sprd,ums9632\x00", "/opt/mu300/bin/mu300-at": "client", "/opt/mu300/bin/mu300-sms": "client"}
	r := DetectWith(func(path string) ([]byte, error) {
		if v, ok := files[path]; ok {
			return []byte(v), nil
		}
		return nil, errors.New("absent")
	})
	if !r.Pro || !r.NativeOwner() || r.Model != "" || r.Backend() != "pro" {
		t.Fatal("unknown product guessed another owner", r)
	}
}
