package panel

import (
	"bytes"
	"context"
	"encoding/base64"
	"encoding/json"
	"errors"
	"io"
	"strings"

	"github.com/kanoqwq/e5-sip-gateway/internal/gateway"
	"github.com/kanoqwq/e5-sip-gateway/internal/mailbox"
	"github.com/kanoqwq/e5-sip-gateway/internal/notifications"
	"github.com/kanoqwq/e5-sip-gateway/internal/phonebook"
	"github.com/kanoqwq/e5-sip-gateway/internal/recordings"
	"github.com/kanoqwq/e5-sip-gateway/internal/webphone"
)

type Service struct {
	Notifications *notifications.Service
	API           interface {
		Manage(context.Context, string, json.RawMessage) (any, error)
	}
	Records    *recordings.Manager
	Web        *webphone.Manager
	Store      *mailbox.Store
	Controller *mailbox.Controller
	Gateway    *gateway.Server
	Phonebook  *phonebook.Store
}
type request struct {
	ID        string `json:"id"`
	SDP       string `json:"sdp"`
	Slot      int    `json:"slot"`
	Offset    int64  `json:"offset"`
	Data      string `json:"data"`
	Final     bool   `json:"final"`
	Settings  string `json:"settings"`
	Title     string `json:"title"`
	Note      string `json:"note"`
	Read      bool   `json:"read"`
	Automatic bool   `json:"automatic"`
	Original  bool   `json:"original"`
	Search    string `json:"search"`
	Name      string `json:"name"`
	Number    string `json:"number"`
}

func decode(raw []byte, value any) error {
	d := json.NewDecoder(bytes.NewReader(raw))
	d.DisallowUnknownFields()
	if d.Decode(value) != nil || d.Decode(new(any)) != io.EOF {
		return errors.New("invalid_request")
	}
	return nil
}
func (s *Service) Invoke(ctx context.Context, method string, raw json.RawMessage) (any, error) {
	if strings.HasPrefix(method, "api_") {
		if s.API == nil {
			return nil, errors.New("api_unavailable")
		}
		return s.API.Manage(ctx, method, raw)
	}
	var r request
	if err := decode(raw, &r); err != nil {
		return nil, err
	}
	if strings.HasPrefix(method, "recordings_") {
		return s.recordings(method, r)
	}
	if strings.HasPrefix(method, "contacts_") || strings.HasPrefix(method, "history_") {
		if s.Phonebook == nil {
			return nil, errors.New("phonebook_unavailable")
		}
		switch method {
		case "contacts_lookup":
			return map[string]any{"ok": true, "name": s.Phonebook.Name(r.Number)}, nil
		case "contacts_list":
			return s.Phonebook.List("contacts", r.Search, int(r.Offset))
		case "history_list":
			return s.Phonebook.List("history", r.Search, int(r.Offset))
		case "contacts_save":
			contact, err := s.Phonebook.Save(phonebook.Contact{ID: r.ID, Name: r.Name, Number: r.Number, Note: r.Note})
			return map[string]any{"ok": err == nil, "contact": contact}, err
		case "contacts_delete":
			return map[string]any{"ok": true}, s.Phonebook.Delete("contacts", r.ID)
		case "history_delete":
			return map[string]any{"ok": true}, s.Phonebook.Delete("history", r.ID)
		case "history_clear":
			return map[string]any{"ok": true}, s.Phonebook.Clear()
		}
		return nil, errors.New("unknown_method")
	}
	ok := map[string]any{"ok": true}
	switch method {
	case "incoming_events":
		return ok, nil // ACL marker for the private streaming transport.
	case "incoming_reject":
		return ok, s.Gateway.RejectIncoming(ctx, r.ID, r.Slot)
	case "incoming_prepare":
		if s.Notifications == nil {
			return nil, errors.New("notifications_unavailable")
		}
		return s.Notifications.Prepare(r.ID, r.Slot)
	case "incoming_take":
		if s.Notifications == nil {
			return nil, errors.New("notifications_unavailable")
		}
		return s.Notifications.Take(r.ID)
	case "web_offer":
		return s.Web.Create(ctx, r.SDP, r.Slot)
	case "web_close":
		return ok, s.Web.CloseSession(r.ID)
	case "mailbox_list":
		cfg, err := s.Store.Settings()
		if err != nil {
			return nil, err
		}
		rows, err := s.Store.List()
		if err != nil {
			return nil, err
		}
		if len(r.Search) > 256 || r.Offset < 0 {
			return nil, errors.New("invalid_request")
		}
		filtered := []mailbox.Entry{}
		query := strings.ToLower(strings.TrimSpace(r.Search))
		for _, entry := range rows {
			if query == "" || strings.Contains(strings.ToLower(entry.Title+" "+entry.Note+" "+entry.Number), query) {
				filtered = append(filtered, entry)
			}
		}
		total := len(filtered)
		offset := int(r.Offset)
		if offset > total {
			offset = total
		}
		end := offset + 25
		if end > total {
			end = total
		}
		ready, reason := true, ""
		provider, exists := s.Gateway.Media.(interface{ RecordingReady() error })
		if !exists {
			ready = false
			reason = "voicemail_requires_downlink_capture"
		} else if err = provider.RecordingReady(); err != nil {
			ready = false
			reason = err.Error()
		}
		return map[string]any{"ok": true, "settings": cfg, "messages": filtered[offset:end], "total": total, "offset": offset, "ready": ready, "reason": reason, "quota_bytes": mailbox.Quota}, nil
	case "mailbox_save":
		if len(r.Settings) > 16384 {
			return nil, errors.New("invalid_mailbox_settings")
		}
		var cfg mailbox.Settings
		if err := decode([]byte(r.Settings), &cfg); err != nil {
			return nil, err
		}
		if err := s.Store.SaveSettings(cfg); err != nil {
			return nil, err
		}
		s.Controller.Changed()
		return ok, nil
	case "mailbox_edit":
		return ok, s.Store.Edit(r.ID, r.Title, r.Note, r.Read)
	case "mailbox_delete":
		return ok, s.Store.Delete(r.ID)
	case "mailbox_audio":
		data, total, err := s.Store.AudioChunk(r.ID, r.Offset)
		if err != nil {
			return nil, err
		}
		return map[string]any{"ok": true, "data": base64.StdEncoding.EncodeToString(data), "total": total, "offset": r.Offset}, nil
	case "greeting_start":
		id, err := s.Store.UploadStart(r.Slot)
		return map[string]any{"ok": err == nil, "id": id}, err
	case "greeting_chunk":
		if len(r.Data) > 32768 {
			return nil, errors.New("invalid_upload_chunk")
		}
		data, err := base64.StdEncoding.Strict().DecodeString(r.Data)
		if err != nil {
			return nil, errors.New("invalid_upload_chunk")
		}
		next, err := s.Store.UploadChunk(r.ID, r.Offset, data, r.Final)
		return map[string]any{"ok": err == nil, "offset": next}, err
	case "greeting_cancel":
		return ok, s.Store.UploadCancel(r.ID)
	case "greeting_delete":
		return ok, s.Store.DeleteGreeting(r.Slot)
	case "greeting_audio":
		data, total, mime, original, err := s.Store.GreetingAudioChunk(r.Slot, r.Offset, r.Original)
		if err != nil {
			return nil, err
		}
		return map[string]any{"ok": true, "data": base64.StdEncoding.EncodeToString(data), "total": total, "offset": r.Offset, "mime": mime, "original": original}, nil
	default:
		return nil, errors.New("unknown_method")
	}
}

