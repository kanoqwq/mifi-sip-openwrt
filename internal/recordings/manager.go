package recordings

import (
	"context"
	"errors"
	"strings"
	"sync"
	"sync/atomic"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/gateway"
	"github.com/kanoqwq/e5-sip-gateway/internal/mailbox"
	"github.com/kanoqwq/e5-sip-gateway/internal/media"
)

type Status struct {
	Automatic bool   `json:"automatic"`
	Active    bool   `json:"active"`
	Busy      bool   `json:"busy"`
	ID        string `json:"id,omitempty"`
	CallID    string `json:"call_id,omitempty"`
	Error     string `json:"error,omitempty"`
}
type frame struct {
	up   bool
	rate int
	pcm  []int16
}
type capture struct {
	stopped           atomic.Bool
	overflow          sync.Once
	id, owner, callID string
	slot              int
	rate              int
	recorder          *mailbox.Recorder
	queue             chan frame
	stop, done        chan struct{}
	stopping          bool
	reason            string
}
type Manager struct {
	pcm             atomic.Pointer[capture]
	Store           *mailbox.Store
	Gateway         *gateway.Server
	mu              sync.Mutex
	current         *capture
	lastError       string
	settings        Settings
	settingsLoaded  bool
	settingsChanged chan struct{}
	subscribers     map[chan Status]struct{}
}

func (m *Manager) statusLocked() Status {
	v := Status{Error: m.lastError, Automatic: m.settings.Automatic}
	if c := m.current; c != nil {
		v.Active = !c.stopping
		v.Busy = true
		v.ID = c.id
		v.CallID = c.callID
	}
	return v
}
func (m *Manager) Status() Status { m.mu.Lock(); defer m.mu.Unlock(); return m.statusLocked() }
func (m *Manager) changedLocked() {
	v := m.statusLocked()
	for ch := range m.subscribers {
		select {
		case ch <- v:
		default:
			select {
			case <-ch:
			default:
			}
			select {
			case ch <- v:
			default:
			}
		}
	}
}
func (m *Manager) Subscribe() (<-chan Status, func()) {
	m.mu.Lock()
	defer m.mu.Unlock()
	if m.subscribers == nil {
		m.subscribers = map[chan Status]struct{}{}
	}
	ch := make(chan Status, 1)
	m.subscribers[ch] = struct{}{}
	ch <- m.statusLocked()
	return ch, func() { m.mu.Lock(); delete(m.subscribers, ch); m.mu.Unlock() }
}
func (m *Manager) Start(callID, owner string) (string, error) {
	m.mu.Lock()
	defer m.mu.Unlock()
	if m.current != nil {
		return "", errors.New("recording_busy")
	}
	state := m.Gateway.LocalSnapshot()
	call := state.Call
	if call == nil || call.ID != callID || !call.Active || (owner != "" && owner != call.Owner) {
		return "", errors.New("call_not_owned")
	}
	provider, ok := m.Gateway.Media.(interface{ RecordingReady() error })
	if !ok {
		return "", errors.New("voicemail_requires_downlink_capture")
	}
	if err := provider.RecordingReady(); err != nil {
		return "", err
	}
	number := ""
	for _, v := range state.Calls {
		if v.ID == call.NativeID {
			number = v.Number
			break
		}
	}
	rate := mailbox.SampleRate
	if call.CaptureRate == mailbox.WidebandSampleRate {
		rate = call.CaptureRate
	}
	seconds, err := m.Store.CapacitySeconds(rate)
	if err != nil {
		return "", err
	}
	rec, err := m.Store.BeginAt(call.Slot, number, seconds, rate, 0)
	if err != nil {
		return "", err
	}
	latest := m.Gateway.LocalSnapshot().Call
	if latest == nil || latest.ID != callID || !latest.Active {
		rec.Cancel()
		return "", errors.New("call_not_owned")
	}
	c := &capture{id: rec.ID, owner: call.Owner, callID: callID, slot: call.Slot, rate: rate, recorder: rec, queue: make(chan frame, 100), stop: make(chan struct{}), done: make(chan struct{})}
	m.current = c
	m.pcm.Store(c)
	m.lastError = ""
	m.changedLocked()
	go m.write(c)
	return rec.ID, nil
}
func (m *Manager) stopLocked(c *capture, reason string) {
	if !c.stopping {
		c.stopping = true
		c.stopped.Store(true)
		c.reason = reason
		close(c.stop)
		m.changedLocked()
	}
}
func (m *Manager) Stop(callID, owner string) error {
	m.mu.Lock()
	c := m.current
	if c == nil || c.callID != callID || (owner != "" && owner != c.owner) {
		m.mu.Unlock()
		return errors.New("recording_not_owned")
	}
	m.stopLocked(c, "")
	m.mu.Unlock()
	select {
	case <-c.done:
		return nil
	case <-time.After(5 * time.Second):
		return errors.New("recording_finishing")
	}
}
func (m *Manager) Close() {
	m.mu.Lock()
	c := m.current
	if c != nil {
		m.stopLocked(c, "")
	}
	m.mu.Unlock()
	if c != nil {
		<-c.done
	}
}

