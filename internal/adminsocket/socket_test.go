package adminsocket

import (
	"context"
	"encoding/json"
	"os"
	"path/filepath"
	"testing"
	"time"
)

func TestPrivateSocketRoundTripAndErrors(t *testing.T) {
	directory, err := os.MkdirTemp("/tmp", "sip-admin-")
	if err != nil {
		t.Fatal(err)
	}
	defer os.RemoveAll(directory)
	path := filepath.Join(directory, "admin.sock")
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()
	stopped := make(chan error, 1)
	go func() {
		stopped <- Serve(ctx, path, func(_ context.Context, method string, data json.RawMessage) (any, error) {
			return map[string]any{"method": method, "data": data}, nil
		})
	}()
	deadline := time.Now().Add(time.Second)
	for time.Now().Before(deadline) {
		select {
		case e := <-stopped:
			t.Fatal("admin listener did not start", e)
		default:
		}
		if info, err := os.Stat(path); err == nil {
			if info.Mode().Perm() != 0600 {
				t.Fatal("public admin socket")
			}
			break
		}
		time.Sleep(time.Millisecond)
	}
	raw, err := Call(ctx, path, "fixture", json.RawMessage(`{"id":"test"}`))
	if err != nil {
		t.Fatal(err)
	}
	var response map[string]any
	if json.Unmarshal(raw, &response) != nil || response["method"] != "fixture" {
		t.Fatal(string(raw))
	}
	cancel()
	select {
	case err := <-stopped:
		if err != nil {
			t.Fatal(err)
		}
	case <-time.After(time.Second):
		t.Fatal("socket did not stop")
	}
	if _, err := Call(context.Background(), path, "fixture", json.RawMessage(`{}`)); err == nil {
		t.Fatal("offline daemon pretended success")
	}
}
func TestRefusesExistingRegularFile(t *testing.T) {
	path := filepath.Join(t.TempDir(), "owned")
	os.WriteFile(path, []byte("keep"), 0600)
	if err := Serve(context.Background(), path, nil); err == nil {
		t.Fatal("removed arbitrary file")
	}
	raw, _ := os.ReadFile(path)
	if string(raw) != "keep" {
		t.Fatal("file changed")
	}
}
