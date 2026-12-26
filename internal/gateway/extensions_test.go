package gateway

import (
	"fmt"
	"strings"
	"testing"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/config"
	"github.com/kanoqwq/e5-sip-gateway/internal/media"
	"github.com/kanoqwq/e5-sip-gateway/internal/sip"
)

type extensionPacket struct {
	m                   *sip.Message
	endpoint, transport string
}

func extensionFixture(t *testing.T, transport string) (*Server, chan extensionPacket) {
	t.Helper()
	s := server(t)
	s.Config.Accounts = append(s.Config.Accounts, config.Account{Username: "desk", Password: "test-password-1234", SIM: 0, Enabled: true})
	register(t, s)
	m := parsed(t, request("REGISTER", 1, ""))
	m.Set("From", "<sip:desk@e5.local>;tag=desk-register")
	m.Set("To", "<sip:desk@e5.local>")
	m.Set("Call-ID", "register-desk")
	m.Set("Via", "SIP/2.0/"+strings.ToUpper(transport)+" 127.0.0.1:29010;branch=z9hG4bK-desk")
	m.Set("Contact", "<sip:desk@127.0.0.1:29010>")
	r := parsed(t, s.Handle(m.Bytes(), "127.0.0.1:29010", transport))
	if r.Status != 401 {
		t.Fatal(r)
	}
	nonce := sip.DigestFields(r.Get("WWW-Authenticate"))["nonce"]
	auth := parsed(t, request("REGISTER", 2, authorization(nonce, "desk", "e5.local", "sip:e5.local", "00000001"))).Get("Authorization")
	m.Set("CSeq", "2 REGISTER")
	m.Set("Authorization", auth)
	if r = parsed(t, s.Handle(m.Bytes(), "127.0.0.1:29010", transport)); r.Status != 200 {
		t.Fatal(r)
	}
	packets := make(chan extensionPacket, 100)
	s.Send = func(b []byte, endpoint, transport string) {
		m, err := sip.ParseMessage(b)
		if err != nil {
			panic(err)
		}
		packets <- extensionPacket{m, endpoint, transport}
	}
	return s, packets
}
func extensionInvite(t *testing.T, s *Server) *sip.Message {
	t.Helper()
	m := parsed(t, request("INVITE", 3, ""))
	m.RequestURI = "sip:desk@e5.local"
	m.Set("To", "<sip:desk@e5.local>")
	m.Set("Call-ID", "internal-call")
	m.Set("Content-Type", "application/sdp")
	m.Body = media.SDP("127.0.0.1", 30000, 101)
	return signedRequest(t, s, m)
}
func extensionTake(t *testing.T, ch chan extensionPacket, predicate func(*sip.Message) bool) extensionPacket {
	t.Helper()
	timer := time.NewTimer(time.Second)
	defer timer.Stop()
	for {
		select {
		case p := <-ch:
			if predicate(p.m) {
				return p
			}
		case <-timer.C:
			t.Fatal("missing forwarded SIP packet")
			return extensionPacket{}
		}
	}
}
func extensionAnswer(m *sip.Message, status int) *sip.Message {
	r := m.Response(status, "Fixture")
	r.Set("To", m.Get("To")+";tag=desk-dialog")
	if status == 200 {
		r.Set("Contact", "<sip:desk@127.0.0.1:29010>")
		r.Set("Content-Type", "application/sdp")
		r.Body = media.SDP("127.0.0.1", 30002, 101)
	}
	// A proxy's Record-Route is reflected by the callee into dialog responses.
	for _, route := range m.GetAll("Record-Route") {
		r.Add("Record-Route", route)
	}
	return r
}
func TestRegisteredClientsCallWithoutModemAndBothSidesCanHangup(t *testing.T) {
	for _, transport := range []string{"udp", "tcp"} {
		t.Run(transport, func(t *testing.T) {
			s, ch := extensionFixture(t, transport)
			calls := &fakeCalls{}
			s.Calls = calls
			original := extensionInvite(t, s)
			if r := parsed(t, s.Handle(original.Bytes(), "127.0.0.1:29000", "udp")); r.Status != 100 {
				t.Fatal(r)
			}
			invite := extensionTake(t, ch, func(m *sip.Message) bool { return m.Method == "INVITE" })
			if invite.endpoint != "127.0.0.1:29010" || invite.transport != transport || invite.m.Get("Authorization") != "" || invite.m.Get("Proxy-Authorization") != "" || string(invite.m.Body) != string(original.Body) {
				t.Fatal("unsafe relay", invite)
			}
			if len(invite.m.GetAll("Via")) != 2 || !strings.Contains(invite.m.Get("Record-Route"), "transport="+transport) {
				t.Fatal(invite.m)
			}
			ring := extensionAnswer(invite.m, 180)
			s.Handle(ring.Bytes(), invite.endpoint, transport)
			p := extensionTake(t, ch, func(m *sip.Message) bool { return m.Status == 180 })
			if p.endpoint != "127.0.0.1:29000" || len(p.m.GetAll("Via")) != 1 {
				t.Fatal(p)
			}
			answer := extensionAnswer(invite.m, 200)
			s.Handle(answer.Bytes(), invite.endpoint, transport)
			p = extensionTake(t, ch, func(m *sip.Message) bool { return m.Status == 200 })
			if string(p.m.Body) != string(answer.Body) || !strings.Contains(p.m.Get("Record-Route"), "transport=udp") {
				t.Fatal(p.m)
			}
			ack := dialogRequest(t, original, p.m, "ACK", 3)
			s.Handle(ack.Bytes(), "127.0.0.1:29000", "udp")
			a := extensionTake(t, ch, func(m *sip.Message) bool { return m.Method == "ACK" })
			if a.endpoint != invite.endpoint {
				t.Fatal(a)
			}
			info := dialogRequest(t, original, p.m, "INFO", 4)
			info.Set("Content-Type", "application/dtmf-relay")
			info.Body = []byte("Signal=5\r\nDuration=160\r\n")
			s.Handle(info.Bytes(), "127.0.0.1:29000", "udp")
			tone := extensionTake(t, ch, func(m *sip.Message) bool { return m.Method == "INFO" })
			if string(tone.m.Body) != string(info.Body) {
				t.Fatal(tone)
			}
			s.Handle(tone.m.Response(200, "OK").Bytes(), invite.endpoint, transport)
			extensionTake(t, ch, func(m *sip.Message) bool { return m.Status == 200 && m.CSeqMethod() == "INFO" })
			bye := cloneSIP(original)
			bye.Method = "BYE"
			bye.Set("From", answer.Get("To"))
			bye.Set("To", original.Get("From"))
			bye.Set("CSeq", "1 BYE")
			bye.Set("Via", "SIP/2.0/"+strings.ToUpper(transport)+" 127.0.0.1:29010;branch=z9hG4bK-desk-bye")
			bye.Body = nil
			if r := parsed(t, s.Handle(bye.Bytes(), "127.0.0.1:29999", transport)); r.Status != 481 {
				t.Fatal("foreign endpoint hijacked dialog", r)
			}
			s.Handle(bye.Bytes(), invite.endpoint, transport)
			forwardBye := extensionTake(t, ch, func(m *sip.Message) bool { return m.Method == "BYE" })
			if forwardBye.endpoint != "127.0.0.1:29000" {
				t.Fatal(forwardBye)
			}
			s.Handle(forwardBye.m.Response(200, "OK").Bytes(), "127.0.0.1:29000", "udp")
			extensionTake(t, ch, func(m *sip.Message) bool { return m.Status == 200 && m.CSeqMethod() == "BYE" })
			if r := parsed(t, s.Handle(bye.Bytes(), invite.endpoint, transport)); r.Status != 200 {
				t.Fatal("BYE retransmission lost", r)
			}
			calls.mu.Lock()
			defer calls.mu.Unlock()
			if calls.dials != 0 || len(calls.actions) != 0 || s.LocalSnapshot().Call != nil {
				t.Fatal("internal call touched cellular owner")
			}
		})
	}
}

