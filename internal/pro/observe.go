package pro

import (
	"context"
	"encoding/json"
	"errors"
	"github.com/kanoqwq/e5-sip-gateway/internal/watch"
	"io"
	"os/exec"
)

// Observe subscribes to already-published ubus events. It never opens NR0,
// claims a serial reader or starts an AT polling timer.
func (b *Backend) Observe(ctx context.Context) error {
	logPath, err := b.Owner.NR0Log(ctx)
	if err != nil {
		return err
	}
	cctx, cancel := context.WithCancel(ctx)
	defer cancel()
	cmd := exec.CommandContext(cctx, "ubus", "listen", "mu300.modem.urc")
	pipe, err := cmd.StdoutPipe()
	if err != nil {
		return err
	}
	if err = cmd.Start(); err != nil {
		return err
	}
	defer func() { cancel(); pipe.Close(); _ = cmd.Wait() }()
	return b.observe(cctx, pipe, logPath)
}

func (b *Backend) observe(ctx context.Context, events io.Reader, logPath string) error {
	wake := make(chan struct{}, 1)
	ended := make(chan error, 2)
	if logPath != "" {
		tail := &ownerLogTail{path: logPath}
		if _, err := tail.scan(); err != nil {
			return err
		}
		ready := make(chan struct{})
		first := true
		go func() {
			ended <- watch.Files(ctx, []string{logPath}, func(string) {
				voice, err := tail.scan()
				if err != nil {
					select {
					case ended <- err:
					default:
					}
				} else if voice {
					select {
					case wake <- struct{}{}:
					default:
					}
				}
				if first {
					first = false
					close(ready)
				}
			})
		}()
		select {
		case <-ready:
		case <-ctx.Done():
			return nil
		case err := <-ended:
			return err
		}
	}
	b.SetStreamReady(true)
	defer b.SetStreamReady(false)
	select {
	case wake <- struct{}{}:
	default:
	}
	go func() {
		decoder := json.NewDecoder(events)
		for {
			var raw json.RawMessage
			if err := decoder.Decode(&raw); err != nil {
				ended <- err
				return
			}
			if VoiceHint(raw) {
				select {
				case wake <- struct{}{}:
				default:
				}
			}
		}
	}()
	for {
		select {
		case <-ctx.Done():
			return nil
		case err := <-ended:
			if ctx.Err() != nil {
				return nil
			}
			return errors.Join(errors.New("pro_voice_event_stream_ended"), err)
		case <-wake:
			// A failed query invalidates observation; it never publishes a fake
			// empty call list or retries AT on a wall-clock timer. The next real
			// event or explicit action can refresh it.
			_ = b.Refresh(ctx)
		}
	}
}
