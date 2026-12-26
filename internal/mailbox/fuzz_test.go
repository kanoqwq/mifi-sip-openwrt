package mailbox

import (
	"archive/zip"
	"bytes"
	"testing"
)

func FuzzGreetingParts(f *testing.F) {
	wave := append(Header(4), []byte{0, 0, 1, 0}...)
	var bundle bytes.Buffer
	z := zip.NewWriter(&bundle)
	for _, part := range []struct {
		name string
		data []byte
	}{{"call.wav", wave}, {"source", []byte("fixture original")}, {"meta.json", []byte(`{"version":1,"mime":"audio/mpeg"}`)}} {
		w, err := z.CreateHeader(&zip.FileHeader{Name: part.name, Method: zip.Store})
		if err != nil {
			f.Fatal(err)
		}
		if _, err = w.Write(part.data); err != nil {
			f.Fatal(err)
		}
	}
	if err := z.Close(); err != nil {
		f.Fatal(err)
	}
	for _, seed := range [][]byte{nil, wave, bundle.Bytes(), []byte("PK\x03\x04broken")} {
		f.Add(seed)
	}
	f.Fuzz(func(t *testing.T, data []byte) {
		if len(data) > 1<<20 {
			return
		}
		call, source, err := greetingParts(bytes.NewReader(data), int64(len(data)), true)
		if err != nil {
			return
		}
		for _, p := range []greetingPart{call, source} {
			if p.offset < 0 || p.size <= 0 || p.offset > int64(len(data)) || p.size > int64(len(data))-p.offset {
				t.Fatal("accepted out-of-bounds audio")
			}
		}
	})
}
