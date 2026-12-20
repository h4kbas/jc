package e2e

import (
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"testing"
)

func lookPath(name string) (string, error) { return exec.LookPath(name) }

// TestBundle packages a jar with a trimmed JVM runtime and runs it. This is
// the supported path for applications outside jc's native subset.
func TestBundle(t *testing.T) {
	need(t, "javac", "java", "jar")
	if _, err := lookPath("jlink"); err != nil {
		t.Skip("jlink not in PATH")
	}
	jc := buildJC(t)
	root := repoRoot(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, filepath.Join(root, "examples/hello/Hello.java"))
	manifest := filepath.Join(tmp, "MANIFEST.MF")
	if err := os.WriteFile(manifest, []byte("Main-Class: Hello\n"), 0o644); err != nil {
		t.Fatal(err)
	}
	jarPath := filepath.Join(tmp, "hello.jar")
	run(t, classes, "jar", "cfm", jarPath, manifest, "Hello.class")

	out := filepath.Join(tmp, "bundle")
	if r := run(t, "", jc, "bundle", "-o", out, jarPath); r.code != 0 {
		if strings.Contains(r.err, "jlink") || strings.Contains(r.err, "jmods") {
			t.Skipf("jlink cannot link a runtime: %s", r.err)
		}
		t.Fatalf("bundle failed: %s", r.err)
	}
	java := filepath.Join(out, "runtime", "bin", "java")
	if _, err := os.Stat(java); err != nil {
		t.Fatalf("bundled runtime missing: %v", err)
	}
	got := run(t, "", filepath.Join(out, "run"))
	if got.code != 0 {
		t.Fatalf("bundled app failed: %s", got.err)
	}
	if got.out != "hello from jc\n" {
		t.Fatalf("stdout = %q", got.out)
	}
}
