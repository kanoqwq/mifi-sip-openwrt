package notifications

import (
	"context"
	"fmt"
	"io"
	"net"
	"net/http"
	"net/url"
	"time"
)

// CGI exposes only the read-only event stream through existing uhttpd. The
// LuCI session travels in an Authorization header, never a URL or access log.
func CGI(ctx context.Context, out io.Writer, env func(string) string, socket string) error {
	reject := func(code int) error {
		_, err := fmt.Fprintf(out, "Status: %d %s\r\nContent-Type: text/plain\r\nCache-Control: no-store\r\n\r\nUnavailable\n", code, http.StatusText(code))
		return err
	}
	u, err := url.ParseRequestURI(env("REQUEST_URI"))
	if err != nil || u.IsAbs() || u.Path != URLPrefix || u.RawQuery != "" || env("REQUEST_METHOD") != "GET" {
		return reject(400)
	}
	ctx, cancel := context.WithTimeout(ctx, 50*time.Second)
	defer cancel()
	req, _ := http.NewRequestWithContext(ctx, http.MethodGet, "http://localhost/events", nil)
	req.Header.Set("Authorization", env("HTTP_AUTHORIZATION"))
	req.Header.Set("Origin", env("HTTP_ORIGIN"))
	req.Header.Set("X-E5-SIP-Host", env("HTTP_HOST"))
	if env("HTTPS") == "on" || env("HTTPS") == "1" {
		req.Header.Set("X-E5-SIP-HTTPS", "1")
	}
	transport := &http.Transport{DisableKeepAlives: true, DialContext: func(ctx context.Context, _, _ string) (net.Conn, error) {
		return (&net.Dialer{Timeout: 3 * time.Second}).DialContext(ctx, "unix", socket)
	}}
	defer transport.CloseIdleConnections()
	res, err := (&http.Client{Transport: transport}).Do(req)
	if err != nil {
		return reject(503)
	}
	defer res.Body.Close()
	if _, err = fmt.Fprintf(out, "Status: %d %s\r\n", res.StatusCode, http.StatusText(res.StatusCode)); err != nil {
		return err
	}
	for _, header := range []string{"Content-Type", "Cache-Control", "X-Content-Type-Options", "X-Accel-Buffering"} {
		if value := res.Header.Get(header); value != "" {
			if _, err = fmt.Fprintf(out, "%s: %s\r\n", header, value); err != nil {
				return err
			}
		}
	}
	if _, err = io.WriteString(out, "\r\n"); err != nil {
		return err
	}
	_, err = io.Copy(out, res.Body)
	return err
}
