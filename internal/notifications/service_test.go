package notifications

import (
	"bufio"
	"context"
	"encoding/json"
	"io"
	"net/http"
	"net/http/httptest"
	"path/filepath"
	"strings"
	"sync/atomic"
	"testing"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/config"
	"github.com/kanoqwq/e5-sip-gateway/internal/e5"
	"github.com/kanoqwq/e5-sip-gateway/internal/gateway"
	"github.com/kanoqwq/e5-sip-gateway/internal/phonebook"
)

func fixture(t *testing.T) (*Service, *gateway.Server) {
	t.Helper()
	cfg := config.Default()
	cfg.Enabled = true
	g, err := gateway.New(cfg)
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(g.Close)
	zero, one := 0, 1
	g.ObserveCalls(e5.Snapshot{ObserverReady: true, Calls: []e5.Call{
		{ID: "incoming-zero", Card: &zero, Direction: "incoming", State: "ringing-in", Number: "12345"},
		{ID: "incoming-one", Card: &one, Direction: "incoming", State: "waiting", Number: "54321"},
		{ID: "outgoing", Card: &zero, Direction: "outgoing", State: "ringing-out", Number: "67890"},
	}})
	return &Service{Gateway: g, Authorize: func(context.Context, string, string) bool { return true }}, g
}
func request(path, token string) *http.Request {
	r := httptest.NewRequest("GET", path, nil)
	r.Header.Set("Authorization", "Bearer "+token)
	return r
}

func TestUnauthenticatedAndMalformedRequestsCannotReadCalls(t *testing.T) {
	s, _ := fixture(t)
	for _, token := range []string{"", strings.Repeat("0", 32), strings.Repeat("a", 31), strings.Repeat("x", 32)} {
		w := httptest.NewRecorder()
		s.ServeHTTP(w, request("/events", token))
		if w.Code != 401 || strings.Contains(w.Body.String(), "12345") {
			t.Fatal("bad session read incoming identity", w.Code)
		}
	}
	s.Authorize = func(context.Context, string, string) bool { return false }
	w := httptest.NewRecorder()
	s.ServeHTTP(w, request("/events", strings.Repeat("a", 32)))
	if w.Code != 401 {
		t.Fatal(w.Code)
	}
	for _, path := range []string{"/other", "/events?token=secret", "/events?slot=1"} {
		w := httptest.NewRecorder()
		s.ServeHTTP(w, request(path, strings.Repeat("a", 32)))
		if w.Code != 400 {
			t.Fatal(path, w.Code)
		}
	}
}

func TestCrossOriginStreamIsRejected(t *testing.T) {
	s, _ := fixture(t)
	r := request("/events", strings.Repeat("a", 32))
	r.Header.Set("Origin", "https://attacker.example")
	r.Header.Set("X-E5-SIP-Host", "router.lan")
	r.Header.Set("X-E5-SIP-HTTPS", "1")
	w := httptest.NewRecorder()
	s.ServeHTTP(w, r)
	if w.Code != 403 {
		t.Fatal(w.Code)
	}
}

func nextEvent(t *testing.T, reader *bufio.Reader) (string, json.RawMessage) {
	t.Helper()
	name, data := "", ""
	for {
		line, err := reader.ReadString('\n')
		if err != nil {
			t.Fatal(err)
		}
		line = strings.TrimSpace(line)
		if line == "" {
			return name, json.RawMessage(data)
		}
		if strings.HasPrefix(line, "event: ") {
			name = strings.TrimPrefix(line, "event: ")
		}
		if strings.HasPrefix(line, "data: ") {
			data += strings.TrimPrefix(line, "data: ")
		}
	}
}

