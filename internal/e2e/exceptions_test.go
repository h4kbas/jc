package e2e

import (
	"fmt"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestExceptionFinalizerSemantics checks that exceptions thrown by finalize()
// are discarded, failed finalization still allows resurrection, and a
// resurrected object is not finalized twice.
func TestExceptionFinalizerSemantics(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "FinalizerConformance.java")
	if err := os.WriteFile(src, []byte(`public class FinalizerConformance {
  static volatile int count = 0;
  static volatile int used = 0;
  static volatile Object resurrected;
  static class Bad {
    final int id;
    Bad(int id) { this.id = id; }
    protected void finalize() throws Throwable {
      synchronized (FinalizerConformance.class) {
        count++;
        if (id == 1) { used++; throw new RuntimeException("fin-bad"); }
        if (id == 2) { used++; resurrected = this; }
        if (id == 3) {
          used++;
          try { throw new Error("err"); } finally { used += 10; }
        }
      }
      super.finalize();
    }
  }
  static class Maker extends Thread {
    public void run() { new Bad(1); new Bad(2); new Bad(3); }
  }
  public static void main(String[] args) throws Exception {
    // Allocate on a worker thread so its stack is gone before collection;
    // conservative stack scanning on the main thread can otherwise retain
    // one of the objects and make finalization timing nondeterministic.
    Maker maker = new Maker();
    maker.start();
    maker.join();
    for (int i = 0; i < 100; i++) { System.gc(); System.runFinalization(); }
    System.out.println("count=" + count + " used=" + used + " res=" + (resurrected != null));
    if (resurrected != null) {
      int c = count;
      resurrected = null;
      for (int i = 0; i < 100; i++) { System.gc(); System.runFinalization(); }
      System.out.println("again=" + (count - c));
    }
    System.out.println("done");
  }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "FinalizerConformance")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "finalizer")
	run(t, "", jc, "build", "-release", "8", "-cp", classes, "-main", "FinalizerConformance", "-o", bin, src)
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("jc exit %d: %s", got.code, got.err)
	}
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s--- jc ---\n%s--- jc stderr ---\n%s",
			want.out, got.out, got.err)
	}
}

// TestExceptionHugeTable builds a method with well over a thousand exception
// table entries (try/catch/finally plus multi-catch) and compares HotSpot and
// jc results.
func TestExceptionHugeTable(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	var b strings.Builder
	const n = 400
	b.WriteString("public class HugeExceptionTable {\n")
	b.WriteString("  interface I1 {} interface I2 {}\n")
	b.WriteString("  static class E1 extends Exception implements I1 {}\n")
	b.WriteString("  static class E2 extends Exception implements I2 {}\n")
	b.WriteString("  static int f(int x) {\n    int s = 0;\n")
	for i := 0; i < n; i++ {
		fmt.Fprintf(&b, "    try { s += %d; if (x == %d) throw new RuntimeException(\"r%d\"); }\n", i%7, i, i)
		b.WriteString("    catch (RuntimeException e) { s += 11; }\n")
		b.WriteString("    finally { s += 1; }\n")
	}
	b.WriteString("    return s;\n  }\n")
	b.WriteString("  static int multi(int k) {\n")
	b.WriteString("    try { if (k == 0) throw new E1(); if (k == 1) throw new E2(); return 1; }\n")
	b.WriteString("    catch (E1 | E2 e) { return 2; }\n")
	b.WriteString("    finally { }\n  }\n")
	b.WriteString("  public static void main(String[] a) {\n")
	b.WriteString("    int total = 0;\n")
	b.WriteString("    for (int i = 0; i < 5; i++) total += f(i);\n")
	b.WriteString("    System.out.println(\"total=\" + total + \" multi=\" + multi(0) + \",\" + multi(1) + \",\" + multi(2));\n")
	b.WriteString("  }\n}\n")
	src := filepath.Join(tmp, "HugeExceptionTable.java")
	if err := os.WriteFile(src, []byte(b.String()), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "HugeExceptionTable")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "huge")
	run(t, "", jc, "build", "-release", "8", "-cp", classes, "-main", "HugeExceptionTable", "-o", bin, src)
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("jc exit %d: %s", got.code, got.err)
	}
	if got.out != want.out {
		t.Fatalf("stdout mismatch: java=%q jc=%q stderr=%s", want.out, got.out, got.err)
	}
}
