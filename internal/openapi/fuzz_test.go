package openapi

import "testing"

func FuzzStrictJSON(f *testing.F) {
	for _, seed := range []string{`{"slot":0,"number":"12345","text":"fixture\ntext","request_id":"fixture-123"}`, `null`, `{"slot":0} {}`, "\xff"} {
		f.Add([]byte(seed))
	}
	f.Fuzz(func(t *testing.T, data []byte) {
		if len(data) > 128*1024 {
			return
		}
		var value smsRequest
		_ = strictJSON(data, &value)
	})
}
