package gateway

import (
	"bufio"
	"context"
	"crypto/md5"
	"fmt"
	"github.com/kanoqwq/e5-sip-gateway/internal/config"
	"github.com/kanoqwq/e5-sip-gateway/internal/sip"
	"net"
	"strings"
	"testing"
	"time"
)

func server(t *testing.T) *Server {
	t.Helper()
	c := config.Default()
	c.Enabled = true
	c.Listen = "127.0.0.1:25060"
	c.Accounts = []config.Account{{Username: "phone", Password: "test-password-1234", Enabled: true, SIM: 1}}
	s, e := New(c)
	if e != nil {
		t.Fatal(e)
	}
	t.Cleanup(s.Close)
	return s
}
func request(method string, seq int, auth string) []byte {
	uri := "sip:e5.local"
	if method == "INVITE" {
		uri = "sip:12345@e5.local"
	}
	return []byte(fmt.Sprintf("%s %s SIP/2.0\r\nVia: SIP/2.0/UDP 127.0.0.1:29000;branch=z9hG4bK-%d;rport\r\nFrom: <sip:phone@e5.local>;tag=test\r\nTo: <sip:phone@e5.local>\r\nCall-ID: registration-test\r\nCSeq: %d %s\r\nContact: <sip:phone@127.0.0.1:29000>\r\nExpires: 3600\r\n%sContent-Length: 0\r\n\r\n", method, uri, seq, seq, method, auth))
}
func parsed(t *testing.T, raw []byte) *sip.Message {
	t.Helper()
	m, e := sip.ParseMessage(raw)
	if e != nil {
		t.Fatal(e)
	}
	return m
}
func md5sum(s string) string { return fmt.Sprintf("%x", md5.Sum([]byte(s))) }
func authorization(nonce, user, realm, uri, nc string) string {
	ha1 := md5sum(user + ":" + realm + ":test-password-1234")
	ha2 := md5sum("REGISTER:" + uri)
	response := md5sum(ha1 + ":" + nonce + ":" + nc + ":client:auth:" + ha2)
	return fmt.Sprintf("Authorization: Digest username=%q, realm=%q, uri=%q, nonce=%q, nc=%s, cnonce=\"client\", qop=auth, response=%q\r\n", user, realm, uri, nonce, nc, response)
}
func register(t *testing.T, s *Server) []byte {
	t.Helper()
	challenge := parsed(t, s.Handle(request("REGISTER", 1, ""), "127.0.0.1:29000", "udp"))
	if challenge.Status != 401 {
		t.Fatal(challenge)
	}
	nonce := sip.DigestFields(challenge.Get("WWW-Authenticate"))["nonce"]
	raw := request("REGISTER", 2, authorization(nonce, "phone", "e5.local", "sip:e5.local", "00000001"))
	if r := parsed(t, s.Handle(raw, "127.0.0.1:29000", "udp")); r.Status != 200 {
		t.Fatal(r)
	}
	return raw
}
func TestLinphoneDigestRetransmissionAndSIM(t *testing.T) {
	s := server(t)
	raw := register(t, s)
	if parsed(t, s.Handle(raw, "127.0.0.1:29000", "udp")).Status != 200 {
		t.Fatal("UDP retransmission was rejected")
	}
	rs := s.Registrations()
	if len(rs) != 1 || rs[0].SIM != 1 {
		t.Fatal(rs)
	}
	if parsed(t, s.Handle(signedRequest(t, s, parsed(t, request("INVITE", 3, ""))).Bytes(), "127.0.0.1:29000", "udp")).Status != 503 {
		t.Fatal("unvalidated media must reject calls before touching modem")
	}
	if parsed(t, s.Handle(request("INVITE", 3, ""), "127.0.0.1:29001", "udp")).Status != 403 {
		t.Fatal("unregistered endpoint accepted")
	}
	if parsed(t, s.Handle(request("INVITE", 3, ""), "127.0.0.1:29000", "tcp")).Status != 403 {
		t.Fatal("registration crossed transports")
	}
}

