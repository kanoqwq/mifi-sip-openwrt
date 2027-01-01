//go:build linux && (arm64 || amd64)

package media

import (
	"context"
	"encoding/json"
	"errors"
	"net"
	"os"
	"os/exec"
	"path/filepath"
	"testing"
	"time"
)

func bridgeFixture(t *testing.T) (*alsaBridge, string, string) {
	t.Helper()
	status, routes, state, events := nativeFixture(t)
	dir := filepath.Dir(state)
	writeFixtureJSON(t, state, map[string]string{
		"DSP VBC Profile Select": "33685509", "Audio Structure Profile Select": "33685509", "NXP Profile Select": "33685509", "VBC_VOLUME": "7",
		"VBC_DSP_VOICE_PCM_PLAY_MODE": "0", "VBC_DSP_VOICE_CAPTURE_TYPE": "2",
	})
	python, err := exec.LookPath("python3")
	if err != nil {
		t.Fatal(err)
	}
	play := filepath.Join(dir, "voice-play")
	playScript := `import os,sys,json,pathlib
if os.environ.get('E5_FIXTURE_PLAY_CHANGE_CALL')=='1':
 p=pathlib.Path(os.environ['E5_FIXTURE_STATUS']);s=json.loads(p.read_text());s['calls'][0]['id']='new-call';p.write_text(json.dumps(s))
print('E5-SIP-VOICE-PCM-READY',flush=True)
while sys.stdin.buffer.read(320):pass
`
	captureScript := `import os,sys,threading,pathlib
print('E5-SIP-VOICE-CAPTURE-PREPARED',flush=True)
if sys.stdin.buffer.read(1)!=bytes([1]):sys.exit(1)
pathlib.Path(os.environ['E5_FIXTURE_CAPTURE_STARTED']).write_text('started')
sys.stdout.buffer.write(bytes(320));sys.stdout.buffer.flush()
threading.Event().wait(60)
`
	t.Setenv("E5_FIXTURE_CAPTURE_STARTED", filepath.Join(dir, "capture-started"))
	for path, body := range map[string]string{play: playScript, filepath.Join(dir, "voice-capture"): captureScript} {
		if err := os.WriteFile(path, []byte("#!"+python+"\n"+body), 0755); err != nil {
			t.Fatal(err)
		}
	}
	a := &ALSA{ProfilePath: filepath.Join(dir, "profile.json"), BoardPath: filepath.Join(dir, "compatible"), ModelPath: filepath.Join(dir, "model"), PCMPath: filepath.Join(dir, "pcm"), NativeStatusPath: status, NativeRoutesPath: routes}
	a.nativeControlReapply = fixtureNativeControl
	a.captureCommand = func(ctx context.Context) (*exec.Cmd, error) {
		return exec.CommandContext(ctx, filepath.Join(dir, "voice-capture")), nil
	}
	a.playbackCommand = func(ctx context.Context) (*exec.Cmd, error) { return exec.CommandContext(ctx, play), nil }
	p := Profile{Version: 1, Validated: true, Evidence: "offline fixture, not hardware evidence", Compatible: "sprd,fixture", Model: "fixture", Playback: "FE_ST_VOICE_PCM_P", Capture: "FE_ST_VOICE_C", PlaybackRate: 16000, PlaybackPeriod: 640, CaptureRate: 8000, CapturePeriod: 960, Routes: []Route{{Name: "VBC_DSP_VOICE_PCM_PLAY_MODE", Value: "VOICE_PCM_PLAY_UPLINK_ONLY"}, {Name: "VBC_DSP_VOICE_CAPTURE_TYPE", Value: "VOICE_CAPTURE_DOWNLINK"}}}
	writeFixtureJSON(t, a.ProfilePath, p)
	for path, contents := range map[string]string{a.BoardPath: "sprd,fixture\x00", a.ModelPath: "fixture", a.PCMPath: "00-18: FE_ST_VOICE_PCM_P (*) :  : playback 1\n00-09: FE_ST_VOICE_C (*) :  : capture 1\n"} {
		if err := os.WriteFile(path, []byte(contents), 0600); err != nil {
			t.Fatal(err)
		}
	}
	rtp, err := NewBoundRTPSession(net.ParseIP("127.0.0.1"), net.ParseIP("127.0.0.1"), 0, 0)
	if err != nil {
		t.Fatal(err)
	}
	lock, err := os.CreateTemp(dir, "lock")
	if err != nil {
		rtp.Close()
		t.Fatal(err)
	}
	ctx, cancel := context.WithCancel(context.Background())
	b := &alsaBridge{RTPSession: rtp, owner: a, sim: 1, lock: lock, ctx: ctx, cancel: cancel, errors: make(chan error, 1), done: make(chan struct{}), ready: make(chan struct{}), savedPath: filepath.Join(dir, "journal.json")}
	t.Cleanup(b.Close)
	return b, state, events
}

