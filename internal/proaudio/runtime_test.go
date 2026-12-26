//go:build linux || proaudio_offline

package proaudio

import (
	"context"
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"errors"
	"os"
	"path/filepath"
	"reflect"
	"strings"
	"testing"
)

type hostFixture struct {
	loaded    map[string]bool
	events    []string
	boot, id  string
	attachErr error
	moduleErr error
}

func (h *hostFixture) Kernel() (string, string, error)     { return "fixture-kernel", h.id, nil }
func (h *hostFixture) ValidateModule(string, string) error { return h.moduleErr }
func (h *hostFixture) BootID() (string, error)             { return h.boot, nil }
func (h *hostFixture) Loaded() (map[string]bool, error) {
	m := map[string]bool{}
	for k, v := range h.loaded {
		m[k] = v
	}
	return m, nil
}
func (h *hostFixture) Load(_ context.Context, path string) error {
	n := strings.TrimSuffix(filepath.Base(path), ".ko")
	h.events = append(h.events, n)
	h.loaded[n] = true
	return nil
}
func (h *hostFixture) Attach(context.Context) error {
	h.events = append(h.events, "attach")
	return h.attachErr
}
func (h *hostFixture) PCMTable() ([]byte, error) {
	return []byte("FE_ST_VOICE (*)\nFE_ST_VOICE_C (*)\nFE_ST_VOICE_PCM_P (*)"), nil
}

func runtimeFixture(t *testing.T) (Manager, *hostFixture) {
	t.Helper()
	dir := t.TempDir()
	if err := os.Mkdir(filepath.Join(dir, "modules"), 0700); err != nil {
		t.Fatal(err)
	}
	h := &hostFixture{loaded: map[string]bool{}, boot: "boot-1", id: "build-1"}
	v := ModuleManifest{Format: 1, KernelRelease: "fixture-kernel", KernelBuildID: h.id, LoadOrder: []string{"pro_audio_pm", "pro_audio_base", "pro_audio_stack"}, Modules: map[string]Module{}}
	for i, name := range v.LoadOrder {
		raw := []byte("offline fixture module " + name)
		sum := sha256.Sum256(raw)
		row := Module{File: "modules/" + name + ".ko", SHA256: hex.EncodeToString(sum[:])}
		if i > 0 {
			row.Depends = []string{v.LoadOrder[i-1]}
		}
		v.Modules[name] = row
		if err := os.WriteFile(filepath.Join(dir, row.File), raw, 0600); err != nil {
			t.Fatal(err)
		}
	}
	raw, _ := json.Marshal(v)
	if err := os.WriteFile(filepath.Join(dir, "BUILD.json"), raw, 0600); err != nil {
		t.Fatal(err)
	}
	return Manager{Dir: dir, State: filepath.Join(dir, "run/ready.json"), Lock: filepath.Join(dir, "run/lock"), Host: h}, h
}

func TestRuntimeAdoptsDSPBeforeRegisteringFullStackAndReusesOwnedModules(t *testing.T) {
	m, h := runtimeFixture(t)
	if err := m.Prepare(context.Background()); err != nil {
		t.Fatal(err)
	}
	if !reflect.DeepEqual(h.events, []string{"pro_audio_pm", "pro_audio_base", "attach", "pro_audio_stack"}) {
		t.Fatal("normal initialization reset/reordered DSP", h.events)
	}
	if err := m.Ready(); err != nil {
		t.Fatal(err)
	}
	if err := m.Prepare(context.Background()); err != nil {
		t.Fatal(err)
	}
	if len(h.events) != 4 {
		t.Fatal("healthy restart reloaded/reset audio", h.events)
	}
	h.boot = "boot-2"
	if m.Ready() == nil {
		t.Fatal("stale receipt accepted after reboot")
	}
}
func TestRuntimeChecksEveryInputAndKernelIdentityBeforeLoading(t *testing.T) {
	for _, fault := range []string{"kernel", "changed module", "symlink", "foreign owner"} {
		t.Run(fault, func(t *testing.T) {
			m, h := runtimeFixture(t)
			switch fault {
			case "kernel":
				h.moduleErr = errors.New("pro_audio_module_kernel_mismatch")
			case "changed module":
				os.WriteFile(filepath.Join(m.Dir, "modules/pro_audio_stack.ko"), []byte("changed"), 0600)
			case "symlink":
				p := filepath.Join(m.Dir, "modules/pro_audio_stack.ko")
				os.Remove(p)
				os.Symlink("pro_audio_base.ko", p)
			case "foreign owner":
				h.loaded["pro_audio_base"] = true
			}
			if m.Prepare(context.Background()) == nil || len(h.events) != 0 {
				t.Fatal("invalid inputs touched hardware", h.events)
			}
		})
	}
}
func TestRuntimeFailedHandshakeStaysUnavailableAndExplicitRestartResumes(t *testing.T) {
	m, h := runtimeFixture(t)
	h.attachErr = errors.New("no native reply")
	if m.Prepare(context.Background()) == nil || m.Ready() == nil {
		t.Fatal("failed MISC handshake became ready")
	}
	if err := m.Ready(); err == nil || err.Error() != "no native reply" {
		t.Fatal("initialization failure was covered with not_initialized", err)
	}
	if h.loaded["pro_audio_stack"] {
		t.Fatal("full card registered before DSP replied")
	}
	h.attachErr = nil
	if err := m.Prepare(context.Background()); err != nil {
		t.Fatal(err)
	}
	if _, err := os.Stat(m.State + ".error"); !os.IsNotExist(err) {
		t.Fatal("successful initialization left a stale failure", err)
	}
	if !reflect.DeepEqual(h.events, []string{"pro_audio_pm", "pro_audio_base", "attach", "attach", "pro_audio_stack"}) {
		t.Fatal("restart repeated module loads or added reset fallback", h.events)
	}
}
func TestKernelNotesRejectMalformedOrMissingBuildID(t *testing.T) {
	for _, raw := range [][]byte{nil, []byte("not an ELF note"), make([]byte, 12)} {
		if _, err := parseBuildID(raw); err == nil {
			t.Fatal("invalid notes accepted")
		}
	}
}
