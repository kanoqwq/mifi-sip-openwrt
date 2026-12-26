package pro

import (
	"context"
	"crypto/rand"
	"encoding/hex"
	"encoding/json"
	"errors"
	"os"
	"path/filepath"
	"regexp"
	"sort"
	"strconv"
	"strings"
	"sync"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/e5"
)

// Backend serializes observations/actions through the already-running modem
// owner. A CLCC index is scoped to a SIM and call lifetime, never a public ID.
type Backend struct {
	Owner                   Owner
	StatusPath, JournalPath string
	mu                      sync.Mutex
	sims                    []int
	configuredSIMs          []int
	session                 string
	sequence                uint64
	calls                   map[string]Call
	owned                   string
	pending                 *Call
	snapshot                e5.Snapshot
	streamReady             bool
	changes                 chan struct{}
}

func NewBackend(owner Owner, statusPath, journalPath string, sims []int) (*Backend, error) {
	var nonce [16]byte
	if _, err := rand.Read(nonce[:]); err != nil {
		return nil, err
	}
	b := &Backend{Owner: owner, StatusPath: statusPath, JournalPath: journalPath, session: hex.EncodeToString(nonce[:]), calls: map[string]Call{}, changes: make(chan struct{}, 1)}
	if err := b.SetSIMs(sims); err != nil {
		return nil, err
	}
	return b, nil
}

func (b *Backend) Changes() <-chan struct{} { return b.changes }
func (b *Backend) signal() {
	select {
	case b.changes <- struct{}{}:
	default:
	}
}

func (b *Backend) SetSIMs(sims []int) error {
	b.mu.Lock()
	defer b.mu.Unlock()
	seen := map[int]bool{}
	for _, sim := range sims {
		if sim < 0 || sim > 1 {
			return ErrSIM
		}
		seen[sim] = true
	}
	b.configuredSIMs = nil
	for sim := range seen {
		b.configuredSIMs = append(b.configuredSIMs, sim)
	}
	sort.Ints(b.configuredSIMs)
	b.updateSIMsLocked()
	return nil
}
func (b *Backend) updateSIMsLocked() {
	seen := map[int]bool{}
	for _, sim := range b.configuredSIMs {
		seen[sim] = true
	}
	// Do not abandon the SIM of an operation already owned by this process.
	if call, ok := b.calls[b.owned]; ok {
		seen[call.SIM] = true
	}
	if b.pending != nil {
		seen[b.pending.SIM] = true
	}
	b.sims = nil
	for sim := range seen {
		b.sims = append(b.sims, sim)
	}
	sort.Ints(b.sims)
}

func (b *Backend) Snapshot() (e5.Snapshot, error) {
	b.mu.Lock()
	defer b.mu.Unlock()
	if !b.snapshot.ObserverReady {
		return e5.Snapshot{}, errors.New("pro_call_observer_unavailable")
	}
	s := b.snapshot
	s.Calls = append([]e5.Call(nil), s.Calls...)
	for i := range s.Calls {
		sim := *s.Calls[i].Card
		s.Calls[i].Card = &sim
	}
	return s, nil
}

func (b *Backend) SetStreamReady(ready bool) {
	b.mu.Lock()
	defer b.mu.Unlock()
	b.streamReady = ready
	if !ready {
		b.snapshot.ObserverReady = false
		_ = b.publishLocked()
	}
	b.signal()
}

func (b *Backend) Refresh(ctx context.Context) error {
	b.mu.Lock()
	defer b.mu.Unlock()
	return b.refreshLocked(ctx)
}

func (b *Backend) refreshLocked(ctx context.Context) error {
	var observed []Call
	for _, sim := range b.sims {
		calls, err := b.Owner.QueryCalls(ctx, sim)
		if err != nil {
			b.snapshot.ObserverReady = false
			_ = b.publishLocked()
			b.signal()
			return err
		}
		observed = append(observed, calls...)
	}
	next := map[string]Call{}
	for _, call := range observed {
		id := ""
		for oldID, old := range b.calls {
			if old.Index == call.Index && old.SIM == call.SIM && sameCallNumber(old.Number, call.Number) && old.Direction == call.Direction {
				id = oldID
				if call.Number == "" {
					call.Number = old.Number
				}
				break
			}
		}
		if id == "" && b.pending != nil && call.SIM == b.pending.SIM && call.Direction == "outgoing" && sameCallNumber(call.Number, b.pending.Number) {
			id = b.owned
			if call.Number == "" {
				call.Number = b.pending.Number
			}
			b.pending = nil
		}
		if id == "" {
			b.sequence++
			id = "pro-" + b.session + "-" + strconv.FormatUint(b.sequence, 10)
		}
		next[id] = call
	}
	b.calls = next
	if b.owned != "" && b.pending == nil {
		if _, present := next[b.owned]; !present {
			if err := b.releaseLocked(b.owned); err != nil {
				return err
			}
		}
	}
	b.snapshot = e5.Snapshot{Available: true, ObserverReady: b.streamReady, RequiresAudioStart: true, Updated: float64(time.Now().UnixNano()) / 1e9, Calls: []e5.Call{}}
	for id, call := range next {
		sim := call.SIM
		b.snapshot.Calls = append(b.snapshot.Calls, e5.Call{ID: id, State: call.State, Direction: call.Direction, Card: &sim, Number: call.Number})
	}
	sort.Slice(b.snapshot.Calls, func(i, j int) bool { return b.snapshot.Calls[i].ID < b.snapshot.Calls[j].ID })
	if err := b.publishLocked(); err != nil {
		b.snapshot.ObserverReady = false
		b.signal()
		return err
	}
	b.signal()
	return nil
}