func TestRegistrationProvidesRoutableServiceRouteWithoutChangingDigestRealm(t *testing.T) {
	s := server(t)
	s.Config.AdvertiseIP = "192.168.77.1"
	raw := register(t, s)
	r := parsed(t, s.Handle(raw, "127.0.0.1:29000", "udp"))
	if r.Get("Service-Route") != "<sip:192.168.77.1:25060;transport=udp;lr>" || s.Config.Realm != "e5.local" {
		t.Fatal("registration and outbound service route disagree")
	}
	if s.contact() != "<sip:gateway@192.168.77.1:25060>" {
		t.Fatal("unroutable advertised contact")
	}
}
func TestDigestIdentityRealmURIAndReplay(t *testing.T) {
	for _, test := range []struct{ user, realm, uri string }{{"other", "e5.local", "sip:e5.local"}, {"phone", "wrong", "sip:e5.local"}, {"phone", "e5.local", "sip:other"}} {
		s := server(t)
		challenge := parsed(t, s.Handle(request("REGISTER", 1, ""), "127.0.0.1:29000", "udp"))
		nonce := sip.DigestFields(challenge.Get("WWW-Authenticate"))["nonce"]
		if parsed(t, s.Handle(request("REGISTER", 2, authorization(nonce, test.user, test.realm, test.uri, "00000001")), "127.0.0.1:29000", "udp")).Status != 401 {
			t.Fatal(test)
		}
	}
	s := server(t)
	raw := register(t, s)
	replay := strings.Replace(string(raw), "CSeq: 2 REGISTER", "CSeq: 3 REGISTER", 1)
	if parsed(t, s.Handle([]byte(replay), "127.0.0.1:29000", "udp")).Status != 401 {
		t.Fatal("digest nonce count replay accepted")
	}
}
func TestCompactHeadersAndFraming(t *testing.T) {
	s := server(t)
	raw := string(request("OPTIONS", 1, ""))
	for _, pair := range [][2]string{{"Via:", "v:"}, {"From:", "f:"}, {"To:", "t:"}, {"Call-ID:", "i:"}, {"Content-Length:", "l:"}} {
		raw = strings.ReplaceAll(raw, pair[0], pair[1])
	}
	if parsed(t, s.Handle([]byte(raw), "127.0.0.1:29000", "udp")).Status != 200 {
		t.Fatal("compact headers failed")
	}
	reader := bufio.NewReader(strings.NewReader(raw + raw))
	for i := 0; i < 2; i++ {
		frame, e := ReadFrame(reader)
		if e != nil || string(frame) != raw {
			t.Fatal(e)
		}
	}
	for _, broken := range []string{strings.Replace(raw, "l: 0", "l: -1", 1), strings.Replace(raw, "l: 0", "l: 50000", 1), strings.Replace(raw, "l: 0", "l: 0\r\nContent-Length: 1", 1)} {
		if _, e := ReadFrame(bufio.NewReader(strings.NewReader(broken))); e == nil {
			t.Fatal("invalid frame accepted")
		}
	}
}
func TestRegistrationRemovalAndExpiry(t *testing.T) {
	s := server(t)
	register(t, s)
	s.mu.Lock()
	r := s.bindings["phone"]
	r.Expires = time.Now().Add(-time.Second)
	s.bindings["phone"] = r
	s.mu.Unlock()
	if len(s.Registrations()) != 0 {
		t.Fatal("expired lease returned")
	}
	if parsed(t, s.Handle(request("INVITE", 4, ""), "127.0.0.1:29000", "udp")).Status != 403 {
		t.Fatal("expired account could call")
	}
}

func TestReceivedAddressAndUnregister(t *testing.T) {
	s := server(t)
	raw := register(t, s)
	message := parsed(t, raw)
	fields := sip.DigestFields(message.Get("Authorization"))
	unreg := string(request("REGISTER", 3, authorization(fields["nonce"], "phone", "e5.local", "sip:e5.local", "00000002")))
	unreg = strings.Replace(unreg, "Expires: 3600", "Expires: 0", 1)
	response := parsed(t, s.Handle([]byte(unreg), "127.0.0.1:29000", "udp"))
	if response.Status != 200 || len(s.Registrations()) != 0 {
		t.Fatal("unregister failed")
	}
	options := strings.Replace(string(request("OPTIONS", 1, "")), ";rport", ";rport=123;received=192.168.2.5", 1)
	response = parsed(t, s.Handle([]byte(options), "127.0.0.1:29123", "udp"))
	if !strings.Contains(response.Get("Via"), ";rport=29123;received=127.0.0.1") || strings.Contains(response.Get("Via"), "29123=123") {
		t.Fatal(response.Get("Via"))
	}
}
func TestActualUDPAndTCPListenersClose(t *testing.T) {
	reserve, e := net.Listen("tcp4", "127.0.0.1:0")
	if e != nil {
		t.Fatal(e)
	}
	address := reserve.Addr().String()
	reserve.Close()
	s := server(t)
	s.Config.Listen = address
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()
	finished := make(chan error, 1)
	go func() { finished <- s.Serve(ctx) }()
	var conn net.Conn
	for i := 0; i < 40; i++ {
		conn, e = net.DialTimeout("tcp4", address, 100*time.Millisecond)
		if e == nil {
			break
		}
		time.Sleep(10 * time.Millisecond)
	}
	if e != nil {
		t.Fatal(e)
	}
	defer conn.Close()
	conn.SetDeadline(time.Now().Add(time.Second))
	conn.Write(request("OPTIONS", 1, ""))
	frame, e := ReadFrame(bufio.NewReader(conn))
	if e != nil || parsed(t, frame).Status != 200 {
		t.Fatal(e)
	}
	udp, e := net.Dial("udp4", address)
	if e != nil {
		t.Fatal(e)
	}
	defer udp.Close()
	udp.SetDeadline(time.Now().Add(time.Second))
	udp.Write(request("OPTIONS", 1, ""))
	buffer := make([]byte, 4096)
	n, e := udp.Read(buffer)
	if e != nil || parsed(t, buffer[:n]).Status != 200 {
		t.Fatal(e)
	}
	cancel()
	select {
	case e := <-finished:
		if e != nil {
			t.Fatal(e)
		}
	case <-time.After(time.Second):
		t.Fatal("listeners did not close")
	}
}
