package gateway

import (
	"bufio"
	"context"
	"errors"
	"io"
	"mime"
	"net/textproto"
	"net/url"
	"regexp"
	"strings"
	"time"
	"unicode/utf8"

	"github.com/kanoqwq/e5-sip-gateway/internal/delivery"
	"github.com/kanoqwq/e5-sip-gateway/internal/sip"
)

type SMSBackend interface {
	SendSMS(context.Context, string, string, int) error
}
type smsJob struct {
	Context      context.Context // API jobs have a deadline; expired queued jobs must not send later.
	Number, Text string
	SIM          int
	Result       chan error
}

func (s *Server) smsWorker() {
	defer s.workers.Done()
	for {
		select {
		case <-s.ctx.Done():
			return
		case job := <-s.smsJobs:
			parent := s.ctx
			if job.Context != nil {
				parent = job.Context
			}
			ctx, cancel := context.WithTimeout(parent, 180*time.Second)
			err := ctx.Err()
			if err == nil {
				err = s.SMS.SendSMS(ctx, job.Number, job.Text, job.SIM)
			}
			cancel()
			job.Result <- err
		}
	}
}

// SubmitSMS joins the same serialized worker and durable receipt store as SIP.
// The caller must provide a stable, private receipt ID for its accepted intent.
func (s *Server) SubmitSMS(ctx context.Context, receiptID, number, text string, slot int) (delivery.Record, error) {
	if !smsNumber.MatchString(number) || slot < 0 || slot > 1 || !utf8.ValidString(text) || len([]rune(text)) < 1 || len([]rune(text)) > 1000 {
		return delivery.Record{}, errors.New("invalid_sms")
	}
	if s.SMS == nil || s.Journal == nil {
		return delivery.Record{}, errors.New("sms_unavailable")
	}
	fresh := false
	result, e := s.Journal.Once("openapi|"+receiptID, func() error {
		fresh = true
		job := smsJob{Context: ctx, Number: number, Text: text, SIM: slot, Result: make(chan error, 1)}
		s.smsSendMu.Lock()
		select {
		case s.smsJobs <- job:
			s.smsSendMu.Unlock()
		case <-ctx.Done():
			s.smsSendMu.Unlock()
			return ctx.Err()
		case <-s.ctx.Done():
			s.smsSendMu.Unlock()
			return s.ctx.Err()
		}
		select {
		case e := <-job.Result:
			return e
		case <-ctx.Done():
			return ctx.Err()
		case <-s.ctx.Done():
			return s.ctx.Err()
		}
	})
	if fresh {
		s.mu.Lock()
		if e == nil && result.State == "done" && result.Status < 300 {
			s.smsSubmitted++
		} else {
			s.smsFailed++
			s.smsError = "sms_submission_failed_or_unknown"
		}
		s.signalLocked()
		s.mu.Unlock()
	}
	if e != nil {
		return result, e
	}
	if result.State != "done" || result.Status >= 300 {
		return result, errors.New("sms_submission_failed_or_unknown")
	}
	return result, nil
}

var smsNumber = regexp.MustCompile(`^\+?[0-9]{3,20}$`)

