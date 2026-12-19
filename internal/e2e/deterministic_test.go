package e2e

import (
	"bytes"
	"os"
	"path/filepath"
	"runtime"
	"testing"
)

// TestDeterministicBuild builds the same program twice from different source
// directories, output directories and output file names, and requires the IR
// and final binary to be byte-for-byte identical.
func TestDeterministicBuild(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	source := []byte(`public class Reproducible {
    static int mix(int a, int b) {
        int x = (a * 31) ^ (b << 3);
        return (x + 17) ^ (x >>> 5);
    }

    public static void main(String[] args) {
        int sum = 0;
        for (int i = 0; i < 10; i++) sum += mix(i, i * 3);
        System.out.println("sum=" + sum);
    }
}
`)
	var outs [2]string
	var irs [2]string
	for i, name := range []string{"alpha", "beta-long-name"} {
		dir := filepath.Join(tmp, "case"+string(rune('a'+i)))
		srcDir := filepath.Join(dir, "src")
		outDir := filepath.Join(dir, "out")
		for _, d := range []string{srcDir, outDir} {
			if err := os.MkdirAll(d, 0o755); err != nil {
				t.Fatal(err)
			}
		}
		src := filepath.Join(srcDir, "Reproducible.java")
		if err := os.WriteFile(src, source, 0o644); err != nil {
			t.Fatal(err)
		}
		outs[i] = filepath.Join(outDir, name)
		irs[i] = outs[i] + ".ll"
		r := run(t, "", jc, "build", "-emit-ir", "-o", outs[i], src)
		if r.code != 0 {
			t.Fatalf("build %d failed: %s", i, r.err)
		}
	}

	compareBytes(t, "binary", outs[0], outs[1])
	compareBytes(t, "IR", irs[0], irs[1])

	got := run(t, "", outs[0])
	if got.code != 0 {
		t.Fatalf("built binary failed: exit %d: %s", got.code, got.err)
	}
	if got.out != "sum=1151\n" {
		t.Fatalf("stdout = %q, want %q", got.out, "sum=1151\n")
	}
}

func compareBytes(t *testing.T, label, a, b string) {
	t.Helper()
	ab, err := os.ReadFile(a)
	if err != nil {
		t.Fatal(err)
	}
	bb, err := os.ReadFile(b)
	if err != nil {
		t.Fatal(err)
	}
	if !bytes.Equal(ab, bb) {
		t.Fatalf("%s artifacts differ: %s (%d bytes) vs %s (%d bytes)", label, a, len(ab), b, len(bb))
	}
}

// TestDeterministicCrossBuild checks that static cross builds are reproducible
// across source/output locations and file names.
func TestDeterministicCrossBuild(t *testing.T) {
	need(t, "javac", "llc", "zig")
	jc := buildJC(t)
	target := "x86_64-unknown-linux-musl"
	if runtime.GOOS == "linux" && runtime.GOARCH != "amd64" {
		target = "aarch64-unknown-linux-musl"
	}
	tmp := t.TempDir()
	source := []byte(`public class CrossRepro {
    static int mix(int a, int b) { return (a * 31) ^ (b << 3); }
    public static void main(String[] args) {
        int sum = 0;
        for (int i = 0; i < 10; i++) sum += mix(i, i * 3);
        System.out.println("cross=" + sum);
    }
}
`)
	var outs [2]string
	for i, name := range []string{"alpha", "beta-long-name"} {
		dir := filepath.Join(tmp, "case"+string(rune('a'+i)))
		srcDir := filepath.Join(dir, "src")
		outDir := filepath.Join(dir, "out")
		for _, d := range []string{srcDir, outDir} {
			if err := os.MkdirAll(d, 0o755); err != nil {
				t.Fatal(err)
			}
		}
		src := filepath.Join(srcDir, "CrossRepro.java")
		if err := os.WriteFile(src, source, 0o644); err != nil {
			t.Fatal(err)
		}
		outs[i] = filepath.Join(outDir, name)
		r := run(t, "", jc, "build", "-static", "-target", target, "-o", outs[i], src)
		if r.code != 0 {
			t.Fatalf("cross build %d failed: %s", i, r.err)
		}
	}
	compareBytes(t, "cross binary", outs[0], outs[1])
	verifyTargetBinary(t, outs[0], target)
	if corpusTargetRunnable(target) {
		got := run(t, "", outs[0])
		if got.code != 0 || got.out != "cross=1151\n" {
			t.Fatalf("cross binary output = %q code=%d stderr=%s", got.out, got.code, got.err)
		}
	}
}
