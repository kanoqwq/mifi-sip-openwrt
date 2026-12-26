package sip

import (
	"strings"
	"testing"
)

func TestDigestComparisonAcceptsCaseButNotMalformedOrWrongLength(t *testing.T) {
	want := md5hex("fixture")
	for _, supplied := range []string{want, strings.ToUpper(want)} {
		if !equalDigest(want, supplied) {
			t.Fatal("valid case rejected")
		}
	}
	for _, supplied := range []string{"", want[:31], want + "0", strings.Repeat("g", 32), md5hex("different")} {
		if equalDigest(want, supplied) {
			t.Fatal("invalid digest accepted")
		}
	}
}

func FuzzSIPMessage(f *testing.F) {
	f.Add([]byte("OPTIONS sip:fixture SIP/2.0\r\nVia: SIP/2.0/UDP 127.0.0.1\r\nFrom: <sip:fixture>\r\nTo: <sip:gateway>\r\nCall-ID: fixture\r\nCSeq: 1 OPTIONS\r\nContent-Length: 0\r\n\r\n"))
	f.Add([]byte("\r\n"))
	f.Add([]byte{0xff, 0, 0x0a})
	f.Fuzz(func(t *testing.T, data []byte) {
		if len(data) > 65536 {
			return
		}
		if m, err := ParseMessage(data); err == nil {
			_ = m.Bytes()
		}
	})
}
