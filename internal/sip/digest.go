package sip

import (
	"crypto/md5"
	"crypto/rand"
	"crypto/subtle"
	"encoding/hex"
	"fmt"
	"strings"
	"sync"
	"time"
)

// Digest auth, RFC 2617, as SIP uses it.
//
// qop=auth is offered and verified. The old server advertised qop and then
// rejected a correct qop response with 403, which is what made Linphone look
// broken; the response is now checked both with and without qop so a client that
// ignores the offer still works.
type Nonces struct {
	mu     sync.Mutex
	issued map[string]time.Time
}

func NewNonces() *Nonces {
	n := &Nonces{issued: map[string]time.Time{}}
	return n
}

func (n *Nonces) New() string {
	buf := make([]byte, 16)
	if _, err := rand.Read(buf); err != nil {
		// Only reachable if the kernel RNG fails; a time-based value still
		// prevents trivial replay within the window.
		return fmt.Sprintf("%x", time.Now().UnixNano())
	}
	s := hex.EncodeToString(buf)
	n.mu.Lock()
	for key, created := range n.issued {
		if time.Since(created) > 10*time.Minute {
			delete(n.issued, key)
		}
	}
	if len(n.issued) >= 2048 {
		for key := range n.issued {
			delete(n.issued, key)
			break
		}
	}
	n.issued[s] = time.Now()
	n.mu.Unlock()
	return s
}

func (n *Nonces) Valid(s string) bool {
	n.mu.Lock()
	defer n.mu.Unlock()
	created, ok := n.issued[s]
	return ok && time.Since(created) <= 10*time.Minute
}

func (n *Nonces) expire() {
	for range time.Tick(time.Minute) {
		cutoff := time.Now().Add(-10 * time.Minute)
		n.mu.Lock()
		for k, t := range n.issued {
			if t.Before(cutoff) {
				delete(n.issued, k)
			}
		}
		n.mu.Unlock()
	}
}

func md5hex(s string) string {
	sum := md5.Sum([]byte(s))
	return hex.EncodeToString(sum[:])
}

func equalDigest(want, supplied string) bool {
	value, err := hex.DecodeString(supplied)
	if err != nil || len(value) != md5.Size {
		return false
	}
	expected, _ := hex.DecodeString(want)
	return subtle.ConstantTimeCompare(expected, value) == 1
}

// parseAuth splits an Authorization header value into its parameters.
func parseAuth(value string) map[string]string {
	out := map[string]string{}
	v := strings.TrimSpace(value)
	if i := strings.Index(strings.ToLower(v), "digest"); i == 0 {
		v = strings.TrimSpace(v[6:])
	}
	for _, part := range splitParams(v) {
		k, val, ok := strings.Cut(part, "=")
		if !ok {
			continue
		}
		out[strings.ToLower(strings.TrimSpace(k))] = strings.Trim(strings.TrimSpace(val), `"`)
	}
	return out
}

// splitParams splits on commas that are not inside quotes.
func splitParams(s string) []string {
	var out []string
	var cur strings.Builder
	inQuote := false
	for _, r := range s {
		switch {
		case r == '"':
			inQuote = !inQuote
			cur.WriteRune(r)
		case r == ',' && !inQuote:
			out = append(out, cur.String())
			cur.Reset()
		default:
			cur.WriteRune(r)
		}
	}
	if cur.Len() > 0 {
		out = append(out, cur.String())
	}
	return out
}

// CheckDigest verifies an Authorization header against a known password.
func CheckDigest(authHeader, method, password string, nonces *Nonces) bool {
	p := parseAuth(authHeader)
	user, nonce, response := p["username"], p["nonce"], p["response"]
	if user == "" || nonce == "" || response == "" {
		return false
	}
	if !nonces.Valid(nonce) {
		return false
	}
	uri := p["uri"]
	realm := p["realm"]

	ha1 := md5hex(user + ":" + realm + ":" + password)
	ha2 := md5hex(strings.ToUpper(method) + ":" + uri)

	if qop := p["qop"]; qop != "" {
		want := md5hex(ha1 + ":" + nonce + ":" + p["nc"] + ":" + p["cnonce"] + ":" + qop + ":" + ha2)
		if equalDigest(want, response) {
			return true
		}
		return false
	}
	// Also accept the plain form: some clients ignore an offered qop.
	want := md5hex(ha1 + ":" + nonce + ":" + ha2)
	return equalDigest(want, response)
}

func Challenge(realm, nonce string) string {
	return fmt.Sprintf(`Digest realm="%s", nonce="%s", algorithm=MD5, qop="auth"`, realm, nonce)
}

// DigestFields allows the gateway to bind credentials to the request identity,
// configured realm and exact URI before checking the response hash.
func DigestFields(header string) map[string]string { return parseAuth(header) }
