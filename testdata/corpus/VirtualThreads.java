// release: 21
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;
import java.util.concurrent.ThreadFactory;
import java.util.concurrent.TimeUnit;

// VirtualThreads.java covers Java 21 Project Loom virtual/platform thread
// builders, startVirtualThread, factories, Thread.isVirtual and thread-local
// inheritance semantics (including builder opt-out and childValue overrides),
// virtual-thread-per-task executors and custom ThreadFactory dispatch.
public class VirtualThreads {
  static class MyITL extends InheritableThreadLocal<String> {
    protected String childValue(String parentValue) { return "child-" + parentValue; }
  }

  public static void main(String[] args) throws Exception {
    final Thread main = Thread.currentThread();
    System.out.println("main=" + main.isVirtual() + ":" + main.isDaemon());

    Thread.Builder.OfVirtual vb = Thread.ofVirtual();
    Thread v0 = vb.unstarted(() -> {});
    System.out.println("v0=" + v0.isVirtual() + ":" + v0.isDaemon() + ":" + v0.getPriority()
        + ":[" + v0.getName() + "]:" + v0.getThreadGroup().getName()
        + ":" + v0.getThreadGroup().getParent().getName());
    Thread.Builder.OfVirtual seqb = Thread.ofVirtual().name("v-", 3);
    Thread v1 = seqb.unstarted(() -> {});
    Thread v2 = seqb.unstarted(() -> {});
    System.out.println("seq=" + v1.getName() + "," + v2.getName());
    Thread.Builder.OfVirtual fx = Thread.ofVirtual().name("fixed");
    Thread ff1 = fx.start(() -> {});
    Thread ff2 = fx.start(() -> {});
    ff1.join();
    ff2.join();
    System.out.println("fixed=" + ff1.getName() + "," + ff2.getName());

    final Thread[] self = new Thread[1];
    final boolean[] seen = new boolean[5];
    Thread sv = Thread.startVirtualThread(() -> {
      Thread t = Thread.currentThread();
      self[0] = t;
      seen[0] = t.isVirtual();
      seen[1] = t.isDaemon();
      seen[2] = t.getName().isEmpty();
      seen[3] = t.getThreadGroup().getName().equals("VirtualThreads");
      seen[4] = t.threadId() != main.threadId();
    });
    sv.join();
    System.out.println("start=" + sv.isVirtual() + ":" + (self[0] == sv) + ":"
        + seen[0] + seen[1] + seen[2] + seen[3] + seen[4]);

    Thread vd = Thread.ofVirtual().unstarted(() -> {});
    try {
      vd.setDaemon(false);
      System.out.println("vdaemon=no");
    } catch (IllegalArgumentException e) {
      System.out.println("vdaemon=threw");
    }
    vd.setPriority(9);
    System.out.println("vprio=" + vd.getPriority());

    Thread.Builder.OfPlatform pb = Thread.ofPlatform();
    Thread p0 = pb.unstarted(() -> {});
    System.out.println("p0=" + p0.isVirtual() + ":" + p0.isDaemon() + ":" + p0.getPriority()
        + ":" + p0.getName().startsWith("Thread-") + ":" + p0.getThreadGroup().getName());
    Thread.Builder.OfPlatform pseq = Thread.ofPlatform().name("p-", 5).daemon().priority(7);
    Thread p1 = pseq.start(() -> {});
    p1.join();
    System.out.println("p1=" + p1.getName() + ":" + p1.isDaemon() + ":" + p1.getPriority());

    ThreadFactory vf = Thread.ofVirtual().name("fac-", 1).factory();
    Thread ft = vf.newThread(() -> {});
    System.out.println("vf=" + ft.isVirtual() + ":" + ft.getName() + ":" + ft.isDaemon() + ":" + ft.isAlive());
    final String[] inside = new String[1];
    Thread ft2 = vf.newThread(() -> inside[0] = Thread.currentThread().getName() + ":" + Thread.currentThread().isVirtual());
    ft2.start();
    ft2.join();
    System.out.println("vf2=" + ft.getName() + ":" + ft2.getName() + ":" + inside[0]);

    ThreadFactory pf = Thread.ofPlatform().name("pf").daemon().factory();
    Thread pt = pf.newThread(() -> {});
    pt.start();
    pt.join();
    System.out.println("pf=" + pt.getName() + ":" + pt.isDaemon());

    ThreadLocal<String> tl = new ThreadLocal<>();
    InheritableThreadLocal<String> itl = new InheritableThreadLocal<>();
    MyITL custom = new MyITL();
    tl.set("main-tl");
    itl.set("main-itl");
    custom.set("v");
    final String[] vals = new String[4];
    Thread tvi = Thread.ofVirtual().start(() -> {
      vals[0] = tl.get() + ":" + itl.get() + ":" + custom.get() + ":" + Thread.currentThread().isVirtual();
      tl.set("v-tl");
      itl.set("v-itl");
      vals[1] = tl.get() + ":" + itl.get();
    });
    tvi.join();
    System.out.println("tls=" + vals[0] + "|" + vals[1] + "|" + tl.get() + ":" + itl.get() + ":" + custom.get());
    Thread offv = Thread.ofVirtual().inheritInheritableThreadLocals(false).start(() -> vals[2] = String.valueOf(itl.get()));
    offv.join();
    Thread offp = Thread.ofPlatform().inheritInheritableThreadLocals(false).start(() -> vals[3] = String.valueOf(custom.get()));
    offp.join();
    System.out.println("inherit-off=" + vals[2] + "," + vals[3]);
    Thread onv = Thread.ofVirtual().start(() -> vals[0] = String.valueOf(custom.get()));
    onv.join();
    System.out.println("inherit-custom=" + vals[0]);

    try (ExecutorService ex = Executors.newVirtualThreadPerTaskExecutor()) {
      Future<String> f = ex.submit(() -> Thread.currentThread().isVirtual() + ":"
          + Thread.currentThread().getName().isEmpty());
      System.out.println("exec=" + f.get());
      final ThreadLocal<Integer> ltl = ThreadLocal.withInitial(() -> 99);
      Future<Integer> f2 = ex.submit(() -> { ltl.set(5); return ltl.get(); });
      Future<Integer> f3 = ex.submit(() -> ltl.get());
      System.out.println("exec-tls=" + f2.get() + "," + f3.get());
    }
    ExecutorService ex2 = Executors.newThreadPerTaskExecutor(r -> {
      Thread t = new Thread(r, "custom");
      t.setDaemon(true);
      return t;
    });
    Future<String> cf = ex2.submit(() -> Thread.currentThread().getName() + ":" + Thread.currentThread().isVirtual());
    System.out.println("exec-custom=" + cf.get());
    ex2.shutdown();
    System.out.println("exec-term=" + ex2.awaitTermination(1, TimeUnit.SECONDS));
  }
}
