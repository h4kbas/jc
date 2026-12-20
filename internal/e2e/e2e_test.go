package e2e

import (
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strings"
	"testing"
)

// TestExamples compiles each example with javac, runs it on the JVM, then
// builds a native binary with jc and requires identical stdout.
func TestExamples(t *testing.T) {
	need(t, "javac", "java", "jar")
	jc := buildJC(t)
	root := repoRoot(t)

	examples := []struct {
		name string
		file string
		main string
	}{
		{"hello", "examples/hello/Hello.java", "Hello"},
		{"tour", "examples/tour/Tour.java", "Tour"},
		{"features", "examples/features/Features.java", "Features"},
		{"numeric", "examples/numeric/Numeric.java", "Numeric"},
	}
	for _, ex := range examples {
		t.Run(ex.name, func(t *testing.T) {
			tmp := t.TempDir()
			classes := filepath.Join(tmp, "classes")
			if err := os.MkdirAll(classes, 0o755); err != nil {
				t.Fatal(err)
			}
			src := filepath.Join(root, ex.file)
			javac(t, "--release", "8", "-d", classes, src)

			want := run(t, "", "java", "-cp", classes, ex.main)
			bin := filepath.Join(tmp, "bin")
			run(t, "", jc, "build", "-o", bin, src)
			got := run(t, "", bin)
			if got.out != want.out {
				t.Fatalf("stdout mismatch\n--- java ---\n%s\n--- jc ---\n%s", want.out, got.out)
			}
			if got.code != want.code {
				t.Fatalf("exit code %d, want %d", got.code, want.code)
			}
		})
	}
}

// TestJar checks jar input and Main-Class discovery.
func TestJar(t *testing.T) {
	need(t, "javac", "java", "jar")
	jc := buildJC(t)
	root := repoRoot(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, filepath.Join(root, "examples/hello/Hello.java"))
	manifest := filepath.Join(tmp, "MANIFEST.MF")
	if err := os.WriteFile(manifest, []byte("Main-Class: Hello\n"), 0o644); err != nil {
		t.Fatal(err)
	}
	jarPath := filepath.Join(tmp, "hello.jar")
	run(t, classes, "jar", "cfm", jarPath, manifest, "Hello.class")
	want := run(t, "", "java", "-jar", jarPath)
	bin := filepath.Join(tmp, "hello")
	run(t, "", jc, "build", "-o", bin, jarPath)
	got := run(t, "", bin)
	if got.out != want.out {
		t.Fatalf("stdout mismatch: %q vs %q", want.out, got.out)
	}
}

// TestPackage checks classes in a package with nested class references.
func TestPackage(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	dir := filepath.Join(tmp, "src", "p")
	if err := os.MkdirAll(dir, 0o755); err != nil {
		t.Fatal(err)
	}
	src := filepath.Join(dir, "Main.java")
	if err := os.WriteFile(src, []byte(`package p;
public class Main {
    static class Helper {
        int v;
        Helper(int v) { this.v = v; }
        int twice() { return v * 2; }
    }
    public static void main(String[] args) {
        Helper h = new Helper(21);
        System.out.println("pkg " + h.twice());
    }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	bin := filepath.Join(tmp, "main")
	run(t, "", jc, "build", "-o", bin, src)
	got := run(t, "", bin)
	if got.out != "pkg 42\n" {
		t.Fatalf("stdout = %q", got.out)
	}
}

// TestClassFileInput compiles a class file directly.
func TestClassFileInput(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	root := repoRoot(t)
	tmp := t.TempDir()
	javac(t, "--release", "8", "-d", tmp, filepath.Join(root, "examples/hello/Hello.java"))
	bin := filepath.Join(tmp, "hello")
	run(t, "", jc, "build", "-o", bin, filepath.Join(tmp, "Hello.class"))
	got := run(t, "", bin)
	if got.out != "hello from jc\n" {
		t.Fatalf("stdout = %q", got.out)
	}
}

// TestUncaught verifies the runtime reports an uncaught exception.
func TestUncaught(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "Uncaught.java")
	if err := os.WriteFile(src, []byte(`public class Uncaught {
    static void f() { throw new IllegalStateException("kaboom"); }
    public static void main(String[] a) { f(); }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	bin := filepath.Join(tmp, "unc")
	run(t, "", jc, "build", "-o", bin, src)
	got := run(t, "", bin)
	if got.code != 1 {
		t.Fatalf("exit code = %d, want 1", got.code)
	}
	if !strings.Contains(got.err, "IllegalStateException") || !strings.Contains(got.err, "kaboom") {
		t.Fatalf("stderr = %q", got.err)
	}
}

// TestArgs checks that main receives command line arguments.
func TestArgs(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "Args.java")
	if err := os.WriteFile(src, []byte(`public class Args {
    public static void main(String[] a) {
        System.out.println(a.length + ":" + a[0] + "," + a[1]);
    }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	bin := filepath.Join(tmp, "args")
	run(t, "", jc, "build", "-o", bin, src)
	got := run(t, "", bin, "one", "two")
	if got.out != "2:one,two\n" {
		t.Fatalf("stdout = %q", got.out)
	}
}

type result struct {
	out, err string
	code     int
	signal   string
}

func runPortable(t *testing.T, dir, name string, args ...string) result {
	t.Helper()
	t.Setenv("JC_GUI", "portable")
	return run(t, dir, name, args...)
}

func run(t *testing.T, dir, name string, args ...string) result {
	t.Helper()
	cmd := exec.Command(name, args...)
	if dir != "" {
		cmd.Dir = dir
	}
	var out, errb strings.Builder
	cmd.Stdout = &out
	cmd.Stderr = &errb
	err := cmd.Run()
	code := 0
	sig := ""
	if ee, ok := err.(*exec.ExitError); ok {
		code = ee.ExitCode()
		if code < 0 {
			sig = ee.String()
		}
	} else if err != nil {
		t.Fatalf("%s: %v", name, err)
	}
	return result{out: out.String(), err: errb.String(), code: code, signal: sig}
}

func javac(t *testing.T, args ...string) {
	t.Helper()
	r := run(t, "", "javac", args...)
	if r.code != 0 {
		t.Fatalf("javac %v: %s", args, r.err)
	}
}

func buildJC(t *testing.T) string {
	t.Helper()
	bin := filepath.Join(t.TempDir(), "jc")
	args := []string{"build"}
	if runtime.GOOS == "darwin" {
		// Go 1.22's internal Darwin linker omits LC_UUID unless a host build
		// ID is requested; newer dyld aborts such binaries before main.
		args = append(args, "-ldflags=-B gobuildid")
	}
	args = append(args, "-o", bin, "./cmd/jc")
	r := run(t, repoRoot(t), "go", args...)
	if r.code != 0 {
		t.Fatalf("go build: %s", r.err)
	}
	return bin
}

func repoRoot(t *testing.T) string {
	t.Helper()
	wd, err := os.Getwd()
	if err != nil {
		t.Fatal(err)
	}
	return filepath.Dir(filepath.Dir(wd))
}

func need(t *testing.T, tools ...string) {
	t.Helper()
	for _, tool := range tools {
		if _, err := exec.LookPath(tool); err != nil {
			t.Skipf("%s not in PATH", tool)
		}
	}
	if _, err := exec.LookPath("llc"); err != nil {
		matches, _ := filepath.Glob("/opt/homebrew/opt/llvm*/bin/llc")
		if len(matches) == 0 {
			t.Skip("llc not found")
		}
	}
}
