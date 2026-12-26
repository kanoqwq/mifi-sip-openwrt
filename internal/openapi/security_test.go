package openapi

import (
	"bytes"
	"encoding/json"
	"fmt"
	"io"
	"net/http/httptest"
	"strings"
	"sync"
	"sync/atomic"
	"testing"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/mailbox"
)

func TestWriteOnlyMetadataPatchDoesNotReadExistingPrivateEntry(t *testing.T) {
	for _, recorded := range []bool{false, true} {
		t.Run(map[bool]string{false: "voicemail", true: "recording"}[recorded], func(t *testing.T) {
			s, _ := apiFixture(t)
			store, kind := s.store(recorded)
			rec, err := store.Begin(1, "private-number-fixture", 5)
			if err != nil {
				t.Fatal(err)
			}
			if err = rec.Write(make([]int16, 8000)); err != nil {
				t.Fatal(err)
			}
			if err = rec.Finish(""); err != nil {
				t.Fatal(err)
			}
			if err = store.Edit(rec.ID, "private-title-fixture", "private-note-fixture", false); err != nil {
				t.Fatal(err)
			}
			_, token := makeToken(t, s, []string{kind + ".write"}, []int{1})
			path := "/v1/recordings/" + rec.ID
			if !recorded {
				path = "/v1/mailbox/messages/" + rec.ID
			}
			w := apiRequest(t, s, token, "PATCH", path, map[string]any{"read": true})
			if w.Code != 200 {
				t.Fatal(w.Code, w.Body.String())
			}
			if strings.Contains(w.Body.String(), "private-") {
				t.Fatal("write-only key read private fields", w.Body.String())
			}
		})
	}
}

func TestRevocationsDuringSlowOwnerRefreshAreNotLost(t *testing.T) {
	var armed atomic.Bool
	entered, release := make(chan struct{}), make(chan struct{})
	var unblock sync.Once
	defer unblock.Do(func() { close(release) })
	s, _ := apiFixtureWithSlotsCallback(t, func() error {
		if armed.CompareAndSwap(true, false) {
			close(entered)
			<-release
		}
		return nil
	})
	first, one := makeToken(t, s, []string{"mailbox.write"}, []int{0})
	second, two := makeToken(t, s, []string{"mailbox.write"}, []int{1})
	for slot, token := range []string{one, two} {
		w := apiRequest(t, s, token, "POST", fmt.Sprintf("/v1/mailbox/greetings/%d/uploads", slot), nil)
		if w.Code != 201 {
			t.Fatal(w.Code, w.Body.String())
		}
	}
	armed.Store(true)
	if err := s.Keys.Update(first.ID, false); err != nil {
		t.Fatal(err)
	}
	select {
	case <-entered:
	case <-time.After(time.Second):
		t.Fatal("callback did not start")
	}
	if err := s.Keys.Update(second.ID, false); err != nil {
		t.Fatal(err)
	}
	unblock.Do(func() { close(release) })
	deadline := time.Now().Add(time.Second)
	for time.Now().Before(deadline) {
		s.mu.Lock()
		n := len(s.uploads)
		s.mu.Unlock()
		if n == 0 {
			return
		}
		time.Sleep(time.Millisecond)
	}
	t.Fatal("second revocation was lost while owner callback was running")
}

type revokeOnRead struct {
	io.Reader
	once   sync.Once
	revoke func()
}

func (r *revokeOnRead) Read(p []byte) (int, error) { r.once.Do(r.revoke); return r.Reader.Read(p) }

func TestRevokedKeyCannotCommitAfterDelayedRequestBody(t *testing.T) {
	s, _ := apiFixture(t)
	key, token := makeToken(t, s, []string{"mailbox.write"}, []int{1})
	settings := mailbox.Defaults().Slots[1]
	settings.GreetingDelayMS = 812
	data, _ := json.Marshal(settings)
	body := &revokeOnRead{Reader: bytes.NewReader(data), revoke: func() {
		if err := s.Keys.Update(key.ID, false); err != nil {
			t.Fatal(err)
		}
	}}
	r := httptest.NewRequest("PUT", "/v1/mailbox/settings/1", body)
	r.Header.Set("X-E5-SIP-HTTPS", "1")
	r.Header.Set("Authorization", "Bearer "+token)
	r.Header.Set("Content-Type", "application/json")
	w := httptest.NewRecorder()
	s.Handler().ServeHTTP(w, r)
	if w.Code != 401 && w.Code != 403 {
		t.Fatal("revoked request was committed", w.Code, w.Body.String())
	}
	got, err := s.Mailbox.Settings()
	if err != nil || got.Slots[1].GreetingDelayMS != 500 {
		t.Fatal("revoked key changed settings", got, err)
	}
}
