package main

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestBakeProfileFilename(t *testing.T) {
	cases := []struct {
		triple string
		global string
		comdat bool
	}{
		{"x86_64-unknown-linux-gnu", `hidden constant [15 x i8] c"/tmp/a.profraw\00", comdat`, true},
		{"arm64-apple-macosx11.0.0", `weak hidden constant [15 x i8] c"/tmp/a.profraw\00"`, false},
	}
	for _, tc := range cases {
		path := filepath.Join(t.TempDir(), "inst.ll")
		if err := os.WriteFile(path, []byte("; module\n"), 0o644); err != nil {
			t.Fatal(err)
		}
		if err := bakeProfileFilename(path, "/tmp/a.profraw", tc.triple); err != nil {
			t.Fatal(err)
		}
		data, err := os.ReadFile(path)
		if err != nil {
			t.Fatal(err)
		}
		out := string(data)
		if !strings.Contains(out, tc.global) {
			t.Fatalf("%s: missing global %q in:\n%s", tc.triple, tc.global, out)
		}
		if strings.Contains(out, "comdat") != tc.comdat {
			t.Fatalf("%s: comdat=%v want %v in:\n%s", tc.triple, strings.Contains(out, "comdat"), tc.comdat, out)
		}
	}
}
