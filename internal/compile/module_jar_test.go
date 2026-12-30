package compile

import (
	"archive/zip"
	"os"
	"os/exec"
	"path/filepath"
	"testing"
)

func TestScanJarMultiReleaseModuleInfo(t *testing.T) {
	javac, err := exec.LookPath("javac")
	if err != nil {
		t.Skip("javac not installed")
	}
	tmp := t.TempDir()
	src := filepath.Join(tmp, "src")
	if err := os.MkdirAll(filepath.Join(src, "demo"), 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(src, "module-info.java"), []byte("module demo.mod { exports demo; }\n"), 0o644); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(src, "demo", "Demo.java"), []byte("package demo; public class Demo {}\n"), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	if out, err := exec.Command(javac, "--release", "9", "-d", classes,
		filepath.Join(src, "module-info.java"), filepath.Join(src, "demo", "Demo.java")).CombinedOutput(); err != nil {
		t.Fatalf("javac: %v\n%s", err, out)
	}
	jarPath := filepath.Join(tmp, "mr.jar")
	zf, err := os.Create(jarPath)
	if err != nil {
		t.Fatal(err)
	}
	zw := zip.NewWriter(zf)
	write := func(name, path string) {
		data, err := os.ReadFile(path)
		if err != nil {
			t.Fatal(err)
		}
		w, err := zw.Create(name)
		if err != nil {
			t.Fatal(err)
		}
		if _, err := w.Write(data); err != nil {
			t.Fatal(err)
		}
	}
	if err := os.WriteFile(filepath.Join(tmp, "MANIFEST.MF"), []byte("Manifest-Version: 1.0\nMulti-Release: true\n"), 0o644); err != nil {
		t.Fatal(err)
	}
	write("META-INF/MANIFEST.MF", filepath.Join(tmp, "MANIFEST.MF"))
	write("META-INF/versions/9/module-info.class", filepath.Join(classes, "module-info.class"))
	write("demo/Demo.class", filepath.Join(classes, "demo", "Demo.class"))
	if err := zw.Close(); err != nil {
		t.Fatal(err)
	}
	if err := zf.Close(); err != nil {
		t.Fatal(err)
	}
	zr, err := zip.OpenReader(jarPath)
	if err != nil {
		t.Fatal(err)
	}
	defer zr.Close()
	_, _, mod, _ := scanJarClasses(zr)
	if mod == nil || dottedModule(mod.Name) != "demo.mod" {
		t.Fatalf("multi-release module-info not parsed: %+v", mod)
	}
}
