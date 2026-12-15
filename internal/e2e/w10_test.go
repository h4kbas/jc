package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestW10CallsAndBounds checks the W10 specialization output: classes whose
// concrete subtypes share one inherited implementation call it directly,
// polymorphic interface calls get an inline cache, and ascending array loops
// have their redundant bounds checks removed while unchecked accesses keep one.
func TestW10CallsAndBounds(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "Opt.java")
	if err := os.WriteFile(src, []byte(`interface I { int f(); }
class C1 implements I { public int f() { return 10; } }
class C2 implements I { public int f() { return 20; } }
abstract class Base { int shared() { return 7; } abstract int value(); }
class A extends Base { int value() { return 1; } }
class B extends Base { int value() { return 2; } }
public class Opt {
    static int poly(I x) { return x.f(); }
    static int cha(Base b) { return b.shared(); }
    static int sum(int[] a) {
        int s = 0;
        for (int i = 0; i < a.length; i++) s += a[i];
        return s;
    }
    static int oob(int[] a, int i) { return a[i]; }
    public static void main(String[] args) {
        I i1 = new C1(), i2 = new C2();
        int[] a = {1, 2, 3, 4};
        System.out.println(poly(i1) + "," + poly(i2) + "," +
            cha(new A()) + "," + cha(new B()) + "," + sum(a));
        try { oob(a, -1); } catch (ArrayIndexOutOfBoundsException e) { System.out.println("neg"); }
    }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "Opt")
	bin := filepath.Join(tmp, "opt")
	run(t, "", jc, "build", "-emit-ir", "-o", bin, src)
	got := run(t, "", bin)
	if got.out != want.out || got.code != want.code {
		t.Fatalf("run mismatch: got %q code %d, want %q code %d (%s)", got.out, got.code, want.out, want.code, got.err)
	}
	irBytes, err := os.ReadFile(bin + ".ll")
	if err != nil {
		t.Fatal(err)
	}
	ir := string(irBytes)
	funcBody := func(sym string) string {
		start := strings.Index(ir, "define i64 @"+sym+"(")
		if start < 0 {
			t.Fatalf("missing function %s in IR", sym)
		}
		rest := ir[start:]
		if end := strings.Index(rest[1:], "\ndefine "); end >= 0 {
			return rest[:end+1]
		}
		return rest
	}
	if !strings.Contains(ir, "call ptr @jc_ic_resolve") {
		t.Fatalf("interface call site has no inline cache resolver call")
	}
	if body := funcBody("M_Opt__cha___LBase__I"); !strings.Contains(body, "call i64 @M_Base__shared____I") {
		t.Fatalf("CHA call was not bound directly:\n%s", body)
	}
	if body := funcBody("M_Opt__sum___AI_I"); strings.Contains(body, "@jc_throw_index") {
		t.Fatalf("bounds check was not eliminated from sum loop:\n%s", body)
	}
	if body := funcBody("M_Opt__oob___AII_I"); !strings.Contains(body, "@jc_throw_index") {
		t.Fatalf("unchecked array access lost its bounds check:\n%s", body)
	}
}
