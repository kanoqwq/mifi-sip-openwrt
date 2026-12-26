package e5

import (
	"context"
	"os"
	"testing"
)

func TestSendSMSPreservesUTF8NewlinesAndSIM(t *testing.T) {
	body := "中文\nnext\r\nlast"
	b := Backend{RunSMS: func(ctx context.Context, args ...string) ([]byte, error) {
		if len(args) != 3 || args[0] != "+123456" || args[2] != "1" {
			t.Fatal(args)
		}
		raw, err := os.ReadFile(args[1])
		if err != nil || string(raw) != body {
			t.Fatal(string(raw), err)
		}
		info, _ := os.Stat(args[1])
		if info.Mode().Perm() != 0600 {
			t.Fatal("text file permissions")
		}
		return []byte(`{"ok":true}`), nil
	}}
	if err := b.SendSMS(context.Background(), "+123456", body, 1); err != nil {
		t.Fatal(err)
	}
	if err := b.SendSMS(context.Background(), "123;rm", body, 1); err == nil {
		t.Fatal("unsafe number accepted")
	}
}