func (s *Service) recordings(method string, r request) (any, error) {
	if s.Records == nil {
		return nil, errors.New("recording_unavailable")
	}
	store := s.Records.Store
	ok := map[string]any{"ok": true}
	switch method {
	case "recordings_save":
		return ok, s.Records.SaveSettings(recordings.Settings{Automatic: r.Automatic})
	case "recordings_list":
		if len(r.Search) > 256 || r.Offset < 0 {
			return nil, errors.New("invalid_request")
		}
		rows, err := store.List()
		if err != nil {
			return nil, err
		}
		filtered := []mailbox.Entry{}
		q := strings.ToLower(strings.TrimSpace(r.Search))
		for _, e := range rows {
			if q == "" || strings.Contains(strings.ToLower(e.Title+" "+e.Note+" "+e.Number), q) {
				filtered = append(filtered, e)
			}
		}
		total := len(filtered)
		offset := int(r.Offset)
		if offset > total {
			offset = total
		}
		end := offset + 25
		if end > total {
			end = total
		}
		return map[string]any{"ok": true, "messages": filtered[offset:end], "offset": offset, "total": total, "recording": s.Records.Status(), "call": s.Gateway.LocalSnapshot().Call, "quota_bytes": mailbox.Quota}, nil
	case "recordings_start":
		id, err := s.Records.Start(r.ID, "")
		return map[string]any{"ok": err == nil, "id": id}, err
	case "recordings_stop":
		return ok, s.Records.Stop(r.ID, "")
	case "recordings_edit":
		return ok, store.Edit(r.ID, r.Title, r.Note, r.Read)
	case "recordings_delete":
		return ok, store.Delete(r.ID)
	case "recordings_audio":
		data, total, err := store.AudioChunk(r.ID, r.Offset)
		if err != nil {
			return nil, err
		}
		return map[string]any{"ok": true, "data": base64.StdEncoding.EncodeToString(data), "offset": r.Offset, "total": total}, nil
	}
	return nil, errors.New("unknown_method")
}
