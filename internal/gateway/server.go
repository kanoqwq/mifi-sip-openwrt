package gateway

import (
	"bufio"
	"context"
	"crypto/sha256"
	"encoding/hex"
	"errors"
	"fmt"
	"io"
	"net"
	"strconv"
	"strings"
	"sync"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/config"
	"github.com/kanoqwq/e5-sip-gateway/internal/delivery"
	"github.com/kanoqwq/e5-sip-gateway/internal/e5"
	"github.com/kanoqwq/e5-sip-gateway/internal/media"
	"github.com/kanoqwq/e5-sip-gateway/internal/phonebook"
	"github.com/kanoqwq/e5-sip-gateway/internal/sip"
)

type Registration struct {
	Username  string    `json:"username"`
	Endpoint  string    `json:"endpoint"`
	Transport string    `json:"transport"`
	Expires   time.Time `json:"expires"`
	SIM       int       `json:"sim"`
	Contact   string    `json:"-"`
}
type cached struct {
	response []byte
	until    time.Time
}
type endedDialog struct {
	call  *dialog
	until time.Time
}
type outboundPacket struct {
	data                []byte
	endpoint, transport string
}
type Server struct {
	MediaTrial              bool // Explicit runtime test mode; never saved as validation evidence.
	Config                  config.Config
	mu                      sync.Mutex
	bindings                map[string]Registration
	nonces                  *sip.Nonces
	nc                      map[string]uint64
	cache                   map[string]cached
	connections             map[net.Conn]bool
	closed                  bool
	udp                     *net.UDPConn
	tcp                     net.Listener
	changes                 chan struct{}
	SMS                     SMSBackend
	Journal                 *delivery.Store
	pendingSMS              map[string]bool
	Send                    func([]byte, string, string)
	tcpWrites               sync.Map
	Calls                   CallBackend
	Media                   media.Provider
	Phonebook               *phonebook.Store // Assigned before observers/listeners start.
	historyError            string
	call                    *dialog
	extensions              map[string]*extensionDialog
	localSubscribers        map[chan LocalState]struct{}
	lastSnapshot            e5.Snapshot
	localError              string
	finished                map[string]cached
	ended                   map[string]endedDialog
	ctx                     context.Context
	cancel                  context.CancelFunc
	queue                   *InboxQueue
	workers                 sync.WaitGroup
	smsSubmitted, smsFailed int
	smsError                string
	smsSendMu               sync.Mutex
	smsJobs                 chan smsJob
	outbound                chan outboundPacket
}

func New(c config.Config) (*Server, error) {
	if err := c.Validate(); err != nil {
		return nil, err
	}
	ctx, cancel := context.WithCancel(context.Background())
	s := &Server{Config: c, bindings: map[string]Registration{}, nonces: sip.NewNonces(), nc: map[string]uint64{}, cache: map[string]cached{}, connections: map[net.Conn]bool{}, changes: make(chan struct{}, 1), pendingSMS: map[string]bool{}, Media: media.Unavailable{}, ctx: ctx, cancel: cancel, finished: map[string]cached{}, ended: map[string]endedDialog{}, outbound: make(chan outboundPacket, 256)}
	go func() {
		for {
			select {
			case <-ctx.Done():
				return
			case p := <-s.outbound:
				s.emit(p.data, p.endpoint, p.transport)
			}
		}
	}()
	s.smsJobs = make(chan smsJob, 16)
	s.workers.Add(1)
	go s.smsWorker()
	return s, nil
}
func (s *Server) Changes() <-chan struct{} { return s.changes }
func (s *Server) Registrations() []Registration {
	s.mu.Lock()
	defer s.mu.Unlock()
	result := []Registration{}
	for user, r := range s.bindings {
		if time.Now().After(r.Expires) {
			delete(s.bindings, user)
		} else {
			result = append(result, r)
		}
	}
	return result
}
func (s *Server) account(name string) (config.Account, bool) {
	if !s.Config.Enabled {
		return config.Account{}, false
	}
	for _, a := range s.Config.Accounts {
		if a.Username == name && a.Enabled {
			return a, true
		}
	}
	return config.Account{}, false
}
func (s *Server) reply(m *sip.Message, status int, reason, endpoint string) *sip.Message {
	r := m.Response(status, reason)
	host, port, _ := net.SplitHostPort(endpoint)
	via := r.Get("Via")
	if via != "" {
		parts := strings.Split(via, ";")
		received := false
		for i := 1; i < len(parts); i++ {
			name := strings.ToLower(strings.TrimSpace(strings.SplitN(parts[i], "=", 2)[0]))
			if name == "rport" {
				parts[i] = "rport=" + port
			}
			if name == "received" {
				parts[i] = "received=" + host
				received = true
			}
		}
		if !received {
			parts = append(parts, "received="+host)
		}
		r.Set("Via", strings.Join(parts, ";"))
	}
	if status > 100 && sip.Tag(r.Get("To")) == "" {
		sum := sha256.Sum256([]byte(m.Get("Call-ID")))
		r.Set("To", r.Get("To")+";tag="+hex.EncodeToString(sum[:6]))
	}
	r.Add("Server", "E5-SIP-Gateway/0.1")
	return r
}

