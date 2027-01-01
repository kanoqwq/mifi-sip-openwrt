// Package provision serves short-lived Linphone remote configuration through
// the existing uhttpd CGI. No listener, goroutine, modem command or timer lives here.
package provision

import (
	"crypto/rand"
	"crypto/sha256"
	"crypto/subtle"
	"encoding/base64"
	"encoding/hex"
	"encoding/json"
	"encoding/xml"
	"errors"
	"fmt"
	"net"
	"net/url"
	"os"
	"path/filepath"
	"regexp"
	"strings"
	"syscall"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/config"
	qrcode "github.com/skip2/go-qrcode"
)

var ErrUnavailable = errors.New("provisioning_unavailable")
var ErrOrigin = errors.New("invalid_provisioning_origin")
var tokenPattern = regexp.MustCompile(`^[a-f0-9]{64}$`)

type Store struct {
	Dir string
	Now func() time.Time
}
type Grant struct {
	Username  string    `json:"username"`
	Companion string    `json:"companion,omitempty"`
	Digest    string    `json:"digest"`
	Config    string    `json:"config"`
	Expires   time.Time `json:"expires"`
}
type Code struct {
	URL        string    `json:"url"`
	PNG        string    `json:"png"`
	Expires    time.Time `json:"expires"`
	HTTPOrigin string    `json:"http_origin,omitempty"`
}

