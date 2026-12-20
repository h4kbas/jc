// PriorityQueues.java covers PriorityBlockingQueue (natural order and a
// custom Comparator, add/put/take, remove/clear) and SynchronousQueue
// handshakes.
import java.util.Comparator;
import java.util.concurrent.PriorityBlockingQueue;
import java.util.concurrent.SynchronousQueue;

public class PriorityQueues {
  public static void main(String[] a) throws Exception {
    PriorityBlockingQueue<Integer> p = new PriorityBlockingQueue<Integer>();
    p.add(5);
    p.offer(1);
    p.put(3);
    p.add(9);
    p.add(2);
    System.out.println("size=" + p.size() + " peek=" + p.peek() + " contains3=" + p.contains(3)
        + " cmp=" + p.comparator());
    StringBuilder order = new StringBuilder();
    while (!p.isEmpty()) order.append(p.poll()).append(' ');
    System.out.println("order=" + order.toString().trim() + " empty=" + p.isEmpty());

    PriorityBlockingQueue<String> byLen = new PriorityBlockingQueue<String>(4, new Comparator<String>() {
      public int compare(String x, String y) {
        if (x.length() != y.length()) return x.length() - y.length();
        return x.compareTo(y);
      }
    });
    byLen.add("pear");
    byLen.add("fig");
    byLen.add("kiwi");
    byLen.add("a");
    System.out.println("byLen=" + byLen.poll() + "," + byLen.poll() + "," + byLen.poll() + "," + byLen.poll());

    PriorityBlockingQueue<Integer> r = new PriorityBlockingQueue<Integer>();
    r.add(4);
    r.add(7);
    r.add(1);
    System.out.println("remove7=" + r.remove(7) + " remove8=" + r.remove(8) + " size=" + r.size() + " top=" + r.peek());
    r.clear();
    System.out.println("cleared=" + r.isEmpty());

    final SynchronousQueue<Integer> sq = new SynchronousQueue<Integer>();
    Thread taker = new Thread(new Runnable() {
      public void run() {
        try {
          int sum = 0;
          for (int i = 0; i < 3; i++) sum += sq.take();
          System.out.println("sq sum=" + sum);
        } catch (InterruptedException e) {
        }
      }
    });
    taker.start();
    Thread.sleep(20);
    for (int i = 1; i <= 3; i++) sq.put(i * 10);
    taker.join();
    System.out.println("sq size=" + sq.size() + " empty=" + sq.isEmpty() + " poll=" + sq.poll()
        + " offer=" + sq.offer(5));
    System.out.println("done");
  }
}
