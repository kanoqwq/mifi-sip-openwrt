package gateway

import (
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"sort"
	"strconv"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/e5"
	"github.com/kanoqwq/e5-sip-gateway/internal/sip"
)

type queuedSMS struct {
	ID, User string
	SMS      e5.SMS
	Created  time.Time
}
type inboxState struct {
	Seeded    bool
	Last      int64
	LastBySIM map[int]int64 `json:",omitempty"`
	Pending   []queuedSMS
}
type outgoingSMS struct {
	Message             *sip.Message
	Endpoint, Transport string
	QueueID             string
	Done                chan struct{}
}
type InboxQueue struct {
	Path    string
	state   inboxState
	pending map[string]*outgoingSMS
	failed  bool
}

func (s *Server) OpenInbox(path string) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	q := &InboxQueue{Path: path, pending: map[string]*outgoingSMS{}}
	raw, err := os.ReadFile(path)
	if err == nil {
		if json.Unmarshal(raw, &q.state) != nil {
			return errors.New("invalid_sms_delivery_queue")
		}
	} else if !os.IsNotExist(err) {
		return err
	}
	s.queue = q
	if q.state.LastBySIM == nil {
		q.state.LastBySIM = map[int]int64{0: q.state.Last, 1: q.state.Last}
	}
	return nil
}
func (q *InboxQueue) save() error {
	if err := os.MkdirAll(filepath.Dir(q.Path), 0700); err != nil {
		return err
	}
	f, err := os.CreateTemp(filepath.Dir(q.Path), ".inbox-*")
	if err != nil {
		return err
	}
	defer os.Remove(f.Name())
	if err = json.NewEncoder(f).Encode(q.state); err == nil {
		err = f.Sync()
	}
	if e := f.Close(); err == nil {
		err = e
	}
	if err != nil {
		return err
	}
	if err = os.Rename(f.Name(), q.Path); err != nil {
		return err
	}
	dir, err := os.Open(filepath.Dir(q.Path))
	if err != nil {
		return err
	}
	defer dir.Close()
	return dir.Sync()
}

