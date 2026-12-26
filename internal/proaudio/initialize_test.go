package proaudio

import (
	"context"
	"errors"
	"os"
	"path/filepath"
	"testing"
)

type attachProbe struct {
	calls  int
	err    error
	cancel context.CancelFunc
}

func (d *attachProbe) Attach() error {
	d.calls++
	if d.cancel != nil {
		d.cancel()
	}
	return d.err
}

func TestInitUsesOnlyConfirmedNativeExchange(t *testing.T) {
	for _, failure := range []string{"", "unresponsive", "cancel before", "cancel during"} {
		t.Run(failure, func(t *testing.T) {
			ctx, cancel := context.WithCancel(context.Background())
			defer cancel()
			d := &attachProbe{}
			switch failure {
			case "unresponsive":
				d.err = errors.New("native exchange timeout")
			case "cancel before":
				cancel()
			case "cancel during":
				d.cancel = cancel
			}
			r, err := InitDSP(ctx, d)
			if failure == "" {
				if err != nil || !r.InitialHandshakeConfirmed || r.MediaValidated || r.Source != "bootloader" {
					t.Fatalf("%+v %v", r, err)
				}
			} else if err == nil || r.InitialHandshakeConfirmed || r.MediaValidated {
				t.Fatal("failed exchange reported as ready")
			}
			if failure == "cancel before" && d.calls != 0 || failure != "cancel before" && d.calls != 1 {
				t.Fatal("unexpected exchange retry")
			}
		})
	}
}

func TestSysfsInitDoesNotCreateOrTouchLoaderAttributes(t *testing.T) {
	dir := t.TempDir()
	d := SysfsDSP{BootDir: dir}
	if d.Attach() == nil {
		t.Fatal("missing attach accepted")
	}
	for _, name := range []string{"stop", "start", "agdsp", "attach"} {
		if err := os.WriteFile(filepath.Join(dir, name), []byte("untouched"), 0600); err != nil {
			t.Fatal(err)
		}
	}
	if _, err := InitDSP(context.Background(), d); err != nil {
		t.Fatal(err)
	}
	for _, name := range []string{"stop", "start", "agdsp"} {
		raw, err := os.ReadFile(filepath.Join(dir, name))
		if err != nil || string(raw) != "untouched" {
			t.Fatal("initialization changed loader", name)
		}
	}
}
