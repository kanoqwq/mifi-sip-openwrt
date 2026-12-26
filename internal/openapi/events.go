package openapi

import (
	"encoding/json"
	"errors"
	"fmt"
	"strconv"
	"strings"
	"sync"
	"time"
)

type Event struct {
	TargetKey string          `json:"-"`
	ID        string          `json:"id"`
	Type      string          `json:"type"`
	Time      time.Time       `json:"time"`
	Slot      *int            `json:"slot,omitempty"`
	Data      json.RawMessage `json:"data"`
	Scope     string          `json:"-"`
}
type Broker struct {
	mu          sync.Mutex
	epoch       string
	sequence    uint64
	ring        []Event
	subscribers map[chan Event]struct{}
}

func NewBroker() (*Broker, error) {
	id, e := randomID(8)
	return &Broker{epoch: id, subscribers: map[chan Event]struct{}{}}, e
}
func (b *Broker) Publish(kind, scope string, slot *int, value any) {
	b.publish("", kind, scope, slot, value)
}
func (b *Broker) PublishFor(key, kind, scope string, slot *int, value any) {
	b.publish(key, kind, scope, slot, value)
}
func (b *Broker) publish(key, kind, scope string, slot *int, value any) {
	raw, e := json.Marshal(value)
	if e != nil || len(raw) > 65536 {
		return
	}
	if slot != nil {
		v := *slot
		slot = &v
	}
	b.mu.Lock()
	defer b.mu.Unlock()
	b.sequence++
	event := Event{TargetKey: key, ID: fmt.Sprintf("%s:%d", b.epoch, b.sequence), Type: kind, Scope: scope, Slot: slot, Time: time.Now().UTC(), Data: raw}
	b.ring = append(b.ring, event)
	if len(b.ring) > 512 {
		copy(b.ring, b.ring[len(b.ring)-512:])
		b.ring = b.ring[:512]
	}
	for ch := range b.subscribers {
		select {
		case ch <- event:
		default:
			delete(b.subscribers, ch)
			close(ch)
		}
	}
}
func (b *Broker) Subscribe(last string) ([]Event, <-chan Event, func(), bool, error) {
	b.mu.Lock()
	defer b.mu.Unlock()
	if len(b.subscribers) >= 2 {
		return nil, nil, nil, false, errors.New("event_stream_limit")
	}
	reset := false
	replay := []Event{}
	if last != "" {
		parts := strings.Split(last, ":")
		if len(last) > 64 || len(parts) != 2 {
			return nil, nil, nil, false, errors.New("invalid_event_id")
		}
		n, e := strconv.ParseUint(parts[1], 10, 64)
		if e != nil {
			return nil, nil, nil, false, errors.New("invalid_event_id")
		}
		if parts[0] != b.epoch || n > b.sequence || (len(b.ring) > 0 && n+1 < b.sequence-uint64(len(b.ring))+1) {
			reset = true
		} else {
			for _, v := range b.ring {
				p := strings.LastIndexByte(v.ID, ':')
				seq, _ := strconv.ParseUint(v.ID[p+1:], 10, 64)
				if seq > n {
					replay = append(replay, v)
				}
			}
		}
	}
	ch := make(chan Event, 64)
	b.subscribers[ch] = struct{}{}
	cancel := func() {
		b.mu.Lock()
		if _, ok := b.subscribers[ch]; ok {
			delete(b.subscribers, ch)
			close(ch)
		}
		b.mu.Unlock()
	}
	return replay, ch, cancel, reset, nil
}
func eventAllowed(k Key, e Event) bool {
	return (e.TargetKey == "" || e.TargetKey == k.ID) && k.Allows(e.Scope) && (e.Slot == nil || k.Slot(*e.Slot))
}
