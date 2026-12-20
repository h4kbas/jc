// DequeBasics.java covers LinkedBlockingDeque: both ends, bounded capacity,
// offer/peek/poll and a producer/consumer pair.
import java.util.concurrent.LinkedBlockingDeque;

public class DequeBasics {
  public static void main(String[] a) throws Exception {
    LinkedBlockingDeque<Integer> d = new LinkedBlockingDeque<Integer>();
    d.putFirst(1);
    d.putLast(2);
    d.putFirst(3);
    d.putLast(4);
    System.out.println("peek=" + d.peekFirst() + "," + d.peekLast() + " size=" + d.size()
        + " contains=" + d.contains(3) + "," + d.contains(9));
    System.out.println("take=" + d.takeFirst() + "," + d.takeLast() + " size=" + d.size());
    System.out.println("poll=" + d.pollFirst() + "," + d.pollLast() + " empty=" + d.isEmpty());

    LinkedBlockingDeque<String> b = new LinkedBlockingDeque<String>(2);
    System.out.println("offer=" + b.offerLast("x") + "," + b.offerLast("y") + "," + b.offerLast("z")
        + " remaining=" + b.remainingCapacity());
    System.out.println("ofirst=" + b.pollFirst() + " olast=" + b.offerFirst("w")
        + " peek=" + b.peekFirst() + " last=" + b.peekLast());
    b.clear();
    System.out.println("cleared=" + b.isEmpty() + " remaining=" + b.remainingCapacity());

    final LinkedBlockingDeque<Integer> q = new LinkedBlockingDeque<Integer>(4);
    Thread producer = new Thread(new Runnable() {
      public void run() {
        try {
          for (int i = 0; i < 6; i++) q.putLast(i);
        } catch (InterruptedException e) {
        }
      }
    });
    Thread consumer = new Thread(new Runnable() {
      public void run() {
        int sum = 0;
        try {
          for (int i = 0; i < 6; i++) sum += q.takeFirst();
        } catch (InterruptedException e) {
        }
        System.out.println("sum=" + sum);
      }
    });
    producer.start();
    consumer.start();
    producer.join();
    consumer.join();
    System.out.println("done");
  }
}
