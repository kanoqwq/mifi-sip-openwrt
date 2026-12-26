//go:build linux && (arm64 || amd64)

// SPDX-License-Identifier: GPL-3.0-only
package voicepcm

import (
	"errors"
	"fmt"
	"os"
	"syscall"
	"unsafe"
)

// Linux ALSA control UAPI, matching E5's 64-bit native ALSA element writes.
// The vendor's VBC_VOLUME advertises a signed maximum of -1. Do not run its
// existing value through amixer's text range conversion, which writes -1.
type ctlID struct {
	NumID             uint32
	Interface         int32
	Device, Subdevice uint32
	Name              [44]byte
	Index             uint32
}
type ctlInfo struct {
	ID                  ctlID
	Type, Access, Count uint32
	Owner               int32
	Value               [16]int64
	Reserved            [64]byte
}
type ctlValue struct {
	ID       ctlID
	Indirect uint32
	_        uint32
	Value    [128]int64
	Reserved [128]byte
}

var (
	ctlInfoRequest  = ioc(3, 'U', 0x11, unsafe.Sizeof(ctlInfo{}))
	ctlReadRequest  = ioc(3, 'U', 0x12, unsafe.Sizeof(ctlValue{}))
	ctlWriteRequest = ioc(3, 'U', 0x13, unsafe.Sizeof(ctlValue{}))
)

func nativeControlID(name string) ctlID {
	id := ctlID{Interface: 2}
	copy(id.Name[:], name)
	return id
}

// ReapplyNativeVoiceControl rewrites an already-current native voice value.
// Only the four controls used by E5 start_audio() are accepted.
func ReapplyNativeVoiceControl(card int, name string, expected int64) (int64, error) {
	allowed := map[string]bool{"DSP VBC Profile Select": true, "Audio Structure Profile Select": true, "NXP Profile Select": true, "VBC_VOLUME": true}
	if !allowed[name] || card < 0 || card > 255 || expected < 0 || expected > 0x7fffffff {
		return 0, errors.New("invalid_native_voice_volume")
	}
	if unsafe.Sizeof(ctlID{}) != 64 || unsafe.Sizeof(ctlInfo{}) != 272 || unsafe.Sizeof(ctlValue{}) != 1224 {
		return 0, errors.New("unsupported_alsa_control_layout")
	}
	f, err := os.OpenFile(fmt.Sprintf("/dev/snd/controlC%d", card), os.O_RDWR, 0)
	if err != nil {
		return 0, err
	}
	defer f.Close()
	invoke := func(request uintptr, value unsafe.Pointer) error {
		_, _, errno := syscall.Syscall(syscall.SYS_IOCTL, f.Fd(), request, uintptr(value))
		if errno != 0 {
			return errno
		}
		return nil
	}
	return reapplyNativeControl(name, expected, invoke)
}

func reapplyNativeControl(name string, expected int64, invoke func(uintptr, unsafe.Pointer) error) (int64, error) {
	info := ctlInfo{ID: nativeControlID(name)}
	if err := invoke(ctlInfoRequest, unsafe.Pointer(&info)); err != nil {
		return 0, err
	}
	if info.Type != 2 || info.Count != 1 {
		return 0, errors.New("unsupported_native_voice_volume_control")
	}
	value := ctlValue{ID: nativeControlID(name)}
	if err := invoke(ctlReadRequest, unsafe.Pointer(&value)); err != nil {
		return 0, err
	}
	if value.Value[0] != expected {
		return 0, errors.New("native_audio_profile_changed")
	}
	// Preserve the exact read value and ID. Do not clamp against info.Value[1].
	if err := invoke(ctlWriteRequest, unsafe.Pointer(&value)); err != nil {
		return 0, err
	}
	if err := invoke(ctlReadRequest, unsafe.Pointer(&value)); err != nil {
		return 0, err
	}
	if value.Value[0] != expected {
		return 0, errors.New("mixer_readback_mismatch")
	}
	return value.Value[0], nil
}
