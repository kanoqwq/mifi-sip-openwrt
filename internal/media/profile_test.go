package media

import (
	"context"
	"encoding/json"
	"os"
	"path/filepath"
	"testing"
)

func TestProfileCannotCrossModelsWithSameSoCCompatible(t *testing.T) {
	dir := t.TempDir()
	a := &ALSA{ProfilePath: filepath.Join(dir, "profile.json"), BoardPath: filepath.Join(dir, "compatible"), ModelPath: filepath.Join(dir, "model")}
	os.WriteFile(a.BoardPath, []byte("sprd,ums9230\x00"), 0600)
	os.WriteFile(a.ModelPath, []byte("yuanhang41s\n"), 0600)
	p := Profile{Version: 1, Validated: true, Evidence: "fixture-only", Compatible: "sprd,ums9230", Model: "yuanhang41s", Playback: "FE_ST_VOICE_PCM_P", Capture: "FE_ST_VOICE_C", PlaybackRate: 16000, CaptureRate: 8000, PlaybackPeriod: 640, CapturePeriod: 960, Routes: []Route{{Name: "VBC_DSP_VOICE_PCM_PLAY_MODE", Value: "VOICE_PCM_PLAY_UPLINK_ONLY"}, {Name: "VBC_DSP_VOICE_CAPTURE_TYPE", Value: "VOICE_CAPTURE_DOWNLINK"}}}
	save := func() {
		raw, _ := json.Marshal(p)
		if err := os.WriteFile(a.ProfilePath, raw, 0600); err != nil {
			t.Fatal(err)
		}
	}
	save()
	if _, err := a.profile(); err != nil {
		t.Fatal(err)
	}
	os.WriteFile(a.ModelPath, []byte("changxing60"), 0600)
	if _, err := a.profile(); err == nil {
		t.Fatal("same SoC bypassed model binding")
	}
	os.WriteFile(a.ModelPath, []byte("yuanhang41s"), 0600)
	p.Validated = false
	p.Evidence = ""
	save()
	if _, err := a.profile(); err != nil {
		t.Fatal("acceptance metadata blocked a compatible profile", err)
	}
	p.Version = 2
	save()
	if _, err := a.profile(); err == nil || err.Error() != "invalid_media_profile" {
		t.Fatal("unsupported profile version accepted", err)
	}
	p.Version = 1
	p.Routes[0].Value = "VOICE_PCM_PLAY_UPLINK_MIX"
	save()
	if _, err := a.profile(); err == nil {
		t.Fatal("nonisolated physical microphone accepted")
	}
}

