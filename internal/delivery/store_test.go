package delivery

import (
	"sync"
	"testing"
	"time"
)

func TestSlowSubmissionDoesNotBlockAcceptanceOfAnotherTransaction(t *testing.T) {
	s := &Store{Root: t.TempDir()}
	first := make(chan struct{})
	release := make(chan struct{})
	var wg sync.WaitGroup
	wg.Add(1)
	go func() {
		defer wg.Done()
		_, e := s.Once("first", func() error { close(first); <-release; return nil })
		if e != nil {
			t.Error(e)
		}
	}()
	<-first
	second := make(chan struct{})
	wg.Add(1)
	go func() {
		defer wg.Done()
		_, e := s.Once("second", func() error { close(second); return nil })
		if e != nil {
			t.Error(e)
		}
	}()
	select {
	case <-second:
	case <-time.After(time.Second):
		close(release)
		wg.Wait()
		t.Fatal("an in-flight modem submission locked unrelated durable acceptance")
	}
	close(release)
	wg.Wait()
}
