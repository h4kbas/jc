import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicLong;
import java.util.concurrent.atomic.AtomicReference;
import java.util.concurrent.locks.ReentrantLock;

// ConcurrentBreadth.java covers atomics, ReentrantLock, ThreadLocal,
// TimeUnit, ConcurrentHashMap and the timed future/latch variants.
public class ConcurrentBreadth {
  public static void main(String[] a) throws Exception {
    AtomicInteger ai = new AtomicInteger(5);
    System.out.println("ai=" + ai.get() + "," + ai.incrementAndGet() + "," + ai.addAndGet(10)
        + "," + ai.compareAndSet(16, 99) + "," + ai.get() + "," + ai.getAndSet(1) + "," + ai.get());
    AtomicLong al = new AtomicLong(10000000000L);
    System.out.println("al=" + al.addAndGet(5) + "," + al.longValue());
    AtomicBoolean ab = new AtomicBoolean(false);
    System.out.println("ab=" + ab.get() + "," + ab.compareAndSet(false, true) + "," + ab.get());
    AtomicReference<String> ar = new AtomicReference<String>("a");
    System.out.println("ar=" + ar.get() + "," + ar.compareAndSet("a", "b") + "," + ar.get());

    final ReentrantLock lock = new ReentrantLock();
    lock.lock();
    try {
      System.out.println("held=" + lock.isHeldByCurrentThread() + " try=" + lock.tryLock());
      lock.unlock();
    } finally {
      lock.unlock();
    }
    System.out.println("released=" + lock.isHeldByCurrentThread());

    ThreadLocal<Integer> tl = ThreadLocal.withInitial(() -> 7);
    System.out.println("tl=" + tl.get());
    tl.set(9);
    System.out.println("tl2=" + tl.get());
    tl.remove();
    System.out.println("tl3=" + tl.get());

    System.out.println("unit=" + TimeUnit.SECONDS.toMillis(2) + "," + TimeUnit.MINUTES.toMillis(1)
        + "," + TimeUnit.MILLISECONDS.toMillis(5));

    ConcurrentHashMap<String, Integer> chm = new ConcurrentHashMap<String, Integer>();
    chm.put("a", 1);
    chm.putIfAbsent("a", 2);
    chm.putIfAbsent("b", 3);
    System.out.println("chm=" + chm.size() + "," + chm.get("a") + "," + chm.containsKey("b")
        + "," + chm.remove("a") + "," + chm.size());

    ExecutorService pool = Executors.newFixedThreadPool(2);
    Future<Integer> f = pool.submit(() -> 40 + 2);
    System.out.println("future=" + f.get(1, TimeUnit.SECONDS));
    final CountDownLatch latch = new CountDownLatch(4);
    final AtomicInteger hits = new AtomicInteger();
    for (int i = 0; i < 4; i++) {
      pool.execute(() -> { hits.incrementAndGet(); latch.countDown(); });
    }
    latch.await(1, TimeUnit.SECONDS);
    System.out.println("atomicHits=" + hits.get());
    pool.shutdown();
  }
}
