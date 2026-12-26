package pro

import (
	"context"
	"encoding/json"
	"path/filepath"
	"strconv"
	"strings"
	"time"
)

// ControlBroker resolves the existing owner's SIM command bank. A SPACTCARD
// prefix does not allow a bank-0 queue to address bank 1 on native Pro firmware.
// NR0 remains solely the unsolicited ingress; this never opens a serial port.
func (o Owner) ControlBroker(ctx context.Context, sim int) (string, error) {
	if sim < 0 || sim > 1 {
		return "", ErrSIM
	}
	ctx, cancel := context.WithTimeout(ctx, 5*time.Second)
	defer cancel()
	raw, err := o.run(ctx, "-S", "-t", "4", "call", "mu300.modem", "status")
	if err != nil {
		return "", ErrOwnerUnavailable
	}
	return controlBroker(raw, sim)
}

func controlBroker(raw []byte, sim int) (string, error) {
	var status struct {
		Bridge  string `json:"bridge"`
		Brokers []struct {
			Dev, Dir string
			Ready    bool
		} `json:"brokers"`
	}
	if sim < 0 || sim > 1 {
		return "", ErrSIM
	}
	if len(raw) > 256*1024 || json.Unmarshal(raw, &status) != nil || status.Bridge != "connected" {
		return "", ErrOwnerUnavailable
	}
	// Match the native framework's command banks, preferring their primary
	// command owner. Extra engineering owners can explicitly select either SIM.
	order := []int{2, 1, 6, 7}
	if sim == 1 {
		order = []int{5, 4, 3, 6, 7}
	}
	for _, nr := range order {
		for _, b := range status.Brokers {
			if !b.Ready || b.Dev != "/dev/stty_nr"+strconv.Itoa(nr) {
				continue
			}
			if (!strings.HasPrefix(b.Dir, "/run/") && !strings.HasPrefix(b.Dir, "/var/run/")) || filepath.Clean(b.Dir) != b.Dir || strings.ContainsAny(b.Dir, "\x00\r\n") {
				return "", ErrReplyInvalid
			}
			return b.Dir, nil
		}
	}
	return "", ErrOwnerUnavailable
}
