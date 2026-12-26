package gateway

import (
	"context"
	"encoding/json"
	"fmt"
	"path/filepath"
	"strings"
	"sync"
	"testing"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/pro"
	"github.com/kanoqwq/e5-sip-gateway/internal/sip"
)

// Replay the actual owner reply transition through the real Pro parser,
// ownership tracker and SIP dialog, rather than feeding a fabricated snapshot.
func TestSIPProVoiceModeTransitionKeepsRingingAndCanCancel(t *testing.T) {
	s, _, stream, sent := callServer(t)
	var mu sync.Mutex
	present, mode, state, hangups := false, 0, 2, 0
	run := func(_ context.Context, args ...string) ([]byte, error) {
		if args[len(args)-1] == "status" {
			return []byte(`{"bridge":"connected","brokers":[{"dev":"/dev/stty_nr5","dir":"/run/pro-test","ready":true}]}`), nil
		}
		var request struct {
			Command string `json:"cmd"`
			Channel string `json:"channel"`
		}
		if err := json.Unmarshal([]byte(args[len(args)-1]), &request); err != nil {
			return nil, err
		}
		if request.Channel != "/run/pro-test" || !strings.HasPrefix(request.Command, "AT+SPACTCARD=1;") {
			return nil, fmt.Errorf("call escaped its original slot/owner")
		}
		mu.Lock()
		defer mu.Unlock()
		reply := "OK"
		switch strings.TrimPrefix(request.Command, "AT+SPACTCARD=1;") {
		case "D12345;":
			present = true
		case "+CLCC":
			if present {
				reply = fmt.Sprintf("+CLCC: 1,0,%d,%d,0,\"12345\",129,\"\",0,0\nOK", state, mode)
			}
		case "+CHUP":
			present = false
			hangups++
		default:
			return nil, fmt.Errorf("unexpected call command")
		}
		return json.Marshal(map[string]any{"ok": 1, "reply": reply})
	}
	owner := pro.Owner{Run: run, RunClient: func(ctx context.Context, env []string, args ...string) ([]byte, error) {
		dir := ""
		for _, value := range env {
			if strings.HasPrefix(value, "MU300_AT_DIR=") {
				dir = strings.TrimPrefix(value, "MU300_AT_DIR=")
			}
		}
		request, _ := json.Marshal(map[string]any{"cmd": args[len(args)-1], "channel": dir})
		raw, err := run(ctx, string(request))
		if err != nil {
			return nil, err
		}
		var reply struct {
			Reply string `json:"reply"`
		}
		if err := json.Unmarshal(raw, &reply); err != nil {
			return nil, err
		}
		return []byte(reply.Reply), nil
	}}
	root := t.TempDir()
	// This fixture owns persistent backend files. Drain the asynchronous hangup
	// before TempDir's cleanup, not just before callServer's older cleanup hook.
	t.Cleanup(func() {
		s.Close()
		ctx, cancel := context.WithTimeout(context.Background(), 2*time.Second)
		defer cancel()
		if err := s.Wait(ctx); err != nil {
			t.Error(err)
		}
	})
	backend, err := pro.NewBackend(owner, filepath.Join(root, "voice.json"), filepath.Join(root, "owned.json"), []int{1})
	if err != nil {
		t.Fatal(err)
	}
	backend.SetStreamReady(true)
	s.Calls = backend
	m := invite(t, s)
	if response := parsed(t, s.Handle(m.Bytes(), "127.0.0.1:29000", "udp")); response.Status != 100 {
		t.Fatal(response.Status)
	}
	ringing := sentMessage(t, sent, func(m *sip.Message) bool { return m.Status == 180 })
	for _, next := range [][2]int{{2, 0}, {2, 3}, {3, 3}} {
		mu.Lock()
		state, mode = next[0], next[1]
		mu.Unlock()
		if err := backend.Refresh(context.Background()); err != nil {
			t.Fatal(err)
		}
		snapshot, err := backend.Snapshot()
		if err != nil {
			t.Fatal(err)
		}
		s.ObserveCalls(snapshot)
		s.mu.Lock()
		alive := s.call != nil && !s.call.closed && !s.call.answered
		s.mu.Unlock()
		if !alive {
			t.Fatal("mode 0 -> 3 made SIP report unavailable while cellular kept ringing")
		}
	}
	cancel := dialogRequest(t, m, ringing, "CANCEL", m.CSeqNumber())
	cancel.Set("Via", m.Get("Via"))
	if response := parsed(t, s.Handle(cancel.Bytes(), "127.0.0.1:29000", "udp")); response.Status != 200 {
		t.Fatal(response.Status)
	}
	sentMessage(t, sent, func(m *sip.Message) bool { return m.Status == 487 })
	until(t, func() bool { mu.Lock(); defer mu.Unlock(); return hangups == 1 && !present })
	until(t, func() bool { stream.mu.Lock(); defer stream.mu.Unlock(); return stream.closed == 1 })
}
