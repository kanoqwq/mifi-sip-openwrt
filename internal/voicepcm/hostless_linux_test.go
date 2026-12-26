//go:build linux && (arm64 || amd64)

package voicepcm

import (
	"errors"
	"reflect"
	"syscall"
	"testing"
	"unsafe"
)

func TestHostlessVoiceUsesNativeDuplexGeometryAndKernelBoundary(t *testing.T) {
	var events []string
	var controls []uintptr
	kernelBoundary := uint64(320) << 54
	h, err := openHostlessVoice([]byte("02-37: FE_ST_VOICE (*) :  : playback 1 : capture 1\n"), func(path string) (*hostlessPCM, error) {
		events = append(events, "open "+path)
		swCount := 0
		return &hostlessPCM{close: func() error { events = append(events, "close "+path); return nil }, control: func(req uintptr, ptr unsafe.Pointer) error {
			controls = append(controls, req)
			switch req {
			case iocHwParams:
				hw := (*sndPcmHwParams)(ptr)
				for index, value := range map[int]uint32{paramRate: 8000, paramChannels: 1, paramPeriodSize: 160, paramPeriods: 2, paramBufferSize: 320} {
					if hw.Intervals[index].Min != value || hw.Intervals[index].Max != value {
						t.Fatal("hostless native geometry changed")
					}
				}
			case iocSwParams:
				sw := (*sndPcmSwParams)(ptr)
				swCount++
				if swCount == 2 && sw.StopThreshold != kernelBoundary {
					t.Fatal("hostless used guessed boundary and would fail START")
				}
				sw.Boundary = kernelBoundary
			case iocStart:
				if swCount != 2 {
					t.Fatal("START before verified hostless parameters")
				}
			case iocPrepare, iocDrop:
			default:
				t.Fatal("hostless path must not transfer host samples", req)
			}
			return nil
		}}, nil
	})
	if err != nil {
		t.Fatal(err)
	}
	if err := h.Close(); err != nil {
		t.Fatal(err)
	}
	if err := h.Close(); err != nil {
		t.Fatal("duplicate cleanup", err)
	}
	want := []string{"open /dev/snd/pcmC2D37c", "open /dev/snd/pcmC2D37p", "close /dev/snd/pcmC2D37p", "close /dev/snd/pcmC2D37c"}
	if !reflect.DeepEqual(events, want) || len(controls) != 12 {
		t.Fatal(events, controls)
	}
}

func TestHostlessRejectsAmbiguousOrSplitDuplexBeforeOpening(t *testing.T) {
	for _, table := range []string{
		"00-05: FE_ST_VOICE (*) :  : capture 1\n",
		"00-05: FE_ST_VOICE (*) :  : capture 1\n00-06: FE_ST_VOICE (*) :  : playback 1\n",
		"00-05: FE_ST_VOICE (*) :  : playback 1 : capture 1\n01-05: FE_ST_VOICE (*) :  : playback 1 : capture 1\n",
	} {
		_, err := openHostlessVoice([]byte(table), func(string) (*hostlessPCM, error) { t.Fatal("invalid layout touched device"); return nil, nil })
		if err == nil {
			t.Fatal("invalid hostless layout accepted")
		}
	}
}

func TestHostlessUnwindsEveryFailureWithoutLosingPrimaryError(t *testing.T) {
	for fail := 0; fail < 12; fail++ {
		step, opens, closes, starts, drops := 0, 0, 0, 0, 0
		_, err := openHostlessVoice([]byte("00-05: FE_ST_VOICE (*) :  : playback 1 : capture 1\n"), func(string) (*hostlessPCM, error) {
			current := step
			step++
			if current == fail {
				return nil, syscall.EIO
			}
			opens++
			return &hostlessPCM{close: func() error { closes++; return syscall.EPERM }, control: func(req uintptr, ptr unsafe.Pointer) error {
				if req == iocDrop {
					drops++
					return nil
				}
				current := step
				step++
				if current == fail {
					return syscall.EIO
				}
				if req == iocStart {
					starts++
				}
				return nil
			}}, nil
		})
		if !errors.Is(err, syscall.EIO) || opens != closes || starts != drops {
			t.Fatal("failed stage leaked ownership or hid original failure", fail, err, opens, closes, starts, drops)
		}
	}
}
