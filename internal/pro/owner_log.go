package pro

import (
	"bufio"
	"bytes"
	"context"
	"encoding/json"
	"errors"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"syscall"
	"time"
)

// NR0Log resolves a command-mode NR0 owner's existing log from its status.
// Some Pro firmware filters voice URCs out of ubus while keeping this log.
// This is an inotify consumer of the owner's output, not a modem reader.
func (o Owner) NR0Log(ctx context.Context) (string, error) {
	ctx, cancel := context.WithTimeout(ctx, 5*time.Second)
	defer cancel()
	run := o.Run
	if run == nil {
		run = func(c context.Context, args ...string) ([]byte, error) {
			return exec.CommandContext(c, "ubus", args...).Output()
		}
	}
	raw, err := run(ctx, "-S", "-t", "4", "call", "mu300.modem", "status")
	if err != nil {
		return "", ErrOwnerUnavailable
	}
	return nr0LogPath(raw)
}
func nr0LogPath(raw []byte) (string, error) {
	var status struct {
		Bridge  string                      `json:"bridge"`
		Brokers []struct{ Dev, Dir string } `json:"brokers"`
	}
	if len(raw) > 256*1024 || json.Unmarshal(raw, &status) != nil || status.Bridge != "connected" {
		return "", ErrOwnerUnavailable
	}
	for _, b := range status.Brokers {
		if b.Dev == "/dev/stty_nr0" {
			if (!strings.HasPrefix(b.Dir, "/run/") && !strings.HasPrefix(b.Dir, "/var/run/")) || filepath.Clean(b.Dir) != b.Dir || strings.ContainsAny(b.Dir, "\r\n\x00") {
				return "", ErrReplyInvalid
			}
			return filepath.Join(b.Dir, "urc/stty_nr0.log"), nil
		}
	}
	// With NR0 registered as an unsolicited drainer, the owner already
	// publishes every nonempty line; no log fallback is required.
	return "", nil
}

type ownerLogTail struct {
	path        string
	file        os.FileInfo
	offset      int64
	partial     string
	initialized bool
	anchor      []byte
}

func (t *ownerLogTail) scan() (bool, error) {
	fd, err := syscall.Open(t.path, syscall.O_RDONLY|syscall.O_NONBLOCK|syscall.O_NOFOLLOW|syscall.O_CLOEXEC, 0)
	if errors.Is(err, syscall.ENOENT) {
		t.initialized = true
		t.file, t.offset, t.partial, t.anchor = nil, 0, "", nil
		return false, nil
	}
	if err != nil {
		return false, err
	}
	f := os.NewFile(uintptr(fd), t.path)
	defer f.Close()
	info, err := f.Stat()
	if err != nil {
		return false, err
	}
	if !info.Mode().IsRegular() {
		return false, errors.New("pro_nr0_owner_log_not_regular")
	}
	if !t.initialized {
		t.initialized = true
		t.file = info
		t.offset = info.Size()
		t.saveAnchor(f)
		return false, nil
	}
	rewritten := false
	if len(t.anchor) > 0 && info.Size() >= t.offset {
		old := make([]byte, len(t.anchor))
		_, e := f.ReadAt(old, t.offset-int64(len(old)))
		rewritten = e != nil || !bytes.Equal(old, t.anchor)
	}
	if t.file == nil || !os.SameFile(info, t.file) || info.Size() < t.offset || rewritten {
		t.offset = 0
		t.partial = ""
		t.file = info
	}
	if info.Size()-t.offset > 256*1024 {
		t.offset = info.Size()
		t.partial = ""
		t.saveAnchor(f)
		return true, nil
	} // one resync after lost history
	if _, err = f.Seek(t.offset, io.SeekStart); err != nil {
		return false, err
	}
	raw, err := io.ReadAll(io.LimitReader(f, 256*1024))
	if err != nil {
		return false, err
	}
	t.offset += int64(len(raw))
	t.saveAnchor(f)
	data := t.partial + string(raw)
	split := strings.LastIndexByte(data, '\n')
	if split < 0 {
		if len(data) > 4096 {
			t.partial = ""
		} else {
			t.partial = data
		}
		return false, nil
	}
	t.partial = data[split+1:]
	if len(t.partial) > 4096 {
		t.partial = ""
	}
	voice := false
	scanner := bufio.NewScanner(strings.NewReader(data[:split+1]))
	scanner.Buffer(make([]byte, 4096), 256*1024)
	for scanner.Scan() {
		if voiceLine(strings.TrimSpace(scanner.Text())) {
			voice = true
		}
	}
	return voice, scanner.Err()
}

// Remember a small suffix so truncation followed by fast regrowth is detected
// even if inotify coalesces both writes. Contents stay in process memory only.
func (t *ownerLogTail) saveAnchor(f *os.File) {
	n := min(t.offset, 64)
	t.anchor = make([]byte, n)
	if _, err := f.ReadAt(t.anchor, t.offset-n); err != nil {
		t.anchor = nil
	}
}