// The initial inbox is a baseline. Once installed, messages arriving while a
// client is offline are retained for 72 hours and acknowledged per SIP account.
// File events are the only input; no second reader of the modem or NR0 exists.
func (s *Server) ObserveSMS(messages []e5.SMS) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if s.closed {
		return
	}
	q := s.queue
	if q == nil {
		return
	}
	next := inboxState{Seeded: true, Last: q.state.Last, Pending: append([]queuedSMS{}, q.state.Pending...)}
	next.LastBySIM = map[int]int64{}
	for sim, last := range q.state.LastBySIM {
		next.LastBySIM[sim] = last
	}
	sort.Slice(messages, func(i, j int) bool { return messages[i].ID < messages[j].ID })
	for _, m := range messages {
		if m.Card < 0 || m.Card > 1 || m.ID <= next.LastBySIM[m.Card] {
			continue
		}
		next.LastBySIM[m.Card] = m.ID
		if m.ID > next.Last {
			next.Last = m.ID
		}
		if !q.state.Seeded || m.Direction != "in" {
			continue
		}
		for _, a := range s.Config.Accounts {
			if a.Enabled && a.Incoming && a.SIM == m.Card {
				// Do not drop an unacknowledged message to make room. The source inbox
				// remains authoritative and will be rescanned after space is available.
				if len(next.Pending) >= 2048 {
					q.failed = true
					return
				}
				next.Pending = append(next.Pending, queuedSMS{ID: randomID() + "@e5-sms", User: a.Username, SMS: m, Created: time.Now()})
			}
		}
	}
	old := q.state
	q.state = next
	if err := q.save(); err != nil {
		q.state = old
		q.failed = true
		return
	}
	q.failed = false
	s.flushSMSLocked()
}
func (s *Server) flushSMSLocked() {
	q := s.queue
	if q == nil || q.failed {
		return
	}
	for _, item := range q.state.Pending {
		if _, ok := q.pending[item.ID]; ok {
			continue
		}
		a, enabled := s.account(item.User)
		r, online := s.bindings[item.User]
		if !enabled || !a.Incoming || !online || a.SIM != item.SMS.Card || time.Now().After(r.Expires) {
			continue
		}
		// Bound concurrent transactions. Subsequent ACKs drain the next items.
		if len(q.pending) >= 16 {
			return
		}
		uri := r.Contact
		if uri == "" {
			uri = fmt.Sprintf("sip:%s@%s", item.User, r.Endpoint)
		}
		number := item.SMS.Number
		if !smsNumber.MatchString(number) {
			number = "unknown"
		}
		m := &sip.Message{Method: "MESSAGE", RequestURI: uri, Body: []byte(item.SMS.Text)}
		m.Add("Via", s.via(r.Transport, randomID()))
		m.Add("Max-Forwards", "70")
		m.Add("From", fmt.Sprintf("<sip:%s@%s>;tag=%s", number, s.sipAddress(), randomID()))
		m.Add("To", fmt.Sprintf("<sip:%s@%s>", item.User, s.sipAddress()))
		m.Add("Call-ID", item.ID)
		m.Add("CSeq", "1 MESSAGE")
		m.Add("Content-Type", "text/plain;charset=utf-8")
		m.Add("X-SIM-Slot", strconv.Itoa(item.SMS.Card))
		out := &outgoingSMS{Message: m, Endpoint: r.Endpoint, Transport: r.Transport, QueueID: item.ID, Done: make(chan struct{})}
		q.pending[item.ID] = out
		go s.transmitSMS(out)
	}
}
func (s *Server) rebindSMSLocked(user, endpoint, transport string) {
	q := s.queue
	if q == nil {
		return
	}
	for _, item := range q.state.Pending {
		if item.User != user {
			continue
		}
		out := q.pending[item.ID]
		if out != nil && (out.Endpoint != endpoint || out.Transport != transport) {
			close(out.Done)
			delete(q.pending, item.ID)
		}
	}
}
func (s *Server) transmitSMS(out *outgoingSMS) {
	data := out.Message.Bytes()
	s.emit(data, out.Endpoint, out.Transport)
	delay := 500 * time.Millisecond
	timer := time.NewTimer(delay)
	defer timer.Stop()
	deadline := time.Now().Add(32 * time.Second)
	for {
		select {
		case <-s.ctx.Done():
			return
		case <-out.Done:
			return
		case <-timer.C:
		}
		if time.Now().After(deadline) {
			s.mu.Lock()
			if s.queue.pending[out.QueueID] == out {
				delete(s.queue.pending, out.QueueID)
			}
			s.mu.Unlock()
			return
		}
		if out.Transport == "udp" {
			s.emit(data, out.Endpoint, out.Transport)
		}
		if delay < 4*time.Second {
			delay *= 2
		}
		timer.Reset(delay)
	}
}
func (s *Server) smsResponseLocked(m *sip.Message, endpoint, transport string) bool {
	q := s.queue
	if q == nil || m.CSeqMethod() != "MESSAGE" {
		return false
	}
	out := q.pending[m.Get("Call-ID")]
	if out == nil {
		return false
	}
	if out.Endpoint != endpoint || out.Transport != transport || m.CSeqNumber() != 1 || viaBranch(m.Get("Via")) != viaBranch(out.Message.Get("Via")) || m.Get("From") != out.Message.Get("From") {
		return true
	}
	if m.Status < 200 {
		return true
	}
	close(out.Done)
	delete(q.pending, out.QueueID)
	if m.Status < 300 {
		old := q.state.Pending
		next := []queuedSMS{}
		for _, v := range old {
			if v.ID != out.QueueID {
				next = append(next, v)
			}
		}
		q.state.Pending = next
		if err := q.save(); err != nil {
			q.state.Pending = old
			q.failed = true
		} else {
			s.flushSMSLocked()
		}
	}
	return true
}
func (s *Server) RetrySMS() {
	s.mu.Lock()
	defer s.mu.Unlock()
	q := s.queue
	if q == nil {
		return
	}
	next := []queuedSMS{}
	for _, item := range q.state.Pending {
		if time.Since(item.Created) < 72*time.Hour {
			next = append(next, item)
		}
	}
	old := q.state.Pending
	if len(old) == len(next) {
		s.flushSMSLocked()
		return
	}
	q.state.Pending = next
	if err := q.save(); err != nil {
		q.state.Pending = old
		q.failed = true
		return
	}
	q.failed = false
	s.flushSMSLocked()
}
