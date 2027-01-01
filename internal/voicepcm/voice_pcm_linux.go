//go:build linux && (arm64 || amd64)

// SPDX-License-Identifier: GPL-3.0-only
// Adapted from kanoqwq/magisk-zte-mu5358-sip-dialer at 2417a46e797ceb93afb4b4735e05c728820cc18a,
// src/sipserver/alsa.go. See ORIGIN.json. This is the reference PCM writer,
// not a replacement AT owner or an Android audio-service port.
package voicepcm

import (
	"bufio"
	"errors"
	"fmt"
	"io"
	"log"
	"os"
	"runtime"
	"strconv"
	"strings"
	"syscall"
	"unsafe"
)

func logf(format string, args ...any) { log.Printf(format, args...) }

const (
	// Default worker input rate for narrowband callers.
	callRate         = 8000
	callFrameSamples = 160

	// What the voice PCM endpoint actually runs at. These are not a guess and
	// not our preference — they are the vendor's own numbers for this endpoint:
	//
	//   <app_scene name="AUDIO_APP_SCENE_INCALL_MUSIC" type="out" device="18"
	//              fe="FE_ST_VOICE_PCM_P" channels="1" rate="16000"
	//              period_size="640" period_count="2" start_threshold="1280"/>
	//
	// Asking for 8 kHz / 160-frame periods instead was the bug behind "my voice
	// went through but garbled": we supplied half the samples the DSP consumed,
	// so the caller's speech came out stretched, muffled and gapped, and the
	// vocoder had nothing intelligible to send onward.
	alsaRate           = 16000
	alsaChannels       = 1
	alsaPeriodFrames   = 640 // 40 ms at 16 kHz
	alsaPeriods        = 2
	alsaStartThreshold = 1280
)

// ─── kernel structures (include/uapi/sound/asound.h) ─────────────────────

type sndMask struct {
	Bits [8]uint32
}

// sndInterval's last word is the openmin/openmax/integer/empty bitfield.
type sndInterval struct {
	Min, Max uint32
	Flags    uint32
}

const (
	intervalOpenMin = 1 << 0
	intervalOpenMax = 1 << 1
	intervalInteger = 1 << 2
	intervalEmpty   = 1 << 3
)

type sndPcmHwParams struct {
	Flags     uint32
	Masks     [3]sndMask // ACCESS, FORMAT, SUBFORMAT
	Mres      [5]sndMask
	Intervals [12]sndInterval
	Ires      [9]sndInterval
	Rmask     uint32
	Cmask     uint32
	Info      uint32
	Msbits    uint32
	RateNum   uint32
	RateDen   uint32
	FifoSize  uint64
	Reserved  [64]byte
}

type sndPcmSwParams struct {
	TstampMode       int32
	PeriodStep       uint32
	SleepMin         uint32
	_                uint32 // pad so the uframes below are 8-aligned
	AvailMin         uint64
	XferAlign        uint64
	StartThreshold   uint64
	StopThreshold    uint64
	SilenceThreshold uint64
	SilenceSize      uint64
	Boundary         uint64
	Proto            uint32
	TstampType       uint32
	Reserved         [56]byte
}

type sndXferi struct {
	Result int64
	Buf    uintptr
	Frames uint64
}

// Parameter numbering. Masks start at 0, intervals at 8, so an interval's index
// into Intervals[] is its parameter number minus 8.
const (
	paramAccess    = 0
	paramFormat    = 1
	paramSubformat = 2

	paramChannels   = 10 - 8
	paramRate       = 11 - 8
	paramPeriodSize = 13 - 8
	paramPeriods    = 15 - 8
	paramBufferSize = 17 - 8
)

const (
	accessRWInterleaved = 3
	formatS16LE         = 2
	subformatStd        = 0
)

func ioc(dir, typ, nr, size uintptr) uintptr {
	return dir<<30 | size<<16 | typ<<8 | nr
}

var (
	iocHwParams = ioc(3, 'A', 0x11, unsafe.Sizeof(sndPcmHwParams{}))
	iocSwParams = ioc(3, 'A', 0x13, unsafe.Sizeof(sndPcmSwParams{}))
	iocPrepare  = ioc(0, 'A', 0x40, 0)
	iocStart    = ioc(0, 'A', 0x42, 0)
	iocDrop     = ioc(0, 'A', 0x43, 0)
	iocWriteI   = ioc(1, 'A', 0x50, unsafe.Sizeof(sndXferi{}))
)

// ─── the writer ──────────────────────────────────────────────────────────

// VoiceInject writes PCM into the call's uplink.
type VoiceInject struct {
	file       *os.File
	devicePath string
	xruns      int
	control    func(uintptr, unsafe.Pointer) error

	// What the driver actually granted, as opposed to what we asked for.
	rate         uint32
	channels     uint32
	periodFrames uint32

	// Rate-conversion state and the part-period remainder between writes.
	inputRate  uint32
	phase      float64
	lastSample int16
	convBuf    []int16
	pending    []int16
}

