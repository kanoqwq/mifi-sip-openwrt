package voicepcm

import (
	"math"
	"reflect"
	"testing"
)

func dumpTone(frequency float64, frames int) []int16 {
	stereo := make([]int16, frames*2)
	for i := range frames {
		v := int16(math.Round(12000 * math.Sin(2*math.Pi*frequency*float64(i)/48000)))
		stereo[2*i], stereo[2*i+1] = v, v
	}
	return stereo
}

func TestDumpDecimationPreservesClockAndStateAcrossShortReads(t *testing.T) {
	input := dumpTone(1000, 48000)
	// Speech can resume after silence without resetting phase or filter state.
	clear(input[4000:40000])
	var continuous, fragmented DumpDecimator
	want, err := continuous.Process(input)
	if err != nil || len(want) != 8000 {
		t.Fatal(err, len(want))
	}
	var got []int16
	for offset := 0; offset < len(input); {
		n := min(2*(offset%137+1), len(input)-offset)
		part, err := fragmented.Process(input[offset : offset+n])
		if err != nil {
			t.Fatal(err)
		}
		got = append(got, part...)
		offset += n
	}
	if !reflect.DeepEqual(got, want) {
		t.Fatal("ALSA fragmentation changed duration, phase, silence or later speech")
	}
	before := fragmented
	if _, err := fragmented.Process([]int16{1}); err == nil || before != fragmented {
		t.Fatal("incomplete stereo frame modified stream state")
	}
}

func TestDumpLowPassRejectsAliasingAndRetainsSpeechTone(t *testing.T) {
	level := func(frequency float64) float64 {
		var d DumpDecimator
		pcm, err := d.Process(dumpTone(frequency, 24000))
		if err != nil {
			t.Fatal(err)
		}
		var energy float64
		for _, sample := range pcm[200:] {
			energy += float64(sample) * float64(sample)
		}
		return math.Sqrt(energy / float64(len(pcm)-200))
	}
	pass := level(1000)
	if math.Abs(pass-12000/math.Sqrt2) > 40 {
		t.Fatal("voice-band level changed", pass)
	}
	if alias := level(10000); alias > pass*0.001 {
		t.Fatal("high-frequency dump aliased into speech", alias, pass)
	}
}

func TestDumpStereoAverageDoesNotOverflowOrDoubleGain(t *testing.T) {
	for _, amplitude := range []int16{-32768, 32767} {
		var d DumpDecimator
		input := make([]int16, 2400)
		for i := range input {
			input[i] = amplitude
		}
		pcm, err := d.Process(input)
		if err != nil || pcm[len(pcm)-1] != amplitude {
			t.Fatal("stereo overflow or gain change", amplitude, err)
		}
	}
}
