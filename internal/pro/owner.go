// Package pro adapts the existing Pro modem owner. It does not open a modem
// device, create an AT broker, select a data card or change radio state.
package pro

import (
	"context"
	"encoding/json"
	"errors"
	"os/exec"
	"strconv"
	"strings"
	"syscall"
	"time"
)

var (
	ErrOwnerUnavailable = errors.New("pro_modem_owner_unavailable")
	ErrOwnerBusy        = errors.New("pro_modem_owner_busy")
	ErrReplyInvalid     = errors.New("pro_modem_reply_invalid")
	ErrCommandRejected  = errors.New("pro_modem_command_rejected")
	ErrSIM              = errors.New("invalid_sim")
)

// Run resolves and controls the existing ubus owner. RunClient injects the
// existing native FIFO client for offline tests; it never opens a tty here.
type Owner struct {
	Run       func(context.Context, ...string) ([]byte, error)
	RunClient func(context.Context, []string, ...string) ([]byte, error)
}

func (o Owner) run(ctx context.Context, args ...string) ([]byte, error) {
	if o.Run != nil {
		return o.Run(ctx, args...)
	}
	return exec.CommandContext(ctx, "ubus", args...).Output()
}

func (o Owner) query(ctx context.Context, sim int) (string, error) {
	channel, err := o.ControlBroker(ctx, sim)
	if err != nil {
		return "", err
	}
	// A busy nonblocking ubus admission used to discard the last NR0 hint.
	// This one read waits on the SAME existing owner's FIFO/client mutex.
	// No fallback, serial reader, timer-driven refresh or command resubmission.
	ctx, cancel := context.WithTimeout(ctx, 20*time.Second)
	defer cancel()
	env := []string{"PATH=/usr/sbin:/usr/bin:/sbin:/bin:/opt/mu300/bin:/opt/mu300/busybox-bin", "LANG=C.UTF-8", "HOME=/root",
		"MU300_AT_DIR=" + channel, "MU300_AT_DAEMON_ONLY=1", "MU300_AT_LOCK_WAIT=8",
		"MU300_SIM_SLOT=" + strconv.Itoa(sim), "MU300_SIM_CONTROL=0"}
	args := []string{"/opt/mu300/bin/mu300-at", "-t", "8", "AT+SPACTCARD=" + strconv.Itoa(sim) + ";+CLCC"}
	var raw []byte
	if o.RunClient != nil {
		raw, err = o.RunClient(ctx, env, args...)
	} else {
		cmd := exec.CommandContext(ctx, args[0], args[1:]...)
		cmd.Env = env // Do not inherit another client's lock-held/control flags.
		cmd.SysProcAttr = &syscall.SysProcAttr{Setsid: true, Pdeathsig: syscall.SIGKILL}
		raw, err = cmd.Output()
	}
	if err != nil {
		if errors.Is(err, ErrOwnerBusy) {
			return "", ErrOwnerBusy
		}
		return "", ErrOwnerUnavailable // process output can contain caller identity
	}
	if len(raw) > 256*1024 {
		return "", ErrReplyInvalid
	}
	lines := strings.Split(strings.TrimSpace(string(raw)), "\n")
	if strings.TrimSpace(lines[len(lines)-1]) != "OK" {
		return "", ErrCommandRejected
	}
	return string(raw), nil
}

func (o Owner) command(ctx context.Context, sim int, body string) (string, error) {
	if sim != 0 && sim != 1 {
		return "", ErrSIM
	}
	channel, err := o.ControlBroker(ctx, sim)
	if err != nil {
		return "", err
	}
	request := struct {
		Command string `json:"cmd"`
		Timeout int    `json:"timeout"`
		Channel string `json:"channel"`
	}{"AT+SPACTCARD=" + strconv.Itoa(sim) + ";" + body, 8, channel}
	payload, _ := json.Marshal(request)
	ctx, cancel := context.WithTimeout(ctx, 12*time.Second)
	defer cancel()
	raw, err := o.run(ctx, "-S", "-t", "11", "call", "mu300.modem", "at", string(payload))
	if err != nil {
		// Do not include process output: it can contain a subscriber's number.
		return "", ErrOwnerUnavailable
	}
	if len(raw) > 256*1024 {
		return "", ErrReplyInvalid
	}
	var response struct {
		OK    *int   `json:"ok"`
		Busy  int    `json:"busy"`
		Reply string `json:"reply"`
	}
	if json.Unmarshal(raw, &response) != nil || response.OK == nil || (*response.OK != 0 && *response.OK != 1) {
		return "", ErrReplyInvalid
	}
	if response.Busy == 1 {
		return "", ErrOwnerBusy
	}
	if *response.OK != 1 {
		return "", ErrCommandRejected
	}
	lines := strings.Split(strings.TrimSpace(response.Reply), "\n")
	if strings.TrimSpace(lines[len(lines)-1]) != "OK" {
		return "", ErrCommandRejected
	}
	return response.Reply, nil
}

// QueryCalls is one explicitly addressed query, invoked by an event or action.
// There is no ticker and no physical card-source / IMEI remapping here.
func (o Owner) QueryCalls(ctx context.Context, sim int) ([]Call, error) {
	reply, err := o.query(ctx, sim)
	if err != nil {
		return nil, err
	}
	return parseCalls(reply, sim)
}

// VoiceHint accepts only events published by the existing NR0 owner. The
// canonical channel value is stty_nr0, not a guessed control-channel alias.
// SMS payloads remain the existing SMS service's responsibility.
func VoiceHint(raw []byte) bool {
	if len(raw) > 4096 {
		return false
	}
	var event struct {
		URC struct {
			Channel string `json:"channel"`
			Line    string `json:"line"`
		} `json:"mu300.modem.urc"`
	}
	if json.Unmarshal(raw, &event) != nil || event.URC.Channel != "stty_nr0" {
		return false
	}
	line := strings.TrimSpace(event.URC.Line)
	return voiceLine(line)
}
func voiceLine(line string) bool {
	if strings.ContainsAny(line, "\r\n\x00") {
		return false
	}
	return line == "RING" || line == "NO CARRIER" || line == "BUSY" || line == "NO ANSWER" ||
		strings.HasPrefix(line, "+CRING:") || strings.HasPrefix(line, "+CLIP:") ||
		strings.HasPrefix(line, "+CCWA:") || strings.HasPrefix(line, "+CLCCS:") ||
		strings.HasPrefix(line, "^ORIG:") || strings.HasPrefix(line, "^CONF:") ||
		strings.HasPrefix(line, "^CONN:") || strings.HasPrefix(line, "^CEND:") || strings.HasPrefix(line, "^DSCI:")
}
