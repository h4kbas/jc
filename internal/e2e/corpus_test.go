package e2e

import (
	"io"
	"os"
	"path/filepath"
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

// TestCorpus is the differential gate for the milestone ladder: every program
// in testdata/corpus is compiled with javac, run on the JVM and then compiled
// with jc and run natively. Both runs share the same working directory layout,
// so programs may create and read their own files. stdout and the exit code
// must match; stderr is ignored because JVM stack traces are not reproducible.
func TestCorpus(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	root := repoRoot(t)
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
			javac(t, "--release", release, "-d", classes, src)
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
			want := run(t, jvmDir, "java", "-cp", classes, name)
			bin := filepath.Join(tmp, "bin")
			run(t, "", jc, "build", "-release", release, "-cp", classes, "-o", bin, src)
			got := run(t, natDir, bin)
			if got.out != want.out {
				t.Fatalf("stdout mismatch\n--- java ---\n%s\n--- jc ---\n%s\n--- jc stderr ---\n%s",
					want.out, got.out, got.err)
			}
			if got.code != want.code {
				t.Fatalf("exit code %d, want %d (stderr: %s)", got.code, want.code, got.err)
			}
		})
	}
}
