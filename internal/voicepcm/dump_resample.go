// SPDX-License-Identifier: GPL-3.0-only
package voicepcm

import (
	"errors"
	"math"
)

// DumpDecimator converts the measured MU300 48 kHz stereo dump into the
// gateway's 8 kHz mono PCM. Filter history and the 6:1 phase persist across
// short ALSA reads; never reinterpret stereo samples as sequential mono.
type DumpDecimator struct {
	history  [191]float64
	next     int
	phase    int
	wideband bool
}

// Windowed-sinc low-pass, normalized for unity DC gain. The 191-tap Blackman
// window has about 2 ms group delay and suppresses out-of-band aliasing before
// decimation. Filter only the output phases (8,000 dot products per second).
var dumpLowPass = dumpFilter(3500.0 / 48000)
var dumpWideLowPass = dumpFilter(7000.0 / 48000)

func dumpFilter(cutoff float64) (coefficients [191]float64) {
	var total float64
	for i := range coefficients {
		x := float64(i - (len(coefficients)-1)/2)
		value := 2 * cutoff
		if x != 0 {
			value = math.Sin(2*math.Pi*cutoff*x) / (math.Pi * x)
		}
		angle := 2 * math.Pi * float64(i) / float64(len(coefficients)-1)
		coefficients[i] = value * (0.42 - 0.5*math.Cos(angle) + 0.08*math.Cos(2*angle))
		total += coefficients[i]
	}
	for i := range coefficients {
		coefficients[i] /= total
	}
	return
}

func (d *DumpDecimator) Process(stereo []int16) ([]int16, error) {
	if len(stereo)%2 != 0 {
		return nil, errors.New("incomplete_mu300_dump_frame")
	}
	factor, filter := 6, &dumpLowPass
	if d.wideband {
		factor, filter = 3, &dumpWideLowPass
	}
	mono := make([]int16, 0, (len(stereo)/2+d.phase)/factor)
	for i := 0; i < len(stereo); i += 2 {
		d.history[d.next] = float64(int32(stereo[i])+int32(stereo[i+1])) / 2
		d.next = (d.next + 1) % len(d.history)
		d.phase++
		if d.phase != factor {
			continue
		}
		d.phase = 0
		var value float64
		index := d.next
		for _, coefficient := range filter {
			index--
			if index < 0 {
				index = len(d.history) - 1
			}
			value += coefficient * d.history[index]
		}
		value = math.Round(value)
		value = max(-32768, min(32767, value))
		mono = append(mono, int16(value))
	}
	return mono, nil
}
