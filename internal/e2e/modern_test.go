package e2e

import (
	"os"
	"path/filepath"
	"testing"
)

// TestModernRelease compiles a release 17 program: text blocks, switch
// expressions, records as data carriers, lambdas and derived String
// concatenation (StringConcatFactory), then compares against the JVM.
func TestModernRelease(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "Modern.java")
	if err := os.WriteFile(src, []byte(`import java.util.function.IntUnaryOperator;

public class Modern {
    record Point(int x, int y) {
        int sum() { return x + y; }
    }

    interface Shape { int area(); }

    public static void main(String[] args) {
        String text = """
            alpha
            beta""";
        int code = 7;
        String kind = switch (code % 3) {
            case 0 -> "zero";
            case 1 -> "one";
            default -> "two";
        };
        var count = 3;
        Point p = new Point(2, 5);
        Shape box = () -> 6 * 6;
        IntUnaryOperator twice = v -> v * 2;
        System.out.println(text + "|" + kind + "|" + count);
        Point same = new Point(2, 5);
        Point other = new Point(3, 5);
        System.out.println("point=" + p.x() + "," + p.y() + " sum=" + p.sum());
        System.out.println("record=" + p + " same=" + p.equals(same) + " diff=" + p.equals(other)
                + " hash=" + (p.hashCode() == same.hashCode()));
        System.out.println("box=" + box.area() + " twice=" + twice.applyAsInt(21));
        System.out.println("concat=" + count + 'c' + true + 2.5d + 9L);
    }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "17", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "Modern")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "modern")
	run(t, "", jc, "build", "-release", "17", "-o", bin, src)
	got := run(t, "", bin)
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s\n--- jc ---\n%s\n--- jc stderr ---\n%s",
			want.out, got.out, got.err)
	}
	if got.code != want.code {
		t.Fatalf("exit code %d, want %d", got.code, want.code)
	}
}

// TestPrivateVirtualInvoke verifies invokevirtual calls to private methods,
// including same-class and nestmate calls, are lowered directly rather than
// requiring a vtable slot.
func TestPrivateVirtualInvoke(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "PrivateVirtual.java")
	if err := os.WriteFile(src, []byte(`public class PrivateVirtual {
    private int f(int x) { return x + 1; }
    static class Inner {
        int g(PrivateVirtual o) { return o.f(41); }
    }
    static class Sub extends PrivateVirtual {}
    public static void main(String[] args) {
        PrivateVirtual p = new PrivateVirtual();
        System.out.println("same=" + p.f(1));
        System.out.println("nest=" + new Inner().g(p));
        System.out.println("sub=" + (new Sub() instanceof PrivateVirtual));
    }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "17", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "PrivateVirtual")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "private-virtual")
	if r := run(t, "", jc, "build", "-release", "17", "-o", bin, src); r.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", r.err, r.out)
	}
	got := run(t, "", bin)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("private invokevirtual mismatch\n--- java (%d) ---\n%s--- jc (%d) ---\n%s--- stderr ---\n%s",
			want.code, want.out, got.code, got.out, got.err)
	}
}
