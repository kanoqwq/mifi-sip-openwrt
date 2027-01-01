package gateway

import (
	"context"
	"errors"
	"fmt"
	"log"
	"net"
	"net/url"
	"strconv"
	"strings"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/config"
	"github.com/kanoqwq/e5-sip-gateway/internal/e5"
	"github.com/kanoqwq/e5-sip-gateway/internal/media"
	"github.com/kanoqwq/e5-sip-gateway/internal/sip"
)

type CallBackend interface {
	Snapshot() (e5.Snapshot, error)
	Dial(context.Context, string, int) (string, error)
	Action(context.Context, string, string) error
	DTMF(context.Context, string, string) error
}

type dialog struct {
	wideband                                            bool
	local                                               LocalPeer
	cleaned                                             chan struct{}
	id, cellID, endpoint, transport, username           string
	sim                                                 int
	incoming, active, starting, answered, acked, closed bool
	rejected                                            bool
	seenCell                                            bool
	cellActive, earlyMedia, mediaStarted                bool
	event                                               int
	request                                             *sip.Message
	invite                                              *sip.Message
	final                                               []byte
	cacheKey                                            string
	localTag, remoteTag, target                         string
	routes                                              []string
	remoteSeq, localSeq                                 int
	stream                                              media.Stream
	ctx                                                 context.Context
	cancel                                              context.CancelFunc
}

func (s *Server) mediaIP() string {
	if s.Config.AdvertiseIP != "" {
		return s.Config.AdvertiseIP
	}
	host, _, _ := net.SplitHostPort(s.Config.Listen)
	return host
}
func (s *Server) sipAddress() string {
	_, port, _ := net.SplitHostPort(s.Config.Listen)
	return net.JoinHostPort(s.mediaIP(), port)
}
func (s *Server) contact() string { return "<sip:gateway@" + s.sipAddress() + ">" }
func (s *Server) signalLocked() {
	if s.Phonebook != nil {
		for _, d := range s.extensions {
			state := "ringing"
			if d.established {
				state = "active"
			}
			if d.closed {
				state = "terminated"
			}
			s.historyResult(s.Phonebook.Internal(d.routeID, d.caller.Username, d.callee.Username, state))
		}
	}
	s.publishLocalLocked()
	select {
	case s.changes <- struct{}{}:
	default:
	}
}

