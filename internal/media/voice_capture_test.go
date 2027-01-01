//go:build linux && (arm64 || amd64)

package media

import (
	"bytes"
	"encoding/binary"
	"errors"
	"io"
	"reflect"
	"testing"
)

type captureFixture struct {
	started, closed, reads int
}

type earlyCaptureFixture struct {
	captureFixture
	waiting bool
}

func (f *earlyCaptureFixture) WaitForSamples() error { f.waiting = true; return nil }

func TestEarlyCaptureAcknowledgesStartBeforeFirstMedia(t *testing.T) {
	f := &earlyCaptureFixture{}
	var out bytes.Buffer
	err := runVoiceCapture(bytes.NewReader([]byte{2}), &out, func() (voicePCMReader, error) { return f, nil })
	if !errors.Is(err, io.EOF) || !f.waiting || f.started != 1 || f.closed != 1 {
		t.Fatal(f, err)
	}
	want := voiceCaptureReady + "\n" + voiceCaptureStarted + "\n"
	if !bytes.HasPrefix(out.Bytes(), []byte(want)) || out.Len() != len(want)+4 {
		t.Fatal("missing start boundary", out.Bytes())
	}
}

type speechCaptureFixture struct {
	pcm    []int16
	next   int
	closed bool
}

func (f *speechCaptureFixture) Start() error { return nil }
func (f *speechCaptureFixture) Close()       { f.closed = true }
func (f *speechCaptureFixture) Read(p []int16) (int, error) {
	if f.next == len(f.pcm) {
		return 0, io.EOF
	}
	// Short ALSA transfers need not align with either 20 ms RTP frames or the
	// 120 ms capture period. Leave the unread buffer tail untouched.
	n := 137
	if left := len(f.pcm) - f.next; left < n {
		n = left
	}
	copy(p[:n], f.pcm[f.next:f.next+n])
	f.next += n
	return n, nil
}

func TestCapturePreservesSpeechAfterLongSilenceAndShortTransfers(t *testing.T) {
	// Normal conversation has gaps. Silence is PCM data, not end-of-stream,
	// and later speech must survive without reopening the capture device.
	want := make([]int16, 5*8000)
	for i := range want {
		if i < 4000 || i >= 4*8000 {
			want[i] = int16(i%7000 - 3500)
		}
	}
	f := &speechCaptureFixture{pcm: want}
	var output bytes.Buffer
	err := runVoiceCapture(bytes.NewReader([]byte{1}), &output, func() (voicePCMReader, error) { return f, nil })
	if !errors.Is(err, io.EOF) || !f.closed {
		t.Fatal("capture did not terminate cleanly", err, f.closed)
	}
	raw := output.Bytes()[len(voiceCaptureReady)+1:]
	if len(raw) != len(want)*2 {
		t.Fatal("speech or silent frames were lost", len(raw))
	}
	got := make([]int16, len(want))
	for i := range got {
		got[i] = int16(binary.LittleEndian.Uint16(raw[2*i:]))
	}
	if !reflect.DeepEqual(got, want) {
		t.Fatal("capture changed speech, silence or frame order")
	}
}

func (f *captureFixture) Start() error { f.started++; return nil }
func (f *captureFixture) Close()       { f.closed++ }
func (f *captureFixture) Read(p []int16) (int, error) {
	f.reads++
	if f.reads > 1 {
		return 0, io.EOF
	}
	p[0], p[1], p[2] = -400, 1200, 9999
	return 2, nil
}

func TestCaptureChildRequiresStartAndOnlyPublishesTransferredSamples(t *testing.T) {
	for _, command := range [][]byte{nil, {0}, {1}} {
		f := &captureFixture{}
		var out bytes.Buffer
		err := runVoiceCapture(bytes.NewReader(command), &out, func() (voicePCMReader, error) { return f, nil })
		if f.closed != 1 || err == nil {
			t.Fatal("worker did not finish and close", f, err)
		}
		if len(command) == 0 || command[0] != 1 {
			if f.started != 0 || f.reads != 0 || out.String() != voiceCaptureReady+"\n" {
				t.Fatal("capture started without parent's command", f, out.Bytes())
			}
			continue
		}
		raw := out.Bytes()[len(voiceCaptureReady)+1:]
		if !errors.Is(err, io.EOF) || len(raw) != 4 || int16(binary.LittleEndian.Uint16(raw)) != -400 || int16(binary.LittleEndian.Uint16(raw[2:])) != 1200 {
			t.Fatal("untransferred samples leaked", raw, err)
		}
	}
}

type rejectedStartCapture struct{ captureFixture }

func (*rejectedStartCapture) Start() error { return errors.New("unsupported PCM start") }

func TestWidebandCaptureFallsBackOnConfigureOrStart(t *testing.T) {
	for _, atOpen := range []bool{true, false} {
		var out bytes.Buffer
		var opened []int
		rejected, narrow := &rejectedStartCapture{}, &captureFixture{}
		err := runVoiceCaptureAt(bytes.NewReader([]byte{1}), &out, 16000, func(rate int) (voicePCMReader, error) {
			opened = append(opened, rate)
			if rate == 8000 {
				return narrow, nil
			}
			if atOpen {
				return nil, errors.New("unsupported PCM geometry")
			}
			return rejected, nil
		}, true)
		prefix := voiceCaptureReady + "\n8000\n"
		if !errors.Is(err, io.EOF) || !reflect.DeepEqual(opened, []int{16000, 8000}) ||
			!bytes.HasPrefix(out.Bytes(), []byte(prefix)) || out.Len() != len(prefix)+8 ||
			narrow.started != 1 || narrow.closed != 1 || (!atOpen && rejected.closed != 1) {
			t.Fatal(atOpen, err, opened, narrow, rejected, out.Bytes())
		}
	}
}