func TestInternalCancelBusyOfflineAuthenticationAndResponseIsolation(t *testing.T) {
	s, ch := extensionFixture(t, "udp")
	original := extensionInvite(t, s)
	bad := cloneSIP(original)
	bad.Remove("Authorization")
	if r := parsed(t, s.Handle(bad.Bytes(), "127.0.0.1:29999", "udp")); r.Status != 403 {
		t.Fatal(r)
	}
	if r := parsed(t, s.Handle(bad.Bytes(), "127.0.0.1:29000", "udp")); r.Status != 401 {
		t.Fatal(r)
	}
	if r := parsed(t, s.Handle(original.Bytes(), "127.0.0.1:29000", "udp")); r.Status != 100 {
		t.Fatal(r)
	}
	invite := extensionTake(t, ch, func(m *sip.Message) bool { return m.Method == "INVITE" })
	if r := parsed(t, s.Handle(bad.Bytes(), "127.0.0.1:29000", "udp")); r.Status != 403 {
		t.Fatal("unauthenticated retransmission", r)
	}
	forged := extensionAnswer(invite.m, 200)
	s.Handle(forged.Bytes(), "127.0.0.1:29999", "udp")
	s.mu.Lock()
	established := s.extensions[original.Get("Call-ID")].established
	s.mu.Unlock()
	if established {
		t.Fatal("foreign response accepted")
	}
	second := cloneSIP(original)
	second.Set("Call-ID", "second-call")
	second.Set("Via", "SIP/2.0/UDP 127.0.0.1:29000;branch=z9hG4bK-second")
	second = signedRequest(t, s, second)
	if r := parsed(t, s.Handle(second.Bytes(), "127.0.0.1:29000", "udp")); r.Status != 486 {
		t.Fatal(r)
	}
	cancel := cloneSIP(original)
	cancel.Method = "CANCEL"
	cancel.Set("CSeq", "3 CANCEL")
	cancel.Body = nil
	s.Handle(cancel.Bytes(), "127.0.0.1:29000", "udp")
	forwardCancel := extensionTake(t, ch, func(m *sip.Message) bool { return m.Method == "CANCEL" })
	if forwardCancel.m.Get("Via") != invite.m.Get("Via") {
		t.Fatal("CANCEL did not reuse INVITE branch")
	}
	response := extensionAnswer(invite.m, 487)
	s.Handle(response.Bytes(), "127.0.0.1:29010", "udp")
	extensionTake(t, ch, func(m *sip.Message) bool { return m.Method == "ACK" })
	extensionTake(t, ch, func(m *sip.Message) bool { return m.Status == 487 })
	s.mu.Lock()
	closed := s.extensions[original.Get("Call-ID")].closed
	s.mu.Unlock()
	if !closed {
		t.Fatal("cancelled dialog still busy")
	}
	s.mu.Lock()
	delete(s.bindings, "desk")
	s.mu.Unlock()
	offline := cloneSIP(original)
	offline.Set("Call-ID", "offline")
	offline.Set("Via", "SIP/2.0/UDP 127.0.0.1:29000;branch=z9hG4bK-offline")
	offline = signedRequest(t, s, offline)
	if r := parsed(t, s.Handle(offline.Bytes(), "127.0.0.1:29000", "udp")); r.Status != 480 {
		t.Fatal(r)
	}
}

