package pro

import (
	"context"
	"errors"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"strconv"
	"strings"
	"syscall"
	"unicode/utf8"

	"github.com/kanoqwq/e5-sip-gateway/internal/e5"
)

// SMS uses the authoritative native pool/submit tool. No modem reader,
// mark-read operation, SIM deletion or replacement SMS receiver is introduced.
type SMS struct {
	Root  string
	Owner Owner
	Run   func(context.Context, []string, ...string) ([]byte, error)
}

func ResolveSMSRoot(ctx context.Context) (string, error) {
	raw, err := exec.CommandContext(ctx, "/bin/sh", "-c", ". /opt/mu300/lib/sms-pool.sh && mu300_sms_pool").Output()
	root := strings.TrimSpace(string(raw))
	if err != nil || !filepath.IsAbs(root) || strings.ContainsAny(root, "\x00\r\n") || filepath.Clean(root) == "/" {
		return "", errors.New("pro_sms_pool_unavailable")
	}
	return filepath.Clean(root), nil
}

func (s SMS) InboxDirs() []string {
	return []string{filepath.Join(s.Root, "msg") + "/", filepath.Join(s.Root, "sim1/msg") + "/"}
}

var poolID = regexp.MustCompile(`^[0-9]{1,15}$`)

func (s SMS) ReadInbox() ([]e5.SMS, error) {
	var messages []e5.SMS
	for sim, dir := range s.InboxDirs() {
		entries, err := os.ReadDir(dir)
		if os.IsNotExist(err) {
			continue
		}
		if err != nil {
			return nil, errors.New("pro_sms_pool_read_failed")
		}
		if len(entries) > 100000 {
			return nil, errors.New("pro_sms_pool_too_large")
		}
		for _, entry := range entries {
			if !poolID.MatchString(entry.Name()) {
				continue
			}
			if !entry.Type().IsRegular() {
				return nil, errors.New("pro_sms_pool_not_regular")
			}
			f, err := os.Open(filepath.Join(dir, entry.Name()))
			if os.IsNotExist(err) {
				continue
			}
			if err != nil {
				return nil, err
			}
			raw, err := io.ReadAll(io.LimitReader(f, 128*1024+1))
			f.Close()
			if err != nil || len(raw) > 128*1024 {
				return nil, errors.New("invalid_pro_sms_record")
			}
			message, err := parseSMS(raw, entry.Name(), sim)
			if err != nil {
				return nil, err
			}
			messages = append(messages, message)
		}
	}
	return messages, nil
}

func parseSMS(raw []byte, id string, sim int) (e5.SMS, error) {
	var m e5.SMS
	if !utf8.Valid(raw) {
		return m, errors.New("invalid_pro_sms_utf8")
	}
	head, body, ok := strings.Cut(string(raw), "\n\n")
	if !ok {
		return m, errors.New("invalid_pro_sms_record")
	}
	fields := map[string]string{}
	for _, line := range strings.Split(head, "\n") {
		name, value, ok := strings.Cut(line, ": ")
		if !ok || fields[name] != "" {
			return m, errors.New("invalid_pro_sms_headers")
		}
		fields[name] = value
	}
	n, err := strconv.ParseInt(id, 10, 64)
	if err != nil || n < 1 || fields["id"] != id {
		return m, errors.New("invalid_pro_sms_id")
	}
	direction := "out"
	number := fields["to"]
	if fields["dir"] == "mt" {
		direction = "in"
		number = fields["from"]
	} else if fields["dir"] != "mo" {
		return m, errors.New("invalid_pro_sms_direction")
	}
	return e5.SMS{ID: n, Card: sim, Direction: direction, Number: number, Text: strings.TrimSuffix(body, "\n"), Time: fields["scts"]}, nil
}

var submitAck = regexp.MustCompile(`(?m)^sent \([0-9]+\)\r?$`)

func (s SMS) SendSMS(ctx context.Context, number, text string, sim int) error {
	if !callNumber.MatchString(number) || sim < 0 || sim > 1 || !utf8.ValidString(text) || strings.ContainsRune(text, 0) || len([]rune(text)) < 1 || len([]rune(text)) > 1000 {
		return errors.New("invalid_sms")
	}
	pool := s.Root
	atDir, err := s.Owner.ControlBroker(ctx, sim)
	if err != nil {
		return err
	}
	opLock := "/tmp/mu300-sms-op.lock"
	direct := "/run/mu300-sms-direct"
	if sim == 1 {
		pool = filepath.Join(pool, "sim1")
		opLock = "/tmp/mu300-sms-op-sim1.lock"
		direct = "/run/mu300-sms-direct-sim1"
	}
	env := []string{"PATH=/usr/sbin:/usr/bin:/sbin:/bin:/opt/mu300/bin:/opt/mu300/busybox-bin", "LANG=C.UTF-8", "HOME=/root",
		"MU300_SMS_TRANSPORT=ubus", "MU300_SIM_SLOT=" + strconv.Itoa(sim), "MU300_SMS_POOL=" + pool, "MU300_AT_DIR=" + atDir, "MU300_SMS_OP_LOCK=" + opLock, "MU300_SMS_DIRECT_FLAG=" + direct}
	args := []string{"/opt/mu300/bin/mu300-sms", "send", number, text}
	var raw []byte
	if s.Run != nil {
		raw, err = s.Run(ctx, env, args...)
	} else {
		cmd := exec.CommandContext(ctx, args[0], args[1:]...)
		cmd.Env = env
		cmd.SysProcAttr = &syscall.SysProcAttr{Setsid: true, Pdeathsig: syscall.SIGKILL}
		raw, err = cmd.Output()
	}
	// Timeout / a missing positive native acknowledgement is ambiguous. The
	// durable gateway intent prevents an automatic duplicate submission.
	if err != nil || !submitAck.Match(raw) {
		return errors.New("sms_result_unknown")
	}
	return nil
}
