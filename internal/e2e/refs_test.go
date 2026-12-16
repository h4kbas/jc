package e2e

import (
	"os"
	"path/filepath"
	"testing"
)

// TestReferencesAndFinalization checks WeakReference/SoftReference/
// PhantomReference, ReferenceQueue integration and finalize() support.
func TestReferencesAndFinalization(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "RefBasics.java")
	if err := os.WriteFile(src, []byte(`import java.lang.ref.*;

public class RefBasics {
    static int finalized = 0;
    static boolean finalizedBeforePhantom = false;
    static ReferenceQueue<Object> orderQueue;

    static class Finalized {
        final int id;
        Finalized(int id) { this.id = id; }
        protected void finalize() throws Throwable {
            finalized += id;
            if (orderQueue != null) finalizedBeforePhantom = true;
            super.finalize();
        }
    }

    static class InheritedFinalized extends Finalized {
        InheritedFinalized(int id) { super(id); }
    }

    static WeakReference<Object> makeWeak(ReferenceQueue<Object> q) {
        Object o = new Object();
        WeakReference<Object> r = new WeakReference<>(o, q);
        System.out.println("weak.before=" + (r.get() != null));
        return r;
    }

    static SoftReference<Object> makeSoft() {
        Object o = new Object();
        SoftReference<Object> r = new SoftReference<>(o);
        System.out.println("soft.before=" + (r.get() != null));
        return r;
    }

    static PhantomReference<Object> makePhantom(ReferenceQueue<Object> q) {
        Object o = new Object();
        PhantomReference<Object> r = new PhantomReference<>(o, q);
        System.out.println("phantom.get.before=" + (r.get() != null));
        return r;
    }

    static PhantomReference<Object> makeOrderedPhantom(ReferenceQueue<Object> q) {
        return new PhantomReference<>(new Finalized(7), q);
    }

    static WeakReference<Object> makeWeakFinalized(ReferenceQueue<Object> q) {
        return new WeakReference<>(new Finalized(42), q);
    }

    static void makeInherited() {
        InheritedFinalized inf = new InheritedFinalized(100);
    }

    static class Waiter extends Thread {
        final ReferenceQueue<Object> q;
        Reference<?> got;
        Waiter(ReferenceQueue<Object> q) { this.q = q; }
        public void run() {
            try { got = q.remove(5000); } catch (InterruptedException e) { }
        }
    }

    static class InheritedMaker extends Thread {
        public void run() { makeInherited(); }
    }

    public static void main(String[] args) throws Exception {
        ReferenceQueue<Object> q = new ReferenceQueue<>();
        WeakReference<Object> w = makeWeak(q);
        SoftReference<Object> s = makeSoft();
        ReferenceQueue<Object> pq = new ReferenceQueue<>();
        PhantomReference<Object> p = makePhantom(pq);
        ReferenceQueue<Object> orderQ = new ReferenceQueue<>();
        orderQueue = orderQ;
        PhantomReference<Object> op = makeOrderedPhantom(orderQ);
        ReferenceQueue<Object> fq = new ReferenceQueue<>();
        WeakReference<Object> fw = makeWeakFinalized(fq);
        ReferenceQueue<Object> wq = new ReferenceQueue<>();
        Waiter waiter = new Waiter(wq);
        WeakReference<Object> ww = makeWeak(wq);
        waiter.start();
        Thread.sleep(50);

        InheritedMaker maker = new InheritedMaker();
        maker.start();
        maker.join();
        for (int i = 0; i < 100; i++) {
            System.gc();
            System.runFinalization();
        }
        waiter.join();

        System.out.println("weak.after=" + (w.get() != null));
        System.out.println("weak.enqueued=" + w.isEnqueued());
        System.out.println("q.poll.weak=" + (q.poll() == w));
        System.out.println("q.poll.empty=" + (q.poll() == null));
        System.out.println("weak.enqueued.afterPoll=" + w.isEnqueued());
        System.out.println("soft.after=" + (s.get() != null) + " enqueued=" + s.isEnqueued());
        System.out.println("phantom.get.after=" + (p.get() != null));
        System.out.println("phantom.enqueued=" + p.isEnqueued());
        System.out.println("pq.poll.phantom=" + (pq.poll() == p));
        System.out.println("pq.poll.again=" + (pq.poll() == null));
        System.out.println("phantom.enqueued.afterPoll=" + p.isEnqueued());
        System.out.println("ordered.finalized=" + finalizedBeforePhantom + " enqueued=" + (orderQ.poll() == op));
        System.out.println("finalized=" + finalized);
        System.out.println("weak.finalized.enqueued=" + (fq.poll() == fw));
        System.out.println("remove.thread=" + (waiter.got == ww));
        System.out.println("remove.timeout=" + (new ReferenceQueue<Object>().remove(10) == null));

        Object keep = new Object();
        ReferenceQueue<Object> mq = new ReferenceQueue<>();
        WeakReference<Object> clearRef = new WeakReference<>(keep, mq);
        System.out.println("manual.get=" + (clearRef.get() == keep));
        clearRef.clear();
        System.out.println("manual.clear=" + (clearRef.get() == null) + " enqueued=" + clearRef.isEnqueued());
        WeakReference<Object> enqRef = new WeakReference<>(keep, mq);
        System.out.println("manual.enqueue=" + enqRef.enqueue() + " again=" + enqRef.enqueue());
        System.out.println("manual.poll=" + (mq.poll() == enqRef));
        System.out.println("manual.reenqueue=" + enqRef.enqueue());
        System.out.println("keep=" + (keep != null));
    }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	bin := filepath.Join(tmp, "refs")
	run(t, "", jc, "build", "-release", "8", "-cp", classes, "-o", bin, src)
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("exit %d: %s\n%s", got.code, got.err, got.out)
	}
	want := `weak.before=true
soft.before=true
phantom.get.before=false
weak.before=true
weak.after=false
weak.enqueued=true
q.poll.weak=true
q.poll.empty=true
weak.enqueued.afterPoll=false
soft.after=false enqueued=false
phantom.get.after=false
phantom.enqueued=true
pq.poll.phantom=true
pq.poll.again=true
phantom.enqueued.afterPoll=false
ordered.finalized=true enqueued=true
finalized=149
weak.finalized.enqueued=true
remove.thread=true
remove.timeout=true
manual.get=true
manual.clear=true enqueued=false
manual.enqueue=true again=false
manual.poll=true
manual.reenqueue=false
keep=true
`
	if got.out != want {
		t.Fatalf("stdout mismatch\n--- got ---\n%s--- want ---\n%s--- stderr ---\n%s", got.out, want, got.err)
	}
}
