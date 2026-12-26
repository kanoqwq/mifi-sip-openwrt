package pro

import (
	"context"
	"errors"
	"strings"
	"testing"
)

const testOwnerStatus = `{"bridge":"connected","brokers":[{"dev":"/dev/stty_nr0","dir":"/run/urc-owner","ready":true},{"dev":"/dev/stty_nr5","dir":"/run/native-bank-one","ready":true},{"dev":"/dev/stty_nr2","dir":"/run/native-bank-zero","ready":true}]}`

func testSMSOwner() Owner {
	return Owner{Run: func(_ context.Context, args ...string) ([]byte, error) {
		if args[len(args)-1] != "status" {
			return nil, errors.New("SMS resolver sent an AT command")
		}
		return []byte(testOwnerStatus), nil
	}}
}

func TestRoutingFollowsAdvertisedBanksInsteadOfDefaultOrNR0(t *testing.T) {
	for sim, want := range []string{"/run/native-bank-zero", "/run/native-bank-one"} {
		got, err := controlBroker([]byte(testOwnerStatus), sim)
		if err != nil || got != want {
			t.Fatal(got, err)
		}
	}
	// A missing second bank must not send SIM2 commands to the first bank,
	// even though the command carries an explicit SPACTCARD prefix.
	missing := `{"bridge":"connected","brokers":[{"dev":"/dev/stty_nr0","dir":"/run/urc","ready":true},{"dev":"/dev/stty_nr2","dir":"/run/first","ready":true}]}`
	if _, err := controlBroker([]byte(missing), 1); !errors.Is(err, ErrOwnerUnavailable) {
		t.Fatal(err)
	}
	shared := strings.Replace(missing, `"/dev/stty_nr2"`, `"/dev/stty_nr7"`, 1)
	if got, err := controlBroker([]byte(shared), 1); err != nil || got != "/run/first" {
		t.Fatal(got, err)
	}
	for _, bad := range []string{
		strings.Replace(testOwnerStatus, `"connected"`, `"waiting"`, 1),
		strings.Replace(testOwnerStatus, `"/run/native-bank-one"`, `"/run/../tmp/unsafe"`, 1),
		`null`,
	} {
		if _, err := controlBroker([]byte(bad), 1); err == nil {
			t.Fatal("unsafe routing accepted")
		}
	}
}
