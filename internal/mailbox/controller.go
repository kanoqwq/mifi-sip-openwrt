package mailbox

import (
	"context"
	"encoding/binary"
	"errors"
	"sync"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/gateway"
	"github.com/kanoqwq/e5-sip-gateway/internal/media"
)

type pending struct {
	scheduled time.Time
	first     time.Time
	slot      int
	number    string
	timer     *time.Timer
	fired     bool
}
type Controller struct {
	Gateway *gateway.Server
	Store   *Store
	changed chan struct{}
}

func NewController(g *gateway.Server, s *Store) *Controller {
	return &Controller{Gateway: g, Store: s, changed: make(chan struct{}, 1)}
}

func mixGreetingSample(caller, greeting int16, percent int) int16 {
	// Keep the caller's voice at its original level and add the greeting at
	// Scale only the saved greeting; the caller hears the original prompt.
	mixed := int32(caller) + int32(greeting)*int32(percent)/100
	if mixed > 32767 {
		mixed = 32767
	} else if mixed < -32768 {
		mixed = -32768
	}
	return int16(mixed)
}

func (c *Controller) Changed() {
	select {
	case c.changed <- struct{}{}:
	default:
	}
}
func (c *Controller) Run(ctx context.Context) {
	events, unsubscribe := c.Gateway.SubscribeLocal()
	defer unsubscribe()
	rings := map[string]*pending{}
	fire := make(chan string, 8)
	var latest gateway.LocalState
	settings, loadError := c.Store.Settings()
	if loadError != nil {
		settings = Defaults()
	}
	schedule := func() {
		live := map[string]bool{}
		for _, call := range latest.Calls {
			if !latest.Ready || call.Card == nil || *call.Card < 0 || *call.Card > 1 || call.Direction != "incoming" || (call.State != "ringing-in" && call.State != "waiting") {
				continue
			}
			slot := *call.Card
			live[call.ID] = true
			p := rings[call.ID]
			if p == nil {
				p = &pending{first: time.Now(), slot: slot, number: call.Number}
				rings[call.ID] = p
			}
			if call.Number != "" {
				p.number = call.Number
			}
			if !settings.Slots[slot].Enabled || settings.Slots[slot].Bypasses(p.number) || p.fired {
				if p.timer != nil {
					p.timer.Stop()
					p.timer = nil
				}
				continue
			}
			due := p.first.Add(time.Duration(settings.Slots[slot].Delay) * time.Second)
			if p.timer != nil && p.scheduled.Equal(due) {
				continue
			}
			if p.timer != nil {
				p.timer.Stop()
			}
			p.scheduled = due
			delay := time.Until(due)
			id := call.ID
			p.timer = time.AfterFunc(delay, func() {
				select {
				case fire <- id:
				case <-ctx.Done():
				}
			})
		}
		for id, p := range rings {
			if !live[id] {
				if p.timer != nil {
					p.timer.Stop()
				}
				delete(rings, id)
			}
		}
	}
	defer func() {
		for _, p := range rings {
			if p.timer != nil {
				p.timer.Stop()
			}
		}
	}()
	for {
		select {
		case <-ctx.Done():
			return
		case latest = <-events:
			schedule()
		case <-c.changed:
			settings, loadError = c.Store.Settings()
			if loadError != nil {
				settings = Defaults()
			}
			schedule()
		case id := <-fire:
			p := rings[id]
			// A caller-ID or settings event can already be committed while its
			// notification waits behind this timer. Recheck authoritative local
			// state before answering; this reads no AT port and adds no polling.
			settings, loadError = c.Store.Settings()
			if loadError != nil {
				continue
			}
			latest = c.Gateway.LocalSnapshot()
			if p != nil {
				for _, call := range latest.Calls {
					if call.ID == id && call.Number != "" {
						p.number = call.Number
						break
					}
				}
			}
			if p == nil || p.fired || !settings.Slots[p.slot].Enabled || settings.Slots[p.slot].Bypasses(p.number) {
				continue
			}
			// A call's original deadline is never moved by status updates/settings saves.
			v := settings.Slots[p.slot]
			if time.Since(p.first) >= time.Duration(v.RingBudget-2)*time.Second {
				p.fired = true
				continue
			}
			if latest.Call != nil && (latest.Call.Active || !latest.Call.Incoming) {
				p.fired = true
				continue
			}
			p.fired = true
			peer, err := c.prepare(p.slot, p.number, v)
			if err != nil {
				continue
			}
			if time.Since(p.first) >= time.Duration(v.RingBudget-2)*time.Second {
				peer.Close()
				continue
			}
			owner := "mailbox-" + peer.rec.ID
			callID, err := c.Gateway.LocalAccept(owner, id, p.slot, peer)
			if err != nil {
				peer.Close()
				continue
			}
			peer.bind(owner, callID)
		}
	}
}
func (c *Controller) prepare(slot int, number string, settings SlotSettings) (*recordPeer, error) {
	ready, ok := c.Gateway.Media.(interface{ RecordingReady() error })
	if !ok {
		return nil, errors.New("voicemail_requires_downlink_capture")
	}
	if err := ready.RecordingReady(); err != nil {
		return nil, err
	}
	raw, greetingRate, err := c.Store.Greeting(slot)
	if err != nil {
		return nil, err
	}
	pcm := make([]int16, len(raw)/2)
	for i := range pcm {
		pcm[i] = int16(binary.LittleEndian.Uint16(raw[i*2:]))
	}
	// Capture starts when the greeting starts so callers may speak over it. The
	// configured message limit still starts after the greeting, so reserve space
	// for the greeting interval plus one audio frame of alignment.
	rate := SampleRate
	if c.Gateway.Settings().PreferWideband {
		rate = WidebandSampleRate
	}
	pcm = media.ConvertPCMRate(pcm, greetingRate, rate)
	extraBytes := int64(len(pcm)+rate) * 2
	rec, err := c.Store.BeginAt(slot, number, settings.MaxSeconds, rate, extraBytes)
	if rate == WidebandSampleRate && err != nil && (err.Error() == "mailbox_quota_exceeded" || err.Error() == "mailbox_storage_full") {
		pcm = media.ConvertPCMRate(pcm, rate, SampleRate)
		rate = SampleRate
		rec, err = c.Store.BeginAt(slot, number, settings.MaxSeconds, rate, int64(len(pcm)+rate)*2)
	}
	if err != nil {
		return nil, err
	}
	return &recordPeer{controller: c, rec: rec, greeting: pcm, greetingMixPercent: settings.GreetingMixPercent, maxSeconds: settings.MaxSeconds, greetingDelaySamples: settings.GreetingDelayMS * rate / 1000, greetingRate: rate, bound: make(chan struct{})}, nil
}

