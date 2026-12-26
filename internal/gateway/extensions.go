package gateway

// A bounded, authenticated LAN SIP proxy. Only registered account endpoints
// are destinations; neither DNS nor a Contact/Route header chooses a socket.
// Media stays between the clients. No modem, DSP or AT operation is involved.
// Via/Record-Route handling follows RFC 3261 sections 16.6 and 16.7.
import (
	"fmt"
	"strconv"
	"strings"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/sip"
)

type extensionDialog struct {
	id, routeID, fromTag, toTag       string
	caller, callee                    Registration
	established, closed, acknowledged bool
	seq                               [2]int
	tx                                map[string]*extensionTransaction
	initial                           *extensionTransaction
	purge, ackTimer                   *time.Timer
}
type extensionTransaction struct {
	key, branch        string
	side               int
	request, forwarded *sip.Message
	response           []byte
	status             int
	initial            bool
	timer              *time.Timer
	retry              *time.Timer
	retryDelay         time.Duration
}

type InternalCall struct {
	Caller string `json:"caller"`
	Callee string `json:"callee"`
	Active bool   `json:"active"`
}

func (s *Server) InternalCalls() []InternalCall {
	s.mu.Lock()
	defer s.mu.Unlock()
	rows := []InternalCall{}
	for _, d := range s.extensions {
		if !d.closed {
			rows = append(rows, InternalCall{Caller: d.caller.Username, Callee: d.callee.Username, Active: d.established})
		}
	}
	return rows
}

func (s *Server) revokeExtensionsLocked(user string) {
	for _, d := range s.extensions {
		if d.closed || (d.caller.Username != user && d.callee.Username != user) {
			continue
		}
		if !d.established {
			if tx := d.initial; tx != nil {
				cancel := cloneSIP(tx.forwarded)
				cancel.Method = "CANCEL"
				cancel.Set("CSeq", fmt.Sprintf("%d CANCEL", tx.request.CSeqNumber()))
				cancel.Body = nil
				cancel.Remove("Content-Type")
				cancel.Remove("Record-Route")
				s.extensionSendLocked(cancel, d.callee)
				rejected := s.reply(tx.request, 403, "Account revoked", d.caller.Endpoint)
				tx.response = rejected.Bytes()
				tx.status = 403
				s.extensionSendLocked(rejected, d.caller)
			}
		} else {
			for side := 0; side < 2; side++ {
				source, peer := d.source(side), d.peer(side)
				from, to := d.fromTag, d.toTag
				if side == 1 {
					from, to = to, from
				}
				bye := &sip.Message{Method: "BYE", RequestURI: peer.Contact}
				if bye.RequestURI == "" {
					bye.RequestURI = fmt.Sprintf("sip:%s@%s", peer.Username, peer.Endpoint)
				}
				bye.Add("Via", s.via(peer.Transport, randomID()))
				bye.Add("Max-Forwards", "70")
				bye.Add("From", fmt.Sprintf("<sip:%s@%s>;tag=%s", source.Username, s.sipAddress(), from))
				bye.Add("To", fmt.Sprintf("<sip:%s@%s>;tag=%s", peer.Username, s.sipAddress(), to))
				bye.Add("Call-ID", d.id)
				bye.Add("CSeq", fmt.Sprintf("%d BYE", d.seq[side]+1))
				s.extensionSendLocked(bye, peer)
			}
		}
		s.closeExtensionLocked(d)
	}
}

