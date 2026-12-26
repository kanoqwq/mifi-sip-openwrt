package e5

import (
	"context"
	"encoding/json"
	"errors"
	"io"
	"os"
	"os/exec"
	"strconv"
	"unicode/utf8"
)

type SMS struct {
	ID        int64  `json:"id"`
	Card      int    `json:"card"`
	Number    string `json:"number"`
	Text      string `json:"text"`
	Time      string `json:"time"`
	Direction string `json:"direction"`
}

func ReadInbox(path string) ([]SMS, error) {
	f, err := os.Open(path)
	if err != nil {
		return nil, err
	}
	defer f.Close()
	var inbox struct {
		Messages []SMS `json:"messages"`
	}
	err = json.NewDecoder(io.LimitReader(f, 32*1024*1024)).Decode(&inbox)
	return inbox.Messages, err
}
func (b Backend) SendSMS(ctx context.Context, number, text string, sim int) error {
	if !numberPattern.MatchString(number) || sim < 0 || sim > 1 || !utf8.ValidString(text) || len([]rune(text)) == 0 || len([]rune(text)) > 1000 {
		return errors.New("invalid_sms")
	}
	f, err := os.CreateTemp("", "e5-sip-sms-*")
	if err != nil {
		return err
	}
	defer os.Remove(f.Name())
	if _, err = f.WriteString(text); err != nil {
		f.Close()
		return err
	}
	if err = f.Close(); err != nil {
		return err
	}
	var raw []byte
	if b.RunSMS != nil {
		raw, err = b.RunSMS(ctx, number, f.Name(), strconv.Itoa(sim))
	} else {
		raw, err = exec.CommandContext(ctx, "/usr/libexec/e5-sms-send", number, f.Name(), strconv.Itoa(sim)).Output()
	}
	if err != nil {
		return errors.New("sms_result_unknown")
	}
	var result struct {
		OK             bool `json:"ok"`
		RetrySafe      bool `json:"retry_safe"`
		SubmittedParts int  `json:"submitted_parts"`
	}
	if json.Unmarshal(raw, &result) != nil {
		return errors.New("sms_result_unknown")
	}
	if !result.OK {
		if result.SubmittedParts > 0 {
			return errors.New("sms_partially_submitted")
		}
		return errors.New("sms_submission_failed")
	}
	return nil
}
