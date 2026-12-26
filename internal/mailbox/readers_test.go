package mailbox

import (
	"bytes"
	"io"
	"testing"
)

func TestOpenGreetingPinsFileAcrossReplacement(t *testing.T) {
	s := testStore(t)
	pcm := DefaultGreeting()
	wave := append(Header(uint32(len(pcm))), pcm...)
	upload := func(data []byte) {
		t.Helper()
		id, err := s.UploadStart(1)
		if err != nil {
			t.Fatal(err)
		}
		for offset := 0; offset < len(data); {
			end := min(offset+8192, len(data))
			if _, err = s.UploadChunk(id, int64(offset), data[offset:end], end == len(data)); err != nil {
				t.Fatal(err)
			}
			offset = end
		}
	}
	upload(wave)
	f, size, mime, err := s.OpenGreetingSource(1)
	if err != nil {
		t.Fatal(err)
	}
	defer f.Close()
	updated := append([]byte{}, wave...)
	updated[len(updated)-1] ^= 1
	upload(updated)
	got, err := io.ReadAll(f)
	if err != nil || size != int64(len(wave)) || mime != "audio/wav" || !bytes.Equal(got, wave) {
		t.Fatal("download changed during replacement", size, mime, err)
	}
	newFile, _, _, err := s.OpenGreetingSource(1)
	if err != nil {
		t.Fatal(err)
	}
	defer newFile.Close()
	got, err = io.ReadAll(newFile)
	if err != nil || !bytes.Equal(got, updated) {
		t.Fatal("new download did not use replacement", err)
	}
}

func TestPatchEntryPreservesFieldsAndAudioDownloadAcrossDeletion(t *testing.T) {
	s := testStore(t)
	r, err := s.Begin(1, "fixture", 5)
	if err != nil {
		t.Fatal(err)
	}
	if err = r.Write(make([]int16, SampleRate)); err != nil {
		t.Fatal(err)
	}
	if err = r.Finish(""); err != nil {
		t.Fatal(err)
	}
	note, title, read := "original notes", "renamed", true
	if _, err = s.PatchEntry(r.ID, nil, &note, &read); err != nil {
		t.Fatal(err)
	}
	v, err := s.PatchEntry(r.ID, &title, nil, nil)
	if err != nil || v.Title != title || v.Note != note || !v.Read || v.Slot != 1 {
		t.Fatal(v, err)
	}
	f, size, err := s.OpenAudio(r.ID)
	if err != nil {
		t.Fatal(err)
	}
	defer f.Close()
	if err = s.Delete(r.ID); err != nil {
		t.Fatal(err)
	}
	data, err := io.ReadAll(f)
	if err != nil || len(data) != int(size) {
		t.Fatal("opened download was truncated by delete", err)
	}
	if _, err = Inspect(bytes.NewReader(data), size, 5*BytesPerSecond); err != nil {
		t.Fatal(err)
	}
	if _, _, err = s.OpenAudio("../settings.json"); err == nil {
		t.Fatal("traversal accepted")
	}
}

func TestRecordingEventsDoNotFollowPCMWritesAndCancelIsVisible(t *testing.T) {
	s := testStore(t)
	var events []string
	s.Changed = func(kind, _ string, slot int) {
		if slot != 1 {
			t.Fatalf("incorrect event slot: %d", slot)
		}
		events = append(events, kind)
	}
	r, err := s.Begin(1, "fixture", 5)
	if err != nil {
		t.Fatal(err)
	}
	if err = r.Cancel(); err != nil {
		t.Fatal(err)
	}
	if len(events) != 2 || events[0] != "recording.started" || events[1] != "message.deleted" {
		t.Fatal(events)
	}
	events = nil
	r, err = s.Begin(1, "fixture", 5)
	if err != nil {
		t.Fatal(err)
	}
	for i := 0; i < 10; i++ {
		if err = r.Write(make([]int16, 160)); err != nil {
			t.Fatal(err)
		}
	}
	if len(events) != 1 {
		t.Fatal("PCM writes flooded notifications", events)
	}
	if err = r.Finish(""); err != nil {
		t.Fatal(err)
	}
	if len(events) != 2 || events[1] != "recording.finished" {
		t.Fatal(events)
	}
}
