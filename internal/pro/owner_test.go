package pro

import (
	"context"
	"encoding/json"
	"errors"
	"reflect"
	"strings"
	"testing"
)

func TestOwnerUsesOneAddressedRequestAndKeepsControlOffNR0(t *testing.T) {
	for _, sim := range []int{0, 1} {
		called := 0
		owner := Owner{Run: func(ctx context.Context, args ...string) ([]byte, error) {
			if args[len(args)-1] == "status" {
				return []byte(testOwnerStatus), nil
			}
			t.Fatal("query used nonblocking ubus admission")
			return nil, nil
		}, RunClient: func(ctx context.Context, env []string, args ...string) ([]byte, error) {
			called++
			if !reflect.DeepEqual(args, []string{"/opt/mu300/bin/mu300-at", "-t", "8", []string{"AT+SPACTCARD=0;+CLCC", "AT+SPACTCARD=1;+CLCC"}[sim]}) {
				t.Fatalf("wrong addressed FIFO client: %v", args)
			}
			for _, want := range []string{"MU300_AT_DIR=" + []string{"/run/native-bank-zero", "/run/native-bank-one"}[sim], "MU300_AT_DAEMON_ONLY=1", "MU300_AT_LOCK_WAIT=8", "MU300_SIM_CONTROL=0"} {
				found := false
				for _, value := range env {
					if value == want {
						found = true
					}
				}
				if !found {
					t.Fatal("missing client constraint", want)
				}
			}
			if _, ok := ctx.Deadline(); !ok {
				t.Fatal("owner query has no deadline")
			}
			return []byte("\r\n+CLCC: 1,1,4,0,0,\"+12345\",145\r\nOK\r\n"), nil
		}}
		calls, err := owner.QueryCalls(context.Background(), sim)
		if err != nil || len(calls) != 1 || calls[0].SIM != sim || calls[0].Index != 1 || calls[0].State != "ringing-in" {
			t.Fatalf("wrong addressed result: %#v %v", calls, err)
		}
		if called != 1 {
			t.Fatal("a read retried or polled the modem")
		}
	}
}

func TestOwnerErrorsDoNotBecomeAnEmptyCallListOrLeakNumbers(t *testing.T) {
	for _, test := range []struct {
		raw string
		err error
	}{
		{`{"ok":0,"busy":1}`, ErrOwnerBusy},
		{`{"ok":0,"reply":"private subscriber"}`, ErrCommandRejected},
		{`{"ok":1,"reply":"+CME ERROR: 4"}`, ErrCommandRejected},
		{`{"reply":"OK"}`, ErrReplyInvalid},
		{`null`, ErrReplyInvalid},
		{`{"ok":true}`, ErrReplyInvalid},
		{`{"ok":1,"reply":"OK"} trailing`, ErrReplyInvalid},
	} {
		owner := Owner{Run: func(_ context.Context, args ...string) ([]byte, error) {
			if args[len(args)-1] == "status" {
				return []byte(testOwnerStatus), nil
			}
			return []byte(test.raw), nil
		}}
		reply, err := owner.command(context.Background(), 0, "+CLCC")
		if reply != "" || !errors.Is(err, test.err) || strings.Contains(err.Error(), "subscriber") {
			t.Fatalf("invalid owner failure: %q %v", reply, err)
		}
	}
	owner := Owner{Run: func(context.Context, ...string) ([]byte, error) {
		t.Fatal("invalid SIM reached owner")
		return nil, nil
	}}
	if _, err := owner.QueryCalls(context.Background(), 2); !errors.Is(err, ErrSIM) {
		t.Fatal(err)
	}
}

func TestFIFOQueryFailureNeverRetriesControlsOrUsesAnotherReader(t *testing.T) {
	for _, tc := range []struct {
		raw          string
		processError error
		want         error
	}{
		{"", context.DeadlineExceeded, ErrOwnerUnavailable},
		{"private subscriber", errors.New("private failure"), ErrOwnerUnavailable},
		{"", ErrOwnerBusy, ErrOwnerBusy},
		{"ERROR\n", nil, ErrCommandRejected},
		{"OK\npartial", nil, ErrCommandRejected},
		{strings.Repeat("x", 256*1024+1), nil, ErrReplyInvalid},
	} {
		calls := 0
		owner := Owner{Run: testSMSOwner().Run, RunClient: func(_ context.Context, _ []string, args ...string) ([]byte, error) {
			calls++
			return []byte(tc.raw), tc.processError
		}}
		_, err := owner.QueryCalls(context.Background(), 1)
		if !errors.Is(err, tc.want) || calls != 1 || strings.Contains(err.Error(), "private") {
			t.Fatal("read failure became a retry, fallback or leaked process output", calls, err)
		}
	}
}

func TestInvalidCallRowsRejectTheWholeSnapshot(t *testing.T) {
	for _, row := range []string{"1,0,2", "1,0,7,0,0", "-1,0,2,0,0", "1,2,2,0,0", "1,0,2,0,0,\"broken", "1,0,2,0,0\n+CLCC: 1,0,0,0,0"} {
		calls, err := parseCalls("+CLCC: "+row, 0)
		if err == nil || calls != nil {
			t.Fatalf("partial snapshot accepted: %s", row)
		}
	}
	calls, err := parseCalls("+CLCC: 1,0,0,1,0\nOK", 1)
	if err != nil || len(calls) != 0 {
		t.Fatal("non-voice call was treated as voice")
	}
}

func TestVoiceHintsOnlyComeFromPublishedNR0Events(t *testing.T) {
	for _, channel := range []string{"stty_nr0", "stty_nr1", "stty_nr6", "nr0", ""} {
		for _, line := range []string{"RING", "+CRING: VOICE", "+CLIP: \"+12345\",145", "+CCWA: \"12345\",129", "NO CARRIER", "+CMT: 18", "OK", "RING\nERROR"} {
			raw, _ := json.Marshal(map[string]any{"mu300.modem.urc": map[string]string{"channel": channel, "line": line}})
			want := channel == "stty_nr0" && line != "+CMT: 18" && line != "OK" && line != "RING\nERROR"
			if VoiceHint(raw) != want {
				t.Fatalf("wrong event accepted: %s %q", channel, line)
			}
		}
	}
}

func TestVendorCallProgressIsAnNR0EventRatherThanAnATPoll(t *testing.T) {
	for _, prefix := range []string{"^ORIG:", "^CONF:", "^CONN:", "^CEND:", "^DSCI:", "+CLCCS:"} {
		for _, channel := range []string{"stty_nr0", "stty_nr1"} {
			raw, _ := json.Marshal(map[string]any{"mu300.modem.urc": map[string]string{"channel": channel, "line": prefix + " 1,0"}})
			if VoiceHint(raw) != (channel == "stty_nr0") {
				t.Fatal("vendor event escaped owner channel", prefix, channel)
			}
		}
	}
}
