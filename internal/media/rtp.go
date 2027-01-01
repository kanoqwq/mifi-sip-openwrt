package media

import (
	"encoding/binary"
	"math/rand"
	"net"
	"sync"
	"time"

	"github.com/gotranspile/g722"
)

// RTPSession carries one negotiated SIP audio codec and exchanges 16-bit
// mono PCM with the cellular audio bridge.
//
// The remote address is learned from the first packet that arrives rather than
// trusted from the SDP. Phones routinely advertise an address they cannot
// actually send from, and the previous server's own log ("learned caller addr")
// shows it did the same thing for the same reason.
type RTPSession struct {
	conn *net.UDPConn
	port int

	mu               sync.Mutex
	remote           *net.UDPAddr
	peerIP           net.IP
	remoteLearned    bool
	telephoneEventPT int
	g722Payload      int
	localWideband    bool
	g722Input        g722Window

	// Mono 16-bit PCM at the rate selected for this call, both ways.
	FromClient chan []int16 // audio the SIP client sent
	ToClient   chan []int16 // audio to play out to the SIP client
	DTMF       chan rune    // one event per physical key press

	dtmfSeen      bool
	lastDTMFSSRC  uint32
	lastDTMFTS    uint32
	lastDTMFEvent byte

	closeOnce sync.Once
	done      chan struct{}
}

const (
	rtpHeaderLen   = 12
	payloadPCMU    = 0
	samplesPerPkt  = 160 // 20 ms at 8 kHz
	packetInterval = 20 * time.Millisecond
)

// NewRTPSession binds an even port in the usual RTP range.
func NewRTPSession(basePort, maxPort int) (*RTPSession, error) {
	return NewBoundRTPSession(nil, nil, basePort, maxPort)
}

func NewBoundRTPSession(local, peer net.IP, basePort, maxPort int) (*RTPSession, error) {
	var lastErr error
	for p := basePort; p <= maxPort; p += 2 {
		conn, err := net.ListenUDP("udp4", &net.UDPAddr{IP: local, Port: p})
		if err != nil {
			lastErr = err
			continue
		}
		s := &RTPSession{
			conn:       conn,
			port:       conn.LocalAddr().(*net.UDPAddr).Port,
			peerIP:     append(net.IP{}, peer...),
			FromClient: make(chan []int16, 12),
			ToClient:   make(chan []int16, 12),
			DTMF:       make(chan rune, 16),
			// Dynamic RTP payloads are 96-127. A negative value means the
			// current SDP did not negotiate telephone-event.
			telephoneEventPT: -1,
			done:             make(chan struct{}),
		}
		go s.readLoop()
		go s.writeLoop()
		return s, nil
	}
	return nil, lastErr
}

func (s *RTPSession) SetWideband(enabled bool) {
	s.mu.Lock()
	s.localWideband = enabled
	s.mu.Unlock()
}

func (s *RTPSession) SampleRate() int {
	s.mu.Lock()
	defer s.mu.Unlock()
	if s.g722Payload != 0 || s.localWideband {
		return 16000
	}
	return 8000
}

func (s *RTPSession) Port() int { return s.port }

func (s *RTPSession) SetTelephoneEventPayload(payload int) {
	s.mu.Lock()
	s.telephoneEventPT = payload
	s.mu.Unlock()
}

func (s *RTPSession) Close() {
	s.closeOnce.Do(func() {
		close(s.done)
		if s.conn != nil {
			s.conn.Close()
		}
	})
}

func (s *RTPSession) readLoop() {
	buf := make([]byte, 2048)
	for {
		select {
		case <-s.done:
			return
		default:
		}
		s.conn.SetReadDeadline(time.Now().Add(time.Second))
		n, addr, err := s.conn.ReadFromUDP(buf)
		if err != nil {
			if ne, ok := err.(net.Error); ok && ne.Timeout() {
				continue
			}
			return
		}
		payloadType, timestamp, ssrc, payload, ok := parseRTPPacket(buf[:n])
		if !ok {
			continue
		}
		s.mu.Lock()
		if len(s.peerIP) > 0 && !s.peerIP.Equal(addr.IP) {
			s.mu.Unlock()
			continue
		}
		audioPT, eventPT := s.g722Payload, s.telephoneEventPT
		if payloadType != audioPT && payloadType != eventPT {
			s.mu.Unlock()
			continue
		}
		if len(payload) == 0 {
			s.mu.Unlock()
			continue
		}
		if !s.remoteLearned {
			s.remote = addr
			s.remoteLearned = true
			logf("rtp %d: learned peer %s", s.port, addr)
		}
		if s.remote.String() != addr.String() {
			s.mu.Unlock()
			continue
		}
		if audioPT != 0 && payloadType == audioPT {
			s.g722Input.push(ssrc, timestamp, payload)
			s.mu.Unlock()
			continue
		}
		s.mu.Unlock()

		if payloadType == eventPT {
			s.receiveTelephoneEvent(ssrc, timestamp, payload)
			continue
		}
		// The SDP answer only accepts G.711 µ-law plus telephone-event. Do not
		// decode an unknown dynamic payload as µ-law noise.
		if payloadType != payloadPCMU {
			continue
		}
		pcm := make([]int16, len(payload))
		for i, b := range payload {
			pcm[i] = ulawToLinear(b)
		}
		select {
		case s.FromClient <- pcm:
		default: // drop rather than stall the reader; audio is real-time
		}
	}
}

