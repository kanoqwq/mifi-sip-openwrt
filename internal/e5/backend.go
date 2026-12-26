package e5

import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"os/exec"
	"regexp"
	"strings"
	"time"
)

type Call struct {
	ID        string `json:"id"`
	Path      string `json:"path"`
	State     string `json:"state"`
	Direction string `json:"direction"`
	Card      *int   `json:"card"`
	Number    string `json:"number,omitempty"`
}
type Snapshot struct {
	Available          bool    `json:"available"`
	AudioActive        bool    `json:"active"`
	RequiresAudioStart bool    `json:"requires_audio_start,omitempty"`
	ObserverReady      bool    `json:"observer_ready"`
	Updated            float64 `json:"updated"`
	Calls              []Call  `json:"calls"`
}
type Backend struct {
	StatusPath string
	Run        func(context.Context, ...string) ([]byte, error)
	RunSMS     func(context.Context, ...string) ([]byte, error)
	Journal    *CallJournal
}

func ReadSnapshot(path string, now time.Time) (Snapshot, error) {
	f, err := os.Open(path)
	if err != nil {
		return Snapshot{}, errors.New("voice_service_unavailable")
	}
	defer f.Close()
	var s Snapshot
	if err := json.NewDecoder(io.LimitReader(f, 1024*1024)).Decode(&s); err != nil {
		return s, errors.New("invalid_voice_snapshot")
	}
	age := float64(now.UnixNano())/1e9 - s.Updated
	if !s.ObserverReady || age < -5 || age > 15 {
		return s, errors.New("voice_snapshot_stale")
	}
	return s, nil
}
func (b Backend) Snapshot() (Snapshot, error) { return ReadSnapshot(b.StatusPath, time.Now()) }
func (b Backend) command(ctx context.Context, args ...string) ([]byte, error) {
	ctx, cancel := context.WithTimeout(ctx, 18*time.Second)
	defer cancel()
	if b.Run != nil {
		return b.Run(ctx, args...)
	}
	return exec.CommandContext(ctx, "mmcli", args...).CombinedOutput()
}

var numberPattern = regexp.MustCompile(`^\+?[0-9]{3,32}$`)
var pathPattern = regexp.MustCompile(`/org/freedesktop/ModemManager1/Call/([0-9]+)`)
var idPattern = regexp.MustCompile(`^[0-9]+$`)

func (b Backend) Dial(ctx context.Context, number string, sim int) (string, error) {
	if !numberPattern.MatchString(number) || sim < 0 || sim > 1 {
		return "", errors.New("invalid_call_target")
	}
	if err := b.Recover(ctx); err != nil {
		return "", err
	}
	s, err := b.Snapshot()
	if err != nil {
		return "", err
	}
	for _, c := range s.Calls {
		if c.State != "terminated" {
			return "", errors.New("cellular_call_busy")
		}
	}
	raw, err := b.command(ctx, "-m", "any", "--timeout=5", "--voice-create-call="+fmt.Sprintf("number=%s,sim-slot=%d", number, sim+1))
	if err != nil {
		return "", errors.New("create_call_failed")
	}
	match := pathPattern.FindSubmatch(raw)
	if len(match) != 2 {
		return "", errors.New("call_id_missing")
	}
	id := string(match[1])
	if b.Journal != nil {
		if err = b.Journal.Claim(ctx, id, number, sim); err != nil {
			return id, err
		}
	}
	_, err = b.command(ctx, "--timeout=15", "-o", id, "--start")
	if err != nil {
		return id, errors.New("start_call_result_unknown")
	}
	return id, nil
}
func (b Backend) Release(id string) error {
	if b.Journal != nil {
		return b.Journal.Clear(id)
	}
	return nil
}
func (b Backend) Action(ctx context.Context, id, action string) error {
	if !idPattern.MatchString(id) {
		return errors.New("invalid_call_id")
	}
	if action != "accept" && action != "hangup" {
		return errors.New("invalid_call_action")
	}
	if action == "accept" && b.Journal != nil {
		snapshot, e := b.Snapshot()
		if e != nil {
			return e
		}
		found := false
		for _, call := range snapshot.Calls {
			if call.ID == id && call.Card != nil {
				if e = b.Journal.Claim(ctx, id, call.Number, *call.Card); e != nil {
					return e
				}
				found = true
				break
			}
		}
		if !found {
			return errors.New("call_id_missing")
		}
	}
	_, err := b.command(ctx, "--timeout=15", "-o", id, "--"+action)
	if err != nil {
		return errors.New("call_action_failed")
	}
	if action == "hangup" && b.Journal != nil {
		if err = b.Journal.Clear(id); err != nil {
			return err
		}
	}
	return nil
}
func (b Backend) DTMF(ctx context.Context, id, tone string) error {
	if !idPattern.MatchString(id) || len(tone) != 1 || !strings.Contains("0123456789*#", tone) {
		return errors.New("invalid_dtmf")
	}
	_, err := b.command(ctx, "--timeout=5", "-o", id, "--send-dtmf="+tone)
	if err != nil {
		return errors.New("dtmf_failed")
	}
	return nil
}

func (b Backend) RejectIncoming(ctx context.Context, id string, slot int) error {
	if !idPattern.MatchString(id) || slot < 0 || slot > 1 {
		return errors.New("invalid_call_target")
	}
	snapshot, err := b.Snapshot()
	if err != nil {
		return err
	}
	if !snapshot.ObserverReady {
		return errors.New("call_no_longer_ringing")
	}
	for _, call := range snapshot.Calls {
		if call.ID == id && call.Card != nil && *call.Card == slot && call.Direction == "incoming" && (call.State == "ringing-in" || call.State == "waiting") {
			return b.Action(ctx, id, "hangup")
		}
	}
	return errors.New("call_no_longer_ringing")
}
