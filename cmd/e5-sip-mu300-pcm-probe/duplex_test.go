//go:build linux && (arm64 || amd64)

package main

import (
	"errors"
	"testing"

	"github.com/kanoqwq/e5-sip-gateway/internal/voicepcm"
)

type measuredFixture struct {
	channels, transferred int
	failure               error
}

func (f *measuredFixture) Transfer(samples []int16) (int, error) {
	if f.failure != nil {
		return 0, f.failure
	}
	n := min(7, len(samples)/f.channels) // Force partial stereo frame transfers.
	f.transferred += n
	return n, nil
}
func (*measuredFixture) Status() (voicepcm.PCMStatus, error) { return voicepcm.PCMStatus{}, nil }

func TestMeasureStereoCountsFramesAndPreservesFailure(t *testing.T) {
	f := &measuredFixture{channels: 2}
	g := voicepcm.MU300Geometry{Rate: 48, Channels: 2, Period: 20}
	result := measureStream("dump", f, g, 1)
	if result.Error != "" || f.transferred != 48 || result.Observations[len(result.Observations)-1].Frames != 48 {
		t.Fatal(result)
	}
	f.failure = errors.New("fixture EIO")
	result = measureStream("dump", f, g, 1)
	if result.Error != "fixture EIO" || len(result.Observations) != 2 {
		t.Fatal("stream hid a failure or retried", result)
	}
}

func TestDuplexRejectsMissingAmbiguousOrDifferentCards(t *testing.T) {
	valid := "03-05: FE_ST_VOICE (*) : : playback 1 : capture 1\n03-16: FE_ST_DUMP (*) : : capture 1\n"
	if err := samePCMCard(valid, 3, "FE_ST_VOICE", "FE_ST_DUMP"); err != nil {
		t.Fatal(err)
	}
	for _, test := range []struct {
		table string
		card  int
	}{{valid, 0}, {valid + valid, 3}, {"03-05: FE_ST_VOICE (*) : : playback 1\n", 3}} {
		if err := samePCMCard(test.table, test.card, "FE_ST_VOICE", "FE_ST_DUMP"); err == nil {
			t.Fatal("accepted a different/missing/ambiguous card")
		}
	}
}