type recordPeer struct {
	controller           *Controller
	rec                  *Recorder
	greeting             []int16
	greetingDelaySamples int
	greetingRate         int
	mediaRate            int
	greetingMixPercent   int
	maxSeconds           int
	mu                   sync.Mutex
	attached, closed     bool
	cancel               context.CancelFunc
	done                 chan struct{}
	owner, id            string
	bound                chan struct{}
}

func (p *recordPeer) bind(owner, id string) {
	p.mu.Lock()
	defer p.mu.Unlock()
	p.owner, p.id = owner, id
	close(p.bound)
}
func (p *recordPeer) Wideband() bool { return p.greetingRate == WidebandSampleRate }

func (p *recordPeer) Ready() error {
	p.mu.Lock()
	defer p.mu.Unlock()
	if p.closed {
		return errors.New("mailbox_closed")
	}
	return nil
}
func (p *recordPeer) Attach(ctx context.Context, stream media.PCMStream) error {
	p.mu.Lock()
	defer p.mu.Unlock()
	if p.closed || p.attached || ctx.Err() != nil {
		return errors.New("mailbox_closed")
	}
	p.mediaRate = SampleRate
	if rated, ok := stream.(interface{ SampleRate() int }); ok && validRate(rated.SampleRate()) {
		p.mediaRate = rated.SampleRate()
	}
	greetingRate := p.greetingRate
	if greetingRate == 0 {
		greetingRate = SampleRate
	}
	p.greeting = media.ConvertPCMRate(p.greeting, greetingRate, p.mediaRate)
	p.greetingDelaySamples = p.greetingDelaySamples * p.mediaRate / greetingRate
	recordRate := p.mediaRate
	if capture, ok := stream.(interface{ CaptureRate() int }); ok && validRate(capture.CaptureRate()) {
		recordRate = min(recordRate, capture.CaptureRate())
	}
	if err := p.rec.setRate(recordRate); err != nil {
		return err
	}
	ctx, cancel := context.WithCancel(ctx)
	p.cancel = cancel
	p.attached = true
	p.done = make(chan struct{})
	go p.capture(ctx, stream)
	return nil
}
func (p *recordPeer) capture(ctx context.Context, stream media.PCMStream) {
	defer close(p.done)
	reason := ""
	defer func() { _ = p.rec.Finish(reason) }()
	// The existing downlink PCM is the hardware-paced clock for both directions.
	// Capture caller audio from the first prompt sample. The greeting remains on
	// uplink at full level and is mixed into the saved downlink at a lower level.
	// The message duration limit starts after the prompt.
	greeting := p.greeting
	delay := p.greetingDelaySamples
	var limit *time.Timer
	var expired <-chan time.Time
	defer func() {
		if limit != nil {
			limit.Stop()
		}
	}()
	for {
		select {
		case <-ctx.Done():
			return
		case <-expired:
			p.stopCall(ctx)
			return
		case frame, ok := <-stream.Downlink():
			if !ok {
				reason = "capture_ended"
				p.stopCall(ctx)
				return
			}
			if len(frame) == 0 || len(frame) > p.mediaRate {
				reason = "invalid_capture_frame"
				p.stopCall(ctx)
				return
			}
			if delay == 0 && len(greeting) == 0 && limit == nil {
				limit = time.NewTimer(time.Duration(p.maxSeconds) * time.Second)
				expired = limit.C
			}
			// A complete frame, including padding on the final prompt fragment.
			// The microphone/remote downlink is never looped back to the caller.
			out := make([]int16, len(frame))
			// Use the existing audio clock after the confirmed answer: keep feeding
			// complete silent frames, then start the prompt at the exact sample.
			// No sleep, polling or additional producer; waiting is not recorded.
			silent := min(delay, len(out))
			delay -= silent
			if silent < len(frame) {
				captured := frame[silent:]
				mixSamples := min(len(captured), len(greeting))
				if mixSamples > 0 {
					captured = append([]int16(nil), captured...)
					for i := 0; i < mixSamples; i++ {
						captured[i] = mixGreetingSample(captured[i], greeting[i], p.greetingMixPercent)
					}
				}
				if err := p.rec.Write(media.ConvertPCMRate(captured, p.mediaRate, p.rec.rate)); err != nil {
					reason = "recording_write_failed"
					p.stopCall(ctx)
					return
				}
			}
			n := copy(out[silent:], greeting)
			greeting = greeting[n:]
			select {
			case stream.Uplink() <- out:
			case <-ctx.Done():
				return
			case <-expired:
				p.stopCall(ctx)
				return
			}
		}
	}
}
func (p *recordPeer) stopCall(ctx context.Context) {
	select {
	case <-p.bound:
	case <-ctx.Done():
		return
	}
	p.mu.Lock()
	owner, id := p.owner, p.id
	p.mu.Unlock()
	_ = p.controller.Gateway.LocalHangup(owner, id)
}
func (p *recordPeer) Close() {
	p.mu.Lock()
	if p.closed {
		p.mu.Unlock()
		return
	}
	p.closed = true
	attached, done := p.attached, p.done
	if p.cancel != nil {
		p.cancel()
	}
	p.mu.Unlock()
	if attached {
		<-done
	} else {
		_ = p.rec.Cancel()
	}
}
