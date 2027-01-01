package mailbox

import (
	"bytes"
	"encoding/json"
	"os"
	"path/filepath"
	"reflect"
	"testing"
	"time"
)

func TestGreetingDelayDefaultsMigrationBoundariesAndExplicitZero(t *testing.T) {
	s := testStore(t)
	old := []byte(`{"slots":[{"enabled":true,"delay":10,"ring_budget":30,"max_seconds":120},{"enabled":false,"delay":11,"ring_budget":30,"max_seconds":60}]}`)
	if err := os.WriteFile(filepath.Join(s.Root, "settings.json"), old, 0600); err != nil {
		t.Fatal(err)
	}
	v, err := s.Settings()
	if err != nil || v.Slots[0].GreetingDelayMS != 500 || v.Slots[1].GreetingDelayMS != 500 || !v.Slots[0].Enabled || v.Slots[1].Delay != 11 {
		t.Fatal("old configuration lost or default absent", v, err)
	}
	for _, ms := range []int{0, 1, 500, 10000} {
		v.Slots[0].GreetingDelayMS = ms
		if err = s.SaveSettings(v); err != nil {
			t.Fatal(err)
		}
		got, e := s.Settings()
		if e != nil || !reflect.DeepEqual(got, v) {
			t.Fatal("delay did not persist", ms, got, e)
		}
	}
	for _, ms := range []int{-1, 10001} {
		v.Slots[1].GreetingDelayMS = ms
		if err = s.SaveSettings(v); err == nil {
			t.Fatal("invalid greeting delay accepted", ms)
		}
	}
	for _, raw := range []string{`{"greeting_delay_ms":0.5}`, `{"greeting_delay_ms":500,"unexpected":true}`} {
		var slot SlotSettings
		if json.Unmarshal([]byte(raw), &slot) == nil {
			t.Fatal("fraction/unknown setting accepted")
		}
	}
}

