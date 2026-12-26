//go:build linux && (arm64 || amd64)

package main

import (
	"encoding/json"
	"errors"
	"os"
	"path/filepath"
)

type routeJournal struct {
	Card     int
	BootID   string
	Controls []saved
}

func (j routeJournal) save(path string) error {
	raw, err := json.Marshal(j)
	if err != nil {
		return err
	}
	f, err := os.CreateTemp(filepath.Dir(path), ".mu300-pcm-journal-")
	if err != nil {
		return err
	}
	defer os.Remove(f.Name())
	if _, err = f.Write(raw); err == nil {
		err = f.Sync()
	}
	if e := f.Close(); err == nil {
		err = e
	}
	if err != nil {
		return err
	}
	return os.Rename(f.Name(), path)
}

func (j routeJournal) restore(path, boot string, mixer func(int, string, string) (string, error)) error {
	if j.BootID != boot || j.Card < 0 || j.Card > 255 {
		return errors.New("diagnostic journal belongs to another boot/card")
	}
	var failure error
	for i := len(j.Controls) - 1; i >= 0; i-- {
		s := j.Controls[i]
		_, err := mixer(j.Card, s.Name, s.Value)
		failure = errors.Join(failure, err)
	}
	if failure != nil {
		return failure
	}
	return os.Remove(path)
}
