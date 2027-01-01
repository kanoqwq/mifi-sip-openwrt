//go:build linux || proaudio_offline

package proaudio

import (
	"context"
	"crypto/sha256"
	"encoding/binary"
	"encoding/hex"
	"encoding/json"
	"errors"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"strings"
	"time"
)

type Module struct {
	File    string   `json:"file"`
	SHA256  string   `json:"sha256"`
	Depends []string `json:"depends"`
}
type ModuleManifest struct {
	Format        int               `json:"format"`
	KernelRelease string            `json:"kernel_release"`
	KernelBuildID string            `json:"kernel_build_id"`
	KernelABI     string            `json:"kernel_abi,omitempty"`
	Modules       map[string]Module `json:"modules"`
	LoadOrder     []string          `json:"load_order"`
}
type AudioReceipt struct {
	BootID   string   `json:"boot_id"`
	Manifest string   `json:"manifest_sha256"`
	Owned    []string `json:"owned_modules"`
	Ready    bool     `json:"ready"`
}
type RuntimeHost interface {
	Kernel() (string, string, error)
	ValidateModule(string, string) error
	BootID() (string, error)
	Loaded() (map[string]bool, error)
	Load(context.Context, string) error
	Attach(context.Context) error
	PCMTable() ([]byte, error)
}
type SystemHost struct{}

type KernelABI struct {
	Format        int    `json:"format"`
	KernelRelease string `json:"kernel_release"`
	KernelBuildID string `json:"kernel_build_id"`
	SHA256        string `json:"abi_sha256"`
}

func (m Manager) runningKernel() (string, error) {
	release, _, err := m.Host.Kernel()
	if err != nil || release == "" {
		return "", errors.New("pro_audio_running_kernel_unavailable")
	}
	return release, nil
}

func (SystemHost) ValidateModule(path, release string) error {
	return CheckModule(path, release)
}

func (SystemHost) Kernel() (string, string, error) {
	release, err := os.ReadFile("/proc/sys/kernel/osrelease")
	if err != nil {
		return "", "", err
	}
	// A linker Build ID describes one build, not the loadable module interface.
	return strings.TrimSpace(string(release)), "", nil
}
func parseBuildID(notes []byte) (string, error) {
	for len(notes) >= 12 {
		n, d, typ := binary.LittleEndian.Uint32(notes), binary.LittleEndian.Uint32(notes[4:]), binary.LittleEndian.Uint32(notes[8:])
		np, dp := (uint64(n)+3)&^3, (uint64(d)+3)&^3
		if 12+np+dp > uint64(len(notes)) {
			return "", errors.New("invalid_kernel_notes")
		}
		if n == 4 && string(notes[12:16]) == "GNU\x00" && typ == 3 && d >= 16 && d <= 64 {
			return hex.EncodeToString(notes[12+np : 12+np+uint64(d)]), nil
		}
		notes = notes[12+np+dp:]
	}
	return "", errors.New("kernel_build_id_missing")
}
func (SystemHost) BootID() (string, error) {
	v, e := os.ReadFile("/proc/sys/kernel/random/boot_id")
	return strings.TrimSpace(string(v)), e
}
func (SystemHost) Loaded() (map[string]bool, error) {
	raw, err := os.ReadFile("/proc/modules")
	if err != nil {
		return nil, err
	}
	m := map[string]bool{}
	for _, line := range strings.Split(string(raw), "\n") {
		if f := strings.Fields(line); len(f) > 0 {
			m[f[0]] = true
		}
	}
	return m, nil
}
func (SystemHost) Load(ctx context.Context, path string) error {
	output, err := exec.CommandContext(ctx, "insmod", path).CombinedOutput()
	if err != nil {
		text := strings.ToLower(string(output))
		if strings.Contains(text, "invalid module format") || strings.Contains(text, "exec format") {
			return errors.New("pro_audio_module_kernel_mismatch")
		}
		if strings.Contains(text, "unknown symbol") || strings.Contains(text, "symbol version") {
			return errors.New("pro_audio_module_symbols_missing")
		}
		return errors.New("pro_audio_module_load_failed")
	}
	return nil
}
func (SystemHost) Attach(ctx context.Context) error {
	dsp := SysfsDSP{BootDir: "/sys/bus/platform/devices/audiocp_boot"}
	_, err := InitDSP(ctx, dsp)
	if err == nil {
		return nil
	}
	// On V610/MU3353 devices where UEFI skips booting audio cp ("audio cp no need boot!"),
	// l_agdsp carries a 512-byte DHTB wrapper and must be cold-booted from Linux.
	image, fwErr := SelectFirmware(os.DirFS("/"), "")
	if fwErr != nil || image.PayloadOffset == 0 {
		return err
	}
	if _, loadErr := LoadDSP(ctx, dsp, image); loadErr != nil {
		return errors.Join(err, loadErr)
	}
	timer := time.NewTimer(800 * time.Millisecond)
	defer timer.Stop()
	select {
	case <-ctx.Done():
		return ctx.Err()
	case <-timer.C:
	}
	if exErr := dsp.Exchange(); exErr != nil {
		return errors.Join(errors.New("pro_audio_cold_boot_exchange_failed"), exErr)
	}
	return nil
}
func (SystemHost) PCMTable() ([]byte, error) { return os.ReadFile("/proc/asound/pcm") }

