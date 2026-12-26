//go:build linux

package media

import (
	"context"
	"encoding/json"
	"os"
	"os/exec"
	"path/filepath"
	"testing"
)

func nativeFixture(t *testing.T) (string, string, string, string) {
	t.Helper()
	dir := t.TempDir()
	status, routes, state, events := filepath.Join(dir, "status.json"), filepath.Join(dir, "routes.json"), filepath.Join(dir, "state.json"), filepath.Join(dir, "events.jsonl")
	setNativeStatus(t, status, "call-71", 1)
	writeFixtureJSON(t, routes, map[string]any{"PROFILES": []string{"DSP VBC Profile Select", "Audio Structure Profile Select", "NXP Profile Select"}})
	writeFixtureJSON(t, state, map[string]string{"DSP VBC Profile Select": "33685509", "Audio Structure Profile Select": "33685509", "NXP Profile Select": "33685509", "VBC_VOLUME": "7"})
	python, err := exec.LookPath("python3")
	if err != nil {
		t.Fatal(err)
	}
	body := `import os,sys,json,pathlib
p=pathlib.Path(os.environ['E5_FIXTURE_STATE'])
state=json.loads(p.read_text());name=sys.argv[4].removeprefix('name=')
if sys.argv[3]=='cset':
 value=sys.argv[5]
 with open(os.environ['E5_FIXTURE_EVENTS'],'a') as f:f.write(json.dumps({'name':name,'value':value})+'\n')
 if name=='VBC_DSP_VOICE_PCM_PLAY_MODE':value={'VOICE_PCM_PLAY_UPLINK_MIX':'0','VOICE_PCM_PLAY_UPLINK_ONLY':'1'}.get(value,value)
 if name=='VBC_DSP_VOICE_CAPTURE_TYPE':value={'VOICE_CAPTURE_DOWNLINK':'0','VOICE_CAPTURE_UPLINK':'1','VOICE_CAPTURE_UPLINK_DOWNLINK':'2'}.get(value,value)
 if name=='VBC_MUX_ADC3':value={'ADC_IN_DAC1':'5'}.get(value,value)
 if name=='VBC_MUX_ST':value={'ST_IN_ADC2':'4'}.get(value,value)
 if name in ('S_VOICE_PCM_P SWITCH','S_VOICE_CAP_C SWITCH'):value={'1':'on','0':'off'}.get(value,value)
 state[name]=value;p.write_text(json.dumps(state))
 if os.environ.get('E5_FIXTURE_CHANGE_CALL')=='1':
  p=pathlib.Path(os.environ['E5_FIXTURE_STATUS']);s=json.loads(p.read_text());s['calls'][0]['id']='another-call';p.write_text(json.dumps(s))
if name=='VBC_DSP_VOICE_PCM_PLAY_MODE':
 print("  ; type=ENUMERATED,access=rw------,values=1,items=2\n  ; Item #0 'VOICE_PCM_PLAY_UPLINK_MIX'\n  ; Item #1 'VOICE_PCM_PLAY_UPLINK_ONLY'")
if name=='VBC_DSP_VOICE_CAPTURE_TYPE':
 print("  ; type=ENUMERATED,access=rw------,values=1,items=3\n  ; Item #0 'VOICE_CAPTURE_DOWNLINK'\n  ; Item #1 'VOICE_CAPTURE_UPLINK'\n  ; Item #2 'VOICE_CAPTURE_UPLINK_DOWNLINK'")
if name=='VBC_MUX_ADC3':print("  ; type=ENUMERATED,values=1,items=8\n  ; Item #5 'ADC_IN_DAC1'")
if name=='VBC_MUX_ST':print("  ; type=ENUMERATED,values=1,items=8\n  ; Item #4 'ST_IN_ADC2'")
if name=='VBC ADC3 DG Set':print('  ; type=INTEGER,values=2,min=0,max=127,step=0')
if name in ('S_VOICE_PCM_P SWITCH','S_VOICE_CAP_C SWITCH'):print('  ; type=BOOLEAN,values=1')
print(': values='+state[name])
`
	if err := os.WriteFile(filepath.Join(dir, "amixer"), []byte("#!"+python+"\n"+body), 0755); err != nil {
		t.Fatal(err)
	}
	t.Setenv("PATH", dir+":"+os.Getenv("PATH"))
	t.Setenv("E5_FIXTURE_STATE", state)
	t.Setenv("E5_FIXTURE_EVENTS", events)
	t.Setenv("E5_FIXTURE_STATUS", status)
	return status, routes, state, events
}
func writeFixtureJSON(t *testing.T, path string, value any) {
	t.Helper()
	raw, err := json.Marshal(value)
	if err != nil {
		t.Fatal(err)
	}
	if err = os.WriteFile(path, raw, 0600); err != nil {
		t.Fatal(err)
	}
}
func setNativeStatus(t *testing.T, path, id string, sim int) {
	writeFixtureJSON(t, path, map[string]any{"active": true, "card": sim, "calls": []map[string]any{{"id": id, "state": "active", "card": sim}}})
}
func nativeEvents(t *testing.T, path string) []map[string]string {
	t.Helper()
	raw, err := os.ReadFile(path)
	if os.IsNotExist(err) {
		return nil
	}
	if err != nil {
		t.Fatal(err)
	}
	var events []map[string]string
	for len(raw) > 0 {
		var row map[string]string
		end := 0
		for end < len(raw) && raw[end] != '\n' {
			end++
		}
		if err := json.Unmarshal(raw[:end], &row); err != nil {
			t.Fatal(err)
		}
		events = append(events, row)
		raw = raw[end+1:]
	}
	return events
}
func TestNativeReapplyUsesLatestOwnerValuesAndNeverAnotherCall(t *testing.T) {
	status, routes, state, events := nativeFixture(t)
	n, err := bindNativeVoice(status, routes, "0", 1)
	if err != nil {
		t.Fatal(err)
	}
	n.reapplyControl = fixtureNativeControl
	if err = n.reapply(context.Background()); err != nil {
		t.Fatal(err)
	}
	if got := nativeEvents(t, events); len(got) != 4 || got[0]["value"] != "33685509" || got[3]["value"] != "7" {
		t.Fatal(got)
	}
	writeFixtureJSON(t, state, map[string]string{"DSP VBC Profile Select": "67371013", "Audio Structure Profile Select": "67371013", "NXP Profile Select": "67371013", "VBC_VOLUME": "6"})
	if err = n.reapply(context.Background()); err != nil {
		t.Fatal(err)
	}
	if got := nativeEvents(t, events); len(got) != 8 || got[4]["value"] != "67371013" || got[7]["value"] != "6" {
		t.Fatal("stale profile replayed", got)
	}
	setNativeStatus(t, status, "call-72", 1)
	if err = n.reapply(context.Background()); err == nil {
		t.Fatal("another call accepted")
	}
	if len(nativeEvents(t, events)) != 8 {
		t.Fatal("another call changed")
	}
	if _, err = bindNativeVoice(status, routes, "0", 0); err == nil {
		t.Fatal("wrong SIM accepted")
	}
}
func TestNativeCallChangeDuringReapplyStopsRemainingWrites(t *testing.T) {
	status, routes, _, events := nativeFixture(t)
	n, err := bindNativeVoice(status, routes, "0", 1)
	if err != nil {
		t.Fatal(err)
	}
	n.reapplyControl = fixtureNativeControl
	t.Setenv("E5_FIXTURE_CHANGE_CALL", "1")
	if err = n.reapply(context.Background()); err == nil {
		t.Fatal("owner changed during replay")
	}
	if got := nativeEvents(t, events); len(got) != 1 {
		t.Fatal("continued writing after owner changed", got)
	}
}
func TestNativeUnknownRouteListDoesNotWrite(t *testing.T) {
	status, routes, _, events := nativeFixture(t)
	n, err := bindNativeVoice(status, routes, "0", 1)
	if err != nil {
		t.Fatal(err)
	}
	n.reapplyControl = fixtureNativeControl
	writeFixtureJSON(t, routes, map[string]any{"PROFILES": []string{"DSP VBC Profile Select", "DSP VBC Profile Select", "NXP Profile Select"}})
	if err = n.reapply(context.Background()); err == nil {
		t.Fatal("invalid route list accepted")
	}
	if len(nativeEvents(t, events)) != 0 {
		t.Fatal("invalid routes wrote mixers")
	}
}

func fixtureNativeControl(ctx context.Context, card, name, value string) (string, error) {
	return mixer(ctx, card, name, value)
}
