//go:build linux

package media

import (
	"bufio"
	"context"
	"encoding/binary"
	"encoding/json"
	"errors"
	"fmt"
	"github.com/kanoqwq/e5-sip-gateway/internal/platform"
	"github.com/kanoqwq/e5-sip-gateway/internal/proaudio"
	"io"
	"net"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"sort"
	"strconv"
	"strings"
	"sync"
	"sync/atomic"
	"syscall"
	"time"
)

// Media profiles contain named endpoints and stock-derived parameters, never
// vendor-dependent device numbers. Validation is a separate hardware step.
type Route struct {
	Name  string `json:"name"`
	Value string `json:"value"`
}
type Profile struct {
	Backend          string  `json:"backend,omitempty"`
	Version          int     `json:"version"`
	Validated        bool    `json:"validated"`
	Evidence         string  `json:"evidence"`
	Compatible       string  `json:"compatible"`
	Model            string  `json:"model"`
	Playback         string  `json:"playback"`
	Capture          string  `json:"capture"`
	PlaybackRate     int     `json:"playback_rate"`
	PlaybackPeriod   int     `json:"playback_period"`
	CaptureRate      int     `json:"capture_rate"`
	CapturePeriod    int     `json:"capture_period"`
	Routes           []Route `json:"routes"`
	EchoCancellation bool    `json:"echo_cancellation"`
}
type ALSA struct {
	Tap                                func(slot int, uplink bool, pcm []int16, rate int) // nonblocking private call-recording observer
	Pro                                bool
	MU300                              bool
	ProfilePath, Listen                string
	E5VoiceTemplate                    string // Shared native voice bridge for E5 devices without a local profile.
	BoardPath, ModelPath               string
	NativeStatusPath, NativeRoutesPath string
	PCMPath                            string
	playbackCommand                    func(context.Context) (*exec.Cmd, error)
	captureCommand                     func(context.Context) (*exec.Cmd, error)
	nativeControlReapply               func(context.Context, string, string, string) (string, error)
	mainCommand                        func(context.Context) (*exec.Cmd, error)
	ProReady                           func() error
	MU300Ready                         func() error
	mu                                 sync.Mutex
	active                             bool
}

