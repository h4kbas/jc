// ConcurrencyUtilities.java covers the W2 concurrency utility surface:
// Phaser, Exchanger, LinkedTransferQueue, DelayQueue, ConcurrentSkipListMap/Set,
// CopyOnWriteArrayList/Set, ScheduledExecutorService and
// ExecutorCompletionService.
import java.util.Iterator;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.BlockingQueue;
import java.util.concurrent.Callable;
import java.util.concurrent.CompletionService;
import java.util.concurrent.ConcurrentSkipListMap;
import java.util.concurrent.ConcurrentSkipListSet;
import java.util.concurrent.CopyOnWriteArrayList;
import java.util.concurrent.CopyOnWriteArraySet;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.DelayQueue;
import java.util.concurrent.Delayed;
import java.util.concurrent.Exchanger;
import java.util.concurrent.ExecutorCompletionService;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;
import java.util.concurrent.LinkedBlockingQueue;
import java.util.concurrent.LinkedTransferQueue;
import java.util.concurrent.Phaser;
import java.util.concurrent.ScheduledExecutorService;
import java.util.concurrent.ScheduledFuture;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.TimeoutException;
import java.util.concurrent.atomic.AtomicInteger;

public class ConcurrencyUtilities {
  static class DelayedItem implements Delayed {
    final String name;
    final long expireAt;

    DelayedItem(String name, long delayMs) {
      this.name = name;
      this.expireAt = System.nanoTime() + TimeUnit.MILLISECONDS.toNanos(delayMs);
    }

    public long getDelay(TimeUnit unit) {
      return unit.convert(expireAt - System.nanoTime(), TimeUnit.NANOSECONDS);
    }

    public int compareTo(Delayed o) {
      long d = getDelay(TimeUnit.NANOSECONDS) - o.getDelay(TimeUnit.NANOSECONDS);
      return d < 0 ? -1 : (d > 0 ? 1 : 0);
    }

    public String toString() {
      return name;
    }
  }