func Default() Store { return Store{Dir: "/run/e5-sip/provision"} }
func (s Store) now() time.Time {
	if s.Now != nil {
		return s.Now()
	}
	return time.Now()
}
func sum(raw []byte) string { h := sha256.Sum256(raw); return hex.EncodeToString(h[:]) }
func fingerprint(c config.Config, a config.Account) string {
	// Changes to any account property or listener invalidate an outstanding code.
	b, _ := json.Marshal(struct {
		Enabled                  bool
		Listen, Advertise, Realm string
		Account                  config.Account
	}{c.Enabled, c.Listen, c.AdvertiseIP, c.Realm, a})
	return sum(b)
}
func selected(c config.Config, user, companion string) ([]config.Account, string, error) {
	a, err := account(c, user)
	if err != nil {
		return nil, "", err
	}
	accounts := []config.Account{a}
	key := fingerprint(c, a)
	if companion != "" {
		b, err := account(c, companion)
		if err != nil || b.Username == a.Username || b.SIM == a.SIM {
			return nil, "", ErrUnavailable
		}
		accounts = append(accounts, b)
		key = sum([]byte(key + ":" + fingerprint(c, b)))
	}
	return accounts, key, nil
}
func account(c config.Config, user string) (config.Account, error) {
	if !c.Enabled {
		return config.Account{}, ErrUnavailable
	}
	for _, a := range c.Accounts {
		if a.Username == user && a.Enabled {
			return a, nil
		}
	}
	return config.Account{}, ErrUnavailable
}
func (s Store) locked(fn func() error) error {
	if err := os.MkdirAll(s.Dir, 0700); err != nil {
		return ErrUnavailable
	}
	info, err := os.Lstat(s.Dir)
	if err != nil || !info.IsDir() || info.Mode()&os.ModeSymlink != 0 || info.Mode().Perm()&0077 != 0 {
		return ErrUnavailable
	}
	fd, err := syscall.Open(filepath.Join(s.Dir, ".lock"), syscall.O_CREAT|syscall.O_RDWR|syscall.O_CLOEXEC|syscall.O_NOFOLLOW, 0600)
	if err != nil {
		return ErrUnavailable
	}
	defer syscall.Close(fd)
	if syscall.Flock(fd, syscall.LOCK_EX) != nil {
		return ErrUnavailable
	}
	defer syscall.Flock(fd, syscall.LOCK_UN)
	return fn()
}
func (s Store) path(user string) string { return filepath.Join(s.Dir, sum([]byte(user))+".json") }
func validOrigin(origin string) (*url.URL, error) {
	u, err := url.Parse(origin)
	if err != nil || len(origin) > 512 || strings.ContainsAny(origin, "\r\n\x00\\") || u.User != nil || u.Opaque != "" || (u.Scheme != "http" && u.Scheme != "https") || u.Host == "" || (u.Path != "" && u.Path != "/") || u.RawQuery != "" || u.Fragment != "" || u.ForceQuery {
		return nil, ErrOrigin
	}
	h := u.Hostname()
	if h == "" || strings.ContainsAny(h, " <>\t") {
		return nil, ErrOrigin
	}
	if p := u.Port(); p != "" {
		var n int
		if _, err := fmt.Sscanf(p, "%d", &n); err != nil || n < 1 || n > 65535 || fmt.Sprint(n) != p {
			return nil, ErrOrigin
		}
	}
	return u, nil
}
func (s Store) Create(c config.Config, user, origin string) (Code, error) {
	return s.CreatePair(c, user, "", origin)
}
func (s Store) CreatePair(c config.Config, user, companion, origin string) (Code, error) {
	if err := c.Validate(); err != nil {
		return Code{}, ErrUnavailable
	}
	accounts, key, err := selected(c, user, companion)
	if err != nil {
		return Code{}, err
	}
	u, err := validOrigin(origin)
	if err != nil {
		return Code{}, err
	}
	b := make([]byte, 32)
	if _, err = rand.Read(b); err != nil {
		return Code{}, ErrUnavailable
	}
	token := hex.EncodeToString(b)
	u.Path = "/cgi-bin/e5-sip-provision"
	u.RawQuery = url.Values{"token": {token}}.Encode()
	code := Code{URL: u.String(), Expires: s.now().Add(5 * time.Minute), HTTPOrigin: webHTTPOrigin(origin)}
	png, err := qrcode.Encode(code.URL, qrcode.Medium, 320)
	if err != nil {
		return Code{}, ErrUnavailable
	}
	code.PNG = "data:image/png;base64," + base64.StdEncoding.EncodeToString(png)
	g := Grant{Username: accounts[0].Username, Companion: companion, Digest: sum([]byte(token)), Config: key, Expires: code.Expires}
	err = s.locked(func() error {
		// Only request-triggered cleanup, bounded by configured account count.
		entries, e := os.ReadDir(s.Dir)
		if e != nil {
			return ErrUnavailable
		}
		for _, entry := range entries {
			if strings.HasSuffix(entry.Name(), ".json") {
				p := filepath.Join(s.Dir, entry.Name())
				raw, e := os.ReadFile(p)
				var old Grant
				if e != nil || len(raw) > 4096 || json.Unmarshal(raw, &old) != nil || !s.now().Before(old.Expires) {
					_ = os.Remove(p)
				}
			}
		}
		f, e := os.CreateTemp(s.Dir, ".grant-*")
		if e != nil {
			return ErrUnavailable
		}
		defer os.Remove(f.Name())
		e = json.NewEncoder(f).Encode(g)
		if ce := f.Close(); e == nil {
			e = ce
		}
		if e != nil {
			return ErrUnavailable
		}
		if os.Rename(f.Name(), s.path(user)) != nil {
			return ErrUnavailable
		}
		return nil
	})
	if err != nil {
		return Code{}, err
	}
	return code, nil
}
func (s Store) Revoke(user string) error {
	if _, err := os.Lstat(s.Dir); os.IsNotExist(err) {
		return nil
	}
	return s.locked(func() error {
		entries, err := os.ReadDir(s.Dir)
		if err != nil || len(entries) > 64 {
			return ErrUnavailable
		}
		for _, entry := range entries {
			if entry.Type() != 0 || !strings.HasSuffix(entry.Name(), ".json") {
				continue
			}
			path := filepath.Join(s.Dir, entry.Name())
			raw, err := os.ReadFile(path)
			var g Grant
			if err != nil || len(raw) > 4096 || json.Unmarshal(raw, &g) != nil {
				return ErrUnavailable
			}
			if g.Username == user || g.Companion == user {
				if err := os.Remove(path); err != nil && !os.IsNotExist(err) {
					return ErrUnavailable
				}
			}
		}
		return nil
	})
}
func (s Store) Read(c config.Config, token string) ([]byte, error) {
	if !tokenPattern.MatchString(token) || c.Validate() != nil {
		return nil, ErrUnavailable
	}
	var data []byte
	err := s.locked(func() error {
		entries, e := os.ReadDir(s.Dir)
		if e != nil || len(entries) > 64 {
			return ErrUnavailable
		}
		digest := sum([]byte(token))
		for _, entry := range entries {
			if entry.Type() != 0 || !strings.HasSuffix(entry.Name(), ".json") {
				continue
			}
			p := filepath.Join(s.Dir, entry.Name())
			raw, e := os.ReadFile(p)
			var g Grant
			if e != nil || len(raw) > 4096 || json.Unmarshal(raw, &g) != nil {
				continue
			}
			if subtle.ConstantTimeCompare([]byte(digest), []byte(g.Digest)) != 1 {
				continue
			}
			accounts, key, e := selected(c, g.Username, g.Companion)
			if e != nil || !s.now().Before(g.Expires) || g.Config != key {
				_ = os.Remove(p)
				return ErrUnavailable
			}
			data, e = xmlAccounts(c, accounts)
			return e
		}
		return ErrUnavailable
	})
	return data, err
}