func TestSSEPublishesExistingBothSlotEventsAndExpiresWithSession(t *testing.T) {
	s, g := fixture(t)
	book, err := phonebook.Open(filepath.Join(t.TempDir(), "phonebook.json"))
	if err != nil {
		t.Fatal(err)
	}
	if _, err = book.Save(phonebook.Contact{Name: "Local contact", Number: "12345"}); err != nil {
		t.Fatal(err)
	}
	g.Phonebook = book
	var names atomic.Bool
	var live atomic.Bool
	live.Store(true)
	s.SessionCheckInterval = 5 * time.Millisecond
	s.Authorize = func(_ context.Context, _ string, method string) bool {
		return live.Load() && (method == "incoming_events" || method == "contacts_lookup" && names.Load())
	}
	var activated atomic.Int32
	s.Activate = func() { activated.Add(1) }
	server := httptest.NewServer(s)
	defer server.Close()
	r, _ := http.NewRequest("GET", server.URL+"/events", nil)
	r.Header.Set("Authorization", "Bearer "+strings.Repeat("a", 32))
	client := &http.Client{Timeout: 2 * time.Second}
	res, err := client.Do(r)
	if err != nil {
		t.Fatal(err)
	}
	defer res.Body.Close()
	if res.StatusCode != 200 || res.Header.Get("Content-Type") != "text/event-stream" {
		t.Fatal(res.StatusCode)
	}
	reader := bufio.NewReader(res.Body)
	name, raw := nextEvent(t, reader)
	var state State
	if json.Unmarshal(raw, &state) != nil || name != "incoming" || len(state.Calls) != 2 || state.CanAnswer || state.CanReject {
		t.Fatal(name, string(raw))
	}
	if state.Calls[0].Slot != 0 || state.Calls[1].Slot != 1 || activated.Load() != 1 {
		t.Fatal(state)
	}
	if state.Calls[0].Name != "" {
		t.Fatal("contact name bypassed its ACL")
	}
	names.Store(true)
	zero := 0
	g.ObserveCalls(e5.Snapshot{ObserverReady: true, Calls: []e5.Call{{ID: "incoming-zero", Card: &zero, Direction: "incoming", State: "ringing-in", Number: "sip:12345@fixture.invalid"}}})
	for {
		name, raw = nextEvent(t, reader)
		if name == "incoming" {
			break
		}
	}
	if json.Unmarshal(raw, &state) != nil || len(state.Calls) != 1 || state.Calls[0].Name != "Local contact" || state.Calls[0].Number != "sip:12345@fixture.invalid" {
		t.Fatal("name enrichment lost canonical matching or original number", string(raw))
	}
	g.ObserveCalls(e5.Snapshot{ObserverReady: true})
	for {
		name, raw = nextEvent(t, reader)
		if name == "incoming" {
			break
		}
	}
	if json.Unmarshal(raw, &state) != nil || len(state.Calls) != 0 {
		t.Fatal("hangup did not clear the global notification")
	}
	live.Store(false)
	for {
		name, _ = nextEvent(t, reader)
		if name == "expired" {
			break
		}
	}
	if _, err = io.ReadAll(reader); err != nil {
		t.Fatal(err)
	}
}

func TestAnswerTicketsAreSingleUseCallPinnedAndExpire(t *testing.T) {
	s, g := fixture(t)
	now := time.Now()
	s.Now = func() time.Time { return now }
	if _, err := s.Prepare("incoming-zero", 1); err == nil {
		t.Fatal("cross-slot answer link")
	}
	if _, err := s.Prepare("outgoing", 0); err == nil {
		t.Fatal("outgoing answer link")
	}
	value, err := s.Prepare("incoming-one", 1)
	if err != nil {
		t.Fatal(err)
	}
	ticket := value["ticket"].(string)
	if len(ticket) != 64 {
		t.Fatal("weak ticket")
	}
	taken, err := s.Take(ticket)
	if err != nil || taken["id"] != "incoming-one" || taken["slot"] != 1 {
		t.Fatal(taken, err)
	}
	if _, err = s.Take(ticket); err == nil {
		t.Fatal("answer link replay")
	}
	value, _ = s.Prepare("incoming-one", 1)
	now = now.Add(91 * time.Second)
	if _, err = s.Take(value["ticket"].(string)); err == nil {
		t.Fatal("expired answer link")
	}
	value, _ = s.Prepare("incoming-one", 1)
	g.ObserveCalls(e5.Snapshot{ObserverReady: true})
	if _, err = s.Take(value["ticket"].(string)); err == nil {
		t.Fatal("ended call was accepted")
	}
	if _, err = s.Take(strings.Repeat("a", 64)); err == nil {
		t.Fatal("forged link was accepted")
	}
}

func TestAnswerTicketStorageIsBounded(t *testing.T) {
	s, _ := fixture(t)
	now := time.Now()
	s.Now = func() time.Time { return now }
	for i := 0; i < 32; i++ {
		if _, err := s.Prepare("incoming-zero", 0); err != nil {
			t.Fatal(err)
		}
	}
	if _, err := s.Prepare("incoming-zero", 0); err == nil {
		t.Fatal("unbounded link store")
	}
	now = now.Add(91 * time.Second)
	if _, err := s.Prepare("incoming-zero", 0); err != nil {
		t.Fatal("expired links not reclaimed", err)
	}
}

func TestRPCSessionAuthorizationDoesNotInvokeUbusForInvalidIDs(t *testing.T) {
	for _, value := range []string{"", strings.Repeat("0", 32), "'; reboot; '", strings.Repeat("a", 100)} {
		if SessionAccess(context.Background(), value, "incoming_events") {
			t.Fatal("bad session authorized")
		}
	}
}
