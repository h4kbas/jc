package e2e

import (
	"encoding/json"
	"os"
	"path/filepath"
	"regexp"
	"sort"
	"strings"
	"testing"
)

// jdk21Modules is the full JDK 21 module set, java.base through jdk.zipfs.
// The parity manifest must cover exactly these modules.
var jdk21Modules = []string{
	"java.base",
	"java.compiler",
	"java.datatransfer",
	"java.desktop",
	"java.instrument",
	"java.logging",
	"java.management",
	"java.management.rmi",
	"java.naming",
	"java.net.http",
	"java.prefs",
	"java.rmi",
	"java.scripting",
	"java.se",
	"java.security.jgss",
	"java.security.sasl",
	"java.smartcardio",
	"java.sql",
	"java.sql.rowset",
	"java.transaction.xa",
	"java.xml",
	"java.xml.crypto",
	"jdk.accessibility",
	"jdk.attach",
	"jdk.charsets",
	"jdk.compiler",
	"jdk.crypto.cryptoki",
	"jdk.crypto.ec",
	"jdk.dynalink",
	"jdk.editpad",
	"jdk.hotspot.agent",
	"jdk.httpserver",
	"jdk.incubator.vector",
	"jdk.internal.ed",
	"jdk.internal.jvmstat",
	"jdk.internal.le",
	"jdk.internal.opt",
	"jdk.internal.vm.ci",
	"jdk.internal.vm.compiler",
	"jdk.internal.vm.compiler.management",
	"jdk.jartool",
	"jdk.javadoc",
	"jdk.jcmd",
	"jdk.jconsole",
	"jdk.jdeps",
	"jdk.jdi",
	"jdk.jdwp.agent",
	"jdk.jfr",
	"jdk.jlink",
	"jdk.jpackage",
	"jdk.jshell",
	"jdk.jsobject",
	"jdk.jstatd",
	"jdk.localedata",
	"jdk.management",
	"jdk.management.agent",
	"jdk.management.jfr",
	"jdk.naming.dns",
	"jdk.naming.rmi",
	"jdk.net",
	"jdk.nio.mapmode",
	"jdk.random",
	"jdk.sctp",
	"jdk.security.auth",
	"jdk.security.jgss",
	"jdk.unsupported",
	"jdk.unsupported.desktop",
	"jdk.xml.dom",
	"jdk.zipfs",
}

type moduleParityEntry struct {
	Name      string   `json:"name"`
	Status    string   `json:"status"`
	App       string   `json:"app"`
	Tests     []string `json:"tests"`
	Notes     string   `json:"notes"`
	JavacArgs []string `json:"javacArgs"`
	JavaArgs  []string `json:"javaArgs"`
}

type moduleParityManifest struct {
	JDK         string              `json:"jdk"`
	Description string              `json:"description"`
	Modules     []moduleParityEntry `json:"modules"`
}

func loadModuleParityManifest(t *testing.T) moduleParityManifest {
	t.Helper()
	root := repoRoot(t)
	data, err := os.ReadFile(filepath.Join(root, "testdata", "module-parity.json"))
	if err != nil {
		t.Fatal(err)
	}
	var m moduleParityManifest
	if err := json.Unmarshal(data, &m); err != nil {
		t.Fatalf("module-parity.json: %v", err)
	}
	return m
}

