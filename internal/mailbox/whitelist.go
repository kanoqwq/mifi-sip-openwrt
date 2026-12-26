package mailbox

import (
	"errors"
	"net/url"
	"path"
	"regexp"
	"strings"

	"github.com/kanoqwq/e5-sip-gateway/internal/sip"
)

var whitelistPattern = regexp.MustCompile(`^\+?[0-9*?]{1,63}$`)

func validateWhitelist(patterns []string) error {
	if len(patterns) > 64 {
		return errors.New("invalid_mailbox_whitelist")
	}
	for _, pattern := range patterns {
		if !whitelistPattern.MatchString(pattern) {
			return errors.New("invalid_mailbox_whitelist")
		}
	}
	return nil
}

// Patterns match the whole normalized caller number: 138* is a prefix,
// *123* is a substring and ? matches one digit. An anonymous caller never
// matches; '+' and international prefixes are preserved rather than guessed.
func (s SlotSettings) Bypasses(number string) bool {
	number = sip.URIUser(strings.TrimSpace(number))
	if decoded, err := url.PathUnescape(number); err == nil {
		number = decoded
	}
	number = strings.TrimPrefix(number, "tel:")
	number = strings.NewReplacer(" ", "", "-", "", "(", "", ")", "").Replace(number)
	if number == "" {
		return false
	}
	for i, r := range number {
		if (r < '0' || r > '9') && !(r == '+' && i == 0) {
			return false
		}
	}
	if number == "+" {
		return false
	}
	for _, pattern := range s.Whitelist {
		if matched, err := path.Match(pattern, number); err == nil && matched {
			return true
		}
	}
	return false
}