func TestALSAStartupReappliesNativeProfilesAndCloseRestoresRoutes(t *testing.T) {
	b, state, events := bridgeFixture(t)
	reapply := b.owner.nativeControlReapply
	writes := 0
	b.owner.nativeControlReapply = func(ctx context.Context, card, name, value string) (string, error) {
		if writes < 4 {
			if _, err := os.Stat(os.Getenv("E5_FIXTURE_CAPTURE_STARTED")); !os.IsNotExist(err) {
				t.Error("recorder started before native DSP parameters were applied")
			}
		}
		writes++
		return reapply(ctx, card, name, value)
	}
	if err := b.Start(context.Background()); err != nil {
		t.Fatal(err)
	}
	got := nativeEvents(t, events)
	if len(got) != 6 || got[2]["name"] != "DSP VBC Profile Select" || got[5]["name"] != "VBC_VOLUME" {
		t.Fatal("native profiles were not replayed before recording", got)
	}
	// A second Start must leave the same stream and routes alone.
	if err := b.Start(context.Background()); err != nil {
		t.Fatal(err)
	}
	if len(nativeEvents(t, events)) != 6 {
		t.Fatal("duplicate Start changed routes")
	}
	closed := make(chan struct{})
	go func() { b.Close(); close(closed) }()
	select {
	case <-closed:
	case <-time.After(3 * time.Second):
		t.Fatal("PCM child or pipe was stranded")
	}
	var values map[string]string
	raw, err := os.ReadFile(state)
	if err != nil {
		t.Fatal(err)
	}
	if err = json.Unmarshal(raw, &values); err != nil {
		t.Fatal(err)
	}
	if values["VBC_DSP_VOICE_PCM_PLAY_MODE"] != "0" || values["VBC_DSP_VOICE_CAPTURE_TYPE"] != "2" {
		t.Fatal("original routes were not restored", values)
	}
	if _, err = os.Stat(b.savedPath); !os.IsNotExist(err) {
		t.Fatal("stale route journal", err)
	}
	got = nativeEvents(t, events)
	if len(got) != 12 || got[8]["name"] != "DSP VBC Profile Select" {
		t.Fatal("native call profiles were not replayed after closing secondary PCM", got)
	}
}

func TestALSAStartupOwnerChangeNeverAppliesProfilesToAnotherCall(t *testing.T) {
	b, _, events := bridgeFixture(t)
	t.Setenv("E5_FIXTURE_PLAY_CHANGE_CALL", "1")
	if err := b.Start(context.Background()); err == nil {
		t.Fatal("startup accepted a different native call")
	}
	b.Close()
	for _, row := range nativeEvents(t, events) {
		if row["name"] == "DSP VBC Profile Select" || row["name"] == "Audio Structure Profile Select" || row["name"] == "NXP Profile Select" || row["name"] == "VBC_VOLUME" {
			t.Fatal("new native call was overwritten", row)
		}
	}
}

func TestALSAProfileFailureNeverStartsRecorderOrReportsRetrySuccess(t *testing.T) {
	b, _, _ := bridgeFixture(t)
	b.owner.nativeControlReapply = func(context.Context, string, string, string) (string, error) {
		return "", errors.New("fixture DSP failure")
	}
	if err := b.Start(context.Background()); err == nil {
		t.Fatal("profile failure accepted")
	}
	if _, err := os.Stat(os.Getenv("E5_FIXTURE_CAPTURE_STARTED")); !os.IsNotExist(err) {
		t.Fatal("recorder opened despite failed DSP setup", err)
	}
	if err := b.Start(context.Background()); err == nil {
		t.Fatal("failed startup reported success on retry")
	}
	b.Close()
	if _, err := os.Stat(b.savedPath); !os.IsNotExist(err) {
		t.Fatal("failed startup left routes applied", err)
	}
}

