package openapi

import (
	"bufio"
	"encoding/json"
	"fmt"
	"net/http"
	"net/http/httptest"
	"sort"
	"strings"
	"testing"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/mailbox"
)

func clearRate(s *Service, id string) { s.mu.Lock(); delete(s.limits, id); s.mu.Unlock() }

func TestEveryDocumentedRouteRejectsAnonymousAndCannotEscalateStatusKey(t *testing.T) {
	s, sms := apiFixture(t)
	key, token := makeToken(t, s, []string{"status.read"}, []int{0})
	var schema struct {
		Paths map[string]map[string]json.RawMessage `json:"paths"`
	}
	if err := json.Unmarshal(Schema, &schema); err != nil {
		t.Fatal(err)
	}
	var paths []string
	for path := range schema.Paths {
		paths = append(paths, path)
	}
	sort.Strings(paths)
	count := 0
	for _, path := range paths {
		for method := range schema.Paths[path] {
			method = strings.ToUpper(method)
			route := strings.ReplaceAll(strings.ReplaceAll(path, "{slot}", "1"), "{id}", strings.Repeat("b", 32))
			count++
			t.Run(method+"_"+path, func(t *testing.T) {
				var body any = map[string]any{}
				switch {
				case route == "/v1/sms" && method == "POST":
					body = map[string]any{"slot": 1, "number": "12345", "text": "fixture", "request_id": "matrix-request-1"}
				case route == "/v1/media/sessions" && method == "POST":
					body = map[string]any{"slot": 1, "sdp": "fixture"}
				case strings.Contains(route, "/mailbox/settings/"):
					body = mailbox.Defaults().Slots[1]
				}
				w := apiRequest(t, s, "not-a-key", method, route, body)
				if w.Code != 401 {
					t.Fatal("anonymous endpoint", w.Code, w.Body.String())
				}
				clearRate(s, key.ID)
				w = apiRequest(t, s, token, method, route, body)
				public := method == "GET" && (path == "/v1" || path == "/v1/status" || path == "/v1/openapi.json")
				if public {
					if w.Code != 200 {
						t.Fatal(w.Code, w.Body.String())
					}
				} else if strings.HasPrefix(path, "/v1/operations/") {
					if w.Code != 404 {
						t.Fatal("unknown operation disclosed", w.Code)
					}
				} else if w.Code != 403 {
					t.Fatal("status-only key reached protected route", w.Code, w.Body.String())
				}
			})
		}
	}
	if count != 33 {
		t.Fatal("route inventory changed; extend audit", count)
	}
	sms.mu.Lock()
	defer sms.mu.Unlock()
	if sms.calls != 0 {
		t.Fatal("permission probes submitted SMS")
	}
	if s.Gateway.LocalSnapshot().Call != nil {
		t.Fatal("permission probes created call")
	}
}

func TestKnownIDsCannotCrossSlotsKeysOrStores(t *testing.T) {
	s, _ := apiFixture(t)
	key, token := makeToken(t, s, Scopes, []int{0})
	other, _ := makeToken(t, s, Scopes, []int{0})
	for _, recorded := range []bool{false, true} {
		store, _ := s.store(recorded)
		rec, e := store.Begin(1, "slot-one-private", 5)
		if e != nil {
			t.Fatal(e)
		}
		if e = rec.Write(make([]int16, 8000)); e != nil {
			t.Fatal(e)
		}
		if e = rec.Finish(""); e != nil {
			t.Fatal(e)
		}
		base := "/v1/mailbox/messages"
		if recorded {
			base = "/v1/recordings"
		}
		for _, action := range []struct{ method, suffix string }{{"GET", ""}, {"PATCH", ""}, {"DELETE", ""}, {"GET", "/audio"}} {
			clearRate(s, key.ID)
			w := apiRequest(t, s, token, action.method, base+"/"+rec.ID+action.suffix, map[string]bool{"read": true})
			if w.Code != 404 || strings.Contains(w.Body.String(), "slot-one-private") {
				t.Fatal("cross-slot known ID", w.Code, w.Body.String())
			}
		}
		clearRate(s, key.ID)
		w := apiRequest(t, s, token, "GET", base, nil)
		if w.Code != 200 || strings.Contains(w.Body.String(), rec.ID) {
			t.Fatal("cross-slot list", w.Code, w.Body.String())
		}
	}
	id := strings.Repeat("c", 32)
	s.mu.Lock()
	s.sessions[id] = sessionOwner{Key: other, Slot: 0}
	s.mu.Unlock()
	for _, action := range []string{"dial", "answer", "hangup", "dtmf", "record_start", "record_stop"} {
		clearRate(s, key.ID)
		w := apiRequest(t, s, token, "POST", "/v1/calls/"+action, callRequest{RequestID: "cross-owner-id", SessionID: id, ID: "native-id", Number: "12345", Tone: "1"})
		if w.Code != 404 {
			t.Fatal("foreign session controlled", action, w.Code, w.Body.String())
		}
	}
	clearRate(s, key.ID)
	if w := apiRequest(t, s, token, "DELETE", "/v1/media/sessions/"+id, nil); w.Code != 404 {
		t.Fatal("foreign session deleted", w.Code)
	}
	op, _, e := s.Ops.Start(other.ID, "private-operation", "sms.send", 0, []byte("fixture"))
	if e != nil {
		t.Fatal(e)
	}
	clearRate(s, key.ID)
	if w := apiRequest(t, s, token, "GET", "/v1/operations/"+op.ID, nil); w.Code != 404 {
		t.Fatal("foreign operation read", w.Code)
	}
	for _, path := range []string{"/v1/mailbox/messages/../settings", "/v1/recordings/%2e%2e%2fsettings.json/audio", "/v1/mailbox/greetings/-1", "/v1/mailbox/greetings/2"} {
		clearRate(s, key.ID)
		w := apiRequest(t, s, token, "GET", path, nil)
		if w.Code >= 200 && w.Code < 300 {
			t.Fatal("path bypass", path, w.Code, w.Body.String())
		}
	}
}

