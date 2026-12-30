package e2e

import (
	"encoding/json"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestOptionalMobileMissingClassFallback verifies that a missing optional
// Android class is reported by jc check, while jc build emits a throwing stub
// for the method that needs it instead of aborting the whole build.
func TestOptionalMobileMissingClassFallback(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	srcDir := filepath.Join(tmp, "src")
	stubDir := filepath.Join(srcDir, "android", "security")
	if err := os.MkdirAll(stubDir, 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(stubDir, "NetworkSecurityPolicy.java"), []byte(`package android.security;
public class NetworkSecurityPolicy {
    public static NetworkSecurityPolicy getInstance() { return new NetworkSecurityPolicy(); }
    public boolean isCleartextTrafficPermitted(String host) { return true; }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	src := filepath.Join(srcDir, "MobileFallback.java")
	if err := os.WriteFile(src, []byte(`public class MobileFallback {
    static boolean enabled() { return false; }
    static void androidOnly() {
        android.security.NetworkSecurityPolicy p = android.security.NetworkSecurityPolicy.getInstance();
        if (p.isCleartextTrafficPermitted("example.com")) System.out.println("android");
    }
    public static void main(String[] args) {
        if (enabled()) androidOnly();
        System.out.println("ok");
    }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes,
		filepath.Join(stubDir, "NetworkSecurityPolicy.java"), src)
	// Drop the Android stub so the build sees it as an unresolved optional class.
	if err := os.RemoveAll(filepath.Join(classes, "android")); err != nil {
		t.Fatal(err)
	}
	classFile := filepath.Join(classes, "MobileFallback.class")
	check := run(t, "", jc, "check", "-json", "-release", "8", "-cp", classes,
		"-main", "MobileFallback", classFile)
	if check.code != 1 {
		t.Fatalf("check exit %d, want 1: stderr=%s stdout=%s", check.code, check.err, check.out)
	}
	if strings.Contains(check.err, "class not found") {
		t.Fatalf("check aborted on missing optional class: %s", check.err)
	}
	var report struct {
		Supported   bool `json:"supported"`
		Buildable   bool `json:"buildable"`
		Unsupported []struct {
			Kind string `json:"kind"`
			Name string `json:"name"`
		} `json:"unsupportedDependencies"`
	}
	if err := json.Unmarshal([]byte(check.out), &report); err != nil {
		t.Fatalf("invalid JSON: %v\n%s", err, check.out)
	}
	if report.Supported || report.Buildable {
		t.Fatalf("check unexpectedly reported supported: %s", check.out)
	}
	found := false
	for _, dep := range report.Unsupported {
		if dep.Kind == "class" && dep.Name == "android/security/NetworkSecurityPolicy" {
			found = true
		}
	}
	if !found {
		t.Fatalf("missing optional class not reported:\n%s", check.out)
	}
	bin := filepath.Join(tmp, "mobile-fallback")
	built := run(t, "", jc, "build", "-release", "8", "-cp", classes,
		"-main", "MobileFallback", "-o", bin, classFile)
	if built.code != 0 {
		t.Fatalf("jc build failed: code=%d stderr=%s stdout=%s", built.code, built.err, built.out)
	}
	got := run(t, "", bin)
	if got.code != 0 || got.out != "ok\n" {
		t.Fatalf("native run failed: code=%d stdout=%q stderr=%s", got.code, got.out, got.err)
	}
}
