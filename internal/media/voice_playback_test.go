//go:build linux && (arm64 || amd64)

package media

import (
	"bytes"
	"encoding/binary"
	"errors"
	"io"
	"strings"
	"testing"
)

type fixtureVoicePCM struct {
	frames [][]int16
	closed int
	err    error
}

func (f *fixtureVoicePCM) Write(frame []int16) (bool, error) {
	f.frames = append(f.frames, append([]int16(nil), frame...))
	return f.err == nil, f.err
}
func (f *fixtureVoicePCM) Close()     { f.closed++ }
func (f *fixtureVoicePCM) XRuns() int { return 0 }

func TestReferenceVoiceWorkerKeeps8kFramesAndSignalsAfterOpen(t *testing.T) {
	raw := make([]byte, 640)
	for i := 0; i < 320; i++ {
		binary.LittleEndian.PutUint16(raw[i*2:], uint16(int16(i-160)))
	}
	var ready bytes.Buffer
	f := &fixtureVoicePCM{}
	err := runVoicePlayback(bytes.NewReader(raw), &ready, func() (voicePCMWriter, error) {
		if ready.Len() != 0 {
			t.Fatal("ready signalled before PCM startup")
		}
		return f, nil
	})
	if err != nil {
		t.Fatal(err)
	}
	if !strings.HasPrefix(ready.String(), voicePlaybackReady+"\n") || f.closed != 1 || len(f.frames) != 2 {
		t.Fatal(ready.String(), f.closed, len(f.frames))
	}
	feedback := bytes.NewReader(ready.Bytes()[len(voicePlaybackReady)+1:])
	for _, frame := range f.frames {
		got, reset, err := readPlaybackEvent(feedback)
		if err != nil || reset || len(got) != len(frame) {
			t.Fatal(got, reset, err)
		}
		for i := range frame {
			if got[i] != frame[i] {
				t.Fatal("reference differs from accepted audio")
			}
		}
	}
	for n, frame := range f.frames {
		if len(frame) != 160 {
			t.Fatal("bad frame size", len(frame))
		}
		for i, v := range frame {
			if v != int16(n*160+i-160) {
				t.Fatal("frame was repaced or resampled before the reference writer")
			}
		}
	}
}

func TestReferenceVoiceWorkerFailureAndTruncatedInputClosePCM(t *testing.T) {
	for _, test := range []struct {
		input      []byte
		writeError error
		want       string
	}{
		{[]byte{1}, nil, "incomplete_voice_pcm_frame"},
		{make([]byte, 320), io.ErrUnexpectedEOF, io.ErrUnexpectedEOF.Error()},
	} {
		f := &fixtureVoicePCM{err: test.writeError}
		var ready bytes.Buffer
		err := runVoicePlayback(bytes.NewReader(test.input), &ready, func() (voicePCMWriter, error) { return f, nil })
		if err == nil || err.Error() != test.want || f.closed != 1 {
			t.Fatal(err, f.closed)
		}
	}
	var ready bytes.Buffer
	err := runVoicePlayback(strings.NewReader(""), &ready, func() (voicePCMWriter, error) { return nil, errors.New("fixture open failed") })
	if err == nil || ready.Len() != 0 {
		t.Fatal("failed PCM open announced readiness")
	}
}

type periodFixturePCM struct{ calls, xruns int }

func (f *periodFixturePCM) Write([]int16) (bool, error) {
	f.calls++
	if f.calls == 4 {
		f.xruns++
		return false, nil
	}
	return f.calls%2 == 0, nil
}
func (f *periodFixturePCM) Close()     {}
func (f *periodFixturePCM) XRuns() int { return f.xruns }

func TestPlaybackReferenceFollowsAcceptedPeriodsAndResetsAtXRun(t *testing.T) {
	raw := make([]byte, 6*320)
	for i := 0; i < len(raw)/2; i++ {
		binary.LittleEndian.PutUint16(raw[i*2:], uint16(i))
	}
	var output bytes.Buffer
	f := &periodFixturePCM{}
	if err := runVoicePlayback(bytes.NewReader(raw), &output, func() (voicePCMWriter, error) { return f, nil }); err != nil {
		t.Fatal(err)
	}
	reader := bytes.NewReader(output.Bytes()[len(voicePlaybackReady)+1:])
	first, reset, err := readPlaybackEvent(reader)
	if err != nil || reset || len(first) != 320 || first[0] != 0 || first[319] != 319 {
		t.Fatal("wrong accepted period", len(first), reset, err)
	}
	_, reset, err = readPlaybackEvent(reader)
	if err != nil || !reset {
		t.Fatal("underrun did not reset echo history", reset, err)
	}
	last, reset, err := readPlaybackEvent(reader)
	if err != nil || reset || len(last) != 320 || last[0] != 640 || last[319] != 959 {
		t.Fatal("discarded PCM entered echo reference", len(last), reset, err)
	}
}

func TestPlaybackReferenceRejectsMalformedOrUnboundedEvents(t *testing.T) {
	for _, raw := range [][]byte{{'P', 0, 0}, {'P', 65, 1}, {'R', 1, 0}, {'X', 0, 0}, {'P', 1, 0, 0}} {
		if _, _, err := readPlaybackEvent(bytes.NewReader(raw)); err == nil {
			t.Fatal("invalid reference event accepted", raw)
		}
	}
}

type threeFramePeriodPCM struct{ calls int }

func (f *threeFramePeriodPCM) Write([]int16) (bool, error) {
	f.calls++
	return f.calls%3 == 0, nil
}
func (f *threeFramePeriodPCM) Close()     {}
func (f *threeFramePeriodPCM) XRuns() int { return 0 }

func TestPlaybackReferenceChunksLargeAcceptedPeriods(t *testing.T) {
	raw := make([]byte, 3*320)
	for i := 0; i < len(raw)/2; i++ {
		binary.LittleEndian.PutUint16(raw[i*2:], uint16(i))
	}
	var output bytes.Buffer
	f := &threeFramePeriodPCM{}
	if err := runVoicePlayback(bytes.NewReader(raw), &output, func() (voicePCMWriter, error) { return f, nil }); err != nil {
		t.Fatal(err)
	}
	reader := bytes.NewReader(output.Bytes()[len(voicePlaybackReady)+1:])
	first, reset, err := readPlaybackEvent(reader)
	if err != nil || reset || len(first) != 320 || first[0] != 0 || first[319] != 319 {
		t.Fatal("wrong first chunk", len(first), reset, err)
	}
	second, reset, err := readPlaybackEvent(reader)
	if err != nil || reset || len(second) != 160 || second[0] != 320 || second[159] != 479 {
		t.Fatal("wrong second chunk", len(second), reset, err)
	}
}
