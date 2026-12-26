package pro

import (
	"context"
	"errors"
	"os"
	"strings"
	"testing"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/config"
	"github.com/kanoqwq/e5-sip-gateway/internal/gateway"
	"github.com/kanoqwq/e5-sip-gateway/internal/media"
)

type answerPeer struct{}

func (answerPeer) Ready() error                                  { return nil }
func (answerPeer) Attach(context.Context, media.PCMStream) error { return nil }
func (answerPeer) Close()                                        {}

// Replay a refused ATA admission through the real gateway error cleanup. The
// user/voicemail attempted an answer, not a rejection of the still-ringing call.
func TestBusyBeforeAnswerCannotBecomeAutomaticCHUP(t *testing.T) {
	m := &modemFixture{failSIM: -1, busyAnswer: true}
	m.calls[1] = []Call{{Index: 1, SIM: 1, Number: "12345", Direction: "incoming", State: "ringing-in"}}
	b := fixtureBackend(t, m)
	if err := b.Refresh(context.Background()); err != nil {
		t.Fatal(err)
	}
	snapshot, _ := b.Snapshot()
	id := snapshot.Calls[0].ID
	cfg := config.Default()
	cfg.Enabled = true
	g, err := gateway.New(cfg)
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(g.Close)
	g.Calls = b
	g.Media = voicemailMedia{&voicemailPCM{media.NewPCMSession()}}
	if _, err := g.LocalAccept("web", id, 1, answerPeer{}); err != nil {
		t.Fatal(err)
	}
	deadline := time.Now().Add(2 * time.Second)
	for g.LocalSnapshot().Call != nil && time.Now().Before(deadline) {
		time.Sleep(time.Millisecond)
	}
	if g.LocalSnapshot().Call != nil {
		t.Fatal("answer failure did not finish local media cleanup")
	}
	g.Close() // stop the gateway's unrelated lifetime workers before draining
	ctx, cancel := context.WithTimeout(context.Background(), time.Second)
	defer cancel()
	if err := g.Wait(ctx); err != nil {
		t.Fatal(err)
	}
	for _, command := range m.commands {
		if strings.HasSuffix(command, ";+CHUP") {
			t.Fatal("a busy, unsubmitted ATA was converted into a cellular rejection")
		}
	}
	snapshot, err = b.Snapshot()
	if err != nil || len(snapshot.Calls) != 1 || snapshot.Calls[0].ID != id || snapshot.Calls[0].State != "ringing-in" {
		t.Fatal("failed answer destroyed the incoming call", snapshot, err)
	}
	b.mu.Lock()
	defer b.mu.Unlock()
	if b.owned != "" {
		t.Fatal("unsent answer retained call ownership")
	}
}

func TestBusyAnswerDoesNotDiscardAnEarlierAcceptedOrAmbiguousClaim(t *testing.T) {
	for _, priorAccepted := range []bool{false, true} {
		m := &modemFixture{failSIM: -1, answerPending: true}
		m.calls[1] = []Call{{Index: 1, SIM: 1, Number: "12345", Direction: "incoming", State: "ringing-in"}}
		b := fixtureBackend(t, m)
		ctx := context.Background()
		if err := b.Refresh(ctx); err != nil {
			t.Fatal(err)
		}
		snapshot, _ := b.Snapshot()
		id := snapshot.Calls[0].ID
		if priorAccepted {
			if err := b.Action(ctx, id, "accept"); err != nil {
				t.Fatal(err)
			}
			m.busyAnswer = true
		} else {
			m.answerError = context.DeadlineExceeded
		}
		err := b.Action(ctx, id, "accept")
		want := ErrOwnerUnavailable
		if priorAccepted {
			want = ErrOwnerBusy
		}
		if !errors.Is(err, want) {
			t.Fatal("wrong failure classification", err)
		}
		b.mu.Lock()
		owned := b.owned
		b.mu.Unlock()
		if owned != id {
			t.Fatal("an accepted/ambiguous operation lost recovery ownership")
		}
		if _, err := os.Stat(b.JournalPath); err != nil {
			t.Fatal("recovery intent was removed", err)
		}
	}
}
