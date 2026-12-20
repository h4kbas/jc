package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestPublicConformance runs the public differential conformance suite listed
// in testdata/conformance/public-suite.tsv (or JC_CONFORMANCE_MANIFEST). Each
// case is compiled with javac, run on HotSpot and then compiled with jc and run
// natively; stdout and the exit code must match.
//
// It is gated behind JC_PUBLIC_CONFORMANCE=1 so the normal test suite does not
// execute the corpus twice. scripts/run-conformance.sh, scripts/run-jck.sh and
// `make conformance` set it.
func TestPublicConformance(t *testing.T) {
	if os.Getenv("JC_PUBLIC_CONFORMANCE") != "1" {
		t.Skip("set JC_PUBLIC_CONFORMANCE=1 or run scripts/run-conformance.sh")
	}
	need(t, "javac", "java")
	jc := buildJC(t)
	root := repoRoot(t)

	manifest := strings.TrimSpace(os.Getenv("JC_CONFORMANCE_MANIFEST"))
	if manifest == "" {
		manifest = filepath.Join(root, "testdata/conformance/public-suite.tsv")
	} else if !filepath.IsAbs(manifest) {
		manifest = filepath.Join(root, manifest)
	}
	data, err := os.ReadFile(manifest)
	if err != nil {
		t.Fatalf("read conformance manifest: %v", err)
	}

	type conformanceCase struct {
		line, category, name, src, main string
	}
	var cases []conformanceCase
	seen := map[string]bool{}
	for i, raw := range strings.Split(string(data), "\n") {
		line := strings.TrimSpace(raw)
		if line == "" || strings.HasPrefix(line, "#") {
			continue
		}
		fields := strings.Split(raw, "\t")
		if len(fields) != 3 {
			t.Fatalf("%s:%d: expected 3 tab-separated fields, got %d", manifest, i+1, len(fields))
		}
		category := strings.TrimSpace(fields[0])
		src := strings.TrimSpace(fields[1])
		main := strings.TrimSpace(fields[2])
		if category == "" || src == "" || main == "" {
			t.Fatalf("%s:%d: empty manifest field", manifest, i+1)
		}
		if !filepath.IsAbs(src) {
			src = filepath.Join(root, src)
		}
		if _, err := os.Stat(src); err != nil {
			t.Fatalf("%s:%d: source %s: %v", manifest, i+1, src, err)
		}
		name := strings.TrimSuffix(filepath.Base(src), ".java")
		// Include the resolved source path and main class in the key so an
		// exported JCK tree may contain same-named files in different packages
		// (the t.Run name is disambiguated by Go when needed).
		key := category + "/" + main + "@" + src
		if seen[key] {
			t.Fatalf("%s:%d: duplicate case %s", manifest, i+1, key)
		}
		seen[key] = true
		cases = append(cases, conformanceCase{
			line:     strings.TrimSpace(raw),
			category: category,
			name:     name,
			src:      src,
			main:     main,
		})
	}
	if len(cases) == 0 {
		t.Fatalf("conformance manifest %s has no cases", manifest)
	}

	for _, tc := range cases {
		tc := tc
		t.Run(tc.category+"/"+tc.name, func(t *testing.T) {
			tmp := t.TempDir()
			classes := filepath.Join(tmp, "classes")
			if err := os.MkdirAll(classes, 0o755); err != nil {
				t.Fatal(err)
			}
			release := corpusRelease(tc.src)
			preview := corpusPreview(tc.src)
			javacArgs := []string{"--release", release}
			if preview {
				javacArgs = append(javacArgs, "--enable-preview")
			}
			javacArgs = append(javacArgs, "-d", classes, tc.src)
			javac(t, javacArgs...)
			resDir := strings.TrimSuffix(tc.src, ".java") + ".resources"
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
			javaArgs := []string{}
			if preview {
				javaArgs = append(javaArgs, "--enable-preview")
			}
			javaArgs = append(javaArgs, "-cp", classes, tc.main)
			want := run(t, jvmDir, "java", javaArgs...)

			bin := filepath.Join(tmp, "bin")
			buildArgs := []string{"build", "-release", release}
			if preview {
				buildArgs = append(buildArgs, "-enable-preview")
			}
			buildArgs = append(buildArgs, "-cp", classes, "-main", tc.main, "-o", bin, tc.src)
			built := run(t, "", jc, buildArgs...)
			if built.code != 0 {
				t.Fatalf("jc build failed: %s\n--- source ---\n%s", built.err, tc.line)
			}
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