func TestMalformedRequestsOriginsAndRateLimitsDoNotReachModem(t *testing.T) {
	s, sms := apiFixture(t)
	key, token := makeToken(t, s, []string{"sms.write", "status.read"}, []int{0})
	bodies := []string{`null`, `[]`, `{"slot":0,"number":"12345;AT+RESET","text":"fixture","request_id":"attack-001"}`, `{"slot":0,"number":"12345","text":"fixture","request_id":"attack-002","path":"/etc/shadow"}`, `{"slot":999999999999999999999999}`, "\xff", strings.Repeat("x", 128*1024+1)}
	for _, body := range bodies {
		clearRate(s, key.ID)
		r := httptest.NewRequest("POST", "/v1/sms", strings.NewReader(body))
		r.Header.Set("X-E5-SIP-HTTPS", "1")
		r.Header.Set("Authorization", "Bearer "+token)
		r.Header.Set("Content-Type", "application/json")
		w := httptest.NewRecorder()
		s.Handler().ServeHTTP(w, r)
		if w.Code != 400 && w.Code != 413 {
			t.Fatal("invalid request not rejected", w.Code, w.Body.String())
		}
	}
	for _, origin := range []string{"https://evil.invalid", "null", "http://fixture.local"} {
		clearRate(s, key.ID)
		r := httptest.NewRequest("GET", "/v1/status", nil)
		r.Header.Set("Origin", origin)
		r.Header.Set("X-E5-SIP-Host", "fixture.local")
		r.Header.Set("X-E5-SIP-HTTPS", "1")
		r.Header.Set("Authorization", "Bearer "+token)
		w := httptest.NewRecorder()
		s.Handler().ServeHTTP(w, r)
		if w.Code != 403 {
			t.Fatal("cross-origin request accepted", origin, w.Code)
		}
	}
	r := httptest.NewRequest("GET", "/v1/status?api_key="+token, nil)
	r.Header.Set("X-E5-SIP-HTTPS", "1")
	r.Header.Set("Cookie", "sysauth=fixture")
	w := httptest.NewRecorder()
	s.Handler().ServeHTTP(w, r)
	if w.Code != 401 {
		t.Fatal("URL/cookie authorized API")
	}
	clearRate(s, key.ID)
	for i := 0; i < 21; i++ {
		w := apiRequest(t, s, token, "GET", "/v1/status", nil)
		if i < 20 && w.Code != 200 || i == 20 && w.Code != 429 {
			t.Fatal("rate limit", i, w.Code)
		}
	}
	sms.mu.Lock()
	defer sms.mu.Unlock()
	if sms.calls != 0 {
		t.Fatal("malformed requests reached SMS owner")
	}
}

func TestSSEReplayDoesNotDiscloseForeignSlotOrOperationOwner(t *testing.T) {
	s, _ := apiFixture(t)
	key, token := makeToken(t, s, []string{"events.read", "sms.read", "sms.write"}, []int{0})
	zero, one := 0, 1
	s.Events.Publish("marker", "sms.read", &zero, "marker")
	s.Events.mu.Lock()
	cursor := s.Events.ring[len(s.Events.ring)-1].ID
	s.Events.mu.Unlock()
	s.Events.Publish("sms.received", "sms.read", &one, "foreign-slot-private")
	s.Events.PublishFor("other-key", "operation.completed", "sms.write", &zero, "foreign-key-private")
	s.Events.Publish("mailbox.message.updated", "mailbox.read", &zero, "ungranted-scope-private")
	s.Events.PublishFor(key.ID, "operation.completed", "sms.write", &zero, "own-barrier")
	server := httptest.NewServer(s.Handler())
	defer server.Close()
	request, _ := http.NewRequest("GET", server.URL+"/v1/events?last_event_id="+cursor, nil)
	request.Header.Set("X-E5-SIP-HTTPS", "1")
	request.Header.Set("Authorization", "Bearer "+token)
	client := &http.Client{Timeout: 3 * time.Second}
	response, e := client.Do(request)
	if e != nil {
		t.Fatal(e)
	}
	defer response.Body.Close()
	scan := bufio.NewScanner(response.Body)
	var result strings.Builder
	for scan.Scan() {
		result.WriteString(scan.Text())
		if strings.Contains(scan.Text(), "own-barrier") {
			break
		}
	}
	if !strings.Contains(result.String(), "own-barrier") || strings.Contains(result.String(), "private") {
		t.Fatal("SSE replay leak or missing event", fmt.Sprint(scan.Err()), result.String())
	}
}
