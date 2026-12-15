package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestEscapeAnalysis checks that non-escaping allocations stay correct when
// lowered to stack storage and that escaping objects still use the GC heap.
func TestEscapeAnalysis(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "Escape.java")
	if err := os.WriteFile(src, []byte(`public class Escape {
    static class Box {
        int v;
        Box(int v) { this.v = v; }
        Box inc() { v++; return this; }
        int get() { return v; }
    }
    static class Holder {
        String s;
        int[] a;
        Holder(String s, int[] a) { this.s = s; this.a = a; }
    }
    static class Node {
        Box b;
        Node(Box b) { this.b = b; }
        int get() { return b.get(); }
    }
    static Box global;

    static Box make(int v) { return new Box(v); }
    static Box identity(Box b) { return b; }
    static void keep(Box b) { global = b; }
    static int mutate(Box b) { b.v += 5; return b.get(); }

    static int local() {
        Box b = new Box(7);
        return mutate(b);
    }
    static int fluentLocal() {
        Box b = new Box(2);
        return identity(b).inc().get();
    }
    static int loopFactory() {
        int s = 0;
        for (int i = 0; i < 100; i++) {
            s += make(i).get();
        }
        return s;
    }
    static int keepOld() {
        int s = 0;
        Box prev = null;
        for (int i = 1; i <= 5; i++) {
            Box cur = make(i);
            if (prev != null) s += prev.get();
            prev = cur;
        }
        return s + prev.get();
    }
    static int refsSurviveGC() {
        Holder h = new Holder("hello", new int[]{1, 2, 3});
        System.gc();
        return h.s.length() + h.a[2];
    }
    static boolean identityDistinct() {
        Box a = new Box(1);
        Box b = new Box(1);
        return a != b && a.equals(a) && a.getClass() == Box.class;
    }
    static int escapes() {
        Box b = new Box(3);
        keep(b);
        Box c = new Box(4);
        Node n = new Node(c);
        Box[] arr = new Box[]{new Box(5)};
        return b.get() + global.get() + n.get() + arr[0].get();
    }
    static Box returned() {
        Box b = new Box(9);
        return identity(b);
    }
    public static void main(String[] args) {
        System.out.println("local=" + local());
        System.out.println("fluent=" + fluentLocal());
        System.out.println("loop=" + loopFactory());
        System.out.println("keepOld=" + keepOld());
        System.out.println("gc=" + refsSurviveGC());
        System.out.println("distinct=" + identityDistinct());
        System.out.println("escapes=" + escapes());
        System.out.println("returned=" + returned().get());
    }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "Escape")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "escape")
	run(t, "", jc, "build", "-emit-ir", "-release", "8", "-cp", classes, "-o", bin, src)
	got := run(t, "", bin)
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s\n--- jc ---\n%s\n--- jc stderr ---\n%s",
			want.out, got.out, got.err)
	}
	if got.code != want.code {
		t.Fatalf("exit code %d, want %d (stderr: %s)", got.code, want.code, got.err)
	}

	// Verify the compiler actually lowered local allocations to stack storage
	// and specialized the factory return allocation, while an escaping object
	// still calls jc_alloc.
	ir, err := os.ReadFile(bin + ".ll")
	if err != nil {
		t.Fatalf("read IR: %v", err)
	}
	text := string(ir)
	funcBody := func(sym string) string {
		start := strings.Index(text, "define i64 @"+sym+"(")
		if start < 0 {
			t.Fatalf("missing function %s in IR", sym)
		}
		rest := text[start:]
		end := strings.Index(rest, "\n}\n")
		if end < 0 {
			t.Fatalf("unterminated function %s", sym)
		}
		return rest[:end]
	}
	localBody := funcBody("M_Escape__local____I")
	if strings.Contains(localBody, "@jc_alloc") {
		t.Fatalf("local() still calls jc_alloc:\n%s", localBody)
	}
	if !strings.Contains(localBody, "alloca [") {
		t.Fatalf("local() has no stack allocation:\n%s", localBody)
	}
	returnedBody := funcBody("M_Escape__returned____LEscape_Box_")
	if !strings.Contains(returnedBody, "@jc_alloc") {
		t.Fatalf("returned() should still allocate on the heap:\n%s", returnedBody)
	}
	if !strings.Contains(text, "$stk(") {
		t.Fatalf("no specialized factory clone emitted")
	}
}