// Manager loads only this plugin's dependency-closed modules. It never resets
// DSP, chooses a firmware slot, force-unloads shared modules, or touches NV.
type Manager struct {
	Dir, State, Lock string
	Host             RuntimeHost
}

var moduleName = regexp.MustCompile(`^[A-Za-z0-9_]+$`)

func DefaultManager() Manager {
	return Manager{
		Dir:   SelectBundleDir("/usr/lib/e5-sip/pro-audio", "/usr/lib/e5-sip/pro-audio-v610"),
		State: "/run/e5-sip/pro-audio.json",
		Lock:  "/run/e5-sip/pro-audio.lock",
		Host:  SystemHost{},
	}
}
func (m Manager) manifest() (ModuleManifest, string, error) {
	var v ModuleManifest
	raw, err := os.ReadFile(filepath.Join(m.Dir, "BUILD.json"))
	if err != nil {
		return v, "", errors.New("pro_audio_bundle_missing")
	}
	if len(raw) > 4*1024*1024 || json.Unmarshal(raw, &v) != nil || v.Format != 1 {
		return v, "", errors.New("invalid_pro_audio_bundle")
	}
	if len(v.Modules) != len(v.LoadOrder) || len(v.Modules) == 0 || len(v.Modules) > 32 {
		return v, "", errors.New("invalid_pro_module_graph")
	}
	seen := map[string]bool{}
	for _, name := range v.LoadOrder {
		row, ok := v.Modules[name]
		base := filepath.Base(row.File)
		if !ok || seen[name] || !moduleName.MatchString(name) || row.File != "modules/"+base || !strings.HasSuffix(base, ".ko") || strings.ReplaceAll(strings.TrimSuffix(base, ".ko"), "-", "_") != name || len(row.SHA256) != 64 {
			return v, "", errors.New("invalid_pro_module_graph")
		}
		for _, dep := range row.Depends {
			if !seen[dep] {
				return v, "", errors.New("invalid_pro_module_order")
			}
		}
		seen[name] = true
	}
	for _, name := range []string{"pro_audio_pm", "pro_audio_base", "pro_audio_stack"} {
		if !seen[name] {
			return v, "", errors.New("pro_audio_stack_incomplete")
		}
	}
	// Only module bytes, dependency order and paths define module ownership.
	// Kernel build metadata is retained as provenance, never a runtime allowlist.
	identity := v
	identity.KernelBuildID, identity.KernelABI, identity.KernelRelease = "", "", ""
	critical, _ := json.Marshal(identity)
	sum := sha256.Sum256(critical)
	return v, hex.EncodeToString(sum[:]), nil
}
func (m Manager) Ready() error {
	v, fingerprint, err := m.manifest()
	if err != nil {
		return err
	}
	boot, bootErr := m.Host.BootID()
	if bootErr != nil || boot == "" {
		return errors.New("pro_audio_boot_identity_missing")
	}
	var receipt AudioReceipt
	raw, err := os.ReadFile(m.State)
	if err != nil || json.Unmarshal(raw, &receipt) != nil || !receipt.Ready || receipt.Manifest != fingerprint || boot != receipt.BootID {
		// Preserve the actual initialization failure instead of covering it with
		// a generic readiness error on the next status/dial request.
		var failure initializationFailure
		if data, e := os.ReadFile(m.State + ".error"); e == nil && len(data) <= 4096 &&
			json.Unmarshal(data, &failure) == nil && failure.BootID == boot &&
			failure.Manifest == fingerprint && failure.Reason != "" {
			return errors.New(failure.Reason)
		}
		return errors.New("pro_audio_not_initialized")
	}
	loaded, err := m.Host.Loaded()
	if err != nil {
		return err
	}
	for name := range v.Modules {
		if !loaded[name] {
			return errors.New("pro_audio_module_missing")
		}
	}
	return nil
}

type initializationFailure struct {
	BootID, Manifest, Reason string
}

