package pro

import (
	"context"
	"errors"
	"os/exec"
	"strings"
	"time"
)

// AllowedIncomingSlots uses the maintained firmware's saved RF/DSDS policy.
// It neither probes SIMs with AT nor enables an inactive radio for monitoring.
func AllowedIncomingSlots(ctx context.Context) ([]int, error) {
	ctx, cancel := context.WithTimeout(ctx, 3*time.Second)
	defer cancel()
	raw, err := exec.CommandContext(ctx, "/opt/mu300/bin/mu300-radio-allowed", "--flags").Output()
	if err != nil {
		return nil, errors.New("pro_radio_policy_unavailable")
	}
	return allowedIncomingSlots(strings.TrimSpace(string(raw)))
}
func allowedIncomingSlots(flags string) ([]int, error) {
	if flags != "0 0" && flags != "0 1" && flags != "1 0" && flags != "1 1" {
		return nil, errors.New("pro_radio_policy_invalid")
	}
	slots := []int{}
	for slot, value := range strings.Fields(flags) {
		if value == "1" {
			slots = append(slots, slot)
		}
	}
	return slots, nil
}
