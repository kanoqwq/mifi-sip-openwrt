package main

import (
	"context"
	"errors"
	"net"
	"path/filepath"
	"strings"
	"sync"
	"testing"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/config"
	"github.com/kanoqwq/e5-sip-gateway/internal/gateway"
	"github.com/kanoqwq/e5-sip-gateway/internal/mailbox"
	"github.com/kanoqwq/e5-sip-gateway/internal/media"
	"github.com/kanoqwq/e5-sip-gateway/internal/pro"
)

type observationPCM struct{ *media.RTPSession }

func (*observationPCM) Start(context.Context) error { return nil }

type observationMedia struct{ stream *observationPCM }

func (observationMedia) Ready() error          { return nil }
func (observationMedia) RecordingReady() error { return nil }
func (m observationMedia) Reserve(context.Context, int, net.IP) (media.Stream, error) {
	return m.stream, nil
}
func (m observationMedia) ReservePCM(context.Context, int) (media.PCMStream, error) {
	return m.stream, nil
}

// Exercise the production event-forwarding function, not a directly injected
// unavailable snapshot. Losing this failure used to leave the mailbox/UI on
// the old Ready=true ringing observation even after the owner invalidated it.
func TestFailedProObservationRevokesStaleSIM2Readiness(t *testing.T) {
	var mu sync.Mutex
	fail := false
	var commands []string
	owner := pro.Owner{Run: func(_ context.Context, args ...string) ([]byte, error) {
		if args[len(args)-1] == "status" {
			return []byte(`{"bridge":"connected","brokers":[{"dev":"/dev/stty_nr5","dir":"/run/test-one","ready":true}]}`), nil
		}
		return nil, errors.New("observation attempted a nonblocking control operation")
	}, RunClient: func(_ context.Context, _ []string, args ...string) ([]byte, error) {
		command := args[len(args)-1]
		mu.Lock()
		defer mu.Unlock()
		commands = append(commands, command)
		if fail {
			return nil, pro.ErrOwnerBusy
		}
		if command != "AT+SPACTCARD=1;+CLCC" {
			return nil, errors.New("unexpected radio/call mutation")
		}
		return []byte("+CLCC: 1,1,4,0,0,\"12345\",129\nOK"), nil
	}}
	root := t.TempDir()
	b, err := pro.NewBackend(owner, filepath.Join(root, "voice.json"), "", []int{1})
	if err != nil {
		t.Fatal(err)
	}
	b.SetStreamReady(true)
	cfg := config.Default()
	cfg.Enabled = true
	g, err := gateway.New(cfg)
	if err != nil {
		t.Fatal(err)
	}
	g.Calls = b
	g.Media = observationMedia{&observationPCM{media.NewPCMSession()}}
	store := &mailbox.Store{Root: filepath.Join(root, "mailbox")}
	if err := store.Init(); err != nil {
		t.Fatal(err)
	}
	settings := mailbox.Defaults()
	settings.Slots[1] = mailbox.SlotSettings{Enabled: true, Delay: 1, RingBudget: 10, MaxSeconds: 5}
	if err := store.SaveSettings(settings); err != nil {
		t.Fatal(err)
	}
	ctx, cancel := context.WithCancel(context.Background())
	t.Cleanup(func() {
		cancel()
		g.Close()
		drain, stop := context.WithTimeout(context.Background(), time.Second)
		defer stop()
		if err := g.Wait(drain); err != nil {
			t.Error(err)
		}
	})
	go mailbox.NewController(g, store).Run(ctx)
	if err := b.Refresh(ctx); err != nil {
		t.Fatal(err)
	}
	observeCallChange(g, b)
	if s := g.LocalSnapshot(); !s.Ready || len(s.Calls) != 1 || *s.Calls[0].Card != 1 {
		t.Fatal("SIM2 did not enter ringing observation")
	}
	time.Sleep(50 * time.Millisecond)
	mu.Lock()
	fail = true
	mu.Unlock()
	if err := b.Refresh(ctx); !errors.Is(err, pro.ErrOwnerBusy) {
		t.Fatal("fixture did not reproduce admission busy", err)
	}
	observeCallChange(g, b)
	if g.LocalSnapshot().Ready {
		t.Fatal("failed owner observation left stale Ready=true in the gateway")
	}
	time.Sleep(1100 * time.Millisecond)
	rows, err := store.List()
	if err != nil || len(rows) != 0 {
		t.Fatal("stale mailbox timer attempted to accept the unobserved call", rows, err)
	}
	mu.Lock()
	defer mu.Unlock()
	if len(commands) != 2 || strings.Join(commands, "|") != "AT+SPACTCARD=1;+CLCC|AT+SPACTCARD=1;+CLCC" {
		t.Fatal("failure triggered an AT retry or call/radio action", commands)
	}
}
