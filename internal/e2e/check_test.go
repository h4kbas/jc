package e2e

import (
	"encoding/json"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestCheckSupported verifies jc check accepts a fully supported input and
// reports the dependency summary without invoking llc or the linker.
func TestCheckSupported(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	root := repoRoot(t)
	got := run(t, "", jc, "check", "--release", "8", filepath.Join(root, "examples/hello/Hello.java"))
	if got.code != 0 {
		t.Fatalf("check failed: code=%d stderr=%s stdout=%s", got.code, got.err, got.out)
	}
	if !strings.Contains(got.out, "status: fully supported") {
		t.Fatalf("stdout missing supported status:\n%s", got.out)
	}
	if !strings.Contains(got.out, "dependencies: 1 application") {
		t.Fatalf("stdout missing dependency summary:\n%s", got.out)
	}
}

// TestCheckUnsupported verifies jc check reports missing JDK dependencies in
// both human-readable and JSON form and exits nonzero.
func TestCheckUnsupported(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "Unsupported.java")
	code := `public class Unsupported {
    public static void main(String[] args) throws Exception {
        javax.swing.JFileChooser chooser = new javax.swing.JFileChooser();
        java.awt.Robot robot = new java.awt.Robot();
    }
}`
	if err := os.WriteFile(src, []byte(code), 0o644); err != nil {
		t.Fatal(err)
	}
	got := run(t, "", jc, "check", "--release", "21", src)
	if got.code == 0 {
		t.Fatalf("check unexpectedly succeeded:\n%s", got.out)
	}
	if !strings.Contains(got.out, "status: not supported") {
		t.Fatalf("stdout missing unsupported status:\n%s", got.out)
	}
	if !strings.Contains(got.out, "javax/swing/JFileChooser") ||
		!strings.Contains(got.out, "java/awt/Robot") {
		t.Fatalf("stdout missing unsupported dependencies:\n%s", got.out)
	}

	js := run(t, "", jc, "check", "--release", "21", "-json", src)
	if js.code == 0 {
		t.Fatalf("json check unexpectedly succeeded:\n%s", js.out)
	}
	var report struct {
		MainClass   string `json:"mainClass"`
		Supported   bool   `json:"supported"`
		Buildable   bool   `json:"buildable"`
		Unsupported []struct {
			Kind string `json:"kind"`
			Name string `json:"name"`
		} `json:"unsupportedDependencies"`
	}
	if err := json.Unmarshal([]byte(js.out), &report); err != nil {
		t.Fatalf("invalid JSON: %v\n%s", err, js.out)
	}
	if report.MainClass != "Unsupported" || report.Supported || report.Buildable {
		t.Fatalf("unexpected report: %+v", report)
	}
	foundRobot, foundFrame := false, false
	for _, d := range report.Unsupported {
		if strings.Contains(d.Name, "java/awt/Robot") {
			foundRobot = true
		}
		if strings.Contains(d.Name, "javax/swing/JFileChooser") {
			foundFrame = true
		}
	}
	if !foundRobot || !foundFrame {
		t.Fatalf("missing unsupported dependencies in report: %+v", report.Unsupported)
	}
}