// A storage fault must not stop or reset a live modem/audio session. Report only
// state changes, without caller numbers; the management page also sees failures.
func (s *Server) historyResult(err error) {
	reason := ""
	if err != nil {
		reason = "call_history_write_failed"
	}
	if reason != s.historyError && reason != "" {
		log.Print(reason)
	}
	s.historyError = reason
}
func (s *Server) notifyLocked(data []byte, d *dialog) {
	if d.local != nil {
		return
	}
	select {
	case s.outbound <- outboundPacket{data: data, endpoint: d.endpoint, transport: d.transport}:
	default:
	}
}
func (s *Server) requestAccount(m *sip.Message, endpoint, transport string) (config.Account, bool) {
	user := sip.URIUser(m.Get("From"))
	r, ok := s.bindings[user]
	if !ok || r.Endpoint != endpoint || r.Transport != transport || time.Now().After(r.Expires) {
		return config.Account{}, false
	}
	return s.account(user)
}
func (s *Server) authenticateRequestLocked(m *sip.Message, a config.Account, endpoint string) *sip.Message {
	fields := sip.DigestFields(m.Get("Authorization"))
	key := fields["nonce"] + "|" + a.Username + "|" + fields["cnonce"]
	valid := fields["username"] == a.Username && fields["realm"] == s.Config.Realm && fields["uri"] == m.RequestURI && (fields["qop"] == "auth" || fields["qop"] == "") && sip.CheckDigest(m.Get("Authorization"), m.Method, a.Password, s.nonces)
	if valid && fields["qop"] == "auth" {
		count, err := strconv.ParseUint(fields["nc"], 16, 32)
		valid = err == nil && len(fields["nc"]) == 8 && fields["cnonce"] != "" && count > s.nc[key]
		if valid {
			s.nc[key] = count
		}
	}
	if valid && fields["qop"] == "" {
		valid = s.nc[key] == 0
		if valid {
			s.nc[key] = 1
		}
	}
	if valid {
		return nil
	}
	r := s.reply(m, 401, "Unauthorized", endpoint)
	r.Add("WWW-Authenticate", sip.Challenge(s.Config.Realm, s.nonces.New()))
	return r
}
func (s *Server) callRequestLocked(m *sip.Message, endpoint, transport, key string) *sip.Message {
	if m.Method == "INVITE" && sip.Tag(m.Get("To")) == "" {
		return s.inviteLocked(m, endpoint, transport, key)
	}
	d := s.call
	if d == nil || d.id != m.Get("Call-ID") || d.endpoint != endpoint || d.transport != transport {
		return s.reply(m, 481, "Call/Transaction Does Not Exist", endpoint)
	}
	if sip.Tag(m.Get("From")) != d.remoteTag {
		return s.reply(m, 481, "Dialog mismatch", endpoint)
	}
	if m.Method != "CANCEL" && sip.Tag(m.Get("To")) != d.localTag {
		return s.reply(m, 481, "Dialog mismatch", endpoint)
	}
	switch m.Method {
	case "CANCEL":
		if d.incoming || d.answered || m.CSeqNumber() != d.request.CSeqNumber() {
			return s.reply(m, 481, "Transaction Does Not Exist", endpoint)
		}
		// CANCEL must match the original INVITE branch, not merely its Call-ID.
		if m.Get("Via") != d.request.Get("Via") {
			return s.reply(m, 481, "Transaction Does Not Exist", endpoint)
		}
		s.finalLocked(d, 487, "Request Terminated", false)
		s.endLocked(d, true)
	case "BYE":
		if !d.answered {
			return s.reply(m, 481, "Dialog not established", endpoint)
		}
		if m.CSeqNumber() <= d.remoteSeq {
			return s.reply(m, 500, "CSeq out of order", endpoint)
		}
		d.remoteSeq = m.CSeqNumber()
		s.endLocked(d, true)
	case "INFO":
		if !d.active || d.cellID == "" {
			return s.reply(m, 481, "Call not active", endpoint)
		}
		if m.CSeqNumber() <= d.remoteSeq {
			return s.reply(m, 500, "CSeq out of order", endpoint)
		}
		if strings.ToLower(strings.TrimSpace(m.Get("Content-Type"))) != "application/dtmf-relay" {
			return s.reply(m, 415, "Unsupported Media Type", endpoint)
		}
		tone := ""
		for _, line := range strings.Split(string(m.Body), "\n") {
			parts := strings.SplitN(strings.TrimSpace(line), "=", 2)
			if len(parts) == 2 && strings.EqualFold(parts[0], "Signal") {
				tone = strings.TrimSpace(parts[1])
			}
		}
		if len(tone) != 1 || !strings.Contains("0123456789*#", tone) {
			return s.reply(m, 400, "Invalid DTMF", endpoint)
		}
		d.remoteSeq = m.CSeqNumber()
		go s.sendDTMF(d, tone)
	case "INVITE":
		return s.reply(m, 488, "Renegotiation not supported", endpoint)
	default:
		return s.reply(m, 405, "Method Not Allowed", endpoint)
	}
	return s.reply(m, 200, "OK", endpoint)
}
func (s *Server) inviteLocked(m *sip.Message, endpoint, transport, key string) *sip.Message {
	account, ok := s.requestAccount(m, endpoint, transport)
	if !ok {
		return s.reply(m, 403, "Forbidden", endpoint)
	}
	if r := s.authenticateRequestLocked(m, account, endpoint); r != nil {
		return r
	}
	if old, ok := s.finished[m.Get("Call-ID")]; ok && time.Now().Before(old.until) {
		reply, _ := sip.ParseMessage(old.response)
		return reply
	}
	if s.call != nil {
		if s.call.id == m.Get("Call-ID") && s.call.request != nil && s.call.request.CSeqNumber() == m.CSeqNumber() {
			if len(s.call.final) > 0 {
				r, _ := sip.ParseMessage(s.call.final)
				return r
			}
			return s.reply(m, 100, "Trying", endpoint)
		}
		return s.reply(m, 486, "Busy Here", endpoint)
	}
	if s.extensionBusy(account.Username) {
		return s.reply(m, 486, "Busy Here", endpoint)
	}
	if s.Calls == nil || s.Media == nil || s.Media.Ready() != nil {
		return s.reply(m, 503, "Call audio not ready", endpoint)
	}
	number, err := url.PathUnescape(sip.URIUser(m.RequestURI))
	if err != nil || !smsNumber.MatchString(number) {
		return s.reply(m, 484, "Invalid Number", endpoint)
	}
	if !strings.EqualFold(strings.Split(m.Get("Content-Type"), ";")[0], "application/sdp") {
		return s.reply(m, 415, "SDP required", endpoint)
	}
	host, _, _ := net.SplitHostPort(endpoint)
	peer := net.ParseIP(host)
	offer, err := media.ParseSDP(m.Body, peer, s.Config.PreferWideband)
	if err != nil {
		return s.reply(m, 488, "PCMU audio required", endpoint)
	}
	ctx, cancel := context.WithCancel(s.ctx)
	d := &dialog{id: m.Get("Call-ID"), endpoint: endpoint, transport: transport, username: account.Username, sim: account.SIM, request: m, cacheKey: key, remoteTag: sip.Tag(m.Get("From")), remoteSeq: m.CSeqNumber(), ctx: ctx, cancel: cancel, event: offer.TelephoneEvent, wideband: offer.G722Payload != 0}
	d.localTag = sip.Tag(s.reply(m, 180, "Ringing", endpoint).Get("To"))
	d.target = addressURI(m.Get("Contact"))
	if d.target == "" {
		d.target = addressURI(m.Get("From"))
	}
	s.call = d
	s.signalLocked()
	s.workers.Add(1)
	go func() {
		defer s.workers.Done()
		stream, err := s.Media.Reserve(ctx, account.SIM, peer)
		s.mu.Lock()
		if d.closed {
			s.mu.Unlock()
			if stream != nil {
				stream.Close()
			}
			return
		}
		if err != nil {
			s.finalLocked(d, 503, "Media unavailable", false)
			s.endLocked(d, false)
			s.mu.Unlock()
			return
		}
		d.stream = stream
		stream.SetPeer(offer)
		s.mu.Unlock()
		id, e := s.Calls.Dial(ctx, number, account.SIM)
		s.mu.Lock()
		d.cellID = id
		if d.closed {
			s.mu.Unlock()
			if id != "" {
				s.hangup(id)
			}
			return
		}
		if e != nil {
			s.finalLocked(d, 503, "Cellular call failed", false)
			s.endLocked(d, id != "")
			s.mu.Unlock()
			return
		}
		s.notifyLocked(s.reply(m, 180, "Ringing", endpoint).Bytes(), d)
		s.mu.Unlock()
		s.reconcile()
	}()
	s.expireDialog(d, 90*time.Second)
	return s.reply(m, 100, "Trying", endpoint)
}
func (s *Server) hangup(id string) {
	ctx, cancel := context.WithTimeout(context.Background(), 18*time.Second)
	defer cancel()
	if s.Calls != nil {
		_ = s.Calls.Action(ctx, id, "hangup")
	}
}
func (s *Server) endLocked(d *dialog, hangup bool) {
	if d.closed {
		return
	}
	d.closed = true
	if d.cleaned == nil {
		d.cleaned = make(chan struct{})
	}
	if d.local == nil {
		s.ended[d.id] = endedDialog{call: d, until: time.Now().Add(32 * time.Second)}
	}
	if d.request != nil && len(d.final) > 0 {
		s.finished[d.id] = cached{response: d.final, until: time.Now().Add(3 * time.Minute)}
	}
	d.cancel()
	if s.call == d {
		s.call = nil
	}
	s.workers.Add(1)
	id := d.cellID
	stream := d.stream
	go func() {
		defer s.workers.Done()
		defer close(d.cleaned)
		if stream != nil {
			stream.Close()
		}
		if d.local != nil {
			d.local.Close()
		}
		if d.rejected && id != "" {
			if backend, ok := s.Calls.(interface {
				RejectIncoming(context.Context, string, int) error
			}); ok {
				ctx, cancel := context.WithTimeout(context.Background(), 18*time.Second)
				defer cancel()
				if err := backend.RejectIncoming(ctx, id, d.sim); err != nil {
					log.Print("incoming_reject_failed")
				}
			} else {
				s.hangup(id)
			}
		} else if hangup && id != "" {
			s.hangup(id)
		} else if id != "" {
			if owner, ok := s.Calls.(interface{ Release(string) error }); ok {
				_ = owner.Release(id)
			}
		}
	}()
	s.signalLocked()
}
func (s *Server) finalLocked(d *dialog, status int, reason string, sdp bool) {
	if d.request == nil {
		return
	}
	r := s.reply(d.request, status, reason, d.endpoint)
	if sdp {
		r.Add("Contact", s.contact())
		r.Add("Content-Type", "application/sdp")
		r.Body = media.AudioSDP(s.mediaIP(), d.stream.Port(), d.event, d.wideband, !d.wideband)
	}
	d.final = r.Bytes()
	s.cache[d.cacheKey] = cached{response: d.final, until: time.Now().Add(32 * time.Second)}
	if status >= 300 {
		s.finished[d.id] = cached{response: d.final, until: time.Now().Add(3 * time.Minute)}
		go s.repeatFinal(d)
	}
	s.notifyLocked(d.final, d)
	if status == 200 {
		d.answered = true
		go s.repeatAnswer(d)
	}
}
func (s *Server) repeatFinal(d *dialog) {
	timer := time.NewTimer(500 * time.Millisecond)
	defer timer.Stop()
	delay := 500 * time.Millisecond
	deadline := time.Now().Add(32 * time.Second)
	for {
		select {
		case <-s.ctx.Done():
			return
		case <-timer.C:
		}
		s.mu.Lock()
		if d.acked || time.Now().After(deadline) {
			s.mu.Unlock()
			return
		}
		if d.transport == "udp" {
			s.notifyLocked(d.final, d)
		}
		s.mu.Unlock()
		if delay < 4*time.Second {
			delay *= 2
		}
		timer.Reset(delay)
	}
}
func (s *Server) repeatAnswer(d *dialog) {
	delay := 500 * time.Millisecond
	timer := time.NewTimer(delay)
	defer timer.Stop()
	deadline := time.Now().Add(32 * time.Second)
	for {
		select {
		case <-d.ctx.Done():
			return
		case <-timer.C:
		}
		s.mu.Lock()
		if d.closed || d.acked {
			s.mu.Unlock()
			return
		}
		if time.Now().After(deadline) {
			s.endLocked(d, true)
			s.mu.Unlock()
			return
		}
		if d.transport == "udp" {
			s.notifyLocked(d.final, d)
		}
		s.mu.Unlock()
		if delay < 4*time.Second {
			delay *= 2
		}
		timer.Reset(delay)
	}
}
func (s *Server) ackLocked(m *sip.Message, endpoint, transport string) {
	d := s.call
	if d == nil || d.id != m.Get("Call-ID") {
		if old, ok := s.ended[m.Get("Call-ID")]; ok && time.Now().Before(old.until) {
			d = old.call
		}
	}
	if d != nil && !d.incoming && d.id == m.Get("Call-ID") && d.endpoint == endpoint && d.transport == transport && m.CSeqNumber() == d.request.CSeqNumber() && sip.Tag(m.Get("From")) == d.remoteTag && sip.Tag(m.Get("To")) == d.localTag {
		d.acked = true
	}
}
func (s *Server) expireDialog(d *dialog, timeout time.Duration) {
	go func() {
		timer := time.NewTimer(timeout)
		defer timer.Stop()
		select {
		case <-d.ctx.Done():
			return
		case <-timer.C:
		}
		s.mu.Lock()
		defer s.mu.Unlock()
		if !d.closed && !d.active {
			if d.incoming {
				s.notifyLocked(s.dialogRequest(d, "CANCEL").Bytes(), d)
			} else {
				s.finalLocked(d, 480, "Temporarily Unavailable", false)
			}
			s.endLocked(d, true)
		}
	}()
}
func (s *Server) dialogRequest(d *dialog, method string) *sip.Message {
	d.localSeq++
	seq := d.localSeq
	branch := randomID()
	if (method == "ACK" || method == "CANCEL") && d.invite != nil {
		seq = d.invite.CSeqNumber()
		if method == "CANCEL" {
			branch = ""
		}
	}
	m := &sip.Message{Method: method, RequestURI: d.target}
	if branch == "" && d.invite != nil {
		m.Add("Via", d.invite.Get("Via"))
	} else {
		m.Add("Via", s.via(d.transport, branch))
	}
	m.Add("Max-Forwards", "70")
	m.Add("Call-ID", d.id)
	m.Add("CSeq", fmt.Sprintf("%d %s", seq, method))
	if d.incoming && d.invite != nil {
		m.Add("From", d.invite.Get("From"))
		to := d.invite.Get("To")
		if d.remoteTag != "" {
			to += ";tag=" + d.remoteTag
		}
		m.Add("To", to)
	} else if d.request != nil {
		m.Add("From", d.request.Get("To")+";tag="+d.localTag)
		m.Add("To", d.request.Get("From"))
	}
	for _, route := range d.routes {
		m.Add("Route", route)
	}
	return m
}
func (s *Server) sendDTMF(d *dialog, tone string) {
	s.mu.Lock()
	active := s.call == d && d.active && !d.closed
	id := d.cellID
	s.mu.Unlock()
	if active {
		ctx, cancel := context.WithTimeout(d.ctx, 6*time.Second)
		defer cancel()
		_ = s.Calls.DTMF(ctx, id, tone)
	}
}
func (s *Server) startMedia(d *dialog, accept bool) {
	if accept {
		if err := s.Calls.Action(d.ctx, d.cellID, "accept"); err != nil {
			s.mediaFailed(d)
			return
		}
		// Accept acknowledges the MM operation before the native DSP owner has
		// necessarily opened its hostless voice path. Wait for its next snapshot.
		s.mu.Lock()
		d.starting = false
		closed := d.closed
		s.mu.Unlock()
		if !closed {
			s.reconcile()
		}
		return
	}
	if err := d.stream.Start(d.ctx); err != nil {
		s.mediaFailed(d)
		return
	}
	if d.local != nil {
		pcm, ok := d.stream.(media.PCMStream)
		if !ok || d.local.Attach(d.ctx, pcm) != nil {
			s.mediaFailed(d)
			return
		}
	}
	s.mu.Lock()
	if d.closed {
		s.mu.Unlock()
		return
	}
	d.mediaStarted = true
	d.active = d.incoming || d.cellActive
	_, deferredEarly := d.stream.(interface{ SetEarlyMediaCallback(func()) })
	if !d.active && !deferredEarly {
		d.earlyMedia = true
		s.finalLocked(d, 183, "Session Progress", true)
	} else if d.active && !d.incoming {
		d.earlyMedia = false
		s.finalLocked(d, 200, "OK", true)
	}
	s.signalLocked()
	s.mu.Unlock()
	if events, ok := d.stream.(interface{ Digits() <-chan rune }); ok {
		go func() {
			for {
				select {
				case <-d.ctx.Done():
					return
				case tone, ok := <-events.Digits():
					if !ok {
						return
					}
					s.sendDTMF(d, string(tone))
				}
			}
		}()
	}
	if errors, ok := d.stream.(interface{ Errors() <-chan error }); ok {
		go func() {
			select {
			case <-d.ctx.Done():
			case <-errors.Errors():
				s.mediaFailed(d)
			}
		}()
	}
}
func (s *Server) mediaFailed(d *dialog) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if d.closed {
		return
	}
	if d.local != nil {
		s.localError = "media_start_failed"
	}
	if d.answered {
		s.notifyLocked(s.dialogRequest(d, "BYE").Bytes(), d)
	} else {
		s.finalLocked(d, 503, "Media start failed", false)
	}
	s.endLocked(d, true)
}
func (s *Server) reconcile() {
	snapshot, err := s.Calls.Snapshot()
	if err == nil {
		s.ObserveCalls(snapshot)
	}
}

