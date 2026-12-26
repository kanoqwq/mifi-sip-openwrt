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

// ProMixer operates only six checked Lark controls. No external ALSA stack
// or dynamically linked utility is required on Pro firmware.
func ProMixer(card int, name, desired string) (string, error) {
	if card < 0 || card > 255 {
		return "", errors.New("invalid_alsa_card")
	}
	f, err := os.OpenFile(fmt.Sprintf("/dev/snd/controlC%d", card), os.O_RDWR, 0)
	if err != nil {
		return "", err
	}
	defer f.Close()
	return proMixer(name, desired, func(req uintptr, ptr unsafe.Pointer) error {
		_, _, errno := syscall.Syscall(syscall.SYS_IOCTL, f.Fd(), req, uintptr(ptr))
		if errno != 0 {
			return errno
		}
		return nil
	})
}
func proMixer(name, desired string, invoke func(uintptr, unsafe.Pointer) error) (string, error) {
	boolean := name == "VBC_DA0_CODEC VOICE_DA0_CODEC" || name == "VOICE VOICE_AD0_AD1_CODEC" || name == "DSP_VOICE_PLAY VOICE_PLAY" || name == "DSP_VOICE_CAP VOICE_CAP"
	if !boolean && name != "VBC_DSP_VOICE_PCM_PLAY_MODE" && name != "VBC_DSP_VOICE_CAPTURE_TYPE" {
		return "", errors.New("unsupported_pro_mixer_control")
	}
	return scalarMixer(name, desired, boolean, invoke)
}

// Same ALSA scalar UAPI, with separate allowlists at each platform boundary.
func scalarMixer(name, desired string, boolean bool, invoke func(uintptr, unsafe.Pointer) error) (string, error) {
	info := ctlInfo{ID: nativeControlID(name)}
	if err := invoke(ctlInfoRequest, unsafe.Pointer(&info)); err != nil {
		return "", err
	}
	if info.Count != 1 || info.Access&3 != 3 {
		return "", errors.New("unsupported_pro_mixer_metadata")
	}
	var items []string
	typeName := "BOOLEAN"
	if boolean {
		if info.Type != 1 || info.Value[0] != 0 || info.Value[1] != 1 {
			return "", errors.New("unsupported_pro_mixer_metadata")
		}
	} else {
		if info.Type != 3 {
			return "", errors.New("unsupported_pro_mixer_metadata")
		}
		typeName = "ENUMERATED"
		count := uint32(info.Value[0])
		if count == 0 || count > 32 {
			return "", errors.New("invalid_pro_mixer_items")
		}
		for i := uint32(0); i < count; i++ {
			info.Value[0] = int64(uint64(count) | uint64(i)<<32)
			if err := invoke(ctlInfoRequest, unsafe.Pointer(&info)); err != nil {
				return "", err
			}
			raw := (*[128]byte)(unsafe.Pointer(&info.Value[0]))[8:72]
			item := strings.TrimRight(string(raw), "\x00")
			if item == "" || strings.ContainsAny(item, "\r\n'") {
				return "", errors.New("invalid_pro_mixer_item_name")
			}
			items = append(items, item)
		}
	}
	value := ctlValue{ID: info.ID}
	if err := invoke(ctlReadRequest, unsafe.Pointer(&value)); err != nil {
		return "", err
	}
	if desired != "" {
		n := -1
		if boolean {
			switch desired {
			case "1", "on":
				n = 1
			case "0", "off":
				n = 0
			}
		} else {
			for i, item := range items {
				if desired == item || desired == strconv.Itoa(i) {
					n = i
					break
				}
			}
		}
		if n < 0 {
			return "", errors.New("invalid_pro_mixer_value")
		}
		value.Value[0] = int64(n)
		if err := invoke(ctlWriteRequest, unsafe.Pointer(&value)); err != nil {
			return "", err
		}
		if err := invoke(ctlReadRequest, unsafe.Pointer(&value)); err != nil {
			return "", err
		}
		if value.Value[0] != int64(n) {
			return "", errors.New("pro_mixer_readback_failed")
		}
	}
	n := value.Value[0]
	text := strconv.FormatInt(n, 10)
	if boolean {
		if n < 0 || n > 1 {
			return "", errors.New("invalid_pro_mixer_readback")
		}
		text = []string{"off", "on"}[n]
	} else if n < 0 || n >= int64(len(items)) {
		return "", errors.New("invalid_pro_mixer_readback")
	}
	var output strings.Builder
	fmt.Fprintf(&output, "; type=%s,access=rw------,values=1\n", typeName)
	for i, item := range items {
		fmt.Fprintf(&output, "; Item #%d '%s'\n", i, item)
	}
	fmt.Fprintf(&output, ": values=%s\n", text)
	return output.String(), nil
}