// XRuns counts stream restarts, which distinguishes "silent because it broke"
// from "silent because nobody spoke".
func (v *VoiceInject) XRuns() int { return v.xruns }

const voicePCMName = "FE_ST_VOICE_PCM_P"

// detectVoicePCMDevice resolves the named Unisoc front end to the actual ALSA
// character device. /proc/asound/pcm reflects what this kernel registered, so
// it remains correct when vendor XML numbering is stale or one-based.
func detectVoicePCMDevice() (string, error) {
	f, err := os.Open("/proc/asound/pcm")
	if err != nil {
		return "", fmt.Errorf("read ALSA PCM table: %w", err)
	}
	defer f.Close()
	return parseVoicePCMDevice(f)
}

func parseVoicePCMDevice(r *os.File) (string, error) {
	return parseVoicePCMScanner(bufio.NewScanner(r))
}

func parseVoicePCMScanner(scanner *bufio.Scanner) (string, error) {
	return parsePCMScanner(scanner, voicePCMName, "playback", "p")
}

func parsePCMScanner(scanner *bufio.Scanner, endpoint, direction, suffix string) (string, error) {
	devicePath := ""
	for scanner.Scan() {
		line := scanner.Text()
		fields := strings.SplitN(line, ":", 3)
		if len(fields) != 3 || !strings.Contains(fields[2], direction) {
			continue
		}
		names := strings.Fields(fields[1])
		if len(names) == 0 || names[0] != endpoint {
			continue
		}
		id := strings.TrimSpace(fields[0])
		parts := strings.SplitN(id, "-", 2)
		if len(parts) != 2 {
			continue
		}
		card, cardErr := strconv.Atoi(parts[0])
		device, deviceErr := strconv.Atoi(parts[1])
		if cardErr == nil && deviceErr == nil && card >= 0 && device >= 0 {
			if devicePath != "" {
				return "", fmt.Errorf("ambiguous %s %s endpoint", endpoint, direction)
			}
			devicePath = fmt.Sprintf("/dev/snd/pcmC%dD%d%s", card, device, suffix)
		}
	}
	if err := scanner.Err(); err != nil {
		return "", fmt.Errorf("scan ALSA PCM table: %w", err)
	}
	if devicePath != "" {
		return devicePath, nil
	}
	return "", fmt.Errorf("%s %s endpoint not found in /proc/asound/pcm", endpoint, direction)
}

// OpenVoiceInject prepares the voice PCM device for playback.
func OpenVoiceInject() (*VoiceInject, error) {
	return OpenVoiceInjectAt(callRate)
}

func OpenVoiceInjectAt(inputRate uint32) (*VoiceInject, error) {
	// Sanity-check the layouts before trusting them to an ioctl; a mismatch here
	// only shows up as a bare EINVAL.
	if got := unsafe.Sizeof(sndPcmHwParams{}); got != 608 {
		return nil, fmt.Errorf("snd_pcm_hw_params is %d bytes, kernel expects 608", got)
	}
	if got := unsafe.Sizeof(sndPcmSwParams{}); got != 136 {
		return nil, fmt.Errorf("snd_pcm_sw_params is %d bytes, kernel expects 136", got)
	}

	devicePath, err := detectVoicePCMDevice()
	if err != nil {
		return nil, err
	}
	f, err := os.OpenFile(devicePath, os.O_RDWR, 0)
	if err != nil {
		return nil, fmt.Errorf("open %s: %w", devicePath, err)
	}
	v := &VoiceInject{file: f, devicePath: devicePath, inputRate: inputRate}
	if err := v.configure(); err != nil {
		f.Close()
		return nil, err
	}
	return v, nil
}

func (v *VoiceInject) ioctl(req uintptr, arg unsafe.Pointer) error {
	if v.control != nil {
		return v.control(req, arg)
	}
	_, _, errno := syscall.Syscall(syscall.SYS_IOCTL, v.file.Fd(), req, uintptr(arg))
	if errno != 0 {
		return errno
	}
	return nil
}

