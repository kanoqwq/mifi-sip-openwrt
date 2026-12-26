package control

import (
	"context"
	"encoding/json"
	"os"
	"path/filepath"
	"testing"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/adminsocket"
	"github.com/kanoqwq/e5-sip-gateway/internal/config"
	"github.com/kanoqwq/e5-sip-gateway/internal/gateway"
	"github.com/kanoqwq/e5-sip-gateway/internal/mailbox"
	"github.com/kanoqwq/e5-sip-gateway/internal/panel"
)

func TestAuthenticatedRPCMetadataReachesStrictMailboxAPI(t *testing.T) {
	// Use the actual control -> socket -> panel chain, not a permissive RPC mock.
	dir, err := os.MkdirTemp("", "sip-rpc-")
	if err != nil {
		t.Fatal(err)
	}
	defer os.RemoveAll(dir)
	store := &mailbox.Store{Root: filepath.Join(dir, "mailbox")}
	if err = store.Init(); err != nil {
		t.Fatal(err)
	}
	g, err := gateway.New(config.Default())
	if err != nil {
		t.Fatal(err)
	}
	defer g.Close()
	api := &panel.Service{Store: store, Gateway: g, Controller: mailbox.NewController(g, store)}
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()
	path := filepath.Join(dir, "admin.sock")
	done := make(chan error, 1)
	go func() { done <- adminsocket.Serve(ctx, path, api.Invoke) }()
	defer func() {
		cancel()
		if err := <-done; err != nil {
			t.Error(err)
		}
	}()
	until := time.Now().Add(3 * time.Second)
	for {
		if _, err := os.Stat(path); err == nil {
			break
		}
		if time.Now().After(until) {
			t.Fatal("private API did not start")
		}
		time.Sleep(time.Millisecond)
	}
	s := Service{AdminPath: path}
	for _, raw := range []string{
		`{"search":"","offset":0}`,
		`{"search":"","offset":0,"ubus_rpc_session":"fixture-session"}`,
	} {
		result, err := s.Invoke("mailbox_list", json.RawMessage(raw))
		if err != nil {
			t.Fatal(err)
		}
		var value struct {
			OK    bool `json:"ok"`
			Total int  `json:"total"`
		}
		data, _ := json.Marshal(result)
		if json.Unmarshal(data, &value) != nil || !value.OK || value.Total != 0 {
			t.Fatal("mailbox result", string(data))
		}
	}
	if _, err = s.Invoke("mailbox_list", json.RawMessage(`{"search":"","offset":0,"unknown":true,"ubus_rpc_session":"fixture"}`)); err == nil {
		t.Fatal("unknown management parameter bypassed strict validation")
	}
}
