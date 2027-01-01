//go:build linux && (arm64 || amd64)

// SPDX-License-Identifier: GPL-3.0-only
package voicepcm

import (
	"bufio"
	"errors"
	"fmt"
	"io"
	"os"
	"runtime"
	"syscall"
	"time"
	"unsafe"

	"golang.org/x/sys/unix"
)

var iocReadI = ioc(2, 'A', 0x51, unsafe.Sizeof(sndXferi{}))

// VoiceCapture separates PREPARE from START. Android's HAL selects its DSP
// parameters between these phases; a recorder that immediately starts reading
// cannot provide that boundary to the gateway.
type VoiceCapture struct {
	rate    uint32
	file    *os.File
	control func(uintptr, unsafe.Pointer) error
	started bool
	wait    func() error
}

// WaitForSamples uses ALSA's readiness event rather than its blocking read
// timeout. Before answer the baseband may not have supplied a media stream yet;
// that absence is not an XRUN and must not repeatedly DROP/START the DSP queue.
// The owning worker is terminated when the call ends, including while in poll.
func (c *VoiceCapture) WaitForSamples() error {
	if err := syscall.SetNonblock(int(c.file.Fd()), true); err != nil {
		return err
	}
	c.wait = func() error {
		fds := []unix.PollFd{{Fd: int32(c.file.Fd()), Events: unix.POLLIN}}
		for {
			_, err := unix.Poll(fds, -1)
			if errors.Is(err, syscall.EINTR) {
				continue
			}
			if err != nil {
				return err
			}
			if fds[0].Revents&unix.POLLNVAL != 0 {
				return syscall.EBADF
			}
			if fds[0].Revents&(unix.POLLIN|unix.POLLERR|unix.POLLHUP) != 0 {
				return nil // READI reports genuine XRUN/error states below.
			}
		}
	}
	return nil
}

// WaitForReadiness waits until the PCM device is ready or cancelFd becomes
// readable/closed, without polling timers or restarting the DSP.
func (c *VoiceCapture) WaitForReadiness(cancelFd int) (bool, error) {
	if c.file == nil {
		return false, nil
	}
	fds := []unix.PollFd{
		{Fd: int32(c.file.Fd()), Events: unix.POLLIN},
		{Fd: int32(cancelFd), Events: unix.POLLIN},
	}
	for {
		_, err := unix.Poll(fds, -1)
		if errors.Is(err, syscall.EINTR) {
			continue
		}
		if err != nil {
			return false, err
		}
		if fds[0].Revents&unix.POLLNVAL != 0 {
			return false, syscall.EBADF
		}
		if fds[0].Revents&(unix.POLLIN|unix.POLLERR|unix.POLLHUP) != 0 {
			return false, nil
		}
		if fds[1].Revents != 0 {
			return true, nil
		}
	}
}

// ProbeRead performs a single bounded capture read without XRUN/EIO retry
// loops so wideband fallback can recover well within the gateway's startup
// timeout when a driver accepts HW_PARAMS/START but never transfers frames.
func (c *VoiceCapture) ProbeRead(samples []int16, timeout time.Duration) (int, error) {
	if !c.started {
		return 0, errors.New("capture_not_started")
	}
	if len(samples) == 0 {
		return 0, nil
	}
	if c.file == nil {
		for {
			x := sndXferi{Buf: uintptr(unsafe.Pointer(&samples[0])), Frames: uint64(len(samples))}
			err := c.control(iocReadI, unsafe.Pointer(&x))
			runtime.KeepAlive(samples)
			if err == nil && x.Result < 0 {
				err = syscall.Errno(-x.Result)
			}
			if errors.Is(err, syscall.EINTR) {
				continue
			}
			if err != nil {
				return 0, err
			}
			if x.Result <= 0 || x.Result > int64(len(samples)) {
				return 0, io.ErrNoProgress
			}
			return int(x.Result), nil
		}
	}
	fd := int(c.file.Fd())
	if c.wait == nil {
		if err := syscall.SetNonblock(fd, true); err != nil {
			return 0, err
		}
		defer syscall.SetNonblock(fd, false)
	}
	deadline := time.Now().Add(timeout)
	fds := []unix.PollFd{{Fd: int32(fd), Events: unix.POLLIN}}
	for {
		remaining := time.Until(deadline)
		if remaining <= 0 {
			return 0, syscall.ETIMEDOUT
		}
		ms := int(remaining.Milliseconds())
		if ms <= 0 {
			ms = 1
		}
		ready, err := unix.Poll(fds, ms)
		if errors.Is(err, syscall.EINTR) {
			continue
		}
		if err != nil {
			return 0, err
		}
		if ready == 0 {
			return 0, syscall.ETIMEDOUT
		}
		if fds[0].Revents&unix.POLLNVAL != 0 {
			return 0, syscall.EBADF
		}
		for {
			x := sndXferi{Buf: uintptr(unsafe.Pointer(&samples[0])), Frames: uint64(len(samples))}
			err = c.control(iocReadI, unsafe.Pointer(&x))
			runtime.KeepAlive(samples)
			if err == nil && x.Result < 0 {
				err = syscall.Errno(-x.Result)
			}
			if errors.Is(err, syscall.EINTR) {
				continue
			}
			if errors.Is(err, syscall.EAGAIN) {
				break
			}
			if err != nil {
				return 0, err
			}
			if x.Result <= 0 || x.Result > int64(len(samples)) {
				return 0, io.ErrNoProgress
			}
			return int(x.Result), nil
		}
	}
}

