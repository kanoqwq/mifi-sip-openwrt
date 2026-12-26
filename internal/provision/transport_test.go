package provision

import "testing"

func TestHTTPCompatibilityOriginUsesActualReachableListener(t *testing.T) {
	for _, v := range []struct{ origin, listeners, redirect, want string }{
		{"https://192.168.77.1", "0.0.0.0:80 [::]:80", "0", "http://192.168.77.1"},
		{"https://192.168.77.1:8443", "127.0.0.1:80 0.0.0.0:8088", "", "http://192.168.77.1:8088"},
		{"https://router.lan", "0.0.0.0:8080", "0", "http://router.lan:8080"},
		{"https://[fd00::1]:8443", "0.0.0.0:80 [::]:8080", "0", "http://[fd00::1]:8080"},
		{"https://192.168.77.1", "127.0.0.1:80", "0", ""},
		{"https://192.168.77.1", "192.168.9.1:80", "0", ""},
		{"https://192.168.77.1", "0.0.0.0:80", "1", ""},
		{"https://192.168.77.1", "0.0.0.0:80", "true", ""},
		{"https://192.168.77.1", "", "0", ""},
		{"https://192.168.77.1", "0.0.0.0:0 0.0.0.0:65536", "0", ""},
		{"https://name:password@router.lan", "0.0.0.0:80", "0", ""},
	} {
		if got := httpOrigin(v.origin, v.listeners, v.redirect); got != v.want {
			t.Errorf("compatibility origin: got %q, want %q", got, v.want)
		}
	}
}