func (m Manager) Prepare(ctx context.Context) (result error) {
	if err := os.MkdirAll(filepath.Dir(m.Lock), 0700); err != nil {
		return err
	}
	lock, err := os.OpenFile(m.Lock, os.O_CREATE|os.O_RDWR, 0600)
	if err != nil {
		return err
	}
	defer lock.Close()
	if lockAudio(lock) != nil {
		return errors.New("pro_audio_initialization_busy")
	}
	v, fingerprint, err := m.manifest()
	if err != nil {
		return err
	}
	boot, err := m.Host.BootID()
	if err != nil || boot == "" {
		return errors.New("pro_audio_boot_identity_missing")
	}
	defer func() {
		if result != nil {
			_ = saveJSON(m.State+".error", initializationFailure{boot, fingerprint, result.Error()})
		} else {
			_ = os.Remove(m.State + ".error")
		}
	}()
	release, err := m.runningKernel()
	if err != nil {
		return err
	}
	// Verify every module before the first load; hashes are package integrity,
	// not an Android firmware / calibration whitelist.
	for _, row := range v.Modules {
		path := filepath.Join(m.Dir, filepath.FromSlash(row.File))
		info, e := os.Lstat(path)
		if e != nil || !info.Mode().IsRegular() {
			return errors.New("pro_audio_module_not_regular")
		}
		f, e := os.Open(path)
		if e != nil {
			return e
		}
		h := sha256.New()
		n, e := io.Copy(h, io.LimitReader(f, 64*1024*1024+1))
		f.Close()
		if e != nil || n > 64*1024*1024 || hex.EncodeToString(h.Sum(nil)) != row.SHA256 {
			return errors.New("pro_audio_module_integrity_failed")
		}
		if err := m.Host.ValidateModule(path, release); err != nil {
			return err
		}
	}
	loaded, err := m.Host.Loaded()
	if err != nil {
		return err
	}
	receipt := AudioReceipt{BootID: boot, Manifest: fingerprint}
	migrated := false
	if raw, e := os.ReadFile(m.State); e == nil {
		var old AudioReceipt
		if json.Unmarshal(raw, &old) == nil && old.BootID == boot {
			legacyMatch := old.Manifest == fingerprint
			// Migrate only the exact same module graph from previous receipt
			// formats, after every module passed integrity and ELF validation.
			for _, mode := range []string{"full", "without-abi", "without-build"} {
				legacy := v
				if mode == "without-abi" {
					legacy.KernelABI = ""
				}
				if mode == "without-build" {
					legacy.KernelBuildID = ""
				}
				encoded, _ := json.Marshal(legacy)
				sum := sha256.Sum256(encoded)
				legacyMatch = legacyMatch || old.Manifest == hex.EncodeToString(sum[:])
			}
			if legacyMatch {
				migrated = old.Manifest != fingerprint
				old.Manifest = fingerprint
				receipt = old
			}
		}
	}
	owned := map[string]bool{}
	for _, name := range receipt.Owned {
		owned[name] = true
	}
	for name := range v.Modules {
		if loaded[name] && !owned[name] {
			return errors.New("pro_audio_existing_module_owner")
		}
	}
	if receipt.Ready {
		if migrated {
			if err := saveReceipt(m.State, receipt); err != nil {
				return err
			}
		}
		return m.Ready()
	}
	load := func(name string) error {
		if loaded[name] {
			return nil
		}
		if err := ctx.Err(); err != nil {
			return err
		}
		if err := m.Host.Load(ctx, filepath.Join(m.Dir, filepath.FromSlash(v.Modules[name].File))); err != nil {
			return err
		}
		loaded[name] = true
		owned[name] = true
		receipt.Owned = append(receipt.Owned, name)
		return saveReceipt(m.State, receipt)
	}
	needed := map[string]bool{}
	var need func(string)
	need = func(name string) {
		if needed[name] {
			return
		}
		needed[name] = true
		for _, dep := range v.Modules[name].Depends {
			need(dep)
		}
	}
	need("pro_audio_base")
	for _, name := range v.LoadOrder {
		if needed[name] {
			if err := load(name); err != nil {
				return err
			}
		}
	}
	if err := m.Host.Attach(ctx); err != nil {
		return err
	}
	for _, name := range v.LoadOrder {
		if err := load(name); err != nil {
			return err
		}
	}
	pcm, err := m.Host.PCMTable()
	if err != nil {
		return errors.New("pro_audio_card_missing")
	}
	for _, endpoint := range []string{"FE_ST_VOICE (*)", "FE_ST_VOICE_C (*)", "FE_ST_VOICE_PCM_P (*)"} {
		if !strings.Contains(string(pcm), endpoint) {
			return errors.New("pro_audio_voice_pcm_missing")
		}
	}
	receipt.Ready = true
	return saveReceipt(m.State, receipt)
}
func saveReceipt(path string, value AudioReceipt) error {
	return saveJSON(path, value)
}
func saveJSON(path string, value any) error {
	if err := os.MkdirAll(filepath.Dir(path), 0700); err != nil {
		return err
	}
	f, err := os.CreateTemp(filepath.Dir(path), ".audio-*")
	if err != nil {
		return err
	}
	defer os.Remove(f.Name())
	err = json.NewEncoder(f).Encode(value)
	if err == nil {
		err = f.Sync()
	}
	if e := f.Close(); err == nil {
		err = e
	}
	if err != nil {
		return err
	}
	return os.Rename(f.Name(), path)
}
