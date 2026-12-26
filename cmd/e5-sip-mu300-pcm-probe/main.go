//go:build linux && (arm64 || amd64)

// A bounded local diagnostic. It never uses AT, sends tones, or saves capture.
package main

import (
	"encoding/json"
	"flag"
	"fmt"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"syscall"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/mu300audio"
	"github.com/kanoqwq/e5-sip-gateway/internal/platform"
	"github.com/kanoqwq/e5-sip-gateway/internal/voicepcm"
)

type observation struct {
	Frames    int                 `json:"frames"`
	ElapsedMS int64               `json:"elapsed_ms"`
	Status    *voicepcm.PCMStatus `json:"status,omitempty"`
}
type report struct {
	Mode          string                 `json:"mode"`
	InternalClock bool                   `json:"internal_clock"`
	Geometry      voicepcm.MU300Geometry `json:"geometry"`
	Observations  []observation          `json:"observations"`
	Error         string                 `json:"error,omitempty"`
	RestoreErrors []string               `json:"restore_errors,omitempty"`
	Streams       []streamReport         `json:"streams,omitempty"`
}
type saved struct{ Name, Value string }

func run() (result report) {
	mode := flag.String("mode", "normal", "normal|uplink|dump|direct-downlink|duplex")
	clock := flag.Bool("internal-clock", false, "Temporarily use upstream internal IIS master selectors")
	hostless := flag.Bool("hostless", false, "Temporarily hold the stock hostless main voice PCM; no telephone call")
	seconds := flag.Int("seconds", 1, "Requested PCM duration, 1 to 3 seconds")
	journalPath := flag.String("journal", "/run/e5-sip/mu300-pcm-journal.json", "Root-owned RAM recovery record")
	restore := flag.Bool("restore", false, "Restore a prior interrupted diagnostic's mixer record on the same boot")
	flag.Parse()
	result.Mode = *mode
	result.InternalClock = *clock
	defer func() {
		if value := recover(); value != nil {
			result.Error = fmt.Sprint(value)
		}
	}()
	check := func(err error) {
		if err != nil {
			panic(err)
		}
	}
	if os.Geteuid() != 0 || !platform.Detect().MU300 || *seconds < 1 || *seconds > 3 {
		panic("requires MU300, root and duration 1..3 seconds")
	}
	check(os.MkdirAll("/run/e5-sip", 0700))
	info, err := os.Lstat("/run/e5-sip")
	check(err)
	if !info.IsDir() || info.Mode().Perm()&0077 != 0 || info.Sys().(*syscall.Stat_t).Uid != 0 {
		panic("diagnostic run directory is not private to root")
	}
	lock, err := os.OpenFile("/run/e5-sip/media.lock", os.O_CREATE|os.O_RDWR, 0600)
	check(err)
	defer lock.Close()
	check(syscall.Flock(int(lock.Fd()), syscall.LOCK_EX|syscall.LOCK_NB))
	bootID, err := os.ReadFile("/proc/sys/kernel/random/boot_id")
	check(err)
	if *restore {
		raw, e := os.ReadFile(*journalPath)
		check(e)
		var journal routeJournal
		check(json.Unmarshal(raw, &journal))
		check(journal.restore(*journalPath, string(bootID), voicepcm.MU300Mixer))
		return result
	}
	capabilities := mu300audio.Inspect(os.DirFS("/"))
	if len(capabilities.Regions) != 2 || !capabilities.Regions[0].Reserved || !capabilities.Regions[1].Reserved {
		panic("MU300 audio DDR is not reserved")
	}
	pcmMode := *mode
	if pcmMode == "duplex" {
		if !*hostless || !*clock {
			panic("duplex trial requires hostless and internal-clock")
		}
		pcmMode = "uplink"
	}
	geometry, err := voicepcm.MU300PCMGeometry(pcmMode)
	check(err)
	result.Geometry = geometry
	table, err := os.ReadFile("/proc/asound/pcm")
	check(err)
	card := -1
	for _, line := range strings.Split(string(table), "\n") {
		parts := strings.Split(line, ":")
		if len(parts) < 2 {
			continue
		}
		fields := strings.Fields(parts[1])
		if len(fields) == 0 || fields[0] != geometry.Endpoint {
			continue
		}
		v, e := strconv.Atoi(strings.Split(strings.TrimSpace(parts[0]), "-")[0])
		check(e)
		if card != -1 {
			panic("ambiguous PCM card")
		}
		card = v
	}
	if card < 0 {
		panic("PCM endpoint unavailable")
	}
	if *mode == "duplex" {
		check(samePCMCard(string(table), card, "FE_ST_VOICE", "FE_ST_DUMP"))
	}
	journal := routeJournal{Card: card, BootID: string(bootID)}
	if !filepath.IsAbs(*journalPath) {
		panic("journal must be an absolute RAM path")
	}
	f, e := os.OpenFile(*journalPath, os.O_WRONLY|os.O_CREATE|os.O_EXCL, 0600)
	check(e)
	check(f.Close())
	defer func() {
		if e := journal.restore(*journalPath, string(bootID), voicepcm.MU300Mixer); e != nil {
			result.RestoreErrors = append(result.RestoreErrors, e.Error())
		}
	}()
	set := func(name, value string) {
		raw, e := voicepcm.MU300Mixer(card, name, "")
		check(e)
		_, previous, ok := strings.Cut(raw, ": values=")
		if !ok {
			panic("mixer readback unavailable")
		}
		journal.Controls = append(journal.Controls, saved{name, strings.TrimSpace(previous)})
		check(journal.save(*journalPath)) // before a write that may partially apply and fail
		_, e = voicepcm.MU300Mixer(card, name, value)
		check(e)
	}
	set("agdsp_access_en", "1")
	if *clock {
		set("VBC_IIS_MASTER_ENALBE", "enable")
		set("VBC_IIS_MST_SEL_0_TYPE", "VBC_MASTER_INTERNAL")
		set("VBC_IIS_MST_SEL_1_TYPE", "VBC_MASTER_INTERNAL")
	}
	switch *mode {
	case "normal":
		set("S_NORMAL_AP01_P_CODEC SWITCH", "1")
	case "uplink":
		set("VBC_DSP_VOICE_PCM_PLAY_MODE", "VOICE_PCM_PLAY_UPLINK_ONLY")
		set("S_VOICE_PCM_P SWITCH", "1")
	case "duplex":
		set("VBC_DSP_VOICE_PCM_PLAY_MODE", "VOICE_PCM_PLAY_UPLINK_ONLY")
		set("VBC_DUMP_POS", "DUMP_POS_DAC1_E")
		set("S_VBC_DUMP SWITCH", "1")
	case "dump":
		set("VBC_DUMP_POS", "DUMP_POS_DAC1_E")
		set("S_VBC_DUMP SWITCH", "1")
	case "direct-downlink":
		set("VBC_DSP_VOICE_CAPTURE_TYPE", "VOICE_CAPTURE_DOWNLINK")
		set("S_VOICE_CAP_C SWITCH", "1")
	}
	if *hostless {
		// Upstream keeps BOTH AP taps routed for the hostless call scene,
		// even when only one is being measured in this diagnostic.
		set("S_VOICE_PCM_P SWITCH", "1")
		set("S_VOICE_CAP_C SWITCH", "1")
		set("S_VOICE_P_CODEC SWITCH", "1")
		set("S_VOICE_C_CODEC SWITCH", "1")
		main, e := voicepcm.OpenHostlessVoice()
		check(e)
		defer func() {
			if e := main.Close(); e != nil {
				result.RestoreErrors = append(result.RestoreErrors, e.Error())
			}
		}()
		// The measured upstream order repeats the IIS settings AFTER both
		// main directions enter RUNNING; do not infer DSP state from cached
		// mixer readback alone. Repeated writes remain in the undo journal.
		if *clock {
			set("VBC_IIS_MASTER_ENALBE", "enable")
			set("VBC_IIS_MST_SEL_0_TYPE", "VBC_MASTER_INTERNAL")
			set("VBC_IIS_MST_SEL_1_TYPE", "VBC_MASTER_INTERNAL")
		}
	}
	if *mode == "duplex" {
		result.Streams, err = probeDuplex(*seconds)
		check(err)
		return result
	}
	p, err := voicepcm.OpenMU300PCM(*mode)
	check(err)
	defer func() {
		if e := p.Close(); e != nil {
			result.RestoreErrors = append(result.RestoreErrors, e.Error())
		}
	}()
	if geometry.Capture {
		check(p.Start())
	}
	start := time.Now()
	frames := 0
	target := int(geometry.Rate) * (*seconds)
	observe := func() {
		o := observation{Frames: frames, ElapsedMS: time.Since(start).Milliseconds()}
		if status, e := p.Status(); e == nil {
			o.Status = &status
		}
		result.Observations = append(result.Observations, o)
	}
	observe()
	for frames < target {
		n := int(geometry.Period)
		if target-frames < n {
			n = target - frames
		}
		buffer := make([]int16, n*int(geometry.Channels)) // silence for playback; capture is discarded
		for len(buffer) > 0 {
			transferred, e := p.Transfer(buffer)
			frames += transferred
			observe()
			check(e)
			buffer = buffer[transferred*int(geometry.Channels):]
		}
	}
	return result
}

func main() {
	// A wedged ioctl must not leave a diagnostic holding PCM indefinitely.
	// The outer trial owns persistent route recovery on forced termination.
	time.AfterFunc(15*time.Second, func() {
		fmt.Fprintln(os.Stderr, "MU300 diagnostic watchdog; outer trial must restore mixer journal")
		os.Exit(124)
	})
	result := run()
	_ = json.NewEncoder(os.Stdout).Encode(result)
	if result.Error != "" || len(result.RestoreErrors) > 0 {
		os.Exit(1)
	}
}
