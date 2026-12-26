package provision

import (
	"fmt"
	"io"
	"net/url"
)

// CGI writes only sanitized HTTP failures; no query string, token or credential
// is sent to stderr/logs. HEAD does not fetch or consume the provisioning data.
func CGI(out io.Writer, method, query string, load func(string) ([]byte, error)) {
	status, body := "404 Not Found", []byte("Binding code expired or unavailable.\n")
	typeName := "text/plain; charset=utf-8"
	if method != "GET" && method != "HEAD" {
		status = "405 Method Not Allowed"
	} else if len(query) <= 128 {
		q, err := url.ParseQuery(query)
		if err == nil && len(q) == 1 && len(q["token"]) == 1 && tokenPattern.MatchString(q.Get("token")) {
			if raw, e := load(q.Get("token")); e == nil {
				status = "200 OK"
				body = raw
				typeName = "application/xml; charset=utf-8"
			}
		}
	}
	fmt.Fprintf(out, "Status: %s\r\nContent-Type: %s\r\nCache-Control: no-store, private\r\nPragma: no-cache\r\nReferrer-Policy: no-referrer\r\nX-Content-Type-Options: nosniff\r\nContent-Length: %d\r\n\r\n", status, typeName, len(body))
	if method != "HEAD" {
		out.Write(body)
	}
}
