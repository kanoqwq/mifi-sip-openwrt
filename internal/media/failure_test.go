//go:build linux && (arm64 || amd64)

package media

import (
	"context"
	"encoding/json"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

func TestWorkerErrorTailIsBounded(t *testing.T) {
	var tail workerErrorTail
	for _, p := range []string{strings.Repeat("a", 1000), strings.Repeat("b", 5000), "final error"} {
		if n, e := tail.Write([]byte(p)); e != nil || n != len(p) {
			t.Fatal(n, e)
		}
	}
	if s := tail.text(); len(s) != 2048 || !strings.HasSuffix(s, "final error") {
		t.Fatal("unbounded or missing last worker error")
	}
}

func TestALSAFailureRetainsChildErrorAfterPipesFinish(t *testing.T) {
	b, _, _ := bridgeFixture(t)
	python, _ := exec.LookPath("python3")
	script := filepath.Join(filepath.Dir(b.savedPath), "voice-capture")
	body := `import sys
print('E5-SIP-VOICE-CAPTURE-PREPARED',flush=True)
assert sys.stdin.buffer.read(1)==bytes([1])
sys.stderr.write('fixture capture failed after START\n');sys.stderr.flush()
sys.stdout.buffer.write(bytes(320));sys.stdout.buffer.flush()
sys.exit(7)
`
	if err := os.WriteFile(script, []byte("#!"+python+"\n"+body), 0755); err != nil {
		t.Fatal(err)
	}
	_ = b.Start(context.Background())
	select {
	case <-b.Errors():
	case <-time.After(2 * time.Second):
		t.Fatal("worker failure did not propagate")
	}
	b.Close()
	path := filepath.Join(filepath.Dir(b.savedPath), "media-failure.json")
	raw, err := os.ReadFile(path)
	if err != nil {
		t.Fatal(err)
	}
	var v map[string]any
	if err = json.Unmarshal(raw, &v); err != nil {
		t.Fatal(err)
	}
	if v["error"] == "" || !strings.Contains(v["capture"].(string), "fixture capture failed after START") {
		t.Fatal("original worker failure was swallowed", v)
	}
	info, _ := os.Stat(path)
	if info.Mode().Perm() != 0600 {
		t.Fatal("failure file must remain private")
	}
}
