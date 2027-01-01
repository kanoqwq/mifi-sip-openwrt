//go:build linux

package media

import (
	"bytes"
	"context"
	"encoding/binary"
	"io"
	"path/filepath"
	"testing"
)

func TestCaptureProgressDistinguishesSilenceFromMissingAudio(t *testing.T) {
	b, _, _ := bridgeFixture(t)
	if frames, nonzero := b.CaptureProgress(); frames != 0 || nonzero != 0 {
		t.Fatal(frames, nonzero)
	}
	raw := make([]byte, 640)
	binary.LittleEndian.PutUint16(raw[320:], 1234)
	b.workerRate, b.mediaRate = 8000, 8000
	b.downlink(bytes.NewReader(raw))
	if frames, nonzero := b.CaptureProgress(); frames != 2 || nonzero != 1 {
		t.Fatal("silent frames confused with absent media", frames, nonzero)
	}
}

func TestNativeOutgoingEarlyMediaStaysBoundToCallAndSlot(t *testing.T) {
	p := filepath.Join(t.TempDir(), "status.json")
	for _, pro := range []bool{false, true} {
		for _, state := range []string{"dialing", "ringing-out", "active"} {
			writeFixtureJSON(t, p, map[string]any{"active": true, "card": 1, "observer_ready": true, "calls": []map[string]any{{"id": "owned", "state": state, "direction": "outgoing", "card": 1}}})
			n, err := bindVoice(p, "unused", "0", 1, pro)
			if err != nil || !n.ownsCall() {
				t.Fatal(pro, state, err)
			}
			writeFixtureJSON(t, p, map[string]any{"active": true, "card": 1, "observer_ready": true, "calls": []map[string]any{{"id": "foreign", "state": state, "direction": "outgoing", "card": 1}}})
			if n.ownsCall() {
				t.Fatal("another call accepted")
			}
			if _, err = bindVoice(p, "unused", "0", 0, pro); err == nil {
				t.Fatal("another slot accepted")
			}
		}
	}
	for _, direction := range []string{"incoming", ""} {
		writeFixtureJSON(t, p, map[string]any{"active": true, "card": 1, "observer_ready": true, "calls": []map[string]any{{"id": "ring", "state": "ringing-out", "direction": direction, "card": 1}}})
		if _, err := bindVoice(p, "unused", "0", 1, true); err == nil {
			t.Fatal("non-outgoing early call accepted")
		}
	}
}

func TestEarlyMediaSendsSilenceUntilAnswer(t *testing.T) {
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()
	session := NewPCMSession()
	b := &alsaBridge{RTPSession: session, owner: &ALSA{}, ctx: ctx, cancel: cancel}
	r, w := io.Pipe()
	defer r.Close()
	defer w.Close()
	go b.uplink(w)
	b.SetEarlyMedia(true)
	session.Uplink() <- []int16{1234}
	raw := make([]byte, 2)
	if _, err := io.ReadFull(r, raw); err != nil {
		t.Fatal(err)
	}
	if binary.LittleEndian.Uint16(raw) != 0 {
		t.Fatal("microphone leaked before answer")
	}
	b.SetEarlyMedia(false)
	session.Uplink() <- []int16{1234}
	if _, err := io.ReadFull(r, raw); err != nil {
		t.Fatal(err)
	}
	if binary.LittleEndian.Uint16(raw) != 1234 {
		t.Fatal("microphone stayed muted")
	}
}
