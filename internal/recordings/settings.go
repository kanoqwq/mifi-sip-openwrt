package recordings

import (
	"bytes"
	"encoding/json"
	"errors"
	"io"
	"os"
	"path/filepath"
)

type Settings struct {
	Automatic bool `json:"automatic"`
}

func (m *Manager) Init() error {
	m.mu.Lock()
	defer m.mu.Unlock()
	if m.settingsLoaded {
		return nil
	}
	path := filepath.Join(m.Store.Root, "recording-settings.json")
	info, err := os.Lstat(path)
	if os.IsNotExist(err) {
		m.settingsLoaded = true
		return nil
	}
	if err != nil {
		return err
	}
	if !info.Mode().IsRegular() || info.Size() > 1024 {
		return errors.New("invalid_recording_settings")
	}
	raw, err := os.ReadFile(path)
	if err != nil {
		return err
	}
	d := json.NewDecoder(bytes.NewReader(raw))
	d.DisallowUnknownFields()
	var settings Settings
	if err = d.Decode(&settings); err != nil {
		return err
	}
	if d.Decode(new(any)) != io.EOF {
		return errors.New("invalid_recording_settings")
	}
	m.settings = settings
	m.settingsLoaded = true
	return nil
}

func (m *Manager) SaveSettings(settings Settings) error {
	if err := m.Init(); err != nil {
		return err
	}
	m.mu.Lock()
	defer m.mu.Unlock()
	path := filepath.Join(m.Store.Root, "recording-settings.json")
	f, err := os.CreateTemp(m.Store.Root, ".recording-settings-*")
	if err != nil {
		return err
	}
	defer os.Remove(f.Name())
	err = json.NewEncoder(f).Encode(settings)
	if err == nil {
		err = f.Sync()
	}
	if e := f.Close(); err == nil {
		err = e
	}
	if err != nil {
		return err
	}
	if err = os.Rename(f.Name(), path); err != nil {
		return err
	}
	dir, err := os.Open(m.Store.Root)
	if err != nil {
		return err
	}
	err = dir.Sync()
	dir.Close()
	if err != nil {
		return err
	}
	m.settings = settings
	m.changedLocked()
	if m.settingsChanged == nil {
		m.settingsChanged = make(chan struct{}, 1)
	}
	select {
	case m.settingsChanged <- struct{}{}:
	default:
	}
	return nil
}