func TestE5NativeVoiceFallback(t *testing.T) {
	dir := t.TempDir()
	a := &ALSA{
		ProfilePath: filepath.Join(dir, "media.json"), ModelPath: filepath.Join(dir, "model"),
		BoardPath: filepath.Join(dir, "compatible"), PCMPath: filepath.Join(dir, "pcm"),
		E5VoiceTemplate: "../../openwrt/root/usr/share/e5-sip/media/t551m.json",
	}
	write := func(name, contents string) {
		t.Helper()
		if err := os.WriteFile(name, []byte(contents), 0755); err != nil {
			t.Fatal(err)
		}
	}
	write(a.ModelPath, "lym10k\n")
	write(a.BoardPath, "sprd,ums9621\x00")
	write(filepath.Join(dir, "amixer"), "#!/bin/sh\nexit 0\n")
	t.Setenv("PATH", dir)
	write(a.PCMPath, "00-05: FE_ST_VOICE : playback 1 : capture 1\n")
	if err := a.Ready(); err == nil || err.Error() != "voice_pcm_endpoints_missing" {
		t.Fatalf("hostless PCM alone enabled SIP audio: %v", err)
	}
	const playback = "00-06: FE_ST_VOICE_PCM_P : playback 1\n"
	write(a.PCMPath, playback+"01-07: FE_ST_VOICE_C : capture 1\n")
	if err := a.Ready(); err == nil || err.Error() != "voice_pcm_card_mismatch" {
		t.Fatalf("unrelated sound cards enabled SIP audio: %v", err)
	}
	write(a.PCMPath, playback+"00-07: FE_ST_VOICE_C : capture 1\n")
	if err := a.Ready(); err != nil {
		t.Fatal(err)
	}
	profile, err := a.profile()
	if err != nil || profile.Model != "lym10k" || profile.Validated || len(profile.Routes) != 7 {
		t.Fatalf("incorrect shared profile: %+v, %v", profile, err)
	}
	if _, err := os.Stat(a.ProfilePath); !os.IsNotExist(err) {
		t.Fatalf("fallback created a user profile: %v", err)
	}
	for _, model := range []string{"yuanhang41s", "changxing60", "another-e5-device"} {
		write(a.ModelPath, model)
		write(a.BoardPath, "sprd,other-variant\x00")
		if err := a.Ready(); err != nil {
			t.Fatalf("%s could not use its native voice bridge: %v", model, err)
		}
	}
	if err := os.Remove(a.ModelPath); err != nil {
		t.Fatal(err)
	}
	if err := os.Remove(a.BoardPath); err != nil {
		t.Fatal(err)
	}
	if err := a.Ready(); err != nil {
		t.Fatalf("missing firmware identity blocked the native bridge: %v", err)
	}
	a.E5VoiceTemplate = ""
	if err := a.Ready(); err == nil || err.Error() != "media_profile_not_ready" {
		t.Fatalf("missing native bridge enabled fallback: %v", err)
	}
	a.E5VoiceTemplate = "../../openwrt/root/usr/share/e5-sip/media/t551m.json"
	write(a.ProfilePath, "invalid user profile")
	if err := a.Ready(); err == nil || err.Error() != "invalid_media_profile" {
		t.Fatalf("explicit profile was silently replaced: %v", err)
	}
}

func TestRouteFailureAfterHardwareWriteRestoresOriginal(t *testing.T) {
	dir := t.TempDir()
	state := filepath.Join(dir, "state")
	journal := filepath.Join(dir, "routes.json")
	body := `#!/bin/sh
if [ "$3" = cset ]; then
  if [ "$5" = VOICE_PCM_PLAY_UPLINK_ONLY ]; then
    # Fail after the hardware changed, before amixer returns a readback.
    # Recovery must already know this route's expected numeric value.
    grep -q '"Applied":"3"' "$E5_TEST_MIXER_JOURNAL" || exit 2
    printf '3' > "$E5_TEST_MIXER_STATE"
    exit 1
  fi
  printf '%s' "$5" > "$E5_TEST_MIXER_STATE"
fi
printf '  ; type=ENUMERATED,access=rw------,values=1,items=4\n'
printf "  ; Item #0 'OTHER'\n  ; Item #1 'VOICE_PCM_PLAY_UPLINK_MIX'\n  ; Item #2 'RESERVED'\n  ; Item #3 'VOICE_PCM_PLAY_UPLINK_ONLY'\n"
printf ': values='; cat "$E5_TEST_MIXER_STATE"; printf '\n'
`
	if err := os.WriteFile(filepath.Join(dir, "amixer"), []byte(body), 0755); err != nil {
		t.Fatal(err)
	}
	t.Setenv("PATH", dir+":"+os.Getenv("PATH"))
	t.Setenv("E5_TEST_MIXER_STATE", state)
	t.Setenv("E5_TEST_MIXER_JOURNAL", journal)
	if err := os.WriteFile(state, []byte("1"), 0600); err != nil {
		t.Fatal(err)
	}
	err := applyRoutes(context.Background(), "0", []Route{{Name: "VBC_DSP_VOICE_PCM_PLAY_MODE", Value: "VOICE_PCM_PLAY_UPLINK_ONLY"}}, journal, nil)
	if err == nil {
		t.Fatal("failed mixer operation was accepted")
	}
	got, _ := os.ReadFile(state)
	if string(got) != "1" {
		t.Fatal("changed hardware was not restored", string(got), err)
	}
	if _, err := os.Stat(journal); !os.IsNotExist(err) {
		t.Fatal("successful recovery retained a stale journal", err)
	}
}