func writeJSON(path string, value any) error {
	if path == "" {
		return nil
	}
	if err := os.MkdirAll(filepath.Dir(path), 0700); err != nil {
		return err
	}
	f, err := os.CreateTemp(filepath.Dir(path), ".pro-sip-*")
	if err != nil {
		return err
	}
	defer os.Remove(f.Name())
	err = json.NewEncoder(f).Encode(value)
	if err == nil {
		err = f.Sync()
	}
	if e := f.Close(); err == nil {
		err = e
	}
	if err != nil {
		return err
	}
	return os.Rename(f.Name(), path)
}

func (b *Backend) publishLocked() error { return writeJSON(b.StatusPath, b.snapshot) }

// CLCC IDs can be reused after restart. Never hang up an arbitrary matching
// index from a previous process; a surviving call needs explicit recovery.
func (b *Backend) recoveryLocked(ctx context.Context) error {
	if b.JournalPath == "" {
		return nil
	}
	_, err := os.ReadFile(b.JournalPath)
	if os.IsNotExist(err) {
		return nil
	}
	if err != nil {
		return err
	}
	if b.owned != "" {
		return errors.New("pro_owned_call_pending")
	}
	if err = b.refreshLocked(ctx); err != nil {
		return err
	}
	if len(b.calls) != 0 {
		return errors.New("pro_call_recovery_pending")
	}
	return os.Remove(b.JournalPath)
}
func (b *Backend) Recover(ctx context.Context) error {
	b.mu.Lock()
	defer b.mu.Unlock()
	return b.recoveryLocked(ctx)
}

var callNumber = regexp.MustCompile(`^\+?[0-9]{3,32}$`)

func (b *Backend) Dial(ctx context.Context, number string, sim int) (string, error) {
	if !callNumber.MatchString(number) || sim < 0 || sim > 1 {
		return "", errors.New("invalid_call_target")
	}
	b.mu.Lock()
	defer b.mu.Unlock()
	if !b.streamReady {
		return "", errors.New("pro_call_observer_unavailable")
	}
	allowed := false
	for _, s := range b.sims {
		if s == sim {
			allowed = true
		}
	}
	if !allowed {
		return "", ErrSIM
	}
	if err := b.recoveryLocked(ctx); err != nil {
		return "", err
	}
	if err := b.refreshLocked(ctx); err != nil {
		return "", err
	}
	if len(b.calls) != 0 || b.pending != nil || b.owned != "" {
		return "", errors.New("cellular_call_busy")
	}
	b.sequence++
	id := "pro-" + b.session + "-" + strconv.FormatUint(b.sequence, 10)
	// Durable intent precedes a non-retryable ATD; no destination in the journal.
	if err := writeJSON(b.JournalPath, map[string]any{"id": id, "sim": sim, "phase": "dial-intent"}); err != nil {
		return "", err
	}
	b.owned = id
	b.pending = &Call{SIM: sim, Number: number, Direction: "outgoing"}
	_, err := b.Owner.command(ctx, sim, "D"+number+";")
	if err != nil {
		return id, errors.New("pro_dial_result_unknown")
	}
	if err = b.refreshLocked(ctx); err != nil {
		return id, errors.New("pro_dial_observation_pending")
	}
	return id, nil
}

func (b *Backend) verifyLocked(ctx context.Context, id string) (Call, error) {
	old, ok := b.calls[id]
	if !ok && b.owned == id && b.pending != nil {
		old = *b.pending
		ok = true
	}
	if !ok {
		return Call{}, errors.New("call_id_missing")
	}
	if err := b.refreshLocked(ctx); err != nil {
		return Call{}, err
	}
	current, ok := b.calls[id]
	if !ok || current.SIM != old.SIM || current.Direction != old.Direction || !sameCallNumber(current.Number, old.Number) {
		return Call{}, errors.New("pro_call_identity_changed")
	}
	return current, nil
}

