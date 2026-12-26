package panel

import (
	"context"
	"encoding/json"
	"os"
	"path/filepath"
	"testing"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/adminsocket"
	"github.com/kanoqwq/e5-sip-gateway/internal/control"
	"github.com/kanoqwq/e5-sip-gateway/internal/phonebook"
)

func TestPhonebookThroughRealManagementSocket(t *testing.T) {
	dir, err := os.MkdirTemp("/tmp", "sip-book-")
	if err != nil {
		t.Fatal(err)
	}
	defer os.RemoveAll(dir)
	store, err := phonebook.Open(filepath.Join(dir, "phonebook.json"))
	if err != nil {
		t.Fatal(err)
	}
	svc := &Service{Phonebook: store}
	socket := filepath.Join(dir, "admin.sock")
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()
	done := make(chan error, 1)
	go func() { done <- adminsocket.Serve(ctx, socket, svc.Invoke) }()
	deadline := time.Now().Add(time.Second)
	for time.Now().Before(deadline) {
		if _, err = os.Stat(socket); err == nil {
			break
		}
		time.Sleep(time.Millisecond)
	}
	rpc := control.Service{AdminPath: socket}
	invoke := func(method, raw string) map[string]any {
		t.Helper()
		value, err := rpc.Invoke(method, json.RawMessage(raw))
		if err != nil {
			t.Fatal(method, err)
		}
		var result map[string]any
		if err = json.Unmarshal(value.(json.RawMessage), &result); err != nil {
			t.Fatal(err)
		}
		return result
	}
	saved := invoke("contacts_save", `{"id":"","name":"Private fixture","number":"sip:+12345@fixture.test","note":"note","ubus_rpc_session":"fixture-session"}`)
	id := saved["contact"].(map[string]any)["id"].(string)
	if got := invoke("contacts_lookup", `{"number":"tel:+12345"}`); got["name"] != "Private fixture" {
		t.Fatal("lookup did not use the management owner", got)
	}
	if got := invoke("contacts_list", `{"search":"Private","offset":0}`); got["total"] != float64(1) {
		t.Fatal(got)
	}
	if _, err = rpc.Invoke("contacts_save", json.RawMessage(`{"name":"bad","number":"12345","extra":true}`)); err == nil {
		t.Fatal("unknown field accepted")
	}
	invoke("contacts_delete", `{"id":"`+id+`"}`)
	if got := invoke("contacts_list", `{"search":"","offset":0}`); got["total"] != float64(0) {
		t.Fatal(got)
	}
	if got := invoke("history_list", `{"search":"","offset":0}`); got["total"] != float64(0) {
		t.Fatal(got)
	}
	invoke("history_clear", `{}`)
	cancel()
	if err = <-done; err != nil {
		t.Fatal(err)
	}
}
