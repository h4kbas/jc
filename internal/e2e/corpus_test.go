package e2e

import (
	"encoding/binary"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"runtime"
	"sort"
	"strings"
	"testing"
)

// corpusRelease returns the javac release for a corpus file, defaulting to 8.
// A leading "// release: N" line overrides it for newer-API corpora.
func corpusRelease(path string) string {
	data, err := os.ReadFile(path)
	if err != nil {
		return "8"
	}
	for _, line := range strings.Split(string(data), "\n") {
		line = strings.TrimSpace(line)
		if !strings.HasPrefix(line, "//") {
			break
		}
		rest := strings.TrimSpace(strings.TrimPrefix(line, "//"))
		if strings.HasPrefix(rest, "release:") {
			return strings.TrimSpace(strings.TrimPrefix(rest, "release:"))
		}
	}
	return "8"
}

// corpusPreview reports whether a corpus file requests preview features with
// a leading "// preview: true" line.
func corpusPreview(path string) bool {
	data, err := os.ReadFile(path)
	if err != nil {
		return false
	}
	for _, line := range strings.Split(string(data), "\n") {
		line = strings.TrimSpace(line)
		if !strings.HasPrefix(line, "//") {
			break
		}
		rest := strings.TrimSpace(strings.TrimPrefix(line, "//"))
		if strings.HasPrefix(rest, "preview:") {
			return strings.TrimSpace(strings.TrimPrefix(rest, "preview:")) == "true"
		}
	}
	return false
}

// copyTree copies every file below src into dst, keeping relative paths.
func copyTree(src, dst string) error {
	return filepath.Walk(src, func(p string, info os.FileInfo, err error) error {
		if err != nil || info == nil || info.IsDir() {
			return err
		}
		rel, err := filepath.Rel(src, p)
		if err != nil {
			return err
		}
		target := filepath.Join(dst, rel)
		if err := os.MkdirAll(filepath.Dir(target), 0o755); err != nil {
			return err
		}
		in, err := os.Open(p)
		if err != nil {
			return err
		}
		defer in.Close()
		out, err := os.Create(target)
		if err != nil {
			return err
		}
		if _, err := io.Copy(out, in); err != nil {
			out.Close()
			return err
		}
		return out.Close()
	})
}

func corpusHostTriple() string {
	switch runtime.GOOS + "/" + runtime.GOARCH {
	case "darwin/arm64":
		return "arm64-apple-macosx11.0.0"
	case "darwin/amd64":
		return "x86_64-apple-macosx10.15.0"
	case "linux/amd64":
		return "x86_64-unknown-linux-gnu"
	case "linux/arm64":
		return "aarch64-unknown-linux-gnu"
	case "windows/amd64":
		return "x86_64-pc-windows-gnu"
	case "windows/arm64":
		return "aarch64-pc-windows-gnu"
	}
	return ""
}

// corpusTargetRunnable reports whether a binary for target can execute
// directly on this host. Statically linked musl binaries run on any Linux
// kernel of the same architecture.
func corpusTargetRunnable(target string) bool {
	if target == "" || target == corpusHostTriple() {
		return true
	}
	if runtime.GOOS != "linux" {
		return false
	}
	arch := ""
	switch runtime.GOARCH {
	case "amd64":
		arch = "x86_64"
	case "arm64":
		arch = "aarch64"
	}
	return arch != "" && strings.HasPrefix(target, arch+"-") && strings.Contains(target, "-linux-musl")
}

// jcBuildFailure returns nil for a successful jc build and otherwise reports
// the exit code with the compiler's stderr (or stdout when stderr is empty).
func jcBuildFailure(args []string, r result) error {
	if r.code == 0 {
		return nil
	}
	detail := strings.TrimSpace(r.err)
	if detail == "" {
		detail = strings.TrimSpace(r.out)
	}
	if detail == "" {
		detail = "(no output)"
	}
	return fmt.Errorf("jc build failed (exit %d) for %q: %s", r.code, strings.Join(args, " "), detail)
}

