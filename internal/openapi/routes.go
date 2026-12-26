package openapi

import (
	"context"
	"encoding/base64"
	"encoding/json"
	"errors"
	"io"
	"net/http"
	"regexp"
	"strconv"
	"strings"
	"time"
	"unicode/utf8"

	"github.com/kanoqwq/e5-sip-gateway/internal/mailbox"
	"github.com/kanoqwq/e5-sip-gateway/internal/webphone"
)

var phoneNumber = regexp.MustCompile(`^\+?[0-9]{3,20}$`)

func (s *Service) routes(mux *http.ServeMux) {
	mux.HandleFunc("GET /v1", func(w http.ResponseWriter, r *http.Request) {
		reply(w, 200, map[string]any{"version": "1", "events": "events", "schema": "openapi.json"})
	})
	mux.HandleFunc("GET /v1/status", func(w http.ResponseWriter, r *http.Request) {
		k := principal(r)
		if s.require(w, k, "status.read", -1) {
			reply(w, 200, s.Snapshot(k))
		}
	})
	mux.HandleFunc("GET /v1/events", s.stream)
	mux.HandleFunc("GET /v1/openapi.json", s.schema)
	mux.HandleFunc("GET /v1/calls", func(w http.ResponseWriter, r *http.Request) {
		k := principal(r)
		if s.require(w, k, "calls.read", -1) {
			reply(w, 200, s.Snapshot(k))
		}
	})
	mux.HandleFunc("GET /v1/sms", s.smsList)
	mux.HandleFunc("POST /v1/sms", s.smsSend)
	mux.HandleFunc("GET /v1/operations/{id}", func(w http.ResponseWriter, r *http.Request) {
		k := principal(r)
		v, e := s.Ops.Get(k.ID, r.PathValue("id"))
		if e != nil {
			handleError(w, e)
			return
		}
		if !s.require(w, k, operationScope(v.Kind), v.Slot) {
			return
		}
		reply(w, 200, v)
	})
	mux.HandleFunc("POST /v1/media/sessions", s.mediaCreate)
	mux.HandleFunc("DELETE /v1/media/sessions/{id}", s.mediaDelete)
	for _, action := range []string{"dial", "answer", "hangup", "dtmf", "record_start", "record_stop"} {
		mux.HandleFunc("POST /v1/calls/"+action, s.callAction(action))
	}
	mux.HandleFunc("GET /v1/mailbox/settings", s.mailboxSettings)
	mux.HandleFunc("PUT /v1/mailbox/settings/{slot}", s.mailboxSettings)
	mux.HandleFunc("GET /v1/mailbox/messages", s.listRecordings(false))
	mux.HandleFunc("GET /v1/recordings", s.listRecordings(true))
	for _, kind := range []string{"mailbox/messages", "recordings"} {
		recorded := kind == "recordings"
		mux.HandleFunc("GET /v1/"+kind+"/{id}", s.recordingItem(recorded))
		mux.HandleFunc("PATCH /v1/"+kind+"/{id}", s.recordingItem(recorded))
		mux.HandleFunc("DELETE /v1/"+kind+"/{id}", s.recordingItem(recorded))
		mux.HandleFunc("GET /v1/"+kind+"/{id}/audio", s.recordingAudio(recorded))
	}
	mux.HandleFunc("GET /v1/mailbox/greetings/{slot}", s.greetingAudio)
	mux.HandleFunc("DELETE /v1/mailbox/greetings/{slot}", s.greetingDelete)
	mux.HandleFunc("POST /v1/mailbox/greetings/{slot}/uploads", s.greetingStart)
	mux.HandleFunc("PATCH /v1/mailbox/uploads/{id}", s.greetingChunk)
	mux.HandleFunc("DELETE /v1/mailbox/uploads/{id}", s.greetingCancel)
}
func pageParams(r *http.Request) (int, int, error) {
	offset := 0
	limit := 25
	var e error
	if v := r.URL.Query().Get("offset"); v != "" {
		offset, e = strconv.Atoi(v)
		if e != nil {
			return 0, 0, errors.New("invalid_pagination")
		}
	}
	if v := r.URL.Query().Get("limit"); v != "" {
		limit, e = strconv.Atoi(v)
		if e != nil {
			return 0, 0, errors.New("invalid_pagination")
		}
	}
	if offset < 0 || limit < 1 || limit > 100 {
		return 0, 0, errors.New("invalid_pagination")
	}
	return offset, limit, nil
}
func (s *Service) smsList(w http.ResponseWriter, r *http.Request) {
	k := principal(r)
	if !s.require(w, k, "sms.read", -1) {
		return
	}
	offset, limit, e := pageParams(r)
	if e != nil {
		handleError(w, e)
		return
	}
	if s.ReadSMS == nil {
		fail(w, 503, "sms_unavailable")
		return
	}
	all, e := s.ReadSMS()
	if e != nil {
		fail(w, 503, "sms_unavailable")
		return
	}
	rows := []any{}
	for _, v := range all {
		if k.Slot(v.Card) {
			rows = append(rows, v)
		}
	}
	total := len(rows)
	if offset > total {
		offset = total
	}
	end := min(total, offset+limit)
	reply(w, 200, map[string]any{"messages": rows[offset:end], "offset": offset, "total": total})
}

