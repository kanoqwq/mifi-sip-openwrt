package pro

import (
	"encoding/csv"
	"strconv"
	"strings"
)

// Index is local to a logical modem SIM. It must never be treated as a globally
// unique ID or as a physical card-source number by an eventual call controller.
type Call struct {
	Index     int
	SIM       int
	Direction string
	State     string
	Number    string
}

// A CLCC number is presentation, not a new call lifetime. This firmware changes
// an incoming Chinese mobile number from national to +86 form after answering.
// Only normalize that complete, valid mobile format (and explicit 00/E.164);
// never equate arbitrary suffixes, short service numbers or different countries.
func callNumberKey(n string) string {
	if strings.HasPrefix(n, "00") {
		n = "+" + n[2:]
	}
	if len(n) == 14 && strings.HasPrefix(n, "+861") && n[4] >= '3' && n[4] <= '9' {
		valid := true
		for _, v := range n[3:] {
			if v < '0' || v > '9' {
				valid = false
				break
			}
		}
		if valid {
			return n[3:]
		}
	}
	return n
}
func sameCallNumber(a, b string) bool {
	// A temporarily omitted number is already allowed while matching the same
	// SIM, CLCC index and direction; do not invent a replacement call for it.
	return a == "" || b == "" || callNumberKey(a) == callNumberKey(b)
}

func parseCalls(reply string, sim int) ([]Call, error) {
	result := []Call{}
	seen := map[int]bool{}
	states := [...]string{"active", "held", "dialing", "ringing-out", "ringing-in", "waiting"}
	for _, line := range strings.Split(reply, "\n") {
		line = strings.TrimSpace(line)
		if !strings.HasPrefix(line, "+CLCC:") {
			continue
		}
		reader := csv.NewReader(strings.NewReader(strings.TrimSpace(strings.TrimPrefix(line, "+CLCC:"))))
		reader.TrimLeadingSpace = true
		fields, err := reader.Read()
		if err != nil || len(fields) < 5 {
			return nil, ErrReplyInvalid
		}
		var values [5]int
		for i := range values {
			n, e := strconv.ParseUint(strings.TrimSpace(fields[i]), 10, 31)
			if e != nil {
				return nil, ErrReplyInvalid
			}
			values[i] = int(n)
		}
		if values[0] < 1 || seen[values[0]] || values[1] > 1 || values[2] >= len(states) || values[4] > 1 {
			return nil, ErrReplyInvalid
		}
		seen[values[0]] = true
		// 3GPP TS 27.007 section 7.18: modes 3/4/5 are also in their
		// voice phase. The native Pro modem changes 0 -> 3 while an
		// outgoing call is still dialing/ringing; filtering it would turn
		// that live call into a false empty snapshot and drop SIP ownership.
		switch values[3] {
		case 0, 3, 4, 5:
		default: // Data/fax phases and unknown bearers are not voice.
			continue
		}
		direction := "outgoing"
		if values[1] == 1 {
			direction = "incoming"
		}
		call := Call{Index: values[0], SIM: sim, Direction: direction, State: states[values[2]]}
		if len(fields) > 5 {
			call.Number = strings.TrimSpace(fields[5])
			if strings.HasPrefix(strings.ToLower(call.Number), "sip:") {
				call.Number = strings.SplitN(call.Number[4:], "@", 2)[0]
			}
		}
		result = append(result, call)
	}
	return result, nil
}
