// release: 21
// preview: true
import java.time.Instant;
import java.util.concurrent.Callable;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.ExecutionException;
import java.util.concurrent.StructuredTaskScope;
import java.util.concurrent.ThreadFactory;
import java.util.concurrent.TimeoutException;

// StructuredConcurrency.java covers the Java 21 preview StructuredTaskScope
// API: ShutdownOnFailure/ShutdownOnSuccess, base scope, subtask state/get/
// exception/task, joinUntil timeouts, custom scopes and ThreadFactory,
// nested scopes and implicit close.
public class StructuredConcurrency {
  static void sleep(long ms) {
    try {
      Thread.sleep(ms);
    } catch (InterruptedException e) {
    }
  }

  static class MyScope<T> extends StructuredTaskScope<T> {
    private int completed;
    protected void handleComplete(Subtask<? extends T> subtask) {
      synchronized (this) {
        completed++;
      }
    }
    synchronized int count() {
      return completed;
    }
  }

  public static void main(String[] args) throws Exception {
    try (var sc = new StructuredTaskScope.ShutdownOnFailure()) {
      var a = sc.fork(() -> {
        Thread t = Thread.currentThread();
        return t.isVirtual() + ":" + t.isDaemon() + ":" + t.getName();
      });
      var b = sc.fork(() -> 21 * 2);
      sc.join();
      System.out.println("fail-ok=" + a.state() + "," + b.state() + "|" + a.get() + "|" + b.get()
          + "|" + sc.exception().isPresent());
      sc.throwIfFailed();
      System.out.println("fail-ok-throw=none");
    }

    try (var sc = new StructuredTaskScope.ShutdownOnFailure()) {
      var slow = sc.fork(() -> { sleep(200); return "slow"; });
      var bad = sc.fork(() -> { sleep(20); throw new IllegalStateException("boom"); });
      sc.join();
      System.out.println("fail=" + slow.state() + "," + bad.state() + "|" + sc.exception().get().getMessage());
      try {
        sc.throwIfFailed();
      } catch (ExecutionException e) {
        System.out.println("fail-cause=" + e.getCause().getClass().getSimpleName() + ":" + e.getCause().getMessage());
      }
      try {
        sc.throwIfFailed(t -> new IllegalArgumentException("wrapped:" + t.getMessage()));
      } catch (IllegalArgumentException e) {
        System.out.println("fail-mapped=" + e.getMessage());
      }
    }

    try (var sc = new StructuredTaskScope.ShutdownOnSuccess<String>()) {
      var slow = sc.fork(() -> { sleep(200); return "slow"; });
      var fast = sc.fork(() -> { sleep(20); return "fast"; });
      sc.join();
      System.out.println("success=" + sc.result() + "|" + slow.state() + "," + fast.state());
    }

    try (var sc = new StructuredTaskScope.ShutdownOnSuccess<String>()) {
      var b1 = sc.fork(() -> { throw new RuntimeException("e1"); });
      var b2 = sc.fork(() -> { sleep(10); throw new IllegalArgumentException("e2"); });
      sc.join();
      System.out.println("allfail=" + b1.state() + "," + b2.state());
      try {
        sc.result();
      } catch (ExecutionException e) {
        System.out.println("allfail-result=" + e.getCause().getClass().getSimpleName() + ":" + e.getCause().getMessage());
      }
    }

    try (var sc = new StructuredTaskScope<String>("named", Thread.ofVirtual().factory())) {
      CountDownLatch started = new CountDownLatch(1);
      CountDownLatch release = new CountDownLatch(1);
      Callable<String> task = () -> {
        started.countDown();
        release.await();
        return "base";
      };
      var f = sc.fork(task);
      started.await();
      System.out.println("base-pre=" + sc.isShutdown() + ":" + f.state() + ":" + (f.task() == task));
      release.countDown();
      sc.join();
      System.out.println("base-post=" + sc.isShutdown() + ":" + sc.toString() + ":" + f.state() + ":" + f.get());
    }

    try (var sc = new StructuredTaskScope.ShutdownOnSuccess<String>()) {
      sc.fork(() -> { sleep(5000); return "late"; });
      try {
        sc.joinUntil(Instant.now().plusMillis(30));
        System.out.println("timeout=no");
      } catch (TimeoutException e) {
        System.out.println("timeout=" + e.getClass().getSimpleName());
      }
    }

    try (var sc = new MyScope<String>()) {
      var a = sc.fork(() -> "a");
      var b = sc.fork(() -> { throw new RuntimeException("b"); });
      sc.join();
      System.out.println("subclass=" + sc.count() + ":" + a.state() + ":" + b.state());
    }

    ThreadFactory tf = Thread.ofPlatform().name("sc-", 1).daemon().factory();
    try (var sc = new StructuredTaskScope.ShutdownOnSuccess<String>("custom", tf)) {
      var f = sc.fork(() -> Thread.currentThread().getName() + ":" + Thread.currentThread().isVirtual());
      sc.join();
      System.out.println("custom=" + sc.result());
    }

    try (var outer = new StructuredTaskScope.ShutdownOnSuccess<String>()) {
      outer.fork(() -> {
        try (var inner = new StructuredTaskScope.ShutdownOnSuccess<String>()) {
          inner.fork(() -> "in");
          inner.join();
          return inner.result() + "+out";
        }
      });
      outer.join();
      System.out.println("nested=" + outer.result());
    }
  }
}
