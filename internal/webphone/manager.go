package webphone

import (
	"bytes"
	"context"
	"crypto/rand"
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"errors"
	"io"
	"net"
	"strconv"
	"strings"
	"sync"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/gateway"
	"github.com/kanoqwq/e5-sip-gateway/internal/media"
	"github.com/kanoqwq/e5-sip-gateway/internal/recordings"
	"github.com/pion/interceptor"
	"github.com/pion/opus"
	"github.com/pion/sdp/v3"
	"github.com/pion/webrtc/v4"
)

type Manager struct {
	OnSessionClosed func(string)
	Records         *recordings.Manager
	OnSlotsChanged  func() error
	Gateway         *gateway.Server
	mu              sync.Mutex
	sessions        map[string]*Session
	closed          bool
}
type Answer struct {
	ID  string `json:"id"`
	SDP string `json:"sdp"`
}
type Session struct {
	commandMu                  sync.Mutex
	policy                     func(string) error
	slot                       int
	manager                    *Manager
	id, owner                  string
	pc                         *webrtc.PeerConnection
	track                      *webrtc.TrackLocalStaticSample
	opusEncoder                *opus.Encoder
	audioMu                    sync.Mutex
	lastAudioAt                time.Time
	lastAudioDuration          time.Duration
	ctx                        context.Context
	cancel                     context.CancelFunc
	mu                         sync.Mutex
	dc                         *webrtc.DataChannel
	pcm                        media.PCMStream
	remoteAudio                bool
	callID                     string
	once                       sync.Once
	timer, lease, disconnected *time.Timer
}

func validateOffer(sdp string) error {
	if len(sdp) < 20 || len(sdp) > 98304 {
		return errors.New("invalid_webrtc_offer")
	}
	audio, application := 0, 0
	for _, line := range strings.Split(strings.ReplaceAll(sdp, "\r\n", "\n"), "\n") {
		if strings.HasPrefix(line, "m=audio ") {
			audio++
		} else if strings.HasPrefix(line, "m=application ") {
			application++
		} else if strings.HasPrefix(line, "m=") {
			return errors.New("audio_only")
		}
	}
	if audio != 1 || application != 1 {
		return errors.New("audio_and_control_required")
	}
	return nil
}
func privateOffer(sdp string) string {
	lines := []string{}
	for _, line := range strings.Split(strings.ReplaceAll(sdp, "\r\n", "\n"), "\n") {
		if strings.HasPrefix(line, "a=candidate:") {
			f := strings.Fields(line)
			if len(f) < 8 || !strings.EqualFold(f[2], "udp") {
				continue
			}
			if ip := net.ParseIP(f[4]); ip != nil {
				if ip.To4() == nil || (!ip.IsPrivate() && !ip.IsLoopback()) {
					continue
				}
			} else if !strings.HasSuffix(f[4], ".local") || len(f[4]) > 128 {
				continue
			}
		}
		lines = append(lines, line)
	}
	return strings.Join(lines, "\r\n")
}
func audioAnswer(sdp string, payload webrtc.PayloadType) bool {
	for _, line := range strings.Split(strings.ReplaceAll(sdp, "\r\n", "\n"), "\n") {
		if !strings.HasPrefix(line, "m=audio ") {
			continue
		}
		f := strings.Fields(line)
		if len(f) < 4 || f[1] == "0" {
			return false
		}
		for _, pt := range f[3:] {
			if pt == strconv.Itoa(int(payload)) {
				return true
			}
		}
	}
	return false
}
func webCodec(offer string, wideband bool) webrtc.RTPCodecParameters {
	narrow := webrtc.RTPCodecParameters{RTPCodecCapability: webrtc.RTPCodecCapability{
		MimeType: webrtc.MimeTypePCMU, ClockRate: 8000, Channels: 1,
	}}
	var desc sdp.SessionDescription
	if !wideband || desc.UnmarshalString(offer) != nil {
		return narrow
	}
	for _, section := range desc.MediaDescriptions {
		if section.MediaName.Media != "audio" || section.MediaName.Port.Value == 0 {
			continue
		}
		for _, format := range section.MediaName.Formats {
			pt, err := strconv.ParseUint(format, 10, 7)
			if err != nil || pt < 96 {
				continue
			}
			mapping, err := desc.GetCodecForPayloadType(uint8(pt))
			if err == nil && strings.EqualFold(mapping.Name, "opus") && mapping.ClockRate == 48000 && mapping.EncodingParameters == "2" {
				return webrtc.RTPCodecParameters{RTPCodecCapability: webrtc.RTPCodecCapability{
					MimeType: webrtc.MimeTypeOpus, ClockRate: 48000, Channels: 2,
				}, PayloadType: webrtc.PayloadType(pt)}
			}
		}
	}
	return narrow
}

