//go:build linux && (arm64 || amd64)

package voicepcm

import (
	"strings"
	"testing"
	"unsafe"
)

func TestMU300MuteStepValidatesPairAndMetadataBeforeWriting(t *testing.T) {
	for _, desired := range []string{"0,1024", "2,1024", "0,9000", "0,-1", "0", ""} {
		value := [2]int64{1, 23}
		writes := 0
		invoke := func(req uintptr, arg unsafe.Pointer) error {
			switch req {
			case ctlInfoRequest:
				i := (*ctlInfo)(arg)
				i.Type = 2
				i.Count = 2
				i.Access = 3
				i.Value[0] = 0
				i.Value[1] = 8191
			case ctlReadRequest:
				copy((*ctlValue)(arg).Value[:2], value[:])
			case ctlWriteRequest:
				writes++
				copy(value[:], (*ctlValue)(arg).Value[:2])
			default:
				t.Fatal(req)
			}
			return nil
		}
		raw, err := mu300MuteStep(desired, invoke)
		if desired == "0,1024" {
			if err != nil || writes != 1 || value != [2]int64{0, 1024} || !strings.Contains(raw, ": values=0,1024") {
				t.Fatal(raw, err, value, writes)
			}
		} else if desired == "" {
			if err != nil || writes != 0 || value != [2]int64{1, 23} {
				t.Fatal(raw, err)
			}
		} else if err == nil || writes != 0 {
			t.Fatal("invalid mute/step wrote hardware", desired, err, writes)
		}
	}
}
