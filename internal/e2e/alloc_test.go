package e2e

import (
	"os"
	"path/filepath"
	"testing"
)

// TestAllocationCache exercises the per-thread small-object allocator: object
// and array integrity across GC, weak references to an object that shares a
// size class with live objects, and finalization. Per-object collector
// semantics must be identical to the JVM.
func TestAllocationCache(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "Allocator.java")
	if err := os.WriteFile(src, []byte(`import java.lang.ref.*;

public class Allocator {
    static int finalized = 0;
    static Object[] keep;

    static class Payload {
        int a;
        long b;
        String s;
        Payload(int i) { a = i; b = (long)i * 31L; s = "p" + i; }
        long sum() { return a + b + s.length(); }
    }

    static class Fin {
        final int id;
        Fin(int id) { this.id = id; }
        protected void finalize() throws Throwable {
            finalized += id;
            super.finalize();
        }
    }

    static WeakReference<Object> weaklyKeptAlive() {
        keep = new Object[64];
        for (int i = 0; i < keep.length; i++) keep[i] = new Payload(1000 + i);
        Object target = new Payload(7);
        WeakReference<Object> r = new WeakReference<Object>(target);
        target = null;
        return r;
    }

    static class AllocWorker extends Thread {
        WeakReference<Object> ref;
        public void run() {
            ref = weaklyKeptAlive();
            Fin f = new Fin(42);
            f = null;
        }
    }

    public static void main(String[] args) throws Exception {
        long sum = 0;
        for (int i = 0; i < 200000; i++) {
            Payload p = new Payload(i);
            if ((i & 1023) == 0) sum += p.sum();
        }
        System.out.println("sum=" + sum);

        int[][] arrays = new int[16][];
        long[][] bigArrays = new long[4][];
        for (int i = 0; i < arrays.length; i++) {
            arrays[i] = new int[i * 7 + 1];
            for (int j = 0; j < arrays[i].length; j++) arrays[i][j] = i * 1000 + j;
        }
        for (int i = 0; i < bigArrays.length; i++) {
            bigArrays[i] = new long[i == 0 ? 200 : 8];
            for (int j = 0; j < bigArrays[i].length; j++) bigArrays[i][j] = (long)i * j;
        }
        System.gc();
        int checksum = 0;
        for (int i = 0; i < arrays.length; i++) {
            for (int j = 0; j < arrays[i].length; j++) checksum += arrays[i][j];
        }
        long bigChecksum = 0;
        for (int i = 0; i < bigArrays.length; i++) {
            for (int j = 0; j < bigArrays[i].length; j++) bigChecksum += bigArrays[i][j];
        }
        System.out.println("arrays=" + checksum + " big=" + bigChecksum);

        AllocWorker worker = new AllocWorker();
        worker.start();
        worker.join();
        WeakReference<Object> w = worker.ref;
        for (int i = 0; i < 8; i++) {
            System.gc();
            System.runFinalization();
        }
        System.out.println("keep=" + (keep[63] != null));
        System.out.println("weak=" + (w.get() != null));
        System.out.println("finalized=" + finalized);
    }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "Allocator")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "allocator")
	run(t, "", jc, "build", "-release", "8", "-cp", classes, "-o", bin, src)
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("jc run failed: exit %d: %s", got.code, got.err)
	}
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s--- jc ---\n%s--- stderr ---\n%s",
			want.out, got.out, got.err)
	}
}
