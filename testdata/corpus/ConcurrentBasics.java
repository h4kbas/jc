import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.Callable;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;

// ConcurrentBasics.java covers the java.util.concurrent subset: fixed and
// single-thread executors, Callable/Future results, Runnable execution and a
// CountDownLatch for completion.
public class ConcurrentBasics {
  public static void main(String[] a) throws Exception {
    ExecutorService pool = Executors.newFixedThreadPool(3);
    List<Future<Integer>> futures = new ArrayList<Future<Integer>>();
    for (int i = 1; i <= 5; i++) {
      final int v = i;
      futures.add(pool.submit(new Callable<Integer>() {
        public Integer call() { return v * v; }
      }));
    }
    int sum = 0;
    for (int i = 0; i < futures.size(); i++) sum += futures.get(i).get();
    System.out.println("sum=" + sum + " done=" + futures.get(0).isDone());

    final CountDownLatch latch = new CountDownLatch(3);
    final int[] hits = new int[1];
    for (int i = 0; i < 3; i++) {
      pool.execute(new Runnable() {
        public void run() {
          synchronized (hits) { hits[0]++; }
          latch.countDown();
        }
      });
    }
    latch.await();
    System.out.println("hits=" + hits[0] + " latch=" + latch.getCount());

    ExecutorService single = Executors.newSingleThreadExecutor();
    Future<String> f = single.submit(new Callable<String>() {
      public String call() { return "hello"; }
    });
    System.out.println("single=" + f.get());
    single.shutdown();
    pool.shutdown();
    System.out.println("shutdown=" + pool.isShutdown());
  }
}
