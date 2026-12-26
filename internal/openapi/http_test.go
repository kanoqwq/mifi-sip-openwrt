package openapi

import (
	"bufio"
	"bytes"
	"context"
	"encoding/json"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"testing"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/config"
	"github.com/kanoqwq/e5-sip-gateway/internal/delivery"
	"github.com/kanoqwq/e5-sip-gateway/internal/e5"
	"github.com/kanoqwq/e5-sip-gateway/internal/gateway"
	"github.com/kanoqwq/e5-sip-gateway/internal/mailbox"
	"github.com/kanoqwq/e5-sip-gateway/internal/recordings"
	"github.com/kanoqwq/e5-sip-gateway/internal/webphone"
)

type smsFixture struct {
	mu    sync.Mutex
	calls int
	slot  int
	text  string
}

func (s *smsFixture) SendSMS(_ context.Context, number, text string, slot int) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	s.calls++
	s.slot = slot
	s.text = text
	return nil
}
func apiFixture(t *testing.T) (*Service, *smsFixture) {
	return apiFixtureWithSlotsCallback(t, nil)
}
func apiFixtureWithSlotsCallback(t *testing.T, callback func() error) (*Service, *smsFixture) {
	t.Helper()
	cfg := config.Default()
	cfg.Enabled = true
	g, e := gateway.New(cfg)
	if e != nil {
		t.Fatal(e)
	}
	root := t.TempDir()
	mail := &mailbox.Store{Root: filepath.Join(root, "mailbox")}
	if e = mail.Init(); e != nil {
		t.Fatal(e)
	}
	rec := &mailbox.Store{Root: filepath.Join(root, "records"), RecordingLimit: 3600}
	if e = rec.Init(); e != nil {
		t.Fatal(e)
	}
	sms := &smsFixture{}
	g.SMS = sms
	g.Journal = &delivery.Store{Root: filepath.Join(root, "receipts")}
	web := &webphone.Manager{Gateway: g}
	records := &recordings.Manager{Gateway: g, Store: rec}
	web.Records = records
	s := &Service{Root: filepath.Join(root, "api"), Gateway: g, Mailbox: mail, Records: records, Web: web, Controller: mailbox.NewController(g, mail), OnSlotsChanged: callback}
	s.ReadSMS = func() ([]e5.SMS, error) {
		return []e5.SMS{{ID: 1, Card: 0, Text: "slot-zero-private", Direction: "in"}, {ID: 1, Card: 1, Text: "slot-one-fixture", Direction: "in"}}, nil
	}
	ctx, cancel := context.WithCancel(context.Background())
	if e = s.Init(ctx); e != nil {
		t.Fatal(e)
	}
	mail.Changed = func(kind, id string, slot int) { s.Notify("mailbox."+kind, id, slot) }
	t.Cleanup(func() {
		cancel()
		s.Close()
		web.Close()
		g.Close()
		ctx, c := context.WithTimeout(context.Background(), time.Second)
		defer c()
		_ = g.Wait(ctx)
	})
	return s, sms
}
func makeToken(t *testing.T, s *Service, scopes []string, slots []int) (Key, string) {
	t.Helper()
	k, token, e := s.Keys.Create(Key{Name: "fixture", Scopes: scopes, Slots: slots})
	if e != nil {
		t.Fatal(e)
	}
	if e = s.Keys.Enable(true); e != nil {
		t.Fatal(e)
	}
	return k, token
}
func apiRequest(t *testing.T, s *Service, token, method, path string, body any) *httptest.ResponseRecorder {
	t.Helper()
	var raw []byte
	if body != nil {
		raw, _ = json.Marshal(body)
	}
	r := httptest.NewRequest(method, path, bytes.NewReader(raw))
	r.Header.Set("Authorization", "Bearer "+token)
	r.Header.Set("Content-Type", "application/json")
	r.Header.Set("X-E5-SIP-HTTPS", "1")
	r.Header.Set("X-E5-SIP-Host", "fixture.local")
	w := httptest.NewRecorder()
	s.Handler().ServeHTTP(w, r)
	return w
}
func TestHTTPPermissionsSlotsBodiesAndDurableSMSIdempotency(t *testing.T) {
	s, sms := apiFixture(t)
	_, read := makeToken(t, s, []string{"sms.read", "mailbox.read"}, []int{1})
	w := apiRequest(t, s, read, "GET", "/v1/sms", nil)
	if w.Code != 200 || strings.Contains(w.Body.String(), "slot-zero-private") || !strings.Contains(w.Body.String(), "slot-one-fixture") {
		t.Fatal("slot isolation failed", w.Code, w.Body.String())
	}
	w = apiRequest(t, s, read, "POST", "/v1/sms", map[string]any{"slot": 1, "number": "12345", "text": "fixture", "request_id": "request-001"})
	if w.Code != 403 {
		t.Fatal("read key sent SMS", w.Code)
	}
	writeKey, write := makeToken(t, s, []string{"sms.write"}, []int{1})
	body := map[string]any{"slot": 1, "number": "12345", "text": "你好\nfixture", "request_id": "request-001"}
	w = apiRequest(t, s, write, "POST", "/v1/sms", body)
	if w.Code != 202 {
		t.Fatal(w.Code, w.Body.String())
	}
	var op Operation
	if e := json.Unmarshal(w.Body.Bytes(), &op); e != nil {
		t.Fatal(e)
	}
	w = apiRequest(t, s, write, "POST", "/v1/sms", body)
	if w.Code != 202 {
		t.Fatal("retry failed", w.Code, w.Body.String())
	}
	deadline := time.Now().Add(2 * time.Second)
	complete := false
	for time.Now().Before(deadline) {
		// Wait for fixture work without exhausting the real HTTP limiter.
		// Filesystem latency must not decide which permission assertion runs.
		v, err := s.Ops.Get(writeKey.ID, op.ID)
		if err != nil {
			t.Fatal(err)
		}
		if v.State == "complete" {
			complete = true
			break
		}
		time.Sleep(time.Millisecond)
	}
	if !complete {
		t.Fatal("fixture SMS operation did not complete")
	}
	w = apiRequest(t, s, write, "GET", "/v1/operations/"+op.ID, nil)
	var completed Operation
	if err := json.Unmarshal(w.Body.Bytes(), &completed); err != nil || w.Code != 200 || completed.State != "complete" {
		t.Fatal("completed operation unavailable", w.Code, w.Body.String())
	}
	sms.mu.Lock()
	if sms.calls != 1 || sms.slot != 1 || sms.text != "你好\nfixture" {
		t.Fatal("duplicate, wrong slot or corrupted text", sms.calls, sms.slot)
	}
	sms.mu.Unlock()
	body["text"] = "different"
	w = apiRequest(t, s, write, "POST", "/v1/sms", body)
	if w.Code != 409 {
		t.Fatal("request ID conflict not rejected", w.Code)
	}
	delete(body, "slot")
	w = apiRequest(t, s, write, "POST", "/v1/sms", body)
	if w.Code != 400 {
		t.Fatal("missing slot was silently sent through slot 0")
	}
	w = apiRequest(t, s, "wrong", "GET", "/v1/status", nil)
	if w.Code != 401 {
		t.Fatal("bad token accepted")
	}
	r := httptest.NewRequest("GET", "/v1/status", nil)
	r.Header.Set("Authorization", "Bearer "+write)
	w = httptest.NewRecorder()
	s.Handler().ServeHTTP(w, r)
	if w.Code != 426 {
		t.Fatal("plaintext accepted")
	}
}
func TestMailboxSubsetUpdatesAndCrossKeyGreetingUploadIsolation(t *testing.T) {
	s, _ := apiFixture(t)
	_, token := makeToken(t, s, []string{"mailbox.read", "mailbox.write"}, []int{1})
	_, other := makeToken(t, s, []string{"mailbox.write"}, []int{1})
	v := mailbox.Defaults().Slots[1]
	v.GreetingDelayMS = 750
	w := apiRequest(t, s, token, "PUT", "/v1/mailbox/settings/1", v)
	if w.Code != 200 {
		t.Fatal(w.Code, w.Body.String())
	}
	settings, e := s.Mailbox.Settings()
	if e != nil || settings.Slots[0].GreetingDelayMS != 500 || settings.Slots[1].GreetingDelayMS != 750 {
		t.Fatal("overwrote another slot", settings, e)
	}
	w = apiRequest(t, s, token, "PUT", "/v1/mailbox/settings/0", v)
	if w.Code != 403 {
		t.Fatal("wrote forbidden slot")
	}
	w = apiRequest(t, s, token, "GET", "/v1/mailbox/settings", nil)
	if strings.Contains(w.Body.String(), `"0":`) {
		t.Fatal("other slot settings leaked")
	}
	w = apiRequest(t, s, token, "POST", "/v1/mailbox/greetings/1/uploads", nil)
	if w.Code != 201 {
		t.Fatal(w.Code, w.Body.String())
	}
	var u struct {
		ID string `json:"id"`
	}
	_ = json.Unmarshal(w.Body.Bytes(), &u)
	w = apiRequest(t, s, other, "DELETE", "/v1/mailbox/uploads/"+u.ID, nil)
	if w.Code != 404 {
		t.Fatal("another key cancelled upload", w.Code)
	}
	w = apiRequest(t, s, token, "DELETE", "/v1/mailbox/uploads/"+u.ID, nil)
	if w.Code != 200 {
		t.Fatal(w.Code, w.Body.String())
	}
}
func TestSSEUsesExistingEventsAndClosesImmediatelyOnRevocation(t *testing.T) {
	s, _ := apiFixture(t)
	key, token := makeToken(t, s, []string{"events.read", "sms.read"}, []int{1})
	server := httptest.NewServer(s.Handler())
	defer server.Close()
	r, _ := http.NewRequest("GET", server.URL+"/v1/events", nil)
	r.Header.Set("Authorization", "Bearer "+token)
	r.Header.Set("X-E5-SIP-HTTPS", "1")
	client := &http.Client{Timeout: 3 * time.Second}
	response, e := client.Do(r)
	if e != nil {
		t.Fatal(e)
	}
	defer response.Body.Close()
	events := make(chan string, 16)
	go func() {
		scan := bufio.NewScanner(response.Body)
		for scan.Scan() {
			if strings.HasPrefix(scan.Text(), "event: ") {
				events <- strings.TrimPrefix(scan.Text(), "event: ")
			}
		}
		close(events)
	}()
	if kind := <-events; kind != "ready" {
		t.Fatal(kind)
	}
	s.ObserveSMS([]e5.SMS{{ID: 2, Card: 0, Direction: "in", Text: "never visible"}, {ID: 2, Card: 1, Direction: "in", Text: "fixture"}})
	select {
	case kind := <-events:
		if kind != "sms.received" {
			t.Fatal(kind)
		}
	case <-time.After(time.Second):
		t.Fatal("missing SMS event")
	}
	if e = s.Keys.Update(key.ID, false); e != nil {
		t.Fatal(e)
	}
	select {
	case kind := <-events:
		if kind != "revoked" {
			t.Fatal("wrong revocation", kind)
		}
	case <-time.After(time.Second):
		t.Fatal("revocation waited for a heartbeat")
	}
}
func TestCGIStreamsHTTPSIntoPrivateUnixSocketAndDoesNotForwardTokensInURLs(t *testing.T) {
	s, _ := apiFixture(t)
	_, token := makeToken(t, s, []string{"status.read"}, []int{0})
	socket := filepath.Join(t.TempDir(), "api.sock")
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()
	done := make(chan error, 1)
	go func() { done <- s.Serve(ctx, socket) }()
	for i := 0; i < 200; i++ {
		if _, e := os.Stat(socket); e == nil {
			break
		}
		time.Sleep(time.Millisecond)
	}
	env := map[string]string{"HTTPS": "on", "REQUEST_URI": URLPrefix + "/v1/status", "REQUEST_METHOD": "GET", "HTTP_AUTHORIZATION": "Bearer " + token, "HTTP_HOST": "fixture.local"}
	var out bytes.Buffer
	if e := CGI(context.Background(), strings.NewReader(""), &out, func(k string) string { return env[k] }, socket); e != nil {
		t.Fatal(e)
	}
	if !strings.HasPrefix(out.String(), "Status: 200 OK\r\n") || !strings.Contains(out.String(), `"api_version":"1"`) {
		t.Fatal(out.String())
	}
	if strings.Contains(out.String(), token) {
		t.Fatal("key leaked into response")
	}
	env["HTTPS"] = ""
	out.Reset()
	if e := CGI(context.Background(), strings.NewReader(""), &out, func(k string) string { return env[k] }, socket); e != nil {
		t.Fatal(e)
	}
	if !strings.HasPrefix(out.String(), "Status: 426 Upgrade Required\r\n") {
		t.Fatal(out.String())
	}
	env["HTTPS"] = "on"
	env["HTTP_AUTHORIZATION"] = ""
	out.Reset()
	if e := CGI(context.Background(), strings.NewReader(""), &out, func(k string) string { return env[k] }, socket); e != nil {
		t.Fatal(e)
	}
	if !strings.HasPrefix(out.String(), "Status: 401 Unauthorized\r\n") || !strings.Contains(out.String(), "WWW-Authenticate: Bearer") {
		t.Fatal("CGI failed to preserve authentication status", out.String())
	}
	cancel()
	select {
	case e := <-done:
		if e != nil {
			t.Fatal(e)
		}
	case <-time.After(time.Second):
		t.Fatal("HTTP server did not stop")
	}
}