type smsRequest struct {
	RequestID string `json:"request_id"`
	Slot      *int   `json:"slot"`
	Number    string `json:"number"`
	Text      string `json:"text"`
}

func (s *Service) smsSend(w http.ResponseWriter, r *http.Request) {
	var v smsRequest
	if e := s.readBody(w, r, &v); e != nil {
		handleError(w, e)
		return
	}
	if v.Slot == nil || *v.Slot < 0 || *v.Slot > 1 {
		fail(w, 400, "invalid_slot")
		return
	}
	slot := *v.Slot
	k := principal(r)
	if !s.require(w, k, "sms.write", slot) {
		return
	}
	if !phoneNumber.MatchString(v.Number) || !utf8.ValidString(v.Text) || len([]rune(v.Text)) < 1 || len([]rune(v.Text)) > 1000 {
		fail(w, 400, "invalid_sms")
		return
	}
	op, e := s.launch(k, v.RequestID, "sms.send", slot, v, func(ctx context.Context) (any, error) {
		return s.Gateway.SubmitSMS(ctx, k.ID+"|"+v.RequestID, v.Number, v.Text, slot)
	})
	if e != nil {
		handleError(w, e)
		return
	}
	reply(w, 202, op)
}
func (s *Service) mediaCreate(w http.ResponseWriter, r *http.Request) {
	var v struct {
		Slot *int   `json:"slot"`
		SDP  string `json:"sdp"`
	}
	if e := s.readBody(w, r, &v); e != nil {
		handleError(w, e)
		return
	}
	if v.Slot == nil || *v.Slot < 0 || *v.Slot > 1 {
		fail(w, 400, "invalid_slot")
		return
	}
	slot := *v.Slot
	k := principal(r)
	if !s.require(w, k, "calls.write", slot) {
		return
	}
	policy := func(method string) error {
		if !s.Keys.Live(k) {
			return errors.New("api_key_revoked")
		}
		if !k.Allows("calls.write") || !k.Slot(slot) {
			return errors.New("forbidden")
		}
		if (method == "record_start" || method == "record_stop") && !k.Allows("recordings.write") {
			return errors.New("forbidden")
		}
		if (method == "calls.read" || method == "recordings.read") && !k.Allows(method) {
			return errors.New("forbidden")
		}
		return nil
	}
	answer, e := s.Web.CreateAuthorized(r.Context(), v.SDP, slot, policy, k.Expires)
	if e != nil {
		handleError(w, e)
		return
	}
	s.mu.Lock()
	s.sessions[answer.ID] = sessionOwner{Key: k, Slot: slot}
	s.mu.Unlock()
	if !s.Keys.Live(k) {
		_ = s.Web.CloseSession(answer.ID)
		fail(w, 401, "api_key_revoked")
		return
	}
	reply(w, 201, answer)
}
func (s *Service) mediaDelete(w http.ResponseWriter, r *http.Request) {
	k := principal(r)
	if !s.require(w, k, "calls.write", -1) {
		return
	}
	id := r.PathValue("id")
	if _, e := s.session(k, id); e != nil {
		handleError(w, e)
		return
	}
	if e := s.Web.CloseSession(id); e != nil {
		handleError(w, e)
		return
	}
	s.mu.Lock()
	delete(s.sessions, id)
	s.mu.Unlock()
	reply(w, 200, map[string]bool{"ok": true})
}

type callRequest struct {
	RequestID string `json:"request_id"`
	SessionID string `json:"session_id"`
	ID        string `json:"id"`
	Number    string `json:"number"`
	Tone      string `json:"tone"`
}

