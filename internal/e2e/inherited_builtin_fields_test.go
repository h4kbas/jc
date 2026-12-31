package e2e

import (
	"os"
	"path/filepath"
	"testing"
)

func TestInheritedBuiltinFields(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "InheritedFields.java")
	if err := os.WriteFile(src, []byte(`import java.io.ByteArrayOutputStream;
import java.util.AbstractList;

public class InheritedFields {
    static class MiniList extends AbstractList<String> {
        private final String[] items;
        MiniList(String[] items) { this.items = items; }
        public String get(int i) { return items[i]; }
        public int size() { return items.length; }
        void bump() { modCount++; }
        int mods() { return modCount; }
    }

    static class Rewindable extends ByteArrayOutputStream {
        private final int bias;
        private int saved;
        Rewindable(int bias) { this.bias = bias; saved = -1; }
        void snapshot() { saved = count; }
        int countNow() { return count; }
        int show() { return count * 10 + bias + saved; }
    }

    public static void main(String[] args) throws Exception {
        MiniList l = new MiniList(new String[]{"a", "b", "c"});
        l.bump();
        l.bump();
        System.out.println(l.size() + ":" + l.get(1) + ":" + l.mods());

        Rewindable r = new Rewindable(5);
        r.write('x');
        r.write('y');
        r.write('z');
        r.snapshot();
        System.out.println(r.size() + ":" + r.countNow() + ":" + r.show());
        r.reset();
        System.out.println(r.size() + ":" + r.countNow() + ":" + r.show());
        r.write(new byte[]{'o', 'k'});
        System.out.println(r.toString() + ":" + r.countNow() + ":" + r.show());
    }
}
`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "17", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "InheritedFields")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "inherited-fields")
	if r := run(t, "", jc, "build", "-release", "17", "-o", bin, src); r.code != 0 {
		t.Fatalf("jc build failed: %s", r.err)
	}
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("jc run failed: exit %d: %s", got.code, got.err)
	}
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s--- jc ---\n%s--- stderr ---\n%s",
			want.out, got.out, got.err)
	}
}
