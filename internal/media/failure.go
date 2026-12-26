//go:build linux

package media

import (
	"encoding/json"
	"os"
	"path/filepath"
	"sync"
	"time"
)

// Only the bounded diagnostic output of our fixed PCM workers goes here: no AT,
// SIP messages, subscriber identifiers or audio. It does not grow a log file.
type workerErrorTail struct {
	mu   sync.Mutex
	data []byte
}

func (t *workerErrorTail) Write(p []byte) (int, error) {
	t.mu.Lock()
	defer t.mu.Unlock()
	n := len(p)
	if len(p) >= 2048 {
		t.data = append(t.data[:0], p[len(p)-2048:]...)
	} else {
		t.data = append(t.data, p...)
		if len(t.data) > 2048 {
			t.data = append([]byte(nil), t.data[len(t.data)-2048:]...)
		}
	}
	return n, nil
}
func (t *workerErrorTail) text() string { t.mu.Lock(); defer t.mu.Unlock(); return string(t.data) }

func (b *alsaBridge) saveFailure(err error) {
	if b.ctx.Err() != nil || b.savedPath == "" {
		return
	}
	b.failureOnce.Do(func() { b.firstFailure = err })
}

// Close waits for the workers and their stderr pipes before writing the final
// failure. Otherwise stdout EOF can win the race with the actual child error.
func (b *alsaBridge) finishFailure() {
	if b.firstFailure == nil || b.savedPath == "" {
		return
	}
	data, e := json.Marshal(map[string]any{"time": time.Now(), "error": b.firstFailure.Error(),
		"playback": b.playbackErrors.text(), "capture": b.captureErrors.text(), "main": b.mainErrors.text(),
		"capture_frames": b.captureFrames.Load(), "capture_nonzero_frames": b.captureNonzeroFrames.Load()})
	if e != nil {
		return
	}
	f, e := os.CreateTemp(filepath.Dir(b.savedPath), ".media-failure-")
	if e != nil {
		return
	}
	defer os.Remove(f.Name())
	_, e = f.Write(data)
	closeErr := f.Close()
	if e == nil && closeErr == nil {
		_ = os.Rename(f.Name(), filepath.Join(filepath.Dir(b.savedPath), "media-failure.json"))
	}
}
