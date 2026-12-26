package gateway

import (
	"context"
	"errors"
	"github.com/kanoqwq/e5-sip-gateway/internal/config"
	"github.com/kanoqwq/e5-sip-gateway/internal/delivery"
	"github.com/kanoqwq/e5-sip-gateway/internal/e5"
	"github.com/kanoqwq/e5-sip-gateway/internal/sip"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"testing"
	"time"
)

type fakeSMS struct {
	mu         sync.Mutex
	count, sim int
	text       string
	gate       chan struct{}
}

func (f *fakeSMS) SendSMS(_ context.Context, number, text string, sim int) error {
	f.mu.Lock()
	f.count++
	f.text = text
	f.sim = sim
	f.mu.Unlock()
	if f.gate != nil {
		<-f.gate
	}
	return nil
}
func TestMessageCPIMAndControlDoNotBecomeCarrierSMS(t *testing.T) {
	m := &sip.Message{Body: []byte("From: <sip:phone@example>\r\nTo: <sip:123@example>\r\n\r\nContent-Type: text/plain;charset=utf-8\r\n\r\n中文\nsecond line")}
	m.Add("Content-Type", "message/cpim")
	body, control, err := SMSBody(m)
	if err != nil || control || body != "中文\nsecond line" {
		t.Fatal(body, control, err)
	}
	m.Set("Content-Type", "application/im-iscomposing+xml")
	if _, control, err = SMSBody(m); !control || err != nil {
		t.Fatal("typing notification not recognized")
	}
	m.Set("Content-Type", "application/octet-stream")
	if _, _, err = SMSBody(m); err == nil {
		t.Fatal("accepted binary SMS")
	}
}
func TestSendingAcceptsBeforeSlowModemAndNeverRepeats(t *testing.T) {
	s, _, _, sent := callServer(t)
	f := &fakeSMS{gate: make(chan struct{})}
	s.SMS = f
	s.Journal = &delivery.Store{Root: t.TempDir()}
	m := parsed(t, request("MESSAGE", 3, ""))
	m.RequestURI = "sip:123456@e5.local"
	m.Set("Call-ID", "sms-unique")
	m.Set("Content-Type", "text/plain;charset=utf-8")
	m.Body = []byte("line one\n中文")
	signedRequest(t, s, m)
	r := parsed(t, s.Handle(m.Bytes(), "127.0.0.1:29000", "udp"))
	if r.Status != 100 {
		t.Fatal(r.Status)
	}
	sentMessage(t, sent, func(m *sip.Message) bool { return m.Status == 202 })
	for i := 0; i < 5; i++ {
		if r = parsed(t, s.Handle(m.Bytes(), "127.0.0.1:29000", "udp")); r.Status != 202 {
			t.Fatal(r.Status)
		}
	}
	close(f.gate)
	until(t, func() bool { s.mu.Lock(); defer s.mu.Unlock(); return len(s.pendingSMS) == 0 })
	f.mu.Lock()
	defer f.mu.Unlock()
	if f.count != 1 || f.sim != 1 || f.text != "line one\n中文" {
		t.Fatal(f.count, f.sim, f.text)
	}
	// The durable receipt is consulted even after the in-memory response expires.
	s.mu.Lock()
	s.cache = map[string]cached{}
	s.nc = map[string]uint64{}
	s.mu.Unlock()
	s.Handle(m.Bytes(), "127.0.0.1:29000", "udp")
	sentMessage(t, sent, func(m *sip.Message) bool { return m.Status == 200 })
}
func TestIncomingSMSPersistsAcrossClientOfflineAndRestart(t *testing.T) {
	s, _, _, sent := callServer(t)
	path := filepath.Join(t.TempDir(), "inbox.json")
	if err := s.OpenInbox(path); err != nil {
		t.Fatal(err)
	}
	s.ObserveSMS([]e5.SMS{{ID: 1, Direction: "in", Card: 1, Text: "historical"}})
	s.mu.Lock()
	delete(s.bindings, "phone")
	s.mu.Unlock()
	messages := []e5.SMS{{ID: 1, Direction: "in", Card: 1, Text: "historical"}, {ID: 2, Direction: "in", Card: 1, Number: "123456", Text: "new\n中文"}}
	s.ObserveSMS(messages)
	s.Close()
	fresh := server(t)
	t.Cleanup(fresh.Close)
	fresh.Config.Accounts[0].Incoming = true
	fresh.Send = func(raw []byte, _, _ string) {
		m, e := sip.ParseMessage(raw)
		if e == nil {
			sent <- m
		}
	}
	if err := fresh.OpenInbox(path); err != nil {
		t.Fatal(err)
	}
	fresh.ObserveSMS(messages)
	register(t, fresh)
	m := sentMessage(t, sent, func(m *sip.Message) bool { return m.Method == "MESSAGE" })
	if string(m.Body) != "new\n中文" || m.Get("X-SIM-Slot") != "1" {
		t.Fatal("message corrupted or sent via wrong SIM")
	}
	if !strings.Contains(m.Get("From"), "@127.0.0.1:25060>") || strings.Contains(m.Get("From"), "e5.local") {
		t.Fatal("reply/callback address incorrectly uses the authentication realm")
	}
	ack := m.Response(200, "OK")
	ack.Set("Via", m.Get("Via")+";received=127.0.0.1")
	fresh.Handle(ack.Bytes(), "127.0.0.1:29000", "udp")
	fresh.mu.Lock()
	defer fresh.mu.Unlock()
	if len(fresh.queue.state.Pending) != 0 {
		t.Fatal("ack did not retire queued message")
	}
	raw, _ := os.ReadFile(path)
	if len(raw) == 0 {
		t.Fatal("queue not durable")
	}
}

