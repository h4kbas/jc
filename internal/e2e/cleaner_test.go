package e2e

import (
	"os"
	"path/filepath"
	"testing"
)

// TestCleaner checks Cleaner.create/register, automatic cleanup after the
// referent becomes unreachable, and idempotent manual Cleanable.clean().
func TestCleaner(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "CleanerBasics.java")
	if err := os.WriteFile(src, []byte(`import java.lang.ref.*;

public class CleanerBasics {
    static volatile int cleaned = 0;
    static class Res {
        final int id;
        Res(int id) { this.id = id; }
    }
    static Res register(Cleaner c, int id) {
        Res r = new Res(id);
        c.register(r, () -> cleaned += id);
        return r;
    }
    static class Maker extends Thread {
        final Cleaner c;
        Maker(Cleaner c) { this.c = c; }
        public void run() {
            register(c, 1);
            register(c, 2);
        }
    }
    public static void main(String[] args) throws Exception {
        Cleaner c = Cleaner.create();
        Maker m = new Maker(c);
        m.start();
        m.join();
        for (int i = 0; i < 200 && cleaned != 3; i++) {
            System.gc();
            Thread.sleep(10);
        }
        System.out.println("auto=" + cleaned);
        Res r = new Res(10);
        Cleaner.Cleanable cl = c.register(r, () -> cleaned += 10);
        cl.clean();
        cl.clean();
        r = null;
        System.out.println("manual=" + cleaned);
        Cleaner c2 = Cleaner.create();
        System.out.println("create=" + (c2 != null));
    }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "17", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "CleanerBasics")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "cleaner")
	built := run(t, "", jc, "build", "-release", "17", "-cp", classes, "-o", bin, src)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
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
