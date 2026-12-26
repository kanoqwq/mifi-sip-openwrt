package openapi

import (
	"context"
	"encoding/json"
	"errors"
	"time"
)

type adminRequest struct {
	ID      string   `json:"id"`
	Name    string   `json:"name"`
	Enabled bool     `json:"enabled"`
	Scopes  []string `json:"scopes"`
	Slots   []int    `json:"slots"`
	Expires string   `json:"expires"`
}

func (s *Service) Manage(ctx context.Context, method string, raw json.RawMessage) (any, error) {
	var r adminRequest
	if e := strictJSON(raw, &r); e != nil {
		return nil, e
	}
	ok := map[string]any{"ok": true}
	switch method {
	case "api_status", "api_keys":
		enabled, keys := s.Keys.List()
		return map[string]any{"ok": true, "enabled": enabled, "keys": keys, "scopes": Scopes, "base_path": URLPrefix + "/v1", "event_transport": "sse", "max_event_streams": 2}, nil
	case "api_settings":
		return ok, s.Keys.Enable(r.Enabled)
	case "api_key_create", "api_key_edit":
		var expires *time.Time
		if r.Expires != "" {
			v, e := time.Parse(time.RFC3339, r.Expires)
			if e != nil {
				return nil, errors.New("invalid_api_key")
			}
			expires = &v
		}
		value := Key{ID: r.ID, Name: r.Name, Scopes: r.Scopes, Slots: r.Slots, Expires: expires}
		if method == "api_key_edit" {
			return ok, s.Keys.Edit(value)
		}
		k, token, e := s.Keys.Create(value)
		return map[string]any{"ok": e == nil, "key": k, "token": token}, e
	case "api_key_update":
		return ok, s.Keys.Update(r.ID, r.Enabled)
	case "api_key_rotate":
		k, token, e := s.Keys.Rotate(r.ID)
		return map[string]any{"ok": e == nil, "key": k, "token": token}, e
	case "api_key_delete":
		return ok, s.Keys.Delete(r.ID)
	default:
		return nil, errors.New("unknown_method")
	}
}
