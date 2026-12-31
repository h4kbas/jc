package e2e

import (
	"os"
	"path/filepath"
	"testing"
)

// TestDirectLambdaMetafactory exercises explicit invokestatic
// LambdaMetafactory.metafactory call sites rather than the javac invokedynamic
// bootstrap path: captured arguments, SAM arguments, bindTo factories and
// bridge conversions must match HotSpot.
func TestDirectLambdaMetafactory(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	src := filepath.Join(tmp, "DirectMeta.java")
	if err := os.WriteFile(src, []byte(`import java.lang.invoke.*;

public class DirectMeta {
  interface Op { int apply(int x); }
  interface Maker { int get(); }
  interface Provider { Object get(); }

  static int add(int base, int x) { return base + x; }
  static int twice(int x) { return x * 2; }
  static String label(String s) { return "hi " + s; }

  public static void main(String[] args) throws Throwable {
    MethodHandles.Lookup lk = MethodHandles.lookup();
    MethodHandle addH = lk.findStatic(DirectMeta.class, "add",
        MethodType.methodType(int.class, int.class, int.class));
    CallSite addCs = LambdaMetafactory.metafactory(
        lk, "apply",
        MethodType.methodType(Op.class, int.class),
        MethodType.methodType(int.class, int.class),
        addH,
        MethodType.methodType(int.class, int.class));
    Op addOp = (Op) addCs.getTarget().invoke(10);
    System.out.println("add=" + addOp.apply(5));

    MethodHandle twiceH = lk.findStatic(DirectMeta.class, "twice",
        MethodType.methodType(int.class, int.class));
    CallSite twiceCs = LambdaMetafactory.metafactory(
        lk, "get",
        MethodType.methodType(Maker.class, int.class),
        MethodType.methodType(int.class),
        twiceH,
        MethodType.methodType(int.class));
    Maker maker = (Maker) MethodHandles.insertArguments(twiceCs.getTarget(), 0, 7).invoke();
    System.out.println("maker=" + maker.get());

    MethodHandle labelH = lk.findStatic(DirectMeta.class, "label",
        MethodType.methodType(String.class, String.class));
    CallSite labelCs = LambdaMetafactory.metafactory(
        lk, "get",
        MethodType.methodType(Provider.class, String.class),
        MethodType.methodType(Object.class),
        labelH,
        MethodType.methodType(String.class));
    Provider provider = (Provider) labelCs.getTarget().bindTo("jc").invoke();
    System.out.println("provider=" + provider.get());
  }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "DirectMeta")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "directmeta")
	if r := run(t, "", jc, "build", "-release", "8", "-o", bin, src); r.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", r.err, r.out)
	}
	got := run(t, "", bin)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("mismatch code got=%d want=%d\n--- java ---\n%s--- jc ---\n%s--- stderr ---\n%s",
			got.code, want.code, want.out, got.out, got.err)
	}
}
