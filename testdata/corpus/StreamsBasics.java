import java.util.*;
import java.util.stream.*;

// StreamsBasics.java covers the java.util.stream subset and PriorityQueue:
// map/filter/collect, int streams, collectors, interface-typed collection
// dispatch and heap ordering.
public class StreamsBasics {
  public static void main(String[] a) {
    List<String> names = Arrays.asList("pear", "fig", "apple", "kiwi", "fig");
    List<Integer> lengths = names.stream().map(String::length).collect(Collectors.toList());
    System.out.println("lengths=" + lengths);

    List<String> longNames = names.stream().filter(s -> s.length() > 3).collect(Collectors.toList());
    System.out.println("long=" + longNames);

    String joined = names.stream().distinct().sorted().collect(Collectors.joining(","));
    System.out.println("joined=" + joined);

    long count = names.stream().filter(s -> s.startsWith("f")).count();
    System.out.println("count=" + count);

    System.out.println("any=" + names.stream().anyMatch(s -> s.equals("kiwi"))
        + " all=" + names.stream().allMatch(s -> s.length() > 1)
        + " none=" + names.stream().noneMatch(s -> s.isEmpty()));

    System.out.println("sorted=" + names.stream().sorted(Comparator.reverseOrder()).limit(3).collect(Collectors.toList()));
    System.out.println("first=" + names.stream().filter(s -> s.startsWith("a")).findFirst().get());
    System.out.println("set=" + names.stream().collect(Collectors.toSet()).size());
    System.out.println("counting=" + names.stream().collect(Collectors.counting()));

    int total = names.stream().mapToInt(String::length).sum();
    System.out.println("total=" + total);
    System.out.println("range=" + IntStream.range(1, 5).map(x -> x * x).sum());
    System.out.println("rangeClosed=" + IntStream.rangeClosed(1, 4).sum());
    System.out.println("boxed=" + IntStream.rangeClosed(1, 3).boxed().collect(Collectors.toList()));
    System.out.println("intArr=" + Arrays.toString(IntStream.of(3, 1, 2).toArray()));
    System.out.println("filtered=" + IntStream.range(0, 10).filter(x -> x % 2 == 0).sum());

    names.stream().forEach(s -> System.out.print(s.charAt(0)));
    System.out.println();

    Queue<Integer> pq = new PriorityQueue<Integer>();
    pq.add(5); pq.add(1); pq.offer(3); pq.add(9); pq.add(1);
    System.out.println("pq=" + pq.size() + " peek=" + pq.peek() + " has3=" + pq.contains(3));
    StringBuilder order = new StringBuilder();
    while (!pq.isEmpty()) order.append(pq.poll());
    System.out.println("polled=" + order);

    PriorityQueue<String> byLen = new PriorityQueue<String>(new Comparator<String>() {
      public int compare(String x, String y) { return Integer.compare(x.length(), y.length()); }
    });
    byLen.add("pear"); byLen.add("fig"); byLen.add("kiwi");
    System.out.println("byLen=" + byLen.peek() + " size=" + byLen.size());

    Queue<Integer> asQueue = new PriorityQueue<Integer>();
    asQueue.add(4);
    asQueue.add(2);
    Collection<Integer> asCollection = asQueue;
    System.out.println("dispatch=" + asCollection.size() + "," + asQueue.peek() + "," + asCollection.contains(4));
    System.out.println("head=" + asQueue.poll() + " rest=" + asCollection.size());
    List<Integer> toArraySource = Arrays.asList(7, 8, 9);
    Collection<Integer> coll = toArraySource;
    Integer[] typed = coll.toArray(new Integer[0]);
    System.out.println("toArray=" + Arrays.toString(typed) + " iter=" + coll.iterator().hasNext());
  }
}
