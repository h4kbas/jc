package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestJMMLitmus runs the JMM litmus corpus program on HotSpot and repeatedly on
// the native binary to catch ordering or visibility regressions.
func TestJMMLitmus(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	root := repoRoot(t)
	src := filepath.Join(root, "testdata/corpus/JmmLitmus.java")
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "JmmLitmus")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	for _, line := range strings.Split(strings.TrimSpace(want.out), "\n") {
		if !strings.HasSuffix(line, "=ok") {
			t.Fatalf("HotSpot litmus outcome unexpected: %q", line)
		}
	}
	bin := filepath.Join(tmp, "jmmlitmus")
	run(t, "", jc, "build", "-o", bin, src)
	for i := 0; i < 3; i++ {
		got := run(t, "", bin)
		if got.code != 0 {
			t.Fatalf("run %d: exit %d: %s", i, got.code, got.err)
		}
		if got.out != want.out {
			t.Fatalf("run %d: stdout\n--- java ---\n%s--- jc ---\n%s--- stderr ---\n%s",
				i, want.out, got.out, got.err)
		}
	}
}
