package sip

import (
	"fmt"
	"strconv"
	"strings"
)

// Message is one SIP request or response.
//
// Headers keep their original spelling for the wire but are looked up
// case-insensitively, and their order is preserved: Via order is what makes
// proxying work at all, so a map alone would be wrong.
type Message struct {
	IsResponse bool

	// request line
	Method     string
	RequestURI string

	// status line
	Status int
	Reason string

	Headers []Header
	Body    []byte
}

type Header struct {
	Name  string
	Value string
}

func canonical(name string) string {
	name = strings.ToLower(strings.TrimSpace(name))
	if full, ok := map[string]string{"v": "via", "f": "from", "t": "to", "i": "call-id", "m": "contact", "l": "content-length", "c": "content-type"}[name]; ok {
		return full
	}
	return name
}

// Get returns the first value of a header, or "".
func (m *Message) Get(name string) string {
	c := canonical(name)
	for _, h := range m.Headers {
		if canonical(h.Name) == c {
			return h.Value
		}
	}
	return ""
}

// GetAll returns every value of a header, in wire order.
func (m *Message) GetAll(name string) []string {
	c := canonical(name)
	var out []string
	for _, h := range m.Headers {
		if canonical(h.Name) == c {
			out = append(out, h.Value)
		}
	}
	return out
}

func (m *Message) Set(name, value string) {
	c := canonical(name)
	for i := range m.Headers {
		if canonical(m.Headers[i].Name) == c {
			m.Headers[i].Value = value
			return
		}
	}
	m.Headers = append(m.Headers, Header{name, value})
}

func (m *Message) Add(name, value string) {
	m.Headers = append(m.Headers, Header{name, value})
}

// Prepend puts a header first, which is where a proxy's own Via has to go.
func (m *Message) Prepend(name, value string) {
	m.Headers = append([]Header{{name, value}}, m.Headers...)
}

func (m *Message) Remove(name string) {
	c := canonical(name)
	out := m.Headers[:0]
	for _, h := range m.Headers {
		if canonical(h.Name) != c {
			out = append(out, h)
		}
	}
	m.Headers = out
}

// RemoveFirst drops only the topmost instance — used to strip our own Via off a
// response without touching the ones below it.
func (m *Message) RemoveFirst(name string) bool {
	c := canonical(name)
	for i, h := range m.Headers {
		if canonical(h.Name) == c {
			m.Headers = append(m.Headers[:i:i], m.Headers[i+1:]...)
			return true
		}
	}
	return false
}

// CSeqMethod is the method a response is answering, which is the only reliable
// way to tell what a 200 OK is for.
func (m *Message) CSeqMethod() string {
	parts := strings.Fields(m.Get("CSeq"))
	if len(parts) >= 2 {
		return strings.ToUpper(parts[1])
	}
	return ""
}

func (m *Message) CSeqNumber() int {
	parts := strings.Fields(m.Get("CSeq"))
	if len(parts) >= 1 {
		n, err := strconv.Atoi(parts[0])
		if err == nil {
			return n
		}
	}
	return 0
}

