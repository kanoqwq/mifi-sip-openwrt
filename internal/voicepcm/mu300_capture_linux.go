//go:build linux && (arm64 || amd64)

package voicepcm

import "errors"

type dumpPCM interface {
	Start() error
	Transfer([]int16) (int, error)
	Close() error
}

// MU300DumpCapture exposes the same 8 kHz mono worker interface as E5/Pro,
// while keeping MU300's actual capture geometry at 48 kHz stereo.
type MU300DumpCapture struct {
	pcm     dumpPCM
	filter  DumpDecimator
	raw     [1920]int16 // 960 frames, two interleaved channels
	pending []int16
	started bool
}

func OpenMU300DumpCapture() (*MU300DumpCapture, error) {
	return OpenMU300DumpCaptureAt(8000)
}

func OpenMU300DumpCaptureAt(rate int) (*MU300DumpCapture, error) {
	p, err := OpenMU300PCM("dump")
	if err != nil {
		return nil, err
	}
	return &MU300DumpCapture{pcm: p, filter: DumpDecimator{wideband: rate == 16000}}, nil
}

func (c *MU300DumpCapture) Start() error {
	if c.started {
		return nil
	}
	if err := c.pcm.Start(); err != nil {
		return err
	}
	c.started = true
	return nil
}

func (c *MU300DumpCapture) Read(mono []int16) (int, error) {
	if !c.started {
		return 0, errors.New("mu300_dump_not_started")
	}
	if len(mono) == 0 {
		return 0, nil
	}
	for len(c.pending) == 0 {
		frames, err := c.pcm.Transfer(c.raw[:])
		if err != nil {
			return 0, err // Preserve a real stream failure; never fabricate silence.
		}
		if frames <= 0 || frames > len(c.raw)/2 {
			return 0, errors.New("invalid_mu300_dump_transfer_count")
		}
		c.pending, err = c.filter.Process(c.raw[:frames*2])
		if err != nil {
			return 0, err
		}
	}
	n := copy(mono, c.pending)
	c.pending = c.pending[n:]
	return n, nil
}

func (c *MU300DumpCapture) Close() {
	if c.pcm != nil {
		_ = c.pcm.Close()
		c.pcm = nil
	}
	c.started = false
	c.pending = nil
}