// ObserveCalls consumes the existing voice owner's snapshot. It never probes AT.
func (s *Server) ObserveCalls(snapshot e5.Snapshot) {
	snapshot.Calls = append([]e5.Call{}, snapshot.Calls...)
	for i := range snapshot.Calls {
		if snapshot.Calls[i].Card != nil {
			slot := *snapshot.Calls[i].Card
			snapshot.Calls[i].Card = &slot
		}
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	s.lastSnapshot = snapshot
	defer s.publishLocalLocked()
	if s.closed || !snapshot.ObserverReady {
		return
	}
	for id, slot := range s.declinedIncoming {
		present := false
		for _, call := range snapshot.Calls {
			if call.ID == id && call.State != "terminated" && (call.Card == nil || *call.Card == slot) {
				present = true
				break
			}
		}
		if !present {
			delete(s.declinedIncoming, id)
		}
	}
	if s.Phonebook != nil {
		s.historyResult(s.Phonebook.Observe(snapshot))
	}
	d := s.call
	if d != nil && d.cellID != "" {
		for _, call := range snapshot.Calls {
			if call.ID != d.cellID {
				continue
			}
			d.seenCell = true
			switch call.State {
			case "active":
				d.cellActive = true
				if gate, ok := d.stream.(interface{ SetEarlyMedia(bool) }); ok {
					gate.SetEarlyMedia(false)
				}
				if d.incoming && !d.answered {
					// A handset answer owns the call even if its DSP is not ready.
					// Stop offering it to SIP without hanging up the cellular call.
					s.notifyLocked(s.dialogRequest(d, "CANCEL").Bytes(), d)
					s.endLocked(d, false)
				} else if (d.earlyMedia || d.mediaStarted) && !d.active {
					d.active, d.earlyMedia = true, false
					s.finalLocked(d, 200, "OK", true)
					s.signalLocked()
				} else if !d.starting && !d.active && (snapshot.AudioActive || snapshot.RequiresAudioStart) {
					d.starting = true
					s.startBridgeLocked(d, false)
				}
			case "dialing", "ringing-out":
				if !d.incoming && call.Card != nil && *call.Card == d.sim &&
					!d.starting && !d.active && (snapshot.AudioActive || snapshot.RequiresAudioStart) {
					d.starting = true
					s.startBridgeLocked(d, false)
				}
			case "terminated":
				if d.answered {
					s.notifyLocked(s.dialogRequest(d, "BYE").Bytes(), d)
				} else if d.incoming {
					s.notifyLocked(s.dialogRequest(d, "CANCEL").Bytes(), d)
				} else {
					s.finalLocked(d, 480, "Cellular call ended", false)
				}
				s.endLocked(d, false)
			}
			return
		}
		if d.seenCell && snapshot.ObserverReady {
			if d.answered {
				s.notifyLocked(s.dialogRequest(d, "BYE").Bytes(), d)
			} else if d.incoming && d.invite != nil {
				s.notifyLocked(s.dialogRequest(d, "CANCEL").Bytes(), d)
			} else {
				s.finalLocked(d, 480, "Cellular call ended", false)
			}
			s.endLocked(d, false)
		}
		return // An absent object is not proof during initial creation.
	}
	if d != nil || s.Calls == nil || s.Media == nil || !snapshot.ObserverReady || s.Media.Ready() != nil {
		return
	}
	for _, call := range snapshot.Calls {
		if call.Direction != "incoming" || (call.State != "ringing-in" && call.State != "waiting") || call.Card == nil {
			continue
		}
		if slot, declined := s.declinedIncoming[call.ID]; declined && slot == *call.Card {
			continue
		}
		for _, account := range s.Config.Accounts {
			r, ok := s.bindings[account.Username]
			if !ok || !account.Enabled || !account.Incoming || account.SIM != *call.Card || time.Now().After(r.Expires) || s.extensionBusy(account.Username) {
				continue
			}
			s.startIncomingLocked(account, r, call)
			return
		}
	}
}
func (s *Server) startIncomingLocked(account config.Account, registration Registration, call e5.Call) {
	ctx, cancel := context.WithCancel(s.ctx)
	incoming := &dialog{id: randomID() + "@e5", cellID: call.ID, endpoint: registration.Endpoint, transport: registration.Transport, username: account.Username, sim: account.SIM, incoming: true, localTag: randomID(), target: registration.Contact, ctx: ctx, cancel: cancel, localSeq: 1, seenCell: true, event: 101}
	if incoming.target == "" {
		incoming.target = fmt.Sprintf("sip:%s@%s", registration.Username, registration.Endpoint)
	}
	s.call = incoming
	s.signalLocked()
	s.workers.Add(1)
	go func() { defer s.workers.Done(); s.offerIncoming(incoming, call.Number) }()
	s.expireDialog(incoming, 60*time.Second)
}
func (s *Server) registeredIncomingLocked(registration Registration) {
	account, ok := s.account(registration.Username)
	if !ok || !account.Incoming || s.Calls == nil || s.Media == nil || !s.lastSnapshot.ObserverReady || s.Media.Ready() != nil {
		return
	}
	for _, call := range s.lastSnapshot.Calls {
		if call.Direction != "incoming" || (call.State != "ringing-in" && call.State != "waiting") || call.Card == nil || *call.Card != account.SIM {
			continue
		}
		if slot, declined := s.declinedIncoming[call.ID]; declined && slot == *call.Card {
			continue
		}
		incoming := s.call
		if incoming == nil {
			if s.extensionBusy(account.Username) {
				return
			}
			s.startIncomingLocked(account, registration, call)
			return
		}
		if incoming.local != nil || !incoming.incoming || incoming.closed || incoming.answered || incoming.starting || incoming.active || incoming.cellID != call.ID || incoming.username != registration.Username || incoming.sim != account.SIM {
			return
		}
		if incoming.endpoint == registration.Endpoint && incoming.transport == registration.Transport {
			return
		}
		if incoming.invite != nil {
			previous := &dialog{id: incoming.id, endpoint: incoming.endpoint, transport: incoming.transport, incoming: true, closed: true, invite: incoming.invite, localTag: incoming.localTag, remoteTag: incoming.remoteTag, target: incoming.target, localSeq: incoming.localSeq, routes: incoming.routes}
			s.ended[previous.id] = endedDialog{call: previous, until: time.Now().Add(32 * time.Second)}
			s.notifyLocked(s.dialogRequest(previous, "CANCEL").Bytes(), previous)
			incoming.id = randomID() + "@e5"
			incoming.localTag = randomID()
			incoming.remoteTag = ""
			incoming.routes = nil
			incoming.localSeq = 1
		}
		incoming.endpoint = registration.Endpoint
		incoming.transport = registration.Transport
		incoming.target = registration.Contact
		if incoming.target == "" {
			incoming.target = fmt.Sprintf("sip:%s@%s", registration.Username, registration.Endpoint)
		}
		if incoming.invite != nil {
			invitation := *incoming.invite
			invitation.Headers = append([]sip.Header{}, invitation.Headers...)
			invitation.RequestURI = incoming.target
			invitation.Set("Via", s.via(incoming.transport, randomID()))
			invitation.Set("From", strings.SplitN(invitation.Get("From"), ";tag=", 2)[0]+";tag="+incoming.localTag)
			invitation.Set("Call-ID", incoming.id)
			incoming.invite = &invitation
			s.notifyLocked(invitation.Bytes(), incoming)
			go s.repeatInvite(incoming, &invitation)
		}
		s.signalLocked()
		return
	}
}
func (s *Server) offerIncoming(d *dialog, number string) {
	s.mu.Lock()
	endpoint := d.endpoint
	s.mu.Unlock()
	host, _, _ := net.SplitHostPort(endpoint)
	stream, err := s.Media.Reserve(d.ctx, d.sim, net.ParseIP(host))
	s.mu.Lock()
	defer s.mu.Unlock()
	if d.closed {
		if stream != nil {
			stream.Close()
		}
		return
	}
	if err != nil {
		s.endLocked(d, false)
		return
	}
	d.stream = stream
	if !smsNumber.MatchString(number) {
		number = "anonymous"
	}
	d.wideband = s.Config.PreferWideband
	m := &sip.Message{Method: "INVITE", RequestURI: d.target, Body: media.AudioSDP(s.mediaIP(), stream.Port(), 101, d.wideband, true)}
	m.Add("Via", s.via(d.transport, randomID()))
	m.Add("Max-Forwards", "70")
	m.Add("From", fmt.Sprintf("<sip:%s@%s>;tag=%s", number, s.sipAddress(), d.localTag))
	m.Add("To", fmt.Sprintf("<sip:%s@%s>", d.username, s.sipAddress()))
	m.Add("Call-ID", d.id)
	m.Add("CSeq", "1 INVITE")
	m.Add("Contact", s.contact())
	m.Add("Content-Type", "application/sdp")
	d.invite = m
	s.notifyLocked(m.Bytes(), d)
	go s.repeatInvite(d, m)
}
func (s *Server) repeatInvite(d *dialog, invitation *sip.Message) {
	delay := 500 * time.Millisecond
	timer := time.NewTimer(delay)
	defer timer.Stop()
	for {
		select {
		case <-d.ctx.Done():
			return
		case <-timer.C:
		}
		s.mu.Lock()
		if d.closed || d.answered || d.remoteTag != "" || d.invite != invitation {
			s.mu.Unlock()
			return
		}
		if d.transport == "udp" {
			s.notifyLocked(d.invite.Bytes(), d)
		}
		s.mu.Unlock()
		if delay < 4*time.Second {
			delay *= 2
		}
		timer.Reset(delay)
	}
}
func (s *Server) handleResponse(m *sip.Message, endpoint, transport string) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if s.extensionResponseLocked(m, endpoint, transport) {
		return
	}
	if s.smsResponseLocked(m, endpoint, transport) {
		return
	}
	d := s.call
	if d == nil || d.id != m.Get("Call-ID") {
		if old, ok := s.ended[m.Get("Call-ID")]; ok && time.Now().Before(old.until) {
			d = old.call
		}
	}
	if d == nil || !d.incoming || d.invite == nil || d.id != m.Get("Call-ID") || d.endpoint != endpoint || d.transport != transport || m.CSeqMethod() != "INVITE" || m.CSeqNumber() != d.invite.CSeqNumber() || viaBranch(m.Get("Via")) != viaBranch(d.invite.Get("Via")) || sip.Tag(m.Get("From")) != d.localTag {
		return
	}
	if m.Status < 200 {
		if m.Status > 100 {
			d.remoteTag = sip.Tag(m.Get("To"))
		}
		return
	}
	if sip.Tag(m.Get("To")) == "" {
		return
	}
	d.remoteTag = sip.Tag(m.Get("To"))
	if d.closed {
		if m.Status < 300 {
			if contact := addressURI(m.Get("Contact")); contact != "" {
				d.target = contact
			}
			s.notifyLocked(s.dialogRequest(d, "ACK").Bytes(), d)
			s.notifyLocked(s.dialogRequest(d, "BYE").Bytes(), d)
		} else {
			ack := s.dialogRequest(d, "ACK")
			ack.Set("Via", d.invite.Get("Via"))
			s.notifyLocked(ack.Bytes(), d)
		}
		return
	}
	if m.Status >= 300 {
		ack := s.dialogRequest(d, "ACK")
		ack.Set("Via", d.invite.Get("Via"))
		s.notifyLocked(ack.Bytes(), d)
		if (m.Status == 486 || m.Status == 603) && !d.answered && d.cellID != "" {
			d.rejected = true
			if s.declinedIncoming == nil {
				s.declinedIncoming = make(map[string]int)
			}
			s.declinedIncoming[d.cellID] = d.sim
		}
		s.endLocked(d, true)
		return
	}
	if contact := addressURI(m.Get("Contact")); contact != "" {
		d.target = contact
	}
	d.routes = m.GetAll("Record-Route")
	for i, j := 0, len(d.routes)-1; i < j; i, j = i+1, j-1 {
		d.routes[i], d.routes[j] = d.routes[j], d.routes[i]
	}
	s.notifyLocked(s.dialogRequest(d, "ACK").Bytes(), d)
	if d.answered {
		return
	}
	d.answered = true
	host, _, _ := net.SplitHostPort(endpoint)
	offer, err := media.ParseSDP(m.Body, net.ParseIP(host), d.wideband)
	if err != nil {
		s.notifyLocked(s.dialogRequest(d, "BYE").Bytes(), d)
		s.endLocked(d, false)
		return
	}
	d.wideband = offer.G722Payload != 0
	d.stream.SetPeer(offer)
	d.starting = true
	s.startBridgeLocked(d, true)
}
func (s *Server) startBridgeLocked(d *dialog, accept bool) {
	early := !d.incoming && !d.cellActive
	if gate, ok := d.stream.(interface{ SetEarlyMedia(bool) }); ok {
		gate.SetEarlyMedia(early)
	}
	if early {
		if det, ok := d.stream.(interface{ SetEarlyMediaCallback(func()) }); ok {
			det.SetEarlyMediaCallback(func() { s.promoteEarlyMedia(d) })
		}
	}
	s.workers.Add(1)
	go func() { defer s.workers.Done(); s.startMedia(d, accept) }()
}

