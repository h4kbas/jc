package e2e

import (
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"testing"
)

// TestConformanceTierScripts is a fast contract test for the T5 runner and
// license-gated JCK adapter. It substitutes a fake go executable so it does
// not compile or run the Java suite, but it still checks command wiring,
// environment propagation, manifest generation and failure exit codes.
func TestConformanceTierScripts(t *testing.T) {
	root := repoRoot(t)
	runConformance := filepath.Join(root, "scripts", "run-conformance.sh")
	runJCK := filepath.Join(root, "scripts", "run-jck.sh")

	fakeBin := t.TempDir()
	goLog := filepath.Join(fakeBin, "go.log")
	fakeGo := filepath.Join(fakeBin, "go")
	script := `#!/bin/sh
if [ -n "${FAKE_GO_LOG:-}" ]; then
  {
    printf 'args=%s\n' "$*"
    printf 'JC_PUBLIC_CONFORMANCE=%s\n' "${JC_PUBLIC_CONFORMANCE:-}"
    printf 'JC_CONFORMANCE_MANIFEST=%s\n' "${JC_CONFORMANCE_MANIFEST:-}"
    printf '%s\n' '---'
  } >> "$FAKE_GO_LOG"
fi
if [ "${FAKE_GO_FAIL:-0}" = "1" ] && [ "$1" = "test" ]; then
  echo "simulated go test failure" >&2
  exit 1
fi
if [ "$1" = "version" ]; then
  echo "go version go1.22 fake"
fi
exit 0
`
	if err := os.WriteFile(fakeGo, []byte(script), 0o755); err != nil {
		t.Fatal(err)
	}
	fakeJava := filepath.Join(fakeBin, "java")
	javaScript := `#!/bin/sh
if [ "$1" = "-version" ]; then
  printf '%s\n' "${FAKE_JAVA_VERSION:-openjdk version \"21.0.13.1\" 2026-11-17 LTS}" >&2
  exit 0
fi
if [ "$1" = "-XshowSettings:properties" ]; then
  printf '    java.specification.version = 21\n' >&2
  exit 0
fi
exit 0
`
	if err := os.WriteFile(fakeJava, []byte(javaScript), 0o755); err != nil {
		t.Fatal(err)
	}
	baseEnv := map[string]string{
		"PATH":        fakeBin + ":" + os.Getenv("PATH"),
		"FAKE_GO_LOG": goLog,
	}

	t.Run("runner_selects_all_conformance_suites", func(t *testing.T) {
		out := filepath.Join(t.TempDir(), "out")
		res := runScript(t, root, baseEnv, []string{
			"JCK_LICENSE_ACCEPTED", "JCK_MANIFEST", "JCK_TESTS", "JCK_HOME",
		}, "sh", runConformance, "--public-only", "--out", out)
		if res.code != 0 {
			t.Fatalf("run-conformance exit %d\nstdout:\n%s\nstderr:\n%s", res.code, res.out, res.err)
		}
		logData, err := os.ReadFile(goLog)
		if err != nil {
			t.Fatal(err)
		}
		log := string(logData)
		for _, testName := range []string{
			"TestPublicConformance",
			"TestBytecodeConformance",
			"TestBytecodeConformanceRejects",
			"TestConformanceTierScripts",
			"TestDifferentialFuzz",
		} {
			if !strings.Contains(log, testName) {
				t.Fatalf("runner did not select %s:\n%s", testName, log)
			}
		}
		report, err := os.ReadFile(filepath.Join(out, "report.md"))
		if err != nil {
			t.Fatal(err)
		}
		if !strings.Contains(string(report), "- overall: PASS") ||
			!strings.Contains(string(report), "- status: PASS") {
			t.Fatalf("unexpected report:\n%s", report)
		}
	})

	t.Run("runner_rejects_unsupported_jdk", func(t *testing.T) {
		if err := os.Remove(goLog); err != nil && !os.IsNotExist(err) {
			t.Fatal(err)
		}
		out := filepath.Join(t.TempDir(), "out")
		env := cloneEnv(baseEnv)
		env["FAKE_JAVA_VERSION"] = `openjdk version "27.0.1" 2026-10-20`
		res := runScript(t, root, env, []string{
			"JCK_LICENSE_ACCEPTED", "JCK_MANIFEST", "JCK_TESTS", "JCK_HOME",
		}, "sh", runConformance, "--public-only", "--out", out)
		if res.code == 0 {
			t.Fatalf("runner accepted JDK 27\nstdout:\n%s\nstderr:\n%s", res.out, res.err)
		}
		if !strings.Contains(res.err, "JDK 21") || !strings.Contains(res.err, "major 27") {
			t.Fatalf("missing actionable JDK 21 message\nstdout:\n%s\nstderr:\n%s", res.out, res.err)
		}
		if _, err := os.Stat(goLog); !os.IsNotExist(err) {
			t.Fatalf("runner invoked go test despite unsupported JDK (stat err=%v)", err)
		}
	})

	t.Run("jck_license_gate", func(t *testing.T) {
		out := filepath.Join(t.TempDir(), "out")
		res := runScript(t, root, baseEnv, []string{"JCK_LICENSE_ACCEPTED", "JCK_MANIFEST", "JCK_TESTS", "JCK_HOME"},
			"sh", runJCK, "--out", out)
		if res.code != 2 || !strings.Contains(res.out+res.err, "JCK_LICENSE_ACCEPTED=1") {
			t.Fatalf("missing license: exit=%d out=%q err=%q", res.code, res.out, res.err)
		}
	})

	t.Run("jck_requires_tests_or_manifest", func(t *testing.T) {
		env := cloneEnv(baseEnv)
		env["JCK_LICENSE_ACCEPTED"] = "1"
		out := filepath.Join(t.TempDir(), "out")
		res := runScript(t, root, env, []string{"JCK_MANIFEST", "JCK_TESTS", "JCK_HOME"},
			"sh", runJCK, "--out", out)
		if res.code != 2 || !strings.Contains(res.out+res.err, "set JCK_MANIFEST, JCK_TESTS or a JCK_HOME") {
			t.Fatalf("missing tests: exit=%d out=%q err=%q", res.code, res.out, res.err)
		}
	})

	t.Run("jck_tests_manifest_supports_duplicate_basenames", func(t *testing.T) {
		if err := os.Remove(goLog); err != nil && !os.IsNotExist(err) {
			t.Fatal(err)
		}
		tests := t.TempDir()
		for _, pkg := range []string{"alpha", "beta"} {
			dir := filepath.Join(tests, pkg)
			if err := os.MkdirAll(dir, 0o755); err != nil {
				t.Fatal(err)
			}
			src := "package " + pkg + ";\npublic class Sample { public static void main(String[] a) {} }\n"
			if err := os.WriteFile(filepath.Join(dir, "Sample.java"), []byte(src), 0o644); err != nil {
				t.Fatal(err)
			}
		}
		out := filepath.Join(t.TempDir(), "out")
		env := cloneEnv(baseEnv)
		env["JCK_LICENSE_ACCEPTED"] = "1"
		env["JCK_TESTS"] = tests
		res := runScript(t, root, env, []string{"JCK_MANIFEST", "JCK_HOME", "JCK_CONFORMANCE_OUT"},
			"sh", runJCK, "--out", out)
		if res.code != 0 {
			t.Fatalf("JCK_TESTS run exit %d\nstdout:\n%s\nstderr:\n%s", res.code, res.out, res.err)
		}
		manifestPath := filepath.Join(out, "jck-tests.tsv")
		data, err := os.ReadFile(manifestPath)
		if err != nil {
			t.Fatal(err)
		}
		lines := strings.Split(strings.TrimSpace(string(data)), "\n")
		if len(lines) != 2 {
			t.Fatalf("manifest lines = %d, want 2:\n%s", len(lines), data)
		}
		for i, want := range []struct{ path, main string }{
			{filepath.Join(tests, "alpha", "Sample.java"), "alpha.Sample"},
			{filepath.Join(tests, "beta", "Sample.java"), "beta.Sample"},
		} {
			fields := strings.Split(lines[i], "\t")
			if len(fields) != 3 || fields[0] != "jck" || fields[1] != want.path || fields[2] != want.main {
				t.Fatalf("manifest line %d = %q, want jck\\t%s\\t%s", i+1, lines[i], want.path, want.main)
			}
		}
		logData, err := os.ReadFile(goLog)
		if err != nil {
			t.Fatal(err)
		}
		log := string(logData)
		if !strings.Contains(log, "JC_PUBLIC_CONFORMANCE=1") ||
			!strings.Contains(log, "JC_CONFORMANCE_MANIFEST="+manifestPath) ||
			!strings.Contains(log, "-run ^TestPublicConformance$") {
			t.Fatalf("unexpected go invocation:\n%s", log)
		}
		meta, err := os.ReadFile(filepath.Join(out, "jck-meta.txt"))
		if err != nil {
			t.Fatal(err)
		}
		if !strings.Contains(string(meta), "manifest: "+manifestPath) {
			t.Fatalf("unexpected meta:\n%s", meta)
		}
	})

	t.Run("jck_home_manifest_discovery", func(t *testing.T) {
		home := t.TempDir()
		manifest := filepath.Join(home, "jc-conformance.tsv")
		if err := os.WriteFile(manifest, []byte("jck\t/tmp/Test.java\tTest\n"), 0o644); err != nil {
			t.Fatal(err)
		}
		out := filepath.Join(t.TempDir(), "out")
		env := cloneEnv(baseEnv)
		env["JCK_LICENSE_ACCEPTED"] = "1"
		env["JCK_HOME"] = home
		res := runScript(t, root, env, []string{"JCK_MANIFEST", "JCK_TESTS", "JCK_CONFORMANCE_OUT"},
			"sh", runJCK, "--out", out)
		if res.code != 0 {
			t.Fatalf("JCK_HOME run exit %d\nstdout:\n%s\nstderr:\n%s", res.code, res.out, res.err)
		}
		meta, err := os.ReadFile(filepath.Join(out, "jck-meta.txt"))
		if err != nil {
			t.Fatal(err)
		}
		if !strings.Contains(string(meta), "JCK_HOME: "+home) ||
			!strings.Contains(string(meta), "manifest: "+manifest) {
			t.Fatalf("unexpected meta:\n%s", meta)
		}
	})

	t.Run("jck_failure_propagates", func(t *testing.T) {
		home := t.TempDir()
		manifest := filepath.Join(home, "jc-conformance.tsv")
		if err := os.WriteFile(manifest, []byte("jck\t/tmp/Test.java\tTest\n"), 0o644); err != nil {
			t.Fatal(err)
		}
		env := cloneEnv(baseEnv)
		env["JCK_LICENSE_ACCEPTED"] = "1"
		env["JCK_MANIFEST"] = manifest
		env["FAKE_GO_FAIL"] = "1"
		out := filepath.Join(t.TempDir(), "out")
		res := runScript(t, root, env, []string{"JCK_TESTS", "JCK_HOME", "JCK_CONFORMANCE_OUT"},
			"sh", runJCK, "--out", out)
		if res.code == 0 {
			t.Fatalf("failing JCK test run returned 0\nstdout:\n%s\nstderr:\n%s", res.out, res.err)
		}
	})
}

