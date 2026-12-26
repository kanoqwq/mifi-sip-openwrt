package media

import (
	"context"
	"encoding/json"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

func TestProEarlyMediaStartsWithoutFabricatingCaptureFrames(t *testing.T) {
	for _, failStart := range []bool{false, true} {
		t.Run(map[bool]string{false: "waiting", true: "failed-start"}[failStart], func(t *testing.T) {
			b, _, _ := proBridgeFixture(t)
			writeFixtureJSON(t, b.owner.NativeStatusPath, map[string]any{"observer_ready": true, "calls": []map[string]any{{"id": "early", "state": "dialing", "direction": "outgoing", "card": 1}}})
			b.SetEarlyMedia(true)
			path := filepath.Join(filepath.Dir(b.savedPath), "voice-capture")
			body := "import sys,threading\nprint('E5-SIP-VOICE-CAPTURE-PREPARED',flush=True)\nassert sys.stdin.buffer.read(1)==bytes([2])\n"
			if failStart {
				body += "sys.exit(1)\n"
			} else {
				body += "print('E5-SIP-VOICE-CAPTURE-STARTED',flush=True)\nthreading.Event().wait(60)\n"
			}
			python, _ := exec.LookPath("python3")
			if err := os.WriteFile(path, []byte("#!"+python+"\n"+body), 0755); err != nil {
				t.Fatal(err)
			}
			err := b.Start(context.Background())
			if failStart {
				if err == nil {
					t.Fatal("failed START accepted")
				}
				return
			}
			if err != nil {
				t.Fatal(err)
			}
			select {
			case <-b.ready:
				t.Fatal("absence of PCM was presented as audio data")
			default:
			}
			select {
			case err := <-b.Errors():
				t.Fatal("waiting for network media failed", err)
			case <-time.After(50 * time.Millisecond):
			}
			b.SetEarlyMedia(false)
			b.Close()
		})
	}
}

func proBridgeFixture(t *testing.T) (*alsaBridge, string, string) {
	t.Helper()
	b, state, events := bridgeFixture(t)
	a := b.owner
	a.Pro = true
	a.AllowUnvalidated = true
	a.ProReady = func() error { return nil }
	profile, err := os.ReadFile("../../openwrt/root/usr/share/e5-sip/media/u30pro.json")
	if err != nil {
		t.Fatal(err)
	}
	if err = os.WriteFile(a.ProfilePath, profile, 0600); err != nil {
		t.Fatal(err)
	}
	os.WriteFile(a.ModelPath, []byte("u30pro"), 0600)
	os.WriteFile(a.BoardPath, []byte("sprd,ums9632\x00"), 0600)
	writeFixtureJSON(t, a.NativeStatusPath, map[string]any{"observer_ready": true, "calls": []map[string]any{{"id": "pro-fixture-call", "state": "active", "card": 1}}})
	var values map[string]string
	raw, _ := os.ReadFile(state)
	json.Unmarshal(raw, &values)
	names := []string{"VBC_DA0_CODEC VOICE_DA0_CODEC", "VOICE VOICE_AD0_AD1_CODEC", "DSP_VOICE_PLAY VOICE_PLAY", "DSP_VOICE_CAP VOICE_CAP"}
	for _, name := range names {
		values[name] = "off"
	}
	writeFixtureJSON(t, state, values)
	amixer := filepath.Join(filepath.Dir(state), "amixer")
	script, _ := os.ReadFile(amixer)
	old := "'S_VOICE_PCM_P SWITCH','S_VOICE_CAP_C SWITCH'"
	expanded := old
	for _, name := range names {
		expanded += ",'" + name + "'"
	}
	os.WriteFile(amixer, []byte(strings.ReplaceAll(string(script), old, expanded)), 0755)
	mainPath := filepath.Join(filepath.Dir(state), "main-started")
	a.mainCommand = func(ctx context.Context) (*exec.Cmd, error) {
		return exec.CommandContext(ctx, "python3", "-c", "import pathlib,sys,signal;pathlib.Path(sys.argv[1]).write_text('started');signal.signal(signal.SIGTERM,lambda *_:sys.exit(0));print('E5-SIP-PRO-MAIN-VOICE-READY',flush=True);sys.stdin.buffer.read()", mainPath), nil
	}
	original := a.playbackCommand
	a.playbackCommand = func(ctx context.Context) (*exec.Cmd, error) {
		if _, e := os.Stat(mainPath); e != nil {
			t.Error("injection opened before main voice")
		}
		return original(ctx)
	}
	a.nativeControlReapply = func(context.Context, string, string, string) (string, error) {
		t.Error("Pro replayed an E5 calibration word")
		return "", nil
	}
	return b, state, events
}

func TestProMediaStartsMainPathAndRestoresItWithoutE5ProfileReplay(t *testing.T) {
	b, state, events := proBridgeFixture(t)
	if err := b.Start(context.Background()); err != nil {
		t.Fatal(err)
	}
	b.Close()
	raw, _ := os.ReadFile(state)
	var values map[string]string
	json.Unmarshal(raw, &values)
	for _, name := range []string{"VBC_DA0_CODEC VOICE_DA0_CODEC", "VOICE VOICE_AD0_AD1_CODEC", "DSP_VOICE_PLAY VOICE_PLAY", "DSP_VOICE_CAP VOICE_CAP"} {
		if values[name] != "off" {
			t.Fatal("Pro route leaked after close", name, values)
		}
	}
	if len(nativeEvents(t, events)) != 12 {
		t.Fatal("selectors/routes were not restored", nativeEvents(t, events))
	}
}

func TestProProfileNeedsExplicitTrialAndCannotCrossIntoE5(t *testing.T) {
	b, _, _ := bridgeFixture(t)
	a := b.owner
	raw, _ := os.ReadFile("../../openwrt/root/usr/share/e5-sip/media/u30pro.json")
	// The shipped U30 Pro default is now accepted, but a custom/unvalidated
	// profile must still require the explicit trial flag.
	var profile map[string]any
	_ = json.Unmarshal(raw, &profile)
	profile["validated"] = false
	raw, _ = json.Marshal(profile)
	os.WriteFile(a.ProfilePath, raw, 0600)
	os.WriteFile(a.ModelPath, []byte("u30pro"), 0600)
	os.WriteFile(a.BoardPath, []byte("sprd,ums9632\x00"), 0600)
	a.Pro = true
	if _, err := a.profile(); err == nil {
		t.Fatal("unvalidated profile enabled without a trial")
	}
	a.AllowUnvalidated = true
	if _, err := a.profile(); err != nil {
		t.Fatal(err)
	}
	a.Pro = false
	if _, err := a.profile(); err == nil {
		t.Fatal("Pro profile used E5 native audio backend")
	}
}
