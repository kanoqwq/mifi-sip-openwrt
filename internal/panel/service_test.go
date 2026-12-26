package panel

import (
	"archive/zip"
	"bytes"
	"context"
	"encoding/base64"
	"encoding/json"
	"net"
	"path/filepath"
	"strings"
	"testing"

	"github.com/kanoqwq/e5-sip-gateway/internal/config"
	"github.com/kanoqwq/e5-sip-gateway/internal/gateway"
	"github.com/kanoqwq/e5-sip-gateway/internal/mailbox"
	"github.com/kanoqwq/e5-sip-gateway/internal/media"
	"github.com/kanoqwq/e5-sip-gateway/internal/recordings"
)

func TestOriginalGreetingManagementRoundTrip(t *testing.T) {
	store := &mailbox.Store{Root: filepath.Join(t.TempDir(), "mailbox")}
	if e := store.Init(); e != nil {
		t.Fatal(e)
	}
	svc := &Service{Store: store}
	invoke := func(method string, v any) map[string]any {
		raw, _ := json.Marshal(v)
		value, e := svc.Invoke(context.Background(), method, raw)
		if e != nil {
			t.Fatal(method, e)
		}
		return value.(map[string]any)
	}
	pcm := mailbox.DefaultGreeting()
	call := append(mailbox.Header(uint32(len(pcm))), pcm...)
	// The gateway keeps encoded source bytes opaque. Its preview API must not
	// return the PCM copy or falsely describe an MP3 as WAV.
	source := append([]byte("ID3"), bytes.Repeat([]byte{0x79, 0xa0, 0x28}, 20000)...)
	var packed bytes.Buffer
	z := zip.NewWriter(&packed)
	for _, entry := range []struct {
		name string
		data []byte
	}{
		{"call.wav", call}, {"source", source}, {"meta.json", []byte(`{"version":1,"mime":"audio/mpeg"}`)},
	} {
		f, e := z.CreateHeader(&zip.FileHeader{Name: entry.name, Method: zip.Store})
		if e != nil {
			t.Fatal(e)
		}
		if _, e = f.Write(entry.data); e != nil {
			t.Fatal(e)
		}
	}
	if e := z.Close(); e != nil {
		t.Fatal(e)
	}
	id := invoke("greeting_start", map[string]any{"slot": 1})["id"].(string)
	data := packed.Bytes()
	for off := 0; off < len(data); {
		end := off + 16000
		if end > len(data) {
			end = len(data)
		}
		v := invoke("greeting_chunk", map[string]any{"id": id, "offset": off, "data": base64.StdEncoding.EncodeToString(data[off:end]), "final": end == len(data)})
		if v["offset"] != int64(end) {
			t.Fatal("upload acknowledgement", v)
		}
		off = end
	}
	for _, original := range []bool{false, true} {
		var got []byte
		for {
			v := invoke("greeting_audio", map[string]any{"slot": 1, "offset": len(got), "original": original})
			mime := "audio/wav"
			if original {
				mime = "audio/mpeg"
			}
			if v["mime"] != mime || v["original"] != original {
				t.Fatal("preview source metadata", v["mime"], v["original"])
			}
			chunk, e := base64.StdEncoding.DecodeString(v["data"].(string))
			if e != nil {
				t.Fatal(e)
			}
			got = append(got, chunk...)
			if int64(len(got)) == v["total"] {
				break
			}
		}
		want := call
		if original {
			want = source
		}
		if !bytes.Equal(got, want) {
			t.Fatal("preview bytes changed", original)
		}
	}
}

type audio struct{}