  public static void main(String[] args) throws Exception {
    // Phaser phases and party registration.
    final Phaser workers = new Phaser(4);
    final int[] results = new int[3];
    Thread[] threads = new Thread[3];
    for (int i = 0; i < 3; i++) {
      final int idx = i;
      threads[i] = new Thread(new Runnable() {
        public void run() {
          results[idx] = workers.arriveAndAwaitAdvance();
        }
      });
    }
    for (int i = 0; i < 3; i++) threads[i].start();
    int phase = workers.arriveAndAwaitAdvance();
    for (int i = 0; i < 3; i++) threads[i].join();
    System.out.println("phaser phase=" + phase + " now=" + workers.getPhase()
        + " parties=" + workers.getRegisteredParties() + " arrived=" + workers.getArrivedParties()
        + " results=" + results[0] + "," + results[1] + "," + results[2]);
    Phaser single = new Phaser(1);
    int singlePhase = single.arriveAndAwaitAdvance();
    System.out.println("phaserSingle=" + singlePhase + " phase=" + single.getPhase());
    Phaser done = new Phaser(1);
    done.arriveAndDeregister();
    System.out.println("phaserDone parties=" + done.getRegisteredParties()
        + " terminated=" + done.isTerminated());
    Phaser manual = new Phaser();
    int p0 = manual.register();
    int p1 = manual.arriveAndAwaitAdvance();
    manual.forceTermination();
    System.out.println("phaserRegister=" + p0 + "," + p1 + " terminated=" + manual.isTerminated());

    // Exchanger handshake and timeout.
    final Exchanger<String> exchanger = new Exchanger<String>();
    final String[] exchanged = new String[2];
    Thread partner = new Thread(new Runnable() {
      public void run() {
        try {
          exchanged[0] = exchanger.exchange("worker");
        } catch (InterruptedException e) {
          exchanged[0] = "interrupted";
        }
      }
    });
    partner.start();
    exchanged[1] = exchanger.exchange("main");
    partner.join();
    System.out.println("exchange=" + exchanged[0] + "," + exchanged[1]);
    try {
      new Exchanger<String>().exchange("solo", 5, TimeUnit.MILLISECONDS);
      System.out.println("exchangeTimeout=none");
    } catch (TimeoutException e) {
      System.out.println("exchangeTimeout=TimeoutException");
    }

    // LinkedTransferQueue queue and transfer operations.
    LinkedTransferQueue<Integer> ltq = new LinkedTransferQueue<Integer>();
    System.out.println("ltq add=" + ltq.add(1) + "," + ltq.offer(2) + "," + ltq.add(3)
        + " size=" + ltq.size() + " peek=" + ltq.peek());
    ltq.put(4);
    System.out.println("ltq poll=" + ltq.poll() + " take=" + ltq.take() + " size=" + ltq.size()
        + " tryTransfer=" + ltq.tryTransfer(9) + " size=" + ltq.size());
    BlockingQueue<Integer> ltqBq = ltq;
    ltqBq.put(7);
    System.out.println("ltqBq=" + ltqBq.take() + " take2=" + ltq.take() + "," + ltq.take());
    final LinkedTransferQueue<String> handoff = new LinkedTransferQueue<String>();
    final String[] taken = new String[1];
    final CountDownLatch waiter = new CountDownLatch(1);
    Thread consumer = new Thread(new Runnable() {
      public void run() {
        try {
          waiter.countDown();
          taken[0] = handoff.take();
        } catch (InterruptedException e) {
          taken[0] = "interrupted";
        }
      }
    });
    consumer.start();
    waiter.await();
    Thread.sleep(30);
    handoff.transfer("handoff");
    consumer.join();
    System.out.println("ltq transfer=" + taken[0] + " size=" + handoff.size());

    // DelayQueue ordering and timed take.
    DelayQueue<DelayedItem> delays = new DelayQueue<DelayedItem>();
    delays.add(new DelayedItem("late", 90));
    delays.add(new DelayedItem("early", 8));
    delays.add(new DelayedItem("mid", 45));
    System.out.println("delay size=" + delays.size() + " peek=" + delays.peek()
        + " emptyPoll=" + delays.poll());
    System.out.println("delay order=" + delays.take() + "," + delays.take() + "," + delays.take()
        + " empty=" + delays.isEmpty());
    DelayQueue<DelayedItem> timed = new DelayQueue<DelayedItem>();
    timed.add(new DelayedItem("ready", 25));
    Object early = timed.poll(1, TimeUnit.MILLISECONDS);
    System.out.println("delay timed=" + early + " then=" + timed.take());

    // ConcurrentSkipListMap.
    ConcurrentSkipListMap<Integer, String> sm = new ConcurrentSkipListMap<Integer, String>();
    sm.put(3, "c");
    sm.put(1, "a");
    sm.put(2, "b");
    sm.put(1, "A");
    System.out.println("skipmap=" + sm + " size=" + sm.size() + " first=" + sm.firstKey()
        + " last=" + sm.lastKey());
    System.out.println("skipmap nav=" + sm.floorKey(2) + "," + sm.ceilingKey(2) + ","
        + sm.higherKey(2) + "," + sm.lowerKey(2) + " get=" + sm.get(1) + " has4="
        + sm.containsKey(4) + " or=" + sm.getOrDefault(4, "d"));
    System.out.println("skipmap views=" + sm.headMap(2, true) + " | " + sm.tailMap(2, false)
        + " | " + sm.descendingMap() + " | " + sm.keySet() + " | " + sm.values());
    Map.Entry<Integer, String> first = sm.firstEntry();
    System.out.println("skipmap entry=" + first.getKey() + ":" + first.getValue()
        + " poll=" + sm.pollFirstEntry().getKey() + " size=" + sm.size());
    sm.remove(2);
    sm.putIfAbsent(3, "z");
    sm.putIfAbsent(4, "d");
    System.out.println("skipmap2=" + sm + " keys=" + sm.keySet());
    Map<Integer, String> smMap = sm;
    smMap.put(0, "zero");
    System.out.println("skipmap mapIface=" + smMap.get(0) + " size=" + smMap.size());

    // ConcurrentSkipListSet.
    ConcurrentSkipListSet<Integer> ss = new ConcurrentSkipListSet<Integer>();
    ss.add(5);
    ss.add(1);
    ss.add(3);
    ss.add(1);
    System.out.println("skipset=" + ss + " size=" + ss.size() + " first=" + ss.first()
        + " last=" + ss.last() + " ceil=" + ss.ceiling(2) + " floor=" + ss.floor(4)
        + " higher=" + ss.higher(3) + " lower=" + ss.lower(3));
    Set<Integer> ssSet = ss;
    ssSet.add(2);
    ssSet.remove(5);
    System.out.println("skipset2=" + ss + " contains=" + ss.contains(2) + " pollLast="
        + ss.pollLast() + " " + ss);

    // CopyOnWriteArrayList with snapshot iterator.
    CopyOnWriteArrayList<String> cow = new CopyOnWriteArrayList<String>();
    cow.add("a");
    cow.add("b");
    cow.add(1, "x");
    Iterator<String> snap = cow.iterator();
    cow.add("c");
    cow.set(0, "z");
    cow.remove("x");
    StringBuilder snapText = new StringBuilder();
    while (snap.hasNext()) snapText.append(snap.next());
    System.out.println("cow snap=" + snapText + " live=" + cow + " size=" + cow.size());
    List<String> cowList = cow;
    cowList.add("d");
    System.out.println("cow iface=" + cowList + " get=" + cowList.get(0) + " idx="
        + cowList.indexOf("c") + " absent=" + cow.addIfAbsent("a") + " " + cow);

    // CopyOnWriteArraySet with snapshot iterator.
    CopyOnWriteArraySet<Integer> cset = new CopyOnWriteArraySet<Integer>();
    cset.add(1);
    cset.add(2);
    cset.add(2);
    cset.add(3);
    Iterator<Integer> csnap = cset.iterator();
    cset.remove(2);
    cset.add(4);
    StringBuilder csetSnap = new StringBuilder();
    while (csnap.hasNext()) csetSnap.append(csnap.next());
    System.out.println("cowset snap=" + csetSnap + " live=" + cset + " size=" + cset.size()
        + " has=" + cset.contains(4));

    // ScheduledExecutorService one-shot, periodic and shutdown.
    ScheduledExecutorService sched = Executors.newSingleThreadScheduledExecutor();
    final AtomicInteger ticks = new AtomicInteger();
    final CountDownLatch fired = new CountDownLatch(1);
    sched.schedule(new Runnable() {
      public void run() {
        ticks.addAndGet(5);
        fired.countDown();
      }
    }, 10, TimeUnit.MILLISECONDS);
    fired.await(2, TimeUnit.SECONDS);
    ScheduledFuture<Integer> answer = sched.schedule(new Callable<Integer>() {
      public Integer call() {
        return 42;
      }
    }, 5, TimeUnit.MILLISECONDS);
    System.out.println("sched oneShot=" + answer.get(2, TimeUnit.SECONDS) + " ticks=" + ticks.get());
    final AtomicInteger seq = new AtomicInteger();
    final CountDownLatch three = new CountDownLatch(3);
    ScheduledFuture<?> periodic = sched.scheduleAtFixedRate(new Runnable() {
      public void run() {
        seq.incrementAndGet();
        three.countDown();
      }
    }, 5, 5, TimeUnit.MILLISECONDS);
    three.await(2, TimeUnit.SECONDS);
    periodic.cancel(false);
    System.out.println("sched periodic=" + (seq.get() >= 3) + " cancelled=" + periodic.isCancelled());
    sched.shutdown();
    sched.awaitTermination(2, TimeUnit.SECONDS);
    System.out.println("sched shutdown=" + sched.isShutdown() + " terminated=" + sched.isTerminated());

    // ExecutorCompletionService completion-order draining.
    ExecutorService pool = Executors.newFixedThreadPool(2);
    ExecutorCompletionService<Integer> ecs = new ExecutorCompletionService<Integer>(pool);
    for (int i = 1; i <= 4; i++) {
      final int v = i;
      ecs.submit(new Callable<Integer>() {
        public Integer call() {
          return v * 10;
        }
      });
    }
    int total = 0;
    for (int i = 0; i < 4; i++) total += ecs.take().get();
    System.out.println("ecs sum=" + total + " emptyPoll=" + ecs.poll());
    CompletionService<String> ecsIface = new ExecutorCompletionService<String>(pool);
    ecsIface.submit(new Runnable() {
      public void run() {
      }
    }, "done");
    System.out.println("ecs runnable=" + ecsIface.take().get());
    ecsIface.submit(new Callable<String>() {
      public String call() {
        return "later";
      }
    });
    System.out.println("ecs pollTimeout=" + ecsIface.poll(2, TimeUnit.SECONDS).get());
    BlockingQueue<Future<Integer>> cq = new LinkedBlockingQueue<Future<Integer>>();
    ExecutorCompletionService<Integer> custom = new ExecutorCompletionService<Integer>(pool, cq);
    custom.submit(new Callable<Integer>() {
      public Integer call() {
        return 7;
      }
    });
    System.out.println("ecs custom=" + cq.take().get());
    pool.shutdown();
    System.out.println("concurrency done");
  }
}
