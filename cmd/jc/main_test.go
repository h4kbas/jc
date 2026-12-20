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

func TestTargetMetadataAndAliases(t *testing.T) {
	cases := []struct {
		triple   string
		zig      string
		platform string
	}{
		{"aarch64-linux-android", "aarch64-linux-android", "android"},
		{"aarch64-unknown-linux-android", "aarch64-linux-android", "android"},
		{"aarch64-linux-android28", "aarch64-linux-android", "android"},
		{"x86_64-linux-android", "x86_64-linux-android", "android"},
		{"arm64-apple-ios15.0.0", "aarch64-ios", "ios"},
		{"aarch64-apple-ios14.0", "aarch64-ios", "ios"},
		{"arm64-apple-ios15.0.0-simulator", "aarch64-ios-simulator", "ios"},
		{"x86_64-apple-ios15.0.0-simulator", "x86_64-ios-simulator", "ios"},
	}
	for _, tc := range cases {
		got, ok := lookupTarget(tc.triple)
		if !ok {
			t.Fatalf("lookupTarget(%q) failed", tc.triple)
		}
		if got.Zig != tc.zig || got.Platform != tc.platform {
			t.Fatalf("lookupTarget(%q) = {%s %s}, want {%s %s}",
				tc.triple, got.Zig, got.Platform, tc.zig, tc.platform)
		}
		if !got.RequiresSysroot || got.SysrootEnv == "" {
			t.Fatalf("mobile target %q missing sysroot metadata", tc.triple)
		}
	}
	var sawAndroid, sawIOS bool
	for _, target := range targetList {
		if target.Platform == "android" {
			sawAndroid = true
		}
		if target.Platform == "ios" {
			sawIOS = true
			joined := strings.Join(target.Restrictions, ",")
			if !strings.Contains(joined, "no-process-spawn") || !strings.Contains(joined, "no-dynamic-loading") {
				t.Fatalf("iOS target restrictions = %v", target.Restrictions)
			}
		}
	}
	if !sawAndroid || !sawIOS {
		t.Fatalf("target list missing mobile targets: android=%v ios=%v", sawAndroid, sawIOS)
	}
}

func TestResolveSysroot(t *testing.T) {
	root := t.TempDir()
	android, _ := lookupTarget("aarch64-linux-android")
	linux, _ := lookupTarget("x86_64-unknown-linux-gnu")

	for _, key := range []string{
		"JC_SYSROOT", "JC_ANDROID_SYSROOT", "JC_IOS_SYSROOT",
		"ANDROID_NDK", "ANDROID_NDK_ROOT", "ANDROID_NDK_HOME",
		"IOS_SDKROOT", "SDKROOT", envTripleKey(android.Triple),
	} {
		t.Setenv(key, "")
	}

	if _, err := resolveSysroot(&options{}, android); err == nil {
		t.Fatal("expected missing Android sysroot to fail")
	}
	if got, err := resolveSysroot(&options{}, linux); err != nil || got != "" {
		t.Fatalf("linux optional sysroot = %q, %v", got, err)
	}

	t.Setenv("JC_ANDROID_SYSROOT", root)
	got, err := resolveSysroot(&options{}, android)
	if err != nil || got != root {
		t.Fatalf("JC_ANDROID_SYSROOT = %q, %v; want %q", got, err, root)
	}

	other := t.TempDir()
	got, err = resolveSysroot(&options{sysroot: other}, android)
	if err != nil || got != other {
		t.Fatalf("-sysroot override = %q, %v; want %q", got, err, other)
	}

	notDir := filepath.Join(root, "file")
	if err := os.WriteFile(notDir, []byte("x"), 0o644); err != nil {
		t.Fatal(err)
	}
	if _, err := resolveSysroot(&options{sysroot: notDir}, android); err == nil {
		t.Fatal("expected non-directory sysroot to fail")
	}
}

func TestStaticAppleRestriction(t *testing.T) {
	ios, _ := lookupTarget("arm64-apple-ios15.0.0")
	darwin, _ := lookupTarget("arm64-apple-macosx11.0.0")
	for _, target := range []target{ios, darwin} {
		if err := prepareTargetOptions(&options{static: true, sysroot: t.TempDir()}, target); err == nil {
			t.Fatalf("static build should be rejected for %s", target.Triple)
		}
	}
}

func TestParseJavacArgs(t *testing.T) {
	o, rest, err := parseFlags([]string{
		"-release", "17",
		"-parameters",
		"-javac-arg", "-nowarn",
		"-javac-arg=-Xlint:none",
		"Main.java",
	})
	if err != nil {
		t.Fatal(err)
	}
	if !o.parameters || o.release != "17" {
		t.Fatalf("parameters=%v release=%q", o.parameters, o.release)
	}
	if got := strings.Join(o.javacArgs, " "); got != "-nowarn -Xlint:none" {
		t.Fatalf("javacArgs = %q", got)
	}
	if len(rest) != 1 || rest[0] != "Main.java" {
		t.Fatalf("rest = %v", rest)
	}
}

func TestParseVMRuntimeOptions(t *testing.T) {
	o, rest, err := parseFlags([]string{
		"-Xmx64m",
		"-Xms8m",
		"-XX:+HeapDumpOnOutOfMemoryError",
		"-XX:HeapDumpPath=/tmp/oom.hprof",
		"-Xlog:gc:file=/tmp/gc.log",
		"-o", "app",
		"Main.java",
	})
	if err != nil {
		t.Fatal(err)
	}
	want := []string{
		"-Xmx64m",
		"-Xms8m",
		"-XX:+HeapDumpOnOutOfMemoryError",
		"-XX:HeapDumpPath=/tmp/oom.hprof",
		"-Xlog:gc:file=/tmp/gc.log",
	}
	if got := strings.Join(o.vmOpts, " "); got != strings.Join(want, " ") {
		t.Fatalf("vmOpts = %q, want %q", got, strings.Join(want, " "))
	}
	if o.out != "app" {
		t.Fatalf("out = %q, want app", o.out)
	}
	if len(rest) != 1 || rest[0] != "Main.java" {
		t.Fatalf("rest = %v", rest)
	}
}