func (v *VoiceInject) configure() error {
	var hw sndPcmHwParams

	// Start permissive — every mask bit set and every interval unbounded — then
	// pin the few values we care about and let the kernel refine the rest. This
	// is what tinyalsa does, and the kernel rejects anything less.
	for i := range hw.Masks {
		for j := range hw.Masks[i].Bits {
			hw.Masks[i].Bits[j] = 0xFFFFFFFF
		}
	}
	for i := range hw.Mres {
		for j := range hw.Mres[i].Bits {
			hw.Mres[i].Bits[j] = 0xFFFFFFFF
		}
	}
	for i := range hw.Intervals {
		hw.Intervals[i] = sndInterval{Min: 0, Max: 0xFFFFFFFF}
	}
	hw.Rmask = 0xFFFFFFFF
	hw.Info = 0xFFFFFFFF

	setMask(&hw.Masks[paramAccess], accessRWInterleaved)
	setMask(&hw.Masks[paramFormat], formatS16LE)
	setMask(&hw.Masks[paramSubformat], subformatStd)
	setInterval(&hw.Intervals[paramChannels], alsaChannels)
	setInterval(&hw.Intervals[paramRate], alsaRate)
	setInterval(&hw.Intervals[paramPeriodSize], alsaPeriodFrames)
	setInterval(&hw.Intervals[paramPeriods], alsaPeriods)

	if err := v.ioctl(iocHwParams, unsafe.Pointer(&hw)); err != nil {
		return fmt.Errorf("HW_PARAMS (rate=%d ch=%d period=%d): %w",
			alsaRate, alsaChannels, alsaPeriodFrames, err)
	}

	// Read back what the driver actually chose. HW_PARAMS refines the struct in
	// place, and asking for a value is not the same as getting it — the kernel is
	// free to snap any interval to what the hardware supports. Not reading this
	// back is what hid the real bug: we fed 8 kHz mono into a stream running at
	// some other rate, so the DSP consumed faster than we supplied and stretched
	// the caller's voice into a slow, muffled smear with gaps between periods.
	v.rate = pointOf(hw.Intervals[paramRate], alsaRate)
	v.channels = pointOf(hw.Intervals[paramChannels], alsaChannels)
	v.periodFrames = pointOf(hw.Intervals[paramPeriodSize], alsaPeriodFrames)

	bufferFrames := uint64(hw.Intervals[paramBufferSize].Max)
	if bufferFrames == 0 || bufferFrames == 0xFFFFFFFF {
		bufferFrames = uint64(v.periodFrames) * alsaPeriods
	}

	sw := sndPcmSwParams{
		PeriodStep: 1,
		AvailMin:   uint64(v.periodFrames),
		// Start as soon as one period is queued; waiting for a full buffer would
		// add audible latency to a live call.
		StartThreshold: alsaStartThreshold,
		StopThreshold:  bufferFrames,
		XferAlign:      1,
	}
	// boundary must be a power-of-two multiple of the buffer size.
	sw.Boundary = bufferFrames
	for sw.Boundary*2 < (uint64(1) << 60) {
		sw.Boundary *= 2
	}
	if err := v.ioctl(iocSwParams, unsafe.Pointer(&sw)); err != nil {
		return fmt.Errorf("SW_PARAMS: %w", err)
	}
	if err := v.ioctl(iocPrepare, nil); err != nil {
		return fmt.Errorf("PREPARE: %w", err)
	}
	// Prime and start explicitly. A prepared stream is not a running one, and
	// writing into one that never started returned EIO on the first period —
	// which looked like a dead device and made the pump give up on the call.
	if err := v.prime(); err != nil {
		return fmt.Errorf("priming: %w", err)
	}
	if v.rate != alsaRate || v.channels != alsaChannels {
		logf("voice inject: driver chose %d Hz / %d ch, not the requested %d/%d — "+
			"resampling the 8 kHz call audio to match",
			v.rate, v.channels, alsaRate, alsaChannels)
	}
	logf("voice inject: %s ready (%d Hz, %d ch, %d-frame periods, buffer %d)",
		v.devicePath, v.rate, v.channels, v.periodFrames, bufferFrames)
	return nil
}

// prime queues a period of silence and starts the stream, so the first real
// write lands on a running device.
func (v *VoiceInject) prime() error {
	// Fill the whole buffer, not one period: the vendor's start threshold is the
	// full 1280 frames, so a single period would sit there unstarted.
	silence := make([]int16, int(v.periodFrames)*int(v.channels))
	for i := 0; i < alsaPeriods; i++ {
		if err := v.transfer(silence); err != nil {
			return err
		}
	}
	// START is harmless if the write already triggered it via start_threshold.
	if err := v.ioctl(iocStart, nil); err != nil && err != syscall.EBADFD {
		return err
	}
	return nil
}

// Write queues 16-bit mono PCM at the configured input rate. Any length is accepted: the
// samples are converted to the device's actual rate and channel count, then handed
// over a whole period at a time, because that is the only unit the device takes.
func (v *VoiceInject) Write(pcm []int16) (bool, error) {
	if len(pcm) == 0 {
		return false, nil
	}
	v.pending = append(v.pending, v.convert(pcm)...)

	stride := int(v.periodFrames) * int(v.channels)
	wrote := false
	for len(v.pending) >= stride {
		periodWritten, err := v.writePeriod(v.pending[:stride])
		if err != nil {
			// Drop the backlog rather than replay stale audio into a live call.
			v.pending = v.pending[:0]
			return wrote, err
		}
		wrote = wrote || periodWritten
		v.pending = v.pending[stride:]
	}
	// Keep the slice from creeping forward forever.
	if len(v.pending) == 0 {
		v.pending = v.pending[:0]
	}
	return wrote, nil
}

