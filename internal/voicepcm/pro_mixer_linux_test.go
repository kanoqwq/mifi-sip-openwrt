package voicepcm

import (
	"errors"
	"strings"
	"syscall"
	"testing"
	"unsafe"
)

func TestProMixerEnumeratesNativeItemsAndVerifiesWrite(t *testing.T) {
	names := []string{"VOICE_PCM_PLAY_UPLINK_MIX", "VOICE_PCM_PLAY_UPLINK_ONLY"}
	current := int64(0)
	writes := 0
	raw, err := proMixer("VBC_DSP_VOICE_PCM_PLAY_MODE", names[1], func(req uintptr, ptr unsafe.Pointer) error {
		if req == ctlInfoRequest {
			i := (*ctlInfo)(ptr)
			item := uint32(uint64(i.Value[0]) >> 32)
			i.Type, i.Count, i.Access = 3, 1, 3
			bytes := (*[128]byte)(unsafe.Pointer(&i.Value[0]))
			clear(bytes[:])
			i.Value[0] = int64(uint64(len(names)) | uint64(item)<<32)
			copy(bytes[8:72], names[item])
			return nil
		}
		v := (*ctlValue)(ptr)
		if req == ctlReadRequest {
			v.Value[0] = current
		} else if req == ctlWriteRequest {
			writes++
			current = v.Value[0]
		} else {
			t.Fatal("unexpected ioctl")
		}
		return nil
	})
	if err != nil || writes != 1 || !strings.Contains(raw, "Item #1 '"+names[1]+"'") || !strings.Contains(raw, ": values=1") {
		t.Fatal(raw, err, writes)
	}
}
func TestProMixerRejectsUnlistedControlAndFailedReadback(t *testing.T) {
	if _, err := proMixer("VBC_VOLUME", "999", func(uintptr, unsafe.Pointer) error { t.Fatal("unlisted control touched hardware"); return nil }); err == nil {
		t.Fatal("unlisted control accepted")
	}
	_, err := proMixer("DSP_VOICE_CAP VOICE_CAP", "1", func(req uintptr, ptr unsafe.Pointer) error {
		if req == ctlInfoRequest {
			i := (*ctlInfo)(ptr)
			i.Type, i.Count, i.Access = 1, 1, 3
			i.Value[1] = 1
		}
		if req == ctlReadRequest {
			(*ctlValue)(ptr).Value[0] = 0
		}
		return nil
	})
	if err == nil {
		t.Fatal("unapplied write reported success")
	}
	_, err = proMixer("DSP_VOICE_CAP VOICE_CAP", "1", func(uintptr, unsafe.Pointer) error { return syscall.EIO })
	if !errors.Is(err, syscall.EIO) {
		t.Fatal("native error hidden", err)
	}
}