func (a *ALSA) profile() (Profile, error) {
	var p Profile
	f, err := os.Open(a.ProfilePath)
	usingNativeTemplate := os.IsNotExist(err) && a.E5VoiceTemplate != "" && !a.Pro && !a.MU300
	if usingNativeTemplate {
		f, err = os.Open(a.E5VoiceTemplate)
	}
	if err != nil {
		return p, errors.New("media_profile_not_ready")
	}
	defer f.Close()
	d := json.NewDecoder(io.LimitReader(f, 32768))
	d.DisallowUnknownFields()
	if d.Decode(&p) != nil {
		return p, errors.New("invalid_media_profile")
	}
	if d.Decode(new(any)) != io.EOF {
		return p, errors.New("invalid_media_profile")
	}
	if p.Version != 1 {
		return p, errors.New("invalid_media_profile")
	}
	boardPath := a.BoardPath
	if boardPath == "" {
		boardPath = "/proc/device-tree/compatible"
	}
	modelPath := a.ModelPath
	if modelPath == "" {
		modelPath = "/etc/e5/device-profile"
		if a.Pro {
			modelPath = "/etc/mu300/model"
		}
	}
	model, err := os.ReadFile(modelPath)
	if a.MU300 && a.ModelPath == "" {
		runtime := platform.Detect()
		if !runtime.MU300 {
			return p, errors.New("media_profile_board_mismatch")
		}
		model, err = []byte(runtime.Model), nil
	}
	if a.Pro && a.ModelPath == "" {
		runtime := platform.Detect()
		if !runtime.Pro {
			return p, errors.New("media_profile_board_mismatch")
		}
		name := runtime.Model
		if name == "" {
			name = p.Model
		} // Reuse an existing explicit Pro profile.
		model, err = []byte(name), nil
	}
	modelName := strings.TrimSpace(string(model))
	if usingNativeTemplate {
		if p.Backend != "e5" {
			return p, errors.New("media_backend_mismatch")
		}
		// The firmware voice bridge owns the local call and the physical
		// audio routes. Validate these SIP endpoints on the live sound card.
		p.Model = modelName
		p.Compatible = ""
		p.Validated = false
		p.Evidence = ""
	} else {
		if !a.MU300 && (err != nil || p.Model == "" || modelName != p.Model) {
			return p, errors.New("media_profile_board_mismatch")
		}
		compatible, err := os.ReadFile(boardPath)
		if err != nil {
			return p, errors.New("media_board_unavailable")
		}
		match := false
		for _, value := range strings.Split(string(compatible), "\x00") {
			if value == p.Compatible && value != "" {
				match = true
				break
			}
		}
		if !match {
			return p, errors.New("media_profile_board_mismatch")
		}
	}
	if a.MU300 {
		if a.Pro {
			return p, errors.New("media_backend_mismatch")
		}
		return p, validateMU300Profile(p)
	}
	if p.Playback != "FE_ST_VOICE_PCM_P" || p.Capture != "FE_ST_VOICE_C" || p.PlaybackRate != 16000 || p.CaptureRate != 8000 || p.PlaybackPeriod != 640 || p.CapturePeriod != 960 {
		return p, errors.New("unsupported_media_geometry")
	}
	allowed := map[string]bool{"S_VOICE_PCM_P SWITCH": true, "S_VOICE_CAP_C SWITCH": true, "VBC_DSP_VOICE_PCM_PLAY_MODE": true, "VBC_DSP_VOICE_CAPTURE_TYPE": true, "VBC ADC2 DG Set": true,
		"VBC_MUX_ADC3": true, "VBC ADC3 DG Set": true, "VBC_MUX_ST": true}
	if a.Pro {
		if p.Backend != "pro" || (p.Model != "u30pro" && p.Model != "f50pro") || p.EchoCancellation {
			return p, errors.New("invalid_pro_media_profile")
		}
		allowed = map[string]bool{"VBC_DA0_CODEC VOICE_DA0_CODEC": true, "VOICE VOICE_AD0_AD1_CODEC": true, "DSP_VOICE_PLAY VOICE_PLAY": true, "DSP_VOICE_CAP VOICE_CAP": true, "VBC_DSP_VOICE_PCM_PLAY_MODE": true, "VBC_DSP_VOICE_CAPTURE_TYPE": true}
	} else if p.Backend != "" && p.Backend != "e5" {
		return p, errors.New("media_backend_mismatch")
	}
	seen := map[string]bool{}
	mixedCapture := false
	for _, r := range p.Routes {
		if !allowed[r.Name] || seen[r.Name] || r.Value == "" || strings.ContainsAny(r.Value, "\r\n\x00") {
			return p, errors.New("invalid_media_route")
		}
		seen[r.Name] = true
		if a.Pro && r.Name != "VBC_DSP_VOICE_PCM_PLAY_MODE" && r.Name != "VBC_DSP_VOICE_CAPTURE_TYPE" && r.Value != "1" {
			return p, errors.New("invalid_pro_media_route")
		}
		if a.Pro && r.Name == "VBC_DSP_VOICE_CAPTURE_TYPE" && r.Value != "VOICE_CAPTURE_DOWNLINK" {
			return p, errors.New("invalid_pro_media_route")
		}
		if r.Name == "VBC_DSP_VOICE_PCM_PLAY_MODE" && r.Value != "VOICE_PCM_PLAY_UPLINK_ONLY" {
			return p, errors.New("invalid_media_route")
		}
		if r.Name == "VBC_DSP_VOICE_CAPTURE_TYPE" && r.Value != "VOICE_CAPTURE_DOWNLINK" && r.Value != "VOICE_CAPTURE_UPLINK_WITHOUT_INCALLMUSIC_DOWNLINK" && r.Value != "VOICE_CAPTURE_UPLINK_DOWNLINK" {
			return p, errors.New("invalid_media_route")
		}
		if r.Name == "VBC_DSP_VOICE_CAPTURE_TYPE" && r.Value == "VOICE_CAPTURE_UPLINK_DOWNLINK" {
			mixedCapture = true
		}
		if r.Name == "VBC ADC2 DG Set" && r.Value != "0,0" {
			return p, errors.New("invalid_media_route")
		}
		// Optional stock voice_playback routes. Keep the route values explicit:
		// this is not an arbitrary mixer-write interface or a gain workaround.
		if (r.Name == "VBC_MUX_ADC3" && r.Value != "ADC_IN_DAC1") ||
			(r.Name == "VBC ADC3 DG Set" && r.Value != "24,24") ||
			(r.Name == "VBC_MUX_ST" && r.Value != "ST_IN_ADC2") {
			return p, errors.New("invalid_media_route")
		}
		if (r.Name == "S_VOICE_PCM_P SWITCH" || r.Name == "S_VOICE_CAP_C SWITCH") && r.Value != "1" {
			return p, errors.New("invalid_media_route")
		}
	}
	if !seen["VBC_DSP_VOICE_PCM_PLAY_MODE"] || !seen["VBC_DSP_VOICE_CAPTURE_TYPE"] {
		return p, errors.New("media_isolation_routes_missing")
	}
	if a.Pro {
		for _, name := range []string{"VBC_DA0_CODEC VOICE_DA0_CODEC", "VOICE VOICE_AD0_AD1_CODEC", "DSP_VOICE_PLAY VOICE_PLAY", "DSP_VOICE_CAP VOICE_CAP"} {
			if !seen[name] {
				return p, errors.New("pro_main_voice_routes_missing")
			}
		}
	}
	if mixedCapture && (!p.EchoCancellation || !seen["VBC ADC2 DG Set"]) {
		return p, errors.New("mixed_capture_protection_missing")
	}
	stockRouteCount := 0
	for _, name := range []string{"VBC_MUX_ADC3", "VBC ADC3 DG Set", "VBC_MUX_ST"} {
		if seen[name] {
			stockRouteCount++
		}
	}
	if stockRouteCount != 0 && stockRouteCount != 3 {
		return p, errors.New("stock_capture_routes_incomplete")
	}
	return p, nil
}
func (a *ALSA) Ready() error {
	p, err := a.profile()
	if err != nil {
		return err
	}
	if a.Pro {
		check := a.ProReady
		if check == nil {
			manager := proaudio.DefaultManager()
			check = manager.Ready
		}
		if err = check(); err != nil {
			return err
		}
	}
	if a.MU300 {
		if a.MU300Ready == nil {
			return errors.New("mu300_audio_not_initialized")
		}
		if err = a.MU300Ready(); err != nil {
			return err
		}
	}
	for _, cmd := range []string{"amixer"} {
		if a.Pro || a.MU300 {
			continue
		}
		if _, err = exec.LookPath(cmd); err != nil {
			return errors.New("alsa_tools_unavailable")
		}
	}
	play, capture, err := resolveEndpoints(p, a.pcmPath())
	if err != nil {
		return err
	}
	playCard, _, _ := strings.Cut(play, ",")
	captureCard, _, _ := strings.Cut(capture, ",")
	if playCard != captureCard {
		return errors.New("voice_pcm_card_mismatch")
	}
	return nil
}

