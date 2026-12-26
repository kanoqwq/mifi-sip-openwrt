package pro

import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"testing"
)

type modemFixture struct {
	calls         [2][]Call
	commands      []string
	failSIM       int
	answerNumber  string
	callMode      int
	busyAnswer    bool
	answerPending bool
	answerError   error
}

func (m *modemFixture) run(ctx context.Context, args ...string) ([]byte, error) {
	if args[len(args)-1] == "status" {
		return []byte(testOwnerStatus), nil
	}
	var r struct {
		Command string `json:"cmd"`
		Channel string `json:"channel"`
	}
	if json.Unmarshal([]byte(args[len(args)-1]), &r) != nil {
		return nil, errors.New("invalid fixture owner request")
	}
	m.commands = append(m.commands, r.Command)
	if !strings.HasPrefix(r.Command, "AT+SPACTCARD=") {
		return nil, errors.New("no explicit SIM")
	}
	simText, body, ok := strings.Cut(strings.TrimPrefix(r.Command, "AT+SPACTCARD="), ";")
	sim, e := strconv.Atoi(simText)
	if e != nil || sim > 1 || !ok {
		return nil, errors.New("bad fixture SIM")
	}
	if r.Channel != []string{"/run/native-bank-zero", "/run/native-bank-one"}[sim] {
		return []byte(`{"ok":1,"reply":"ERROR"}`), nil
	}
	reply := "OK"
	if sim == m.failSIM {
		return []byte(`{"ok":0,"reply":"ERROR"}`), nil
	}
	if body == "A" && m.busyAnswer {
		return []byte(`{"ok":0,"busy":1}`), nil // rejected before enqueue / no ATA sent
	}
	if body == "A" && m.answerError != nil {
		return nil, m.answerError
	}
	switch {
	case body == "+CLCC":
		var rows []string
		for _, c := range m.calls[sim] {
			state := map[string]int{"active": 0, "held": 1, "dialing": 2, "ringing-out": 3, "ringing-in": 4, "waiting": 5}[c.State]
			dir := 0
			if c.Direction == "incoming" {
				dir = 1
			}
			rows = append(rows, fmt.Sprintf("+CLCC: %d,%d,%d,%d,0,%q,129", c.Index, dir, state, m.callMode, c.Number))
		}
		reply = strings.Join(append(rows, "OK"), "\n")
	case strings.HasPrefix(body, "D"):
		m.calls[sim] = []Call{{Index: 1, SIM: sim, Direction: "outgoing", State: "active", Number: strings.TrimSuffix(body[1:], ";")}}
	case body == "A":
		if !m.answerPending {
			m.calls[sim][0].State = "active"
		}
		if m.answerNumber != "" {
			m.calls[sim][0].Number = m.answerNumber
		}
	case body == "+CHUP":
		m.calls[sim] = nil
	case strings.HasPrefix(body, "+VTS="):
	default:
		return nil, fmt.Errorf("unexpected command %s", body)
	}
	return json.Marshal(map[string]any{"ok": 1, "reply": reply})
}

func fixtureBackend(t *testing.T, m *modemFixture) *Backend {
	t.Helper()
	dir := t.TempDir()
	b, err := NewBackend(Owner{Run: m.run, RunClient: m.client}, filepath.Join(dir, "voice.json"), filepath.Join(dir, "owned.json"), []int{0, 1})
	if err != nil {
		t.Fatal(err)
	}
	b.SetStreamReady(true)
	return b
}

func (m *modemFixture) client(ctx context.Context, env []string, args ...string) ([]byte, error) {
	dir := ""
	for _, v := range env {
		if strings.HasPrefix(v, "MU300_AT_DIR=") {
			dir = strings.TrimPrefix(v, "MU300_AT_DIR=")
		}
	}
	request, _ := json.Marshal(map[string]any{"cmd": args[len(args)-1], "channel": dir})
	raw, err := m.run(ctx, string(request))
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
}

func TestProSIMPinnedDialHangupAndDTMF(t *testing.T) {
	m := &modemFixture{failSIM: -1}
	b := fixtureBackend(t, m)
	ctx := context.Background()
	id, err := b.Dial(ctx, "12345", 1)
	if err != nil {
		t.Fatal(err)
	}
	s, err := b.Snapshot()
	if err != nil || len(s.Calls) != 1 || s.Calls[0].ID != id || *s.Calls[0].Card != 1 || !s.RequiresAudioStart || s.AudioActive {
		t.Fatal("wrong logical SIM or fabricated audio owner", s, err)
	}
	if err = b.DTMF(ctx, id, "#"); err != nil {
		t.Fatal(err)
	}
	if err = b.Action(ctx, id, "hangup"); err != nil {
		t.Fatal(err)
	}
	if _, err = os.Stat(b.JournalPath); !os.IsNotExist(err) {
		t.Fatal("completed call retained recovery record")
	}
	for _, command := range m.commands {
		if !strings.HasSuffix(command, ";+CLCC") && !strings.HasPrefix(command, "AT+SPACTCARD=1;") {
			t.Fatal("call control crossed SIM", command)
		}
	}
	if _, err = b.Dial(ctx, "54321", 0); err != nil {
		t.Fatal("finished call blocked later calls", err)
	}
}

