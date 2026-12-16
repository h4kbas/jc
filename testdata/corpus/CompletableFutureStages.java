// release: 9
import java.util.concurrent.CancellationException;
import java.util.concurrent.CompletableFuture;
import java.util.concurrent.CompletionException;
import java.util.concurrent.CompletionStage;
import java.util.concurrent.Executor;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.RejectedExecutionException;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicInteger;

// CompletableFutureStages.java covers combinators (allOf/anyOf/either/both),
// timeout helpers, cancellation, CompletionStage methods and executor dispatch.
public class CompletableFutureStages {
  public static void main(String[] args) throws Exception {
    CompletableFuture<Integer> a = CompletableFuture.supplyAsync(() -> 3);
    CompletableFuture<Integer> b = CompletableFuture.completedFuture(4);
    CompletableFuture<Void> all = CompletableFuture.allOf(a, b);
    System.out.println("allOf=" + all.join() + " done=" + all.isDone());
    System.out.println("allEmpty=" + CompletableFuture.allOf().isDone());
    CompletableFuture<Void> allFail = CompletableFuture.allOf(
        CompletableFuture.failedFuture(new IllegalStateException("allboom")),
        CompletableFuture.completedFuture(1));
    try {
      allFail.join();
      System.out.println("allFail=none");
    } catch (CompletionException e) {
      System.out.println("allFail=" + e.getCause().getClass().getSimpleName()
          + ":" + e.getCause().getMessage());
    }

    CompletableFuture<Object> any = CompletableFuture.anyOf(
        CompletableFuture.completedFuture("first"), new CompletableFuture<String>());
    System.out.println("anyOf=" + any.join());
    try {
      CompletableFuture.anyOf(
          CompletableFuture.failedFuture(new IllegalArgumentException("anyboom")),
          new CompletableFuture<Object>()).join();
      System.out.println("anyFail=none");
    } catch (CompletionException e) {
      System.out.println("anyFail=" + e.getCause().getClass().getSimpleName()
          + ":" + e.getCause().getMessage());
    }

    CompletableFuture<Integer> e1 = CompletableFuture.completedFuture(21);
    CompletableFuture<Integer> e2 = new CompletableFuture<Integer>();
    System.out.println("applyEither=" + e1.applyToEither(e2, v -> v * 2).join());
    CompletableFuture<Integer> p1 = new CompletableFuture<Integer>();
    CompletableFuture<Integer> p2 = CompletableFuture.completedFuture(8);
    System.out.println("applyEither2=" + p1.applyToEither(p2, v -> v + 1).join());
    final StringBuilder eitherSeen = new StringBuilder();
    CompletableFuture.completedFuture("left")
        .acceptEither(new CompletableFuture<String>(), s -> eitherSeen.append(s)).join();
    System.out.println("acceptEither=" + eitherSeen);
    final AtomicInteger eitherRuns = new AtomicInteger();
    CompletableFuture.completedFuture("x")
        .runAfterEither(new CompletableFuture<String>(), () -> eitherRuns.incrementAndGet()).join();
    System.out.println("runEither=" + eitherRuns.get());

    CompletableFuture<Integer> left = CompletableFuture.supplyAsync(() -> 6);
    CompletableFuture<Integer> right = CompletableFuture.completedFuture(7);
    System.out.println("combine=" + left.thenCombine(right, (x, y) -> x * y).join());
    final StringBuilder bothSeen = new StringBuilder();
    left.thenAcceptBoth(right, (x, y) -> bothSeen.append(x).append("+").append(y)).join();
    System.out.println("acceptBoth=" + bothSeen);
    final AtomicInteger bothRuns = new AtomicInteger();
    left.runAfterBoth(right, () -> bothRuns.incrementAndGet()).join();
    System.out.println("runBoth=" + bothRuns.get());

    CompletableFuture<Integer> composed = CompletableFuture.completedFuture(5)
        .thenCompose(v -> CompletableFuture.supplyAsync(() -> v + 3));
    System.out.println("compose=" + composed.join());

    CompletionStage<String> stage = CompletableFuture.completedFuture("stage");
    System.out.println("stage=" + stage.thenApply(s -> s + "!")
        .thenApply(s -> s.toUpperCase()).thenAccept(s -> { }).toCompletableFuture().join());
    CompletionStage<String> stageValue = CompletableFuture.completedFuture("staged");
    System.out.println("stageValue=" + stageValue.toCompletableFuture().join());

    final AtomicInteger executed = new AtomicInteger();
    Executor direct = r -> { executed.incrementAndGet(); r.run(); };
    CompletableFuture<Integer> viaExec = CompletableFuture.supplyAsync(() -> 10, direct);
    System.out.println("supplyExec=" + viaExec.join() + " exec=" + executed.get());
    CompletableFuture<Integer> thenExec = CompletableFuture.completedFuture(2)
        .thenApplyAsync(v -> v * 3, direct);
    System.out.println("thenExec=" + thenExec.join() + " exec=" + executed.get());

    CompletableFuture<Integer> doneSrc = CompletableFuture.completedFuture(1);
    CompletableFuture<Integer> syncApply = doneSrc.thenApply(v -> v + 1);
    System.out.println("syncApply=" + syncApply.isDone() + " " + syncApply.getNow(-1));
    CompletableFuture<Integer> combA = CompletableFuture.completedFuture(1);
    CompletableFuture<Integer> combB = CompletableFuture.completedFuture(2);
    CompletableFuture<Integer> syncCombine = combA.thenCombine(combB, (x, y) -> x + y);
    System.out.println("syncCombine=" + syncCombine.isDone() + " " + syncCombine.getNow(-1));
    CompletableFuture<Integer> failedSrc =
        CompletableFuture.failedFuture(new IllegalStateException("syncboom"));
    final AtomicInteger whenRuns = new AtomicInteger();
    CompletableFuture<Integer> syncWhen =
        failedSrc.whenComplete((v, e) -> whenRuns.incrementAndGet());
    System.out.println("syncWhen=" + syncWhen.isDone() + " runs=" + whenRuns.get());
    CompletableFuture<Integer> pendingSync = new CompletableFuture<Integer>();
    CompletableFuture<Integer> pendingStage = pendingSync.thenApply(v -> v * 3);
    System.out.println("pendingBefore=" + pendingStage.isDone() + " "
        + pendingStage.getNow(-1));
    System.out.println("pendingComplete=" + pendingSync.complete(5) + " "
        + pendingStage.isDone() + " " + pendingStage.getNow(-1));
    CompletableFuture<Integer> failPending = new CompletableFuture<Integer>();
    CompletableFuture<Integer> failStage = failPending.handle((v, e) ->
        e instanceof CompletionException ? -7 : -8);
    System.out.println("failBefore=" + failStage.isDone() + " "
        + failStage.getNow(-1));
    failPending.completeExceptionally(new IllegalArgumentException("pendingfail"));
    System.out.println("failAfter=" + failStage.isDone() + " "
        + failStage.getNow(-1));
    final AtomicInteger inlineExec = new AtomicInteger();
    Executor inline = r -> { inlineExec.incrementAndGet(); r.run(); };
    CompletableFuture<Integer> asyncDone = CompletableFuture.completedFuture(2)
        .thenApplyAsync(v -> v * 3, inline);
    System.out.println("asyncDone=" + asyncDone.isDone() + " "
        + asyncDone.getNow(-1) + " exec=" + inlineExec.get());
    try {
      CompletableFuture.supplyAsync(() -> 1, null);
      System.out.println("nullExec=no");
    } catch (NullPointerException e) {
      System.out.println("nullExec=NPE");
    }
    Executor reject = r -> { throw new RejectedExecutionException("no"); };
    CompletableFuture<Integer> rejectSrc = new CompletableFuture<Integer>();
    CompletableFuture<Integer> rejectDep =
        rejectSrc.thenApplyAsync(v -> v + 1, reject);
    try {
      System.out.println("rejectComplete=" + rejectSrc.complete(1)
          + " depDone=" + rejectDep.isDone());
    } catch (Throwable t) {
      System.out.println("rejectCompleteThrew=" + t.getClass().getSimpleName());
    }
    try {
      rejectDep.join();
      System.out.println("rejectJoin=ok");
    } catch (CompletionException e) {
      System.out.println("rejectJoin="
          + (e.getCause() == null ? "null"
              : e.getCause().getClass().getSimpleName()));
    }
    try {
      CompletableFuture<Integer> rejectDirect =
          CompletableFuture.supplyAsync(() -> 1, reject);
      System.out.println("rejectSupply=no done=" + rejectDirect.isDone());
    } catch (RejectedExecutionException e) {
      System.out.println("rejectSupply=REE");
    }
    ExecutorService pool = Executors.newFixedThreadPool(2);
    CompletableFuture<Integer> pooled = CompletableFuture.supplyAsync(() -> 7, pool)
        .thenApplyAsync(v -> v * 2, pool);
    System.out.println("pooled=" + pooled.join());
    pool.shutdown();

    Executor delayed = CompletableFuture.delayedExecutor(20, TimeUnit.MILLISECONDS);
    long start = System.nanoTime();
    CompletableFuture<String> delayedValue = CompletableFuture.supplyAsync(() -> "later", delayed);
    String dv = delayedValue.join();
    long elapsedMs = (System.nanoTime() - start) / 1000000L;
    System.out.println("delayed=" + dv + " waited=" + (elapsedMs >= 10));
    ExecutorService base = Executors.newSingleThreadExecutor();
    CompletableFuture<Integer> delayedBase = CompletableFuture.supplyAsync(() -> 7,
        CompletableFuture.delayedExecutor(5, TimeUnit.MILLISECONDS, base));
    System.out.println("delayedBase=" + delayedBase.join());
    base.shutdown();

    CompletableFuture<String> slow = new CompletableFuture<String>();
    System.out.println("completeTimeout="
        + slow.completeOnTimeout("fallback", 15, TimeUnit.MILLISECONDS).join());
    CompletableFuture<String> early = new CompletableFuture<String>();
    early.complete("done");
    System.out.println("completeEarly="
        + early.completeOnTimeout("fallback", 1000, TimeUnit.MILLISECONDS).join());
    CompletableFuture<String> never = new CompletableFuture<String>();
    try {
      never.orTimeout(15, TimeUnit.MILLISECONDS).join();
      System.out.println("orTimeout=no");
    } catch (CompletionException e) {
      System.out.println("orTimeout=" + e.getCause().getClass().getSimpleName());
    }

    CompletableFuture<Integer> cancelled = new CompletableFuture<Integer>();
    System.out.println("cancel=" + cancelled.cancel(false) + " isCancelled="
        + cancelled.isCancelled() + " isDone=" + cancelled.isDone()
        + " exc=" + cancelled.isCompletedExceptionally());
    System.out.println("cancelAgain=" + cancelled.cancel(true));
    System.out.println("completeAfterCancel=" + cancelled.complete(5));
    try {
      cancelled.join();
      System.out.println("cancelJoin=none");
    } catch (Exception e) {
      System.out.println("cancelJoin=" + e.getClass().getSimpleName());
    }
    CompletableFuture<Object> cancelEx = new CompletableFuture<Object>();
    cancelEx.completeExceptionally(new CancellationException());
    System.out.println("cancelEx=" + cancelEx.isCancelled() + ","
        + cancelEx.isCompletedExceptionally());

    CompletableFuture<String> getNow = new CompletableFuture<String>();
    System.out.println("getNow=" + getNow.getNow("absent"));
    getNow.complete("present");
    System.out.println("getNow2=" + getNow.getNow("absent"));
    final AtomicInteger completeExec = new AtomicInteger();
    Executor counting = r -> { completeExec.incrementAndGet(); r.run(); };
    CompletableFuture<Integer> completeAsync = new CompletableFuture<Integer>();
    completeAsync.completeAsync(() -> 77, counting).join();
    System.out.println("completeAsync=" + completeAsync.join()
        + " exec=" + completeExec.get());
    CompletableFuture<Integer> copied = CompletableFuture.completedFuture(3).copy();
    System.out.println("copy=" + copied.join());
    System.out.println("done");
  }
}