func TestRouteRejectsMissingEnumBeforeWriting(t *testing.T) {
	dir := t.TempDir()
	marker := filepath.Join(dir, "unexpected-write")
	body := "#!/bin/sh\nif [ \"$3\" = cset ]; then touch \"$E5_TEST_MIXER_WRITE\"; fi\nprintf '  ; type=ENUMERATED,values=1,items=1\\n  ; Item #0 '\"'\"'OTHER'\"'\"'\\n: values=0\\n'\n"
	if err := os.WriteFile(filepath.Join(dir, "amixer"), []byte(body), 0755); err != nil {
		t.Fatal(err)
	}
	t.Setenv("PATH", dir+":"+os.Getenv("PATH"))
	t.Setenv("E5_TEST_MIXER_WRITE", marker)
	_, err := prepareRoute(context.Background(), "0", Route{Name: "fixture", Value: "VOICE_PCM_PLAY_UPLINK_ONLY"})
	if err == nil {
		t.Fatal("unknown enum accepted")
	}
	if _, err := os.Stat(marker); !os.IsNotExist(err) {
		t.Fatal("metadata check wrote hardware")
	}
}

func TestMixedCaptureRequiresEchoProtectionAndNativeGainMute(t *testing.T) {
	dir := t.TempDir()
	a := &ALSA{ProfilePath: filepath.Join(dir, "profile.json"), BoardPath: filepath.Join(dir, "board"), ModelPath: filepath.Join(dir, "model")}
	os.WriteFile(a.BoardPath, []byte("sprd,fixture\x00"), 0600)
	os.WriteFile(a.ModelPath, []byte("fixture"), 0600)
	p := Profile{Version: 1, Validated: true, Evidence: "offline fixture", Compatible: "sprd,fixture", Model: "fixture", Playback: "FE_ST_VOICE_PCM_P", Capture: "FE_ST_VOICE_C", PlaybackRate: 16000, PlaybackPeriod: 640, CaptureRate: 8000, CapturePeriod: 960, Routes: []Route{{Name: "VBC_DSP_VOICE_PCM_PLAY_MODE", Value: "VOICE_PCM_PLAY_UPLINK_ONLY"}, {Name: "VBC_DSP_VOICE_CAPTURE_TYPE", Value: "VOICE_CAPTURE_UPLINK_DOWNLINK"}}}
	check := func(wantError bool) {
		t.Helper()
		raw, _ := json.Marshal(p)
		os.WriteFile(a.ProfilePath, raw, 0600)
		_, err := a.profile()
		if (err != nil) != wantError {
			t.Fatal("incorrect mixed capture protection", err, p)
		}
	}
	check(true)
	p.EchoCancellation = true
	check(true)
	p.Routes = append(p.Routes, Route{Name: "VBC ADC2 DG Set", Value: "0,0"})
	check(false)
	p.Routes[2].Value = "24,24"
	check(true)
	p.Routes[2] = Route{Name: "Mic Function", Value: "off"}
	check(true)
}