func TestCLCCIndexIsSIMScopedAndNeverReusedAcrossCalls(t *testing.T) {
	m := &modemFixture{failSIM: -1}
	m.calls[0] = []Call{{Index: 1, SIM: 0, Number: "12345", Direction: "incoming", State: "ringing-in"}}
	m.calls[1] = []Call{{Index: 1, SIM: 1, Number: "54321", Direction: "incoming", State: "ringing-in"}}
	b := fixtureBackend(t, m)
	ctx := context.Background()
	if err := b.Refresh(ctx); err != nil {
		t.Fatal(err)
	}
	s, _ := b.Snapshot()
	if len(s.Calls) != 2 || s.Calls[0].ID == s.Calls[1].ID {
		t.Fatal("two cards shared one call ID")
	}
	var old string
	for _, c := range s.Calls {
		if *c.Card == 0 {
			old = c.ID
		}
	}
	m.calls[0] = nil
	b.Refresh(ctx)
	m.calls[0] = []Call{{Index: 1, SIM: 0, Number: "12345", Direction: "incoming", State: "ringing-in"}}
	b.Refresh(ctx)
	if err := b.Action(ctx, old, "accept"); err == nil {
		t.Fatal("stale ID answered a subsequent call")
	}
}

func TestObserverFailureIsNotAnEmptySnapshotOrACommandRetry(t *testing.T) {
	m := &modemFixture{failSIM: -1}
	b := fixtureBackend(t, m)
	b.Refresh(context.Background())
	m.failSIM = 1
	before := len(m.commands)
	if err := b.Refresh(context.Background()); err == nil {
		t.Fatal("owner failure hidden")
	}
	if _, err := b.Snapshot(); err == nil {
		t.Fatal("unavailable owner became an empty call list")
	}
	if len(m.commands)-before != 2 {
		t.Fatal("background retries were introduced")
	}
}

func TestProDoesNotHangupAnUnownedOrAmbiguousCall(t *testing.T) {
	m := &modemFixture{failSIM: -1}
	b := fixtureBackend(t, m)
	ctx := context.Background()
	m.calls[1] = []Call{{Index: 1, SIM: 1, Number: "12345", Direction: "incoming", State: "ringing-in"}}
	b.Refresh(ctx)
	s, _ := b.Snapshot()
	id := s.Calls[0].ID
	if b.Action(ctx, id, "hangup") == nil {
		t.Fatal("hung up an unowned call")
	}
	if err := b.Action(ctx, id, "accept"); err != nil {
		t.Fatal(err)
	}
	m.calls[1] = append(m.calls[1], Call{Index: 2, SIM: 1, Number: "54321", Direction: "incoming", State: "ringing-in"})
	if b.Action(ctx, id, "hangup") == nil {
		t.Fatal("global CHUP on multiple calls")
	}
}

func TestRecoveryDoesNotAdoptReusedCLCCIndex(t *testing.T) {
	m := &modemFixture{failSIM: -1}
	b := fixtureBackend(t, m)
	if err := writeJSON(b.JournalPath, map[string]any{"id": "previous-process", "sim": 1}); err != nil {
		t.Fatal(err)
	}
	m.calls[1] = []Call{{Index: 1, SIM: 1, Number: "12345", Direction: "outgoing", State: "active"}}
	if b.Recover(context.Background()) == nil {
		t.Fatal("restart adopted arbitrary active call")
	}
	for _, cmd := range m.commands {
		if !strings.HasSuffix(cmd, ";+CLCC") {
			t.Fatal("recovery sent destructive command", cmd)
		}
	}
	m.calls[1] = nil
	if err := b.Recover(context.Background()); err != nil {
		t.Fatal("idle recovery did not clear stale intent", err)
	}
}

func TestDisabledAccountKeepsItsActiveCallButReleasesSIMAfterHangup(t *testing.T) {
	m := &modemFixture{failSIM: -1}
	b := fixtureBackend(t, m)
	ctx := context.Background()
	id, err := b.Dial(ctx, "12345", 1)
	if err != nil {
		t.Fatal(err)
	}
	if err = b.SetSIMs([]int{0}); err != nil {
		t.Fatal(err)
	}
	if err = b.Action(ctx, id, "hangup"); err != nil {
		t.Fatal("disabled account abandoned active call", err)
	}
	before := len(m.commands)
	if err = b.Refresh(ctx); err != nil {
		t.Fatal(err)
	}
	for _, cmd := range m.commands[before:] {
		if strings.HasPrefix(cmd, "AT+SPACTCARD=1;") {
			t.Fatal("finished disabled card still blocked observation", cmd)
		}
	}
}