func (m *Manager) Create(ctx context.Context, offer string, slot int) (Answer, error) {
	return m.create(ctx, offer, slot, nil, nil)
}

// CreateAuthorized keeps API capability checks in the same command owner as
// the existing web phone, including commands arriving over its data channel.
func (m *Manager) CreateAuthorized(ctx context.Context, offer string, slot int, policy func(string) error, expires *time.Time) (Answer, error) {
	if policy == nil {
		return Answer{}, errors.New("authorization_required")
	}
	if e := policy("media"); e != nil {
		return Answer{}, e
	}
	return m.create(ctx, offer, slot, policy, expires)
}
func (m *Manager) create(ctx context.Context, offer string, slot int, policy func(string) error, expires *time.Time) (Answer, error) {
	if slot < 0 || slot > 1 {
		return Answer{}, errors.New("invalid_slot")
	}
	if m.Gateway == nil {
		return Answer{}, errors.New("gateway_unavailable")
	}
	if err := validateOffer(offer); err != nil {
		return Answer{}, err
	}
	codec := webCodec(offer, m.Gateway.Settings().PreferWideband)
	var encoder *opus.Encoder
	if codec.MimeType == webrtc.MimeTypeOpus {
		var err error
		encoder, err = opus.NewEncoder(opus.WithBitrate(24000))
		if err != nil {
			codec = webCodec(offer, false)
		}
	}
	var idraw [16]byte
	if _, err := rand.Read(idraw[:]); err != nil {
		return Answer{}, err
	}
	id := hex.EncodeToString(idraw[:])
	m.mu.Lock()
	if m.sessions == nil {
		m.sessions = map[string]*Session{}
	}
	if m.closed || len(m.sessions) >= 4 {
		m.mu.Unlock()
		return Answer{}, errors.New("webphone_busy")
	}
	cctx, cancel := context.WithCancel(context.Background())
	s := &Session{manager: m, id: id, owner: "web-" + id, slot: slot, ctx: cctx, cancel: cancel, policy: policy, opusEncoder: encoder}
	m.sessions[id] = s
	m.mu.Unlock()
	if m.OnSlotsChanged != nil {
		if err := m.OnSlotsChanged(); err != nil {
			s.Shutdown()
			return Answer{}, errors.New("webphone_slot_not_ready")
		}
	}
	success := false
	defer func() {
		if !success {
			s.Shutdown()
		}
	}()
	engine := &webrtc.MediaEngine{}
	if err := engine.RegisterCodec(codec, webrtc.RTPCodecTypeAudio); err != nil {
		return Answer{}, err
	}
	registry := &interceptor.Registry{}
	if err := webrtc.RegisterDefaultInterceptors(engine, registry); err != nil {
		return Answer{}, err
	}
	setting := webrtc.SettingEngine{}
	setting.SetNetworkTypes([]webrtc.NetworkType{webrtc.NetworkTypeUDP4})
	setting.SetIncludeLoopbackCandidate(true)
	setting.SetIPFilter(func(ip net.IP) bool { return ip.To4() != nil && (ip.IsPrivate() || ip.IsLoopback()) })
	api := webrtc.NewAPI(webrtc.WithMediaEngine(engine), webrtc.WithInterceptorRegistry(registry), webrtc.WithSettingEngine(setting))
	pc, err := api.NewPeerConnection(webrtc.Configuration{})
	if err != nil {
		return Answer{}, err
	}
	s.mu.Lock()
	if s.ctx.Err() != nil {
		s.mu.Unlock()
		pc.Close()
		return Answer{}, errors.New("webphone_closed")
	}
	s.pc = pc
	s.mu.Unlock()
	track, err := webrtc.NewTrackLocalStaticSample(codec.RTPCodecCapability, "cellular", "e5sip")
	if err != nil {
		return Answer{}, err
	}
	s.track = track
	sender, err := pc.AddTrack(track)
	if err != nil {
		return Answer{}, err
	}
	go func() {
		for {
			if _, _, e := sender.ReadRTCP(); e != nil {
				return
			}
		}
	}()
	pc.OnTrack(func(t *webrtc.TrackRemote, _ *webrtc.RTPReceiver) {
		if !strings.EqualFold(t.Codec().MimeType, codec.MimeType) || t.Codec().ClockRate != codec.ClockRate {
			return
		}
		s.mu.Lock()
		if s.remoteAudio {
			s.mu.Unlock()
			return
		}
		s.remoteAudio = true
		s.mu.Unlock()
		s.signalMedia()
		var decoder opus.Decoder
		if s.opusEncoder != nil {
			var err error
			decoder, err = opus.NewDecoderWithOutput(16000, 1)
			if err != nil {
				return
			}
		}
		var lastTimestamp uint32
		var lastSSRC uint32
		var haveTimestamp bool
		for {
			packet, _, err := t.ReadRTP()
			if err != nil {
				return
			}
			if len(packet.Payload) < 1 || len(packet.Payload) > 1275 || (s.opusEncoder == nil && len(packet.Payload) > 960) {
				continue
			}
			s.mu.Lock()
			stream := s.pcm
			s.mu.Unlock()
			if stream == nil {
				continue
			}
			var pcm []int16
			if s.opusEncoder == nil {
				pcm = media.DecodePCMU(packet.Payload)
			} else {
				if haveTimestamp && packet.SSRC == lastSSRC && int32(packet.Timestamp-lastTimestamp) <= 0 {
					continue
				}
				if !haveTimestamp || packet.SSRC != lastSSRC {
					if err := decoder.Init(16000, 1); err != nil {
						return
					}
				}
				samples := make([]int16, 1920) // Opus permits packets up to 120 ms.
				n, err := decoder.DecodeToInt16(packet.Payload, samples)
				if err != nil || n == 0 {
					continue
				}
				lastTimestamp, lastSSRC, haveTimestamp = packet.Timestamp, packet.SSRC, true
				pcm = samples[:n]
			}
			select {
			case stream.Uplink() <- pcm:
			case <-s.ctx.Done():
				return
			default:
			}
		}
	})
	pc.OnDataChannel(func(dc *webrtc.DataChannel) {
		s.mu.Lock()
		if dc.Label() != "e5sip-control" || s.dc != nil {
			s.mu.Unlock()
			dc.Close()
			return
		}
		s.dc = dc
		s.mu.Unlock()
		requests := make(chan []byte, 8)
		dc.OnMessage(func(msg webrtc.DataChannelMessage) {
			if !msg.IsString || len(msg.Data) > 2048 {
				return
			}
			select {
			case requests <- append([]byte{}, msg.Data...):
			default:
				go s.Shutdown()
			}
		})
		dc.OnOpen(func() { s.signalMedia(); go s.control(requests); go s.events() })
		dc.OnClose(func() { go s.Shutdown() })
	})
	pc.OnConnectionStateChange(func(state webrtc.PeerConnectionState) {
		s.mu.Lock()
		if state == webrtc.PeerConnectionStateConnected {
			if s.disconnected != nil {
				s.disconnected.Stop()
				s.disconnected = nil
			}
		}
		if state == webrtc.PeerConnectionStateDisconnected && s.disconnected == nil {
			s.disconnected = time.AfterFunc(5*time.Second, func() { go s.Shutdown() })
		}
		s.mu.Unlock()
		if state == webrtc.PeerConnectionStateConnected {
			s.signalMedia()
		}
		if state == webrtc.PeerConnectionStateFailed || state == webrtc.PeerConnectionStateClosed {
			go s.Shutdown()
		}
	})
	s.mu.Lock()
	if s.ctx.Err() != nil {
		s.mu.Unlock()
		return Answer{}, errors.New("webphone_closed")
	}
	s.timer = time.AfterFunc(30*time.Second, func() { go s.Shutdown() })
	lease := 2 * time.Hour
	if expires != nil && time.Until(*expires) < lease {
		lease = time.Until(*expires)
	}
	s.lease = time.AfterFunc(lease, func() { go s.Shutdown() })
	s.mu.Unlock()
	if err = pc.SetRemoteDescription(webrtc.SessionDescription{Type: webrtc.SDPTypeOffer, SDP: privateOffer(offer)}); err != nil {
		return Answer{}, errors.New("invalid_webrtc_offer")
	}
	answer, err := pc.CreateAnswer(nil)
	if err != nil {
		return Answer{}, err
	}
	if !audioAnswer(answer.SDP, codec.PayloadType) {
		return Answer{}, errors.New("pcmu_audio_required")
	}
	gather := webrtc.GatheringCompletePromise(pc)
	if err = pc.SetLocalDescription(answer); err != nil {
		return Answer{}, err
	}
	select {
	case <-gather:
	case <-ctx.Done():
		return Answer{}, ctx.Err()
	case <-s.ctx.Done():
		return Answer{}, errors.New("webphone_closed")
	}
	success = true
	return Answer{ID: id, SDP: pc.LocalDescription().SDP}, nil
}
func (m *Manager) CloseSession(id string) error {
	m.mu.Lock()
	s := m.sessions[id]
	m.mu.Unlock()
	if s == nil {
		return errors.New("webphone_not_found")
	}
	s.Shutdown()
	return nil
}
func (m *Manager) Close() {
	m.mu.Lock()
	m.closed = true
	all := []*Session{}
	for _, s := range m.sessions {
		all = append(all, s)
	}
	m.mu.Unlock()
	for _, s := range all {
		s.Shutdown()
	}
}
func (s *Session) ready() error {
	if s.policy != nil {
		if e := s.policy("media"); e != nil {
			return e
		}
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	if s.ctx.Err() != nil || s.pc == nil || s.pc.ConnectionState() != webrtc.PeerConnectionStateConnected || s.dc == nil || s.dc.ReadyState() != webrtc.DataChannelStateOpen || !s.remoteAudio {
		return errors.New("webphone_not_connected")
	}
	return nil
}

func (s *Session) signalMedia() {
	ready := s.ready() == nil
	if ready {
		s.mu.Lock()
		if s.timer != nil {
			s.timer.Stop()
		}
		s.mu.Unlock()
	}
	s.send(map[string]any{"type": "media", "ready": ready})
}
func (s *Session) Shutdown() {
	s.once.Do(func() {
		s.cancel()
		s.mu.Lock()
		pc, id := s.pc, s.callID
		for _, timer := range []*time.Timer{s.timer, s.lease, s.disconnected} {
			if timer != nil {
				timer.Stop()
			}
		}
		s.mu.Unlock()
		if id != "" {
			_ = s.manager.Gateway.LocalHangup(s.owner, id)
		}
		if pc != nil {
			_ = pc.Close()
		}
		s.manager.mu.Lock()
		delete(s.manager.sessions, s.id)
		s.manager.mu.Unlock()
		if s.manager.OnSessionClosed != nil {
			s.manager.OnSessionClosed(s.id)
		}
		if s.manager.OnSlotsChanged != nil {
			_ = s.manager.OnSlotsChanged()
		}
	})
}
func (s *Session) send(value any) {
	raw, err := json.Marshal(value)
	if err != nil {
		return
	}
	s.mu.Lock()
	dc := s.dc
	s.mu.Unlock()
	if dc != nil && dc.ReadyState() == webrtc.DataChannelStateOpen {
		if dc.BufferedAmount() > 65536 {
			go s.Shutdown()
			return
		}
		_ = dc.SendText(string(raw))
	}
}
func (s *Session) events() {
	var recorded <-chan recordings.Status
	if s.manager.Records != nil {
		var unsubscribe func()
		recorded, unsubscribe = s.manager.Records.Subscribe()
		defer unsubscribe()
	}

	events, unsubscribe := s.manager.Gateway.SubscribeLocal()
	defer unsubscribe()
	var previous []byte
	for {
		select {
		case <-s.ctx.Done():
			return
		case status := <-recorded:
			if s.policy != nil && s.policy("media") != nil {
				go s.Shutdown()
				return
			}
			if visible, ok := s.visibleRecording(status); ok {
				s.send(map[string]any{"type": "recording", "state": visible})
			}
		case state := <-events:
			if s.policy != nil && s.policy("media") != nil {
				go s.Shutdown()
				return
			}
			s.mu.Lock()
			if state.Call != nil && state.Call.Owner == s.owner {
				s.callID = state.Call.ID
			}
			s.mu.Unlock()
			state = s.visibleState(state)
			raw, _ := json.Marshal(state)
			if bytes.Equal(raw, previous) {
				continue
			}
			previous = raw
			s.send(map[string]any{"type": "state", "state": state, "owner": s.owner, "media_ready": s.ready() == nil})
		}
	}
}

type Command struct {
	Seq    int    `json:"seq"`
	Method string `json:"method"`
	Slot   int    `json:"slot"`
	Number string `json:"number"`
	ID     string `json:"id"`
	Tone   string `json:"tone"`
}
type command = Command

// Command uses the existing owner, slot pin and media readiness. It is not an
// alternate modem control channel. API callers add durable request deduping.
func (m *Manager) Command(id string, c Command) (map[string]any, error) {
	m.mu.Lock()
	s := m.sessions[id]
	m.mu.Unlock()
	if s == nil {
		return nil, errors.New("webphone_not_found")
	}
	return s.execute(c)
}
func (s *Session) execute(c Command) (map[string]any, error) {
	s.commandMu.Lock()
	defer s.commandMu.Unlock()
	if e := s.ready(); e != nil {
		return nil, e
	}
	if s.policy != nil {
		if e := s.policy(c.Method); e != nil {
			return nil, e
		}
	}
	reply := map[string]any{"ok": true}
	id := ""
	var err error
	switch c.Method {
	case "dial":
		if c.Slot != s.slot {
			return nil, errors.New("slot_changed_reconnect_required")
		}
		id, err = s.manager.Gateway.LocalDial(s.owner, c.Slot, c.Number, &endpoint{s: s})
	case "answer":
		if c.Slot != s.slot {
			return nil, errors.New("slot_changed_reconnect_required")
		}
		id, err = s.manager.Gateway.LocalAccept(s.owner, c.ID, c.Slot, &endpoint{s: s})
	case "hangup":
		err = s.manager.Gateway.LocalHangup(s.owner, c.ID)
	case "dtmf":
		err = s.manager.Gateway.LocalDTMF(s.owner, c.ID, c.Tone)
	case "record_start", "record_stop":
		if s.manager.Records == nil {
			return nil, errors.New("recording_unavailable")
		}
		if c.Method == "record_start" {
			var rid string
			rid, err = s.manager.Records.Start(c.ID, s.owner)
			if err == nil {
				reply["recording"] = rid
			}
		} else {
			err = s.manager.Records.Stop(c.ID, s.owner)
		}
	default:
		err = errors.New("unknown_method")
	}
	if err != nil {
		return nil, err
	}
	if id != "" {
		if err = s.rememberCall(id); err != nil {
			return nil, err
		}
		reply["id"] = id
	}
	return reply, nil
}

// Shutdown or key revocation can win after the gateway creates a dialog but
// before execute saves its ID. Do not leave that dialog without a live owner.
func (s *Session) rememberCall(id string) error {
	s.mu.Lock()
	s.callID = id
	closed := s.ctx.Err() != nil
	s.mu.Unlock()
	var err error
	if closed {
		err = errors.New("webphone_closed")
	} else if s.policy != nil {
		err = s.policy("media")
	}
	if err != nil {
		_ = s.manager.Gateway.LocalHangup(s.owner, id)
	}
	return err
}

type receipt struct {
	hash  [32]byte
	value map[string]any
}

func (s *Session) control(requests <-chan []byte) {
	receipts := map[int]receipt{}
	last := 0
	for {
		select {
		case <-s.ctx.Done():
			return
		case raw := <-requests:
			if s.policy != nil && s.policy("media") != nil {
				go s.Shutdown()
				return
			}
			var c command
			d := json.NewDecoder(bytes.NewReader(raw))
			d.DisallowUnknownFields()
			if d.Decode(&c) != nil || d.Decode(new(any)) != io.EOF || c.Seq < 1 || c.Seq > 1000000000 {
				s.send(map[string]any{"type": "result", "seq": c.Seq, "error": "invalid_request"})
				continue
			}
			hash := sha256.Sum256(raw)
			if old, ok := receipts[c.Seq]; ok {
				if old.hash == hash {
					s.send(old.value)
				} else {
					s.send(map[string]any{"type": "result", "seq": c.Seq, "error": "sequence_conflict"})
				}
				continue
			}
			reply := map[string]any{"type": "result", "seq": c.Seq}
			var err error
			id := ""
			if c.Seq <= last {
				err = errors.New("stale_request")
			} else {
				var result map[string]any
				result, err = s.execute(c)
				if err == nil {
					for k, v := range result {
						reply[k] = v
					}
					if value, ok := result["id"].(string); ok {
						id = value
					}
				}
			}
			if err != nil {
				reply["error"] = err.Error()
			} else {
				reply["ok"] = true
				if id != "" {
					reply["id"] = id
				}
			}
			if c.Seq > last {
				last = c.Seq
			}
			receipts[c.Seq] = receipt{hash: hash, value: reply}
			if len(receipts) > 64 {
				minimum := c.Seq
				for seq := range receipts {
					if seq < minimum {
						minimum = seq
					}
				}
				delete(receipts, minimum)
			}
			s.send(reply)
		}
	}
}

type endpoint struct {
	s      *Session
	mu     sync.Mutex
	stream media.PCMStream
	cancel context.CancelFunc
}

func (e *endpoint) Wideband() bool { return e.s.opusEncoder != nil }
func (e *endpoint) Ready() error   { return e.s.ready() }
func (e *endpoint) Attach(ctx context.Context, stream media.PCMStream) error {
	if err := ctx.Err(); err != nil {
		return err
	}
	if err := e.Ready(); err != nil {
		return err
	}
	e.mu.Lock()
	defer e.mu.Unlock()
	if e.stream != nil {
		return errors.New("media_already_attached")
	}
	cctx, cancel := context.WithCancel(ctx)
	e.cancel = cancel
	e.stream = stream
	e.s.mu.Lock()
	e.s.pcm = stream
	e.s.mu.Unlock()
	go func() {
		resume := true
		for {
			select {
			case <-cctx.Done():
				return
			case pcm := <-stream.Downlink():
				if len(pcm) == 0 {
					continue
				}
				if err := e.s.writeDownlink(cctx, pcm, resume, time.Now()); err != nil {
					if cctx.Err() == nil {
						go e.s.Shutdown()
					}
					return
				}
				resume = false
			}
		}
	}()
	return nil
}
func (e *endpoint) Close() {
	e.mu.Lock()
	defer e.mu.Unlock()
	if e.cancel != nil {
		e.cancel()
	}
	e.s.mu.Lock()
	if e.s.pcm == e.stream {
		e.s.pcm = nil
	}
	e.s.mu.Unlock()
}

func (m *Manager) Slots() []int {
	m.mu.Lock()
	defer m.mu.Unlock()
	seen := [2]bool{}
	for _, s := range m.sessions {
		seen[s.slot] = true
	}
	slots := []int{}
	for slot, yes := range seen {
		if yes {
			slots = append(slots, slot)
		}
	}
	return slots
}
