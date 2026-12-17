import java.util.Map;
import java.util.concurrent.Callable;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.ForkJoinPool;
import java.util.concurrent.ForkJoinTask;
import java.util.concurrent.RecursiveAction;
import java.util.concurrent.RecursiveTask;
import java.util.concurrent.atomic.AtomicInteger;

// ForkJoinPool/commonPool/RecursiveTask/RecursiveAction and
// ConcurrentHashMap bulk forEach/search/reduce operations.
public class ForkJoinBulk {
  static class Sum extends RecursiveTask<Integer> {
    final int lo, hi;

    Sum(int lo, int hi) {
      this.lo = lo;
      this.hi = hi;
    }

    protected Integer compute() {
      if (hi - lo <= 4) {
        int s = 0;
        for (int i = lo; i < hi; i++) s += i;
        return s;
      }
      int mid = (lo + hi) >>> 1;
      Sum left = new Sum(lo, mid);
      Sum right = new Sum(mid, hi);
      left.fork();
      int r = right.compute();
      return left.join() + r;
    }
  }

  static class AllTasks extends RecursiveTask<Integer> {
    protected Integer compute() {
      Sum a = new Sum(1, 11);
      Sum b = new Sum(11, 21);
      invokeAll(a, b);
      return a.join() + b.join();
    }
  }

  static class AddAction extends RecursiveAction {
    final int[] data;
    final int lo, hi;

    AddAction(int[] data, int lo, int hi) {
      this.data = data;
      this.lo = lo;
      this.hi = hi;
    }

    protected void compute() {
      if (hi - lo <= 2) {
        for (int i = lo; i < hi; i++) data[i] = i + 1;
        return;
      }
      int mid = (lo + hi) >>> 1;
      AddAction left = new AddAction(data, lo, mid);
      AddAction right = new AddAction(data, mid, hi);
      invokeAll(left, right);
    }
  }

  static class Boom extends RecursiveTask<Integer> {
    protected Integer compute() {
      throw new IllegalStateException("boom");
    }
  }

  public static void main(String[] args) throws Exception {
    ForkJoinPool common = ForkJoinPool.commonPool();
    System.out.println("common=" + (common.getParallelism() > 0));
    System.out.println("sum=" + common.invoke(new Sum(1, 101)));
    System.out.println("all=" + new AllTasks().invoke());

    ForkJoinPool pool = new ForkJoinPool(2);
    System.out.println("poolParallelism=" + pool.getParallelism());
    System.out.println("invoke=" + pool.invoke(new Sum(1, 51)));
    ForkJoinTask<Integer> submitted = pool.submit(new Sum(1, 31));
    System.out.println("submit=" + submitted.join() + " done=" + submitted.isDone()
        + " normal=" + submitted.isCompletedNormally());
    ForkJoinTask<Integer> callable = pool.submit((Callable<Integer>) () -> 42);
    System.out.println("callable=" + callable.get());
    ForkJoinTask<Integer> runWith = pool.submit(() -> { }, 7);
    System.out.println("runWith=" + runWith.join());
    int[] data = new int[10];
    pool.invoke(new AddAction(data, 0, data.length));
    int total = 0;
    for (int x : data) total += x;
    System.out.println("action=" + total + "," + data[0] + "," + data[9]);
    try {
      pool.invoke(new Boom());
      System.out.println("boom=none");
    } catch (RuntimeException e) {
      System.out.println("boom=" + (e instanceof IllegalStateException));
    }
    pool.shutdown();
    System.out.println("shutdown=" + pool.isShutdown());

    ConcurrentHashMap<Integer, Integer> m = new ConcurrentHashMap<Integer, Integer>();
    for (int i = 1; i <= 5; i++) m.put(i, i * 10);
    System.out.println("reduce=" + m.reduce(1L, (k, v) -> k + v, (a, b) -> a + b));
    System.out.println("reduceKeys=" + m.reduceKeys(1L, k -> k * 2, (a, b) -> a + b)
        + "," + m.reduceKeys(1L, (a, b) -> a + b));
    System.out.println("reduceValues=" + m.reduceValues(1L, v -> v / 10, (a, b) -> a + b)
        + "," + m.reduceValues(1L, (a, b) -> a + b));
    System.out.println("reduceEntries="
        + m.reduceEntries(1L, e -> e.getKey() * e.getValue(), (a, b) -> a + b));
    Map.Entry<Integer, Integer> maxEntry = m.reduceEntries(1L,
        (a, b) -> a.getKey() > b.getKey() ? a : b);
    System.out.println("maxEntry=" + maxEntry.getKey() + ":" + maxEntry.getValue());

    final AtomicInteger[] sums = new AtomicInteger[] {new AtomicInteger(), new AtomicInteger(),
        new AtomicInteger(), new AtomicInteger(), new AtomicInteger()};
    m.forEach(1L, (k, v) -> sums[0].addAndGet(k));
    m.forEach(1L, (k, v) -> k * v, x -> sums[1].addAndGet(x));
    m.forEachKey(1L, k -> sums[2].addAndGet(k));
    m.forEachValue(1L, v -> sums[3].addAndGet(v));
    m.forEachValue(1L, v -> v / 10, v -> sums[4].addAndGet(v));
    System.out.println("forEach=" + sums[0].get() + "," + sums[1].get() + "," + sums[2].get() + ","
        + sums[3].get() + "," + sums[4].get());

    final AtomicInteger entrySums = new AtomicInteger();
    m.forEachEntry(1L, e -> entrySums.addAndGet(e.getKey() + e.getValue()));
    System.out.println("forEachEntry=" + entrySums.get());
    m.forEachEntry(1L, e -> e.getKey() * 100 + e.getValue(), entrySums::addAndGet);
    System.out.println("forEachEntryTransform=" + entrySums.get());

    System.out.println("search="
        + m.search(1L, (k, v) -> k == 3 ? "pair" : null) + ","
        + m.searchKeys(1L, k -> k == 4 ? "key" : null) + ","
        + m.searchValues(1L, v -> v == 30 ? "value" : null) + ","
        + m.searchEntries(1L, e -> e.getKey() == 5 ? "entry" : null));
    System.out.println("reduceTo="
        + m.reduceToInt(1L, (k, v) -> k + v, 0, (a, b) -> a + b) + ","
        + m.reduceValuesToLong(1L, v -> (long) v, 0L, (a, b) -> a + b) + ","
        + (m.reduceToDouble(1L, (k, v) -> v / 10.0, 0.0, (a, b) -> a + b) == 15.0));

    ConcurrentHashMap<Integer, Integer> empty = new ConcurrentHashMap<Integer, Integer>();
    System.out.println("empty=" + (empty.reduceValues(1L, (a, b) -> a + b) == null)
        + "," + (empty.searchValues(1L, v -> v) == null));
    System.out.println("done");
  }
}
