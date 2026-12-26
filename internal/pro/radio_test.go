package pro

import (
	"reflect"
	"testing"
)

func TestIncomingObservationRespectsMaintainedRadioPolicy(t *testing.T) {
	for flags, want := range map[string][]int{"0 0": {}, "0 1": {1}, "1 0": {0}, "1 1": {0, 1}} {
		got, err := allowedIncomingSlots(flags)
		if err != nil || !reflect.DeepEqual(got, want) {
			t.Fatal(flags, got, err)
		}
	}
	for _, flags := range []string{"", "1", "1 2", "1 1 1", "0\n1", "1; reboot"} {
		if _, err := allowedIncomingSlots(flags); err == nil {
			t.Fatal("invalid radio policy accepted")
		}
	}
}
