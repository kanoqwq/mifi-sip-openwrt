package proaudio

import (
	"os"
	"syscall"
)

func lockAudio(file *os.File) error {
	return syscall.Flock(int(file.Fd()), syscall.LOCK_EX|syscall.LOCK_NB)
}
