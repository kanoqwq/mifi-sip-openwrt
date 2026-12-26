//go:build linux && (arm64 || amd64)

package voicepcm

import (
	"errors"
	"reflect"
	"strings"
	"syscall"
	"testing"
	"unsafe"
)

func TestProRoutesPreflightRestoreAndPreserveAlreadyEnabledValues(t *testing.T) {
	values := map[string]int64{}
	var names, writes []string
	closed := 0
	invoke := func(req uintptr, ptr unsafe.Pointer) error {
		if req == ctlInfoRequest {
			info := (*ctlInfo)(ptr)
			name := strings.TrimRight(string(info.ID.Name[:]), "\x00")
			names = append(names, name)
			info.Type, info.Count, info.Access = 1, 1, 3
			info.Value[1] = 1
			if len(names) == 2 {
				values[name] = 1 // an existing choice must remain enabled
			}
			return nil
		}
		value := (*ctlValue)(ptr)
		name := strings.TrimRight(string(value.ID.Name[:]), "\x00")
		if req == ctlReadRequest {
			value.Value[0] = values[name]
		} else if req == ctlWriteRequest {
			if len(names) != 4 {
				t.Fatal("modified routes before every control was validated")
			}
			writes = append(writes, name)
			values[name] = value.Value[0]
		} else {
			t.Fatal("unexpected route request")
		}
		return nil
	}
	l, err := enableProRoutes(invoke, func() error { closed++; return nil })
	if err != nil {
		t.Fatal(err)
	}
	if err := l.Close(); err != nil {
		t.Fatal(err)
	}
	l.Close()
	if closed != 1 || !reflect.DeepEqual(writes, []string{names[0], names[2], names[3], names[3], names[2], names[0]}) {
		t.Fatal("route ownership was not restored in reverse order", writes, closed)
	}
	for i, name := range names {
		want := int64(0)
		if i == 1 {
			want = 1
		}
		if values[name] != want {
			t.Fatal("overwrote a pre-existing route", name, values[name])
		}
	}
}

func TestProRoutesRollbackPartiallyAppliedFailingWrite(t *testing.T) {
	values := map[string]int64{}
	writes, closed := 0, 0
	_, err := enableProRoutes(func(req uintptr, ptr unsafe.Pointer) error {
		if req == ctlInfoRequest {
			i := (*ctlInfo)(ptr)
			i.Type, i.Count, i.Access, i.Value[1] = 1, 1, 3, 1
			return nil
		}
		v := (*ctlValue)(ptr)
		name := string(v.ID.Name[:])
		if req == ctlReadRequest {
			v.Value[0] = values[name]
			return nil
		}
		writes++
		values[name] = v.Value[0] // driver can apply before returning an error
		if writes == 2 {
			return syscall.EIO
		}
		return nil
	}, func() error { closed++; return nil })
	if !errors.Is(err, syscall.EIO) || closed != 1 || writes != 4 {
		t.Fatal("partial failure lost original error or skipped cleanup", err, closed, writes)
	}
	for _, value := range values {
		if value != 0 {
			t.Fatal("partial write left route enabled")
		}
	}
}

func TestProRoutesRejectsMissingOrWrongControlBeforeAnyWrite(t *testing.T) {
	for _, missing := range []bool{false, true} {
		closed := false
		_, err := enableProRoutes(func(req uintptr, ptr unsafe.Pointer) error {
			if req != ctlInfoRequest {
				t.Fatal("invalid route modified hardware")
			}
			if missing {
				return syscall.ENOENT
			}
			(*ctlInfo)(ptr).Type = 4 // not a boolean route
			return nil
		}, func() error { closed = true; return nil })
		if err == nil || !closed {
			t.Fatal("invalid route accepted or control handle leaked")
		}
	}
}
