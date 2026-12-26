package gateway

import (
	"github.com/kanoqwq/e5-sip-gateway/internal/delivery"
	"github.com/kanoqwq/e5-sip-gateway/internal/sip"
	"path/filepath"
	"testing"
)

func TestConsecutiveSMSIsAcceptedWhilePreviousStillSubmitting(t *testing.T) {
	s, _, _, sent := callServer(t)
	f := &fakeSMS{gate: make(chan struct{})}
	s.SMS = f
	s.Journal = &delivery.Store{Root: filepath.Join(t.TempDir(), "receipts")}
	for _, id := range []string{"sms-first", "sms-second"} {
		m := parsed(t, request("MESSAGE", 3, ""))
		m.Set("Call-ID", id)
		m.RequestURI = "sip:123456@e5.local"
		m.Set("Content-Type", "text/plain")
		m.Body = []byte(id)
		signedRequest(t, s, m)
		r := parsed(t, s.Handle(m.Bytes(), "127.0.0.1:29000", "udp"))
		if r.Status != 100 {
			t.Fatal(r.Status)
		}
		sentMessage(t, sent, func(m *sip.Message) bool { return m.Status == 202 && m.Get("Call-ID") == id })
	}
	f.mu.Lock()
	if f.count != 1 || f.text != "sms-first" {
		t.Fatal("submissions were not serialized", f.count, f.text)
	}
	f.mu.Unlock()
	close(f.gate)
	until(t, func() bool { s.mu.Lock(); defer s.mu.Unlock(); return len(s.pendingSMS) == 0 })
	f.mu.Lock()
	defer f.mu.Unlock()
	if f.count != 2 || f.text != "sms-second" {
		t.Fatal(f.count, f.text)
	}
}