func TestALSACaptureOpenFailureClosesInjectionAndRestoresRoutes(t *testing.T) {
	b, _, _ := bridgeFixture(t)
	if err := os.Remove(filepath.Join(filepath.Dir(b.owner.ProfilePath), "voice-capture")); err != nil {
		t.Fatal(err)
	}
	if err := b.Start(context.Background()); err == nil {
		t.Fatal("missing capture worker accepted")
	}
	b.Close()
	for _, c := range b.children {
		if c.ProcessState == nil {
			t.Fatal("child not reaped after capture startup failed")
		}
	}
	if _, err := os.Stat(b.savedPath); !os.IsNotExist(err) {
		t.Fatal("route recovery not complete", err)
	}
}

func TestALSACancelWhileRecorderHasNoFramesReapsBothChildren(t *testing.T) {
	b, _, _ := bridgeFixture(t)
	python, err := exec.LookPath("python3")
	if err != nil {
		t.Fatal(err)
	}
	// The recorder has opened but never returns PCM; caller cancellation must
	// stop startup and release both workers rather than wait for its timeout.
	script := "#!" + python + "\nimport pathlib,os,sys,threading\nprint('E5-SIP-VOICE-CAPTURE-PREPARED',flush=True)\nif sys.stdin.buffer.read(1)!=bytes([1]):sys.exit(1)\npathlib.Path(os.environ['E5_FIXTURE_CAPTURE_STARTED']).write_text('started')\nthreading.Event().wait(60)\n"
	if err := os.WriteFile(filepath.Join(filepath.Dir(b.owner.ProfilePath), "voice-capture"), []byte(script), 0755); err != nil {
		t.Fatal(err)
	}
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()
	result := make(chan error, 1)
	go func() { result <- b.Start(ctx) }()
	deadline := time.After(2 * time.Second)
	for {
		if _, err := os.Stat(os.Getenv("E5_FIXTURE_CAPTURE_STARTED")); err == nil {
			break
		}
		select {
		case <-deadline:
			t.Fatal("recorder never opened")
		case <-time.After(5 * time.Millisecond):
		}
	}
	cancel()
	select {
	case err := <-result:
		if err == nil {
			t.Fatal("cancelled startup succeeded")
		}
	case <-time.After(time.Second):
		t.Fatal("cancellation left startup blocked")
	}
	b.Close()
	for _, c := range b.children {
		if c.ProcessState == nil {
			t.Fatal("worker not reaped")
		}
	}
}

func TestALSAWidebandFallbackReappliesNativeProfilesBeforeNarrowStart(t *testing.T) {
	b, _, events := bridgeFixture(t)
	b.SetWideband(true)
	python, err := exec.LookPath("python3")
	if err != nil {
		t.Fatal(err)
	}
	b.owner.captureCommand = func(ctx context.Context) (*exec.Cmd, error) {
		return exec.CommandContext(ctx, python, "-c", `import os, sys, threading, pathlib
for attempt in range(2):
 print('E5-SIP-VOICE-CAPTURE-PREPARED', flush=True)
 if sys.stdin.buffer.read(1) != bytes([1]): sys.exit(1)
pathlib.Path(os.environ['E5_FIXTURE_CAPTURE_STARTED']).write_text('started')
print('8000', flush=True)
sys.stdout.buffer.write(bytes(640))
sys.stdout.buffer.flush()
threading.Event().wait(60)
`), nil
	}
	writes := 0
	b.owner.nativeControlReapply = func(ctx context.Context, card, name, value string) (string, error) {
		if _, err := os.Stat(os.Getenv("E5_FIXTURE_CAPTURE_STARTED")); writes < 8 && !os.IsNotExist(err) {
			t.Error("8 kHz worker started before native DSP parameters were replayed")
		}
		writes++
		return fixtureNativeControl(ctx, card, name, value)
	}
	if err := b.Start(context.Background()); err != nil {
		t.Fatal(err)
	}
	if b.CaptureRate() != 8000 || b.SampleRate() != 16000 || writes != 8 {
		t.Fatal("fallback changed the media stream or skipped the DSP replay", b.CaptureRate(), b.SampleRate(), writes, nativeEvents(t, events))
	}
}
