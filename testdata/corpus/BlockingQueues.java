// BlockingQueues.java covers ArrayBlockingQueue and LinkedBlockingQueue
// producer/consumer traffic plus the non-blocking queue operations.
import java.util.concurrent.ArrayBlockingQueue;
import java.util.concurrent.BlockingQueue;
import java.util.concurrent.LinkedBlockingQueue;

public class BlockingQueues {
  static long run(final BlockingQueue<Integer> q, int producers, int consumers, final int perProducer) throws Exception {
    Thread[] ps = new Thread[producers];
    Thread[] cs = new Thread[consumers];
    final long[] sums = new long[consumers];
    for (int p = 0; p < producers; p++) {
      final int base = p * 1000;
      ps[p] = new Thread(new Runnable() {
        public void run() {
          try {
            for (int i = 0; i < perProducer; i++) q.put(base + i);
          } catch (InterruptedException e) {
          }
        }
      });
    }
    for (int c = 0; c < consumers; c++) {
      final int slot = c;
      cs[c] = new Thread(new Runnable() {
        public void run() {
          long sum = 0;
          try {
            for (int i = 0; i < producers * perProducer / consumers; i++) {
              sum += q.take();
            }
          } catch (InterruptedException e) {
          }
          sums[slot] = sum;
        }
      });
    }
    for (Thread t : ps) t.start();
    for (Thread t : cs) t.start();
    for (Thread t : ps) t.join();
    for (Thread t : cs) t.join();
    long total = 0;
    for (long s : sums) total += s;
    return total;
  }

  public static void main(String[] a) throws Exception {
    BlockingQueue<Integer> abq = new ArrayBlockingQueue<Integer>(4);
    System.out.println("array total=" + run(abq, 2, 2, 100) + " size=" + abq.size()
        + " empty=" + abq.isEmpty() + " remaining=" + abq.remainingCapacity());
    BlockingQueue<Integer> lbq = new LinkedBlockingQueue<Integer>();
    System.out.println("linked total=" + run(lbq, 3, 3, 100) + " size=" + lbq.size());
    BlockingQueue<Integer> bounded = new LinkedBlockingQueue<Integer>(2);
    System.out.println("offer=" + bounded.offer(5) + "," + bounded.offer(6) + "," + bounded.offer(7)
        + " peek=" + bounded.peek() + " contains6=" + bounded.contains(6)
        + " poll=" + bounded.poll() + " remove5=" + bounded.remove(5) + " size=" + bounded.size()
        + " remaining=" + bounded.remainingCapacity());
    BlockingQueue<String> names = new ArrayBlockingQueue<String>(8);
    names.put("alpha");
    names.put("beta");
    names.put("gamma");
    System.out.println("names=" + names.peek() + " " + names.take() + " " + names.take());
    names.clear();
    System.out.println("cleared=" + names.isEmpty() + " done");
  }
}
