package media

import (
	"encoding/binary"
	"net"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

func TestSDPNegotiationAndConstrainedPeer(t *testing.T) {
	peer := net.ParseIP("127.0.0.1")
	body := SDP("192.168.99.99", 20000, 103)
	offer, err := ParseSDP(body, peer)
	if err != nil || offer.TelephoneEvent != 103 || !offer.Address.IP.Equal(peer) {
		t.Fatal(offer, err)
	}
	if _, err = ParseSDP([]byte(strings.Replace(string(body), "PCMU/8000", "PCMU/8000/1", 1)), peer); err != nil {
		t.Fatal("valid PCMU/8000/1 mapping rejected", err)
	}
	for _, bad := range []string{strings.Replace(string(body), "RTP/AVP", "RTP/SAVP", 1), strings.Replace(string(body), "sendrecv", "inactive", 1), strings.Replace(string(body), "m=audio 20000", "m=audio 0", 1), strings.Replace(string(body), "PCMU/8000", "PCMA/8000", 1)} {
		if _, err = ParseSDP([]byte(bad), peer); err == nil {
			t.Fatal("invalid offer accepted", bad)
		}
	}
}
func TestNamedPCMResolutionDoesNotUseStockDeviceNumber(t *testing.T) {
	path := filepath.Join(t.TempDir(), "pcm")
	_ = os.WriteFile(path, []byte("00-06: FE_ST_VOICE : playback 1 : capture 1\n00-54: FE_ST_VOICE_PCM_P : playback 1\n00-10: FE_ST_VOICE_C : capture 1\n00-11: FE_ST_VOICE_C_OTHER : capture 1\n"), 0600)
	play, capture, err := resolveEndpoints(Profile{Playback: "FE_ST_VOICE_PCM_P", Capture: "FE_ST_VOICE_C"}, path)
	if err != nil || play != "hw:0,54" || capture != "hw:0,10" {
		t.Fatal(play, capture, err)
	}
}

func TestRTPAllowsNewSignalingIPAndDropsOldIP(t *testing.T) {
	oldIP, newIP := net.ParseIP("127.0.0.1"), net.ParseIP("127.0.0.2")
	session, err := NewBoundRTPSession(oldIP, oldIP, 0, 0)
	if err != nil {
		t.Fatal(err)
	}
	defer session.Close()
	client := func(ip net.IP) *net.UDPConn {
		t.Helper()
		conn, err := net.ListenUDP("udp4", &net.UDPAddr{IP: ip})
		if err != nil {
			t.Fatal(err)
		}
		t.Cleanup(func() { conn.Close() })
		return conn
	}
	old, current := client(oldIP), client(newIP)
	address := current.LocalAddr().(*net.UDPAddr)
	offer, err := ParseSDP(SDP(oldIP.String(), address.Port, 101), newIP)
	if err != nil {
		t.Fatal(err)
	}
	session.SetPeer(offer)
	destination := &net.UDPAddr{IP: oldIP, Port: session.Port()}
	if _, err := old.WriteToUDP(append([]byte{0x80}, make([]byte, 12)...), destination); err != nil {
		t.Fatal(err)
	}
	select {
	case <-session.FromClient:
		t.Fatal("previous client IP was accepted")
	case <-time.After(100 * time.Millisecond):
	}
	if _, err := current.WriteToUDP(append([]byte{0x80}, make([]byte, 12)...), destination); err != nil {
		t.Fatal(err)
	}
	select {
	case <-session.FromClient:
	case <-time.After(time.Second):
		t.Fatal("new signaling IP was rejected")
	}
}

func TestRTPDuplexAndTelephoneEventDedup(t *testing.T) {
	peer := net.ParseIP("127.0.0.1")
	session, err := NewBoundRTPSession(peer, peer, 0, 0)
	if err != nil {
		t.Fatal(err)
	}
	defer session.Close()
	client, err := net.ListenUDP("udp4", &net.UDPAddr{IP: peer})
	if err != nil {
		t.Fatal(err)
	}
	defer client.Close()
	session.SetPeer(Offer{Address: client.LocalAddr().(*net.UDPAddr), TelephoneEvent: 103})
	packet := make([]byte, 172)
	packet[0] = 0x80
	packet[1] = 0
	binary.BigEndian.PutUint32(packet[8:], 123)
	for i := 12; i < len(packet); i++ {
		packet[i] = linearToUlaw(1200)
	}
	target := &net.UDPAddr{IP: peer, Port: session.Port()}
	_, err = client.WriteToUDP(packet, target)
	if err != nil {
		t.Fatal(err)
	}
	select {
	case pcm := <-session.FromClient:
		if len(pcm) != 160 || pcm[0] < 1000 {
			t.Fatal("RTP decode failed")
		}
	case <-time.After(time.Second):
		t.Fatal("uplink RTP missing")
	}
	pcm := make([]int16, 160)
	for i := range pcm {
		pcm[i] = -2000
	}
	session.ToClient <- pcm
	client.SetReadDeadline(time.Now().Add(time.Second))
	got := false
	buffer := make([]byte, 2048)
	for !got {
		n, _, err := client.ReadFromUDP(buffer)
		if err != nil {
			t.Fatal(err)
		}
		pt, _, _, data, ok := parseRTPPacket(buffer[:n])
		if ok && pt == 0 && len(data) == 160 && ulawToLinear(data[0]) < -1500 {
			got = true
		}
	}
	event := make([]byte, 16)
	event[0] = 0x80
	event[1] = 103
	binary.BigEndian.PutUint32(event[4:], 8000)
	binary.BigEndian.PutUint32(event[8:], 123)
	event[12] = 5
	event[13] = 0x80
	for i := 0; i < 3; i++ {
		client.WriteToUDP(event, target)
	}
	select {
	case digit := <-session.DTMF:
		if digit != '5' {
			t.Fatal(digit)
		}
	case <-time.After(time.Second):
		t.Fatal("DTMF missing")
	}
	select {
	case <-session.DTMF:
		t.Fatal("repeated DTMF event")
	case <-time.After(30 * time.Millisecond):
	}
}
