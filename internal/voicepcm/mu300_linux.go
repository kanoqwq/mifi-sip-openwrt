//go:build linux && (arm64 || amd64)

// SPDX-License-Identifier: GPL-3.0-only
package voicepcm

import (
	"bufio"
	"errors"
	"fmt"
	"os"
	"runtime"
	"syscall"
	"unsafe"
)

// MU300Geometry describes the upstream measured UMS9620 endpoints. These are
// independent from Pro's profile; an opened endpoint is not voice acceptance.
type MU300Geometry struct {
	Endpoint                        string `json:"endpoint"`
	Capture                         bool   `json:"capture"`
	Rate, Channels, Period, Periods uint32
}

func MU300PCMGeometry(mode string) (MU300Geometry, error) {
	switch mode {
	case "normal":
		return MU300Geometry{"FE_ST_NORMAL_AP01", false, 48000, 2, 960, 4}, nil
	case "uplink":
		return MU300Geometry{"FE_ST_VOICE_PCM_P", false, 16000, 1, 640, 2}, nil
	case "dump":
		return MU300Geometry{"FE_ST_DUMP", true, 48000, 2, 960, 4}, nil
	case "direct-downlink":
		return MU300Geometry{"FE_ST_VOICE_C", true, 8000, 1, 960, 2}, nil
	}
	return MU300Geometry{}, errors.New("invalid_mu300_pcm_mode")
}

type PCMStatus struct {
	State                              int32 `json:"state"`
	_                                  int32
	TriggerTime, Time                  [2]int64
	Application, Hardware              uint64
	Delay                              int64
	Available, AvailableMax, Overrange uint64
	SuspendedState                     int32
	AudioTimestampData                 uint32
	AudioTimestamp, DriverTimestamp    [2]int64
	AudioTimestampAccuracy             uint32
	_                                  [20]byte
}

type MU300PCM struct {
	Geometry MU300Geometry
	control  func(uintptr, unsafe.Pointer) error
	close    func() error
}

func OpenMU300PCM(mode string) (*MU300PCM, error) {
	g, err := MU300PCMGeometry(mode)
	if err != nil {
		return nil, err
	}
	table, err := os.Open("/proc/asound/pcm")
	if err != nil {
		return nil, err
	}
	direction, suffix := "playback", "p"
	if g.Capture {
		direction, suffix = "capture", "c"
	}
	path, err := parsePCMScanner(bufio.NewScanner(table), g.Endpoint, direction, suffix)
	table.Close()
	if err != nil {
		return nil, err
	}
	f, err := os.OpenFile(path, os.O_RDWR, 0)
	if err != nil {
		return nil, err
	}
	p := &MU300PCM{Geometry: g, close: f.Close, control: func(req uintptr, arg unsafe.Pointer) error {
		_, _, errno := syscall.Syscall(syscall.SYS_IOCTL, f.Fd(), req, uintptr(arg))
		if errno != 0 {
			return errno
		}
		return nil
	}}
	if err = p.configure(); err != nil {
		f.Close()
		return nil, err
	}
	return p, nil
}

func (p *MU300PCM) configure() error {
	if unsafe.Sizeof(sndPcmHwParams{}) != 608 || unsafe.Sizeof(sndPcmSwParams{}) != 136 || unsafe.Sizeof(PCMStatus{}) != 152 {
		return errors.New("unsupported_mu300_pcm_uapi")
	}
	g := p.Geometry
	var hw sndPcmHwParams
	for i := range hw.Masks {
		for j := range hw.Masks[i].Bits {
			hw.Masks[i].Bits[j] = ^uint32(0)
		}
	}
	for i := range hw.Intervals {
		hw.Intervals[i] = sndInterval{Max: ^uint32(0)}
	}
	hw.Rmask, hw.Info = ^uint32(0), ^uint32(0)
	setMask(&hw.Masks[paramAccess], accessRWInterleaved)
	setMask(&hw.Masks[paramFormat], formatS16LE)
	setMask(&hw.Masks[paramSubformat], subformatStd)
	wanted := map[int]uint32{paramChannels: g.Channels, paramRate: g.Rate, paramPeriodSize: g.Period, paramPeriods: g.Periods, paramBufferSize: g.Period * g.Periods}
	for i, v := range wanted {
		setInterval(&hw.Intervals[i], v)
	}
	if err := p.control(iocHwParams, unsafe.Pointer(&hw)); err != nil {
		return fmt.Errorf("MU300 HW_PARAMS: %w", err)
	}
	for i, want := range wanted {
		got := hw.Intervals[i]
		if got.Min != want || got.Max != want || got.Flags&(intervalOpenMin|intervalOpenMax|intervalEmpty) != 0 {
			return errors.New("mu300_pcm_geometry_changed")
		}
	}
	for i, want := range []uint32{accessRWInterleaved, formatS16LE, subformatStd} {
		if hw.Masks[i].Bits[0] != 1<<want {
			return errors.New("mu300_pcm_format_changed")
		}
		for _, v := range hw.Masks[i].Bits[1:] {
			if v != 0 {
				return errors.New("mu300_pcm_format_changed")
			}
		}
	}
	buffer := uint64(g.Period * g.Periods)
	sw := sndPcmSwParams{PeriodStep: 1, AvailMin: uint64(g.Period), XferAlign: 1, StartThreshold: buffer, StopThreshold: buffer, Boundary: buffer}
	if g.Capture {
		sw.StartThreshold = 1
	}
	for sw.Boundary*2 < 1<<60 {
		sw.Boundary *= 2
	}
	if err := p.control(iocSwParams, unsafe.Pointer(&sw)); err != nil {
		return fmt.Errorf("MU300 SW_PARAMS: %w", err)
	}
	return p.control(iocPrepare, nil)
}

func (p *MU300PCM) Start() error { return p.control(iocStart, nil) }
func (p *MU300PCM) Status() (PCMStatus, error) {
	var status PCMStatus
	err := p.control(ioc(2, 'A', 0x20, unsafe.Sizeof(status)), unsafe.Pointer(&status))
	return status, err
}

// Transfer returns frames, never samples or an unfilled buffer tail. Keep the
// original EIO/XRUN; a diagnostic must not restart the stream and hide failure.
func (p *MU300PCM) Transfer(samples []int16) (int, error) {
	channels := int(p.Geometry.Channels)
	if len(samples) == 0 || len(samples)%channels != 0 {
		return 0, errors.New("invalid_mu300_pcm_frame")
	}
	frames := len(samples) / channels
	x := sndXferi{Buf: uintptr(unsafe.Pointer(&samples[0])), Frames: uint64(frames)}
	req := iocWriteI
	if p.Geometry.Capture {
		req = iocReadI
	}
	err := p.control(req, unsafe.Pointer(&x))
	runtime.KeepAlive(samples)
	if err == nil && x.Result < 0 {
		err = syscall.Errno(-x.Result)
	}
	if err != nil {
		return 0, err
	}
	if x.Result <= 0 || x.Result > int64(frames) {
		return 0, errors.New("invalid_mu300_pcm_transfer_count")
	}
	return int(x.Result), nil
}

func (p *MU300PCM) Close() error {
	if p.close == nil {
		return nil
	}
	err := p.control(iocDrop, nil)
	closed := p.close()
	p.close = nil
	return errors.Join(err, closed)
}
