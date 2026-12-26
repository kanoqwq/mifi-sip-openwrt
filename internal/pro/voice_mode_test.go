package pro

import (
	"context"
	"fmt"
	"os"
	"strings"
	"testing"
)

func TestCLCCVoiceModesAndNonVoiceBearers(t *testing.T) {
	for mode := 0; mode <= 9; mode++ {
		for direction := 0; direction <= 1; direction++ {
			for state := 0; state <= 5; state++ {
				name := fmt.Sprintf("mode%d/direction%d/state%d", mode, direction, state)
				t.Run(name, func(t *testing.T) {
					reply := fmt.Sprintf("+CLCC: 1,%d,%d,%d,0,\"12345\",129\nOK", direction, state, mode)
					calls, err := parseCalls(reply, 1)
					if err != nil {
						t.Fatal(err)
					}
					voice := mode == 0 || mode == 3 || mode == 4 || mode == 5
					if voice && (len(calls) != 1 || calls[0].SIM != 1 || calls[0].Index != 1) {
						t.Fatal("voice bearer disappeared from the call snapshot")
					}
					if !voice && len(calls) != 0 {
						t.Fatal("data, fax or unknown bearer became a voice call")
					}
				})
			}
		}
	}
}

// The live modem changed 1,0,2,0,0 to 1,0,2,3,0 and then 1,0,3,3,0.
// Dropping mode 3 released ownership and made SIP send 480 while the far end
// kept ringing. Reproduce the complete transition, including explicit hangup.
func TestProVoiceModeChangeKeepsCallIdentityAndHangup(t *testing.T) {
	for sim := 0; sim <= 1; sim++ {
		for _, mode := range []int{3, 4, 5} {
			t.Run(fmt.Sprintf("slot%d/mode%d", sim, mode), func(t *testing.T) {
				m := &modemFixture{failSIM: -1}
				b := fixtureBackend(t, m)
				ctx := context.Background()
				id, err := b.Dial(ctx, "12345", sim)
				if err != nil {
					t.Fatal(err)
				}
				for _, state := range []string{"dialing", "ringing-out", "active"} {
					m.callMode = mode
					m.calls[sim][0].State = state
					if err = b.Refresh(ctx); err != nil {
						t.Fatal(err)
					}
					snapshot, err := b.Snapshot()
					if err != nil || len(snapshot.Calls) != 1 || snapshot.Calls[0].ID != id || snapshot.Calls[0].State != state || *snapshot.Calls[0].Card != sim {
						t.Fatal("voice mode change ended/replaced/moved an ongoing call", err)
					}
					if b.owned != id {
						t.Fatal("voice mode change released call ownership")
					}
				}
				if err = b.Action(ctx, id, "hangup"); err != nil {
					t.Fatal(err)
				}
				if len(m.calls[sim]) != 0 || b.owned != "" {
					t.Fatal("hangup left an orphaned cellular call")
				}
				if _, err = os.Stat(b.JournalPath); !os.IsNotExist(err) {
					t.Fatal("completed call retained its ownership record")
				}
				want := fmt.Sprintf("AT+SPACTCARD=%d;+CHUP", sim)
				count := 0
				for _, command := range m.commands {
					if strings.HasSuffix(command, ";+CHUP") {
						count++
						if command != want {
							t.Fatal("hangup crossed modem slots")
						}
					}
				}
				if count != 1 {
					t.Fatal("hangup was omitted or repeated")
				}
			})
		}
	}
}
