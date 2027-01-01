package mailbox

import (
	"archive/zip"
	"bytes"
	"encoding/binary"
	"encoding/json"
	"math"
	"os"
	"path/filepath"
	"testing"
)

type greetingTestFile struct {
	name   string
	data   []byte
	method uint16
}

func greetingTestBundle(t *testing.T, entries ...greetingTestFile) []byte {
	t.Helper()
	var buf bytes.Buffer
	z := zip.NewWriter(&buf)
	for _, entry := range entries {
		w, e := z.CreateHeader(&zip.FileHeader{Name: entry.name, Method: entry.method})
		if e != nil {
			t.Fatal(e)
		}
		if _, e = w.Write(entry.data); e != nil {
			t.Fatal(e)
		}
	}
	if err := z.Close(); err != nil {
		t.Fatal(err)
	}
	return buf.Bytes()
}
func greetingTestFiles(t *testing.T) (call, source, meta []byte) {
	call = append(Header(uint32(len(DefaultGreeting()))), DefaultGreeting()...)
	source = append(Header(48000), make([]byte, 48000)...)
	binary.LittleEndian.PutUint32(source[24:], 48000)
	binary.LittleEndian.PutUint32(source[28:], 96000)
	for i := 0; i < 24000; i++ {
		binary.LittleEndian.PutUint16(source[44+2*i:], uint16(int16(10000*math.Sin(2*math.Pi*6000*float64(i)/48000))))
	}
	meta, _ = json.Marshal(greetingMeta{Version: 1, MIME: "audio/wav"})
	return
}
func uploadGreetingTest(t *testing.T, s *Store, slot int, data []byte) error {
	t.Helper()
	id, e := s.UploadStart(slot)
	if e != nil {
		return e
	}
	for off := 0; off < len(data); {
		end := off + 16000
		if end > len(data) {
			end = len(data)
		}
		next, err := s.UploadChunk(id, int64(off), data[off:end], end == len(data))
		if err != nil {
			_ = s.UploadCancel(id)
			return err
		}
		if next != int64(end) {
			t.Fatal("wrong upload offset")
		}
		off = end
	}
	return nil
}
func previewGreetingTest(t *testing.T, s *Store, original bool) ([]byte, string) {
	t.Helper()
	var data []byte
	mime := ""
	for {
		part, total, kind, kept, e := s.GreetingAudioChunk(1, int64(len(data)), original)
		if e != nil {
			t.Fatal(e)
		}
		if original && !kept {
			t.Fatal("original source unavailable")
		}
		mime = kind
		data = append(data, part...)
		if int64(len(data)) == total {
			return data, mime
		}
	}
}
func TestGreetingRetainsOriginalBytesAndExistingTelephonePCM(t *testing.T) {
	s := testStore(t)
	call, source, meta := greetingTestFiles(t)
	bundle := greetingTestBundle(t, greetingTestFile{"call.wav", call, zip.Store}, greetingTestFile{"source", source, zip.Store}, greetingTestFile{"meta.json", meta, zip.Store})
	if e := uploadGreetingTest(t, s, 1, bundle); e != nil {
		t.Fatal(e)
	}
	pcm, _, e := s.Greeting(1)
	if e != nil || !bytes.Equal(pcm, call[44:]) {
		t.Fatal("telephone playback changed", e)
	}
	got, mime := previewGreetingTest(t, s, true)
	if mime != "audio/wav" || !bytes.Equal(got, source) {
		t.Fatal("original preview was re-encoded or lost high frequencies")
	}
	legacy, _ := previewGreetingTest(t, s, false)
	if !bytes.Equal(legacy, call) {
		t.Fatal("old client did not receive compatible WAV")
	}
	fresh := &Store{Root: s.Root}
	if e = fresh.Init(); e != nil {
		t.Fatal(e)
	}
	got, _ = previewGreetingTest(t, fresh, true)
	if !bytes.Equal(got, source) {
		t.Fatal("restart lost original")
	}
	info, e := os.Stat(filepath.Join(s.Root, "greeting-1.audio"))
	if e != nil || info.Mode().Perm() != 0600 {
		t.Fatal("greeting not private", e)
	}
	// A malformed replacement cannot replace the existing successful upload.
	if e = uploadGreetingTest(t, fresh, 1, []byte("invalid source")); e == nil {
		t.Fatal("invalid replacement accepted")
	}
	got, _ = previewGreetingTest(t, fresh, true)
	if !bytes.Equal(got, source) {
		t.Fatal("failed upload changed the source")
	}
	if fresh.reserved != 0 {
		t.Fatal("upload reservation leaked")
	}
	// Restore default also clears an older PCM file, so it cannot reappear.
	if e = os.WriteFile(filepath.Join(s.Root, "greeting-1.wav"), call, 0600); e != nil {
		t.Fatal(e)
	}
	if e = fresh.DeleteGreeting(1); e != nil {
		t.Fatal(e)
	}
	got, _, e = fresh.Greeting(1)
	if e != nil || !bytes.Equal(got, DefaultGreeting()) {
		t.Fatal("restore resurrected an old upload", e)
	}
}

