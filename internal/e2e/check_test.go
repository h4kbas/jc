package e2e

import (
	"encoding/json"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestCheckSupported verifies jc check accepts a fully supported input and
// reports the dependency summary without invoking llc or the linker.
func TestCheckSupported(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	root := repoRoot(t)
	got := run(t, "", jc, "check", "--release", "8", filepath.Join(root, "examples/hello/Hello.java"))
	if got.code != 0 {
		t.Fatalf("check failed: code=%d stderr=%s stdout=%s", got.code, got.err, got.out)
	}
	if !strings.Contains(got.out, "status: fully supported") {
		t.Fatalf("stdout missing supported status:\n%s", got.out)
	}
	if !strings.Contains(got.out, "dependencies: 1 application") {
		t.Fatalf("stdout missing dependency summary:\n%s", got.out)
	}
}

// TestCheckUnsupported verifies jc check reports missing JDK dependencies in
// both human-readable and JSON form and exits nonzero.
func TestCheckUnsupported(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "Unsupported.java")
	code := `public class Unsupported {
    public static void main(String[] args) {
        javax.swing.JFrame frame = new javax.swing.JFrame("x");
        System.out.println(java.util.List.of("a", "b"));
    }
}`
	if err := os.WriteFile(src, []byte(code), 0o644); err != nil {
		t.Fatal(err)
	}
	got := run(t, "", jc, "check", "--release", "21", src)
	if got.code == 0 {
		t.Fatalf("check unexpectedly succeeded:\n%s", got.out)
	}
	if !strings.Contains(got.out, "status: not supported") {
		t.Fatalf("stdout missing unsupported status:\n%s", got.out)
	}
	if !strings.Contains(got.out, "javax/swing/JFrame") ||
		!strings.Contains(got.out, "java/util/List.of") {
		t.Fatalf("stdout missing unsupported dependencies:\n%s", got.out)
	}

	js := run(t, "", jc, "check", "--release", "21", "-json", src)
	if js.code == 0 {
		t.Fatalf("json check unexpectedly succeeded:\n%s", js.out)
	}
	var report struct {
		MainClass   string `json:"mainClass"`
		Supported   bool   `json:"supported"`
		Buildable   bool   `json:"buildable"`
		Unsupported []struct {
			Kind string `json:"kind"`
			Name string `json:"name"`
		} `json:"unsupportedDependencies"`
	}
	if err := json.Unmarshal([]byte(js.out), &report); err != nil {
		t.Fatalf("invalid JSON: %v\n%s", err, js.out)
	}
	if report.MainClass != "Unsupported" || report.Supported || report.Buildable {
		t.Fatalf("unexpected report: %+v", report)
	}
	foundList, foundFrame := false, false
	for _, d := range report.Unsupported {
		if strings.Contains(d.Name, "java/util/List.of") {
			foundList = true
		}
		if strings.Contains(d.Name, "javax/swing/JFrame") {
			foundFrame = true
		}
	}
	if !foundList || !foundFrame {
		t.Fatalf("missing unsupported dependencies in report: %+v", report.Unsupported)
	}
}
