// release: 21
// preview: true
import java.util.NoSuchElementException;
import java.util.concurrent.Callable;
import java.util.concurrent.Executors;
import java.util.concurrent.StructuredTaskScope;

// ScopedValues.java covers the Java 21 preview ScopedValue API: unbound
// access, where/callWhere/getWhere/runWhere bindings, nested rebinding and
// carrier chaining, exception-safe close/restoration, Carrier reuse, and
// inheritance into StructuredTaskScope subtasks (not ordinary threads).
public class ScopedValues {
  static final ScopedValue<String> KEY = ScopedValue.newInstance();
  static final ScopedValue<String> OTHER = ScopedValue.newInstance();

  static String state(ScopedValue<String> key) {
    return key.isBound() ? "bound:" + key.get() : "unbound:" + key.orElse("none");
  }

  public static void main(String[] args) throws Exception {
    System.out.println("initial=" + state(KEY) + ":" + KEY.orElse("fallback"));
    try {
      KEY.get();
      System.out.println("get-unbound=no");
    } catch (NoSuchElementException e) {
      System.out.println("get-unbound=NoSuchElementException");
    }
    try {
      KEY.orElseThrow(() -> new IllegalStateException("missing"));
      System.out.println("orElseThrow-unbound=no");
    } catch (IllegalStateException e) {
      System.out.println("orElseThrow-unbound=" + e.getMessage());
    }
    System.out.println("distinct=" + (KEY != OTHER)
        + ":" + (KEY.hashCode() == KEY.hashCode())
        + ":" + (KEY.hashCode() != OTHER.hashCode()));

    ScopedValue.where(KEY, "outer").run(() -> {
      System.out.println("where=" + state(KEY) + ":" + KEY.orElseThrow(() -> new IllegalStateException("x")));
      ScopedValue.where(KEY, "inner").where(OTHER, "second").run(() -> {
        System.out.println("nested=" + state(KEY) + "|" + state(OTHER));
      });
      System.out.println("restored=" + state(KEY) + "|" + state(OTHER));
      ScopedValue.runWhere(OTHER, "static", () -> {
        System.out.println("runWhere=" + state(OTHER));
      });
      System.out.println("runWhere-closed=" + state(OTHER));
    });
    System.out.println("closed=" + state(KEY) + "|" + state(OTHER));

    String viaCall = ScopedValue.callWhere(KEY, "call", () -> state(KEY) + ":" + state(OTHER));
    String viaGet = ScopedValue.getWhere(KEY, "get", () -> state(KEY));
    System.out.println("static=" + viaCall + "|" + viaGet);

    ScopedValue.Carrier carrier = ScopedValue.where(KEY, "carrier").where(OTHER, "other");
    System.out.println("carrier=" + carrier.call(() -> state(KEY) + "|" + state(OTHER)));
    System.out.println("carrier=" + carrier.get(() -> state(KEY) + "|" + state(OTHER)));
    System.out.println("carrier-get=" + carrier.get(KEY) + "|" + carrier.get(OTHER));
    carrier.run(() -> System.out.println("carrier-run=" + state(KEY) + "|" + state(OTHER)));
    System.out.println("carrier-closed=" + state(KEY) + "|" + state(OTHER));

    ScopedValue.where(KEY, "before-throw").run(() -> {
      try {
        ScopedValue.where(KEY, "throw").run(() -> {
          System.out.println("before-ex=" + state(KEY));
          throw new RuntimeException("boom");
        });
      } catch (RuntimeException e) {
        System.out.println("caught=" + e.getMessage() + ":" + state(KEY));
      }
    });
    try {
      ScopedValue.where(KEY, "before-checked").call((Callable<String>) () -> {
        System.out.println("before-call=" + state(KEY));
        throw new Exception("checked");
      });
    } catch (Exception e) {
      System.out.println("caught-checked=" + e.getMessage() + ":" + state(KEY));
    }

    ScopedValue.where(KEY, "scope").run(() -> {
      try (var sc = new StructuredTaskScope.ShutdownOnSuccess<String>()) {
        var task = sc.fork(() -> state(KEY));
        try {
          sc.join();
          System.out.println("subtask=" + sc.result());
        } catch (Exception e) {
          throw new RuntimeException(e);
        }
      }
      final String[] seen = new String[2];
      Thread vt = Thread.ofVirtual().start(() -> seen[0] = state(KEY));
      try {
        vt.join();
      } catch (InterruptedException e) {
        throw new RuntimeException(e);
      }
      Thread pt = new Thread(() -> seen[1] = state(KEY));
      pt.start();
      try {
        pt.join();
      } catch (InterruptedException e) {
        throw new RuntimeException(e);
      }
      try (var ex = Executors.newVirtualThreadPerTaskExecutor()) {
        seen[0] = seen[0] + "|" + ex.submit(() -> state(KEY)).get();
      } catch (Exception e) {
        throw new RuntimeException(e);
      }
      System.out.println("thread-inherit=vt=" + seen[0] + ",pt=" + seen[1]);
    });
  }
}