func TestInternalTimeoutCancelsPeerAndLateAnswerCanBeCleanedUp(t *testing.T) {
	s, ch := extensionFixture(t, "udp")
	original := extensionInvite(t, s)
	s.Handle(original.Bytes(), "127.0.0.1:29000", "udp")
	invite := extensionTake(t, ch, func(m *sip.Message) bool { return m.Method == "INVITE" })
	s.mu.Lock()
	d := s.extensions[original.Get("Call-ID")]
	d.initial.timer.Stop()
	s.expireExtensionTransactionLocked(d, d.initial)
	s.mu.Unlock()
	extensionTake(t, ch, func(m *sip.Message) bool { return m.Status == 408 })
	extensionTake(t, ch, func(m *sip.Message) bool { return m.Method == "CANCEL" })
	answer := extensionAnswer(invite.m, 200)
	s.Handle(answer.Bytes(), "127.0.0.1:29010", "udp")
	response := extensionTake(t, ch, func(m *sip.Message) bool { return m.Status == 200 })
	ack := dialogRequest(t, original, response.m, "ACK", 3)
	s.Handle(ack.Bytes(), "127.0.0.1:29000", "udp")
	extensionTake(t, ch, func(m *sip.Message) bool { return m.Method == "ACK" })
	bye := dialogRequest(t, original, response.m, "BYE", 4)
	s.Handle(bye.Bytes(), "127.0.0.1:29000", "udp")
	extensionTake(t, ch, func(m *sip.Message) bool { return m.Method == "BYE" })
}

func TestDisabledNumericAccountCannotFallThroughToCellular(t *testing.T) {
	s, ch := extensionFixture(t, "udp")
	_ = ch
	s.Config.Accounts = append(s.Config.Accounts, config.Account{Username: "12345", Password: "test-password-1234", Enabled: false})
	original := extensionInvite(t, s)
	original.Set("Call-ID", "numeric")
	original.RequestURI = "sip:12345@e5.local"
	original.Set("To", "<sip:12345@e5.local>")
	original.Remove("Authorization")
	original = signedRequest(t, s, original)
	if r := parsed(t, s.Handle(original.Bytes(), "127.0.0.1:29000", "udp")); r.Status != 480 {
		t.Fatal(fmt.Sprintf("numeric account went to cellular path: %d", r.Status))
	}
}

