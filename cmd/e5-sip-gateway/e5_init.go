package main

import (
	"bytes"
	"encoding/json"
	"errors"
	"os"
	"path/filepath"
	"strings"

	"github.com/kanoqwq/e5-sip-gateway/internal/media"
)

func initE5Profile(dir string) error {
	return initE5ProfileFrom(dir, "/etc/e5/device-profile", "/proc/device-tree/compatible", "/usr/share/e5-sip/media")
}

func initE5ProfileFrom(dir, modelPath, boardPath, profilesDir string) error {
	if _, err := os.Stat(filepath.Join(dir, "media.json")); err == nil {
		return nil
	} else if !os.IsNotExist(err) {
		return err
	}
	model, err := os.ReadFile(modelPath)
	if os.IsNotExist(err) {
		return nil // Generic E5 installations retain explicit profile setup.
	} else if err != nil {
		return err
	}
	name := strings.TrimSpace(string(model))
	if name != "t551m" {
		return nil // Do not infer another model's audio routing from its SoC.
	}
	raw, err := os.ReadFile(filepath.Join(profilesDir, name+".json"))
	if err != nil {
		return err
	}
	var profile media.Profile
	if json.Unmarshal(raw, &profile) != nil || profile.Version != 1 || !profile.Validated ||
		profile.Backend != "e5" || profile.Model != name || strings.TrimSpace(profile.Evidence) == "" || profile.Compatible == "" {
		return errors.New("invalid_e5_media_template")
	}
	board, err := os.ReadFile(boardPath)
	if err != nil {
		return err
	}
	if !bytesContainCompatible(board, profile.Compatible) {
		return errors.New("media_profile_board_mismatch")
	}
	return installMediaProfile(dir, raw)
}

func bytesContainCompatible(board []byte, compatible string) bool {
	for _, value := range bytes.Split(board, []byte{0}) {
		if string(value) == compatible {
			return true
		}
	}
	return false
}
