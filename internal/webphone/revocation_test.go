package webphone

import (
	"context"
	"errors"
	"testing"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/config"
	"github.com/kanoqwq/e5-sip-gateway/internal/gateway"
	"github.com/kanoqwq/e5-sip-gateway/internal/media"
)

type readyPeer struct{}

func (readyPeer) Ready() error                                  { return nil }
func (readyPeer) Attach(context.Context, media.PCMStream) error { return nil }
func (readyPeer) Close()                                        {}

func TestRevocationOrShutdownBeforeDialIDReturnsCannotLeaveOrphanCall(t *testing.T) {
	for _, shutdown := range []bool{true, false} {
		t.Run(map[bool]string{true: "closed", false: "revoked"}[shutdown], func(t *testing.T) {
			cfg := config.Default()
			cfg.Enabled = true
			g, err := gateway.New(cfg)
			if err != nil {
				t.Fatal(err)
			}
			defer func() {
				g.Close()
				ctx, cancel := context.WithTimeout(context.Background(), time.Second)
				defer cancel()
				if err := g.Wait(ctx); err != nil {
					t.Fatal(err)
				}
			}()
			g.Calls = &calls{}
			g.Media = provider{&pcm{media.NewPCMSession()}}
			ctx, cancel := context.WithCancel(context.Background())
			defer cancel()
			manager := &Manager{Gateway: g, sessions: map[string]*Session{}}
			s := &Session{manager: manager, id: "fixture", owner: "api-fixture", ctx: ctx, cancel: cancel, slot: 1}
			manager.sessions[s.id] = s
			if shutdown {
				s.Shutdown()
			} else {
				s.policy = func(string) error { return errors.New("api_key_revoked") }
			}
			// Fixture gateway creates the dialog while the session is closing,
			// exactly before its returned ID is recorded by execute.
			id, err := g.LocalDial(s.owner, 1, "12345", readyPeer{})
			if err != nil {
				t.Fatal(err)
			}
			err = s.rememberCall(id)
			if err == nil {
				t.Fatal("closed/revoked command reported success")
			}
			if g.LocalSnapshot().Call != nil {
				t.Fatal("dialog outlived its revoked/closed session")
			}
			s.Shutdown()
		})
	}
}
