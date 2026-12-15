package e2e

import (
	"os"
	"path/filepath"
	"testing"
)

// TestThreadGCStress runs allocating threads repeatedly so that the collector
// has to scan registered thread stacks while other threads mutate the heap.
func TestThreadGCStress(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "Stress.java")
	if err := os.WriteFile(src, []byte(`public class Stress {
    static final int THREADS = 8;
    static final int ROUNDS = 20000;
    static final long[] results = new long[THREADS];

    static class Worker extends Thread {
        final int id;
        Worker(int id) { this.id = id; }
        public void run() {
            long sum = 0;
            for (int i = 0; i < ROUNDS; i++) {
                String s = "t" + id + ":" + i + ":" + (i * 31);
                sum += s.length();
            }
            results[id] = sum;
        }
    }

    public static void main(String[] args) throws Exception {
        for (int round = 0; round < 3; round++) {
            Worker[] ws = new Worker[THREADS];
            for (int i = 0; i < THREADS; i++) ws[i] = new Worker(i);
            for (int i = 0; i < THREADS; i++) ws[i].start();
            for (int i = 0; i < THREADS; i++) ws[i].join();
        }
        long total = 0;
        for (int i = 0; i < THREADS; i++) total += results[i];
        System.out.println("total=" + total);
    }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "Stress")
	bin := filepath.Join(tmp, "stress")
	run(t, "", jc, "build", "-o", bin, src)
	for i := 0; i < 3; i++ {
		got := run(t, "", bin)
		if got.code != 0 {
			t.Fatalf("run %d: exit %d: %s", i, got.code, got.err)
		}
		if got.out != want.out {
			t.Fatalf("run %d: stdout %q, want %q", i, got.out, want.out)
		}
	}
}

// TestMonitors checks that synchronized blocks, synchronized methods and
// wait/notify produce the exact shared-state total.
func TestMonitors(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "Monitors.java")
	if err := os.WriteFile(src, []byte(`public class Monitors {
    static int blockCount;
    static int methodCount;
    static final Object lock = new Object();
    static int ready;

    static synchronized void incMethod() { methodCount++; }

    static class Worker extends Thread {
        final int n;
        Worker(int n) { this.n = n; }
        public void run() {
            for (int i = 0; i < n; i++) {
                synchronized (lock) { blockCount++; }
                incMethod();
            }
            synchronized (lock) {
                ready++;
                lock.notifyAll();
            }
        }
    }

    public static void main(String[] args) throws Exception {
        Thread[] ts = new Thread[6];
        for (int i = 0; i < ts.length; i++) ts[i] = new Worker(500);
        for (Thread t : ts) t.start();
        synchronized (lock) {
            while (ready < ts.length) lock.wait();
        }
        for (Thread t : ts) t.join();
        System.out.println("block=" + blockCount + " method=" + methodCount + " ready=" + ready);
    }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "Monitors")
	bin := filepath.Join(tmp, "monitors")
	run(t, "", jc, "build", "-o", bin, src)
	for i := 0; i < 5; i++ {
		got := run(t, "", bin)
		if got.out != want.out {
			t.Fatalf("run %d: stdout %q, want %q (stderr %s)", i, got.out, want.out, got.err)
		}
	}
}
