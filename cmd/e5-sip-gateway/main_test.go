package main

import (
	"encoding/json"
	"testing"
)

func TestRPCDExecUsesJSONValuesForArgumentTypes(t *testing.T) {
	raw, err := json.Marshal(rpcMethods())
	if err != nil {
		t.Fatal(err)
	}
	var schema map[string]map[string]any
	if err = json.Unmarshal(raw, &schema); err != nil {
		t.Fatal(err)
	}
	for _, method := range []string{"save", "account"} {
		if _, ok := schema[method]["enabled"].(bool); !ok {
			t.Fatal("rpcd would reject real boolean", method)
		}
	}
	if _, ok := schema["account"]["sim"].(float64); !ok {
		t.Fatal("rpcd would reject integer SIM")
	}
	if schema["account"]["password"] != "" {
		t.Fatal("schema contains credentials")
	}
}
