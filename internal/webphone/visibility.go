package webphone

import (
	"github.com/kanoqwq/e5-sip-gateway/internal/e5"
	"github.com/kanoqwq/e5-sip-gateway/internal/gateway"
	"github.com/kanoqwq/e5-sip-gateway/internal/recordings"
)

// Authenticated LuCI keeps its existing device-wide view. API data channels
// have the same slot/read boundary as REST and SSE, including their snapshots.
func (s *Session) visibleState(state gateway.LocalState) gateway.LocalState {
	if s.policy == nil {
		return state
	}
	read := s.policy("calls.read") == nil
	calls := []e5.Call{}
	if read {
		for _, c := range state.Calls {
			if c.Card != nil && *c.Card == s.slot {
				calls = append(calls, c)
			}
		}
	}
	state.Calls = calls
	if c := state.Call; c != nil && c.Slot == s.slot && (read || c.Owner == s.owner) {
		own := *c
		own.Owner = ""
		own.NativeID = ""
		state.Call = &own
	} else {
		state.Call = nil
	}
	if !read {
		state.Error = ""
	}
	return state
}

func (s *Session) visibleRecording(state recordings.Status) (recordings.Status, bool) {
	if s.policy == nil {
		return state, true
	}
	if s.policy("recordings.read") != nil {
		return recordings.Status{}, false
	}
	s.mu.Lock()
	id := s.callID
	s.mu.Unlock()
	if state.CallID == "" {
		return recordings.Status{}, true
	}
	if id == "" || id != state.CallID {
		return recordings.Status{}, false
	}
	return state, true
}