func TestNativeSMSCursorIsIndependentForEachLogicalSIM(t *testing.T) {
	s := server(t)
	defer s.Close()
	s.Config.Accounts[0].Incoming = true
	s.Config.Accounts[0].SIM = 1
	if err := s.OpenInbox(filepath.Join(t.TempDir(), "queue.json")); err != nil {
		t.Fatal(err)
	}
	s.ObserveSMS([]e5.SMS{{ID: 900, Card: 0, Direction: "in"}, {ID: 1, Card: 1, Direction: "in"}})
	s.ObserveSMS([]e5.SMS{{ID: 901, Card: 0, Direction: "in"}, {ID: 2, Card: 1, Direction: "in", Text: "new card2 message"}})
	s.mu.Lock()
	defer s.mu.Unlock()
	if len(s.queue.state.Pending) != 1 || s.queue.state.Pending[0].SMS.Card != 1 || s.queue.state.LastBySIM[0] != 901 || s.queue.state.LastBySIM[1] != 2 {
		t.Fatal("card1 cursor hid card2 message", s.queue.state)
	}
}
func TestSMSJournalUnknownResultNeverSubmitsAgain(t *testing.T) {
	root := t.TempDir()
	s := &delivery.Store{Root: root}
	count := 0
	if err := s.Put("interrupted", delivery.Record{State: "pending", Status: 503, Reason: "pending"}); err != nil {
		t.Fatal(err)
	}
	r, err := s.Once("interrupted", func() error { count++; return nil })
	if err != nil || r.Status != 503 || count != 0 {
		t.Fatal(r, err, count)
	}
	_, err = s.Once("failed", func() error { count++; return errors.New("sms_result_unknown") })
	if err != nil {
		t.Fatal(err)
	}
	again := &delivery.Store{Root: root}
	r, err = again.Once("failed", func() error { count++; return nil })
	if err != nil || r.Status != 503 || count != 1 {
		t.Fatal(r, err, count)
	}
	if info, e := os.Stat(root); e != nil || info.Mode().Perm() != 0700 {
		t.Fatal(info, e)
	}
	_ = time.Now()
}

func TestSameNativeIDAndContentRoutesOnlyToItsSlotAccount(t *testing.T) {
	s := server(t)
	one := s.Config.Accounts[0]
	one.Username = "slot-zero"
	one.SIM = 0
	one.Incoming = true
	two := one
	two.Username = "slot-one"
	two.SIM = 1
	s.Config.Accounts = []config.Account{one, two}
	if err := s.OpenInbox(filepath.Join(t.TempDir(), "queue.json")); err != nil {
		t.Fatal(err)
	}
	s.ObserveSMS(nil) // Seed before either message arrives.
	rows := []e5.SMS{{ID: 1, Card: 0, Direction: "in", Text: "identical"}, {ID: 1, Card: 1, Direction: "in", Text: "identical"}}
	s.ObserveSMS(rows)
	s.ObserveSMS(rows)
	s.mu.Lock()
	defer s.mu.Unlock()
	if len(s.queue.state.Pending) != 2 {
		t.Fatal(s.queue.state)
	}
	for _, item := range s.queue.state.Pending {
		expected := []string{"slot-zero", "slot-one"}[item.SMS.Card]
		if item.User != expected {
			t.Fatal("cross-slot delivery", item.User, item.SMS.Card)
		}
	}
}
