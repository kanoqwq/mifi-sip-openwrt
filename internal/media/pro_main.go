//go:build linux

package media

import (
	"bufio"
	"context"
	"errors"
	"os"
	"os/exec"
	"strings"
	"syscall"
	"time"
)

func (b *alsaBridge) startMainVoice(ctx context.Context) error {
	var cmd *exec.Cmd
	var err error
	if b.owner.mainCommand != nil {
		cmd, err = b.owner.mainCommand(b.ctx)
	} else {
		var exe string
		exe, err = os.Executable()
		if err == nil {
			cmd = exec.CommandContext(b.ctx, exe, "voice-main")
		}
	}
	if err != nil {
		return err
	}
	cmd.SysProcAttr = &syscall.SysProcAttr{Pdeathsig: syscall.SIGTERM}
	cmd.Stderr = &b.mainErrors
	cmd.Cancel = func() error { return cmd.Process.Signal(syscall.SIGTERM) }
	cmd.WaitDelay = 2 * time.Second
	input, err := cmd.StdinPipe()
	if err != nil {
		return err
	}
	output, err := cmd.StdoutPipe()
	if err != nil {
		input.Close()
		return err
	}
	if err = cmd.Start(); err != nil {
		input.Close()
		output.Close()
		return err
	}
	b.children = append(b.children, cmd)
	b.mainVoice = cmd
	b.started = true
	ready := make(chan error, 1)
	b.wg.Add(2)
	go func() {
		defer b.wg.Done()
		defer output.Close()
		line, e := bufio.NewReader(output).ReadString('\n')
		if e != nil || strings.TrimSpace(line) != voiceMainReady {
			ready <- errors.New("pro_main_voice_not_ready")
		} else {
			ready <- nil
		}
	}()
	go func() {
		defer b.wg.Done()
		defer input.Close()
		e := cmd.Wait()
		if b.ctx.Err() == nil {
			if e == nil {
				e = errors.New("pro_main_voice_ended")
			}
			b.fail(e)
		}
	}()
	select {
	case err := <-ready:
		return err
	case <-ctx.Done():
		return ctx.Err()
	case <-b.ctx.Done():
		return b.ctx.Err()
	case <-time.After(4 * time.Second):
		return errors.New("pro_main_voice_start_timeout")
	}
}
