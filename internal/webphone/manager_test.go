package webphone

import (
	"context"
	"encoding/json"
	"errors"
	"net"
	"strings"
	"sync"
	"sync/atomic"
	"testing"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/config"
	"github.com/kanoqwq/e5-sip-gateway/internal/e5"
	"github.com/kanoqwq/e5-sip-gateway/internal/gateway"
	"github.com/kanoqwq/e5-sip-gateway/internal/media"
	"github.com/pion/opus"
	"github.com/pion/webrtc/v4"
	pionmedia "github.com/pion/webrtc/v4/pkg/media"
)

type calls struct {
	mu         sync.Mutex
	dialed     int
	tones      []string
	refuseDTMF bool
	slot       int
	actions    []string
	snapshot   e5.Snapshot
}

func (c *calls) Snapshot() (e5.Snapshot, error) {
	c.mu.Lock()
	defer c.mu.Unlock()
	return c.snapshot, nil
}
func (c *calls) Dial(_ context.Context, _ string, slot int) (string, error) {
	c.mu.Lock()
	defer c.mu.Unlock()
	c.dialed++
	c.slot = slot
	return "owned-42", nil
}
func (c *calls) Action(_ context.Context, id, action string) error {
	c.mu.Lock()
	defer c.mu.Unlock()
	c.actions = append(c.actions, id+":"+action)
	return nil
}
func (c *calls) DTMF(_ context.Context, _ string, tone string) error {
	c.mu.Lock()
	defer c.mu.Unlock()
	c.tones = append(c.tones, tone)
	if c.refuseDTMF {
		return errors.New("modem rejected")
	}
	return nil
}

type pcm struct{ *media.RTPSession }

func (p *pcm) Start(context.Context) error { return nil }

type provider struct{ stream *pcm }

func (p provider) Ready() error                                               { return nil }
func (p provider) Reserve(context.Context, int, net.IP) (media.Stream, error) { return p.stream, nil }
func (p provider) ReservePCM(context.Context, int) (media.PCMStream, error)   { return p.stream, nil }
func until(t *testing.T, fn func() bool) {
	t.Helper()
	deadline := time.Now().Add(5 * time.Second)
	for time.Now().Before(deadline) {
		if fn() {
			return
		}
		time.Sleep(5 * time.Millisecond)
	}
	t.Fatal("condition timed out")
}
func TestRealWebRTCAudioControlOwnershipAndDuplicateRequest(t *testing.T) {
	t.Run("LuCI", func(t *testing.T) { testRealWebRTC(t, false, false, false) })
	t.Run("ScopedAPI", func(t *testing.T) { testRealWebRTC(t, true, false, false) })
}
func TestWidebandWebRTCAndPCMUFallback(t *testing.T) {
	t.Run("Opus", func(t *testing.T) { testRealWebRTC(t, false, true, true) })
	t.Run("PCMUOnlyClient", func(t *testing.T) { testRealWebRTC(t, false, true, false) })
}

