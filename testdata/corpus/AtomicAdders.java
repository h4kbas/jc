// AtomicAdders.java covers W2 atomic adders, accumulators, reference atomics
// and field updaters.
import java.util.concurrent.atomic.*;

public class AtomicAdders {
  static class Holder {
    volatile int i;
    volatile long l;
    volatile String s;
  }

  static class Bad {
    int x;
    static volatile int sx;
    volatile String notInt;
  }

  public static void main(String[] args) throws Exception {
    LongAdder la = new LongAdder();
    la.add(10); la.increment(); la.decrement(); la.add(-3);
    System.out.println("la=" + la.sum() + "," + la.intValue() + "," + la.longValue()
        + "," + la.floatValue() + "," + la.doubleValue() + "," + la.toString());
    long prev = la.sumThenReset();
    System.out.println("la2=" + prev + "," + la.sum());
    la.add(7); la.reset();
    System.out.println("la3=" + la.sum());

    DoubleAdder da = new DoubleAdder();
    da.add(1.5); da.add(2.25); da.add(-0.25);
    System.out.println("da=" + da.sum() + "," + da.doubleValue() + "," + da.floatValue()
        + "," + da.longValue() + "," + da.intValue() + "," + da.toString());
    double dp = da.sumThenReset();
    System.out.println("da2=" + dp + "," + da.sum());

    LongAccumulator lacc = new LongAccumulator((x, y) -> x + y, 5L);
    lacc.accumulate(3); lacc.accumulate(4);
    System.out.println("lacc=" + lacc.get() + "," + lacc.longValue() + "," + lacc.intValue()
        + "," + lacc.doubleValue() + "," + lacc.toString());
    long lp = lacc.getThenReset();
    System.out.println("lacc2=" + lp + "," + lacc.get());
    lacc.accumulate(9); lacc.reset();
    System.out.println("lacc3=" + lacc.get());
    LongAccumulator lmax = new LongAccumulator(Math::max, 0L);
    lmax.accumulate(3); lmax.accumulate(11); lmax.accumulate(7);
    System.out.println("lmax=" + lmax.get());

    DoubleAccumulator dacc = new DoubleAccumulator((x, y) -> x + y, 1.25);
    dacc.accumulate(2.5); dacc.accumulate(-0.75);
    System.out.println("dacc=" + dacc.get() + "," + dacc.doubleValue() + "," + dacc.floatValue()
        + "," + dacc.longValue() + "," + dacc.intValue() + "," + dacc.toString());
    double dpre = dacc.getThenReset();
    System.out.println("dacc2=" + dpre + "," + dacc.get());

    AtomicMarkableReference<String> amr = new AtomicMarkableReference<String>("a", false);
    boolean[] mark = new boolean[1];
    System.out.println("amr=" + amr.getReference() + "," + amr.get(mark) + "," + mark[0] + "," + amr.isMarked());
    amr.set("b", true);
    System.out.println("amr2=" + amr.get(mark) + "," + mark[0] + "," + amr.isMarked());
    System.out.println("amrcas=" + amr.compareAndSet("b", "c", true, false)
        + "," + amr.compareAndSet("b", "z", true, false)
        + "," + amr.getReference() + "," + amr.isMarked());
    System.out.println("amrmark=" + amr.attemptMark("c", true) + "," + amr.attemptMark("x", false)
        + "," + amr.isMarked());
    amr.weakCompareAndSet("c", "d", true, false);
    System.out.println("amr3=" + amr.get(mark) + "," + mark[0]);

    AtomicStampedReference<String> asr = new AtomicStampedReference<String>("x", 1);
    int[] stamp = new int[1];
    System.out.println("asr=" + asr.getReference() + "," + asr.get(stamp) + "," + stamp[0] + "," + asr.getStamp());
    asr.set("y", 2);
    System.out.println("asr2=" + asr.get(stamp) + "," + stamp[0] + "," + asr.getStamp());
    System.out.println("asrcas=" + asr.compareAndSet("y", "z", 2, 3)
        + "," + asr.compareAndSet("y", "q", 2, 4)
        + "," + asr.getReference() + "," + asr.getStamp());
    System.out.println("asrstamp=" + asr.attemptStamp("z", 9) + "," + asr.attemptStamp("q", 9)
        + "," + asr.getStamp());
    asr.weakCompareAndSet("z", "w", 9, 12);
    System.out.println("asr3=" + asr.get(stamp) + "," + stamp[0]);

    AtomicIntegerFieldUpdater<Holder> ui = AtomicIntegerFieldUpdater.newUpdater(Holder.class, "i");
    AtomicLongFieldUpdater<Holder> ul = AtomicLongFieldUpdater.newUpdater(Holder.class, "l");
    AtomicReferenceFieldUpdater<Holder, String> us = AtomicReferenceFieldUpdater.newUpdater(Holder.class, String.class, "s");
    Holder h = new Holder();
    ui.set(h, 4);
    System.out.println("ui=" + ui.get(h) + "," + ui.getAndIncrement(h) + "," + ui.incrementAndGet(h)
        + "," + ui.getAndAdd(h, 5) + "," + ui.addAndGet(h, 2) + "," + ui.getAndDecrement(h)
        + "," + ui.decrementAndGet(h) + "," + ui.getAndSet(h, 20) + "," + ui.get(h));
    System.out.println("uicas=" + ui.compareAndSet(h, 20, 21) + "," + ui.compareAndSet(h, 20, 22)
        + "," + ui.getAndUpdate(h, x -> x * 2) + "," + ui.updateAndGet(h, x -> x + 1)
        + "," + ui.getAndAccumulate(h, 5, (x, y) -> x + y) + "," + ui.accumulateAndGet(h, 10, (x, y) -> x * y)
        + "," + ui.get(h));
    ui.lazySet(h, 7);
    System.out.println("uilazy=" + ui.get(h));
    ul.set(h, 10000000000L);
    System.out.println("ul=" + ul.get(h) + "," + ul.getAndIncrement(h) + "," + ul.incrementAndGet(h)
        + "," + ul.getAndAdd(h, 5L) + "," + ul.addAndGet(h, 2L) + "," + ul.getAndSet(h, 30L)
        + "," + ul.compareAndSet(h, 30L, 31L) + "," + ul.getAndUpdate(h, x -> x * 3)
        + "," + ul.updateAndGet(h, x -> x + 1) + "," + ul.getAndAccumulate(h, 2L, (x, y) -> x + y)
        + "," + ul.accumulateAndGet(h, 4L, (x, y) -> x * y) + "," + ul.get(h));
    us.set(h, "hello");
    System.out.println("us=" + us.get(h) + "," + us.getAndSet(h, "world") + "," + us.get(h)
        + "," + us.compareAndSet(h, "world", "next") + "," + us.compareAndSet(h, "world", "no")
        + "," + us.getAndUpdate(h, x -> x + "!") + "," + us.get(h)
        + "," + us.updateAndGet(h, x -> x + "?") + "," + us.getAndAccumulate(h, "A", (x, y) -> x + y)
        + "," + us.accumulateAndGet(h, "B", (x, y) -> x + y) + "," + us.get(h));
    try { AtomicIntegerFieldUpdater.newUpdater(Holder.class, "l"); } catch (Throwable t) { System.out.println("badInt=" + t.getClass().getSimpleName()); }
    try { AtomicIntegerFieldUpdater.newUpdater(Bad.class, "x"); } catch (Throwable t) { System.out.println("nonVol=" + t.getClass().getSimpleName()); }
    try { AtomicIntegerFieldUpdater.newUpdater(Bad.class, "sx"); } catch (Throwable t) { System.out.println("static=" + t.getClass().getSimpleName()); }
    try { AtomicReferenceFieldUpdater.newUpdater(Holder.class, Integer.class, "s"); } catch (Throwable t) { System.out.println("refType=" + t.getClass().getSimpleName()); }
    try { AtomicReferenceFieldUpdater.newUpdater(Holder.class, null, "s"); } catch (Throwable t) { System.out.println("nullRefClass=" + t.getClass().getSimpleName()); }
    try { ui.get((Holder) null); } catch (Throwable t) { System.out.println("null=" + t.getClass().getSimpleName()); }
    try { us.set(h, "x"); } catch (Throwable t) { System.out.println("refOk=" + false); }
    System.out.println("done");
  }
}