// convert resamples mono PCM to the device's rate and duplicates it across the
// device's channels. Linear interpolation is plenty at these rates, and the phase
// carries across calls so consecutive 20 ms frames join without a click.
func (v *VoiceInject) convert(pcm []int16) []int16 {
	inputRate := v.inputRate
	if inputRate == 0 {
		inputRate = callRate
	}
	if v.rate == inputRate && v.channels == 1 {
		return pcm
	}
	step := float64(inputRate) / float64(v.rate)
	ch := int(v.channels)
	out := v.convBuf[:0]
	for v.phase < float64(len(pcm)) {
		i := int(v.phase)
		frac := v.phase - float64(i)
		a := v.lastSample
		if i >= 0 && i < len(pcm) {
			a = pcm[i]
		}
		b := pcm[len(pcm)-1]
		if i+1 < len(pcm) {
			b = pcm[i+1]
		}
		s := int16(float64(a) + (float64(b)-float64(a))*frac)
		for c := 0; c < ch; c++ {
			out = append(out, s)
		}
		v.phase += step
	}
	v.phase -= float64(len(pcm))
	v.lastSample = pcm[len(pcm)-1]
	v.convBuf = out
	return out
}

func (v *VoiceInject) writePeriod(frame []int16) (bool, error) {
	err := v.transfer(frame)
	switch err {
	case nil:
		return true, nil
	case syscall.EPIPE, syscall.EBADFD, syscall.ESTRPIPE, syscall.EIO:
		// The stream left RUNNING: underrun (EPIPE), bad state after an xrun
		// (EBADFD), suspended (ESTRPIPE), or the DSP threw it out (EIO). All are
		// recoverable and all happen here. Handling only EPIPE killed the uplink
		// fifteen seconds in; not handling EIO killed it immediately.
		v.xruns++
		if perr := v.ioctl(iocDrop, nil); perr != nil {
			return false, errors.Join(err, fmt.Errorf("playback recovery DROP: %w", perr))
		}
		if perr := v.ioctl(iocPrepare, nil); perr != nil {
			return false, fmt.Errorf("recovering from %v, PREPARE failed: %w", err, perr)
		}
		if perr := v.prime(); perr != nil {
			return false, fmt.Errorf("recovering from %v, priming failed: %w", err, perr)
		}
		return false, nil
	default:
		return false, err
	}
}

// WRITEI_FRAMES reports transferred frames in x.Result, separately from the
// ioctl's own return code. Never acknowledge an unread/unqueued tail as audio.
func (v *VoiceInject) transfer(frame []int16) error {
	if v.channels == 0 || len(frame) == 0 || len(frame)%int(v.channels) != 0 {
		return errors.New("invalid_playback_transfer_geometry")
	}
	interrupts := 0
	for len(frame) > 0 {
		frames := len(frame) / int(v.channels)
		x := sndXferi{Buf: uintptr(unsafe.Pointer(&frame[0])), Frames: uint64(frames)}
		err := v.ioctl(iocWriteI, unsafe.Pointer(&x))
		runtime.KeepAlive(frame)
		if err == nil && x.Result < 0 {
			err = syscall.Errno(-x.Result)
		}
		if errors.Is(err, syscall.EINTR) && interrupts < 3 {
			interrupts++
			continue
		}
		if err != nil {
			return err
		}
		if x.Result <= 0 || x.Result > int64(frames) {
			return io.ErrNoProgress
		}
		frame = frame[int(x.Result)*int(v.channels):]
	}
	return nil
}

func (v *VoiceInject) Close() {
	if v.file == nil {
		return
	}
	v.ioctl(iocDrop, nil)
	v.file.Close()
	v.file = nil
}

func setMask(m *sndMask, bit uint) {
	for i := range m.Bits {
		m.Bits[i] = 0
	}
	m.Bits[bit>>5] = 1 << (bit & 31)
}

func setInterval(iv *sndInterval, value uint32) {
	iv.Min = value
	iv.Max = value
	iv.Flags = intervalInteger
}

// pointOf reads a refined interval that HW_PARAMS should have collapsed to a
// single value, falling back to what we asked for if it did not.
func pointOf(iv sndInterval, fallback uint32) uint32 {
	if iv.Min != 0 && iv.Min != 0xFFFFFFFF {
		return iv.Min
	}
	if iv.Max != 0 && iv.Max != 0xFFFFFFFF {
		return iv.Max
	}
	return fallback
}
