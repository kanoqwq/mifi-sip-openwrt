package phonebook

import (
	"path/filepath"
	"testing"
)

func TestNameUsesCanonicalExactNumberAndCurrentStore(t *testing.T) {
	s, err := Open(filepath.Join(t.TempDir(), "phonebook.json"))
	if err != nil {
		t.Fatal(err)
	}
	c, err := s.Save(Contact{Name: "Friendly caller", Number: "+12345"})
	if err != nil {
		t.Fatal(err)
	}
	for _, number := range []string{"+12345", "tel:+12345", "sip:+12345@host.invalid;user=phone", " +1 (234) 5 "} {
		if got := s.Name(number); got != c.Name {
			t.Fatalf("%q: %q", number, got)
		}
	}
	for _, number := range []string{"12345", "+123", "sip:other@host12345.invalid", "", "+123456"} {
		if got := s.Name(number); got != "" {
			t.Fatalf("partial/domain match %q: %q", number, got)
		}
	}
	c.Name = "Renamed caller"
	if _, err = s.Save(c); err != nil {
		t.Fatal(err)
	}
	if s.Name(c.Number) != c.Name {
		t.Fatal("stale name after edit")
	}
	if err = s.Delete("contacts", c.ID); err != nil {
		t.Fatal(err)
	}
	if s.Name(c.Number) != "" {
		t.Fatal("deleted contact still matched")
	}
}
