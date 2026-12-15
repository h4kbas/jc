package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestStaticRuntime builds libjc.a and links an application against it.
func TestStaticRuntime(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	root := repoRoot(t)

	out := run(t, root, jc, "runtime")
	if out.code != 0 {
		t.Fatalf("jc runtime failed: %s", out.err)
	}
	lib := strings.TrimSpace(out.out)
	if _, err := os.Stat(lib); err != nil {
		t.Fatalf("archive not created: %v", err)
	}
	// The archive must contain the runtime objects, not just the entry point.
	arOut := run(t, "", "ar", "t", lib)
	if arOut.code != 0 {
		t.Skip("ar not available to inspect the archive")
	}
	for _, want := range []string{"jc_runtime.o", "jc_regex.o", "jc_big.o", "jc_io.o", "jc_thread.o"} {
		if !strings.Contains(arOut.out, want) {
			t.Fatalf("archive %s missing %s; contents:\n%s", lib, want, arOut.out)
		}
	}

	tmp := t.TempDir()
	bin := filepath.Join(tmp, "hello")
	src := filepath.Join(root, "examples/hello/Hello.java")
	run(t, "", jc, "build", "-runtime-lib", lib, "-o", bin, src)
	got := run(t, "", bin)
	if got.out != "hello from jc\n" {
		t.Fatalf("stdout = %q", got.out)
	}
}
