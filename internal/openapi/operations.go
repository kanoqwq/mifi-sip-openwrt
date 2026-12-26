package openapi

import (
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"errors"
	"os"
	"path/filepath"
	"regexp"
	"sync"
	"time"
)

var objectID = regexp.MustCompile(`^[a-f0-9]{32}$`)
var requestID = regexp.MustCompile(`^[A-Za-z0-9_.:-]{8,128}$`)

type Operation struct {
	ID      string          `json:"id"`
	KeyID   string          `json:"-"`
	Owner   string          `json:"owner,omitempty"`
	Kind    string          `json:"kind"`
	Slot    int             `json:"slot"`
	Hash    string          `json:"hash,omitempty"`
	State   string          `json:"state"`
	Created time.Time       `json:"created"`
	Updated time.Time       `json:"updated"`
	Result  json.RawMessage `json:"result,omitempty"`
	Error   string          `json:"error,omitempty"`
}
type Operations struct {
	Root    string
	mu      sync.Mutex
	rows    map[string]Operation
	pending int
}

func (s *Operations) Init() error {
	s.mu.Lock()
	defer s.mu.Unlock()
	if e := privateRoot(s.Root); e != nil {
		return e
	}
	s.rows = map[string]Operation{}
	s.pending = 0
	files, e := os.ReadDir(s.Root)
	if e != nil {
		return e
	}
	if len(files) > 4096 {
		return errors.New("api_operation_storage_full")
	}
	for _, f := range files {
		if filepath.Ext(f.Name()) != ".json" {
			continue
		}
		raw, e := privateRead(filepath.Join(s.Root, f.Name()), 131072)
		if e != nil {
			return e
		}
		var op Operation
		if e = strictJSON(raw, &op); e != nil {
			return e
		}
		if !objectID.MatchString(op.ID) || f.Name() != op.ID+".json" || !objectID.MatchString(op.Owner) {
			return errors.New("invalid_api_operation")
		}
		op.KeyID = op.Owner
		if op.State == "pending" {
			op.State = "uncertain"
			op.Error = "service_restarted_result_unknown"
			op.Updated = time.Now().UTC()
			if e = saveJSON(filepath.Join(s.Root, f.Name()), op); e != nil {
				return e
			}
		}
		if (op.State == "complete" || op.State == "failed") && time.Since(op.Updated) > 7*24*time.Hour {
			if e = os.Remove(filepath.Join(s.Root, f.Name())); e != nil {
				return e
			}
			continue
		}
		s.rows[op.ID] = op
	}
	return nil
}
func (s *Operations) Start(key, rid, kind string, slot int, canonical []byte) (Operation, bool, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if !requestID.MatchString(rid) {
		return Operation{}, false, errors.New("request_id_required")
	}
	sum := sha256.Sum256([]byte(key + "|" + rid))
	id := hex.EncodeToString(sum[:16])
	h := sha256.Sum256(append([]byte(kind+"|"), canonical...))
	hash := hex.EncodeToString(h[:])
	if old, ok := s.rows[id]; ok {
		if old.Hash != hash {
			return Operation{}, false, errors.New("request_id_conflict")
		}
		return publicOperation(old), false, nil
	}
	if s.pending >= 16 {
		return Operation{}, false, errors.New("api_operation_queue_busy")
	}
	for id, op := range s.rows {
		if (op.State == "complete" || op.State == "failed") && time.Since(op.Updated) > 7*24*time.Hour {
			if e := os.Remove(filepath.Join(s.Root, id+".json")); e != nil {
				return Operation{}, false, e
			}
			delete(s.rows, id)
		}
	}
	if len(s.rows) >= 4096 {
		return Operation{}, false, errors.New("api_operation_storage_full")
	}
	op := Operation{ID: id, KeyID: key, Owner: key, Kind: kind, Slot: slot, Hash: hash, State: "pending", Created: time.Now().UTC(), Updated: time.Now().UTC()}
	if e := saveJSON(filepath.Join(s.Root, id+".json"), op); e != nil {
		return Operation{}, false, e
	}
	s.rows[id] = op
	s.pending++
	return publicOperation(op), true, nil
}
func publicOperation(v Operation) Operation { v.Hash = ""; v.KeyID = ""; v.Owner = ""; return v }
func (s *Operations) Get(key, id string) (Operation, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	op, ok := s.rows[id]
	if !ok || op.Owner != key {
		return Operation{}, errors.New("not_found")
	}
	return publicOperation(op), nil
}
func (s *Operations) Finish(key, id string, result any, err error, uncertain bool) (Operation, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	op, ok := s.rows[id]
	if !ok || op.Owner != key || op.State != "pending" {
		return Operation{}, errors.New("not_found")
	}
	op.State = "complete"
	op.Updated = time.Now().UTC()
	if err != nil {
		op.State = "failed"
		if uncertain {
			op.State = "uncertain"
		}
		op.Error = err.Error()
	}
	var finishError error
	op.Result, finishError = json.Marshal(result)
	if len(op.Result) > 65536 {
		finishError = errors.New("api_result_too_large")
	}
	if finishError != nil {
		op.State, op.Error, op.Result = "uncertain", "operation_result_invalid", nil
	}
	if e := saveJSON(filepath.Join(s.Root, id+".json"), op); e != nil {
		// The durable pending intent remains, so a restart still cannot resend.
		// Expose uncertainty in RAM and release the worker slot instead of
		// leaving a finished operation permanently pending after an I/O error.
		op.State, op.Error, op.Result = "uncertain", "operation_result_not_saved", nil
		finishError = e
	}
	s.rows[id] = op
	s.pending--
	return publicOperation(op), finishError
}
