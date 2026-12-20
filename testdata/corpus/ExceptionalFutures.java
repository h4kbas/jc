import java.util.concurrent.CompletableFuture;
import java.util.concurrent.CompletionException;

// ExceptionalFutures.java covers failed CompletableFuture stages: exceptionally,
// handle, whenComplete, completeExceptionally and join throwing
// CompletionException.
public class ExceptionalFutures {
  static void boom() {
    throw new IllegalStateException("boom");
  }

  public static void main(String[] a) {
    CompletableFuture<Integer> failed = CompletableFuture.supplyAsync(() -> {
      boom();
      return 1;
    });

    CompletableFuture<Integer> recovered = failed.exceptionally(ex -> 42);
    System.out.println("recovered=" + recovered.join() + " failed=" + failed.isCompletedExceptionally()
        + " recoveredFailed=" + recovered.isCompletedExceptionally());

    CompletableFuture<String> handled = failed.handle((v, ex) -> (v == null ? "no-value" : "v=" + v)
        + " err=" + (ex == null ? "none" : ex.getMessage()));
    System.out.println("handled=" + handled.join());

    final StringBuilder seen = new StringBuilder();
    CompletableFuture<Integer> wc = failed.whenComplete((v, ex) -> {
      seen.append("complete:").append(ex == null ? "ok" : ex.getMessage());
    });
    try {
      wc.join();
      System.out.println("wc no throw");
    } catch (CompletionException e) {
      System.out.println("wc threw=" + e.getMessage());
    }
    System.out.println("seen=" + seen);

    try {
      failed.join();
    } catch (CompletionException e) {
      System.out.println("join msg=" + e.getMessage() + " class=" + e.getClass().getSimpleName());
    }

    CompletableFuture<Integer> manual = new CompletableFuture<Integer>();
    manual.completeExceptionally(new RuntimeException("nope"));
    System.out.println("manual=" + manual.isCompletedExceptionally()
        + " chain=" + manual.exceptionally(ex -> 7).join());

    CompletableFuture<Integer> ok = CompletableFuture.completedFuture(5);
    System.out.println("ok handle=" + ok.handle((v, ex) -> v * 2 + "/" + (ex == null)).join()
        + " exceptionally=" + ok.exceptionally(ex -> 0).join());
    CompletableFuture<Integer> threw = CompletableFuture.supplyAsync(() -> 1)
        .thenApply(v -> {
          throw new IllegalArgumentException("bad");
        });
    System.out.println("thenApply threw=" + threw.exceptionally(ex -> 9).join());
    System.out.println("done");
  }
}
