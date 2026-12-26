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

// ProVoicePath is owned for one native media session, separately from AT/URC
// ownership. The control names are those read from the actual Lark card, not
// the older E5 S_VOICE_* controls. No calibration/profile word is synthesized.
type ProVoicePath struct {
	main   *HostlessVoice
	routes *proRouteLease
}

func OpenProVoicePath() (*ProVoicePath, error) {
	// Resolve the card from the same main speech endpoint used by the session.
	table, err := os.ReadFile("/proc/asound/pcm")
	if err != nil {
		return nil, err
	}
	card, err := mainVoiceCard(table)
	if err != nil {
		return nil, err
	}
	f, err := os.OpenFile(fmt.Sprintf("/dev/snd/controlC%d", card), os.O_RDWR, 0)
	if err != nil {
		return nil, err
	}
	routes, err := enableProRoutes(func(request uintptr, pointer unsafe.Pointer) error {
		_, _, errno := syscall.Syscall(syscall.SYS_IOCTL, f.Fd(), request, uintptr(pointer))
		if errno != 0 {
			return errno
		}
		return nil
	}, f.Close)
	if err != nil {
		return nil, err
	}
	main, err := OpenHostlessVoice()
	if err != nil {
		return nil, errors.Join(err, routes.Close())
	}
	return &ProVoicePath{main: main, routes: routes}, nil
}

func (p *ProVoicePath) Close() error {
	var result error
	if p.main != nil {
		result = p.main.Close()
		p.main = nil
	}
	if p.routes != nil {
		result = errors.Join(result, p.routes.Close())
		p.routes = nil
	}
	return result
}

type savedProRoute struct {
	value   ctlValue
	changed bool
}

type proRouteLease struct {
	invoke func(uintptr, unsafe.Pointer) error
	close  func() error
	saved  []savedProRoute
}

func enableProRoutes(invoke func(uintptr, unsafe.Pointer) error, close func() error) (*proRouteLease, error) {
	l := &proRouteLease{invoke: invoke, close: close}
	fail := func(err error) (*proRouteLease, error) { return nil, errors.Join(err, l.Close()) }
	if unsafe.Sizeof(ctlID{}) != 64 || unsafe.Sizeof(ctlInfo{}) != 272 || unsafe.Sizeof(ctlValue{}) != 1224 {
		return fail(errors.New("unsupported_alsa_control_layout"))
	}
	for _, name := range []string{"VBC_DA0_CODEC VOICE_DA0_CODEC", "VOICE VOICE_AD0_AD1_CODEC", "DSP_VOICE_PLAY VOICE_PLAY", "DSP_VOICE_CAP VOICE_CAP"} {
		info := ctlInfo{ID: nativeControlID(name)}
		if err := invoke(ctlInfoRequest, unsafe.Pointer(&info)); err != nil {
			return fail(err)
		}
		if (info.Type != 1 && info.Type != 2) || info.Count != 1 || info.Access&3 != 3 || info.Value[0] != 0 || info.Value[1] != 1 {
			return fail(errors.New("unexpected_pro_voice_route_type"))
		}
		value := ctlValue{ID: info.ID}
		if err := invoke(ctlReadRequest, unsafe.Pointer(&value)); err != nil {
			return fail(err)
		}
		if value.Value[0] != 0 && value.Value[0] != 1 {
			return fail(errors.New("invalid_pro_voice_route_value"))
		}
		l.saved = append(l.saved, savedProRoute{value: value})
	}
	for i := range l.saved {
		if l.saved[i].value.Value[0] == 1 {
			continue
		}
		value := l.saved[i].value
		value.Value[0] = 1
		l.saved[i].changed = true // even a failed write may have changed hardware
		if err := invoke(ctlWriteRequest, unsafe.Pointer(&value)); err != nil {
			return fail(err)
		}
		if err := invoke(ctlReadRequest, unsafe.Pointer(&value)); err != nil {
			return fail(err)
		}
		if value.Value[0] != 1 {
			return fail(errors.New("pro_voice_route_readback_failed"))
		}
	}
	return l, nil
}

func (l *proRouteLease) Close() error {
	var result error
	for i := len(l.saved) - 1; i >= 0; i-- {
		if !l.saved[i].changed {
			continue
		}
		value := l.saved[i].value
		if err := l.invoke(ctlWriteRequest, unsafe.Pointer(&value)); err != nil {
			result = errors.Join(result, err)
			continue
		}
		if err := l.invoke(ctlReadRequest, unsafe.Pointer(&value)); err != nil {
			result = errors.Join(result, err)
		} else if value.Value[0] != l.saved[i].value.Value[0] {
			result = errors.Join(result, errors.New("pro_voice_route_restore_failed"))
		}
	}
	l.saved = nil
	if l.close != nil {
		result = errors.Join(result, l.close())
		l.close = nil
	}
	return result
}
