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
	"strings"
	"testing"
)

type abiHost struct {
	*hostFixture
	abi KernelABI
	err error
}

func (h *abiHost) ABI() (KernelABI, error) { return h.abi, h.err }

func TestBuildMetadataAndMissingABIDocumentsNeverActAsAnAllowlist(t *testing.T) {
	for _, scenario := range []string{"compatible", "wrong-abi", "stale-root", "missing", "bad-format", "legacy-bundle"} {
		t.Run(scenario, func(t *testing.T) {
			m, h := runtimeFixture(t)
			raw, _ := os.ReadFile(filepath.Join(m.Dir, "BUILD.json"))
			var v ModuleManifest
			_ = json.Unmarshal(raw, &v)
			v.KernelABI = strings.Repeat("a", 64)
			h.id = "new-implementation"
			host := &abiHost{hostFixture: h, abi: KernelABI{Format: 1, KernelRelease: v.KernelRelease, KernelBuildID: h.id, SHA256: v.KernelABI}}
			switch scenario {
			case "wrong-abi":
				host.abi.SHA256 = strings.Repeat("b", 64)
			case "stale-root":
				host.abi.KernelBuildID = "waiting-to-reboot"
			case "missing":
				host.err = errors.New("missing")
			case "bad-format":
				host.abi.Format = 2
			case "legacy-bundle":
				v.KernelABI = ""
			}
			raw, _ = json.Marshal(v)
			_ = os.WriteFile(filepath.Join(m.Dir, "BUILD.json"), raw, 0600)
			m.Host = host
			if err := m.Prepare(context.Background()); err != nil || m.Ready() != nil {
				t.Fatal("build metadata rejected otherwise valid modules", scenario, err)
			}
		})
	}
}

func TestCompatibleBuildMetadataDoesNotLoseOwnedModules(t *testing.T) {
	m, h := runtimeFixture(t)
	raw, _ := os.ReadFile(filepath.Join(m.Dir, "BUILD.json"))
	var v ModuleManifest
	_ = json.Unmarshal(raw, &v)
	v.KernelABI = strings.Repeat("a", 64)
	raw, _ = json.Marshal(v)
	_ = os.WriteFile(filepath.Join(m.Dir, "BUILD.json"), raw, 0600)
	host := &abiHost{hostFixture: h, abi: KernelABI{Format: 1, KernelRelease: v.KernelRelease, KernelBuildID: h.id, SHA256: v.KernelABI}}
	m.Host = host
	if err := m.Prepare(context.Background()); err != nil {
		t.Fatal(err)
	}
	v.KernelBuildID = "another-compatible-build"
	raw, _ = json.Marshal(v)
	_ = os.WriteFile(filepath.Join(m.Dir, "BUILD.json"), raw, 0600)
	if err := m.Prepare(context.Background()); err != nil {
		t.Fatal("metadata lost module ownership", err)
	}
	if len(h.events) != 4 {
		t.Fatal("metadata reloaded/reset modules", h.events)
	}
}

func TestAddingABIReceiptKeepsExactLegacyModuleOwnership(t *testing.T) {
	m, h := runtimeFixture(t)
	if err := m.Prepare(context.Background()); err != nil {
		t.Fatal(err)
	}
	raw, _ := os.ReadFile(filepath.Join(m.Dir, "BUILD.json"))
	var v ModuleManifest
	_ = json.Unmarshal(raw, &v)
	v.KernelABI = strings.Repeat("a", 64)
	raw, _ = json.Marshal(v)
	_ = os.WriteFile(filepath.Join(m.Dir, "BUILD.json"), raw, 0600)
	if err := m.Prepare(context.Background()); err != nil {
		t.Fatal("adding interface receipt lost legacy ownership", err)
	}
	if err := m.Ready(); err != nil {
		t.Fatal(err)
	}
	if len(h.events) != 4 {
		t.Fatal("upgrade reloaded/reset an already owned DSP", h.events)
	}
}

func TestActualLegacyReceiptMigratesWithoutLoadingOrResetting(t *testing.T) {
	for _, withABI := range []bool{false, true} {
		m, h := runtimeFixture(t)
		raw, _ := os.ReadFile(filepath.Join(m.Dir, "BUILD.json"))
		var manifest ModuleManifest
		_ = json.Unmarshal(raw, &manifest)
		if withABI {
			manifest.KernelABI = strings.Repeat("a", 64)
			raw, _ = json.Marshal(manifest)
			_ = os.WriteFile(filepath.Join(m.Dir, "BUILD.json"), raw, 0600)
		}
		legacy := manifest
		if withABI {
			legacy.KernelBuildID = ""
		}
		encoded, _ := json.Marshal(legacy)
		sum := sha256.Sum256(encoded)
		for _, name := range manifest.LoadOrder {
			h.loaded[name] = true
		}
		if err := saveReceipt(m.State, AudioReceipt{BootID: h.boot, Manifest: hex.EncodeToString(sum[:]), Owned: manifest.LoadOrder, Ready: true}); err != nil {
			t.Fatal(err)
		}
		if err := m.Prepare(context.Background()); err != nil || m.Ready() != nil {
			t.Fatal("legacy receipt failed migration", withABI, err)
		}
		if len(h.events) != 0 {
			t.Fatal("legacy migration touched healthy drivers", h.events)
		}
	}
}

func TestRealModuleValidationFailureIsRetainedAndNeverBecomesAReadyDSP(t *testing.T) {
	m, h := runtimeFixture(t)
	h.moduleErr = errors.New("pro_audio_module_kernel_mismatch")
	if err := m.Prepare(context.Background()); err == nil {
		t.Fatal("module rejection ignored")
	}
	if len(h.events) != 0 {
		t.Fatal("a module was loaded before all checks completed", h.events)
	}
	if err := m.Ready(); err == nil || err.Error() != "pro_audio_module_kernel_mismatch" {
		t.Fatal("actual error lost", err)
	}
	h.boot = "another-boot"
	if err := m.Ready(); err == nil || err.Error() != "pro_audio_not_initialized" {
		t.Fatal("old boot error leaked into new boot", err)
	}
}