func testStore(t *testing.T) *Store {
	t.Helper()
	s := &Store{Root: filepath.Join(t.TempDir(), "mailbox")}
	if err := s.Init(); err != nil {
		t.Fatal(err)
	}
	return s
}
func TestRecordingCRUDAndPrivateAudioChunks(t *testing.T) {
	s := testStore(t)
	r, err := s.Begin(1, "12345", 5)
	if err != nil {
		t.Fatal(err)
	}
	if err = s.Delete(r.ID); err == nil {
		t.Fatal("deleted active recording")
	}
	if err = r.Write(make([]int16, SampleRate)); err != nil {
		t.Fatal(err)
	}
	if err = s.Edit(r.ID, "A title", "private notes", true); err != nil {
		t.Fatal(err)
	}
	if err = r.Finish(""); err != nil {
		t.Fatal(err)
	}
	rows, err := s.List()
	if err != nil || len(rows) != 1 || rows[0].State != "saved" || rows[0].Slot != 1 || rows[0].Seconds != 1 || !rows[0].Read || rows[0].Title != "A title" {
		t.Fatal(rows, err)
	}
	var audio []byte
	for {
		chunk, total, e := s.AudioChunk(r.ID, int64(len(audio)))
		if e != nil {
			t.Fatal(e)
		}
		audio = append(audio, chunk...)
		if int64(len(audio)) == total {
			break
		}
	}
	if _, err = Inspect(bytes.NewReader(audio), int64(len(audio)), 5*BytesPerSecond); err != nil {
		t.Fatal(err)
	}
	for _, path := range []string{s.meta(r.ID), s.audio(r.ID)} {
		info, e := os.Stat(path)
		if e != nil || info.Mode().Perm()&0077 != 0 {
			t.Fatal("public recording", info, e)
		}
	}
	if err = s.Delete(r.ID); err != nil {
		t.Fatal(err)
	}
	rows, err = s.List()
	if err != nil || len(rows) != 0 {
		t.Fatal(rows, err)
	}
}
func TestGreetingUploadIsBoundedOrderedAndSlotScoped(t *testing.T) {
	s := testStore(t)
	pcm := DefaultGreeting()
	wave := append(Header(uint32(len(pcm))), pcm...)
	id, err := s.UploadStart(1)
	if err != nil {
		t.Fatal(err)
	}
	if _, err = s.UploadChunk(id, 2, wave, false); err == nil {
		t.Fatal("accepted wrong offset")
	}
	n, err := s.UploadChunk(id, 0, wave[:100], false)
	if err != nil || n != 100 {
		t.Fatal(n, err)
	}
	if _, err = s.UploadChunk(id, n, wave[100:], true); err != nil {
		t.Fatal(err)
	}
	got, _, err := s.Greeting(1)
	if err != nil || !bytes.Equal(got, pcm) {
		t.Fatal("greeting corrupted", err)
	}
	if _, err = os.Stat(filepath.Join(s.Root, "greeting-0.wav")); !os.IsNotExist(err) {
		t.Fatal("other slot overwritten")
	}
	id, err = s.UploadStart(0)
	if err != nil {
		t.Fatal(err)
	}
	if _, err = s.UploadChunk(id, 0, []byte("not a WAV"), true); err == nil {
		t.Fatal("accepted invalid WAV")
	}
	if err = s.UploadCancel(id); err != nil {
		t.Fatal(err)
	}
	if s.reserved != 0 {
		t.Fatal("quota reservation leaked", s.reserved)
	}
}
func TestRecoveryPreservesPartialRecordingWithoutReanswering(t *testing.T) {
	s := testStore(t)
	r, err := s.Begin(0, "anonymous", 5)
	if err != nil {
		t.Fatal(err)
	}
	if err = r.Write(make([]int16, 160)); err != nil {
		t.Fatal(err)
	}
	r.file.Close()
	fresh := &Store{Root: s.Root}
	if err = fresh.Init(); err != nil {
		t.Fatal(err)
	}
	rows, err := fresh.List()
	if err != nil || len(rows) != 1 || rows[0].State != "interrupted" || rows[0].Seconds != 0.02 {
		t.Fatal(rows, err)
	}
	if _, _, err = fresh.AudioChunk(r.ID, 0); err != nil {
		t.Fatal(err)
	}
}
func TestTraversalSymlinksQuotaAndRingBudgetAreRejected(t *testing.T) {
	s := testStore(t)
	for _, id := range []string{"../settings", "", "ABC"} {
		if _, _, err := s.AudioChunk(id, 0); err == nil {
			t.Fatal("unsafe id", id)
		}
	}
	if err := os.Symlink("/dev/null", filepath.Join(s.Root, "greeting-0.wav")); err != nil {
		t.Fatal(err)
	}
	if _, _, err := s.Greeting(0); err == nil {
		t.Fatal("followed symlink")
	}
	os.Remove(filepath.Join(s.Root, "greeting-0.wav"))
	s.reserved = Quota
	if _, err := s.Begin(0, "", 5); err == nil {
		t.Fatal("ignored quota")
	}
	s.reserved = 0
	v := Defaults()
	v.Slots[0].Delay = v.Slots[0].RingBudget
	if err := s.SaveSettings(v); err == nil {
		t.Fatal("answered after ring budget")
	}
	v = Defaults()
	v.Slots[1].Enabled = true
	if err := s.SaveSettings(v); err != nil {
		t.Fatal(err)
	}
	got, err := s.Settings()
	if err != nil || !reflect.DeepEqual(got, v) {
		t.Fatal(got, err)
	}
}

