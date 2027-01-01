package media

import (
	"net"
	"slices"
	"testing"

	"github.com/gotranspile/g722"
)

func TestG722OfferAnswerPreferenceAndFallback(t *testing.T) {
	ip := net.IPv4(127, 0, 0, 1)
	both := AudioSDP(ip.String(), 4050, 101, true, true)
	wide, err := ParseSDP(both, ip, true)
	if err != nil || wide.G722Payload != 9 || wide.TelephoneEvent != 101 {
		t.Fatal(wide, err)
	}
	for _, offer := range [][]byte{both, SDP(ip.String(), 4050, 101)} {
		narrow, err := ParseSDP(offer, ip, false)
		if err != nil || narrow.G722Payload != 0 || narrow.TelephoneEvent != 101 {
			t.Fatal(narrow, err)
		}
	}
	if narrow, err := ParseSDP(SDP(ip.String(), 4050, 101), ip, true); err != nil || narrow.G722Payload != 0 {
		t.Fatal(narrow, err)
	}
	wideOnly := AudioSDP(ip.String(), 4050, 101, true, false)
	if _, err := ParseSDP(wideOnly, ip); err == nil {
		t.Fatal("G.722-only answer accepted with wideband disabled")
	}
}

func TestG722PlayoutReordersBeforeDecodeAcrossTimestampWrap(t *testing.T) {
	var frames [4][samplesPerPkt]byte
	encoder := g722.NewEncoder(64000, 0)
	var pcm [samplesPerPkt * 2]int16
	for i := range frames {
		for j := range pcm {
			pcm[j] = int16((i*41+j)%117-58) * 200
		}
		if n := encoder.Encode(frames[i][:], pcm[:]); n != samplesPerPkt {
			t.Fatal("invalid 20 ms G.722 payload", n)
		}
	}
	origin := ^uint32(0) - samplesPerPkt/2
	var window g722Window
	window.push(1, origin, frames[0][:])
	window.push(1, origin+2*samplesPerPkt, frames[2][:])
	window.push(1, origin+samplesPerPkt, frames[1][:])
	window.push(1, origin+samplesPerPkt, frames[0][:]) // duplicate
	if frame := window.play(); frame != nil {
		t.Fatal("no startup jitter margin")
	}
	decoder := g722.NewDecoder(64000, 0)
	for i := 0; i < 3; i++ {
		decoder.Decode(pcm[:], frames[i][:])
		if got := window.play(); !slices.Equal(pcm[:], got) {
			t.Fatalf("incorrect decoder state at frame %d", i)
		}
	}
	if got := window.play(); !slices.Equal(make([]int16, len(pcm)), got) {
		t.Fatal("missing frame did not play silence")
	}
	window.push(1, origin+3*samplesPerPkt, frames[3][:]) // late
	if got := window.play(); !slices.Equal(make([]int16, len(pcm)), got) {
		t.Fatal("late frame shifted the playout timeline")
	}
}
