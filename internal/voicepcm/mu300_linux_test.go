//go:build linux && (arm64 || amd64)

package voicepcm

import (
	"errors"
	"syscall"
	"testing"
	"unsafe"
)

func TestMU300DumpGeometryIsStereo48kAndDoesNotAutostart(t *testing.T) {
	g, _ := MU300PCMGeometry("dump")
	var operations []uintptr
	p := &MU300PCM{Geometry: g, control: func(req uintptr, arg unsafe.Pointer) error {
		operations = append(operations, req)
		if req == iocHwParams {
			h := (*sndPcmHwParams)(arg)
			if h.Intervals[paramChannels].Min != 2 || h.Intervals[paramRate].Min != 48000 || h.Intervals[paramBufferSize].Min != 3840 {
				t.Fatal("dump misinterpreted as 8k mono")
			}
		}
		return nil
	}}
	if err := p.configure(); err != nil {
		t.Fatal(err)
	}
	if len(operations) != 3 || operations[2] != iocPrepare {
		t.Fatal(operations)
	}
	if unsafe.Sizeof(PCMStatus{}) != 152 || ioc(2, 'A', 0x20, 152) != 0x80984120 {
		t.Fatal("wrong status ABI")
	}
}

func TestMU300RejectsRefinedRateChannelsAndAccess(t *testing.T) {
	for _, change := range []func(*sndPcmHwParams){
		func(h *sndPcmHwParams) { h.Intervals[paramRate].Min = 8000 },
		func(h *sndPcmHwParams) { h.Intervals[paramChannels].Max = 1 },
		func(h *sndPcmHwParams) { h.Masks[paramAccess].Bits[0] = 1 },
	} {
		g, _ := MU300PCMGeometry("dump")
		p := &MU300PCM{Geometry: g, control: func(req uintptr, arg unsafe.Pointer) error {
			if req != iocHwParams {
				t.Fatal("continued after invalid readback")
			}
			change((*sndPcmHwParams)(arg))
			return nil
		}}
		if p.configure() == nil {
			t.Fatal("accepted changed PCM layout")
		}
	}
}

func TestMU300FrameAccountingAndNoErrorMasking(t *testing.T) {
	for _, result := range []int64{2, 0, 5, -int64(syscall.EIO)} {
		g, _ := MU300PCMGeometry("dump")
		p := &MU300PCM{Geometry: g, control: func(req uintptr, arg unsafe.Pointer) error {
			if req != iocReadI {
				t.Fatal("diagnostic tried recovery or wrong direction")
			}
			x := (*sndXferi)(arg)
			if x.Frames != 4 {
				t.Fatal("stereo samples counted as frames")
			}
			x.Result = result
			return nil
		}}
		n, err := p.Transfer(make([]int16, 8))
		if result == 2 {
			if n != 2 || err != nil {
				t.Fatal(n, err)
			}
		} else if n != 0 || err == nil {
			t.Fatal(n, err)
		}
		if result < 0 && !errors.Is(err, syscall.EIO) {
			t.Fatal("EIO replaced", err)
		}
	}
}