// TestCheckP0Regressions covers the check/compiler blockers found by the
// popular-JAR compatibility pass: colliding lambda call sites, platform JDK
// namespaces, missing optional third-party classes and interface metadata.
func TestCheckP0Regressions(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()

	t.Run("lambda call sites", func(t *testing.T) {
		src := filepath.Join(tmp, "LambdaCallSites.java")
		if err := os.WriteFile(src, []byte(`import java.util.function.Supplier;
public class LambdaCallSites {
    static Runnable first() { return () -> {}; }
    static Supplier<String> second() { return () -> "ok"; }
    public static void main(String[] args) {
        first().run();
        System.out.println(second().get());
    }
}`), 0o644); err != nil {
			t.Fatal(err)
		}
		got := run(t, "", jc, "check", "--release", "8", src)
		if got.code != 0 || !strings.Contains(got.out, "status: fully supported") {
			t.Fatalf("check failed: code=%d stdout=%s stderr=%s", got.code, got.out, got.err)
		}
	})

	t.Run("interface metadata", func(t *testing.T) {
		src := filepath.Join(tmp, "ReflectReturn.java")
		if err := os.WriteFile(src, []byte(`import java.lang.reflect.ParameterizedType;
import java.lang.reflect.Type;
public class ReflectReturn {
    static final class P implements ParameterizedType {
        public Type[] getActualTypeArguments() { return new Type[0]; }
        public Type getRawType() { return P.class; }
        public Type getOwnerType() { return null; }
    }
    static Type make() { return new P(); }
    public static void main(String[] args) {
        System.out.println(make().getClass() == P.class);
    }
}`), 0o644); err != nil {
			t.Fatal(err)
		}
		got := run(t, "", jc, "check", "--release", "8", src)
		if got.code != 0 || !strings.Contains(got.out, "status: fully supported") {
			t.Fatalf("check failed: code=%d stdout=%s stderr=%s", got.code, got.out, got.err)
		}
	})

	t.Run("platform namespaces", func(t *testing.T) {
		src := filepath.Join(tmp, "PlatformNamespaces.java")
		if err := os.WriteFile(src, []byte(`import org.w3c.dom.Document;
import org.xml.sax.SAXException;
public class PlatformNamespaces {
    static Document doc;
    static SAXException err;
    public static void main(String[] args) {
        if (doc != null) doc.getDocumentElement();
        if (err != null) err.getMessage();
    }
}`), 0o644); err != nil {
			t.Fatal(err)
		}
		got := run(t, "", jc, "check", "--release", "8", "-json", src)
		if got.code != 0 {
			t.Fatalf("check exit = %d, want 0; stdout=%s stderr=%s", got.code, got.out, got.err)
		}
		if strings.Contains(got.err, "class not found") {
			t.Fatalf("platform namespace failed class loading: %s", got.err)
		}
		var report struct {
			Supported               bool     `json:"supported"`
			ApplicationDependencies []string `json:"applicationDependencies"`
			JDKDependencies         []string `json:"jdkDependencies"`
		}
		if err := json.Unmarshal([]byte(got.out), &report); err != nil {
			t.Fatalf("invalid JSON: %v\n%s", err, got.out)
		}
		if !report.Supported {
			t.Fatalf("platform namespace unexpectedly unsupported:\n%s", got.out)
		}
		var foundDoc, foundSax bool
		for _, dep := range report.JDKDependencies {
			if dep == "org/w3c/dom/Document" {
				foundDoc = true
			}
			if dep == "org/xml/sax/SAXException" {
				foundSax = true
			}
		}
		if !foundDoc || !foundSax {
			t.Fatalf("missing platform namespace dependencies:\n%s", got.out)
		}
		for _, dep := range report.ApplicationDependencies {
			if strings.HasPrefix(dep, "org/w3c/dom/") || strings.HasPrefix(dep, "org/xml/sax/") {
				t.Fatalf("platform namespace misclassified as application class: %s", dep)
			}
		}
	})

	t.Run("non-JDK javax classpath package", func(t *testing.T) {
		dir := filepath.Join(tmp, "javax-app")
		srcDir := filepath.Join(dir, "src")
		classes := filepath.Join(dir, "classes")
		pkgDir := filepath.Join(srcDir, "javax", "demo")
		if err := os.MkdirAll(pkgDir, 0o755); err != nil {
			t.Fatal(err)
		}
		if err := os.MkdirAll(classes, 0o755); err != nil {
			t.Fatal(err)
		}
		helperSrc := filepath.Join(pkgDir, "Helper.java")
		if err := os.WriteFile(helperSrc, []byte(`package javax.demo;
public class Helper {
    public static int answer() { return 42; }
}`), 0o644); err != nil {
			t.Fatal(err)
		}
		mainSrc := filepath.Join(srcDir, "Main.java")
		if err := os.WriteFile(mainSrc, []byte(`import javax.demo.Helper;
public class Main {
    public static void main(String[] args) {
        System.out.println(Helper.answer());
    }
}`), 0o644); err != nil {
			t.Fatal(err)
		}
		javac(t, "--release", "8", "-d", classes, helperSrc, mainSrc)

		got := run(t, "", jc, "check", "--release", "8", "-cp", classes, mainSrc)
		if got.code != 0 || !strings.Contains(got.out, "status: fully supported") {
			t.Fatalf("check failed: code=%d stdout=%s stderr=%s", got.code, got.out, got.err)
		}
		bin := filepath.Join(dir, "main")
		build := run(t, "", jc, "build", "--release", "8", "-cp", classes, "-o", bin, mainSrc)
		if build.code != 0 {
			t.Fatalf("build failed: code=%d stdout=%s stderr=%s", build.code, build.out, build.err)
		}
		runOut := run(t, "", bin)
		if runOut.code != 0 || runOut.out != "42\n" {
			t.Fatalf("run failed: code=%d stdout=%q stderr=%s", runOut.code, runOut.out, runOut.err)
		}
	})

	t.Run("missing third-party class", func(t *testing.T) {
		dir := filepath.Join(tmp, "missing")
		if err := os.MkdirAll(dir, 0o755); err != nil {
			t.Fatal(err)
		}
		mainSrc := filepath.Join(dir, "MissingMain.java")
		depSrc := filepath.Join(dir, "MissingDep.java")
		if err := os.WriteFile(mainSrc, []byte(`public class MissingMain {
    static MissingDep make() { return new MissingDep(); }
    public static void main(String[] args) { make().ping(); }
}`), 0o644); err != nil {
			t.Fatal(err)
		}
		if err := os.WriteFile(depSrc, []byte(`public class MissingDep { void ping() {} }`), 0o644); err != nil {
			t.Fatal(err)
		}
		javac(t, "--release", "8", "-d", dir, mainSrc, depSrc)
		if err := os.Remove(filepath.Join(dir, "MissingDep.class")); err != nil {
			t.Fatal(err)
		}
		got := run(t, "", jc, "check", "--release", "8", "-json", "-cp", dir, "-main", "MissingMain",
			filepath.Join(dir, "MissingMain.class"))
		if got.code != 1 {
			t.Fatalf("check exit = %d, want 1; stdout=%s stderr=%s", got.code, got.out, got.err)
		}
		var report struct {
			Supported   bool   `json:"supported"`
			Buildable   bool   `json:"buildable"`
			Error       string `json:"error"`
			Unsupported []struct {
				Kind string `json:"kind"`
				Name string `json:"name"`
			} `json:"unsupportedDependencies"`
		}
		if err := json.Unmarshal([]byte(got.out), &report); err != nil {
			t.Fatalf("invalid JSON: %v\n%s", err, got.out)
		}
		if report.Supported || report.Buildable || report.Error != "" {
			t.Fatalf("unexpected report: %+v", report)
		}
		found := false
		for _, d := range report.Unsupported {
			if d.Kind == "class" && d.Name == "MissingDep" {
				found = true
			}
		}
		if !found {
			t.Fatalf("missing dependency not reported: %+v", report.Unsupported)
		}
	})
}
