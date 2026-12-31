package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestBuildMissingInterfaceDiagnostics verifies a class whose interface cannot
// be resolved is reported cleanly instead of reaching buildVtables with a nil
// ClassInfo and panicking.
func TestBuildMissingInterfaceDiagnostics(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)

	t.Run("direct interface", func(t *testing.T) {
		tmp := t.TempDir()
		src := filepath.Join(tmp, "DirectImpl.java")
		if err := os.WriteFile(src, []byte(`interface DirectIface { void ping(); }
public class DirectImpl implements DirectIface {
    public void ping() {}
    public static void main(String[] args) { System.out.println("ok"); }
}
`), 0o644); err != nil {
			t.Fatal(err)
		}
		classes := filepath.Join(tmp, "classes")
		if err := os.MkdirAll(classes, 0o755); err != nil {
			t.Fatal(err)
		}
		javac(t, "--release", "8", "-d", classes, src)
		if err := os.Remove(filepath.Join(classes, "DirectIface.class")); err != nil {
			t.Fatal(err)
		}
		build := run(t, "", jc, "build", "-release", "8", "-cp", classes, "-o", filepath.Join(tmp, "direct"), filepath.Join(classes, "DirectImpl.class"))
		combined := build.out + build.err
		if strings.Contains(combined, "panic") || strings.Contains(combined, "allIfaceMethods") {
			t.Fatalf("jc build panicked on missing interface:\n%s", combined)
		}
		if build.code == 0 {
			t.Fatalf("jc build unexpectedly succeeded with missing interface:\n%s", combined)
		}
		if !strings.Contains(combined, "DirectIface") {
			t.Fatalf("diagnostic does not name missing interface DirectIface:\n%s", combined)
		}
	})

	t.Run("optional interface on non-reached class", func(t *testing.T) {
		tmp := t.TempDir()
		files := map[string]string{
			"OptionalIface.java": `interface OptionalIface {}`,
			"OptionalImpl.java":  `public class OptionalImpl implements OptionalIface {}`,
			"OptionalMain.java": `public class OptionalMain {
    static void unused(OptionalImpl ignored) {}
    public static void main(String[] args) { System.out.println("ok"); }
}`,
		}
		var sources []string
		for name, code := range files {
			p := filepath.Join(tmp, name)
			if err := os.WriteFile(p, []byte(code), 0o644); err != nil {
				t.Fatal(err)
			}
			sources = append(sources, p)
		}
		classes := filepath.Join(tmp, "classes")
		if err := os.MkdirAll(classes, 0o755); err != nil {
			t.Fatal(err)
		}
		javac(t, append([]string{"--release", "8", "-d", classes}, sources...)...)
		if err := os.Remove(filepath.Join(classes, "OptionalIface.class")); err != nil {
			t.Fatal(err)
		}
		build := run(t, "", jc, "build", "-release", "8", "-cp", classes, "-o", filepath.Join(tmp, "optional"), filepath.Join(classes, "OptionalMain.class"))
		combined := build.out + build.err
		if strings.Contains(combined, "panic") || strings.Contains(combined, "allIfaceMethods") {
			t.Fatalf("jc build panicked on non-reached missing interface:\n%s", combined)
		}
		if build.code != 0 && !strings.Contains(combined, "OptionalIface") {
			t.Fatalf("diagnostic does not name missing optional interface OptionalIface:\n%s", combined)
		}
	})
}