// verifyTargetBinary checks the executable header matches the triple so a
// cross compile cannot silently fall back to a host or wrong-architecture
// artifact.
func verifyTargetBinary(t *testing.T, path, target string) {
	t.Helper()
	f, err := os.Open(path)
	if err != nil {
		t.Fatal(err)
	}
	defer f.Close()
	readAt := func(off int64, n int) []byte {
		b := make([]byte, n)
		if _, err := f.ReadAt(b, off); err != nil {
			t.Fatalf("%s: read %d bytes at %d: %v", path, n, off, err)
		}
		return b
	}

	if strings.Contains(target, "windows") {
		dos := readAt(0, 0x40)
		if dos[0] != 'M' || dos[1] != 'Z' {
			t.Fatalf("%s: not a PE binary for %s", path, target)
		}
		peOff := int64(binary.LittleEndian.Uint32(dos[0x3c:0x40]))
		pe := readAt(peOff, 6)
		if string(pe[:4]) != "PE\x00\x00" {
			t.Fatalf("%s: missing PE signature for %s", path, target)
		}
		want := uint16(0x8664)
		if strings.HasPrefix(target, "aarch64") {
			want = 0xaa64
		}
		if got := binary.LittleEndian.Uint16(pe[4:6]); got != want {
			t.Fatalf("%s: PE machine 0x%x, want 0x%x for %s", path, got, want, target)
		}
		return
	}

	if strings.Contains(target, "apple-macosx") || strings.Contains(target, "apple-ios") {
		h := readAt(0, 8)
		if binary.LittleEndian.Uint32(h[:4]) != 0xfeedfacf {
			t.Fatalf("%s: not a 64-bit little-endian Mach-O binary for %s", path, target)
		}
		want := uint32(0x01000007)
		if strings.HasPrefix(target, "arm64") {
			want = 0x0100000c
		}
		if got := binary.LittleEndian.Uint32(h[4:8]); got != want {
			t.Fatalf("%s: Mach-O cputype 0x%x, want 0x%x for %s", path, got, want, target)
		}
		return
	}

	h := readAt(0, 20)
	if h[0] != 0x7f || h[1] != 'E' || h[2] != 'L' || h[3] != 'F' {
		t.Fatalf("%s: not an ELF binary for %s", path, target)
	}
	if h[4] != 2 {
		t.Fatalf("%s: ELF class %d, want 64-bit for %s", path, h[4], target)
	}
	var want uint16
	switch {
	case strings.HasPrefix(target, "x86_64"):
		want = 62
	case strings.HasPrefix(target, "aarch64"):
		want = 183
	case strings.HasPrefix(target, "riscv64"):
		want = 243
	case strings.HasPrefix(target, "powerpc64le"):
		want = 21
	default:
		t.Fatalf("no binary format expectation for target %q", target)
	}
	if got := binary.LittleEndian.Uint16(h[18:20]); got != want {
		t.Fatalf("%s: ELF machine %d, want %d for %s", path, got, want, target)
	}
}