func TestGreetingLongerThanThirtySecondsFitsQuota(t *testing.T) {
	callBytes := int64(31 * BytesPerSecond)
	call := append(Header(uint32(callBytes)), make([]byte, int(callBytes))...)
	source := []byte("unchanged source")
	meta, _ := json.Marshal(greetingMeta{Version: 1, MIME: "audio/wav"})
	bundle := greetingTestBundle(t,
		greetingTestFile{"call.wav", call, zip.Store},
		greetingTestFile{"source", source, zip.Store},
		greetingTestFile{"meta.json", meta, zip.Store})
	s := testStore(t)
	if err := uploadGreetingTest(t, s, 0, bundle); err != nil {
		t.Fatal("valid greeting over 30 seconds rejected", err)
	}
	pcm, _, err := s.Greeting(0)
	if err != nil || int64(len(pcm)) != callBytes {
		t.Fatal("long greeting was not retained", len(pcm), err)
	}
}

func TestGreetingBundleRejectsUnsafeOrCorruptMembers(t *testing.T) {
	call, source, meta := greetingTestFiles(t)
	for _, entries := range [][]greetingTestFile{
		{{"../call.wav", call, 0}, {"source", source, 0}, {"meta.json", meta, 0}},
		{{"call.wav", call, 0}, {"source", source, zip.Deflate}, {"meta.json", meta, 0}},
		{{"call.wav", call, 0}, {"source", nil, 0}, {"meta.json", meta, 0}},
		{{"call.wav", call, 0}, {"source", source, 0}, {"meta.json", []byte(`{"version":1,"mime":"text/html"}`), 0}},
		{{"call.wav", call, 0}, {"source", source, 0}, {"meta.json", []byte(`{"version":1,"mime":"audio/wav","path":"/etc/shadow"}`), 0}},
		{{"call.wav", call, 0}, {"call.wav", call, 0}, {"meta.json", meta, 0}},
		{{"call.wav", source, 0}, {"source", source, 0}, {"meta.json", meta, 0}},
		{{"call.wav", call, 0}, {"source", source, 0}, {"meta.json", meta, 0}, {"extra", []byte("x"), 0}},
	} {
		raw := greetingTestBundle(t, entries...)
		if _, _, e := greetingParts(bytes.NewReader(raw), int64(len(raw)), true); e == nil {
			t.Fatal("invalid source bundle accepted")
		}
	}
	raw := greetingTestBundle(t, greetingTestFile{"call.wav", call, 0}, greetingTestFile{"source", source, 0}, greetingTestFile{"meta.json", meta, 0})
	z, _ := zip.NewReader(bytes.NewReader(raw), int64(len(raw)))
	for _, f := range z.File {
		if f.Name == "source" {
			off, _ := f.DataOffset()
			raw[off+100] ^= 1
		}
	}
	if _, _, e := greetingParts(bytes.NewReader(raw), int64(len(raw)), true); e == nil {
		t.Fatal("CRC-corrupt source accepted")
	}
	if _, _, _, _, e := testStore(t).GreetingAudioChunk(1, -1, true); e == nil {
		t.Fatal("negative source offset accepted")
	}
}
