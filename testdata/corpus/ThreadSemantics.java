import java.util.ArrayList;
import java.util.List;

// ThreadSemantics.java covers the complete Thread surface: daemon/priority
// flags, ids and groups, context class loaders, interrupt status clearing and
// waking sleep/wait/join, uncaught exception handlers and daemon exit.
public class ThreadSemantics {
    static final Object lock = new Object();
    static final Object gate = new Object();
    static final Object workerLock = new Object();
    static final List<String> events = new ArrayList<String>();
    static boolean ready;
    static boolean workerGo;

    static void record(String s) {
        synchronized (events) { events.add(s); }
    }

    static class Worker extends Thread {
        volatile String outcome;
        Worker(ThreadGroup g, String n) { super(g, n); }
        public void run() {
            synchronized (workerLock) {
                while (!workerGo) {
                    try { workerLock.wait(); } catch (InterruptedException e) { return; }
                }
            }
            outcome = "ran";
        }
    }

    public static void main(String[] args) throws Exception {
        Thread main = Thread.currentThread();
        System.out.println("main name=" + main.getName() + " prio=" + main.getPriority()
            + " daemon=" + main.isDaemon() + " holds=" + Thread.holdsLock(lock));
        ThreadGroup mg = main.getThreadGroup();
        System.out.println("groups=" + mg.getName() + "," + mg.getParent().getName());
        System.out.println("ccl=" + (main.getContextClassLoader() == ClassLoader.getSystemClassLoader()));

        ThreadGroup wg = new ThreadGroup("workers");
        System.out.println("wg=" + wg.getName() + " parent=" + wg.getParent().getName()
            + " daemon=" + wg.isDaemon() + " parentOf=" + mg.parentOf(wg));

        Worker w = new Worker(wg, "w1");
        w.setPriority(7);
        w.setDaemon(true);
        System.out.println("worker pre name=" + w.getName() + " prio=" + w.getPriority()
            + " daemon=" + w.isDaemon() + " group=" + (w.getThreadGroup() == wg)
            + " active=" + wg.activeCount() + " uniqueId=" + (w.getId() != main.getId()));
        w.start();
        Thread[] live = new Thread[4];
        int n = wg.enumerate(live);
        System.out.println("enumerated=" + n + " found=" + (n == 1 && live[0] == w));
        synchronized (workerLock) {
            workerGo = true;
            workerLock.notifyAll();
        }
        w.join();
        System.out.println("worker done=" + w.outcome + " alive=" + w.isAlive()
            + " wgActive=" + wg.activeCount());
        try {
            w.setDaemon(false);
            System.out.println("daemon late=no");
        } catch (IllegalThreadStateException e) {
            System.out.println("daemon late=threw");
        }
        try {
            w.setPriority(11);
            System.out.println("prio bad=no");
        } catch (IllegalArgumentException e) {
            System.out.println("prio bad=threw");
        }

        final ClassLoader custom = new ClassLoader() {};
        final ClassLoader[] seen = new ClassLoader[1];
        Thread clt = new Thread(new Runnable() {
            public void run() { seen[0] = Thread.currentThread().getContextClassLoader(); }
        });
        clt.setContextClassLoader(custom);
        clt.start();
        clt.join();
        System.out.println("ccl custom=" + (seen[0] == custom) + " inherited=" + (clt.getContextClassLoader() == custom));

        Thread sleeper = new Thread(new Runnable() {
            public void run() {
                try {
                    Thread.sleep(5000);
                    record("sleep-no");
                } catch (InterruptedException e) {
                    record("sleep-int:" + Thread.currentThread().isInterrupted());
                }
            }
        });
        sleeper.start();
        Thread.sleep(30);
        sleeper.interrupt();
        sleeper.join();

        Thread waiter = new Thread(new Runnable() {
            public void run() {
                synchronized (lock) {
                    try {
                        lock.wait();
                        record("wait-no");
                    } catch (InterruptedException e) {
                        record("wait-int:" + Thread.currentThread().isInterrupted() + ":" + Thread.holdsLock(lock));
                    }
                }
            }
        });
        waiter.start();
        Thread.sleep(30);
        waiter.interrupt();
        waiter.join();

        final Thread blocker = new Thread(new Runnable() {
            public void run() {
                synchronized (gate) {
                    while (!ready) {
                        try { gate.wait(); } catch (InterruptedException e) { return; }
                    }
                }
            }
        });
        blocker.start();
        Thread joiner = new Thread(new Runnable() {
            public void run() {
                try {
                    blocker.join();
                    record("join-no");
                } catch (InterruptedException e) {
                    record("join-int:" + Thread.currentThread().isInterrupted());
                }
            }
        });
        joiner.start();
        Thread.sleep(30);
        joiner.interrupt();
        joiner.join();
        blocker.interrupt();
        blocker.join();

        Thread pre = new Thread(new Runnable() {
            public void run() {
                Thread.currentThread().interrupt();
                try {
                    Thread.sleep(5000);
                    record("pre-no");
                } catch (InterruptedException e) {
                    record("pre-int:" + Thread.currentThread().isInterrupted());
                }
            }
        });
        pre.start();
        pre.join();

        final Thread[] caughtThread = new Thread[1];
        final String[] caughtMsg = new String[1];
        Thread failing = new Thread(new Runnable() {
            public void run() { throw new RuntimeException("boom"); }
        }, "failing");
        failing.setUncaughtExceptionHandler(new Thread.UncaughtExceptionHandler() {
            public void uncaughtException(Thread t, Throwable e) {
                caughtThread[0] = t;
                caughtMsg[0] = e.getMessage();
            }
        });
        failing.start();
        failing.join();
        System.out.println("handler=" + (caughtThread[0] == failing) + ":" + caughtMsg[0]
            + " default=" + (Thread.getDefaultUncaughtExceptionHandler() == null));

        final String[] def = new String[1];
        Thread.setDefaultUncaughtExceptionHandler(new Thread.UncaughtExceptionHandler() {
            public void uncaughtException(Thread t, Throwable e) {
                def[0] = t.getName() + ":" + e.getMessage();
            }
        });
        Thread d = new Thread(new Runnable() {
            public void run() { throw new IllegalStateException("default"); }
        }, "def");
        d.start();
        d.join();
        Thread.setDefaultUncaughtExceptionHandler(null);
        System.out.println("default handler=" + def[0]);

        synchronized (events) {
            for (int i = 0; i < events.size(); i++) System.out.println("event=" + events.get(i));
        }

        Thread daemon = new Thread(new Runnable() {
            public void run() {
                try { Thread.sleep(60000); } catch (InterruptedException e) {}
            }
        });
        daemon.setDaemon(true);
        daemon.start();
        Thread last = new Thread(new Runnable() {
            public void run() {
                try { Thread.sleep(30); } catch (InterruptedException e) {}
                System.out.println("nondaemon-finished");
            }
        });
        last.start();
        System.out.println("main-returning");
    }
}
