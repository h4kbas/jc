package compile

import (
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"testing"
)

// TestAllIfaceMethodsNilGuard verifies nil interface entries from malformed
// dependency graphs do not panic while collecting inherited methods.
func TestAllIfaceMethodsNilGuard(t *testing.T) {
	base := &ClassInfo{Name: "I", Methods: map[string]*MethodInfo{}}
	base.Methods["m()V"] = &MethodInfo{Owner: base, Name: "m", Desc: "()V"}
	ci := &ClassInfo{Name: "C", Ifaces: []*ClassInfo{nil, base}, Methods: map[string]*MethodInfo{}}
	got := allIfaceMethods(ci, map[string]bool{})
	if len(got) != 1 || got[0] == nil || got[0].Name != "m" {
		t.Fatalf("allIfaceMethods = %#v", got)
	}
	if allIfaceMethods(nil, map[string]bool{}) != nil {
		t.Fatal("allIfaceMethods(nil) returned methods")
	}
}

// TestLoadMissingInterfaceDiagnostic verifies World.Load reports an unresolved
// interface instead of leaving a nil entry in Ifaces.
func TestLoadMissingInterfaceDiagnostic(t *testing.T) {
	javac, err := exec.LookPath("javac")
	if err != nil {
		t.Skip("javac not installed")
	}
	tmp := t.TempDir()
	src := filepath.Join(tmp, "MissingIfaceImpl.java")
	if err := os.WriteFile(src, []byte(`interface MissingIface { void ping(); }
public class MissingIfaceImpl implements MissingIface {
    public void ping() {}
    public static void main(String[] args) {}
}
`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	if out, err := exec.Command(javac, "--release", "8", "-d", classes, src).CombinedOutput(); err != nil {
		t.Fatalf("javac: %v\n%s", err, out)
	}
	if err := os.Remove(filepath.Join(classes, "MissingIface.class")); err != nil {
		t.Fatal(err)
	}
	loader, err := NewLoader([]string{classes})
	if err != nil {
		t.Fatal(err)
	}
	w := NewWorld(loader)
	err = w.Load("MissingIfaceImpl")
	if err == nil {
		t.Fatal("Load succeeded with missing interface")
	}
	if !strings.Contains(err.Error(), "MissingIface") {
		t.Fatalf("Load error does not name missing interface: %v", err)
	}
}