func (s *Server) Handle(raw []byte, endpoint, transport string) []byte {
	if len(raw) > 65536 {
		return nil
	}
	if strings.TrimSpace(string(raw)) == "" {
		return []byte("\r\n")
	}
	m, err := sip.ParseMessage(raw)
	if err != nil {
		return nil
	}
	if m.IsResponse {
		s.handleResponse(m, endpoint, transport)
		return nil
	}
	if m.Get("Via") == "" || m.Get("From") == "" || m.Get("To") == "" || m.Get("Call-ID") == "" || m.CSeqNumber() < 1 || m.CSeqMethod() != m.Method {
		return nil
	}
	if len(m.GetAll("Content-Length")) > 1 {
		return s.reply(m, 400, "Bad Request", endpoint).Bytes()
	}
	if n := m.Get("Content-Length"); n != "" {
		length, err := strconv.Atoi(n)
		if err != nil || length < 0 || length != len(m.Body) {
			return s.reply(m, 400, "Bad Request", endpoint).Bytes()
		}
	}
	sum := sha256.Sum256(raw)
	key := transport + "|" + endpoint + "|" + hex.EncodeToString(sum[:])
	s.mu.Lock()
	defer s.mu.Unlock()
	if s.closed {
		return nil
	}
	now := time.Now()
	for id, d := range s.ended {
		if now.After(d.until) {
			delete(s.ended, id)
		}
	}
	for id, c := range s.finished {
		if now.After(c.until) {
			delete(s.finished, id)
		}
	}
	for key := range s.nc {
		if !s.nonces.Valid(strings.SplitN(key, "|", 2)[0]) {
			delete(s.nc, key)
		}
	}
	for k, c := range s.cache {
		if now.After(c.until) {
			delete(s.cache, k)
		}
	}
	if reply, handled := s.extensionRequestLocked(m, endpoint, transport); handled {
		return reply
	}
	if c, ok := s.cache[key]; ok {
		return append([]byte{}, c.response...)
	}
	if m.Method == "ACK" {
		s.ackLocked(m, endpoint, transport)
		return nil
	}
	var r *sip.Message
	switch m.Method {
	case "REGISTER":
		user := sip.URIUser(m.Get("To"))
		a, known := s.account(user)
		if !known {
			r = s.reply(m, 403, "Forbidden", endpoint)
			break
		}
		fields := sip.DigestFields(m.Get("Authorization"))
		valid := strings.HasPrefix(strings.ToLower(m.Get("Authorization")), "digest ") && fields["username"] == user && fields["realm"] == s.Config.Realm && fields["uri"] == m.RequestURI && (fields["qop"] == "" || fields["qop"] == "auth") && sip.CheckDigest(m.Get("Authorization"), m.Method, a.Password, s.nonces)
		var count uint64
		replayKey := fields["nonce"] + "|" + user + "|" + fields["cnonce"]
		if valid && fields["qop"] == "auth" {
			count, err = strconv.ParseUint(fields["nc"], 16, 32)
			valid = err == nil && len(fields["nc"]) == 8 && fields["cnonce"] != "" && count > s.nc[replayKey]
		}
		if valid && fields["qop"] == "" {
			valid = s.nc[replayKey] == 0
			count = 1
		}
		if !valid {
			r = s.reply(m, 401, "Unauthorized", endpoint)
			r.Add("WWW-Authenticate", sip.Challenge(s.Config.Realm, s.nonces.New()))
			break
		}
		ttl := 3600
		expires := m.Get("Expires")
		contact := m.Get("Contact")
		if i := strings.Index(strings.ToLower(contact), ";expires="); i >= 0 {
			expires = strings.Split(contact[i+9:], ";")[0]
		}
		if expires != "" {
			ttl, err = strconv.Atoi(strings.TrimSpace(expires))
			if err != nil || ttl < 0 {
				r = s.reply(m, 400, "Bad Request", endpoint)
				break
			}
		}
		if contact == "" || (contact == "*" && ttl != 0) {
			r = s.reply(m, 400, "Bad Request", endpoint)
			break
		}
		if ttl > 3600 {
			ttl = 3600
		}
		if ttl != 0 && ttl < 60 {
			r = s.reply(m, 423, "Interval Too Brief", endpoint)
			r.Add("Min-Expires", "60")
			break
		}
		s.nc[replayKey] = count
		if ttl == 0 {
			s.revokeExtensionsLocked(user)
			delete(s.bindings, user)
			s.rebindSMSLocked(user, "", "")
		} else {
			s.rebindSMSLocked(user, endpoint, transport)
			s.bindings[user] = Registration{Username: user, Endpoint: endpoint, Transport: transport, Expires: now.Add(time.Duration(ttl) * time.Second), SIM: a.SIM, Contact: addressURI(contact)}
		}
		s.flushSMSLocked()
		select {
		case s.changes <- struct{}{}:
		default:
		}
		r = s.reply(m, 200, "OK", endpoint)
		r.Add("Contact", contact)
		r.Add("Expires", strconv.Itoa(ttl))
		if ttl > 0 {
			// RFC 3608: route future client requests through this registrar's
			// gateway, independently of a caller/chat peer's address domain.
			r.Add("Service-Route", fmt.Sprintf("<sip:%s;transport=%s;lr>", s.sipAddress(), transport))
		}
	case "OPTIONS":
		r = s.reply(m, 200, "OK", endpoint)
		r.Add("Allow", "REGISTER, OPTIONS, INVITE, ACK, CANCEL, BYE, INFO, MESSAGE")
		r.Add("Accept", "application/sdp")
	case "MESSAGE":
		r = s.messageLocked(m, endpoint, transport, key)
	case "INVITE", "CANCEL", "BYE", "INFO":
		r = s.callRequestLocked(m, endpoint, transport, key)
	default:
		r = s.reply(m, 405, "Method Not Allowed", endpoint)
		r.Add("Allow", "REGISTER, OPTIONS, INVITE, ACK, CANCEL, BYE, INFO, MESSAGE")
	}
	response := r.Bytes()
	if len(s.cache) >= 512 {
		for k := range s.cache {
			delete(s.cache, k)
			break
		}
	}
	s.cache[key] = cached{response: response, until: now.Add(32 * time.Second)}
	return response
}