func cloneSIP(m *sip.Message) *sip.Message {
	c := *m
	c.Headers = append([]sip.Header(nil), m.Headers...)
	c.Body = append([]byte(nil), m.Body...)
	return &c
}
func extensionKey(m *sip.Message, side int) string {
	return fmt.Sprintf("%d|%d|%s|%s", side, m.CSeqNumber(), m.Method, viaBranch(m.Get("Via")))
}
func (d *extensionDialog) peer(side int) Registration {
	if side == 0 {
		return d.callee
	}
	return d.caller
}
func (d *extensionDialog) source(side int) Registration {
	if side == 0 {
		return d.caller
	}
	return d.callee
}
func (s *Server) extensionSendLocked(m *sip.Message, to Registration) bool {
	select {
	case s.outbound <- outboundPacket{data: m.Bytes(), endpoint: to.Endpoint, transport: to.Transport}:
		return true
	default:
		return false
	}
}
func (s *Server) extensionRoute(d *extensionDialog, transport string) string {
	return fmt.Sprintf("<sip:%s;transport=%s;lr;e5-internal=%s>", s.sipAddress(), transport, d.routeID)
}
func (s *Server) removeExtensionLocked(d *extensionDialog) {
	if s.Phonebook != nil {
		s.historyResult(s.Phonebook.Internal(d.routeID, d.caller.Username, d.callee.Username, "terminated"))
	}
	if d.purge != nil {
		d.purge.Stop()
	}
	if d.ackTimer != nil {
		d.ackTimer.Stop()
	}
	for _, t := range d.tx {
		if t.timer != nil {
			t.timer.Stop()
		}
		if t.retry != nil {
			t.retry.Stop()
		}
	}
	delete(s.extensions, d.id)
	s.signalLocked()
}
func (s *Server) closeExtensionLocked(d *extensionDialog) {
	if d.closed {
		return
	}
	d.closed = true
	s.signalLocked()
	if d.ackTimer != nil {
		d.ackTimer.Stop()
	}
	for _, t := range d.tx {
		if t.timer != nil {
			t.timer.Stop()
		}
		if t.retry != nil {
			t.retry.Stop()
		}
	}
	d.purge = time.AfterFunc(32*time.Second, func() {
		s.mu.Lock()
		defer s.mu.Unlock()
		if s.extensions[d.id] == d {
			s.removeExtensionLocked(d)
		}
	})
}
func (s *Server) extensionBusy(user string) bool {
	if s.call != nil && !s.call.closed && s.call.username == user {
		return true
	}
	for _, d := range s.extensions {
		if !d.closed && (d.caller.Username == user || d.callee.Username == user) {
			return true
		}
	}
	return false
}

func (s *Server) extensionRequestLocked(m *sip.Message, endpoint, transport string) ([]byte, bool) {
	d := s.extensions[m.Get("Call-ID")]
	if d == nil {
		if m.Method != "INVITE" || sip.Tag(m.Get("To")) != "" {
			return nil, false
		}
		target := sip.URIUser(m.RequestURI)
		known := false
		// Disabled/offline numeric account names must not accidentally become a
		// cellular phone number. Account destinations are always resolved first.
		for _, a := range s.Config.Accounts {
			if a.Username == target {
				known = true
				break
			}
		}
		if !known {
			return nil, false
		}
		return s.inviteExtensionLocked(m, endpoint, transport, target), true
	}
	reject := func(status int, reason string) ([]byte, bool) {
		if m.Method == "ACK" {
			return nil, true
		}
		return s.reply(m, status, reason, endpoint).Bytes(), true
	}
	side := -1
	if endpoint == d.caller.Endpoint && transport == d.caller.Transport && sip.URIUser(m.Get("From")) == d.caller.Username {
		side = 0
	}
	if endpoint == d.callee.Endpoint && transport == d.callee.Transport && sip.URIUser(m.Get("From")) == d.callee.Username {
		side = 1
	}
	if side < 0 {
		return reject(481, "Dialog mismatch")
	}
	from, to := d.fromTag, d.toTag
	if side == 1 {
		from, to = to, from
	}
	if from == "" || sip.Tag(m.Get("From")) != from {
		return reject(481, "Dialog mismatch")
	}
	key := extensionKey(m, side)
	if tx := d.tx[key]; tx != nil {
		if tx.initial && m.Get("Authorization") != tx.request.Get("Authorization") {
			return reject(403, "Transaction authentication mismatch")
		}
		if m.Get("From") != tx.request.Get("From") || m.Get("To") != tx.request.Get("To") || m.RequestURI != tx.request.RequestURI || string(m.Body) != string(tx.request.Body) {
			return reject(400, "Transaction mismatch")
		}
		if tx.response != nil {
			return append([]byte(nil), tx.response...), true
		}
		if !s.extensionSendLocked(tx.forwarded, d.peer(side)) {
			return reject(503, "Service Unavailable")
		}
		if m.Method == "INVITE" {
			return s.reply(m, 100, "Trying", endpoint).Bytes(), true
		}
		return nil, true
	}
	var invite *extensionTransaction
	for _, tx := range d.tx {
		if tx.side == side && tx.request.Method == "INVITE" && tx.request.CSeqNumber() == m.CSeqNumber() {
			invite = tx
			break
		}
	}
	if m.Method == "CANCEL" {
		if d.closed || invite == nil || invite.status >= 200 || m.Get("Via") != invite.request.Get("Via") || m.Get("To") != invite.request.Get("To") {
			return reject(481, "Transaction Does Not Exist")
		}
		return s.relayExtensionLocked(d, m, side, invite.branch, false), true
	}
	if to == "" || sip.Tag(m.Get("To")) != to {
		return reject(481, "Dialog mismatch")
	}
	if m.Method == "ACK" {
		if invite == nil {
			return nil, true
		}
		if invite.status >= 300 {
			return nil, true
		} // Non-2xx downstream ACK belongs to the proxy transaction.
		if v := m.Get("Max-Forwards"); v != "" {
			n, e := strconv.Atoi(v)
			if e != nil || n <= 0 {
				return nil, true
			}
		}
		if invite.initial {
			d.acknowledged = true
			if d.ackTimer != nil {
				d.ackTimer.Stop()
			}
		}
		branch := randomID()
		out := s.extensionForward(d, m, side, branch, false)
		s.extensionSendLocked(out, d.peer(side))
		return nil, true
	}
	if (d.closed && m.Method != "BYE") || !d.established {
		return reject(481, "Dialog not established")
	}
	switch m.Method {
	case "BYE", "INFO", "INVITE":
	default:
		return reject(405, "Method Not Allowed")
	}
	if m.CSeqNumber() <= d.seq[side] {
		return reject(500, "CSeq out of order")
	}
	return s.relayExtensionLocked(d, m, side, randomID(), false), true
}

