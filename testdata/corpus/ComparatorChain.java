import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.Comparator;
import java.util.List;
import java.util.PriorityQueue;
import java.util.TreeMap;

// ComparatorChain.java covers Comparator.comparing/comparingInt,
// thenComparing/thenComparingInt and reversed, used with Collections.sort,
// PriorityQueue, TreeMap and Arrays.sort.
public class ComparatorChain {
  static class P {
    String name;
    int age;
    P(String n, int a) { name = n; age = a; }
    public String toString() { return name + "/" + age; }
  }

  public static void main(String[] a) {
    List<P> ps = new ArrayList<P>();
    ps.add(new P("bo", 27));
    ps.add(new P("ana", 34));
    ps.add(new P("cy", 27));
    ps.add(new P("di", 41));

    Comparator<P> byAge = Comparator.comparingInt(p -> p.age);
    Collections.sort(ps, byAge);
    System.out.println("age=" + ps);

    Comparator<P> byAgeName = byAge.thenComparing(p -> p.name);
    Collections.sort(ps, byAgeName);
    System.out.println("age+name=" + ps);

    Collections.sort(ps, byAgeName.reversed());
    System.out.println("reversed=" + ps);

    Comparator<P> byLen = Comparator.comparing((P p) -> p.name.length()).thenComparing((P p) -> p.name);
    Collections.sort(ps, byLen);
    System.out.println("len+name=" + ps);

    PriorityQueue<P> pq = new PriorityQueue<P>(byAgeName);
    pq.add(new P("x", 5));
    pq.add(new P("y", 3));
    pq.add(new P("z", 5));
    StringBuilder order = new StringBuilder();
    while (!pq.isEmpty()) order.append(pq.poll()).append(' ');
    System.out.println("pq=" + order.toString().trim());

    TreeMap<P, Integer> map = new TreeMap<P, Integer>(byAgeName);
    map.put(new P("m", 9), 1);
    map.put(new P("n", 2), 2);
    map.put(new P("o", 9), 3);
    System.out.println("tree keys=" + map.keySet() + " first=" + map.firstKey());

    String[] words = {"pear", "fig", "apple", "kiwi", "a"};
    Arrays.sort(words, Comparator.comparing((String w) -> w.length()).thenComparing((String w) -> w));
    System.out.println("words=" + Arrays.toString(words));
    Arrays.sort(words, Comparator.comparing((String w) -> w.length()).reversed());
    System.out.println("revLen=" + Arrays.toString(words));
    System.out.println("done");
  }
}