func testRealWebRTC(t *testing.T, authorized, prefer, wide bool) {
	cfg := config.Default()
	cfg.Enabled = true
	cfg.PreferWideband = prefer
	g, err := gateway.New(cfg)
	if err != nil {
		t.Fatal(err)
	}
	backend := &calls{snapshot: e5.Snapshot{ObserverReady: true}}
	g.Calls = backend
	stream := &pcm{media.NewPCMSession()}
	g.Media = provider{stream}
	g.ObserveCalls(backend.snapshot)
	manager := &Manager{Gateway: g}
	defer manager.Close()
	defer g.Close()
	me := &webrtc.MediaEngine{}
	clientCodec := webrtc.RTPCodecParameters{RTPCodecCapability: webrtc.RTPCodecCapability{MimeType: webrtc.MimeTypePCMU, ClockRate: 8000, Channels: 1}}
	if wide {
		if err := me.RegisterCodec(clientCodec, webrtc.RTPCodecTypeAudio); err != nil {
			t.Fatal(err)
		}
		clientCodec = webrtc.RTPCodecParameters{RTPCodecCapability: webrtc.RTPCodecCapability{
			MimeType: webrtc.MimeTypeOpus, ClockRate: 48000, Channels: 2, SDPFmtpLine: "minptime=10;useinbandfec=1",
		}, PayloadType: 109}
	}
	if err = me.RegisterCodec(clientCodec, webrtc.RTPCodecTypeAudio); err != nil {
		t.Fatal(err)
	}
	se := webrtc.SettingEngine{}
	se.SetNetworkTypes([]webrtc.NetworkType{webrtc.NetworkTypeUDP4})
	se.SetIncludeLoopbackCandidate(true)
	se.SetIPFilter(func(ip net.IP) bool { return ip.IsLoopback() })
	pc, err := webrtc.NewAPI(webrtc.WithMediaEngine(me), webrtc.WithSettingEngine(se)).NewPeerConnection(webrtc.Configuration{})
	if err != nil {
		t.Fatal(err)
	}
	defer pc.Close()
	track, err := webrtc.NewTrackLocalStaticSample(clientCodec.RTPCodecCapability, "microphone", "fixture")
	if err != nil {
		t.Fatal(err)
	}
	if _, err = pc.AddTrack(track); err != nil {
		t.Fatal(err)
	}
	received := make(chan []byte, 1)
	pc.OnTrack(func(track *webrtc.TrackRemote, _ *webrtc.RTPReceiver) {
		packet, _, e := track.ReadRTP()
		if e == nil {
			received <- packet.Payload
		}
	})
	dc, err := pc.CreateDataChannel("e5sip-control", nil)
	if err != nil {
		t.Fatal(err)
	}
	messages := make(chan map[string]any, 64)
	var leakedOtherSlot atomic.Bool
	var receivedState atomic.Int64
	dc.OnMessage(func(m webrtc.DataChannelMessage) {
		var value map[string]any
		if json.Unmarshal(m.Data, &value) == nil {
			if strings.Contains(string(m.Data), "private-zero-fixture") {
				leakedOtherSlot.Store(true)
			}
			if value["type"] == "state" {
				receivedState.Add(1)
			}
			messages <- value
		}
	})
	offer, err := pc.CreateOffer(nil)
	if err != nil {
		t.Fatal(err)
	}
	gather := webrtc.GatheringCompletePromise(pc)
	if err = pc.SetLocalDescription(offer); err != nil {
		t.Fatal(err)
	}
	<-gather
	ctx, cancel := context.WithTimeout(context.Background(), 12*time.Second)
	defer cancel()
	var revoked atomic.Bool
	var answer Answer
	if authorized {
		answer, err = manager.CreateAuthorized(ctx, pc.LocalDescription().SDP, 1, func(method string) error {
			if revoked.Load() {
				return errors.New("api_key_revoked")
			}
			if method == "record_start" {
				return errors.New("forbidden")
			}
			return nil
		}, nil)
	} else {
		answer, err = manager.Create(ctx, pc.LocalDescription().SDP, 1)
	}
	if err != nil {
		t.Fatal(err)
	}
	if err = pc.SetRemoteDescription(webrtc.SessionDescription{Type: webrtc.SDPTypeAnswer, SDP: answer.SDP}); err != nil {
		t.Fatalf("%v\n%s", err, answer.SDP)
	}
	until(t, func() bool { return dc.ReadyState() == webrtc.DataChannelStateOpen })
	microphone := media.EncodePCMU(make([]int16, 160))
	if wide {
		enc, err := opus.NewEncoder()
		if err != nil {
			t.Fatal(err)
		}
		buf := make([]byte, 1275)
		n, err := enc.EncodeSILK(make([]int16, 320), opus.BandwidthWideband, buf)
		if err != nil {
			t.Fatal(err)
		}
		microphone = buf[:n]
	}
	// Exercise the negotiated codec over a real DTLS-SRTP session.
	go func() {
		tick := time.NewTicker(20 * time.Millisecond)
		defer tick.Stop()
		for {
			select {
			case <-ctx.Done():
				return
			case <-tick.C:
				_ = track.WriteSample(pionmedia.Sample{Data: microphone, Duration: 20 * time.Millisecond})
			}
		}
	}()
	manager.mu.Lock()
	session := manager.sessions[answer.ID]
	manager.mu.Unlock()
	until(t, func() bool { return session.ready() == nil })
	if authorized {
		before := receivedState.Load()
		zero, one := 0, 1
		g.ObserveCalls(e5.Snapshot{ObserverReady: true, Calls: []e5.Call{
			{ID: "private-zero-fixture", Number: "private-zero-fixture", State: "terminated", Card: &zero},
			{ID: "allowed-one-fixture", State: "terminated", Card: &one},
		}})
		until(t, func() bool { return receivedState.Load() > before })
		if leakedOtherSlot.Load() {
			t.Fatal("real WebRTC data channel exposed another slot")
		}
	}
	waitResult := func(seq float64) map[string]any {
		t.Helper()
		for {
			select {
			case value := <-messages:
				if value["type"] == "result" && value["seq"] == seq {
					return value
				}
			case <-ctx.Done():
				t.Fatal("no control result")
				return nil
			}
		}
	}
	command := `{"seq":1,"method":"dial","slot":1,"number":"12345"}`
	if err = dc.SendText(command); err != nil {
		t.Fatal(err)
	}
	first := waitResult(1)
	if first["ok"] != true {
		t.Fatal(first)
	}
	if err = dc.SendText(command); err != nil {
		t.Fatal(err)
	}
	again := waitResult(1)
	if again["id"] != first["id"] {
		t.Fatal("request not idempotent", again, first)
	}
	until(t, func() bool { backend.mu.Lock(); defer backend.mu.Unlock(); return backend.dialed == 1 })
	backend.mu.Lock()
	if backend.slot != 1 {
		t.Fatal("wrong slot")
	}
	slot := 1
	backend.snapshot = e5.Snapshot{ObserverReady: true, AudioActive: true, Calls: []e5.Call{{ID: "owned-42", State: "active", Card: &slot}}}
	snapshot := backend.snapshot
	backend.mu.Unlock()
	g.ObserveCalls(snapshot)
	until(t, func() bool { session.mu.Lock(); defer session.mu.Unlock(); return session.pcm != nil })
	downlink := []int16{2000, 1000, -2000, -1000}
	uplinkSamples := 160
	if wide {
		uplinkSamples = 320
		downlink = make([]int16, 320)
		for i := range downlink {
			downlink[i] = int16(i%23) * 200
		}
	}
	stream.ToClient <- downlink
	select {
	case payload := <-received:
		if wide {
			decoder, err := opus.NewDecoderWithOutput(16000, 1)
			if err != nil {
				t.Fatal(err)
			}
			if n, err := decoder.DecodeToInt16(payload, make([]int16, 320)); err != nil || n != 320 {
				t.Fatal("invalid 20 ms Opus downlink", n, err)
			}
		} else if len(payload) != 4 || payload[0] == payload[2] {
			t.Fatal("downlink audio corrupted", payload)
		}
	case <-ctx.Done():
		t.Fatal("no encrypted downlink audio")
	}
	select {
	case frame := <-stream.FromClient:
		if len(frame) != uplinkSamples {
			t.Fatal("uplink audio corrupted")
		}
	case <-ctx.Done():
		t.Fatal("no microphone PCM")
	}
	toneRequest := `{"seq":2,"method":"dtmf","slot":1,"id":"` + first["id"].(string) + `","tone":"#"}`
	_ = dc.SendText(toneRequest)
	if waitResult(2)["ok"] != true {
		t.Fatal("DTMF failed")
	}
	_ = dc.SendText(toneRequest)
	if waitResult(2)["ok"] != true {
		t.Fatal("DTMF receipt failed")
	}
	backend.mu.Lock()
	if len(backend.tones) != 1 || backend.tones[0] != "#" {
		t.Fatal("duplicate/wrong DTMF", backend.tones)
	}
	backend.refuseDTMF = true
	backend.mu.Unlock()
	_ = dc.SendText(`{"seq":3,"method":"dtmf","slot":1,"id":"` + first["id"].(string) + `","tone":"*"}`)
	if waitResult(3)["error"] != "dtmf_failed" {
		t.Fatal("modem rejection hidden")
	}
	_ = dc.SendText(`{"seq":4,"method":"hangup","slot":1,"id":"someone-else"}`)
	if waitResult(4)["error"] != "call_not_owned" {
		t.Fatal("cross-call hangup allowed")
	}
	if authorized {
		if _, e := manager.Command(answer.ID, Command{Method: "record_start", ID: first["id"].(string)}); e == nil || e.Error() != "forbidden" {
			t.Fatal("REST bypassed API permission", e)
		}
		_ = dc.SendText(`{"seq":5,"method":"record_start","slot":1,"id":"` + first["id"].(string) + `"}`)
		if waitResult(5)["error"] != "forbidden" {
			t.Fatal("data channel bypassed API permission")
		}
		revoked.Store(true)
		if _, e := manager.Command(answer.ID, Command{Method: "dtmf", ID: first["id"].(string), Tone: "1"}); e == nil || e.Error() != "api_key_revoked" {
			t.Fatal("revoked API could control call", e)
		}
	}
	if err = manager.CloseSession(answer.ID); err != nil {
		t.Fatal(err)
	}
	until(t, func() bool { backend.mu.Lock(); defer backend.mu.Unlock(); return len(backend.actions) == 1 })
	backend.mu.Lock()
	defer backend.mu.Unlock()
	if backend.dialed != 1 || backend.actions[0] != "owned-42:hangup" {
		t.Fatal(backend.actions, backend.dialed)
	}
}
func TestOfferIsAudioOnlyAndNeverUsesPublicCandidates(t *testing.T) {
	raw := "v=0\r\nm=audio 9 UDP/TLS/RTP/SAVPF 0\r\nm=application 9 UDP/DTLS/SCTP webrtc-datachannel\r\na=candidate:1 1 UDP 1 8.8.8.8 1234 typ host\r\na=candidate:2 1 TCP 1 127.0.0.1 9 typ host\r\na=candidate:3 1 UDP 1 192.168.1.10 1234 typ host\r\n"
	if err := validateOffer(raw); err != nil {
		t.Fatal(err)
	}
	filtered := privateOffer(raw)
	if strings.Contains(filtered, "8.8.8.8") || strings.Contains(filtered, " TCP ") || !strings.Contains(filtered, "192.168.1.10") {
		t.Fatal(filtered)
	}
	if validateOffer(raw+"m=video 9 UDP/TLS/RTP/SAVPF 96\r\n") == nil {
		t.Fatal("camera stream accepted")
	}
	if audioAnswer("m=audio 0 UDP/TLS/RTP/SAVPF 0\r\n", 0) || audioAnswer("m=audio 9 UDP/TLS/RTP/SAVPF 111\r\n", 0) {
		t.Fatal("rejected audio could dial")
	}
}
