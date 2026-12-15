import java.util.concurrent.CyclicBarrier;
import java.util.concurrent.Semaphore;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.locks.Condition;
import java.util.concurrent.locks.Lock;
import java.util.concurrent.locks.ReentrantLock;

// SyncBasics.java covers Semaphore, CyclicBarrier (with a barrier action) and
// ReentrantLock.newCondition await/signalAll.
public class SyncBasics {
  public static void main(String[] a) throws Exception {
    final Semaphore sem = new Semaphore(2);
    final AtomicInteger inside = new AtomicInteger();
    final AtomicInteger maxInside = new AtomicInteger();
    Thread[] ts = new Thread[6];
    for (int i = 0; i < ts.length; i++) {
      ts[i] = new Thread(new Runnable() {
        public void run() {
          try {
            sem.acquire();
            int cur = inside.incrementAndGet();
            int prev;
            do {
              prev = maxInside.get();
            } while (cur > prev && !maxInside.compareAndSet(prev, cur));
            Thread.sleep(5);
            inside.decrementAndGet();
            sem.release();
          } catch (InterruptedException e) {
          }
        }
      });
    }
    for (Thread t : ts) t.start();
    for (Thread t : ts) t.join();
    System.out.println("sem max=" + maxInside.get() + " permits=" + sem.availablePermits()
        + " inside=" + inside.get());

    final CyclicBarrier barrier = new CyclicBarrier(3, new Runnable() {
      public void run() {
        System.out.println("barrier trip");
      }
    });
    final AtomicInteger passed = new AtomicInteger();
    Thread[] bt = new Thread[3];
    for (int i = 0; i < bt.length; i++) {
      bt[i] = new Thread(new Runnable() {
        public void run() {
          try {
            barrier.await();
            passed.incrementAndGet();
          } catch (Exception e) {
          }
        }
      });
    }
    for (Thread t : bt) t.start();
    for (Thread t : bt) t.join();
    System.out.println("barrier parties=" + barrier.getParties() + " passed=" + passed.get()
        + " waiting=" + barrier.getNumberWaiting());

    final ReentrantLock lock = new ReentrantLock();
    final Condition ready = lock.newCondition();
    final int[] slot = new int[1];
    Thread consumer = new Thread(new Runnable() {
      public void run() {
        lock.lock();
        try {
          while (slot[0] == 0) ready.await();
          System.out.println("consumed=" + slot[0]);
        } catch (InterruptedException e) {
        } finally {
          lock.unlock();
        }
      }
    });
    consumer.start();
    Thread.sleep(20);
    lock.lock();
    try {
      slot[0] = 77;
      ready.signalAll();
    } finally {
      lock.unlock();
    }
    consumer.join();
    System.out.println("done");
  }
}
