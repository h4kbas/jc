package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestJDBCSQLH2Jar runs the real external H2 jar in embedded memory mode:
// Class.forName registers the pure-Java driver, then create/insert/select runs
// through DriverManager. Output is compared with HotSpot.
func TestJDBCSQLH2Jar(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	root := repoRoot(t)
	findJar := func(name string) string {
		for _, dir := range []string{"testdata/jars", "testdata/jars/report"} {
			p := filepath.Join(root, dir, name)
			if _, err := os.Stat(p); err == nil {
				return p
			}
		}
		return ""
	}
	h2Jar := findJar("h2-2.2.224.jar")
	if h2Jar == "" {
		t.Skip("missing h2-2.2.224.jar; run scripts/fetch-test-jars.sh")
	}
	var opts []string
	for _, name := range []string{"xml-apis-1.4.01.jar", "jts-core-1.19.0.jar", "org.osgi.core-6.0.0.jar"} {
		if p := findJar(name); p != "" {
			opts = append(opts, p)
		}
	}
	fullCP := append([]string{h2Jar}, opts...)
	cp := strings.Join(fullCP, string(os.PathListSeparator))
	tmp := t.TempDir()
	src := filepath.Join(root, "examples/h2/H2SqlApp.java")
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-cp", h2Jar, "-d", classes, src)

	want := run(t, tmp, "java", "-cp", classes+string(os.PathListSeparator)+h2Jar, "H2SqlApp")
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "h2-bin")
	if r := run(t, root, jc, "build", "-release", "8", "-cp", cp, "-o", bin, src); r.code != 0 {
		t.Fatalf("jc build: %s\n%s", r.err, r.out)
	}
	got := run(t, tmp, bin)
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s\n--- jc ---\n%s\n--- jc stderr ---\n%s",
			want.out, got.out, got.err)
	}
	if got.code != want.code {
		t.Fatalf("exit code %d, want %d (stderr: %s)", got.code, want.code, got.err)
	}
	if !strings.Contains(got.out, "true:jc") {
		t.Fatalf("H2 JDBC query did not run:\n%s", got.out)
	}
}
