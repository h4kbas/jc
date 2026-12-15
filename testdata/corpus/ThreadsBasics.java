import java.util.ArrayList;
import java.util.List;

// ThreadsBasics.java covers the thread milestone: start/join, synchronized
// blocks and methods, wait/notify, thread names and GC pressure from several
// allocating threads.
public class ThreadsBasics {
    static final Object lock = new Object();
    static int shared;
    static int available;
    static int consumed;
    static boolean finished;
    static final List<String> log = new ArrayList<String>();

    static synchronized void bump() {
        shared++;
    }

    static class Worker extends Thread {
        final int n;

        Worker(int n) {
            this.n = n;
            setName("worker-" + n);
        }

        public void run() {
            for (int i = 0; i < 200; i++) {
                bump();
                String s = getName() + ":" + i;
                if (s.length() < 0) System.out.println(s);
            }
            synchronized (log) {
                log.add(getName() + " done");
            }
        }
    }

    public static void main(String[] args) throws Exception {
        Thread[] ts = new Thread[4];
        for (int i = 0; i < ts.length; i++) ts[i] = new Worker(i);
        for (Thread t : ts) t.start();
        for (Thread t : ts) t.join();
        System.out.println("shared=" + shared + " log=" + log.size());
        for (int i = 0; i < 4; i++) {
            int count = 0;
            synchronized (log) {
                for (int j = 0; j < log.size(); j++) {
                    if (log.get(j).equals("worker-" + i + " done")) count++;
                }
            }
            System.out.println("worker " + i + " logged " + count);
        }

        Thread producer = new Thread(new Runnable() {
            public void run() {
                for (int i = 0; i < 5; i++) {
                    synchronized (lock) {
                        available++;
                        lock.notifyAll();
                    }
                    Thread.yield();
                }
                synchronized (lock) {
                    finished = true;
                    lock.notifyAll();
                }
            }
        });

        Thread consumer = new Thread(new Runnable() {
            public void run() {
                while (true) {
                    synchronized (lock) {
                        while (available == 0 && !finished) {
                            try {
                                lock.wait();
                            } catch (InterruptedException e) {
                                return;
                            }
                        }
                        if (available == 0 && finished) return;
                        available--;
                        consumed++;
                        lock.notifyAll();
                    }
                }
            }
        });
        consumer.start();
        producer.start();
        producer.join();
        consumer.join();
        System.out.println("consumed=" + consumed);

        Thread cur = Thread.currentThread();
        System.out.println("main=" + cur.getName() + " alive=" + cur.isAlive());
        Thread named = new Thread();
        named.setName("idle");
        System.out.println("named=" + named.getName() + " before=" + named.isAlive());
        named.start();
        named.join();
        System.out.println("after=" + named.isAlive());
    }
}
