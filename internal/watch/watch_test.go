package watch

import (
	"context"
	"os"
	"path/filepath"
	"testing"
	"time"
)

func TestOpenWriterTriggersWithoutCloseOrTimer(t *testing.T) {
	path := filepath.Join(t.TempDir(), "nr0.log")
	f, err := os.Create(path)
	if err != nil {
		t.Fatal(err)
	}
	defer f.Close()
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()
	events := make(chan struct{}, 16)
	done := make(chan error, 1)
	go func() { done <- Files(ctx, []string{path}, func(string) { events <- struct{}{} }) }()
	select {
	case <-events:
	case <-time.After(time.Second):
		t.Fatal("not ready")
	}
	if _, err = f.WriteString("^CONN: 1\n"); err != nil {
		t.Fatal(err)
	}
	select {
	case <-events:
	case <-time.After(time.Second):
		t.Fatal("persistent owner write missed")
	}
	cancel()
	select {
	case err = <-done:
		if err != nil {
			t.Fatal(err)
		}
	case <-time.After(time.Second):
		t.Fatal("watcher leaked")
	}
}

func TestAtomicReplacementAndCancellation(t *testing.T) {
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()
	path := filepath.Join(t.TempDir(), "state.json")
	events := make(chan string, 10)
	done := make(chan error, 1)
	go func() { done <- Files(ctx, []string{path}, func(p string) { events <- p }) }()
	select {
	case <-events:
	case <-time.After(time.Second):
		t.Fatal("missing initial event")
	}
	temp := path + ".tmp"
	if err := os.WriteFile(temp, []byte("{}"), 0600); err != nil {
		t.Fatal(err)
	}
	if err := os.Rename(temp, path); err != nil {
		t.Fatal(err)
	}
	select {
	case <-events:
	case <-time.After(time.Second):
		t.Fatal("atomic replacement missed")
	}
	cancel()
	select {
	case err := <-done:
		if err != nil {
			t.Fatal(err)
		}
	case <-time.After(time.Second):
		t.Fatal("watch did not cancel")
	}
}

func TestDirectoryWatchSeesNewNativeSMSFiles(t *testing.T) {
	dir := filepath.Join(t.TempDir(), "msg")
	if err := os.Mkdir(dir, 0700); err != nil {
		t.Fatal(err)
	}
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()
	events := make(chan string, 16)
	done := make(chan error, 1)
	go func() { done <- Files(ctx, []string{dir + "/"}, func(p string) { events <- p }) }()
	select {
	case <-events:
	case <-time.After(time.Second):
		t.Fatal("no initial inbox observation")
	}
	os.WriteFile(filepath.Join(dir, "000001.part"), []byte("fixture"), 0600)
	os.Rename(filepath.Join(dir, "000001.part"), filepath.Join(dir, "000001"))
	select {
	case p := <-events:
		if p != dir+"/" {
			t.Fatal(p)
		}
	case <-time.After(time.Second):
		t.Fatal("new message did not wake directory observer")
	}
	cancel()
	select {
	case err := <-done:
		if err != nil {
			t.Fatal(err)
		}
	case <-time.After(time.Second):
		t.Fatal("directory observer did not stop")
	}
}
