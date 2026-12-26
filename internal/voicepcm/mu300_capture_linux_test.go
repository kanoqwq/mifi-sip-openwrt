//go:build linux && (arm64 || amd64)

package voicepcm

import (
	"errors"
	"io"
	"reflect"
	"syscall"
	"testing"
)

type dumpFixture struct {
	input   []int16
	offset  int
	starts  int
	closes  int
	failure error
}

func (f *dumpFixture) Start() error { f.starts++; return nil }
func (f *dumpFixture) Close() error { f.closes++; return nil }
func (f *dumpFixture) Transfer(stereo []int16) (int, error) {
	if f.failure != nil {
		return 0, f.failure
	}
	if f.offset == len(f.input) {
		return 0, io.EOF
	}
	frames := min(37, (len(f.input)-f.offset)/2, len(stereo)/2)
	copy(stereo, f.input[f.offset:f.offset+frames*2])
	f.offset += frames * 2
	// Unread tails must never be processed as freshly captured audio.
	for i := frames * 2; i < len(stereo); i++ {
		stereo[i] = 30000
	}
	return frames, nil
}

func TestMU300DumpReaderUsesOnlyTransferredFramesAndRetainsOutputTail(t *testing.T) {
	f := &dumpFixture{input: dumpTone(1000, 9600)}
	c := &MU300DumpCapture{pcm: f}
	if _, err := c.Read(make([]int16, 3)); err == nil || f.offset != 0 {
		t.Fatal("read capture before START")
	}
	if err := c.Start(); err != nil {
		t.Fatal(err)
	}
	if err := c.Start(); err != nil || f.starts != 1 {
		t.Fatal("restarted an active capture")
	}
	var got []int16
	for {
		var small [3]int16
		n, err := c.Read(small[:])
		if errors.Is(err, io.EOF) {
			break
		}
		if err != nil {
			t.Fatal(err)
		}
		got = append(got, small[:n]...)
	}
	var filter DumpDecimator
	want, _ := filter.Process(f.input)
	if len(got) != 1600 || !reflect.DeepEqual(got, want) {
		t.Fatal("lost/duplicated mono samples or included an unread stereo tail", len(got))
	}
	f.failure = syscall.EIO
	if n, err := c.Read(make([]int16, 10)); n != 0 || !errors.Is(err, syscall.EIO) || f.starts != 1 {
		t.Fatal("capture hid EIO, inserted silence or restarted", n, err)
	}
	c.Close()
	c.Close()
	if f.closes != 1 {
		t.Fatal("duplicate capture close")
	}
}
