//go:build linux && (arm64 || amd64)

package media

import (
	"bytes"
	"encoding/binary"
	"errors"
	"io"
	"reflect"
	"syscall"
	"testing"
	"time"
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

type rejectedReadCapture struct{ captureFixture }

func (*rejectedReadCapture) Read([]int16) (int, error) {
	return 0, errors.New("unsupported PCM transfer")
}

func TestWidebandCaptureFallsBackOnConfigureStartOrFirstRead(t *testing.T) {
	for _, stage := range []string{"configure", "start", "first read"} {
		t.Run(stage, func(t *testing.T) {
			var out bytes.Buffer
			var opened []int
			rejectedStart := &rejectedStartCapture{}
			rejectedRead := &rejectedReadCapture{}
			narrow := &captureFixture{}
			command := []byte{1, 1}
			prefix := voiceCaptureReady + "\n" + voiceCaptureReady + "\n8000\n"
			if stage == "configure" {
				command = command[:1]
				prefix = voiceCaptureReady + "\n8000\n"
			}
			err := runVoiceCaptureAt(bytes.NewReader(command), &out, 16000, func(rate int) (voicePCMReader, error) {
				opened = append(opened, rate)
				if rate == 8000 {
					return narrow, nil
				}
				switch stage {
				case "configure":
					return nil, errors.New("unsupported PCM geometry")
				case "start":
					return rejectedStart, nil
				default:
					return rejectedRead, nil
				}
			}, true)
			if !errors.Is(err, io.EOF) || !reflect.DeepEqual(opened, []int{16000, 8000}) ||
				!bytes.HasPrefix(out.Bytes(), []byte(prefix)) || out.Len() != len(prefix)+8 ||
				narrow.started != 1 || narrow.closed != 1 || rejectedStart.closed+rejectedRead.closed != len(command)-1 {
				t.Fatal(err, opened, narrow, rejectedStart, rejectedRead, out.Bytes())
			}
		})
	}
}

type probeTimeoutCapture struct {
	earlyCaptureFixture
	probed int
}

func (f *probeTimeoutCapture) ProbeRead([]int16, time.Duration) (int, error) {
	f.probed++
	return 0, syscall.ETIMEDOUT
}

func (f *probeTimeoutCapture) WaitForReadiness(cancelFd int) (bool, error) {
	var b [1]byte
	_, err := syscall.Read(cancelFd, b[:])
	return true, err
}

func TestWidebandCaptureFallsBackOnProbeTimeout(t *testing.T) {
	var out bytes.Buffer
	var opened []int
	stalled := &probeTimeoutCapture{}
	narrow := &captureFixture{}
	err := runVoiceCaptureAt(bytes.NewReader([]byte{captureCmdStart, captureCmdStart}), &out, 16000, func(rate int) (voicePCMReader, error) {
		opened = append(opened, rate)
		if rate == 16000 {
			return stalled, nil
		}
		return narrow, nil
	}, true)
	prefix := voiceCaptureReady + "\n" + voiceCaptureReady + "\n8000\n"
	if !errors.Is(err, io.EOF) || !reflect.DeepEqual(opened, []int{16000, 8000}) ||
		stalled.probed != 1 || stalled.closed != 1 || narrow.started != 1 ||
		!bytes.HasPrefix(out.Bytes(), []byte(prefix)) || out.Len() != len(prefix)+8 {
		t.Fatal(err, opened, stalled, narrow, out.Bytes())
	}
}

func TestEarlyMediaWidebandCaptureFallsBackAfterCallActive(t *testing.T) {
	var out bytes.Buffer
	var opened []int
	stalled := &probeTimeoutCapture{}
	narrow := &earlyCaptureFixture{}
	err := runVoiceCaptureAt(bytes.NewReader([]byte{captureCmdStartEarly, captureCmdEarlyActive}), &out, 16000, func(rate int) (voicePCMReader, error) {
		opened = append(opened, rate)
		if rate == 16000 {
			return stalled, nil
		}
		return narrow, nil
	}, true)
	prefix := voiceCaptureReady + "\n16000\n" + voiceCaptureStarted + "\n"
	if !errors.Is(err, io.EOF) || !reflect.DeepEqual(opened, []int{16000, 8000}) ||
		stalled.probed != 1 || stalled.closed != 1 || !narrow.waiting || narrow.started != 1 || narrow.closed != 1 ||
		!bytes.HasPrefix(out.Bytes(), []byte(prefix)) || out.Len() != len(prefix)+8 {
		t.Fatal(err, opened, stalled, narrow, out.Bytes())
	}
}