// parseRTPPacket returns the media payload after CSRC, header-extension and
// padding fields have been removed.
func parseRTPPacket(packet []byte) (
	payloadType int,
	timestamp uint32,
	ssrc uint32,
	payload []byte,
	ok bool,
) {
	if len(packet) < rtpHeaderLen || packet[0]>>6 != 2 {
		return 0, 0, 0, nil, false
	}
	headerLen := rtpHeaderLen + int(packet[0]&0x0f)*4
	if len(packet) < headerLen {
		return 0, 0, 0, nil, false
	}
	if packet[0]&0x10 != 0 {
		if len(packet) < headerLen+4 {
			return 0, 0, 0, nil, false
		}
		extensionWords := int(binary.BigEndian.Uint16(packet[headerLen+2:]))
		headerLen += 4 + extensionWords*4
		if len(packet) < headerLen {
			return 0, 0, 0, nil, false
		}
	}
	end := len(packet)
	if packet[0]&0x20 != 0 {
		padding := int(packet[end-1])
		if padding == 0 || padding > end-headerLen {
			return 0, 0, 0, nil, false
		}
		end -= padding
	}
	return int(packet[1] & 0x7f),
		binary.BigEndian.Uint32(packet[4:8]),
		binary.BigEndian.Uint32(packet[8:12]),
		packet[headerLen:end],
		true
}

func telephoneEventDigit(event byte) (rune, bool) {
	switch {
	case event <= 9:
		return rune('0' + event), true
	case event == 10:
		return '*', true
	case event == 11:
		return '#', true
	case event >= 12 && event <= 15:
		return rune('A' + event - 12), true
	default:
		return 0, false
	}
}

func (s *RTPSession) receiveTelephoneEvent(ssrc, timestamp uint32, payload []byte) {
	if len(payload) < 4 {
		return
	}
	event := payload[0]
	digit, ok := telephoneEventDigit(event)
	if !ok {
		return
	}

	// RFC 4733 repeats the same event packet while the key is held and repeats
	// the end packet for reliability. Its RTP timestamp stays fixed for that
	// physical key press, so this tuple is a stable de-duplication key.
	s.mu.Lock()
	duplicate := s.dtmfSeen &&
		s.lastDTMFSSRC == ssrc &&
		s.lastDTMFTS == timestamp &&
		s.lastDTMFEvent == event
	if !duplicate {
		s.dtmfSeen = true
		s.lastDTMFSSRC = ssrc
		s.lastDTMFTS = timestamp
		s.lastDTMFEvent = event
	}
	s.mu.Unlock()
	if duplicate {
		return
	}
	select {
	case s.DTMF <- digit:
	default:
		logf("rtp %d: DTMF queue full, dropping %c", s.port, digit)
	}
}

func (s *RTPSession) writeLoop() {
	seq := uint16(rand.Intn(0xFFFF))
	ts := rand.Uint32()
	ssrc := rand.Uint32()
	ticker := time.NewTicker(packetInterval)
	defer ticker.Stop()

	var encoder *g722.Encoder
	silence := make([]int16, samplesPerPkt*2)
	packet := make([]byte, rtpHeaderLen+samplesPerPkt)

	for {
		select {
		case <-s.done:
			return
		case <-ticker.C:
		}

		s.mu.Lock()
		remote, audioPT := s.remote, s.g722Payload
		if audioPT != 0 {
			if pcm := s.g722Input.play(); pcm != nil {
				select {
				case s.FromClient <- pcm:
				default:
				}
			}
		}
		s.mu.Unlock()
		if remote == nil {
			continue
		}
		frameSamples := samplesPerPkt
		if audioPT != 0 {
			frameSamples *= 2
			if encoder == nil {
				encoder = g722.NewEncoder(64000, 0)
			}
		}

		var pcm []int16
		select {
		case pcm = <-s.ToClient:
		default:
			// Comfort noise beats a gap: a stalled stream makes some clients
			// tear the call down.
			pcm = silence
		}
		if len(pcm) < frameSamples {
			padded := make([]int16, frameSamples)
			copy(padded, pcm)
			pcm = padded
		}
		pcm = pcm[:frameSamples]

		packet[0] = 0x80
		packet[1] = byte(audioPT)
		binary.BigEndian.PutUint16(packet[2:], seq)
		binary.BigEndian.PutUint32(packet[4:], ts)
		binary.BigEndian.PutUint32(packet[8:], ssrc)
		if audioPT == 0 {
			for i, v := range pcm {
				packet[rtpHeaderLen+i] = linearToUlaw(v)
			}
		} else {
			encoder.Encode(packet[rtpHeaderLen:], pcm)
		}
		s.conn.WriteToUDP(packet, remote)

		seq++
		ts += samplesPerPkt
	}
}

// ─── G.711 µ-law (ITU-T G.711) ───────────────────────────────────────────

const (
	ulawBias = 0x84
	ulawClip = 32635
)

func linearToUlaw(sample int16) byte {
	sign := 0
	v := int(sample)
	if v < 0 {
		v = -v
		sign = 0x80
	}
	if v > ulawClip {
		v = ulawClip
	}
	v += ulawBias

	exponent := 7
	for mask := 0x4000; mask != 0 && v&mask == 0 && exponent > 0; mask >>= 1 {
		exponent--
	}
	mantissa := (v >> (exponent + 3)) & 0x0F
	return byte(^(sign | (exponent << 4) | mantissa))
}

func ulawToLinear(u byte) int16 {
	u = ^u
	sign := int(u) & 0x80
	exponent := (int(u) >> 4) & 0x07
	mantissa := int(u) & 0x0F
	v := ((mantissa << 3) + ulawBias) << exponent
	v -= ulawBias
	if sign != 0 {
		return int16(-v)
	}
	return int16(v)
}
