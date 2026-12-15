package e2e

import (
	"encoding/json"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"testing"
)

// TestJSONApp compiles org.json (a real third-party parser/serializer) and
// checks both behaviour and the serialized JSON document. Key order is not
// compared: JVM HashMap order is unspecified and differs from the runtime's
// insertion order.
func TestJSONApp(t *testing.T) {
	need(t, "javac", "java")
	root := repoRoot(t)
	jar, err := filepath.Abs(filepath.Join(root, "testdata/jars/json-20231013.jar"))
	if err != nil {
		t.Fatal(err)
	}
	if _, err := os.Stat(jar); err != nil {
		t.Skip("org.json jar missing; run scripts/fetch-test-jars.sh")
	}
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	src := filepath.Join(root, "examples/json/JsonApp.java")
	javac(t, "--release", "8", "-d", classes, "-cp", jar, src)

	want := run(t, "", "java", "-cp", classes+string(os.PathListSeparator)+jar, "JsonApp")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "jsonapp")
	run(t, "", jc, "build", "-cp", jar, "-o", bin, src)
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("jc binary failed: %s", got.err)
	}

	wl := strings.Split(strings.TrimSpace(want.out), "\n")
	gl := strings.Split(strings.TrimSpace(got.out), "\n")
	if len(wl) != len(gl) {
		t.Fatalf("line count %d != %d\nwant:\n%s\ngot:\n%s", len(wl), len(gl), want.out, got.out)
	}
	for i := range wl {
		if i == 3 { // JSON document: compare semantically
			continue
		}
		if wl[i] != gl[i] {
			t.Fatalf("line %d: %q != %q", i, wl[i], gl[i])
		}
	}
	var wantDoc, gotDoc any
	if err := json.Unmarshal([]byte(wl[3]), &wantDoc); err != nil {
		t.Fatalf("java json: %v", err)
	}
	if err := json.Unmarshal([]byte(gl[3]), &gotDoc); err != nil {
		t.Fatalf("jc json: %v", err)
	}
	if !jsonEqual(wantDoc, gotDoc) {
		t.Fatalf("json mismatch\njava: %s\njc:   %s", wl[3], gl[3])
	}
	// roundtrip=3,true,3 must be identical
	if wl[4] != gl[4] {
		t.Fatalf("roundtrip line: %q != %q", wl[4], gl[4])
	}
}

func jsonEqual(a, b any) bool {
	switch av := a.(type) {
	case map[string]any:
		bv, ok := b.(map[string]any)
		if !ok || len(av) != len(bv) {
			return false
		}
		for k, v := range av {
			if !jsonEqual(v, bv[k]) {
				return false
			}
		}
		return true
	case []any:
		bv, ok := b.([]any)
		if !ok || len(av) != len(bv) {
			return false
		}
		for i := range av {
			if !jsonEqual(av[i], bv[i]) {
				return false
			}
		}
		return true
	case float64:
		bv, ok := b.(float64)
		return ok && av == bv
	case string:
		bv, ok := b.(string)
		return ok && av == bv
	case bool:
		bv, ok := b.(bool)
		return ok && av == bv
	default:
		return a == b
	}
}

var _ = strconv.Itoa
