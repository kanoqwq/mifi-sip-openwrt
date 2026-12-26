package main

import (
	"encoding/json"
	"os"
	"path/filepath"
	"reflect"

	"github.com/kanoqwq/e5-sip-gateway/internal/media"
)

func initMU300Profile(dir, model string) error {
	p := media.MU300Profile(model)
	raw, err := json.MarshalIndent(p, "", "  ")
	if err != nil {
		return err
	}
	path := filepath.Join(dir, "media.json")
	if previous, e := os.ReadFile(path); e == nil {
		// Promote only our exact former trial default. Keep all custom routes,
		// metadata and deliberate user overrides; neither model nor build ID
		// is used as a compatibility condition.
		var old map[string]any
		if json.Unmarshal(previous, &old) != nil {
			return nil
		}
		legacy := p
		legacy.Model, _ = old["model"].(string)
		legacy.Validated = false
		legacy.Evidence = "F50 plugin-owned DSP and simultaneous 16k uplink/48k stereo dump measured 2026-11-18; end-to-end speech pending"
		x, _ := json.Marshal(legacy)
		var wanted map[string]any
		json.Unmarshal(x, &wanted)
		if !reflect.DeepEqual(old, wanted) {
			return nil
		}
		f, e := os.CreateTemp(dir, ".mu300-profile-*")
		if e != nil {
			return e
		}
		defer os.Remove(f.Name())
		if _, e = f.Write(append(raw, '\n')); e == nil {
			e = f.Sync()
		}
		if closeErr := f.Close(); e == nil {
			e = closeErr
		}
		if e != nil {
			return e
		}
		return os.Rename(f.Name(), path)
	} else if !os.IsNotExist(e) {
		return e
	}
	return installMediaProfile(dir, append(raw, '\n'))
}