// Tap observes already accepted PCM. It never consumes media channels or blocks audio.
func (m *Manager) Tap(slot int, up bool, pcm []int16, rate int) {
	c := m.pcm.Load()
	if c == nil || c.stopped.Load() || c.slot != slot || len(pcm) == 0 {
		return
	}
	stop := func(reason string) {
		c.overflow.Do(func() {
			go func() {
				m.mu.Lock()
				if m.current == c {
					m.stopLocked(c, reason)
				}
				m.mu.Unlock()
			}()
		})
	}
	if (rate != mailbox.SampleRate && rate != mailbox.WidebandSampleRate) || len(pcm) > rate {
		stop("recording_capture_gap")
		return
	}
	f := frame{up: up, rate: rate, pcm: append([]int16{}, pcm...)}
	select {
	case c.queue <- f:
	default:
		stop("recording_capture_overrun")
	}
}
func (m *Manager) Run(ctx context.Context) {
	if err := m.Init(); err != nil {
		m.mu.Lock()
		m.lastError = "invalid_recording_settings"
		m.changedLocked()
		m.mu.Unlock()
		return
	}
	m.mu.Lock()
	if m.settingsChanged == nil {
		m.settingsChanged = make(chan struct{}, 1)
	}
	changed := m.settingsChanged
	m.mu.Unlock()
	events, unsubscribe := m.Gateway.SubscribeLocal()
	defer unsubscribe()
	defer m.Close()
	attempted := ""
	for {
		select {
		case <-ctx.Done():
			return
		case <-changed:
		case <-events:
		}
		// Coalesced notifications may contain an older snapshot. Re-read in-process state.
		state := m.Gateway.LocalSnapshot()
		m.mu.Lock()
		c := m.current
		if c != nil && (state.Call == nil || state.Call.ID != c.callID || !state.Call.Active) {
			m.stopLocked(c, "")
		}
		auto := m.settings.Automatic
		m.mu.Unlock()
		call := state.Call
		if call == nil {
			attempted = ""
			continue
		}
		if !auto || !call.Active || strings.HasPrefix(call.Owner, "mailbox-") || attempted == call.ID {
			continue
		}
		// An existing/manual recording and a stopped recording are never
		// restarted for the same call. Failures do not trigger retry loops.
		if c != nil {
			if c.callID == call.ID {
				attempted = call.ID
			}
			continue
		}
		attempted = call.ID
		if _, err := m.Start(call.ID, ""); err != nil {
			m.mu.Lock()
			m.lastError = err.Error()
			m.changedLocked()
			m.mu.Unlock()
		}
	}
}
func (m *Manager) write(c *capture) {
	var up []int16
	reason := ""
	consume := func(f frame) bool {
		pcm := media.ConvertPCMRate(f.pcm, f.rate, c.rate)
		if f.up {
			up = append(up, pcm...)
			if len(up) > c.rate {
				reason = "recording_capture_gap"
				return false
			}
			return true
		}
		// The existing continuous downlink capture is the audio clock. No poll/ticker.
		mixed := make([]int16, len(pcm))
		n := len(up)
		if n > len(mixed) {
			n = len(mixed)
		}
		for i, v := range pcm {
			sum := int32(v)
			if i < n {
				sum += int32(up[i])
			}
			mixed[i] = int16(sum / 2)
		}
		up = up[n:]
		if err := c.recorder.Write(mixed); err != nil {
			reason = "recording_write_failed"
			if err.Error() == "recording_limit" {
				reason = "recording_limit"
			}
			return false
		}
		return true
	}
	running := true
	for running {
		select {
		case <-c.stop:
			running = false
		case f := <-c.queue:
			running = consume(f)
		}
	}
	// Drain audio already accepted before stop; do not race the ongoing call.
	if reason == "" {
		for {
			select {
			case f := <-c.queue:
				if !consume(f) {
					goto finish
				}
			default:
				goto finish
			}
		}
	}
finish:
	m.mu.Lock()
	if reason == "" {
		reason = c.reason
	}
	m.mu.Unlock()
	err := c.recorder.Finish(reason)
	m.mu.Lock()
	if err != nil {
		m.lastError = "recording_not_saved"
	} else {
		m.lastError = reason
	}
	if m.current == c {
		m.pcm.CompareAndSwap(c, nil)
		m.current = nil
		// A new call can connect while the prior file is being finalized.
		// Recheck on completion, rather than losing that call or polling.
		select {
		case m.settingsChanged <- struct{}{}:
		default:
		}
	}
	m.changedLocked()
	close(c.done)
	m.mu.Unlock()
}
