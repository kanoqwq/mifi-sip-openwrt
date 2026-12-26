package proaudio

import (
	"errors"
	"io/fs"
	"testing"
	"testing/fstest"
)

func image(version string) *fstest.MapFile {
	b := make([]byte, 128)
	copy(b, version)
	return &fstest.MapFile{Data: b}
}

func TestFirmwareRecordIsPreferenceNotPrerequisite(t *testing.T) {
	for _, record := range []string{"", "nonsense", "_a\n", "a\n"} {
		root := fstest.MapFS{"dev/block/by-name/l_agdsp_b": image("audio_dsp_image_2026_05_14_15_45")}
		if record != "" {
			root["run/mu300/android-slot"] = &fstest.MapFile{Data: []byte(record)}
		}
		got, err := SelectFirmware(root, "")
		if err != nil || got.Path != "/dev/block/by-name/l_agdsp_b" {
			t.Fatalf("optional record %q blocked available DSP: %#v %v", record, got, err)
		}
	}
}

func TestFirmwareFollowsAvailableAliasThenPreference(t *testing.T) {
	root := fstest.MapFS{
		"run/mu300/android-slot":      &fstest.MapFile{Data: []byte("b\n")},
		"dev/block/by-name/l_agdsp_a": image("audio_dsp_image_2025_03_11_15_45"),
		"dev/block/by-name/l_agdsp_b": image("audio_dsp_image_2026_05_14_15_45"),
	}
	got, err := SelectFirmware(root, "")
	if err != nil || got.Path != "/dev/block/by-name/l_agdsp_b" || got.SelectedBy != "preferred" {
		t.Fatalf("existing preference lost: %#v %v", got, err)
	}
	root["dev/block/by-name/l_agdsp"] = root["dev/block/by-name/l_agdsp_a"]
	got, err = SelectFirmware(root, "")
	if err != nil || got.SelectedBy != "existing-alias" {
		t.Fatalf("firmware alias lost: %#v %v", got, err)
	}
}

func TestBadPreferredImageFallsBackButExplicitChoiceDoesNot(t *testing.T) {
	root := fstest.MapFS{
		"run/mu300/android-slot":      &fstest.MapFile{Data: []byte("b")},
		"dev/block/by-name/l_agdsp_a": image("audio_dsp_image_new_firmware"),
		"dev/block/by-name/l_agdsp_b": image("unrecognized data"),
	}
	got, err := SelectFirmware(root, "")
	if err != nil || got.Path != "/dev/block/by-name/l_agdsp_a" {
		t.Fatalf("invalid preferred image blocked fallback: %#v %v", got, err)
	}
	if _, err = SelectFirmware(root, "b"); !errors.Is(err, ErrFirmwareHeader) {
		t.Fatalf("explicit firmware choice silently replaced: %v", err)
	}
	if _, err = SelectFirmware(root, "../../nr_runtimenv1"); !errors.Is(err, ErrFirmwareChoice) {
		t.Fatalf("unexpected partition accepted: %v", err)
	}
}

type observedFS struct {
	fs.FS
	paths []string
}

func (r *observedFS) Open(path string) (fs.File, error) {
	r.paths = append(r.paths, path)
	return r.FS.Open(path)
}

func TestSelectionReadsOnlyBoundedDSPHeadersAndOptionalRecord(t *testing.T) {
	r := &observedFS{FS: fstest.MapFS{
		"dev/block/by-name/l_agdsp_a": image("audio_dsp_image_future_version"),
	}}
	if _, err := SelectFirmware(r, ""); err != nil {
		t.Fatal(err)
	}
	allowed := map[string]bool{"run/mu300/android-slot": true, "dev/block/by-name/l_agdsp": true, "dev/block/by-name/l_agdsp_a": true}
	for _, path := range r.paths {
		if !allowed[path] {
			t.Fatalf("unexpected device read: %q", path)
		}
	}
}

func TestNoUsableFirmwareOrShortHeader(t *testing.T) {
	r := fstest.MapFS{"dev/block/by-name/l_agdsp_a": &fstest.MapFile{Data: []byte("audio_dsp_image_")}}
	if _, err := SelectFirmware(r, ""); !errors.Is(err, ErrFirmwareUnavailable) {
		t.Fatal(err)
	}
}
