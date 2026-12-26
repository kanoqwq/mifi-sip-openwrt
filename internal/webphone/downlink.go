package webphone

import (
	"context"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/media"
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
	if resume && !s.lastAudioAt.IsZero() {
		gap := now.Sub(s.lastAudioAt) - s.lastAudioDuration
		if gap > 0 {
			// RTP wraps at 32 bits; normalize before passing the duration to
			// Pion so even long-lived idle peers stay within its tick range.
			ticks := uint32(gap / (time.Second / 8000))
			if ticks != 0 {
				if err := s.track.WriteSample(pionmedia.Sample{Duration: time.Duration(ticks) * (time.Second / 8000)}); err != nil {
					return err
				}
			}
		}
	}
	for len(pcm) > 0 {
		if err := ctx.Err(); err != nil {
			return err
		}
		n := len(pcm)
		if n > 160 {
			n = 160
		}
		duration := time.Duration(n) * time.Second / 8000
		if err := s.track.WriteSample(pionmedia.Sample{Data: media.EncodePCMU(pcm[:n]), Duration: duration}); err != nil {
			return err
		}
		s.lastAudioAt, s.lastAudioDuration = now, duration
		pcm = pcm[n:]
	}
	return nil
}
