package adminsocket

import (
	"bytes"
	"context"
	"encoding/json"
	"errors"
	"io"
	"net"
	"os"
	"path/filepath"
	"sync"
	"time"
)

const DefaultPath = "/run/e5-sip/admin.sock"
const MaxRequest = 128 * 1024
const MaxResponse = 256 * 1024

type Request struct {
	Method string          `json:"method"`
	Data   json.RawMessage `json:"data"`
}
type Response struct {
	Value json.RawMessage `json:"value,omitempty"`
	Error string          `json:"error,omitempty"`
}

func Call(ctx context.Context, path, method string, data json.RawMessage) (json.RawMessage, error) {
	conn, err := (&net.Dialer{}).DialContext(ctx, "unix", path)
	if err != nil {
		return nil, errors.New("gateway_not_running")
	}
	defer conn.Close()
	deadline := time.Now().Add(20 * time.Second)
	if due, ok := ctx.Deadline(); ok && due.Before(deadline) {
		deadline = due
	}
	_ = conn.SetDeadline(deadline)
	req, err := json.Marshal(Request{Method: method, Data: data})
	if err != nil || len(req) > MaxRequest {
		return nil, errors.New("invalid_request")
	}
	if _, err = conn.Write(append(req, '\n')); err != nil {
		return nil, err
	}
	var reply Response
	d := json.NewDecoder(io.LimitReader(conn, MaxResponse+1))
	if err = d.Decode(&reply); err != nil {
		return nil, errors.New("gateway_response_failed")
	}
	if reply.Error != "" {
		return nil, errors.New(reply.Error)
	}
	return reply.Value, nil
}
func Serve(ctx context.Context, path string, handler func(context.Context, string, json.RawMessage) (any, error)) error {
	if err := os.MkdirAll(filepath.Dir(path), 0700); err != nil {
		return err
	}
	dir, err := os.Lstat(filepath.Dir(path))
	if err != nil || !dir.IsDir() || dir.Mode().Perm()&0077 != 0 {
		return errors.New("unsafe_admin_directory")
	}
	if info, e := os.Lstat(path); e == nil {
		if info.Mode()&os.ModeSocket == 0 {
			return errors.New("unsafe_admin_socket")
		}
		c, e := net.DialTimeout("unix", path, 200*time.Millisecond)
		if e == nil {
			c.Close()
			return errors.New("admin_socket_busy")
		}
		if e = os.Remove(path); e != nil {
			return e
		}
	} else if !os.IsNotExist(e) {
		return e
	}
	listener, err := net.Listen("unix", path)
	if err != nil {
		return err
	}
	defer listener.Close()
	if err = os.Chmod(path, 0600); err != nil {
		return err
	}
	done := make(chan struct{})
	defer close(done)
	go func() {
		select {
		case <-ctx.Done():
			listener.Close()
		case <-done:
		}
	}()
	var workers sync.WaitGroup
	defer workers.Wait()
	gate := make(chan struct{}, 8)
	for {
		conn, err := listener.Accept()
		if err != nil {
			if ctx.Err() != nil {
				return nil
			}
			return err
		}
		select {
		case gate <- struct{}{}:
		default:
			conn.Close()
			continue
		}
		workers.Add(1)
		go func() {
			defer workers.Done()
			defer func() { <-gate }()
			defer conn.Close()
			_ = conn.SetDeadline(time.Now().Add(20 * time.Second))
			d := json.NewDecoder(io.LimitReader(conn, MaxRequest+1))
			d.DisallowUnknownFields()
			var req Request
			if d.Decode(&req) != nil || req.Method == "" || len(req.Data) > MaxRequest-256 {
				return
			}
			callctx, cancel := context.WithTimeout(ctx, 18*time.Second)
			defer cancel()
			value, err := handler(callctx, req.Method, req.Data)
			var response Response
			if err != nil {
				response.Error = err.Error()
			} else {
				response.Value, _ = json.Marshal(value)
			}
			var b bytes.Buffer
			if json.NewEncoder(&b).Encode(response) == nil && b.Len() <= MaxResponse {
				_, _ = conn.Write(b.Bytes())
			}
		}()
	}
}