func (b *Backend) Action(ctx context.Context, id, action string) error {
	if action != "accept" && action != "hangup" {
		return errors.New("invalid_call_action")
	}
	b.mu.Lock()
	defer b.mu.Unlock()
	call, err := b.verifyLocked(ctx, id)
	if err != nil {
		if action == "hangup" && b.owned == "" && b.snapshot.ObserverReady {
			return nil
		}
		return err
	}
	// CHUP addresses a stack, so a second call on it makes hangup ambiguous.
	count := 0
	for _, c := range b.calls {
		if c.SIM == call.SIM {
			count++
		}
	}
	if count != 1 {
		return errors.New("pro_call_action_ambiguous")
	}
	newAnswerClaim := false
	if action == "accept" {
		if b.owned != "" && b.owned != id {
			return errors.New("cellular_call_busy")
		}
		if call.Direction != "incoming" || (call.State != "ringing-in" && call.State != "waiting") {
			return errors.New("call_not_ringing")
		}
		if err = writeJSON(b.JournalPath, map[string]any{"id": id, "sim": call.SIM, "phase": "accept-intent"}); err != nil {
			return err
		}
		newAnswerClaim = b.owned == ""
		b.owned = id
	} else if b.owned != id {
		return errors.New("pro_call_not_owned")
	}
	body := "+CHUP"
	if action == "accept" {
		body = "A"
	}
	if _, err = b.Owner.command(ctx, call.SIM, body); err != nil {
		if newAnswerClaim && errors.Is(err, ErrOwnerBusy) {
			// The native owner returns busy BEFORE enqueueing ATA. This
			// attempt never acquired the cellular call, so media-error cleanup
			// must not turn the unsuccessful answer into a scoped CHUP.
			// Preserve ownership after an ambiguous reply, or from an earlier
			// accepted operation; neither is an unsubmitted new answer.
			b.owned = ""
			b.updateSIMsLocked()
			if b.JournalPath != "" {
				if cleanup := os.Remove(b.JournalPath); cleanup != nil && !os.IsNotExist(cleanup) {
					return errors.Join(err, cleanup)
				}
			}
		}
		return err
	}
	if err = b.refreshLocked(ctx); err != nil {
		return err
	}
	if action == "hangup" {
		if _, present := b.calls[id]; !present {
			return b.releaseLocked(id)
		}
	}
	return nil
}

func (b *Backend) DTMF(ctx context.Context, id, tone string) error {
	if len(tone) != 1 || !strings.Contains("0123456789*#", tone) {
		return errors.New("invalid_dtmf")
	}
	b.mu.Lock()
	defer b.mu.Unlock()
	if b.owned != id {
		return errors.New("pro_call_not_owned")
	}
	call, err := b.verifyLocked(ctx, id)
	if err != nil {
		return err
	}
	if call.State != "active" {
		return errors.New("call_not_active")
	}
	_, err = b.Owner.command(ctx, call.SIM, "+VTS="+tone)
	return err
}

func (b *Backend) RejectIncoming(ctx context.Context, id string, slot int) error {
	if slot < 0 || slot > 1 {
		return ErrSIM
	}
	b.mu.Lock()
	defer b.mu.Unlock()
	if !b.streamReady {
		return errors.New("pro_call_observer_unavailable")
	}
	call, err := b.verifyLocked(ctx, id)
	if err != nil {
		return err
	}
	if call.SIM != slot || call.Direction != "incoming" || (call.State != "ringing-in" && call.State != "waiting") {
		return errors.New("call_no_longer_ringing")
	}
	if b.owned != "" && b.owned != id {
		return errors.New("cellular_call_busy")
	}
	count := 0
	for _, c := range b.calls {
		if c.SIM == slot {
			count++
		}
	}
	if count != 1 {
		return errors.New("pro_call_action_ambiguous")
	}
	if err = writeJSON(b.JournalPath, map[string]any{"id": id, "sim": slot, "phase": "reject-intent"}); err != nil {
		return err
	}
	b.owned = id
	if _, err = b.Owner.command(ctx, slot, "+CHUP"); err != nil {
		return err
	}
	if err = b.refreshLocked(ctx); err != nil {
		return err
	}
	if _, present := b.calls[id]; !present {
		return b.releaseLocked(id)
	}
	return nil
}

func (b *Backend) releaseLocked(id string) error {
	if b.owned != id {
		return nil
	}
	if _, active := b.calls[id]; active || b.pending != nil {
		return errors.New("pro_owned_call_pending")
	}
	if b.JournalPath != "" {
		if err := os.Remove(b.JournalPath); err != nil && !os.IsNotExist(err) {
			return err
		}
	}
	b.owned = ""
	b.updateSIMsLocked()
	return nil
}
func (b *Backend) Release(id string) error {
	b.mu.Lock()
	defer b.mu.Unlock()
	return b.releaseLocked(id)
}