func ParseMessage(raw []byte) (*Message, error) {
	text := string(raw)
	head, body, found := strings.Cut(text, "\r\n\r\n")
	if !found {
		// Be tolerant of bare-LF senders; some embedded stacks do this.
		head, body, found = strings.Cut(text, "\n\n")
		if !found {
			head = text
		}
	}
	lines := strings.Split(strings.ReplaceAll(head, "\r\n", "\n"), "\n")
	if len(lines) == 0 || lines[0] == "" {
		return nil, fmt.Errorf("empty message")
	}

	m := &Message{Body: []byte(body)}
	first := lines[0]
	if strings.HasPrefix(first, "SIP/2.0") {
		m.IsResponse = true
		parts := strings.SplitN(first, " ", 3)
		if len(parts) < 2 {
			return nil, fmt.Errorf("bad status line %q", first)
		}
		code, err := strconv.Atoi(parts[1])
		if err != nil {
			return nil, fmt.Errorf("bad status code in %q", first)
		}
		m.Status = code
		if len(parts) == 3 {
			m.Reason = parts[2]
		}
	} else {
		parts := strings.SplitN(first, " ", 3)
		if len(parts) < 2 {
			return nil, fmt.Errorf("bad request line %q", first)
		}
		m.Method = strings.ToUpper(parts[0])
		m.RequestURI = parts[1]
	}

	for _, line := range lines[1:] {
		if line == "" {
			continue
		}
		// Folded continuation lines belong to the previous header.
		if (line[0] == ' ' || line[0] == '\t') && len(m.Headers) > 0 {
			m.Headers[len(m.Headers)-1].Value += " " + strings.TrimSpace(line)
			continue
		}
		name, value, ok := strings.Cut(line, ":")
		if !ok {
			continue
		}
		m.Headers = append(m.Headers, Header{strings.TrimSpace(name), strings.TrimSpace(value)})
	}
	return m, nil
}

func (m *Message) Bytes() []byte {
	var b strings.Builder
	if m.IsResponse {
		reason := m.Reason
		if reason == "" {
			reason = statusReason(m.Status)
		}
		fmt.Fprintf(&b, "SIP/2.0 %d %s\r\n", m.Status, reason)
	} else {
		fmt.Fprintf(&b, "%s %s SIP/2.0\r\n", m.Method, m.RequestURI)
	}
	wroteLength := false
	for _, h := range m.Headers {
		if canonical(h.Name) == "content-length" {
			continue // always recomputed, never trusted
		}
		fmt.Fprintf(&b, "%s: %s\r\n", h.Name, h.Value)
	}
	if !wroteLength {
		fmt.Fprintf(&b, "Content-Length: %d\r\n", len(m.Body))
	}
	b.WriteString("\r\n")
	out := append([]byte(b.String()), m.Body...)
	return out
}

// Response builds a reply that mirrors the parts of the request a UAC needs to
// match it: all Vias, From, To, Call-ID, CSeq.
func (m *Message) Response(status int, reason string) *Message {
	r := &Message{IsResponse: true, Status: status, Reason: reason}
	for _, name := range []string{"Via", "From", "To", "Call-ID", "CSeq"} {
		for _, v := range m.GetAll(name) {
			r.Add(name, v)
		}
	}
	return r
}

func statusReason(code int) string {
	switch code {
	case 100:
		return "Trying"
	case 180:
		return "Ringing"
	case 200:
		return "OK"
	case 401:
		return "Unauthorized"
	case 403:
		return "Forbidden"
	case 404:
		return "Not Found"
	case 405:
		return "Method Not Allowed"
	case 408:
		return "Request Timeout"
	case 480:
		return "Temporarily Unavailable"
	case 486:
		return "Busy Here"
	case 488:
		return "Not Acceptable Here"
	case 500:
		return "Server Internal Error"
	case 503:
		return "Service Unavailable"
	default:
		return "OK"
	}
}

// URIUser pulls the user part out of a header value or URI:
// `"Name" <sip:client1@host>;tag=x` -> `client1`
func URIUser(value string) string {
	s := value
	if i := strings.Index(s, "<"); i >= 0 {
		if j := strings.Index(s[i:], ">"); j > 0 {
			s = s[i+1 : i+j]
		}
	}
	if i := strings.Index(s, "sip:"); i >= 0 {
		s = s[i+4:]
	}
	if i := strings.Index(s, "@"); i >= 0 {
		s = s[:i]
	}
	if i := strings.IndexAny(s, ";?"); i >= 0 {
		s = s[:i]
	}
	return strings.TrimSpace(s)
}

// Tag extracts the tag parameter from a From/To header.
func Tag(value string) string {
	i := strings.Index(strings.ToLower(value), "tag=")
	if i < 0 {
		return ""
	}
	s := value[i+4:]
	if j := strings.IndexAny(s, ";>, "); j >= 0 {
		s = s[:j]
	}
	return strings.TrimSpace(s)
}