func (s *Server) promoteEarlyMedia(d *dialog) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if d.closed || s.call != d || d.incoming || d.active || d.earlyMedia {
		return
	}
	d.earlyMedia = true
	s.finalLocked(d, 183, "Session Progress", true)
	s.signalLocked()
	s.publishLocalLocked()
}

func (s *Server) ApplyConfig(c config.Config) error {
	if err := c.Validate(); err != nil {
		return err
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	restart := c.Listen != s.Config.Listen || c.Realm != s.Config.Realm || c.AdvertiseIP != s.Config.AdvertiseIP
	listen, realm, advertise := s.Config.Listen, s.Config.Realm, s.Config.AdvertiseIP
	for name := range s.bindings {
		old, _ := s.account(name)
		keep := false
		for _, a := range c.Accounts {
			if c.Enabled && a.Username == name && a.Enabled && a.Password == old.Password && a.SIM == old.SIM {
				keep = true
			}
		}
		if !keep {
			s.revokeExtensionsLocked(name)
			delete(s.bindings, name)
			s.rebindSMSLocked(name, "", "")
			if d := s.call; d != nil && d.username == name {
				if d.answered {
					s.notifyLocked(s.dialogRequest(d, "BYE").Bytes(), d)
				} else if !d.incoming {
					s.finalLocked(d, 403, "Account revoked", false)
				} else if d.invite != nil {
					s.notifyLocked(s.dialogRequest(d, "CANCEL").Bytes(), d)
				}
				s.endLocked(d, true)
			}
		}
	}
	s.Config = c
	if !c.Enabled && s.call != nil && s.call.local != nil {
		s.endLocked(s.call, true)
	}
	if restart {
		s.Config.Listen = listen
		s.Config.Realm = realm
		s.Config.AdvertiseIP = advertise
	}
	s.signalLocked()
	if restart {
		return errors.New("restart_required")
	}
	return nil
}
func (s *Server) CallStatus() map[string]any {
	s.mu.Lock()
	defer s.mu.Unlock()
	d := s.call
	if d == nil {
		return nil
	}
	status := map[string]any{"account": d.username, "sim": d.sim, "incoming": d.incoming, "active": d.active, "early_media": d.earlyMedia, "cell_id": d.cellID}
	if capture, ok := d.stream.(interface{ CaptureRate() int }); ok && capture.CaptureRate() != 0 {
		status["capture_rate"] = capture.CaptureRate()
	}
	if progress, ok := d.stream.(interface{ CaptureProgress() (uint64, uint64) }); ok {
		status["capture_frames"], status["capture_nonzero_frames"] = progress.CaptureProgress()
	}
	return status
}
func (s *Server) MediaStatus() (bool, string) {
	if s.Media == nil {
		return false, "media_profile_not_ready"
	}
	if err := s.Media.Ready(); err != nil {
		return false, err.Error()
	}
	return true, ""
}
