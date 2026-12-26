package notifications

import (
	"bufio"
	"context"
	"io"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

func TestCGIStreamsImmediatelyAndChecksRealSessionBoundary(t *testing.T) {
	s, _ := fixture(t)
	s.Authorize = func(_ context.Context, id, method string) bool {
		return id == strings.Repeat("a", 32) && method == "incoming_events"
	}
	root := t.TempDir()
	if err := os.Chmod(root, 0700); err != nil {
		t.Fatal(err)
	}
	socket := filepath.Join(root, "notifications.sock")
	ctx, cancel := context.WithCancel(context.Background())
	done := make(chan error, 1)
	go func() { done <- s.Serve(ctx, socket) }()
	defer func() {
		cancel()
		if err := <-done; err != nil {
			t.Error(err)
		}
	}()
	deadline := time.Now().Add(time.Second)
	for {
		if _, err := os.Stat(socket); err == nil {
			break
		}
		if time.Now().After(deadline) {
			t.Fatal("socket not ready")
		}
		time.Sleep(time.Millisecond)
	}
	for _, protocol := range []string{"on", ""} {
		env := map[string]string{"REQUEST_URI": URLPrefix, "REQUEST_METHOD": "GET", "HTTP_AUTHORIZATION": "Bearer " + strings.Repeat("a", 32), "HTTP_HOST": "router.lan", "HTTPS": protocol}
		callCtx, stop := context.WithCancel(context.Background())
		reader, writer := io.Pipe()
		finished := make(chan struct{})
		go func() {
			_ = CGI(callCtx, writer, func(key string) string { return env[key] }, socket)
			writer.Close()
			close(finished)
		}()
		lines := bufio.NewReader(reader)
		status, err := lines.ReadString('\n')
		if err != nil || !strings.Contains(status, "200 OK") {
			t.Fatal(status, err)
		}
		for {
			line, err := lines.ReadString('\n')
			if err != nil {
				t.Fatal(err)
			}
			if strings.TrimSpace(line) == "" {
				break
			}
		}
		name, data := nextEvent(t, lines)
		if name != "incoming" || !strings.Contains(string(data), "12345") {
			t.Fatal("SSE was buffered", name)
		}
		stop()
		reader.Close()
		<-finished
		// CGI returning only proves the client closed its socket. The server
		// releases the per-session stream asynchronously; wait for that real
		// boundary before opening the next protocol's stream with the same
		// session. Otherwise this test intermittently observes a valid 429.
		deadline := time.Now().Add(time.Second)
		for {
			s.mu.Lock()
			active := s.sessions[strings.Repeat("a", 32)]
			s.mu.Unlock()
			if !active {
				break
			}
			if time.Now().After(deadline) {
				t.Fatal("server did not release the closed CGI stream")
			}
			time.Sleep(time.Millisecond)
		}
	}
	var denied strings.Builder
	env := map[string]string{"REQUEST_URI": URLPrefix, "REQUEST_METHOD": "GET", "HTTP_HOST": "router.lan"}
	if err := CGI(ctx, &denied, func(key string) string { return env[key] }, socket); err != nil {
		t.Fatal(err)
	}
	if !strings.HasPrefix(denied.String(), "Status: 401 Unauthorized") || strings.Contains(denied.String(), "12345") {
		t.Fatal("unauthenticated CGI exposed caller")
	}
}
