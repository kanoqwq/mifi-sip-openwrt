//go:build linux && (arm64 || amd64)

package media

import (
	"context"
	"encoding/json"
	"os"
	"os/exec"
	"path/filepath"
	"reflect"
	"testing"
)

func TestMU300SceneReplaysClockAndRestoresHoldLast(t *testing.T) {
	b, state, events := bridgeFixture(t)
	a := b.owner
	a.MU300 = true
	a.AllowUnvalidated = true
	a.MU300Ready = func() error { return nil }
	profile := MU300Profile("f50")
	writeFixtureJSON(t, a.ProfilePath, profile)
	os.WriteFile(a.ModelPath, []byte("f50"), 0600)
	os.WriteFile(a.BoardPath, []byte("sprd,ums9620\x00"), 0600)
	os.WriteFile(a.PCMPath, []byte("03-53: FE_ST_VOICE_PCM_P (*) : : playback 1\n03-16: FE_ST_DUMP (*) : : capture 1\n"), 0600)
	writeFixtureJSON(t, a.NativeStatusPath, map[string]any{"observer_ready": true, "calls": []map[string]any{{"id": "mu300-call", "state": "active", "card": 1}}})
	initial := map[string]string{}
	enums := map[string][]string{}
	for _, r := range profile.Routes {
		if r.Name == "VBC DAC1 DSP MDG Set" {
			initial[r.Name] = "0,0"
		} else if r.Value == "1" {
			initial[r.Name] = "off"
		} else {
			initial[r.Name] = "0"
			enums[r.Name] = []string{"FIXTURE_OTHER", r.Value}
		}
	}
	writeFixtureJSON(t, state, initial)
	meta := filepath.Join(filepath.Dir(state), "enums.json")
	writeFixtureJSON(t, meta, enums)
	t.Setenv("E5_FIXTURE_ENUMS", meta)
	body := `#!/usr/bin/env python3
import os,sys,json,pathlib
p=pathlib.Path(os.environ['E5_FIXTURE_STATE']);s=json.loads(p.read_text());enums=json.loads(pathlib.Path(os.environ['E5_FIXTURE_ENUMS']).read_text());name=sys.argv[4].removeprefix('name=')
if sys.argv[3]=='cset':
 v=sys.argv[5]
 with open(os.environ['E5_FIXTURE_EVENTS'],'a') as f:f.write(json.dumps({'name':name,'value':v})+'\n')
 if name in enums:v=str(enums[name].index(v)) if v in enums[name] else v
 elif name!='VBC DAC1 DSP MDG Set':v={'1':'on','0':'off'}.get(v,v)
 s[name]=v;p.write_text(json.dumps(s))
if name in enums:
 print('; type=ENUMERATED,access=rw------,values=1,items='+str(len(enums[name])))
 for i,v in enumerate(enums[name]):print("; Item #%d '%s'"%(i,v))
elif name=='VBC DAC1 DSP MDG Set':print('; type=INTEGER,values=2,min=0,max=8191')
else:print('; type=BOOLEAN,values=1')
print(': values='+s[name])
`
	os.WriteFile(filepath.Join(filepath.Dir(state), "amixer"), []byte(body), 0755)
	a.mainCommand = func(ctx context.Context) (*exec.Cmd, error) {
		return exec.CommandContext(ctx, "python3", "-c", `import os,sys,json,signal
with open(os.environ['E5_FIXTURE_EVENTS'],'a') as f:f.write(json.dumps({'name':'MAIN','value':'start'})+'\n')
signal.signal(signal.SIGTERM,lambda *_:sys.exit(0));print('E5-SIP-PRO-MAIN-VOICE-READY',flush=True);sys.stdin.buffer.read()`), nil
	}
	a.nativeControlReapply = func(context.Context, string, string, string) (string, error) {
		t.Error("MU300 replayed an E5 calibration word")
		return "", nil
	}
	if err := b.Start(context.Background()); err != nil {
		t.Fatal(err)
	}
	writes := nativeEvents(t, events)
	started := false
	replayed := map[string]bool{}
	for _, e := range writes {
		if e["name"] == "MAIN" {
			started = true
			continue
		}
		if started && (e["name"] == "VBC_IIS_MASTER_ENALBE" || e["name"] == "VBC_IIS_MST_SEL_0_TYPE" || e["name"] == "VBC_IIS_MST_SEL_1_TYPE") {
			replayed[e["name"]] = true
		}
	}
	if !started || len(replayed) != 3 {
		t.Fatal("clock was not replayed after main START", writes)
	}
	b.Close()
	var restored map[string]string
	raw, _ := os.ReadFile(state)
	json.Unmarshal(raw, &restored)
	if !reflect.DeepEqual(restored, initial) {
		t.Fatal("routes leaked", restored, initial)
	}
	writes = nativeEvents(t, events)
	if writes[len(writes)-1]["name"] != "agdsp_access_en" {
		t.Fatal("power hold released before routes", writes)
	}
}

func TestMU300ProfileDoesNotBypassTrialOrBoardAndGeometryChecks(t *testing.T) {
	b, _, _ := bridgeFixture(t)
	a := b.owner
	a.MU300 = true
	p := MU300Profile("f50")
	p.Validated = false // A deliberately unvalidated override still requires trial mode.
	writeFixtureJSON(t, a.ProfilePath, p)
	os.WriteFile(a.ModelPath, []byte("f50"), 0600)
	os.WriteFile(a.BoardPath, []byte("sprd,ums9620\x00"), 0600)
	if _, err := a.profile(); err == nil {
		t.Fatal("trial profile enabled by default")
	}
	a.AllowUnvalidated = true
	if _, err := a.profile(); err != nil {
		t.Fatal(err)
	}
	p.CaptureRate = 8000
	writeFixtureJSON(t, a.ProfilePath, p)
	if _, err := a.profile(); err == nil {
		t.Fatal("dump misread as native 8k PCM")
	}
	p = MU300Profile("f50")
	p.Routes = append(p.Routes, p.Routes[0])
	writeFixtureJSON(t, a.ProfilePath, p)
	if _, err := a.profile(); err == nil {
		t.Fatal("duplicate route accepted")
	}
	p = MU300Profile("f50")
	writeFixtureJSON(t, a.ProfilePath, p)
	a.MU300 = false
	if _, err := a.profile(); err == nil {
		t.Fatal("MU300 profile crossed into E5")
	}
}
