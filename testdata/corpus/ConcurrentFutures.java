import java.util.concurrent.CompletableFuture;
import java.util.concurrent.ConcurrentLinkedQueue;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.locks.Lock;
import java.util.concurrent.locks.ReadWriteLock;
import java.util.concurrent.locks.ReentrantReadWriteLock;

// ConcurrentFutures.java covers CompletableFuture chains, read/write locks and
// ConcurrentLinkedQueue.
public class ConcurrentFutures {
  public static void main(String[] a) throws Exception {
    CompletableFuture<Integer> f = CompletableFuture.supplyAsync(() -> 20 + 1);
    CompletableFuture<Integer> g = f.thenApply(v -> v * 2);
    System.out.println("apply=" + g.join() + " done=" + g.isDone());

    final AtomicInteger seen = new AtomicInteger();
    CompletableFuture<Integer> h = CompletableFuture.supplyAsync(() -> 5)
        .thenApply(v -> v + 1)
        .thenApply(v -> v * 10);
    h.thenAccept(v -> seen.set(v)).join();
    System.out.println("accept=" + h.join() + " seen=" + seen.get());

    CompletableFuture<String> done = CompletableFuture.completedFuture("ready");
    System.out.println("completed=" + done.join() + " " + done.isDone());

    ReadWriteLock rw = new ReentrantReadWriteLock();
    Lock read = rw.readLock();
    Lock write = rw.writeLock();
    int value = 0;
    write.lock();
    try {
      value = 42;
    } finally {
      write.unlock();
    }
    read.lock();
    try {
      System.out.println("read=" + value + " tryWrite=" + write.tryLock());
    } finally {
      read.unlock();
    }

    ConcurrentLinkedQueue<String> q = new ConcurrentLinkedQueue<String>();
    q.offer("a");
    q.add("b");
    System.out.println("clq=" + q.size() + " peek=" + q.peek() + " poll=" + q.poll()
        + " size=" + q.size() + " has=" + q.contains("b"));
    q.clear();
    System.out.println("empty=" + q.isEmpty());
  }
}