func cloneEnv(src map[string]string) map[string]string {
	dst := make(map[string]string, len(src))
	for k, v := range src {
		dst[k] = v
	}
	return dst
}

func runScript(t *testing.T, dir string, extra map[string]string, unset []string, name string, args ...string) result {
	t.Helper()
	env := os.Environ()
	unsetSet := make(map[string]bool, len(unset))
	for _, k := range unset {
		unsetSet[k] = true
	}
	override := make(map[string]string, len(extra))
	for k, v := range extra {
		override[k] = v
	}
	filtered := env[:0]
	for _, kv := range env {
		k := kv
		if i := strings.IndexByte(kv, '='); i >= 0 {
			k = kv[:i]
		}
		if unsetSet[k] {
			continue
		}
		if _, ok := override[k]; ok {
			continue
		}
		filtered = append(filtered, kv)
	}
	for k, v := range override {
		filtered = append(filtered, k+"="+v)
	}
	cmd := exec.Command(name, args...)
	cmd.Dir = dir
	cmd.Env = filtered
	var out, errb strings.Builder
	cmd.Stdout = &out
	cmd.Stderr = &errb
	err := cmd.Run()
	code := 0
	if ee, ok := err.(*exec.ExitError); ok {
		code = ee.ExitCode()
	} else if err != nil {
		t.Fatalf("%s: %v", name, err)
	}
	return result{out: out.String(), err: errb.String(), code: code}
}