type entry struct {
	Name      string `xml:"name,attr"`
	Overwrite string `xml:"overwrite,attr"`
	Value     string `xml:",chardata"`
}
type section struct {
	Name    string  `xml:"name,attr"`
	Entries []entry `xml:"entry"`
}
type document struct {
	XMLName   xml.Name  `xml:"config"`
	Namespace string    `xml:"xmlns,attr"`
	Sections  []section `xml:"section"`
}

// XML follows liblinphone's documented linphonerc XML format. The temporary
// URL is not retained on subsequent app starts (transient_provisioning=1).
func XML(c config.Config, a config.Account) ([]byte, error) {
	return xmlAccounts(c, []config.Account{a})
}
func xmlAccounts(c config.Config, accounts []config.Account) ([]byte, error) {
	host, port, err := net.SplitHostPort(c.Listen)
	if err != nil {
		return nil, ErrUnavailable
	}
	if c.AdvertiseIP != "" {
		host = c.AdvertiseIP
	}
	server := net.JoinHostPort(host, port)
	d := document{Namespace: "http://www.linphone.org/xsds/lpconfig.xsd"}
	add := func(name string, pairs ...string) {
		v := section{Name: name}
		for i := 0; i < len(pairs); i += 2 {
			v.Entries = append(v.Entries, entry{pairs[i], "true", pairs[i+1]})
		}
		d.Sections = append(d.Sections, v)
	}
	add("misc", "transient_provisioning", "1", "add_missing_audio_codecs", "0")
	add("sip", "default_proxy", "0", "media_encryption", "none", "media_encryption_mandatory", "0")
	for i, a := range accounts {
		index := fmt.Sprint(i)
		add("proxy_"+index, "reg_identity", "sip:"+a.Username+"@"+server, "reg_proxy", "sip:"+server+";transport=udp",
			"reg_route", "sip:"+server+";transport=udp;lr", "reg_sendregister", "1", "reg_expires", "300", "realm", c.Realm, "publish", "0", "avpf", "0")
		add("auth_info_"+index, "username", a.Username, "passwd", a.Password, "realm", c.Realm, "domain", host, "algorithm", "MD5")
	}
	codecIndex := 0
	if c.PreferWideband {
		add("audio_codec_0", "mime", "G722", "rate", "8000", "channels", "1", "enabled", "1", "recv_fmtp", "")
		codecIndex++
	}
	add(fmt.Sprintf("audio_codec_%d", codecIndex), "mime", "PCMU", "rate", "8000", "channels", "1", "enabled", "1", "recv_fmtp", "")
	// liblinphone reads the numbered list until an absent/empty mime.
	add(fmt.Sprintf("audio_codec_%d", codecIndex+1), "mime", "")
	add("video", "automatically_initiate", "0", "automatically_accept", "0")
	raw, err := xml.MarshalIndent(d, "", "  ")
	if err != nil {
		return nil, ErrUnavailable
	}
	return append([]byte(xml.Header), raw...), nil
}
