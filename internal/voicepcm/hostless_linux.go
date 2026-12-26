//go:build linux && (arm64 || amd64)

// SPDX-License-Identifier: GPL-3.0-only
package voicepcm

import (
	"bufio"
	"bytes"
	"errors"
	"fmt"
	"os"
	"strconv"
	"strings"
	"syscall"
	"unsafe"
)

// HostlessVoice keeps the modem's main speech path running. It is distinct
// from the host voice injection and capture endpoints. The stock MU5358 HAL
// starts FE_ST_VOICE capture/playback at 8 kHz mono, 160 frames x 2, without
// transferring host samples. Routes must already belong to the caller.
type HostlessVoice struct{ streams []*hostlessPCM }

type hostlessPCM struct {
	control func(uintptr, unsafe.Pointer) error
	close   func() error
	started bool
}

func mainVoiceCard(table []byte) (int, error) {
	path, err := parsePCMScanner(bufio.NewScanner(bytes.NewReader(table)), "FE_ST_VOICE", "capture", "c")
	if err != nil {
		return 0, err
	}
	card, err := strconv.Atoi(strings.Split(strings.TrimPrefix(path, "/dev/snd/pcmC"), "D")[0])
	return card, err
}

func OpenHostlessVoice() (*HostlessVoice, error) {
	table, err := os.ReadFile("/proc/asound/pcm")
	if err != nil {
		return nil, err
	}
	return openHostlessVoice(table, func(path string) (*hostlessPCM, error) {
		f, err := os.OpenFile(path, os.O_RDWR, 0)
		if err != nil {
			return nil, err
		}
		return &hostlessPCM{close: f.Close, control: func(request uintptr, pointer unsafe.Pointer) error {
			_, _, errno := syscall.Syscall(syscall.SYS_IOCTL, f.Fd(), request, uintptr(pointer))
			if errno != 0 {
				return errno
			}
			return nil
		}}, nil
	})
}

func openHostlessVoice(table []byte, open func(string) (*hostlessPCM, error)) (*HostlessVoice, error) {
	paths := make([]string, 0, 2)
	for _, direction := range []struct{ name, suffix string }{{"capture", "c"}, {"playback", "p"}} {
		path, err := parsePCMScanner(bufio.NewScanner(bytes.NewReader(table)), "FE_ST_VOICE", direction.name, direction.suffix)
		if err != nil {
			return nil, err
		}
		paths = append(paths, path)
	}
	if paths[0][:len(paths[0])-1] != paths[1][:len(paths[1])-1] {
		return nil, errors.New("main_voice_duplex_device_mismatch")
	}
	h := &HostlessVoice{}
	fail := func(err error) (*HostlessVoice, error) { return nil, errors.Join(err, h.Close()) }
	for _, path := range paths {
		p, err := open(path)
		if err != nil {
			return fail(fmt.Errorf("open main voice: %w", err))
		}
		h.streams = append(h.streams, p)
		if err := p.prepare(); err != nil {
			return fail(fmt.Errorf("prepare main voice: %w", err))
		}
	}
	for _, p := range h.streams {
		if err := p.control(iocStart, nil); err != nil {
			return fail(fmt.Errorf("start main voice: %w", err))
		}
		p.started = true
	}
	return h, nil
}

func (p *hostlessPCM) prepare() error {
	if unsafe.Sizeof(sndPcmHwParams{}) != 608 || unsafe.Sizeof(sndPcmSwParams{}) != 136 {
		return errors.New("unsupported_main_voice_pcm_abi")
	}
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
	geometry := map[int]uint32{paramChannels: 1, paramRate: 8000, paramPeriodSize: 160, paramPeriods: 2, paramBufferSize: 320}
	for index, value := range geometry {
		setInterval(&hw.Intervals[index], value)
	}
	if err := p.control(iocHwParams, unsafe.Pointer(&hw)); err != nil {
		return err
	}
	for index, value := range geometry {
		v := hw.Intervals[index]
		if v.Min != value || v.Max != value || v.Flags&(intervalOpenMin|intervalOpenMax|intervalEmpty) != 0 {
			return errors.New("main_voice_geometry_changed")
		}
	}
	sw := sndPcmSwParams{PeriodStep: 1, AvailMin: 160, XferAlign: 1, StartThreshold: 1, Boundary: 320}
	for sw.Boundary*2 < uint64(1)<<60 {
		sw.Boundary *= 2
	}
	// Resolve the kernel's actual boundary first. SW_PARAMS returns it and
	// ignores the caller's input boundary. Hostless speech carries no AP
	// buffer data, so a smaller sentinel fails START with empty-playback EPIPE.
	sw.StopThreshold = sw.Boundary
	if err := p.control(iocSwParams, unsafe.Pointer(&sw)); err != nil {
		return err
	}
	if sw.Boundary <= 320 || sw.Boundary%320 != 0 {
		return errors.New("invalid_main_voice_kernel_boundary")
	}
	boundary := sw.Boundary
	sw.StopThreshold = boundary
	if err := p.control(iocSwParams, unsafe.Pointer(&sw)); err != nil {
		return err
	}
	if sw.Boundary != boundary {
		return errors.New("main_voice_kernel_boundary_changed")
	}
	return p.control(iocPrepare, nil)
}

func (h *HostlessVoice) Close() error {
	var result error
	for i := len(h.streams) - 1; i >= 0; i-- {
		p := h.streams[i]
		if p.started {
			result = errors.Join(result, p.control(iocDrop, nil))
			p.started = false
		}
		result = errors.Join(result, p.close())
	}
	h.streams = nil
	return result
}