func TestCorruptIndexDoesNotHideOtherMessagesOrPreventBackup(t *testing.T) {
	s := testStore(t)
	first, err := s.Begin(0, "", 5)
	if err != nil {
		t.Fatal(err)
	}
	first.Write(make([]int16, 160))
	first.Finish("")
	second, err := s.Begin(1, "", 5)
	if err != nil {
		t.Fatal(err)
	}
	second.Write(make([]int16, 160))
	second.Finish("")
	if err = os.WriteFile(s.meta(first.ID), []byte("broken index"), 0600); err != nil {
		t.Fatal(err)
	}
	rows, err := s.List()
	if err != nil || len(rows) != 2 {
		t.Fatal(rows, err)
	}
	for _, row := range rows {
		if row.ID == first.ID && (row.State != "error" || row.Slot != -1) {
			t.Fatal("guessed corrupt slot", row)
		}
	}
	if _, _, err = s.AudioChunk(first.ID, 0); err != nil {
		t.Fatal("could not back up valid audio", err)
	}
	if err = s.Delete(first.ID); err != nil {
		t.Fatal(err)
	}
	rows, err = s.List()
	if err != nil || len(rows) != 1 || rows[0].ID != second.ID {
		t.Fatal(rows, err)
	}
}
func TestRenameBeforeIndexCrashRecoversAndExpiredUploadDoesNotHoldQuota(t *testing.T) {
	s := testStore(t)
	r, err := s.Begin(0, "", 5)
	if err != nil {
		t.Fatal(err)
	}
	r.Write(make([]int16, 160))
	r.file.WriteAt(Header(320), 0)
	r.file.Close()
	if err = os.Rename(s.audio(r.ID)+".part", s.audio(r.ID)); err != nil {
		t.Fatal(err)
	}
	fresh := &Store{Root: s.Root}
	if err = fresh.Init(); err != nil {
		t.Fatal(err)
	}
	rows, err := fresh.List()
	if err != nil || len(rows) != 1 || rows[0].State != "interrupted" || rows[0].Seconds != 0.02 {
		t.Fatal(rows, err)
	}
	id, err := fresh.UploadStart(0)
	if err != nil {
		t.Fatal(err)
	}
	fresh.mu.Lock()
	u := fresh.uploads[id]
	u.created = time.Now().Add(-16 * time.Minute)
	fresh.uploads[id] = u
	fresh.mu.Unlock()
	next, err := fresh.UploadStart(1)
	if err != nil {
		t.Fatal(err)
	}
	if _, err = os.Stat(filepath.Join(s.Root, ".upload-"+id)); !os.IsNotExist(err) {
		t.Fatal("stale upload retained", err)
	}
	if err = fresh.UploadCancel(next); err != nil || fresh.reserved != 0 {
		t.Fatal("reservation leaked", err, fresh.reserved)
	}
}

func TestWidebandRecordingRecoveryPreservesRate(t *testing.T) {
	for _, renamed := range []bool{false, true} {
		s := testStore(t)
		r, err := s.BeginAt(0, "", 5, WidebandSampleRate, 0)
		if err != nil {
			t.Fatal(err)
		}
		if err := r.Write(make([]int16, 320)); err != nil {
			t.Fatal(err)
		}
		if renamed {
			if _, err := r.file.WriteAt(headerAt(640, WidebandSampleRate), 0); err != nil {
				t.Fatal(err)
			}
		}
		if err := r.file.Close(); err != nil {
			t.Fatal(err)
		}
		if renamed {
			if err := os.Rename(s.audio(r.ID)+".part", s.audio(r.ID)); err != nil {
				t.Fatal(err)
			}
		}
		fresh := &Store{Root: s.Root}
		if err := fresh.Init(); err != nil {
			t.Fatal(err)
		}
		wave, size, err := fresh.AudioChunk(r.ID, 0)
		if err != nil {
			t.Fatal(err)
		}
		info, err := Inspect(bytes.NewReader(wave), size, Quota)
		rows, listErr := fresh.List()
		if err != nil || info.Rate != WidebandSampleRate || listErr != nil ||
			len(rows) != 1 || rows[0].Seconds != 0.02 || rows[0].State != "interrupted" {
			t.Fatal(renamed, info, err, rows, listErr)
		}
	}
}