func (a *ALSA) pcmPath() string {
	if a.PCMPath != "" {
		return a.PCMPath
	}
	return "/proc/asound/pcm"
}

func (a *ALSA) voicePlaybackCommand(ctx context.Context, rate int) (*exec.Cmd, error) {
	if a.playbackCommand != nil {
		return a.playbackCommand(ctx)
	}
	executable, err := os.Executable()
	if err != nil {
		return nil, err
	}
	return exec.CommandContext(ctx, executable, "voice-play", strconv.Itoa(rate)), nil
}

func (a *ALSA) voiceCaptureCommand(ctx context.Context, rate int) (*exec.Cmd, error) {
	if a.captureCommand != nil {
		return a.captureCommand(ctx)
	}
	executable, err := os.Executable()
	if err != nil {
		return nil, err
	}
	worker := "voice-capture"
	if a.MU300 {
		worker = "mu300-voice-capture"
	}
	return exec.CommandContext(ctx, executable, worker, strconv.Itoa(rate)), nil
}

var endpointID = regexp.MustCompile(`^([0-9]+)-([0-9]+):`)

func resolveEndpoints(p Profile, path string) (string, string, error) {
	f, err := os.Open(path)
	if err != nil {
		return "", "", err
	}
	defer f.Close()
	play, capture := "", ""
	scanner := bufio.NewScanner(f)
	for scanner.Scan() {
		line := strings.TrimSpace(scanner.Text())
		id := endpointID.FindStringSubmatch(line)
		if id == nil {
			continue
		}
		card, _ := strconv.Atoi(id[1])
		dev, _ := strconv.Atoi(id[2])
		name := fmt.Sprintf("hw:%d,%d", card, dev)
		// Match the complete name before the next colon, not VOICE_C prefixes.
		fields := strings.Split(line, ":")
		if len(fields) < 3 {
			continue
		}
		tokens := strings.Fields(fields[1])
		if len(tokens) == 0 {
			continue
		}
		if tokens[0] == p.Playback && strings.Contains(line, "playback") {
			if play != "" {
				return "", "", errors.New("ambiguous_playback_endpoint")
			}
			play = name
		}
		if tokens[0] == p.Capture && strings.Contains(line, "capture") {
			if capture != "" {
				return "", "", errors.New("ambiguous_capture_endpoint")
			}
			capture = name
		}
	}
	if play == "" || capture == "" {
		return "", "", errors.New("voice_pcm_endpoints_missing")
	}
	return play, capture, scanner.Err()
}

type routeSaved struct {
	ProOwned                       bool
	Name, Before, Applied          string
	Card                           string
	NativeStatusPath, NativeCallID string
	NativeSIM                      int
}

func mixer(ctx context.Context, card, name, value string) (string, error) {
	raw, err := mixerOutput(ctx, card, name, value)
	if err != nil {
		return "", err
	}
	return mixerValue(raw)
}

func mixerOutput(ctx context.Context, card, name, value string) ([]byte, error) {
	args := []string{"-c", card, "cget", "name=" + name}
	if value != "" {
		args = []string{"-c", card, "cset", "name=" + name, value}
	}
	ctx, cancel := context.WithTimeout(ctx, 3*time.Second)
	defer cancel()
	command := "amixer"
	mu300 := platform.Detect().MU300
	if _, err := exec.LookPath(command); err != nil || mu300 {
		var e error
		command, e = os.Executable()
		if e != nil {
			return nil, e
		}
		args = []string{"pro-mixer", card, name, value}
		if mu300 {
			args[0] = "mu300-mixer"
		}
	}
	raw, err := exec.CommandContext(ctx, command, args...).Output()
	if err != nil {
		return nil, errors.New("mixer_operation_failed")
	}
	return raw, nil
}

