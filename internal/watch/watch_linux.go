//go:build linux

package watch

import (
	"context"
	"encoding/binary"
	"errors"
	"os"
	"path/filepath"
	"strings"
	"syscall"
)

// Files reports atomic replacements and writes without polling the modem or
// periodically reopening an unchanged inbox. A wake pipe interrupts select.
func Files(ctx context.Context, paths []string, changed func(string)) error {
	fd, err := syscall.InotifyInit1(syscall.IN_CLOEXEC | syscall.IN_NONBLOCK)
	if err != nil {
		return err
	}
	defer syscall.Close(fd)
	var pipe [2]int
	if err = syscall.Pipe2(pipe[:], syscall.O_CLOEXEC|syscall.O_NONBLOCK); err != nil {
		return err
	}
	defer syscall.Close(pipe[0])
	defer syscall.Close(pipe[1])
	if fd >= 1024 || pipe[0] >= 1024 {
		return errors.New("watch_fd_limit")
	}
	woken := make(chan struct{})
	stop := context.AfterFunc(ctx, func() { syscall.Write(pipe[1], []byte{1}); close(woken) })
	defer func() {
		if !stop() {
			<-woken
		}
	}()
	directories := map[int]string{}
	add := func() {
		for _, path := range paths {
			dir := filepath.Dir(path)
			if strings.HasSuffix(path, "/") {
				dir = strings.TrimSuffix(path, "/")
			}
			for {
				if info, e := os.Stat(dir); e == nil && info.IsDir() {
					break
				}
				parent := filepath.Dir(dir)
				if parent == dir {
					break
				}
				dir = parent
			}
			wd, e := syscall.InotifyAddWatch(fd, dir, syscall.IN_MOVED_TO|syscall.IN_MODIFY|syscall.IN_CLOSE_WRITE|syscall.IN_CREATE|syscall.IN_DELETE_SELF|syscall.IN_MOVE_SELF)
			if e == nil {
				directories[wd] = dir
			}
		}
	}
	add()
	for _, p := range paths {
		changed(p)
	}
	buffer := make([]byte, 65536)
	for {
		var set syscall.FdSet
		set.Bits[fd/64] |= 1 << uint(fd%64)
		set.Bits[pipe[0]/64] |= 1 << uint(pipe[0]%64)
		max := fd
		if pipe[0] > max {
			max = pipe[0]
		}
		_, err = syscall.Select(max+1, &set, nil, nil, nil)
		if err == syscall.EINTR {
			continue
		}
		if err != nil {
			return err
		}
		if set.Bits[pipe[0]/64]&(1<<uint(pipe[0]%64)) != 0 {
			return nil
		}
		n, err := syscall.Read(fd, buffer)
		if err == syscall.EAGAIN {
			continue
		}
		if err != nil {
			return err
		}
		touched := map[string]bool{}
		for offset := 0; offset+16 <= n; {
			wd := int(int32(binary.LittleEndian.Uint32(buffer[offset:])))
			mask := binary.LittleEndian.Uint32(buffer[offset+4:])
			length := int(binary.LittleEndian.Uint32(buffer[offset+12:]))
			if offset+16+length > n {
				break
			}
			name := strings.TrimRight(string(buffer[offset+16:offset+16+length]), "\x00")
			if mask&syscall.IN_Q_OVERFLOW != 0 {
				for _, p := range paths {
					touched[p] = true
				}
			}
			if mask&syscall.IN_IGNORED != 0 {
				delete(directories, wd)
			}
			event := filepath.Join(directories[wd], name)
			for _, p := range paths {
				if event == p || strings.HasPrefix(p, event+string(filepath.Separator)) || (strings.HasSuffix(p, "/") && strings.HasPrefix(event, p)) {
					touched[p] = true
				}
			}
			offset += 16 + length
		}
		add()
		for p := range touched {
			changed(p)
		}
	}
}
