package provision

import (
	"context"
	"net"
	"net/url"
	"os/exec"
	"strconv"
	"strings"
	"time"
)

// This is an explicit user-selected compatibility option, not an automatic
// HTTPS downgrade. Read the existing listener only; never open or reconfigure it.
func webHTTPOrigin(origin string) string {
	ctx, cancel := context.WithTimeout(context.Background(), 2*time.Second)
	defer cancel()
	listeners, err := exec.CommandContext(ctx, "uci", "-q", "get", "uhttpd.main.listen_http").Output()
	if err != nil || len(listeners) > 4096 {
		return ""
	}
	redirect, err := exec.CommandContext(ctx, "uci", "-q", "get", "uhttpd.main.redirect_https").Output()
	if err != nil && ctx.Err() != nil {
		return ""
	}
	return httpOrigin(origin, string(listeners), string(redirect))
}

func httpOrigin(origin, listeners, redirect string) string {
	u, err := validOrigin(origin)
	if err != nil {
		return ""
	}
	switch strings.ToLower(strings.TrimSpace(redirect)) {
	case "", "0", "false", "no", "off":
	default:
		return ""
	}
	for _, listener := range strings.Fields(listeners) {
		host, port, err := net.SplitHostPort(listener)
		n, portErr := strconv.Atoi(port)
		if err != nil || portErr != nil || n < 1 || n > 65535 || strconv.Itoa(n) != port {
			continue
		}
		ip := net.ParseIP(host)
		if ip == nil {
			continue
		}
		target := net.ParseIP(u.Hostname())
		if target != nil {
			if target.To4() != nil && ip.To4() == nil || target.To4() == nil && ip.To4() != nil {
				continue
			}
			if !ip.IsUnspecified() && !ip.Equal(target) {
				continue
			}
		} else if !ip.IsUnspecified() {
			// No DNS lookup or guess that a listener on another address is reachable.
			continue
		}
		h := net.JoinHostPort(u.Hostname(), port)
		if n == 80 {
			h = u.Hostname()
			if strings.Contains(h, ":") {
				h = "[" + h + "]"
			}
		}
		return (&url.URL{Scheme: "http", Host: h}).String()
	}
	return ""
}
