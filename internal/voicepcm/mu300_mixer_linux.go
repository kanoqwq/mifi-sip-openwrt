//go:build linux && (arm64 || amd64)

package voicepcm

import (
	"errors"
	"fmt"
	"os"
	"strconv"
	"strings"
	"syscall"
	"unsafe"
)

func mu300MixerKind(name string) (boolean bool, ok bool) {
	switch name {
	case "agdsp_access_en", "S_NORMAL_AP01_P_CODEC SWITCH", "S_VOICE_P_CODEC SWITCH", "S_VOICE_C_CODEC SWITCH", "S_VOICE_PCM_P SWITCH", "S_VOICE_CAP_C SWITCH", "S_VBC_DUMP SWITCH":
		return true, true
	case "VBC_IIS_MASTER_ENALBE", "VBC_IIS_MST_SEL_0_TYPE", "VBC_IIS_MST_SEL_1_TYPE", "VBC_DUMP_POS", "VBC_DSP_VOICE_PCM_PLAY_MODE", "VBC_DSP_VOICE_CAPTURE_TYPE", "VBC_DL_MUTE":
		return false, true
	}
	return false, false
}

// MU300Mixer accesses only stock UMS9620 scalar routes and clock selectors.
// It is not a general register/calibration/volume-write interface.
func MU300Mixer(card int, name, desired string) (string, error) {
	boolean, ok := mu300MixerKind(name)
	if (!ok && name != "VBC DAC1 DSP MDG Set") || card < 0 || card > 255 {
		return "", errors.New("invalid_mu300_mixer_control")
	}
	f, err := os.OpenFile(fmt.Sprintf("/dev/snd/controlC%d", card), os.O_RDWR, 0)
	if err != nil {
		return "", err
	}
	defer f.Close()
	invoke := func(req uintptr, arg unsafe.Pointer) error {
		_, _, errno := syscall.Syscall(syscall.SYS_IOCTL, f.Fd(), req, uintptr(arg))
		if errno != 0 {
			return errno
		}
		return nil
	}
	if name == "VBC DAC1 DSP MDG Set" {
		return mu300MuteStep(desired, invoke)
	}
	return scalarMixer(name, desired, boolean, invoke)
}

// Stock DAC1 MDG pair: mute and ramp step, not a calibration/volume API.
func mu300MuteStep(desired string, invoke func(uintptr, unsafe.Pointer) error) (string, error) {
	info := ctlInfo{ID: nativeControlID("VBC DAC1 DSP MDG Set")}
	if err := invoke(ctlInfoRequest, unsafe.Pointer(&info)); err != nil {
		return "", err
	}
	if info.Type != 2 || info.Count != 2 || info.Access&3 != 3 || info.Value[0] != 0 || info.Value[1] < 1024 {
		return "", errors.New("unsupported_mu300_mute_step")
	}
	v := ctlValue{ID: info.ID}
	if err := invoke(ctlReadRequest, unsafe.Pointer(&v)); err != nil {
		return "", err
	}
	if desired != "" {
		parts := strings.Split(desired, ",")
		if len(parts) != 2 {
			return "", errors.New("invalid_mu300_mute_step")
		}
		var values [2]int64
		for i, s := range parts {
			n, err := strconv.ParseInt(s, 10, 64)
			if err != nil || n < 0 || n > info.Value[1] || (i == 0 && n > 1) {
				return "", errors.New("invalid_mu300_mute_step")
			}
			values[i] = n
		}
		copy(v.Value[:2], values[:])
		if err := invoke(ctlWriteRequest, unsafe.Pointer(&v)); err != nil {
			return "", err
		}
		if err := invoke(ctlReadRequest, unsafe.Pointer(&v)); err != nil {
			return "", err
		}
		if v.Value[0] != values[0] || v.Value[1] != values[1] {
			return "", errors.New("mu300_mute_step_readback_failed")
		}
	}
	if v.Value[0] < 0 || v.Value[0] > 1 || v.Value[1] < 0 || v.Value[1] > info.Value[1] {
		return "", errors.New("invalid_mu300_mute_step_readback")
	}
	return fmt.Sprintf("; type=INTEGER,access=rw------,values=2,min=0,max=%d\n: values=%d,%d\n", info.Value[1], v.Value[0], v.Value[1]), nil
}
