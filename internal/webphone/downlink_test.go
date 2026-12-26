package webphone

import (
	"context"
	"testing"
	"time"

	"github.com/pion/interceptor"
	"github.com/pion/rtp"
	"github.com/pion/webrtc/v4"
)

// Bind the actual Pion packetizer to an in-memory RTP sink: no modem, audio
// device or network. Assert the wire clock and payload, not helper internals.
type audioWire struct{ packets []rtp.Packet }

func (w *audioWire) WriteRTP(h *rtp.Header, p []byte) (int, error) {
	w.packets = append(w.packets, rtp.Packet{Header: *h, Payload: append([]byte(nil), p...)})
	return len(p), nil
}
func (w *audioWire) Write(p []byte) (int, error) { panic("unexpected raw write") }
func (w *audioWire) CodecParameters() []webrtc.RTPCodecParameters {
	return []webrtc.RTPCodecParameters{{RTPCodecCapability: webrtc.RTPCodecCapability{MimeType: webrtc.MimeTypePCMU, ClockRate: 8000, Channels: 1}, PayloadType: 0}}
}
func (w *audioWire) HeaderExtensions() []webrtc.RTPHeaderExtensionParameter { return nil }
func (w *audioWire) SSRC() webrtc.SSRC                                      { return 1234 }
func (w *audioWire) SSRCRetransmission() webrtc.SSRC                        { return 0 }
func (w *audioWire) SSRCForwardErrorCorrection() webrtc.SSRC                { return 0 }
func (w *audioWire) WriteStream() webrtc.TrackLocalWriter                   { return w }
func (w *audioWire) ID() string                                             { return "fixture" }
func (w *audioWire) RTCPReader() interceptor.RTCPReader                     { return nil }

func TestDownlinkWireClockAcrossIdleCalls(t *testing.T) {
	for _, gap := range []time.Duration{20 * time.Millisecond, 3 * time.Second, 2 * time.Hour, 7 * 24 * time.Hour} {
		t.Run(gap.String(), func(t *testing.T) {
			track, err := webrtc.NewTrackLocalStaticSample(webrtc.RTPCodecCapability{MimeType: webrtc.MimeTypePCMU, ClockRate: 8000, Channels: 1}, "audio", "fixture")
			if err != nil {
				t.Fatal(err)
			}
			wire := &audioWire{}
			if _, err = track.Bind(wire); err != nil {
				t.Fatal(err)
			}
			s := &Session{track: track}
			start := time.Unix(100, 0)
			for i, at := range []time.Time{start, start.Add(gap), start.Add(gap + 20*time.Millisecond)} {
				if err = s.writeDownlink(context.Background(), make([]int16, 160), i != 2, at); err != nil {
					t.Fatal(err)
				}
			}
			if len(wire.packets) != 3 {
				t.Fatal("idle gap emitted media packets", len(wire.packets))
			}
			want := uint32(gap / (125 * time.Microsecond))
			if got := wire.packets[1].Timestamp - wire.packets[0].Timestamp; got != want {
				t.Fatalf("RTP clock lost idle time: got %d ticks, want %d", got, want)
			}
			if got := wire.packets[2].Timestamp - wire.packets[1].Timestamp; got != 160 {
				t.Fatalf("normal frame clock changed: %d", got)
			}
			for i, p := range wire.packets {
				if p.SSRC != 1234 || len(p.Payload) != 160 {
					t.Fatal("payload or stream identity changed")
				}
				if i > 0 && p.SequenceNumber-wire.packets[i-1].SequenceNumber != 1 {
					t.Fatal("idle gap counted as packet loss")
				}
			}
			ctx, cancel := context.WithCancel(context.Background())
			cancel()
			if s.writeDownlink(ctx, make([]int16, 160), true, start.Add(gap+time.Second)) == nil {
				t.Fatal("cancelled call emitted audio")
			}
			if len(wire.packets) != 3 {
				t.Fatal("cancelled call added packets")
			}
		})
	}
}
