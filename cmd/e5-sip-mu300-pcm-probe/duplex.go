//go:build linux && (arm64 || amd64)

package main

import (
	"errors"
	"fmt"
	"strconv"
	"strings"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/voicepcm"
)

type streamReport struct {
	Mode         string        `json:"mode"`
	Observations []observation `json:"observations"`
	Error        string        `json:"error,omitempty"`
}

// A hostless scene and both taps must belong to the same card. Exact endpoint
// names are bindings; ALSA's assigned card/device indices are not fixed.
func samePCMCard(table string, card int, endpoints ...string) error {
	for _, endpoint := range endpoints {
		found := false
		for _, line := range strings.Split(table, "\n") {
			fields := strings.Split(line, ":")
			if len(fields) < 3 || len(strings.Fields(fields[1])) == 0 || strings.Fields(fields[1])[0] != endpoint {
				continue
			}
			n, err := strconv.Atoi(strings.Split(strings.TrimSpace(fields[0]), "-")[0])
			if err != nil || n != card || found {
				return fmt.Errorf("ambiguous or mismatched PCM card for %s", endpoint)
			}
			found = true
		}
		if !found {
			return fmt.Errorf("missing PCM endpoint %s", endpoint)
		}
	}
	return nil
}

type measuredPCM interface {
	Transfer([]int16) (int, error)
	Status() (voicepcm.PCMStatus, error)
}

func measureStream(mode string, p measuredPCM, geometry voicepcm.MU300Geometry, seconds int) (result streamReport) {
	result.Mode = mode
	frames := 0
	start := time.Now()
	observe := func() {
		o := observation{Frames: frames, ElapsedMS: time.Since(start).Milliseconds()}
		if status, err := p.Status(); err == nil {
			o.Status = &status
		}
		result.Observations = append(result.Observations, o)
	}
	observe()
	target := int(geometry.Rate) * seconds
	for frames < target {
		n := min(int(geometry.Period), target-frames)
		samples := make([]int16, n*int(geometry.Channels))
		for len(samples) > 0 {
			count, err := p.Transfer(samples)
			frames += count
			observe()
			if err != nil {
				result.Error = err.Error()
				return
			}
			if count <= 0 || count > len(samples)/int(geometry.Channels) {
				result.Error = "invalid_pcm_transfer_count"
				return
			}
			samples = samples[count*int(geometry.Channels):]
		}
	}
	return
}

// Hold one main scene throughout both simultaneous transfers. Sequential
// single-tap tests would tear the main speech path down between measurements.
func probeDuplex(seconds int) (streams []streamReport, failure error) {
	uplink, err := voicepcm.OpenMU300PCM("uplink")
	if err != nil {
		return nil, err
	}
	defer func() { failure = errors.Join(failure, uplink.Close()) }()
	downlink, err := voicepcm.OpenMU300PCM("dump")
	if err != nil {
		return nil, err
	}
	defer func() { failure = errors.Join(failure, downlink.Close()) }()
	if err := downlink.Start(); err != nil {
		return nil, err
	}
	results := make(chan streamReport, 2)
	go func() { results <- measureStream("uplink", uplink, uplink.Geometry, seconds) }()
	go func() { results <- measureStream("dump", downlink, downlink.Geometry, seconds) }()
	for range 2 {
		result := <-results
		streams = append(streams, result)
		if result.Error != "" {
			failure = errors.Join(failure, fmt.Errorf("%s: %s", result.Mode, result.Error))
		}
	}
	return
}