func TestInternalRetransmissionAndRevokedAccountCleanup(t *testing.T) {
	s, ch := extensionFixture(t, "udp")
	original := extensionInvite(t, s)
	s.Handle(original.Bytes(), "127.0.0.1:29000", "udp")
	invite := extensionTake(t, ch, func(m *sip.Message) bool { return m.Method == "INVITE" })
	if r := parsed(t, s.Handle(original.Bytes(), "127.0.0.1:29000", "udp")); r.Status != 100 {
		t.Fatal(r)
	}
	retry := extensionTake(t, ch, func(m *sip.Message) bool { return m.Method == "INVITE" })
	if retry.m.Get("Via") != invite.m.Get("Via") {
		t.Fatal("retransmission changed transaction")
	}
	answer := extensionAnswer(invite.m, 200)
	s.Handle(answer.Bytes(), "127.0.0.1:29010", "udp")
	response := extensionTake(t, ch, func(m *sip.Message) bool { return m.Status == 200 })
	if r := parsed(t, s.Handle(original.Bytes(), "127.0.0.1:29000", "udp")); r.Status != 200 || r.Get("To") != response.m.Get("To") {
		t.Fatal("final response was not cached")
	}
	if len(s.InternalCalls()) != 1 || !s.InternalCalls()[0].Active {
		t.Fatal(s.InternalCalls())
	}
	s.mu.Lock()
	updated := s.Config
	updated.Accounts = append([]config.Account(nil), s.Config.Accounts...)
	s.mu.Unlock()
	updated.Accounts[1].Enabled = false
	if err := s.ApplyConfig(updated); err != nil {
		t.Fatal(err)
	}
	a := extensionTake(t, ch, func(m *sip.Message) bool { return m.Method == "BYE" })
	b := extensionTake(t, ch, func(m *sip.Message) bool { return m.Method == "BYE" })
	if a.endpoint == b.endpoint || len(s.InternalCalls()) != 0 {
		t.Fatal(a, b, s.InternalCalls())
	}
}

func TestInternalRoutingDoesNotFollowContactsOrTrustForgedResponses(t *testing.T) {
	s, ch := extensionFixture(t, "udp")
	s.mu.Lock()
	binding := s.bindings["desk"]
	binding.Contact = "sip:desk@203.0.113.77:5060"
	s.bindings["desk"] = binding
	s.mu.Unlock()
	original := extensionInvite(t, s)
	s.Handle(original.Bytes(), "127.0.0.1:29000", "udp")
	invite := extensionTake(t, ch, func(m *sip.Message) bool { return m.Method == "INVITE" })
	if invite.endpoint != "127.0.0.1:29010" {
		t.Fatal("Contact became an arbitrary relay destination", invite)
	}
	for _, mutate := range []func(*sip.Message){
		func(m *sip.Message) { m.Set("Via", "SIP/2.0/UDP gateway;branch=z9hG4bK-forged") },
		func(m *sip.Message) { m.Set("CSeq", "99 INVITE") },
		func(m *sip.Message) { m.Set("From", "<sip:other@e5.local>;tag=other") },
	} {
		forged := extensionAnswer(invite.m, 200)
		mutate(forged)
		s.Handle(forged.Bytes(), "127.0.0.1:29010", "udp")
	}
	s.mu.Lock()
	active := s.extensions[original.Get("Call-ID")].established
	s.mu.Unlock()
	if active {
		t.Fatal("forged response activated dialog")
	}
}

func TestInternalUDPRetransmissionAfterUpstreamTrying(t *testing.T) {
	s, ch := extensionFixture(t, "udp")
	original := extensionInvite(t, s)
	if r := parsed(t, s.Handle(original.Bytes(), "127.0.0.1:29000", "udp")); r.Status != 100 {
		t.Fatal(r)
	}
	first := extensionTake(t, ch, func(m *sip.Message) bool { return m.Method == "INVITE" })
	s.mu.Lock()
	d := s.extensions[original.Get("Call-ID")]
	tx := d.initial
	tx.retry.Stop()
	s.retryExtensionTransactionLocked(d, tx)
	s.mu.Unlock()
	retry := extensionTake(t, ch, func(m *sip.Message) bool { return m.Method == "INVITE" })
	if first.m.Get("Via") != retry.m.Get("Via") || string(first.m.Body) != string(retry.m.Body) {
		t.Fatal("retry changed INVITE transaction")
	}
	s.Handle(extensionAnswer(first.m, 180).Bytes(), "127.0.0.1:29010", "udp")
	extensionTake(t, ch, func(m *sip.Message) bool { return m.Status == 180 })
	s.mu.Lock()
	s.retryExtensionTransactionLocked(d, tx)
	s.mu.Unlock()
	select {
	case p := <-ch:
		t.Fatal("INVITE retransmitted after provisional response", p)
	case <-time.After(30 * time.Millisecond):
	}
}
