package e2e

import (
	"os"
	"path/filepath"
	"testing"
)

// TestReflectionProtectedAccess verifies the cross-package protected-member
// receiver rule for reflection and javac-compiled subclass callers.
func TestReflectionProtectedAccess(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	p1 := filepath.Join(tmp, "src", "p1")
	p2 := filepath.Join(tmp, "src", "p2")
	for _, dir := range []string{p1, p2} {
		if err := os.MkdirAll(dir, 0o755); err != nil {
			t.Fatal(err)
		}
	}
	aSrc := filepath.Join(p1, "A.java")
	if err := os.WriteFile(aSrc, []byte(`package p1;
public class A {
  protected int pf = 5;
  protected static int spf = 7;
  protected void pm() {}
  protected static void sm() {}
  protected A() {}
  public static A make() { return new A(); }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	bSrc := filepath.Join(p2, "B.java")
	if err := os.WriteFile(bSrc, []byte(`package p2;
import p1.A;
import java.lang.reflect.*;
public class B extends A {
  public static void main(String[] args) throws Exception {
    B b = new B();
    A a = A.make();
    Field f = A.class.getDeclaredField("pf");
    Method m = A.class.getDeclaredMethod("pm");
    System.out.println("fieldB=" + readField(f, b));
    System.out.println("fieldA=" + readField(f, a));
    System.out.println("methodB=" + call(m, b));
    System.out.println("methodA=" + call(m, a));
    Field sf = A.class.getDeclaredField("spf");
    Method sm = A.class.getDeclaredMethod("sm");
    System.out.println("staticField=" + readField(sf, a));
    System.out.println("staticMethod=" + call(sm, a));
    Constructor<?> ctor = A.class.getDeclaredConstructor();
    System.out.println("ctor=" + construct(ctor));
    m.setAccessible(true);
    System.out.println("accessibleA=" + call(m, a));
  }
  static String readField(Field f, Object target) {
    try { return "v=" + f.getInt(target); }
    catch (IllegalAccessException e) { return "denied"; }
    catch (Exception e) { return "other:" + e.getClass().getSimpleName(); }
  }
  static String call(Method m, Object target) {
    try { m.invoke(target); return "ok"; }
    catch (IllegalAccessException e) { return "denied"; }
    catch (Exception e) { return "other:" + e.getClass().getSimpleName(); }
  }
  static String construct(Constructor<?> c) {
    try { return "v=" + c.newInstance().getClass().getSimpleName(); }
    catch (IllegalAccessException e) { return "denied"; }
    catch (Exception e) { return "other:" + e.getClass().getSimpleName(); }
  }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "17", "-d", classes, aSrc, bSrc)
	want := run(t, "", "java", "-cp", classes, "p2.B")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "reflection-access")
	run(t, "", jc, "build", "-release", "17", "-cp", classes, "-o", bin, bSrc)
	got := run(t, "", bin)
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s\n--- jc ---\n%s\n--- jc stderr ---\n%s",
			want.out, got.out, got.err)
	}
	if got.code != want.code {
		t.Fatalf("exit code %d, want %d (stderr: %s)", got.code, want.code, got.err)
	}
}