func (s *Server) inviteExtensionLocked(m *sip.Message, endpoint, transport, target string) []byte {
	account, ok := s.requestAccount(m, endpoint, transport)
	if !ok {
		return s.reply(m, 403, "Forbidden", endpoint).Bytes()
	}
	if challenge := s.authenticateRequestLocked(m, account, endpoint); challenge != nil {
		return challenge.Bytes()
	}
	if sip.Tag(m.Get("From")) == "" || sip.URIUser(m.Get("To")) != target || viaBranch(m.Get("Via")) == "" {
		return s.reply(m, 400, "Invalid dialog identity", endpoint).Bytes()
	}
	if target == account.Username || s.extensionBusy(account.Username) || s.extensionBusy(target) {
		return s.reply(m, 486, "Busy Here", endpoint).Bytes()
	}
	if _, enabled := s.account(target); !enabled {
		return s.reply(m, 480, "Temporarily Unavailable", endpoint).Bytes()
	}
	callee, ok := s.bindings[target]
	if !ok || time.Now().After(callee.Expires) {
		return s.reply(m, 480, "Temporarily Unavailable", endpoint).Bytes()
	}
	if s.call != nil && s.call.id == m.Get("Call-ID") {
		return s.reply(m, 482, "Call-ID collision", endpoint).Bytes()
	}
	if len(s.extensions) >= 32 {
		return s.reply(m, 503, "Service Unavailable", endpoint).Bytes()
	}
	if !strings.EqualFold(strings.TrimSpace(strings.Split(m.Get("Content-Type"), ";")[0]), "application/sdp") || len(m.Body) == 0 {
		return s.reply(m, 415, "SDP required", endpoint).Bytes()
	}
	d := &extensionDialog{id: m.Get("Call-ID"), routeID: randomID(), caller: s.bindings[account.Username], callee: callee, fromTag: sip.Tag(m.Get("From")), tx: map[string]*extensionTransaction{}}
	if s.extensions == nil {
		s.extensions = map[string]*extensionDialog{}
	}
	s.extensions[d.id] = d
	s.signalLocked()
	return s.relayExtensionLocked(d, m, 0, randomID(), true)
}