func (s *Server) Serve(ctx context.Context) error {
	addr, err := net.ResolveUDPAddr("udp4", s.Config.Listen)
	if err != nil {
		return err
	}
	udp, err := net.ListenUDP("udp4", addr)
	if err != nil {
		return err
	}
	tcp, err := net.Listen("tcp4", s.Config.Listen)
	if err != nil {
		udp.Close()
		return err
	}
	s.mu.Lock()
	s.udp = udp
	s.tcp = tcp
	s.mu.Unlock()
	defer s.Close()
	go func() { <-ctx.Done(); s.Close() }()
	go s.serveTCP(tcp)
	buffer := make([]byte, 65537)
	for {
		n, from, err := udp.ReadFromUDP(buffer)
		if err != nil {
			if ctx.Err() != nil {
				return nil
			}
			return err
		}
		if reply := s.Handle(buffer[:n], from.String(), "udp"); reply != nil {
			udp.WriteToUDP(reply, from)
		}
	}
}
func (s *Server) Close() {
	s.mu.Lock()
	defer s.mu.Unlock()
	if s.closed {
		return
	}
	s.closed = true
	s.cancel()
	for _, d := range s.extensions {
		s.removeExtensionLocked(d)
	}
	if s.call != nil {
		s.endLocked(s.call, true)
	}
	if s.udp != nil {
		s.udp.Close()
	}
	if s.tcp != nil {
		s.tcp.Close()
	}
	for c := range s.connections {
		c.Close()
	}
}

