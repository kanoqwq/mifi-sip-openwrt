package mu300audio

import (
	"testing"
	"testing/fstest"
)

func TestReadyReusesWorkingAudioWithoutBundleVersionsHashesOrModuleOwnership(t *testing.T) {
	root := fstest.MapFS{
		"run/e5-sip/mu300-audio.json":    {Data: []byte(`{"boot_id":"current-boot","initialized":true,"manifest_sha256":"irrelevant-old-value","owned_modules":[]}`)},
		"proc/sys/kernel/random/boot_id": {Data: []byte("current-boot\n")},
		"proc/asound/pcm":                {Data: []byte("03-05: FE_ST_VOICE : playback 1 : capture 1\n03-53: FE_ST_VOICE_PCM_P : playback 1\n03-16: FE_ST_DUMP : capture 1\n")},
	}
	m := Manager{Root: root}
	if err := m.Ready(); err != nil {
		t.Fatal("working built-in audio requires no package metadata", err)
	}
	root["usr/lib/e5-sip/mu300-audio/BUILD.json"] = &fstest.MapFile{Data: []byte(`{"kernel_release":"other-release","load_order":["different-driver-name"]}`)}
	root["proc/sys/kernel/osrelease"] = &fstest.MapFile{Data: []byte("some-future-kernel")}
	if err := m.Ready(); err != nil {
		t.Fatal("metadata changes rejected working hardware", err)
	}
	root["proc/sys/kernel/random/boot_id"] = &fstest.MapFile{Data: []byte("new-boot")}
	if err := m.Ready(); err == nil || err.Error() != "mu300_audio_not_initialized" {
		t.Fatal("replayed stale initialization", err)
	}
}

func TestPCMCardUsesActualDirectionsAndCardRatherThanFixedNumbers(t *testing.T) {
	valid := "27-05: FE_ST_VOICE : playback 1 : capture 1\n27-53: FE_ST_VOICE_PCM_P : playback 1\n27-16: FE_ST_DUMP : capture 1\n"
	if card, err := PCMCard([]byte(valid)); err != nil || card != 27 {
		t.Fatal(card, err)
	}
	for _, text := range []string{
		"27-05: FE_ST_VOICE : playback 1\n27-53: FE_ST_VOICE_PCM_P : playback 1\n27-16: FE_ST_DUMP : capture 1\n",
		valid + "27-90: FE_ST_DUMP : capture 1\n",
		"27-05: FE_ST_VOICE : playback 1 : capture 1\n27-53: FE_ST_VOICE_PCM_P : playback 1\n28-16: FE_ST_DUMP : capture 1\n",
		"",
	} {
		if _, err := PCMCard([]byte(text)); err == nil {
			t.Fatal("accepted missing, ambiguous or mismatched live endpoints", text)
		}
	}
}
