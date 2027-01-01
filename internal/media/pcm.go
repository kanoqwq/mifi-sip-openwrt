package media

import "context"

// PCMStream uses the very same exclusive ALSA bridge as SIP, without an RTP
// socket or a second consumer of the downlink. Samples are mono PCM16 at the call media rate.
type PCMStream interface {
	Stream
	Uplink() chan<- []int16
	Downlink() <-chan []int16
}

type PCMProvider interface {
	ReservePCM(context.Context, int) (PCMStream, error)
}

func NewPCMSession() *RTPSession {
	return &RTPSession{FromClient: make(chan []int16, 12), ToClient: make(chan []int16, 12),
		DTMF: make(chan rune, 16), telephoneEventPT: -1, done: make(chan struct{})}
}
func (s *RTPSession) Uplink() chan<- []int16   { return s.FromClient }
func (s *RTPSession) Downlink() <-chan []int16 { return s.ToClient }

func EncodePCMU(pcm []int16) []byte {
	b := make([]byte, len(pcm))
	for i, sample := range pcm {
		b[i] = linearToUlaw(sample)
	}
	return b
}
func DecodePCMU(b []byte) []int16 {
	pcm := make([]int16, len(b))
	for i, sample := range b {
		pcm[i] = ulawToLinear(sample)
	}
	return pcm
}