func SMSBody(m *sip.Message) (string, bool, error) {
	kind, _, err := mime.ParseMediaType(m.Get("Content-Type"))
	if err != nil {
		return "", false, err
	}
	if kind == "application/im-iscomposing+xml" || kind == "message/imdn+xml" || kind == "application/imdn+xml" {
		return "", true, nil
	}
	body := m.Body
	if kind == "message/cpim" {
		reader := textproto.NewReader(bufio.NewReader(strings.NewReader(string(body))))
		if _, err = reader.ReadMIMEHeader(); err != nil {
			return "", false, err
		}
		content, err := reader.ReadMIMEHeader()
		if err != nil {
			return "", false, err
		}
		kind, _, err = mime.ParseMediaType(content.Get("Content-Type"))
		if err != nil {
			return "", false, err
		}
		body, err = io.ReadAll(reader.R)
		if err != nil {
			return "", false, err
		}
	}
	if kind != "text/plain" {
		return "", false, errors.New("unsupported_message_type")
	}
	if !utf8.Valid(body) || len([]rune(string(body))) == 0 || len([]rune(string(body))) > 1000 {
		return "", false, errors.New("invalid_sms_body")
	}
	return string(body), false, nil
}
func (s *Server) messageLocked(m *sip.Message, endpoint, transport, key string) *sip.Message {
	account, ok := s.requestAccount(m, endpoint, transport)
	if !ok {
		return s.reply(m, 403, "Forbidden", endpoint)
	}
	if r := s.authenticateRequestLocked(m, account, endpoint); r != nil {
		return r
	}
	text, control, err := SMSBody(m)
	if control {
		return s.reply(m, 200, "OK", endpoint)
	}
	if err != nil {
		return s.reply(m, 415, "Unsupported Media Type", endpoint)
	}
	number, err := url.PathUnescape(sip.URIUser(m.RequestURI))
	if err != nil || !smsNumber.MatchString(number) {
		return s.reply(m, 400, "Invalid SMS destination", endpoint)
	}
	if s.SMS == nil || s.Journal == nil {
		return s.reply(m, 503, "SMS service not ready", endpoint)
	}
	id := account.Username + "|" + m.Get("Call-ID") + "|" + m.Get("CSeq")
	if s.pendingSMS[id] {
		return s.reply(m, 100, "Trying", endpoint)
	}
	if len(s.pendingSMS) >= 16 {
		return s.reply(m, 503, "SMS queue busy", endpoint)
	}
	s.pendingSMS[id] = true
	s.workers.Add(1)
	go func() {
		defer s.workers.Done()
		accepted := false
		result, e := s.Journal.Once(id, func() error {
			// RFC 3428: 202 means durably accepted by the gateway, not
			// delivered by the carrier. Multipart SMS may exceed timer F.
			accepted = true
			job := smsJob{Number: number, Text: text, SIM: account.SIM, Result: make(chan error, 1)}
			s.smsSendMu.Lock()
			select {
			case s.smsJobs <- job:
			case <-s.ctx.Done():
				s.smsSendMu.Unlock()
				return s.ctx.Err()
			}
			reply := s.reply(m, 202, "Accepted", endpoint).Bytes()
			s.mu.Lock()
			s.cache[key] = cached{response: reply, until: time.Now().Add(10 * time.Minute)}
			s.mu.Unlock()
			s.emit(reply, endpoint, transport)
			s.smsSendMu.Unlock()
			select {
			case result := <-job.Result:
				return result
			case <-s.ctx.Done():
				return s.ctx.Err()
			}
		})
		if e != nil {
			result = delivery.Record{Status: 503, Reason: "SMS result unavailable"}
		}
		status, reason := result.Status, result.Reason
		if accepted {
			status, reason = 202, "Accepted"
		}
		reply := s.reply(m, status, reason, endpoint).Bytes()
		s.mu.Lock()
		delete(s.pendingSMS, id)
		if accepted {
			if e == nil && result.Status < 300 {
				s.smsSubmitted++
			} else {
				s.smsFailed++
				s.smsError = result.Error
				if s.smsError == "" {
					s.smsError = "sms_result_unknown"
				}
			}
			s.signalLocked()
		}
		s.cache[key] = cached{response: reply, until: time.Now().Add(10 * time.Minute)}
		s.mu.Unlock()
		if !accepted {
			s.emit(reply, endpoint, transport)
		}
	}()
	return s.reply(m, 100, "Trying", endpoint)
}

func (s *Server) SMSStatus() map[string]any {
	s.mu.Lock()
	defer s.mu.Unlock()
	queued := 0
	queueError := false
	if s.queue != nil {
		queued = len(s.queue.state.Pending)
		queueError = s.queue.failed
	}
	return map[string]any{"submitted": s.smsSubmitted, "failed": s.smsFailed, "sending": len(s.pendingSMS), "queued_incoming": queued, "queue_error": queueError, "last_error": s.smsError}
}
