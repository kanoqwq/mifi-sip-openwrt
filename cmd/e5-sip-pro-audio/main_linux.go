package main

import (
	"context"
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"os"
	"syscall"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/proaudio"
)

func run() error {
	if len(os.Args) < 2 || os.Args[1] != "init" && os.Args[1] != "pcm-check" && os.Args[1] != "image" && os.Args[1] != "load" {
		return errors.New("usage: e5-sip-pro-audio init|pcm-check | image|load [--slot a|b]")
	}
	flags := flag.NewFlagSet(os.Args[1], flag.ContinueOnError)
	slot := flags.String("slot", "", "Optional explicit firmware source; absence is automatic")
	if err := flags.Parse(os.Args[2:]); err != nil {
		return err
	}
	if flags.NArg() != 0 {
		return proaudio.ErrFirmwareChoice
	}
	if (os.Args[1] == "init" || os.Args[1] == "pcm-check") && *slot != "" {
		return errors.New("pro_audio_init_does_not_select_firmware")
	}
	if os.Args[1] == "image" {
		image, err := proaudio.SelectFirmware(os.DirFS("/"), *slot)
		if err != nil {
			return err
		}
		return json.NewEncoder(os.Stdout).Encode(image)
	}
	// Kernel modules must already be loaded by the plugin. This helper never
	// installs modules, restarts the modem, or changes boot/partition state.
	lock, err := os.OpenFile("/run/e5-sip-pro-audio.lock", os.O_CREATE|os.O_RDWR, 0600)
	if err != nil {
		return err
	}
	defer lock.Close()
	if err = syscall.Flock(int(lock.Fd()), syscall.LOCK_EX|syscall.LOCK_NB); err != nil {
		return errors.New("pro_audio_operation_busy")
	}
	ctx, cancel := context.WithTimeout(context.Background(), 2*time.Minute)
	defer cancel()
	if os.Args[1] == "init" || os.Args[1] == "pcm-check" {
		result, err := proaudio.InitDSP(ctx, proaudio.SysfsDSP{BootDir: "/sys/bus/platform/devices/audiocp_boot"})
		if err != nil {
			return err
		}
		if os.Args[1] == "pcm-check" {
			return checkPCM()
		}
		return json.NewEncoder(os.Stdout).Encode(result)
	}
	// Explicit diagnostic reload only; normal initialization must use init.
	image, err := proaudio.SelectFirmware(os.DirFS("/"), *slot)
	if err != nil {
		return err
	}
	result, err := proaudio.LoadDSP(ctx, proaudio.SysfsDSP{BootDir: "/sys/bus/platform/devices/audiocp_boot"}, image)
	if err != nil {
		return err
	}
	return json.NewEncoder(os.Stdout).Encode(result)
}
func main() {
	if err := run(); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