func OpenVoiceCapture() (*VoiceCapture, error) {
	return OpenVoiceCaptureAt(8000)
}

func OpenVoiceCaptureAt(rate uint32) (*VoiceCapture, error) {
	table, err := os.Open("/proc/asound/pcm")
	if err != nil {
		return nil, err
	}
	path, err := parsePCMScanner(bufio.NewScanner(table), "FE_ST_VOICE_C", "capture", "c")
	table.Close()
	if err != nil {
		return nil, err
	}
	f, err := os.OpenFile(path, os.O_RDWR, 0)
	if err != nil {
		return nil, err
	}
	c := &VoiceCapture{file: f, rate: rate}
	c.control = func(request uintptr, pointer unsafe.Pointer) error {
		_, _, errno := syscall.Syscall(syscall.SYS_IOCTL, f.Fd(), request, uintptr(pointer))
		if errno != 0 {
			return errno
		}
		return nil
	}
	if err := c.configure(); err != nil {
		f.Close()
		return nil, err
	}
	return c, nil
}

func (c *VoiceCapture) configure() error {
	if unsafe.Sizeof(sndPcmHwParams{}) != 608 || unsafe.Sizeof(sndPcmSwParams{}) != 136 || unsafe.Sizeof(sndXferi{}) != 24 {
		return errors.New("unsupported_capture_pcm_abi")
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
	rate := c.rate
	if rate == 0 {
		rate = 8000
	}
	geometry := map[int]uint32{paramChannels: 1, paramRate: rate, paramPeriodSize: 960, paramPeriods: 2, paramBufferSize: 1920}
	for index, value := range geometry {
		setInterval(&hw.Intervals[index], value)
	}
	if err := c.control(iocHwParams, unsafe.Pointer(&hw)); err != nil {
		return fmt.Errorf("capture HW_PARAMS: %w", err)
	}
	for index, value := range geometry {
		v := hw.Intervals[index]
		if v.Min != value || v.Max != value || v.Flags&(intervalOpenMin|intervalOpenMax|intervalEmpty) != 0 {
			return errors.New("capture_geometry_changed")
		}
	}
	sw := sndPcmSwParams{PeriodStep: 1, AvailMin: 960, XferAlign: 1, StartThreshold: 1, StopThreshold: 1920, Boundary: 1920}
	for sw.Boundary*2 < uint64(1)<<60 {
		sw.Boundary *= 2
	}
	if err := c.control(iocSwParams, unsafe.Pointer(&sw)); err != nil {
		return fmt.Errorf("capture SW_PARAMS: %w", err)
	}
	return c.control(iocPrepare, nil)
}

func (c *VoiceCapture) Start() error {
	if c.started {
		return nil
	}
	if err := c.control(iocStart, nil); err != nil {
		return err
	}
	c.started = true
	return nil
}

// Read returns only frames the kernel reports it has transferred, never a
// zero-filled unread tail. Blocking I/O follows the hardware clock.
func (c *VoiceCapture) Read(samples []int16) (int, error) {
	if !c.started {
		return 0, errors.New("capture_not_started")
	}
	if len(samples) == 0 {
		return 0, nil
	}
	for attempt := 0; attempt < 3; {
		if c.wait != nil {
			if err := c.wait(); err != nil {
				return 0, err
			}
		}
		x := sndXferi{Buf: uintptr(unsafe.Pointer(&samples[0])), Frames: uint64(len(samples))}
		err := c.control(iocReadI, unsafe.Pointer(&x))
		runtime.KeepAlive(samples)
		if err == nil && x.Result < 0 {
			err = syscall.Errno(-x.Result)
		}
		if errors.Is(err, syscall.EINTR) {
			continue
		}
		if errors.Is(err, syscall.EAGAIN) && c.wait != nil {
			continue // Readiness can be consumed before READI; wait again.
		}
		attempt++
		if errors.Is(err, syscall.EPIPE) || errors.Is(err, syscall.ESTRPIPE) || errors.Is(err, syscall.EIO) {
			// A DMA/IRQ timeout can leave the stream RUNNING. PREPARE is
			// rejected with EBUSY in that state; stop it before rebuilding.
			original := err
			c.started = false
			if err := c.control(iocDrop, nil); err != nil {
				return 0, errors.Join(original, fmt.Errorf("capture recovery DROP: %w", err))
			}
			if err := c.control(iocPrepare, nil); err != nil {
				return 0, errors.Join(original, fmt.Errorf("capture recovery PREPARE: %w", err))
			}
			if err := c.control(iocStart, nil); err != nil {
				return 0, errors.Join(original, fmt.Errorf("capture recovery START: %w", err))
			}
			c.started = true
			continue
		}
		if err != nil {
			return 0, err
		}
		if x.Result <= 0 || x.Result > int64(len(samples)) {
			return 0, io.ErrNoProgress
		}
		return int(x.Result), nil
	}
	return 0, errors.New("capture_stream_stalled")
}

func (c *VoiceCapture) Close() {
	if c.file != nil {
		_ = c.control(iocDrop, nil)
		c.file.Close()
		c.file = nil
	}
	c.started = false
}