func TestGainMuteRecoveryPreservesNativeOwnerAndExplicitMute(t *testing.T) {
	for _, test := range []struct {
		name, id      string
		active, muted bool
		card          int
		want          string
	}{
		{"same call", "call-71", true, false, 1, "24,24"},
		{"explicit mute", "call-71", true, true, 1, "0,0"},
		{"another call", "call-72", true, false, 1, "0,0"},
		{"another SIM", "call-71", true, false, 0, "0,0"},
		{"native idle", "call-71", false, false, 1, "0,0"},
	} {
		t.Run(test.name, func(t *testing.T) {
			dir := t.TempDir()
			state := filepath.Join(dir, "state")
			status := filepath.Join(dir, "status.json")
			journal := filepath.Join(dir, "journal.json")
			script := "#!/bin/sh\nif [ \"$3\" = cset ]; then printf '%s' \"$5\" > \"$E5_TEST_MIXER_STATE\"; fi\nprintf ': values='; cat \"$E5_TEST_MIXER_STATE\"; printf '\\n'\n"
			os.WriteFile(filepath.Join(dir, "amixer"), []byte(script), 0755)
			os.WriteFile(state, []byte("0,0"), 0600)
			t.Setenv("PATH", dir+":"+os.Getenv("PATH"))
			t.Setenv("E5_TEST_MIXER_STATE", state)
			writeFixtureJSON(t, status, map[string]any{"active": test.active, "muted": test.muted, "card": test.card, "calls": []map[string]any{{"id": test.id, "state": "active", "card": test.card}}})
			if err := writeSaved(journal, []routeSaved{{Name: "VBC ADC2 DG Set", Card: "0", Before: "24,24", Applied: "0,0", NativeStatusPath: status, NativeCallID: "call-71", NativeSIM: 1}}); err != nil {
				t.Fatal(err)
			}
			if err := restoreRoutes(journal); err != nil {
				t.Fatal(err)
			}
			raw, _ := os.ReadFile(state)
			if string(raw) != test.want {
				t.Fatal("native owner intent overwritten", string(raw), test.want)
			}
		})
	}
}
func TestRouteRestoreDoesNotOverwriteAnotherOwnersChanges(t *testing.T) {
	dir := t.TempDir()
	state := filepath.Join(dir, "state")
	script := filepath.Join(dir, "amixer")
	body := `#!/bin/sh
if [ "$3" = cset ]; then printf '%s' "$5" > "$E5_TEST_MIXER_STATE"; fi
printf ': values='; cat "$E5_TEST_MIXER_STATE"; printf '\n'
`
	if err := os.WriteFile(script, []byte(body), 0755); err != nil {
		t.Fatal(err)
	}
	t.Setenv("PATH", dir+":"+os.Getenv("PATH"))
	t.Setenv("E5_TEST_MIXER_STATE", state)
	for _, test := range []struct {
		current, applied, want string
		fail                   bool
	}{{"2", "2", "1", false}, {"3", "2", "3", false}, {"2", "", "2", true}} {
		os.WriteFile(state, []byte(test.current), 0600)
		journal := filepath.Join(dir, "routes.json")
		if err := writeSaved(journal, []routeSaved{{Name: "fixture", Card: "0", Before: "1", Applied: test.applied}}); err != nil {
			t.Fatal(err)
		}
		err := restoreRoutes(journal)
		if (err != nil) != test.fail {
			t.Fatal(err, test)
		}
		got, _ := os.ReadFile(state)
		if string(got) != test.want {
			t.Fatal("route restore overwrote another owner", string(got), test)
		}
	}
}

func TestStockCaptureRoutesAreExplicitAndRecoverable(t *testing.T) {
	_, _, state, events := nativeFixture(t)
	writeFixtureJSON(t, state, map[string]string{"VBC_MUX_ADC3": "0", "VBC ADC3 DG Set": "0,0", "VBC_MUX_ST": "0", "S_VOICE_CAP_C SWITCH": "off"})
	// Deliberately put the DAPM switch first, as a hand-edited profile may do.
	routes := []Route{{"S_VOICE_CAP_C SWITCH", "1"}, {"VBC_MUX_ADC3", "ADC_IN_DAC1"}, {"VBC ADC3 DG Set", "24,24"}, {"VBC_MUX_ST", "ST_IN_ADC2"}}
	journal := filepath.Join(filepath.Dir(state), "stock-routes.json")
	if err := applyRoutes(context.Background(), "0", routes, journal, nil); err != nil {
		t.Fatal(err)
	}
	var got map[string]string
	raw, _ := os.ReadFile(state)
	json.Unmarshal(raw, &got)
	if got["VBC_MUX_ADC3"] != "5" || got["VBC ADC3 DG Set"] != "24,24" || got["VBC_MUX_ST"] != "4" {
		t.Fatal("stock routes not applied", got)
	}
	writes := nativeEvents(t, events)
	if len(writes) != 4 || writes[3]["name"] != "S_VOICE_CAP_C SWITCH" || routes[0].Name != "S_VOICE_CAP_C SWITCH" {
		t.Fatal("DAPM started before stock selectors, or caller profile mutated", writes, routes)
	}
	if err := restoreRoutes(journal); err != nil {
		t.Fatal(err)
	}
	raw, _ = os.ReadFile(state)
	json.Unmarshal(raw, &got)
	if got["VBC_MUX_ADC3"] != "0" || got["VBC ADC3 DG Set"] != "0,0" || got["VBC_MUX_ST"] != "0" || got["S_VOICE_CAP_C SWITCH"] != "off" {
		t.Fatal("stock routes not restored", got)
	}
}