// TestModuleParityManifest validates the JDK module checklist itself: exact
// JDK 21 module set, statuses, app/test files, linked Go tests and the docs
// table. It does not need a JDK or LLVM installed.
func TestModuleParityManifest(t *testing.T) {
	root := repoRoot(t)
	m := loadModuleParityManifest(t)
	if m.JDK != "21" {
		t.Fatalf("manifest jdk = %q, want 21", m.JDK)
	}
	validStatus := map[string]bool{"native": true, "partial": true, "missing": true, "meta": true}
	got := make([]string, 0, len(m.Modules))
	seen := map[string]bool{}
	for _, e := range m.Modules {
		if seen[e.Name] {
			t.Fatalf("duplicate module %q in manifest", e.Name)
		}
		seen[e.Name] = true
		got = append(got, e.Name)
		if !validStatus[e.Status] {
			t.Errorf("%s: invalid status %q", e.Name, e.Status)
		}
		wantApp := filepath.ToSlash(filepath.Join("testdata", "modules", e.Name, "Main.java"))
		if e.App != wantApp {
			t.Errorf("%s: app = %q, want %q", e.Name, e.App, wantApp)
		}
		st, err := os.Stat(filepath.Join(root, e.App))
		if err != nil || st.IsDir() || st.Size() == 0 {
			t.Errorf("%s: app %s missing or empty", e.Name, e.App)
		}
		if strings.TrimSpace(e.Notes) == "" {
			t.Errorf("%s: missing notes", e.Name)
		}
		if len(e.Tests) == 0 {
			t.Errorf("%s: no tests recorded", e.Name)
		}
	}
	sort.Strings(got)
	want := append([]string(nil), jdk21Modules...)
	sort.Strings(want)
	if strings.Join(got, "\n") != strings.Join(want, "\n") {
		t.Fatalf("manifest modules != JDK 21 module set\ngot:  %v\nwant: %v", got, want)
	}

	// Every recorded test must be a real Go test in this package.
	funcs := map[string]bool{}
	goFiles, err := filepath.Glob(filepath.Join(root, "internal", "e2e", "*_test.go"))
	if err != nil {
		t.Fatal(err)
	}
	re := regexp.MustCompile(`(?m)^func\s+(Test[A-Za-z0-9_]+)\s*\(`)
	for _, path := range goFiles {
		data, err := os.ReadFile(path)
		if err != nil {
			t.Fatal(err)
		}
		for _, match := range re.FindAllStringSubmatch(string(data), -1) {
			funcs[match[1]] = true
		}
	}
	for _, e := range m.Modules {
		for _, name := range e.Tests {
			if !funcs[name] {
				t.Errorf("%s: test %q not found in internal/e2e", e.Name, name)
			}
		}
	}

	// The generated docs table must stay in sync with the manifest.
	doc, err := os.ReadFile(filepath.Join(root, "docs", "module-parity.md"))
	if err != nil {
		t.Fatalf("docs/module-parity.md: %v", err)
	}
	for _, module := range jdk21Modules {
		if !strings.Contains(string(doc), "`"+module+"`") {
			t.Errorf("docs/module-parity.md missing module %s", module)
		}
	}
}

func moduleParityJavacArgs(e moduleParityEntry, classes, src string) []string {
	args := []string{"-d", classes}
	customModule := false
	for _, a := range e.JavacArgs {
		if a == "--add-modules" {
			customModule = true
		}
	}
	if !customModule {
		args = append([]string{"--release", "21"}, args...)
	}
	args = append(args, e.JavacArgs...)
	args = append(args, src)
	return args
}

// TestModuleParity is the CI gate for all JDK modules: every module has a
// representative app compiled with javac. Native modules are built with jc
// and diffed against HotSpot; partial, missing and meta modules are exercised
// through jc check, which must not crash or fail to load the app.
func TestModuleParity(t *testing.T) {
	need(t, "javac", "java")
	root := repoRoot(t)
	jc := buildJC(t)
	m := loadModuleParityManifest(t)

	for _, e := range m.Modules {
		e := e
		t.Run(e.Name, func(t *testing.T) {
			tmp := t.TempDir()
			classes := filepath.Join(tmp, "classes")
			if err := os.MkdirAll(classes, 0o755); err != nil {
				t.Fatal(err)
			}
			src := filepath.Join(root, e.App)
			javac(t, moduleParityJavacArgs(e, classes, src)...)
			mainClassFile := filepath.Join(classes, "Main.class")

			if e.Status != "native" {
				checkArgs := []string{"check", "-cp", classes, mainClassFile}
				got := run(t, tmp, jc, checkArgs...)
				if got.code != 0 && got.code != 1 {
					t.Fatalf("jc check crashed (exit %d)\nstdout:\n%s\nstderr:\n%s",
						got.code, got.out, got.err)
				}
				if strings.Contains(strings.ToLower(got.err), "panic") ||
					strings.Contains(got.err, "class not found") {
					t.Fatalf("jc check failed to load app:\n%s", got.err)
				}
				return
			}

			javaArgs := append([]string{"-cp", classes}, e.JavaArgs...)
			javaArgs = append(javaArgs, "Main")
			want := run(t, tmp, "java", javaArgs...)
			if want.code != 0 {
				t.Fatalf("java failed (exit %d): %s", want.code, want.err)
			}
			bin := filepath.Join(tmp, "main")
			buildArgs := []string{"build", "-cp", classes, "-o", bin}
			buildArgs = append(buildArgs, e.JavaArgs...)
			buildArgs = append(buildArgs, mainClassFile)
			built := run(t, tmp, jc, buildArgs...)
			if built.code != 0 {
				t.Fatalf("jc build failed (exit %d)\nstdout:\n%s\nstderr:\n%s",
					built.code, built.out, built.err)
			}
			got := run(t, tmp, bin)
			if got.code != want.code || got.out != want.out {
				t.Fatalf("native mismatch\n--- java (exit %d) ---\n%s--- jc (exit %d) ---\n%s--- stderr ---\n%s",
					want.code, want.out, got.code, got.out, got.err)
			}
		})
	}
}