func (audio) Ready() error          { return nil }
func (audio) RecordingReady() error { return nil }
func (audio) Reserve(context.Context, int, net.IP) (media.Stream, error) {
	panic("management must not open PCM")
}
func TestManagementRoundTripAndPrivateDownload(t *testing.T) {
	root := filepath.Join(t.TempDir(), "mailbox")
	store := &mailbox.Store{Root: root}
	if err := store.Init(); err != nil {
		t.Fatal(err)
	}
	cfg := config.Default()
	g, err := gateway.New(cfg)
	if err != nil {
		t.Fatal(err)
	}
	defer g.Close()
	g.Media = audio{}
	service := &Service{Store: store, Gateway: g, Controller: mailbox.NewController(g, store)}
	invoke := func(method string, data any) (any, error) {
		raw, e := json.Marshal(data)
		if e != nil {
			t.Fatal(e)
		}
		return service.Invoke(context.Background(), method, raw)
	}
	settings := mailbox.Defaults()
	settings.Slots[1].Enabled = true
	raw, _ := json.Marshal(settings)
	if _, err = invoke("mailbox_save", map[string]any{"settings": string(raw)}); err != nil {
		t.Fatal(err)
	}
	rec, err := store.Begin(1, "12345", 5)
	if err != nil {
		t.Fatal(err)
	}
	rec.Write(make([]int16, 160))
	rec.Finish("")
	if _, err = invoke("mailbox_edit", map[string]any{"id": rec.ID, "title": "fixture title", "note": "notes", "read": true}); err != nil {
		t.Fatal(err)
	}
	value, err := invoke("mailbox_list", map[string]any{"search": "fixture", "offset": 0})
	if err != nil {
		t.Fatal(err)
	}
	rows := value.(map[string]any)
	if rows["total"] != 1 || rows["ready"] != true {
		t.Fatal(rows)
	}
	value, err = invoke("mailbox_audio", map[string]any{"id": rec.ID, "offset": 0})
	if err != nil {
		t.Fatal(err)
	}
	data, err := base64.StdEncoding.DecodeString(value.(map[string]any)["data"].(string))
	if err != nil || string(data[:4]) != "RIFF" {
		t.Fatal(err)
	}
	for _, method := range []string{"greeting_start", "greeting_audio", "greeting_delete"} {
		if _, err = invoke(method, map[string]any{"slot": -1}); err == nil {
			t.Fatal("invalid slot accepted", method)
		}
	}
	if _, err = invoke("mailbox_audio", map[string]any{"id": "../../config.json", "offset": 0}); err == nil {
		t.Fatal("path traversal")
	}
	if _, err = invoke("mailbox_list", map[string]any{"surprise": true}); err == nil {
		t.Fatal("unknown field")
	}
	if _, err = invoke("mailbox_list", map[string]any{"search": strings.Repeat("x", 257)}); err == nil {
		t.Fatal("unbounded search")
	}
	if _, err = invoke("mailbox_delete", map[string]any{"id": rec.ID}); err != nil {
		t.Fatal(err)
	}
}

func TestCallRecordingManagementUsesSeparatePrivateStore(t *testing.T) {
	store := &mailbox.Store{Root: filepath.Join(t.TempDir(), "recordings"), RecordingLimit: 3600}
	if e := store.Init(); e != nil {
		t.Fatal(e)
	}
	g, e := gateway.New(config.Default())
	if e != nil {
		t.Fatal(e)
	}
	defer g.Close()
	m := &recordings.Manager{Store: store, Gateway: g}
	svc := &Service{Records: m, Gateway: g}
	invoke := func(method string, v any) (any, error) {
		b, _ := json.Marshal(v)
		return svc.Invoke(context.Background(), method, b)
	}
	r, e := store.Begin(1, "12345", 601)
	if e != nil {
		t.Fatal(e)
	}
	r.Write([]int16{1000, -1000})
	r.Finish("")
	if _, e = invoke("recordings_edit", map[string]any{"id": r.ID, "title": "Call title", "note": "Call note", "read": true}); e != nil {
		t.Fatal(e)
	}
	v, e := invoke("recordings_list", map[string]any{"search": "Call note", "offset": 0})
	if e != nil || v.(map[string]any)["total"] != 1 {
		t.Fatal(v, e)
	}
	if _, e = invoke("recordings_audio", map[string]any{"id": r.ID, "offset": 0}); e != nil {
		t.Fatal(e)
	}
	if _, e = invoke("recordings_audio", map[string]any{"id": "../config.json", "offset": 0}); e == nil {
		t.Fatal("path traversal")
	}
	if _, e = invoke("recordings_start", map[string]any{"id": "stale-call"}); e == nil {
		t.Fatal("recorded without connected call")
	}
	if _, e = invoke("recordings_delete", map[string]any{"id": r.ID}); e != nil {
		t.Fatal(e)
	}
}