func TestProfileRejectsIncompleteStockRoutesAndTrailingJSON(t *testing.T) {
	b, _, _ := bridgeFixture(t)
	a := b.owner
	p, err := a.profile()
	if err != nil {
		t.Fatal(err)
	}
	p.Routes = append(p.Routes, Route{"VBC_MUX_ADC3", "ADC_IN_DAC1"})
	writeFixtureJSON(t, a.ProfilePath, p)
	if _, err := a.profile(); err == nil {
		t.Fatal("partial stock routing accepted")
	}
	p.Routes = append(p.Routes, Route{"VBC ADC3 DG Set", "24,24"}, Route{"VBC_MUX_ST", "ST_IN_ADC2"})
	writeFixtureJSON(t, a.ProfilePath, p)
	if _, err := a.profile(); err != nil {
		t.Fatal(err)
	}
	p.Routes[len(p.Routes)-2].Value = "127,127"
	writeFixtureJSON(t, a.ProfilePath, p)
	if _, err := a.profile(); err == nil {
		t.Fatal("unreferenced maximum gain accepted")
	}
	p.Routes[len(p.Routes)-2].Value = "24,24"
	for _, suffix := range []string{"{}", "garbage"} {
		raw, _ := json.Marshal(p)
		os.WriteFile(a.ProfilePath, append(raw, []byte(suffix)...), 0600)
		if _, err := a.profile(); err == nil {
			t.Fatal("trailing profile content accepted", suffix)
		}
	}
}

func TestShippedT551MProfileNeedsNoTrialAndRemainsBoardScoped(t *testing.T) {
	dir := t.TempDir()
	a := &ALSA{ProfilePath: "../../openwrt/root/usr/share/e5-sip/media/t551m.json", BoardPath: filepath.Join(dir, "compatible"), ModelPath: filepath.Join(dir, "model")}
	for _, test := range []struct {
		model, board string
		valid        bool
	}{
		{"t551m", "sprd,ums512-base\x00sprd,ums9621\x00", true},
		{"yuanhang41s", "sprd,ums9621\x00", false},
		{"t551m", "sprd,ums9632\x00", false},
	} {
		if err := os.WriteFile(a.ModelPath, []byte(test.model), 0600); err != nil {
			t.Fatal(err)
		}
		if err := os.WriteFile(a.BoardPath, []byte(test.board), 0600); err != nil {
			t.Fatal(err)
		}
		p, err := a.profile()
		if (err == nil) != test.valid {
			t.Fatalf("model=%s: %v", test.model, err)
		}
		if test.valid && (p.EchoCancellation || len(p.Routes) != 7 || !p.Validated) {
			t.Fatal("shipped routes differ from tested media path")
		}
	}
}

func TestRestoreReadbackMismatchRetainsRecoveryJournal(t *testing.T) {
	dir := t.TempDir()
	// Simulate a driver accepting the write syscall but not the requested value.
	body := "#!/bin/sh\nprintf ': values=2\\n'\n"
	os.WriteFile(filepath.Join(dir, "amixer"), []byte(body), 0755)
	t.Setenv("PATH", dir+":"+os.Getenv("PATH"))
	journal := filepath.Join(dir, "journal.json")
	if err := writeSaved(journal, []routeSaved{{Name: "fixture", Card: "0", Before: "1", Applied: "2"}}); err != nil {
		t.Fatal(err)
	}
	if err := restoreRoutes(journal); err == nil {
		t.Fatal("driver readback mismatch reported success")
	}
	if _, err := os.Stat(journal); err != nil {
		t.Fatal("failed recovery lost its journal", err)
	}
}
