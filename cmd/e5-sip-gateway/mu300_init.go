package main

import (
	"encoding/json"
	"os"
	"path/filepath"

	"github.com/kanoqwq/e5-sip-gateway/internal/media"
)

func initMU300Profile(dir, model string) error {
	path := filepath.Join(dir, "media.json")
	if _, err := os.Stat(path); err == nil {
		return nil
	} else if !os.IsNotExist(err) {
		return err
	}
	raw, err := json.MarshalIndent(media.MU300Profile(model), "", "  ")
	if err != nil {
		return err
	}
	return installMediaProfile(dir, append(raw, '\n'))
}
