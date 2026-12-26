package provision

import (
	"encoding/xml"
	"os"
	"strings"
	"testing"

	"github.com/kanoqwq/e5-sip-gateway/internal/config"
)

func pairFixture(t *testing.T) (Store, config.Config) {
	s, c, _ := fixture(t)
	c.Accounts = append(c.Accounts,
		config.Account{Username: "other", Password: "other-private-password", Enabled: true, SIM: 0, Incoming: true},
		config.Account{Username: "not-selected", Password: "unselected-private-password", Enabled: true, SIM: 0})
	return s, c
}

func xmlFields(t *testing.T, raw []byte) map[string]map[string]string {
	t.Helper()
	var doc document
	if err := xml.Unmarshal(raw, &doc); err != nil {
		t.Fatal(err)
	}
	fields := map[string]map[string]string{}
	for _, section := range doc.Sections {
		if fields[section.Name] != nil {
			t.Fatal("duplicate section", section.Name)
		}
		fields[section.Name] = map[string]string{}
		for _, e := range section.Entries {
			if e.Overwrite != "true" {
				t.Fatal("import cannot replace a prior selected credential")
			}
			fields[section.Name][e.Name] = e.Value
		}
	}
	return fields
}

func TestPairContainsExactlySelectedAccountsWithContiguousAuth(t *testing.T) {
	s, c := pairFixture(t)
	code, err := s.CreatePair(c, "phone", "other", "https://router.lan")
	if err != nil {
		t.Fatal(err)
	}
	raw, err := s.Read(c, token(t, code))
	if err != nil {
		t.Fatal(err)
	}
	f := xmlFields(t, raw)
	for i, name := range []string{"phone", "other"} {
		index := string(rune('0' + i))
		if f["proxy_"+index]["reg_identity"] != "sip:"+name+"@192.168.9.1:5060" ||
			f["auth_info_"+index]["username"] != name || f["proxy_"+index]["reg_sendregister"] != "1" ||
			f["auth_info_"+index]["passwd"] != c.Accounts[i].Password ||
			f["proxy_"+index]["reg_route"] != "sip:192.168.9.1:5060;transport=udp;lr" {
			t.Fatal("missing selected identity, credential or outbound route", index)
		}
	}
	if f["proxy_2"] != nil || f["auth_info_2"] != nil || strings.Contains(string(raw), c.Accounts[2].Password) || strings.Contains(string(raw), c.Accounts[2].Username) {
		t.Fatal("unselected account disclosed")
	}
	stored, _ := os.ReadFile(s.path("phone"))
	for _, a := range c.Accounts {
		if strings.Contains(string(stored), a.Password) {
			t.Fatal("persisted credential")
		}
	}
	if f["sip"]["default_proxy"] != "0" {
		t.Fatal("selected primary is not default")
	}
	// Applying this exact selected set repeatedly retains exactly two indexed
	// identities, even when liblinphone clears all auth_info before each import.
	for i := 0; i < 3; i++ {
		raw, err = s.Read(c, token(t, code))
		if err != nil {
			t.Fatal(err)
		}
		again := xmlFields(t, raw)
		if again["proxy_2"] != nil || again["auth_info_1"]["passwd"] != c.Accounts[1].Password {
			t.Fatal("reimport is not a complete two-account snapshot")
		}
	}
}

func TestPairScopeCannotExpandAndEitherParticipantRevokes(t *testing.T) {
	for _, companion := range []string{"phone", "missing", "same", "disabled"} {
		s, c := pairFixture(t)
		c.Accounts = append(c.Accounts, config.Account{Username: "same", Password: "same-private-password", Enabled: true, SIM: 1}, config.Account{Username: "disabled", Password: "disabled-private-password", SIM: 0})
		if _, err := s.CreatePair(c, "phone", companion, "https://router.lan"); err == nil {
			t.Fatal("accepted invalid companion", companion)
		}
	}
	for _, who := range []string{"phone", "other"} {
		s, c := pairFixture(t)
		code, err := s.CreatePair(c, "phone", "other", "https://router.lan")
		if err != nil {
			t.Fatal(err)
		}
		if err := s.Revoke(who); err != nil {
			t.Fatal(err)
		}
		if _, err := s.Read(c, token(t, code)); err == nil {
			t.Fatal("paired token survived participant revocation", who)
		}
	}
}

func TestPairCompanionChangesInvalidateButUnselectedDoNot(t *testing.T) {
	for _, change := range []string{"password", "disabled", "slot", "deleted"} {
		s, c := pairFixture(t)
		code, err := s.CreatePair(c, "phone", "other", "https://router.lan")
		if err != nil {
			t.Fatal(err)
		}
		switch change {
		case "password":
			c.Accounts[1].Password = "changed-private-password"
		case "disabled":
			c.Accounts[1].Enabled = false
		case "slot":
			c.Accounts[1].SIM = 1
		case "deleted":
			c.Accounts = append(c.Accounts[:1], c.Accounts[2:]...)
		}
		if _, err := s.Read(c, token(t, code)); err == nil {
			t.Fatal("paired token survived companion change", change)
		}
	}
	s, c := pairFixture(t)
	code, err := s.CreatePair(c, "other", "phone", "https://router.lan")
	if err != nil {
		t.Fatal(err)
	}
	c.Accounts[2].Password = "unselected-new-password"
	raw, err := s.Read(c, token(t, code))
	if err != nil {
		t.Fatal(err)
	}
	if xmlFields(t, raw)["auth_info_0"]["username"] != "other" {
		t.Fatal("reverse primary lost")
	}
	single, err := s.Create(c, "other", "https://router.lan")
	if err != nil {
		t.Fatal(err)
	}
	if _, err := s.Read(c, token(t, code)); err == nil {
		t.Fatal("old paired token survived regeneration")
	}
	raw, err = s.Read(c, token(t, single))
	if err != nil {
		t.Fatal(err)
	}
	if xmlFields(t, raw)["auth_info_1"] != nil {
		t.Fatal("single code silently included another account")
	}
}
