import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.Comparator;
import java.util.List;
import java.util.PriorityQueue;
import java.util.TreeMap;

// ComparatorTail.java covers Comparator.thenComparing(Comparator), the
// downstream key-comparator forms and the nullsFirst/nullsLast helpers.
public class ComparatorTail {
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
    ps.add(new P("bo", 31));
    ps.add(new P("ai", 27));

    Comparator<P> byAge = Comparator.comparingInt(p -> p.age);
    Comparator<P> byName = Comparator.comparing(p -> p.name);
    Comparator<P> ageThenName = byAge.thenComparing(byName);
    Collections.sort(ps, ageThenName);
    System.out.println("age+name=" + ps);

    Collections.sort(ps, byAge.reversed().thenComparing(byName));
    System.out.println("revAge+name=" + ps);

    Collections.sort(ps, ageThenName.reversed());
    System.out.println("revAll=" + ps);

    Comparator<P> descAge = Comparator.comparing((P p) -> p.age, Comparator.reverseOrder());
    Collections.sort(ps, descAge.thenComparing(byName));
    System.out.println("descAge+name=" + ps);

    Comparator<P> nameThenDescAge = Comparator.comparing((P p) -> p.name)
        .thenComparing((P p) -> p.age, Comparator.reverseOrder());
    Collections.sort(ps, nameThenDescAge);
    System.out.println("name+descAge=" + ps);

    Comparator<P> ageThenDescName = Comparator.comparing((P p) -> p.age)
        .thenComparing((P p) -> p.name, Comparator.reverseOrder());
    Collections.sort(ps, ageThenDescName);
    System.out.println("age+descName=" + ps);

    Comparator<P> descName = Comparator.comparing((P p) -> p.name, Comparator.reverseOrder());
    Collections.sort(ps, descName);
    System.out.println("descName=" + ps);

    Comparator<P> descNameCmp = (x, y) -> y.name.compareTo(x.name);
    Collections.sort(ps, byAge.thenComparing(descNameCmp));
    System.out.println("age+custom=" + ps);

    List<String> words = new ArrayList<String>();
    words.add("pear");
    words.add(null);
    words.add("apple");
    words.add(null);
    words.add("fig");
    words.add("kiwi");
    Comparator<String> natural = Comparator.naturalOrder();
    Collections.sort(words, Comparator.nullsFirst(natural));
    System.out.println("nullsFirst=" + words);
    Collections.sort(words, Comparator.nullsLast(natural));
    System.out.println("nullsLast=" + words);
    Collections.sort(words, Comparator.nullsFirst(natural).reversed());
    System.out.println("nullsFirstRev=" + words);

    Comparator<String> desc = (x, y) -> y.compareTo(x);
    Collections.sort(words, Comparator.nullsFirst(desc));
    System.out.println("nullsFirstDesc=" + words);

    List<String> plain = new ArrayList<String>();
    plain.add("b");
    plain.add(null);
    plain.add("a");
    plain.add(null);
    plain.add("c");
    Collections.sort(plain, Comparator.<String>nullsFirst(null));
    System.out.println("nullsFirstNull=" + plain);

    List<String> tags = new ArrayList<String>();
    tags.add("pear");
    tags.add("fig");
    tags.add("apple");
    tags.add("kiwi");
    tags.add("plum");
    Comparator<String> byLen = Comparator.comparing((String s) -> s.length());
    Collections.sort(tags, byLen.thenComparing(desc));
    System.out.println("len+desc=" + tags);
    Collections.sort(tags, natural.thenComparing(desc));
    System.out.println("natural+desc=" + tags);

    PriorityQueue<P> pq = new PriorityQueue<P>(ageThenName.reversed());
    pq.add(new P("z", 5));
    pq.add(new P("y", 3));
    pq.add(new P("x", 5));
    StringBuilder order = new StringBuilder();
    while (!pq.isEmpty()) order.append(pq.poll()).append(' ');
    System.out.println("pq=" + order.toString().trim());

    TreeMap<P, Integer> map = new TreeMap<P, Integer>(ageThenName);
    map.put(new P("m", 9), 1);
    map.put(new P("n", 2), 2);
    map.put(new P("o", 9), 3);
    map.put(new P("a", 9), 4);
    System.out.println("tree=" + map.keySet());
    System.out.println("done");
  }
}
