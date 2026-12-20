package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestLTOAndPGO checks the merged-bitcode LTO path and the full instrument,
// profile, optimize cycle, including the baked default .profraw path. The
// program keeps a local live across a try/catch so setjmp-safe lowering is
// exercised by the optimizing pipeline too.
func TestLTOAndPGO(t *testing.T) {
	need(t, "javac", "java", "clang", "llvm-link", "opt", "llvm-profdata")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "LtoPgoApp.java")
	program := `public class LtoPgoApp {
    static int work(int n) {
        int s = 0;
        for (int i = 0; i < n; i++) s += i % 7;
        return s;
    }
    public static void main(String[] args) {
        int sum = 0;
        for (int i = 0; i < 4; i++) sum += i * i;
        try {
            Object o = "text";
            Integer bad = (Integer) o;
            System.out.println(bad);
        } catch (ClassCastException e) {
            System.out.println("cce");
        }
        System.out.println("sum=" + sum + " ternary=" + (sum > 10 ? "big" : "small"));
        int total = 0;
        for (int i = 0; i < 1000; i++) total += work(i % 20);
        System.out.println("total=" + total);
    }
}`
	if err := os.WriteFile(src, []byte(program), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "LtoPgoApp")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	check := func(label, bin string) {
		t.Helper()
		got := run(t, "", bin)
		if got.code != want.code || got.out != want.out {
			t.Fatalf("%s mismatch: code=%d signal=%q out=%q want=%q err=%s", label, got.code, got.signal, got.out, want.out, got.err)
		}
	}

	ltoBin := filepath.Join(tmp, "app-lto")
	if r := run(t, "", jc, "build", "-lto", "-o", ltoBin, src); r.code != 0 {
		t.Fatalf("lto build failed: %s", r.err)
	}
	check("lto", ltoBin)

	profraw := filepath.Join(tmp, "app.profraw")
	genBin := filepath.Join(tmp, "app-gen")
	if r := run(t, "", jc, "build", "-pgo", "generate", "-pgo-out", profraw, "-o", genBin, src); r.code != 0 {
		t.Fatalf("pgo generate build failed: %s", r.err)
	}
	if _, err := os.Stat(profraw); !os.IsNotExist(err) {
		t.Fatalf("profile %s exists before running the instrumented binary", profraw)
	}
	check("instrumented", genBin)
	if _, err := os.Stat(profraw); err != nil {
		t.Fatalf("instrumented run did not write %s: %v", profraw, err)
	}

	optBin := filepath.Join(tmp, "app-pgo")
	if r := run(t, "", jc, "build", "-pgo", profraw, "-o", optBin, src); r.code != 0 {
		t.Fatalf("pgo use build failed: %s", r.err)
	}
	check("pgo", optBin)

	// Also accept a merged .profdata profile through the alias flags.
	profdata := filepath.Join(tmp, "app.profdata")
	if r := run(t, "", "llvm-profdata", "merge", "-o", profdata, profraw); r.code != 0 {
		t.Fatalf("llvm-profdata: %s", r.err)
	}
	pgo2 := filepath.Join(tmp, "app-pgo2")
	if r := run(t, "", jc, "build", "--pgo-use="+profdata, "-o", pgo2, src); r.code != 0 {
		t.Fatalf("pgo use profdata build failed: %s", r.err)
	}
	check("pgo-profdata", pgo2)

	// Guard against silently ignoring the flag in usage/help.
	help := run(t, "", jc, "help")
	if !strings.Contains(help.err, "-lto") || !strings.Contains(help.err, "-pgo") {
		t.Fatalf("help does not document LTO/PGO flags: %s", help.err)
	}
}
