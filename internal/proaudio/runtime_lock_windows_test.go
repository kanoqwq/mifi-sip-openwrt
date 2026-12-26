//go:build proaudio_offline

package proaudio

import (
	"os"

	"golang.org/x/sys/windows"
)

// Tests exercise the same Manager with an isolated fake RuntimeHost. This is
// only the Windows fixture lock, not a Windows hardware/driver implementation.
func lockAudio(file *os.File) error {
	var overlapped windows.Overlapped
	return windows.LockFileEx(windows.Handle(file.Fd()), windows.LOCKFILE_EXCLUSIVE_LOCK|windows.LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &overlapped)
}
