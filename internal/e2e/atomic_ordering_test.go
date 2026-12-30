package e2e

import (
	"os"
	"path/filepath"
	"testing"
)

// TestAtomicOrdering compares AtomicInteger/AtomicLong ordering methods and
// functional updates against HotSpot.
func TestAtomicOrdering(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "AtomicOrdering.java")
	if err := os.WriteFile(src, []byte(`import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicLong;

public class AtomicOrdering {
    public static void main(String[] args) {
        AtomicInteger ai = new AtomicInteger(10);
        System.out.println("i0=" + ai.get() + "," + ai.getPlain() + ","
                + ai.getOpaque() + "," + ai.getAcquire());
        ai.setPlain(11);
        System.out.println("i1=" + ai.get() + "," + ai.getPlain());
        ai.setOpaque(12);
        System.out.println("i2=" + ai.get() + "," + ai.getOpaque());
        ai.setRelease(13);
        System.out.println("i3=" + ai.get() + "," + ai.getAcquire());
        ai.lazySet(14);
        System.out.println("i4=" + ai.get());

        System.out.println("icas=" + ai.compareAndSet(14, 15) + ","
                + ai.compareAndSet(14, 99) + "," + ai.get() + ","
                + ai.weakCompareAndSet(15, 16) + ","
                + ai.weakCompareAndSetPlain(16, 17) + ","
                + ai.weakCompareAndSetVolatile(17, 18) + ","
                + ai.weakCompareAndSetAcquire(18, 19) + ","
                + ai.weakCompareAndSetRelease(19, 20) + "," + ai.get());
        System.out.println("icex=" + ai.compareAndExchange(20, 21) + ","
                + ai.compareAndExchange(20, 99) + ","
                + ai.compareAndExchangeAcquire(21, 22) + ","
                + ai.compareAndExchangeRelease(22, 23) + "," + ai.get());

        System.out.println("iadd=" + ai.getAndIncrement() + ","
                + ai.incrementAndGet() + "," + ai.getAndDecrement() + ","
                + ai.decrementAndGet() + "," + ai.getAndAdd(5) + ","
                + ai.addAndGet(-2) + "," + ai.get());
        System.out.println("iupd=" + ai.getAndUpdate(x -> x * 2) + ","
                + ai.updateAndGet(x -> x + 1) + ","
                + ai.getAndAccumulate(3, (x, y) -> x + y) + ","
                + ai.accumulateAndGet(4, (x, y) -> x * y) + "," + ai.get());

        AtomicInteger neg = new AtomicInteger(-5);
        System.out.println("ineg=" + neg.get() + "," + neg.longValue() + ","
                + neg.intValue() + "," + neg.floatValue() + ","
                + neg.doubleValue() + "," + neg + ","
                + neg.getAndAdd(-3) + "," + neg.addAndGet(1) + ","
                + neg.compareAndSet(-7, -8) + "," + neg.get() + ","
                + neg.toString());
        AtomicInteger ov = new AtomicInteger(Integer.MAX_VALUE);
        System.out.println("iov=" + ov.incrementAndGet() + "," + ov.longValue()
                + "," + ov.compareAndSet(Integer.MIN_VALUE, -3) + "," + ov.get());

        AtomicLong al = new AtomicLong(20L);
        System.out.println("l0=" + al.get() + "," + al.getPlain() + ","
                + al.getOpaque() + "," + al.getAcquire());
        al.setPlain(21L);
        System.out.println("l1=" + al.get() + "," + al.getPlain());
        al.setOpaque(22L);
        System.out.println("l2=" + al.get() + "," + al.getOpaque());
        al.setRelease(23L);
        System.out.println("l3=" + al.get() + "," + al.getAcquire());
        al.lazySet(24L);
        System.out.println("l4=" + al.get());

        System.out.println("lcas=" + al.compareAndSet(24L, 25L) + ","
                + al.compareAndSet(24L, 99L) + "," + al.get() + ","
                + al.weakCompareAndSet(25L, 26L) + ","
                + al.weakCompareAndSetPlain(26L, 27L) + ","
                + al.weakCompareAndSetVolatile(27L, 28L) + ","
                + al.weakCompareAndSetAcquire(28L, 29L) + ","
                + al.weakCompareAndSetRelease(29L, 30L) + "," + al.get());
        System.out.println("lcex=" + al.compareAndExchange(30L, 31L) + ","
                + al.compareAndExchange(30L, 99L) + ","
                + al.compareAndExchangeAcquire(31L, 32L) + ","
                + al.compareAndExchangeRelease(32L, 33L) + "," + al.get());

        System.out.println("ladd=" + al.getAndIncrement() + ","
                + al.incrementAndGet() + "," + al.getAndDecrement() + ","
                + al.decrementAndGet() + "," + al.getAndAdd(5L) + ","
                + al.addAndGet(-2L) + "," + al.get());
        System.out.println("lupd=" + al.getAndUpdate(x -> x * 2L) + ","
                + al.updateAndGet(x -> x + 1L) + ","
                + al.getAndAccumulate(3L, (x, y) -> x + y) + ","
                + al.accumulateAndGet(4L, (x, y) -> x * y) + "," + al.get());

        AtomicLong lneg = new AtomicLong(-5000000000L);
        System.out.println("lneg=" + lneg.get() + "," + lneg.intValue() + ","
                + lneg.longValue() + "," + lneg + ","
                + lneg.compareAndSet(-5000000000L, -6000000000L) + ","
                + lneg.getAndAdd(-1L) + "," + lneg.addAndGet(2L) + ","
                + lneg.get());
        AtomicLong lexact = new AtomicLong(-8L);
        System.out.println("lexact=" + lexact.floatValue() + ","
                + lexact.doubleValue());
    }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "17", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "AtomicOrdering")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "atomic-ordering")
	if r := run(t, "", jc, "build", "-release", "17", "-o", bin, src); r.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", r.err, r.out)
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