func (s *Server) extensionForward(d *extensionDialog, m *sip.Message, side int, branch string, initial bool) *sip.Message {
	out := cloneSIP(m)
	peer := d.peer(side)
	out.Remove("Authorization")
	out.Remove("Proxy-Authorization")
	out.Remove("Route")
	out.RequestURI = peer.Contact
	if out.RequestURI == "" {
		out.RequestURI = fmt.Sprintf("sip:%s@%s", peer.Username, peer.Endpoint)
	}
	out.Prepend("Via", s.via(peer.Transport, branch))
	if initial {
		out.Prepend("Record-Route", s.extensionRoute(d, peer.Transport))
	}
	hops := 70
	if n, e := strconv.Atoi(m.Get("Max-Forwards")); e == nil {
		hops = n
	}
	out.Set("Max-Forwards", strconv.Itoa(hops-1))
	return out
}
func (s *Server) relayExtensionLocked(d *extensionDialog, m *sip.Message, side int, branch string, initial bool) []byte {
	fail := func(code int, reason string) []byte {
		if initial {
			s.removeExtensionLocked(d)
		}
		return s.reply(m, code, reason, d.source(side).Endpoint).Bytes()
	}
	if value := m.Get("Max-Forwards"); value != "" {
		n, e := strconv.Atoi(value)
		if e != nil || n < 0 {
			return fail(400, "Invalid Max-Forwards")
		}
		if n == 0 {
			return fail(483, "Too Many Hops")
		}
	}
	if len(d.tx) >= 64 {
		return fail(503, "Too many pending transactions")
	}
	tx := &extensionTransaction{key: extensionKey(m, side), branch: branch, side: side, request: cloneSIP(m), initial: initial}
	tx.forwarded = s.extensionForward(d, m, side, branch, initial)
	if !s.extensionSendLocked(tx.forwarded, d.peer(side)) {
		return fail(503, "Service Unavailable")
	}
	d.tx[tx.key] = tx
	if initial {
		d.initial = tx
	}
	if m.Method != "CANCEL" {
		d.seq[side] = m.CSeqNumber()
	}
	tx.timer = time.AfterFunc(32*time.Second, func() { s.mu.Lock(); defer s.mu.Unlock(); s.expireExtensionTransactionLocked(d, tx) })
	if d.peer(side).Transport == "udp" {
		tx.retryDelay = 500 * time.Millisecond
		tx.retry = time.AfterFunc(tx.retryDelay, func() { s.mu.Lock(); defer s.mu.Unlock(); s.retryExtensionTransactionLocked(d, tx) })
	}
	if m.Method == "INVITE" {
		return s.reply(m, 100, "Trying", d.source(side).Endpoint).Bytes()
	}
	return nil
}

