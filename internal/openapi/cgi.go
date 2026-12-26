package openapi

import (
	"context"
	"fmt"
	"io"
	"net"
	"net/http"
	"net/url"
	"strconv"
	"strings"
	"time"
)

// CGI is a streaming HTTPS-to-private-Unix-socket bridge, not another public
// listener. Forward only known headers. uhttpd forwards a fixed header list:
// request_id belongs in JSON; SSE cursors have a query parameter fallback.
func CGI(ctx context.Context, in io.Reader, out io.Writer, env func(string) string, socket string) error {
	reject := func(status int, code string) error {
		_, e := fmt.Fprintf(out, "Status: %d %s\r\nContent-Type: application/json\r\nCache-Control: no-store\r\n\r\n{\"ok\":false,\"error\":{\"code\":%q}}\n", status, http.StatusText(status), code)
		return e
	}
	if env("HTTPS") != "on" && env("HTTPS") != "1" {
		return reject(426, "https_required")
	}
	u, e := url.ParseRequestURI(env("REQUEST_URI"))
	if e != nil || u.IsAbs() || (!strings.HasPrefix(u.Path, URLPrefix+"/") && u.Path != URLPrefix) {
		return reject(400, "invalid_request")
	}
	n := int64(0)
	if value := env("CONTENT_LENGTH"); value != "" {
		n, e = strconv.ParseInt(value, 10, 64)
		if e != nil || n < 0 || n > 128*1024 {
			return reject(413, "body_too_large")
		}
	}
	path := strings.TrimPrefix(u.EscapedPath(), URLPrefix)
	if path == "" {
		path = "/"
	}
	if u.RawQuery != "" {
		path += "?" + u.RawQuery
	}
	ctx, cancel := context.WithTimeout(ctx, 50*time.Second)
	defer cancel()
	req, e := http.NewRequestWithContext(ctx, env("REQUEST_METHOD"), "http://localhost"+path, io.LimitReader(in, n))
	if e != nil {
		return reject(400, "invalid_request")
	}
	req.ContentLength = n
	req.Header.Set("Authorization", env("HTTP_AUTHORIZATION"))
	req.Header.Set("Content-Type", env("CONTENT_TYPE"))
	req.Header.Set("Origin", env("HTTP_ORIGIN"))
	req.Header.Set("X-E5-SIP-HTTPS", "1")
	req.Header.Set("X-E5-SIP-Host", env("HTTP_HOST"))
	req.Header.Set("Last-Event-ID", env("HTTP_LAST_EVENT_ID"))
	transport := &http.Transport{DisableKeepAlives: true, DialContext: func(ctx context.Context, _, _ string) (net.Conn, error) {
		return (&net.Dialer{Timeout: 3 * time.Second}).DialContext(ctx, "unix", socket)
	}}
	defer transport.CloseIdleConnections()
	response, e := (&http.Client{Transport: transport}).Do(req)
	if e != nil {
		return reject(503, "gateway_unavailable")
	}
	defer response.Body.Close()
	// uhttpd ignores a CGI Status field unless a reason follows the 3 digits.
	// Missing it silently turns 401/403/409/202 into the default 200 OK.
	if _, e = fmt.Fprintf(out, "Status: %d %s\r\n", response.StatusCode, http.StatusText(response.StatusCode)); e != nil {
		return e
	}
	for _, h := range []string{"Content-Type", "Content-Length", "Content-Disposition", "Cache-Control", "Retry-After", "WWW-Authenticate", "X-Content-Type-Options", "X-Accel-Buffering"} {
		if value := response.Header.Get(h); value != "" {
			if _, e = fmt.Fprintf(out, "%s: %s\r\n", h, value); e != nil {
				return e
			}
		}
	}
	if _, e = io.WriteString(out, "\r\n"); e != nil {
		return e
	}
	_, e = io.Copy(out, response.Body)
	return e
}
