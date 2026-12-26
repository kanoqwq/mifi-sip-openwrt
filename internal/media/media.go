package media

import (
	"context"
	"errors"
	"fmt"
	"net"
	"strconv"
	"strings"
)

func logf(string, ...any) {} // Do not log client addresses or DTMF digits.

type Offer struct {
	Address        *net.UDPAddr
	TelephoneEvent int
}

func ParseSDP(body []byte, peer net.IP) (Offer, error) {
	if peer.To4() == nil || peer.IsUnspecified() {
		return Offer{}, errors.New("invalid_media_peer")
	}
	result := Offer{TelephoneEvent: -1}
	ip := append(net.IP{}, peer...)
	port := 0
	audio := false
	selected := false
	formats := map[string]bool{}
	pcmu := false
	for _, line := range strings.Split(strings.ReplaceAll(string(body), "\r\n", "\n"), "\n") {
		fields := strings.Fields(line)
		if strings.HasPrefix(line, "c=IN IP4 ") && len(fields) == 3 && (!selected || audio) {
			candidate := net.ParseIP(fields[2])
			if candidate == nil || candidate.IsUnspecified() || candidate.IsMulticast() {
				return result, errors.New("invalid_sdp_address")
			}
			ip = candidate
		}
		if strings.HasPrefix(line, "m=") {
			audio = !selected && len(fields) >= 4 && fields[0] == "m=audio"
			if audio {
				selected = true
				if fields[2] != "RTP/AVP" && fields[2] != "RTP/AVPF" {
					return result, errors.New("unsupported_sdp_transport")
				}
				var e error
				port, e = strconv.Atoi(fields[1])
				if e != nil || port < 1 || port > 65535 {
					return result, errors.New("invalid_sdp_port")
				}
				for _, f := range fields[3:] {
					formats[f] = true
					if f == "0" {
						pcmu = true
					}
				}
			}
		}
		if audio && strings.HasPrefix(line, "a=rtpmap:") && len(fields) == 2 && strings.EqualFold(fields[1], "telephone-event/8000") {
			n, e := strconv.Atoi(strings.TrimPrefix(fields[0], "a=rtpmap:"))
			if e == nil && n >= 96 && n <= 127 && formats[strconv.Itoa(n)] {
				result.TelephoneEvent = n
			}
		}
		if audio && (line == "a=inactive" || line == "a=sendonly" || line == "a=recvonly") {
			return result, errors.New("duplex_audio_required")
		}
		if audio && strings.HasPrefix(line, "a=rtpmap:0 ") && len(fields) == 2 && !strings.EqualFold(fields[1], "PCMU/8000") {
			return result, errors.New("invalid_pcmu_mapping")
		}
	}
	if !pcmu || port == 0 {
		return result, errors.New("pcmu_offer_required")
	}
	// The authenticated signaling endpoint constrains media. Do not turn SDP
	// into an arbitrary packet relay; symmetric RTP may learn its port only.
	if !ip.Equal(peer) {
		ip = peer
	}
	result.Address = &net.UDPAddr{IP: ip, Port: port}
	return result, nil
}
func SDP(ip string, port, event int) []byte {
	extras := ""
	payloads := "0"
	if event >= 96 && event <= 127 {
		payloads += " " + strconv.Itoa(event)
		extras = fmt.Sprintf("a=rtpmap:%d telephone-event/8000\r\na=fmtp:%d 0-16\r\n", event, event)
	}
	return []byte(fmt.Sprintf("v=0\r\no=e5sip 1 1 IN IP4 %s\r\ns=E5 Cellular\r\nc=IN IP4 %s\r\nt=0 0\r\nm=audio %d RTP/AVP %s\r\na=rtpmap:0 PCMU/8000\r\n%sa=ptime:20\r\na=sendrecv\r\n", ip, ip, port, payloads, extras))
}

type Stream interface {
	Port() int
	SetPeer(Offer)
	Start(context.Context) error
	Close()
}
type Provider interface {
	Ready() error
	Reserve(context.Context, int, net.IP) (Stream, error)
}
type Unavailable struct{ Reason string }

func (u Unavailable) Ready() error {
	if u.Reason != "" {
		return errors.New(u.Reason)
	}
	return errors.New("media_profile_not_ready")
}
func (u Unavailable) Reserve(context.Context, int, net.IP) (Stream, error) {
	return nil, u.Ready()
}
func (s *RTPSession) SetPeer(offer Offer) {
	s.mu.Lock()
	s.remote = offer.Address
	s.remoteLearned = false
	s.telephoneEventPT = offer.TelephoneEvent
	s.mu.Unlock()
}
