//go:build linux && (arm64 || amd64)

package voicepcm

import (
	"testing"
	"unsafe"
)

func TestNativeVolumeKeepsCurrentValueDespiteBrokenAdvertisedRange(t *testing.T) {
	if unsafe.Sizeof(ctlID{}) != 64 || unsafe.Sizeof(ctlInfo{}) != 272 || unsafe.Sizeof(ctlValue{}) != 1224 || unsafe.Offsetof(ctlValue{}.Value) != 72 {
		t.Fatal("wrong ALSA ABI")
	}
	if ctlInfoRequest != 0xc1105511 || ctlReadRequest != 0xc4c85512 || ctlWriteRequest != 0xc4c85513 {
		t.Fatal("wrong ALSA control ioctl")
	}
	writes := 0
	got, err := reapplyNativeControl("VBC_VOLUME", 7, func(request uintptr, p unsafe.Pointer) error {
		switch request {
		case ctlInfoRequest:
			v := (*ctlInfo)(p)
			v.Type = 2
			v.Count = 1
			v.Value[0] = 0
			v.Value[1] = -1
		case ctlReadRequest:
			(*ctlValue)(p).Value[0] = 7
		case ctlWriteRequest:
			writes++
			if (*ctlValue)(p).Value[0] != 7 {
				t.Fatal("vendor range changed actual volume")
			}
		default:
			t.Fatal("unknown ioctl")
		}
		return nil
	})
	if err != nil || got != 7 || writes != 1 {
		t.Fatal(got, writes, err)
	}
}

func TestNativeVolumeChangedOrUnexpectedControlNeverWrites(t *testing.T) {
	for _, test := range []struct {
		kind, count uint32
		actual      int64
	}{{2, 1, 6}, {3, 1, 7}, {2, 2, 7}} {
		writes := 0
		_, err := reapplyNativeControl("VBC_VOLUME", 7, func(request uintptr, p unsafe.Pointer) error {
			switch request {
			case ctlInfoRequest:
				v := (*ctlInfo)(p)
				v.Type = test.kind
				v.Count = test.count
			case ctlReadRequest:
				(*ctlValue)(p).Value[0] = test.actual
			case ctlWriteRequest:
				writes++
			}
			return nil
		})
		if err == nil || writes != 0 {
			t.Fatal("unexpected control/value was written", test, writes, err)
		}
	}
}