// SIP UDP transactions need retransmission even after our upstream 100 Trying
// stops the caller's INVITE retries. These are protocol timers, not state polls.
func (s *Server) retryExtensionTransactionLocked(d *extensionDialog, tx *extensionTransaction) {
	if s.closed || s.extensions[d.id] != d || tx.status >= 200 || (d.closed && tx.request.Method != "BYE") || (tx.request.Method == "INVITE" && tx.status >= 100) {
		return
	}
	s.extensionSendLocked(tx.forwarded, d.peer(tx.side))
	tx.retryDelay = min(tx.retryDelay*2, 4*time.Second)
	tx.retry = time.AfterFunc(tx.retryDelay, func() { s.mu.Lock(); defer s.mu.Unlock(); s.retryExtensionTransactionLocked(d, tx) })
}
func (s *Server) expireExtensionTransactionLocked(d *extensionDialog, tx *extensionTransaction) {
	if s.closed || s.extensions[d.id] != d {
		return
	}
	if tx.status >= 200 {
		if !tx.initial {
			delete(d.tx, tx.key)
		}
		return
	}
	response := s.reply(tx.request, 408, "Request Timeout", d.source(tx.side).Endpoint)
	if tx.retry != nil {
		tx.retry.Stop()
	}
	tx.response = response.Bytes()
	tx.status = 408
	s.extensionSendLocked(response, d.source(tx.side))
	if tx.initial {
		cancel := cloneSIP(tx.forwarded)
		cancel.Method = "CANCEL"
		cancel.Set("CSeq", fmt.Sprintf("%d CANCEL", tx.request.CSeqNumber()))
		cancel.Body = nil
		cancel.Remove("Content-Type")
		cancel.Remove("Record-Route")
		s.extensionSendLocked(cancel, d.peer(tx.side))
		s.closeExtensionLocked(d)
	} else if tx.request.Method == "BYE" {
		s.closeExtensionLocked(d)
	}
}
func (s *Server) extensionResponseLocked(m *sip.Message, endpoint, transport string) bool {
	d := s.extensions[m.Get("Call-ID")]
	if d == nil {
		return false
	}
	var tx *extensionTransaction
	for _, v := range d.tx {
		if viaBranch(m.Get("Via")) == viaBranch(v.forwarded.Get("Via")) && m.CSeqNumber() == v.request.CSeqNumber() && m.CSeqMethod() == v.request.Method {
			tx = v
			break
		}
	}
	if tx == nil {
		return true
	}
	peer := d.peer(tx.side)
	vias := m.GetAll("Via")
	if endpoint != peer.Endpoint || transport != peer.Transport || m.Get("From") != tx.request.Get("From") || len(vias) < 2 || vias[1] != tx.request.Get("Via") {
		return true
	}
	if m.Status < 100 || m.Status > 699 {
		return true
	}
	if tx.status >= 200 && (m.Status < 200 || (m.Status != tx.status && !(tx.status == 408 && m.Status < 300))) {
		return true
	}
	if m.Status > 100 && sip.Tag(m.Get("To")) == "" {
		return true
	}
	if !tx.initial && sip.Tag(tx.request.Get("To")) != "" && sip.Tag(m.Get("To")) != sip.Tag(tx.request.Get("To")) {
		return true
	}
	if tx.initial && m.Status > 100 {
		tag := sip.Tag(m.Get("To"))
		if d.toTag != "" && d.toTag != tag {
			return true
		}
		d.toTag = tag
	}
	out := cloneSIP(m)
	out.RemoveFirst("Via")
	out.Set("Via", s.reply(tx.request, m.Status, m.Reason, d.source(tx.side).Endpoint).Get("Via"))
	// Each side keeps the gateway transport on which it registered. Rewrite
	// only this proxy's Record-Route, never a peer-supplied route destination.
	for i, h := range out.Headers {
		if strings.EqualFold(h.Name, "Record-Route") && strings.Contains(h.Value, ";e5-internal="+d.routeID) {
			out.Headers[i].Value = s.extensionRoute(d, d.source(tx.side).Transport)
		}
	}
	tx.response = out.Bytes()
	tx.status = m.Status
	if tx.retry != nil && (m.Status >= 200 || tx.request.Method == "INVITE") {
		tx.retry.Stop()
	}
	if m.Status >= 200 {
		if tx.timer != nil {
			tx.timer.Stop()
		}
		if tx.request.Method == "INVITE" && m.Status >= 300 {
			ack := cloneSIP(tx.forwarded)
			ack.Method = "ACK"
			ack.Set("CSeq", fmt.Sprintf("%d ACK", tx.request.CSeqNumber()))
			ack.Set("To", m.Get("To"))
			ack.Body = nil
			ack.Remove("Content-Type")
			ack.Remove("Record-Route")
			s.extensionSendLocked(ack, peer)
		}
		if tx.initial {
			if m.Status < 300 {
				d.established = true
				s.signalLocked()
				if !d.acknowledged && d.ackTimer == nil {
					d.ackTimer = time.AfterFunc(32*time.Second, func() {
						s.mu.Lock()
						defer s.mu.Unlock()
						if s.extensions[d.id] == d && !d.acknowledged {
							s.removeExtensionLocked(d)
						}
					})
				}
			} else {
				s.closeExtensionLocked(d)
			}
		}
		if tx.request.Method == "BYE" && m.Status < 300 {
			s.closeExtensionLocked(d)
		}
		if !d.closed {
			tx.timer = time.AfterFunc(32*time.Second, func() {
				s.mu.Lock()
				defer s.mu.Unlock()
				if s.extensions[d.id] == d && !tx.initial {
					delete(d.tx, tx.key)
				}
			})
		}
	} else if tx.initial && m.Status > 100 {
		tx.timer.Reset(181 * time.Second)
	}
	s.extensionSendLocked(out, d.source(tx.side))
	return true
}