func mixerValue(raw []byte) (string, error) {
	for _, line := range strings.Split(string(raw), "\n") {
		line = strings.TrimSpace(line)
		if strings.HasPrefix(line, ": values=") {
			return strings.TrimPrefix(line, ": values="), nil
		}
	}
	return "", errors.New("mixer_readback_missing")
}

var mixerEnumItem = regexp.MustCompile(`(?m)^\s*; Item #([0-9]+) '([^']*)'\s*$`)

// Journal the value the kernel will report before writing it. A crash after
// cset must remain recoverable, including when cset changes hardware but fails
// before printing its readback. Enum numbers come from this device's metadata.
func prepareRoute(ctx context.Context, card string, route Route) (routeSaved, error) {
	raw, err := mixerOutput(ctx, card, route.Name, "")
	if err != nil {
		return routeSaved{}, err
	}
	before, err := mixerValue(raw)
	if err != nil {
		return routeSaved{}, err
	}
	expected := ""
	if strings.Contains(string(raw), "type=ENUMERATED,") {
		for _, item := range mixerEnumItem.FindAllStringSubmatch(string(raw), -1) {
			if item[2] == route.Value {
				expected = item[1]
			}
		}
	} else if strings.Contains(string(raw), "type=BOOLEAN,") {
		switch route.Value {
		case "1", "on":
			expected = "on"
		case "0", "off":
			expected = "off"
		}
	} else if route.Name == "VBC ADC2 DG Set" && route.Value == "0,0" && strings.Contains(string(raw), "type=INTEGER,") && strings.Contains(string(raw), "values=2,") {
		expected = "0,0"
	} else if route.Name == "VBC ADC3 DG Set" && route.Value == "24,24" && strings.Contains(string(raw), "type=INTEGER,") && strings.Contains(string(raw), "values=2,") {
		expected = "24,24"
	} else if route.Name == "VBC DAC1 DSP MDG Set" && route.Value == "0,1024" && strings.Contains(string(raw), "type=INTEGER,") && strings.Contains(string(raw), "values=2,") {
		expected = "0,1024"
	}
	if expected == "" {
		return routeSaved{}, errors.New("mixer_route_value_unavailable")
	}
	return routeSaved{Name: route.Name, Card: card, Before: before, Applied: expected}, nil
}
func writeSaved(path string, v []routeSaved) error {
	raw, err := json.Marshal(v)
	if err != nil {
		return err
	}
	if err = os.MkdirAll(filepath.Dir(path), 0700); err != nil {
		return err
	}
	f, err := os.CreateTemp(filepath.Dir(path), ".routes-*")
	if err != nil {
		return err
	}
	defer os.Remove(f.Name())
	if _, err = f.Write(raw); err == nil {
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
func restoreRoutes(path string) error {
	raw, err := os.ReadFile(path)
	if os.IsNotExist(err) {
		return nil
	}
	if err != nil {
		return err
	}
	var saved []routeSaved
	if json.Unmarshal(raw, &saved) != nil {
		return errors.New("invalid_route_recovery")
	}
	failed := false
	for i := len(saved) - 1; i >= 0; i-- {
		r := saved[i]
		if r.ProOwned {
			status, e := readNativeStatus(r.NativeStatusPath)
			if e != nil || !status.ObserverReady {
				failed = true
				continue
			}
			anotherCall := false
			for _, call := range status.Calls {
				if voiceMediaCall(call) && (call.ID != r.NativeCallID || call.Card == nil || *call.Card != r.NativeSIM) {
					anotherCall = true
				}
			}
			if anotherCall {
				continue
			}
		}
		if r.Name == "VBC ADC2 DG Set" && r.NativeStatusPath != "" {
			status, e := readNativeStatus(r.NativeStatusPath)
			if e != nil {
				failed = true
				continue
			}
			sameCall := false
			for _, call := range status.Calls {
				if call.ID == r.NativeCallID && voiceMediaCall(call) && call.Card != nil && *call.Card == r.NativeSIM {
					sameCall = true
				}
			}
			// The native owner has already restored idle/new-call state, or the
			// user explicitly muted. An identical zero gain is not our ownership.
			if !status.Active || status.Muted || status.Card == nil || *status.Card != r.NativeSIM || !sameCall {
				continue
			}
		}
		now, e := mixer(context.Background(), r.Card, r.Name, "")
		if e != nil {
			failed = true
			continue
		}
		if r.Applied == "" {
			if now != r.Before {
				failed = true
			}
			continue
		}
		if now == r.Applied && now != r.Before {
			restored, e := mixer(context.Background(), r.Card, r.Name, r.Before)
			if e != nil || restored != r.Before {
				failed = true
			}
		}
	}
	if failed {
		return errors.New("route_restore_failed")
	}
	return os.Remove(path)
}

func applyRoutes(ctx context.Context, card string, routes []Route, savedPath string, native *nativeVoice) (err error) {
	defer func() {
		if err != nil {
			err = errors.Join(err, restoreRoutes(savedPath))
		}
	}()
	// DAPM switches can start the backend before PCM hw_params. Stock drivers
	// cache the capture selector and include it only in the startup IPC, so all
	// selectors/gains must be set before enabling either extra scene. Do not let
	// JSON presentation order silently change the DSP's capture source.
	routes = append([]Route(nil), routes...)
	isSwitch := func(r Route) bool {
		return r.Name == "S_VOICE_PCM_P SWITCH" || r.Name == "S_VOICE_CAP_C SWITCH" || strings.HasPrefix(r.Name, "DSP_VOICE_") || strings.HasPrefix(r.Name, "VBC_DA0_CODEC ") || strings.HasPrefix(r.Name, "VOICE VOICE_")
	}
	priority := func(r Route) int {
		if r.Name == "agdsp_access_en" {
			return 0
		}
		if isSwitch(r) {
			return 2
		}
		return 1
	}
	sort.SliceStable(routes, func(i, j int) bool { return priority(routes[i]) < priority(routes[j]) })
	var saved []routeSaved
	for _, r := range routes {
		entry, e := prepareRoute(ctx, card, r)
		if e != nil {
			return e
		}
		if native != nil && (r.Name == "VBC ADC2 DG Set" || native.pro) {
			entry.ProOwned = native.pro
			entry.NativeStatusPath = native.statusPath
			entry.NativeCallID = native.callID
			entry.NativeSIM = native.sim
		}
		saved = append(saved, entry)
		if e = writeSaved(savedPath, saved); e != nil {
			return e
		}
		applied, e := mixer(ctx, card, r.Name, r.Value)
		if e != nil {
			return e
		}
		if applied != entry.Applied {
			return errors.New("mixer_readback_mismatch")
		}
	}
	return nil
}

func (a *ALSA) Reserve(ctx context.Context, sim int, peer net.IP) (Stream, error) {
	return a.reserve(ctx, sim, peer, false)
}
func (a *ALSA) ReservePCM(ctx context.Context, sim int) (PCMStream, error) {
	b, err := a.reserve(ctx, sim, nil, true)
	if err != nil {
		return nil, err
	}
	return b, nil
}

func (a *ALSA) RecordingReady() error {
	p, err := a.profile()
	if err != nil {
		return err
	}
	for _, route := range p.Routes {
		if route.Name == "VBC_DSP_VOICE_CAPTURE_TYPE" && route.Value == "VOICE_CAPTURE_DOWNLINK" {
			return a.Ready()
		}
	}
	return errors.New("voicemail_requires_downlink_capture")
}
func (a *ALSA) reserve(ctx context.Context, sim int, peer net.IP, local bool) (*alsaBridge, error) {
	if sim < 0 || sim > 1 {
		return nil, errors.New("invalid_slot")
	}
	if err := a.Ready(); err != nil {
		return nil, err
	}
	a.mu.Lock()
	defer a.mu.Unlock()
	if a.active {
		return nil, errors.New("media_busy")
	}
	if err := os.MkdirAll("/run/e5-sip", 0700); err != nil {
		return nil, err
	}
	lock, err := os.OpenFile("/run/e5-sip/media.lock", os.O_CREATE|os.O_RDWR, 0600)
	if err != nil {
		return nil, err
	}
	if err = syscall.Flock(int(lock.Fd()), syscall.LOCK_EX|syscall.LOCK_NB); err != nil {
		lock.Close()
		return nil, errors.New("media_busy")
	}
	rtp := NewPCMSession()
	if !local {
		host, _, _ := net.SplitHostPort(a.Listen)
		rtp, err = NewBoundRTPSession(net.ParseIP(host), peer, 18000, 18100)
		if err != nil {
			lock.Close()
			return nil, err
		}
	}
	a.active = true
	cctx, cancel := context.WithCancel(ctx)
	b := &alsaBridge{RTPSession: rtp, owner: a, sim: sim, lock: lock, ctx: cctx, cancel: cancel, errors: make(chan error, 1), done: make(chan struct{}), ready: make(chan struct{}), savedPath: "/run/e5-sip/media-routes.json"}
	return b, nil
}

type alsaBridge struct {
	captureRate           atomic.Int32
	workerRate, mediaRate int
	*RTPSession
	owner                                     *ALSA
	lock                                      *os.File
	ctx                                       context.Context
	cancel                                    context.CancelFunc
	mu                                        sync.Mutex
	once                                      sync.Once
	started                                   bool
	startComplete                             bool
	errors                                    chan error
	done                                      chan struct{}
	wg                                        sync.WaitGroup
	children                                  []*exec.Cmd
	mainVoice                                 *exec.Cmd
	savedPath                                 string
	ready                                     chan struct{}
	readyOnce                                 sync.Once
	captureFrames, captureNonzeroFrames       atomic.Uint64
	sim                                       int
	native                                    *nativeVoice
	echo                                      *EchoCanceller
	mutePhysicalMic                           bool
	failureOnce                               sync.Once
	firstFailure                              error
	earlyMedia                                atomic.Bool
	earlyMediaHeard                           atomic.Bool
	earlyMediaMu                              sync.Mutex
	earlyMediaCB                              func()
	earlyMediaOnce                            sync.Once
	earlyEnded                                chan struct{}
	earlyEndOnce                              sync.Once
	playbackErrors, captureErrors, mainErrors workerErrorTail
}

func (b *alsaBridge) Digits() <-chan rune { return b.DTMF }
func (b *alsaBridge) SetEarlyMedia(early bool) {
	was := b.earlyMedia.Swap(early)
	if was && !early {
		b.earlyMediaMu.Lock()
		if b.earlyEnded != nil {
			b.earlyEndOnce.Do(func() { close(b.earlyEnded) })
		}
		b.earlyMediaMu.Unlock()
	}
}
func (b *alsaBridge) SetEarlyMediaCallback(fn func()) {
	b.earlyMediaMu.Lock()
	b.earlyMediaCB = fn
	b.earlyMediaMu.Unlock()
}

// CaptureProgress contains counts only, never audio or a caller identifier.
func (b *alsaBridge) CaptureProgress() (uint64, uint64) {
	return b.captureFrames.Load(), b.captureNonzeroFrames.Load()
}
func (b *alsaBridge) CaptureRate() int     { return int(b.captureRate.Load()) }
func (b *alsaBridge) Errors() <-chan error { return b.errors }
func (b *alsaBridge) Start(ctx context.Context) (startErr error) {
	b.mu.Lock()
	defer b.mu.Unlock()
	if b.started {
		if !b.startComplete || b.ctx.Err() != nil {
			return errors.New("pcm_stream_failed")
		}
		return nil
	}
	defer func() {
		if startErr != nil && b.started {
			b.fail(startErr)
		}
	}()
	if b.ctx.Err() != nil {
		return b.ctx.Err()
	}
	if err := restoreRoutes(b.savedPath); err != nil {
		return err
	}
	p, err := b.owner.profile()
	if err != nil {
		return err
	}
	b.mediaRate = b.SampleRate()
	b.workerRate = b.mediaRate
	if p.EchoCancellation {
		// The mixed handset path uses the existing 8 kHz echo reference.
		b.workerRate = 8000
		b.echo = NewEchoCanceller()
	}
	for _, route := range p.Routes {
		if route.Name == "VBC ADC2 DG Set" {
			b.mutePhysicalMic = true
		}
	}
	play, capture, err := resolveEndpoints(p, b.owner.pcmPath())
	if err != nil {
		return err
	}
	card := strings.Split(strings.TrimPrefix(play, "hw:"), ",")[0]
	if card != strings.Split(strings.TrimPrefix(capture, "hw:"), ",")[0] {
		return errors.New("voice_pcm_card_mismatch")
	}
	b.native, err = bindVoice(b.owner.NativeStatusPath, b.owner.NativeRoutesPath, card, b.sim, b.owner.Pro || b.owner.MU300)
	if err != nil {
		return err
	}
	if b.owner.nativeControlReapply != nil {
		b.native.reapplyControl = b.owner.nativeControlReapply
	}
	if err = applyRoutes(ctx, card, p.Routes, b.savedPath, b.native); err != nil {
		return err
	}
	if b.owner.Pro || b.owner.MU300 {
		if err = b.startMainVoice(ctx); err != nil {
			return err
		}
	}
	if b.owner.MU300 {
		if err = replayMU300Clock(ctx, card, p.Routes); err != nil {
			return err
		}
	}
	playback, err := b.owner.voicePlaybackCommand(b.ctx, b.workerRate)
	if err != nil {
		return err
	}
	captureCmd, err := b.owner.voiceCaptureCommand(b.ctx, b.workerRate)
	if err != nil {
		return err
	}
	playback.Stderr = &b.playbackErrors
	captureCmd.Stderr = &b.captureErrors
	playback.SysProcAttr = &syscall.SysProcAttr{Pdeathsig: syscall.SIGKILL}
	captureCmd.SysProcAttr = &syscall.SysProcAttr{Pdeathsig: syscall.SIGKILL}
	input, err := playback.StdinPipe()
	if err != nil {
		return err
	}
	playReadyOutput, err := playback.StdoutPipe()
	if err != nil {
		input.Close()
		return err
	}
	output, err := captureCmd.StdoutPipe()
	if err != nil {
		input.Close()
		playReadyOutput.Close()
		return err
	}
	captureControl, err := captureCmd.StdinPipe()
	if err != nil {
		input.Close()
		output.Close()
		playReadyOutput.Close()
		return err
	}
	closeCaptureControl := true
	defer func() {
		if closeCaptureControl {
			captureControl.Close()
		}
	}()
	if err = playback.Start(); err != nil {
		input.Close()
		output.Close()
		playReadyOutput.Close()
		return err
	}
	b.children = append(b.children, playback)
	b.started = true
	b.wg.Add(3)
	go func() { defer b.wg.Done(); defer input.Close(); b.uplink(input) }()
	playReady := make(chan struct{})
	go func() {
		defer b.wg.Done()
		defer playReadyOutput.Close()
		reader := bufio.NewReader(playReadyOutput)
		line, err := reader.ReadString('\n')
		if err != nil || strings.TrimSpace(line) != voicePlaybackReady {
			b.fail(errors.New("pcm_playback_not_running"))
			return
		}
		close(playReady)
		for {
			reference, reset, err := readPlaybackEvent(reader)
			if err != nil {
				if b.ctx.Err() == nil {
					b.fail(errors.New("pcm_playback_reference_failed"))
				}
				return
			}
			if b.echo != nil {
				if reset {
					b.echo.Reset()
				} else {
					b.echo.PushReference(reference)
				}
			}
		}
	}()
	waitChild := func(c *exec.Cmd) {
		defer b.wg.Done()
		err := c.Wait()
		if b.ctx.Err() == nil {
			if err == nil {
				err = errors.New("pcm_stream_ended")
			}
			b.fail(err)
		}
	}
	go waitChild(playback)
	if err = captureCmd.Start(); err != nil {
		output.Close()
		return err
	}
	b.children = append(b.children, captureCmd)
	b.wg.Add(2)
	go waitChild(captureCmd)
	capturePrepared := make(chan struct{})
	captureReprepared := make(chan struct{}, 1)
	captureStarted := make(chan struct{})
	b.earlyMediaMu.Lock()
	if b.earlyEnded == nil {
		b.earlyEnded = make(chan struct{})
	}
	earlyEnded := b.earlyEnded
	waitEarlyMedia := b.owner.Pro && b.earlyMedia.Load()
	b.earlyMediaMu.Unlock()
	go func() {
		defer b.wg.Done()
		defer output.Close()
		reader := bufio.NewReader(output)
		line, err := reader.ReadString('\n')
		if err != nil || strings.TrimSpace(line) != voiceCaptureReady {
			b.fail(errors.New("pcm_capture_not_prepared"))
			return
		}
		close(capturePrepared)
		actual := b.workerRate
		if b.workerRate == 16000 {
			line, err := reader.ReadString('\n')
			if err == nil && strings.TrimSpace(line) == voiceCaptureReady {
				captureReprepared <- struct{}{}
				line, err = reader.ReadString('\n')
			}
			actual, _ = strconv.Atoi(strings.TrimSpace(line))
			if err != nil || (actual != 8000 && actual != 16000) {
				b.fail(errors.New("pcm_capture_rate_unavailable"))
				return
			}
		}
		b.captureRate.Store(int32(actual))
		if waitEarlyMedia {
			line, err := reader.ReadString('\n')
			if err != nil || strings.TrimSpace(line) != voiceCaptureStarted {
				b.fail(errors.New("pcm_capture_not_started"))
				return
			}
			close(captureStarted)
		}
		b.downlink(reader)
	}()
	readyCtx, readyCancel := context.WithTimeout(b.ctx, 4*time.Second)
	defer readyCancel()
	stopCallerCancellation := context.AfterFunc(ctx, readyCancel)
	defer stopCallerCancellation()
	for playReady != nil || capturePrepared != nil {
		select {
		case <-playReady:
			playReady = nil
		case <-capturePrepared:
			capturePrepared = nil
		case <-b.ctx.Done():
			return errors.New("pcm_stream_failed")
		case <-readyCtx.Done():
			return errors.New("pcm_startup_timed_out")
		}
	}
	startCapture := func(startCtx context.Context) error {
		// Match stock HAL: playback ready and capture PREPARED, then native
		// parameters, then explicit capture START. This also applies after
		// a rejected 16 kHz START or first transfer reopens capture at 8 kHz.
		if err := b.native.reapply(startCtx); err != nil {
			return err
		}
		if b.mutePhysicalMic {
			value, err := mixer(startCtx, card, "VBC ADC2 DG Set", "0,0")
			if err != nil {
				return err
			}
			if value != "0,0" {
				return errors.New("physical_mic_isolation_failed")
			}
		}
		if b.ctx.Err() != nil {
			return errors.New("pcm_stream_failed")
		}
		if startCtx.Err() != nil || !b.native.ownsCall() {
			return errors.New("native_audio_owner_mismatch")
		}
		command := byte(captureCmdStart)
		if waitEarlyMedia {
			command = captureCmdStartEarly
		}
		_, err := captureControl.Write([]byte{command})
		return err
	}
	if err = startCapture(readyCtx); err != nil {
		return err
	}
	ready := b.ready
	if waitEarlyMedia {
		// START succeeded; the network's first audio frame is not an answer or
		// a hardware readiness requirement. Keep the same stream waiting for it.
		ready = captureStarted
	}
	waitCtx := readyCtx
	for ready != nil {
		select {
		case <-ready:
			ready = nil
		case <-captureReprepared:
			// Fallback reopens capture at 8 kHz and reapplies native controls;
			// grant a fresh bounded window so slow control subprocesses do not
			// trip the initial 16 kHz probe timeout.
			fallbackCtx, fallbackCancel := context.WithTimeout(b.ctx, 4*time.Second)
			defer fallbackCancel()
			stopFallbackCaller := context.AfterFunc(ctx, fallbackCancel)
			defer stopFallbackCaller()
			waitCtx = fallbackCtx
			if err = startCapture(waitCtx); err != nil {
				return err
			}
		case <-b.ctx.Done():
			return errors.New("pcm_stream_failed")
		case <-waitCtx.Done():
			return errors.New("pcm_startup_timed_out")
		}
	}
	if !b.native.ownsCall() {
		return errors.New("native_audio_owner_mismatch")
	}
	if waitEarlyMedia && b.workerRate == 16000 {
		closeCaptureControl = false
		b.wg.Add(1)
		go func() {
			defer b.wg.Done()
			defer captureControl.Close()
			select {
			case <-earlyEnded:
				_, _ = captureControl.Write([]byte{captureCmdEarlyActive})
			case <-b.ctx.Done():
			}
		}()
	}
	b.startComplete = true
	return nil
}
func (b *alsaBridge) fail(err error) {
	b.saveFailure(err)
	select {
	case b.errors <- err:
	default:
	}
	b.cancel()
}
func (b *alsaBridge) uplink(w io.Writer) {
	for {
		select {
		case <-b.ctx.Done():
			return
		case frame, ok := <-b.FromClient:
			if !ok {
				return
			}
			if b.earlyMedia.Load() {
				frame = make([]int16, len(frame))
			}
			frame = ConvertPCMRate(frame, b.mediaRate, b.workerRate)
			raw := make([]byte, len(frame)*2)
			for i, v := range frame {
				binary.LittleEndian.PutUint16(raw[i*2:], uint16(v))
			}
			for len(raw) > 0 {
				n, e := w.Write(raw)
				if e != nil || n == 0 {
					if e == nil {
						e = io.ErrShortWrite
					}
					b.fail(e)
					return
				}
				raw = raw[n:]
			}
			if b.owner.Tap != nil {
				b.owner.Tap(b.sim, true, frame, b.workerRate)
			}
		}
	}
}
func (b *alsaBridge) downlink(r io.Reader) {
	raw := make([]byte, 2*b.workerRate/50)
	for {
		if _, err := io.ReadFull(r, raw); err != nil {
			if b.ctx.Err() == nil {
				b.fail(err)
			}
			return
		}
		b.readyOnce.Do(func() { close(b.ready) })
		pcm := make([]int16, b.workerRate/50)
		nonzero := false
		for i := range pcm {
			pcm[i] = int16(binary.LittleEndian.Uint16(raw[i*2:]))
			nonzero = nonzero || pcm[i] != 0
		}
		if nonzero {
			b.captureNonzeroFrames.Add(1)
			if b.earlyMedia.Load() {
				b.earlyMediaHeard.Store(true)
				b.earlyMediaOnce.Do(func() {
					b.earlyMediaMu.Lock()
					cb := b.earlyMediaCB
					b.earlyMediaMu.Unlock()
					if cb != nil {
						go cb()
					}
				})
			}
		}
		b.captureFrames.Add(1)
		if b.earlyMedia.Load() && !b.earlyMediaHeard.Load() {
			continue
		}
		if b.echo != nil {
			b.echo.Cancel(pcm)
		}
		if b.owner.Tap != nil {
			b.owner.Tap(b.sim, false, pcm, b.workerRate)
		}
		select {
		case <-b.ctx.Done():
			return
		case b.ToClient <- ConvertPCMRate(pcm, b.workerRate, b.mediaRate):
		default:
		}
	}
}
func (b *alsaBridge) Close() {
	b.once.Do(func() {
		b.cancel()
		b.mu.Lock()
		b.RTPSession.Close()
		for _, c := range b.children {
			if c.Process != nil {
				if c == b.mainVoice {
					_ = c.Process.Signal(syscall.SIGTERM)
				} else {
					_ = c.Process.Kill()
				}
			}
		}
		b.mu.Unlock()
		b.wg.Wait()
		b.finishFailure()
		if err := restoreRoutes(b.savedPath); err != nil {
			b.fail(err)
		}
		// Closing a secondary scene must not leave the still-active native call
		// with stale DSP state. Use its latest profile; never replay an old call.
		if len(b.children) > 0 && b.native != nil && b.native.ownsCall() {
			ctx, cancel := context.WithTimeout(context.Background(), 4*time.Second)
			if err := b.native.reapply(ctx); err != nil {
				b.fail(err)
			}
			cancel()
		}
		b.lock.Close()
		b.owner.mu.Lock()
		b.owner.active = false
		b.owner.mu.Unlock()
		close(b.done)
	})
}