func (s *Service) callAction(action string) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		var v callRequest
		if e := s.readBody(w, r, &v); e != nil {
			handleError(w, e)
			return
		}
		k := principal(r)
		if !s.require(w, k, "calls.write", -1) {
			return
		}
		session, e := s.session(k, v.SessionID)
		if e != nil {
			handleError(w, e)
			return
		}
		if (action == "record_start" || action == "record_stop") && !s.require(w, k, "recordings.write", session.Slot) {
			return
		}
		op, e := s.launch(k, v.RequestID, "calls."+action, session.Slot, v, func(context.Context) (any, error) {
			if _, e := s.session(k, v.SessionID); e != nil {
				return nil, e
			}
			return s.Web.Command(v.SessionID, webphone.Command{Method: action, Slot: session.Slot, ID: v.ID, Number: v.Number, Tone: v.Tone})
		})
		if e != nil {
			handleError(w, e)
			return
		}
		reply(w, 202, op)
	}
}
func (s *Service) mailboxSettings(w http.ResponseWriter, r *http.Request) {
	k := principal(r)
	if r.Method == "GET" {
		if !s.require(w, k, "mailbox.read", -1) {
			return
		}
		settings, e := s.Mailbox.Settings()
		if e != nil {
			handleError(w, e)
			return
		}
		rows := map[string]mailbox.SlotSettings{}
		for _, slot := range k.Slots {
			rows[strconv.Itoa(slot)] = settings.Slots[slot]
		}
		reply(w, 200, map[string]any{"slots": rows})
		return
	}
	slot, e := slotPath(r)
	if e != nil {
		handleError(w, e)
		return
	}
	if !s.require(w, k, "mailbox.write", slot) {
		return
	}
	var v mailbox.SlotSettings
	if e = s.readBody(w, r, &v); e != nil {
		handleError(w, e)
		return
	}
	if e = s.Mailbox.UpdateSlot(slot, v); e != nil {
		handleError(w, e)
		return
	}
	s.Controller.Changed()
	reply(w, 200, map[string]bool{"ok": true})
}
func (s *Service) store(recorded bool) (*mailbox.Store, string) {
	if recorded {
		return s.Records.Store, "recordings"
	}
	return s.Mailbox, "mailbox"
}
func findEntry(store *mailbox.Store, k Key, id string) (mailbox.Entry, error) {
	if !objectID.MatchString(id) {
		return mailbox.Entry{}, errors.New("not_found")
	}
	rows, e := store.List()
	if e != nil {
		return mailbox.Entry{}, e
	}
	for _, v := range rows {
		if v.ID == id && k.Slot(v.Slot) {
			return v, nil
		}
	}
	return mailbox.Entry{}, errors.New("not_found")
}
func (s *Service) listRecordings(recorded bool) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		store, kind := s.store(recorded)
		k := principal(r)
		if !s.require(w, k, kind+".read", -1) {
			return
		}
		offset, limit, e := pageParams(r)
		if e != nil {
			handleError(w, e)
			return
		}
		all, e := store.List()
		if e != nil {
			handleError(w, e)
			return
		}
		rows := []mailbox.Entry{}
		query := strings.ToLower(r.URL.Query().Get("search"))
		if len(query) > 256 {
			fail(w, 400, "invalid_search")
			return
		}
		for _, v := range all {
			if k.Slot(v.Slot) && (query == "" || strings.Contains(strings.ToLower(v.Number+" "+v.Title+" "+v.Note), query)) {
				rows = append(rows, v)
			}
		}
		total := len(rows)
		if offset > total {
			offset = total
		}
		reply(w, 200, map[string]any{"messages": rows[offset:min(total, offset+limit)], "offset": offset, "total": total})
	}
}
func (s *Service) recordingItem(recorded bool) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		store, kind := s.store(recorded)
		k := principal(r)
		scope := kind + ".read"
		if r.Method != "GET" {
			scope = kind + ".write"
		}
		if !s.require(w, k, scope, -1) {
			return
		}
		v, e := findEntry(store, k, r.PathValue("id"))
		if e != nil {
			handleError(w, e)
			return
		}
		switch r.Method {
		case "GET":
			reply(w, 200, v)
		case "DELETE":
			if e = store.Delete(v.ID); e != nil {
				handleError(w, e)
				return
			}
			reply(w, 200, map[string]bool{"ok": true})
		case "PATCH":
			var update struct {
				Title *string `json:"title"`
				Note  *string `json:"note"`
				Read  *bool   `json:"read"`
			}
			if e = s.readBody(w, r, &update); e != nil {
				handleError(w, e)
				return
			}
			v, e = store.PatchEntry(v.ID, update.Title, update.Note, update.Read)
			if e != nil {
				handleError(w, e)
				return
			}
			if k.Allows(kind + ".read") {
				reply(w, 200, v)
			} else {
				reply(w, 200, map[string]bool{"ok": true})
			}
		}
	}
}
func audioResponse(w http.ResponseWriter, reader io.ReadCloser, total int64, mime string) {
	defer reader.Close()
	w.Header().Set("Content-Type", mime)
	w.Header().Set("Content-Length", strconv.FormatInt(total, 10))
	w.Header().Set("Content-Disposition", "attachment")
	_, _ = io.CopyN(w, reader, total)
}
func (s *Service) recordingAudio(recorded bool) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		store, kind := s.store(recorded)
		k := principal(r)
		if !s.require(w, k, kind+".read", -1) {
			return
		}
		v, e := findEntry(store, k, r.PathValue("id"))
		if e != nil {
			handleError(w, e)
			return
		}
		reader, total, e := store.OpenAudio(v.ID)
		if e != nil {
			handleError(w, e)
			return
		}
		audioResponse(w, reader, total, "audio/wav")
	}
}
func (s *Service) greetingAudio(w http.ResponseWriter, r *http.Request) {
	slot, e := slotPath(r)
	if e != nil {
		handleError(w, e)
		return
	}
	k := principal(r)
	if !s.require(w, k, "mailbox.read", slot) {
		return
	}
	reader, total, mime, e := s.Mailbox.OpenGreetingSource(slot)
	if e != nil {
		handleError(w, e)
		return
	}
	audioResponse(w, reader, total, mime)
}
func (s *Service) greetingDelete(w http.ResponseWriter, r *http.Request) {
	slot, e := slotPath(r)
	if e != nil {
		handleError(w, e)
		return
	}
	if !s.require(w, principal(r), "mailbox.write", slot) {
		return
	}
	if e = s.Mailbox.DeleteGreeting(slot); e != nil {
		handleError(w, e)
		return
	}
	reply(w, 200, map[string]bool{"ok": true})
}
func (s *Service) greetingStart(w http.ResponseWriter, r *http.Request) {
	slot, e := slotPath(r)
	if e != nil {
		handleError(w, e)
		return
	}
	k := principal(r)
	if !s.require(w, k, "mailbox.write", slot) {
		return
	}
	id, e := s.Mailbox.UploadStart(slot)
	if e != nil {
		handleError(w, e)
		return
	}
	s.mu.Lock()
	for id, v := range s.uploads {
		if time.Since(v.Created) > 15*time.Minute {
			delete(s.uploads, id)
		}
	}
	s.uploads[id] = uploadOwner{Key: k, Slot: slot, Created: time.Now()}
	s.mu.Unlock()
	reply(w, 201, map[string]string{"id": id})
}
func (s *Service) upload(k Key, id string) (uploadOwner, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	v, ok := s.uploads[id]
	if !ok || v.Key.ID != k.ID || v.Key.Revision != k.Revision || !k.Slot(v.Slot) || time.Since(v.Created) > 15*time.Minute {
		return uploadOwner{}, errors.New("not_found")
	}
	return v, nil
}
func (s *Service) greetingChunk(w http.ResponseWriter, r *http.Request) {
	k := principal(r)
	if !s.require(w, k, "mailbox.write", -1) {
		return
	}
	id := r.PathValue("id")
	if _, e := s.upload(k, id); e != nil {
		handleError(w, e)
		return
	}
	var v struct {
		Offset int64  `json:"offset"`
		Data   string `json:"data"`
		Final  bool   `json:"final"`
	}
	if e := s.readBody(w, r, &v); e != nil {
		handleError(w, e)
		return
	}
	if len(v.Data) > 32768 {
		fail(w, 400, "invalid_upload_chunk")
		return
	}
	data, e := base64.StdEncoding.Strict().DecodeString(v.Data)
	if e != nil {
		fail(w, 400, "invalid_upload_chunk")
		return
	}
	next, e := s.Mailbox.UploadChunk(id, v.Offset, data, v.Final)
	if e != nil {
		handleError(w, e)
		return
	}
	if v.Final {
		s.mu.Lock()
		delete(s.uploads, id)
		s.mu.Unlock()
	}
	reply(w, 200, map[string]any{"ok": true, "offset": next})
}
func (s *Service) greetingCancel(w http.ResponseWriter, r *http.Request) {
	k := principal(r)
	if !s.require(w, k, "mailbox.write", -1) {
		return
	}
	id := r.PathValue("id")
	if _, e := s.upload(k, id); e != nil {
		handleError(w, e)
		return
	}
	if e := s.Mailbox.UploadCancel(id); e != nil {
		handleError(w, e)
		return
	}
	s.mu.Lock()
	delete(s.uploads, id)
	s.mu.Unlock()
	reply(w, 200, map[string]bool{"ok": true})
}

// Schema is embedded in the binary from the same source used by the page.
func (s *Service) schema(w http.ResponseWriter, r *http.Request) {
	var schema map[string]any
	_ = json.Unmarshal(Schema, &schema)
	if host := r.Header.Get("X-E5-SIP-Host"); host != "" && !strings.ContainsAny(host, "\r\n/\\@") {
		schema["servers"] = []map[string]string{{"url": "https://" + host + URLPrefix}}
	}
	reply(w, 200, schema)
}