// TestCorpus is the differential gate for the milestone ladder: every program
// in testdata/corpus is compiled with javac, run on the JVM and then compiled
// with jc and run natively. Both runs share the same working directory layout,
// so programs may create and read their own files. stdout and the exit code
// must match; stderr is ignored because JVM stack traces are not reproducible.
//
// JC_TARGET selects a target triple. When it names a foreign target the corpus
// is cross-built and its executable format is verified; set JC_TARGET_RUNNER
// (for example "qemu-aarch64") to execute it through an emulator instead.
// JC_CORPUS_ARTIFACT_DIR keeps the built binaries under <dir>/<target>/.
func TestCorpus(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	root := repoRoot(t)
	target := strings.TrimSpace(os.Getenv("JC_TARGET"))
	runner := strings.Fields(os.Getenv("JC_TARGET_RUNNER"))
	artifactDir := ""
	if dir := strings.TrimSpace(os.Getenv("JC_CORPUS_ARTIFACT_DIR")); dir != "" {
		// Resolve relative paths against the repo root so artifacts stay in
		// the same place regardless of the test working directory, and so the
		// output binaries are safe to execute from any subprocess directory.
		if !filepath.IsAbs(dir) {
			dir = filepath.Join(root, dir)
		}
		label := target
		if label == "" {
			label = corpusHostTriple()
			if label == "" {
				label = runtime.GOOS + "-" + runtime.GOARCH
			}
		}
		artifactDir = filepath.Join(dir, label)
		if err := os.RemoveAll(artifactDir); err != nil {
			t.Fatal(err)
		}
		if err := os.MkdirAll(artifactDir, 0o755); err != nil {
			t.Fatal(err)
		}
	}
	files, err := filepath.Glob(filepath.Join(root, "testdata/corpus/*.java"))
	if err != nil {
		t.Fatal(err)
	}
	if len(files) == 0 {
		t.Skip("no corpus programs")
	}
	sort.Strings(files)
	for _, src := range files {
		name := strings.TrimSuffix(filepath.Base(src), ".java")
		t.Run(name, func(t *testing.T) {
			tmp := t.TempDir()
			classes := filepath.Join(tmp, "classes")
			if err := os.MkdirAll(classes, 0o755); err != nil {
				t.Fatal(err)
			}
			release := corpusRelease(src)
			preview := corpusPreview(src)
			javacArgs := []string{"--release", release}
			if preview {
				javacArgs = append(javacArgs, "--enable-preview")
			}
			javacArgs = append(javacArgs, "-d", classes, src)
			javac(t, javacArgs...)
			// A sibling <name>.resources directory provides classpath files
			// (properties, META-INF/services) for the program.
			resDir := strings.TrimSuffix(src, ".java") + ".resources"
			if st, err := os.Stat(resDir); err == nil && st.IsDir() {
				if err := copyTree(resDir, classes); err != nil {
					t.Fatal(err)
				}
			}

			jvmDir := filepath.Join(tmp, "jvm")
			natDir := filepath.Join(tmp, "native")
			for _, dir := range []string{jvmDir, natDir} {
				if err := os.MkdirAll(dir, 0o755); err != nil {
					t.Fatal(err)
				}
			}
			shouldRun := len(runner) > 0 || corpusTargetRunnable(target)
			var want result
			if shouldRun {
				javaArgs := []string{}
				if preview {
					javaArgs = append(javaArgs, "--enable-preview")
				}
				javaArgs = append(javaArgs, "-cp", classes, name)
				want = run(t, jvmDir, "java", javaArgs...)
			}

			binName := name
			if strings.Contains(target, "windows") {
				binName += ".exe"
			}
			bin := filepath.Join(tmp, "bin")
			if artifactDir != "" {
				bin = filepath.Join(artifactDir, binName)
			}
			buildArgs := []string{"build"}
			if target != "" {
				buildArgs = append(buildArgs, "-target", target)
			}
			buildArgs = append(buildArgs, "-release", release)
			if preview {
				buildArgs = append(buildArgs, "-enable-preview")
			}
			buildArgs = append(buildArgs, "-cp", classes, "-o", bin, src)
			built := run(t, "", jc, buildArgs...)
			if err := jcBuildFailure(buildArgs, built); err != nil {
				t.Fatal(err)
			}
			// The Windows PE linker leaves a debug sidecar next to the binary.
			_ = os.Remove(strings.TrimSuffix(bin, filepath.Ext(bin)) + ".pdb")
			if target != "" {
				verifyTargetBinary(t, bin, target)
			}
			if !shouldRun {
				t.Logf("cross-built for %s (binary not executed on %s/%s)", target, runtime.GOOS, runtime.GOARCH)
				return
			}

			var got result
			if len(runner) > 0 {
				args := append(append([]string(nil), runner[1:]...), bin)
				got = run(t, natDir, runner[0], args...)
			} else {
				got = run(t, natDir, bin)
			}
			if got.out != want.out {
				t.Fatalf("stdout mismatch\n--- java ---\n%s\n--- java stderr ---\n%s\n--- jc ---\n%s\n--- jc stderr ---\n%s",
					want.out, want.err, got.out, got.err)
			}
			if got.code != want.code {
				t.Fatalf("exit code %d, want %d (stderr: %s)", got.code, want.code, got.err)
			}
		})
	}
}

func TestJCBuildFailureReportsStderr(t *testing.T) {
	if err := jcBuildFailure([]string{"build", "Main.java"}, result{code: 0, err: "warning"}); err != nil {
		t.Fatalf("successful build returned error: %v", err)
	}
	args := []string{"build", "-target", "x86_64-unknown-linux-musl", "Main.java"}
	err := jcBuildFailure(args, result{code: 1, err: "clang: error: runtime compile failed\n"})
	if err == nil {
		t.Fatal("failed build returned nil error")
	}
	msg := err.Error()
	if !strings.Contains(msg, "runtime compile failed") || !strings.Contains(msg, "exit 1") {
		t.Fatalf("error %q does not report exit code and stderr", msg)
	}
	err = jcBuildFailure(args, result{code: 2, out: "compiler diagnostic\n"})
	if err == nil || !strings.Contains(err.Error(), "compiler diagnostic") {
		t.Fatalf("error %v does not report stdout fallback", err)
	}
}
