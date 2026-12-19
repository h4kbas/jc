package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestMobileTargetsAndRestrictions verifies the advertised Android/iOS target
// metadata, sysroot requirement and iOS compile-time API restrictions without
// needing a mobile SDK.
func TestMobileTargetsAndRestrictions(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()

	targets := run(t, "", jc, "targets")
	if targets.code != 0 {
		t.Fatalf("jc targets failed: %s", targets.err)
	}
	for _, want := range []string{
		"aarch64-linux-android", "x86_64-linux-android",
		"arm64-apple-ios15.0.0", "sysroot:JC_IOS_SYSROOT",
		"restrictions:no-process-spawn,no-dynamic-loading",
	} {
		if !strings.Contains(targets.out, want) {
			t.Fatalf("jc targets output missing %q:\n%s", want, targets.out)
		}
	}

	src := filepath.Join(tmp, "UsesProcess.java")
	code := `public class UsesProcess {
    public static void main(String[] args) throws Exception {
        Process p = new ProcessBuilder("true").start();
        System.out.println(p.waitFor());
    }
}`
	if err := os.WriteFile(src, []byte(code), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)

	chk := run(t, "", jc, "check", "-target", "arm64-apple-ios15.0.0", "-cp", classes, src)
	if chk.code == 0 {
		t.Fatalf("iOS check unexpectedly succeeded:\n%s", chk.out)
	}
	if !strings.Contains(chk.out, "restriction") || !strings.Contains(chk.out, "process creation is not available on iOS") {
		t.Fatalf("iOS check missing restriction report:\n%s\n%s", chk.out, chk.err)
	}

	bin := filepath.Join(tmp, "process-ios")
	built := run(t, "", jc, "build", "-target", "arm64-apple-ios15.0.0", "-cp", classes, "-o", bin, src)
	if built.code == 0 {
		t.Fatal("iOS build with ProcessBuilder unexpectedly succeeded")
	}
	if !strings.Contains(built.err, "restriction") || !strings.Contains(built.err, "iOS") {
		t.Fatalf("iOS build error missing restriction: %s", built.err)
	}
}
