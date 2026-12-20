package e2e

import (
	"math"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"testing"
)

// TestGeodesicJar compiles a real third-party jar (GeographicLib) and compares
// the geodetic results against the JVM with a floating point tolerance.
// Run scripts/fetch-test-jars.sh first; the test is skipped without the jar.
func TestGeodesicJar(t *testing.T) {
	need(t, "javac", "java")
	root := repoRoot(t)
	jar, err := filepath.Abs(filepath.Join(root, "testdata/jars/GeographicLib-Java-2.0.jar"))
	if err != nil {
		t.Fatal(err)
	}
	if _, err := os.Stat(jar); err != nil {
		t.Skip("GeographicLib jar missing; run scripts/fetch-test-jars.sh")
	}
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	src := filepath.Join(root, "examples/geodesic/GeoMain.java")
	javac(t, "--release", "8", "-d", classes, "-cp", jar, src)

	want := run(t, "", "java", "-cp", classes+string(os.PathListSeparator)+jar, "GeoMain")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "geo")
	run(t, "", jc, "build", "-cp", jar, "-o", bin, src)
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("jc binary failed: %s", got.err)
	}
	compareNumbers(t, want.out, got.out)
}

func splitLabel(tok string) (string, string) {
	if k := strings.IndexByte(tok, '='); k >= 0 {
		return tok[:k+1], tok[k+1:]
	}
	return "", tok
}

// TestJBox2D compiles the JBox2D physics engine (167 classes, Java 6
// bytecode) and runs a falling-bodies simulation. Output must match the JVM
// exactly: same formulas, same order of operations.
func TestJBox2D(t *testing.T) {
	need(t, "javac", "java")
	root := repoRoot(t)
	jar, err := filepath.Abs(filepath.Join(root, "testdata/jars/jbox2d-library-2.2.1.1.jar"))
	if err != nil {
		t.Fatal(err)
	}
	if _, err := os.Stat(jar); err != nil {
		t.Skip("jbox2d jar missing; run scripts/fetch-test-jars.sh")
	}
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	src := filepath.Join(root, "examples/physics/Physics.java")
	javac(t, "--release", "8", "-d", classes, "-cp", jar, src)

	want := run(t, "", "java", "-cp", classes+string(os.PathListSeparator)+jar, "Physics")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "physics")
	run(t, "", jc, "build", "-cp", jar, "-o", bin, src)
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("jc binary failed: %s", got.err)
	}
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s\n--- jc ---\n%s", want.out, got.out)
	}
}

// compareNumbers requires identical structure and numbers within tolerance.
func compareNumbers(t *testing.T, want, got string) {
	t.Helper()
	wl := strings.Split(strings.TrimSpace(want), "\n")
	gl := strings.Split(strings.TrimSpace(got), "\n")
	if len(wl) != len(gl) {
		t.Fatalf("line count %d != %d\nwant:\n%s\ngot:\n%s", len(wl), len(gl), want, got)
	}
	for i := range wl {
		wf, gf := strings.Fields(wl[i]), strings.Fields(gl[i])
		if len(wf) != len(gf) {
			t.Fatalf("line %d: %q vs %q", i, wl[i], gl[i])
		}
		for j := range wf {
			if wf[j] == gf[j] {
				continue
			}
			wlabel, wnum := splitLabel(wf[j])
			glabel, gnum := splitLabel(gf[j])
			if wlabel != glabel {
				t.Fatalf("line %d token %q != %q", i, wf[j], gf[j])
			}
			wv, werr := strconv.ParseFloat(wnum, 64)
			gv, gerr := strconv.ParseFloat(gnum, 64)
			if werr != nil || gerr != nil {
				t.Fatalf("line %d token %q != %q", i, wf[j], gf[j])
			}
			diff := math.Abs(wv-gv) / math.Max(1, math.Abs(wv))
			if diff > 1e-12 {
				t.Fatalf("line %d token %.17g != %.17g (rel %g)", i, wv, gv, diff)
			}
		}
	}
}
