// release: 21
// AtomicArrays.java covers AtomicIntegerArray/LongArray/ReferenceArray.
import java.util.concurrent.atomic.*;

public class AtomicArrays {
  public static void main(String[] args) throws Exception {
    AtomicIntegerArray ia = new AtomicIntegerArray(3);
    ia.set(1, 5);
    System.out.println("ia=" + ia + "," + ia.length() + "," + ia.getAndSet(1, 7)
        + "," + ia.compareAndSet(1, 7, 8) + "," + ia.getAndAdd(1, 2) + "," + ia.addAndGet(1, 3)
        + "," + ia.getAndIncrement(1) + "," + ia.incrementAndGet(1) + "," + ia.getAndDecrement(1)
        + "," + ia.decrementAndGet(1) + "," + ia.getAndUpdate(1, x -> x * 2)
        + "," + ia.updateAndGet(1, x -> x + 1) + "," + ia.getAndAccumulate(1, 5, (x, y) -> x + y)
        + "," + ia.accumulateAndGet(1, 2, (x, y) -> x * y) + "," + ia.compareAndExchange(1, 0, 1)
        + "," + ia.weakCompareAndSet(1, ia.get(1), 3) + "," + ia.get(1));
    int[] src = {3, 4, 5};
    AtomicIntegerArray ic = new AtomicIntegerArray(src);
    src[0] = 99;
    ic.lazySet(1, 40);
    System.out.println("ic=" + ic + "," + ic.getAcquire(0) + "," + src[0]);

    AtomicLongArray la = new AtomicLongArray(2);
    la.set(0, 10000000000L);
    System.out.println("la=" + la + "," + la.getAndAdd(0, 5L) + "," + la.addAndGet(0, 2L)
        + "," + la.getAndIncrement(0) + "," + la.incrementAndGet(0) + "," + la.getAndUpdate(0, x -> x * 3)
        + "," + la.updateAndGet(0, x -> x + 1) + "," + la.getAndAccumulate(0, 2L, (x, y) -> x + y)
        + "," + la.accumulateAndGet(0, 2L, (x, y) -> x * y) + "," + la.compareAndSet(0, la.get(0), 7L)
        + "," + la.compareAndExchange(0, 7L, 8L) + "," + la);

    AtomicReferenceArray<String> ra = new AtomicReferenceArray<String>(2);
    ra.set(0, "a");
    System.out.println("ra=" + ra + "," + ra.get(0) + "," + ra.getAndSet(0, "b")
        + "," + ra.compareAndSet(0, "b", "c") + "," + ra.getAndUpdate(0, x -> x + "!")
        + "," + ra.updateAndGet(0, x -> x + "?") + "," + ra.getAndAccumulate(0, "X", (x, y) -> x + y)
        + "," + ra.accumulateAndGet(0, "Y", (x, y) -> x + y) + "," + ra.get(0)
        + "," + ra.compareAndExchange(0, ra.get(0), "w") + "," + ra);
    String[] rsrc = {"m", "n"};
    AtomicReferenceArray<String> rc = new AtomicReferenceArray<String>(rsrc);
    rsrc[0] = "changed";
    rc.lazySet(1, "o");
    System.out.println("rc=" + rc + "," + rc.get(0) + "," + rsrc[0]);

    final AtomicIntegerArray ca = new AtomicIntegerArray(4);
    Thread[] ts = new Thread[4];
    for (int t = 0; t < ts.length; t++) {
      final int id = t;
      ts[t] = new Thread(new Runnable() { public void run() {
        for (int i = 0; i < 2000; i++) {
          ca.incrementAndGet(id);
          ca.addAndGet(id, 1);
        }
      }});
      ts[t].start();
    }
    for (Thread t : ts) t.join();
    int total = 0;
    for (int i = 0; i < ca.length(); i++) total += ca.get(i);
    System.out.println("conc=" + ca + "," + total);
    System.out.println("done");
  }
}