func (s *Server) Settings() config.Config {
	s.mu.Lock()
	defer s.mu.Unlock()
	return s.Config.Redacted()
}
func (s *Server) Wait(ctx context.Context) error {
	done := make(chan struct{})
	go func() { s.workers.Wait(); close(done) }()
	select {
	case <-done:
		return nil
	case <-ctx.Done():
		return ctx.Err()
	}
}
func (s *Server) serveTCP(listener net.Listener) {
	for {
		c, err := listener.Accept()
		if err != nil {
			return
		}
		s.mu.Lock()
		if s.closed || len(s.connections) >= 32 {
			s.mu.Unlock()
			c.Close()
			continue
		}
		s.connections[c] = true
		s.mu.Unlock()
		go s.tcpClient(c)
	}
}
func (s *Server) tcpClient(c net.Conn) {
	writer := &sync.Mutex{}
	s.tcpWrites.Store(c, writer)
	defer s.tcpWrites.Delete(c)
	defer func() {
		c.Close()
		s.mu.Lock()
		defer s.mu.Unlock()
		delete(s.connections, c)
		for user, binding := range s.bindings {
			if binding.Transport == "tcp" && binding.Endpoint == c.RemoteAddr().String() {
				s.revokeExtensionsLocked(user)
			}
		}
	}()
	reader := bufio.NewReaderSize(c, 65536)
	for {
		c.SetReadDeadline(time.Now().Add(90 * time.Second))
		raw, err := ReadFrame(reader)
		if err != nil {
			return
		}
		reply := s.Handle(raw, c.RemoteAddr().String(), "tcp")
		if len(reply) > 0 {
			writer.Lock()
			c.SetWriteDeadline(time.Now().Add(5 * time.Second))
			for len(reply) > 0 {
				n, err := c.Write(reply)
				if err != nil || n == 0 {
					writer.Unlock()
					return
				}
				reply = reply[n:]
			}
			writer.Unlock()
		}
	}
}
func ReadFrame(reader *bufio.Reader) ([]byte, error) {
	var head []byte
	for {
		line, err := reader.ReadSlice('\n')
		if err != nil {
			return nil, err
		}
		head = append(head, line...)
		if len(head) > 32768 {
			return nil, errors.New("sip_header_too_large")
		}
		if len(head) == 2 && string(head) == "\r\n" {
			return head, nil
		}
		if string(line) == "\r\n" || string(line) == "\n" {
			break
		}
	}
	m, err := sip.ParseMessage(head)
	if err != nil {
		return nil, err
	}
	lengths := m.GetAll("Content-Length")
	if len(lengths) != 1 {
		return nil, errors.New("invalid_content_length")
	}
	length, err := strconv.Atoi(lengths[0])
	if err != nil || length < 0 || length > 32768 {
		return nil, errors.New("invalid_content_length")
	}
	body := make([]byte, length)
	if _, err := io.ReadFull(reader, body); err != nil {
		return nil, err
	}
	return append(head, body...), nil
}
