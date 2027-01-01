package webphone

import (
	"context"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/media"
	"github.com/pion/opus"
	pionmedia "github.com/pion/webrtc/v4/pkg/media"
)

func (s *Session) writeDownlink(ctx context.Context, pcm []int16, resume bool, now time.Time) error {
	s.audioMu.Lock()
	defer s.audioMu.Unlock()
	if err := ctx.Err(); err != nil {
		return err
	}
	if len(pcm) == 0 {
		return nil
	}
	// A web peer survives individual calls. Pion advances the sample track's
	// RTP clock only on WriteSample, while RTCP sender reports continue using
	// elapsed time. After an idle call gap, continuing at the previous sample
	// timestamp puts new speech behind that clock. Advance just the timestamp
	// on the first new-call frame: an empty sample emits no RTP or fake loss.
	// No keepalive media, timer or polling is needed while no call is active.
	rate, clock := 8000, int64(8000)
	if s.opusEncoder != nil {
		rate, clock = 16000, 48000
	}
	if resume && !s.lastAudioAt.IsZero() {
		gap := now.Sub(s.lastAudioAt) - s.lastAudioDuration
		if gap > 0 {
			// RTP wraps at 32 bits; normalize before passing the duration to
			// Pion so even long-lived idle peers stay within its tick range.
			ticks := uint32(gap/time.Second)*uint32(clock) + uint32(int64(gap%time.Second)*clock/int64(time.Second))
			if ticks != 0 {
				if err := s.track.WriteSample(pionmedia.Sample{Duration: (time.Duration(ticks)*time.Second + time.Duration(clock-1)) / time.Duration(clock)}); err != nil {
					return err
				}
			}
		}
	}
	for len(pcm) > 0 {
		if err := ctx.Err(); err != nil {
			return err
		}
		n := min(len(pcm), rate/50)
		duration := time.Duration(n) * time.Second / time.Duration(rate)
		var payload []byte
		if s.opusEncoder == nil {
			payload = media.EncodePCMU(pcm[:n])
		} else {
			var frame [320]int16
			var encoded [1275]byte
			copy(frame[:], pcm[:n])
			size, err := s.opusEncoder.EncodeSILK(frame[:], opus.BandwidthWideband, encoded[:])
			if err != nil {
				return err
			}
			payload, duration = encoded[:size], 20*time.Millisecond
		}
		if err := s.track.WriteSample(pionmedia.Sample{Data: payload, Duration: duration}); err != nil {
			return err
		}
		s.lastAudioAt, s.lastAudioDuration = now, duration
		pcm = pcm[n:]
	}
	return nil
}
