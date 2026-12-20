// release: 21
// CollectionFactories21.java covers Java 9+ List.of/Set.of/Map.of fixed and
// List/Set varargs overloads, Map.entry/ofEntries and the copyOf factories.
import java.util.ArrayList;
import java.util.Iterator;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.TreeMap;
import java.util.TreeSet;

public class CollectionFactories21 {
  static String sorted(Map<String, Integer> m) {
    TreeMap<String, Integer> t = new TreeMap<String, Integer>();
    t.putAll(m);
    return t.toString();
  }

  public static void main(String[] args) {
    List<Integer> l0 = List.of();
    List<Integer> l1 = List.of(1);
    List<Integer> l4 = List.of(1, 2, 3, 4);
    List<Integer> l10 = List.of(1, 2, 3, 4, 5, 6, 7, 8, 9, 10);
    List<Integer> l11 = List.of(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11);
    System.out.println("list.empty=" + l0 + " size=" + l0.size());
    System.out.println("list.fixed=" + l1 + "|" + l4 + "|" + l10);
    System.out.println("list.varargs=" + l11 + " last=" + l11.get(10));

    Set<Integer> s0 = Set.of();
    Set<Integer> s1 = Set.of(1);
    Set<Integer> s3 = Set.of(1, 2, 3);
    Set<Integer> s10 = Set.of(1, 2, 3, 4, 5, 6, 7, 8, 9, 10);
    Set<Integer> s11 = Set.of(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11);
    System.out.println("set.empty=" + s0.isEmpty() + " one=" + s1 + " contains=" + s1.contains(1));
    System.out.println("set.fixed=" + new TreeSet<Integer>(s3) + " size10=" + s10.size()
        + " has10=" + s10.contains(10) + " size11=" + s11.size() + " has11=" + s11.contains(11));

    Map<String, Integer> m0 = Map.of();
    Map<String, Integer> m1 = Map.of("a", 1);
    Map<String, Integer> m2 = Map.of("a", 1, "b", 2);
    Map<String, Integer> m10 = Map.of(
        "k0", 0, "k1", 1, "k2", 2, "k3", 3, "k4", 4,
        "k5", 5, "k6", 6, "k7", 7, "k8", 8, "k9", 9);
    Map<String, Integer> m11 = Map.ofEntries(
        Map.entry("k0", 0), Map.entry("k1", 1), Map.entry("k2", 2),
        Map.entry("k3", 3), Map.entry("k4", 4), Map.entry("k5", 5),
        Map.entry("k6", 6), Map.entry("k7", 7), Map.entry("k8", 8),
        Map.entry("k9", 9), Map.entry("k10", 10));
    System.out.println("map.empty=" + m0.isEmpty() + " one=" + sorted(m1));
    System.out.println("map.fixed=" + sorted(m2));
    System.out.println("map.fixed10=" + m10.size() + " k9=" + m10.get("k9"));
    System.out.println("map.entries11=" + m11.size() + " k10=" + m11.get("k10")
        + " keys=" + m11.keySet().contains("k0"));

    Map<String, Integer> entries = Map.ofEntries(
        Map.entry("x", 10), Map.entry("y", 20), Map.entry("z", 30));
    Map.Entry<String, Integer> pe = Map.entry("p", 7);
    System.out.println("entries=" + sorted(entries)
        + " key=" + pe.getKey() + " value=" + pe.getValue());

    ArrayList<String> base = new ArrayList<String>();
    base.add("a");
    base.add("b");
    List<String> lc = List.copyOf(base);
    Set<String> sc = Set.copyOf(base);
    base.add("c");
    System.out.println("copy.list=" + lc + " set=" + new TreeSet<String>(sc));

    ArrayList<String> dups = new ArrayList<String>();
    dups.add("a");
    dups.add("a");
    dups.add("b");
    System.out.println("copy.setDedup=" + new TreeSet<String>(Set.copyOf(dups)));

    LinkedHashMap<String, Integer> source = new LinkedHashMap<String, Integer>();
    source.put("one", 1);
    source.put("two", 2);
    Map<String, Integer> mc = Map.copyOf(source);
    source.put("three", 3);
    System.out.println("copy.map=" + sorted(mc));

    try { List.of("a").add("b"); System.out.println("bad"); }
    catch (UnsupportedOperationException e) { System.out.println("immutable.listAdd"); }
    try { List.of("a").set(0, "b"); System.out.println("bad"); }
    catch (UnsupportedOperationException e) { System.out.println("immutable.listSet"); }
    try { Set.of("a").add("b"); System.out.println("bad"); }
    catch (UnsupportedOperationException e) { System.out.println("immutable.setAdd"); }
    try { Map.of("a", 1).put("b", 2); System.out.println("bad"); }
    catch (UnsupportedOperationException e) { System.out.println("immutable.mapPut"); }
    try { Map.of("a", 1).remove("a"); System.out.println("bad"); }
    catch (UnsupportedOperationException e) { System.out.println("immutable.mapRemove"); }
    try { Iterator<String> it = List.of("a").iterator(); it.next(); it.remove(); System.out.println("bad"); }
    catch (UnsupportedOperationException e) { System.out.println("immutable.iterRemove"); }
    try { Map.entry("a", 1).setValue(2); System.out.println("bad"); }
    catch (UnsupportedOperationException e) { System.out.println("immutable.entrySetValue"); }

    String nil = null;
    try { List.of(nil); System.out.println("bad"); }
    catch (NullPointerException e) { System.out.println("null.list"); }
    try { Set.of("a", nil); System.out.println("bad"); }
    catch (NullPointerException e) { System.out.println("null.set"); }
    try { Map.of("a", nil); System.out.println("bad"); }
    catch (NullPointerException e) { System.out.println("null.map"); }
    try { Map.of(nil, 1); System.out.println("bad"); }
    catch (NullPointerException e) { System.out.println("null.mapKey"); }
    try { Map.entry(nil, 1); System.out.println("bad"); }
    catch (NullPointerException e) { System.out.println("null.entryKey"); }
    try { List.copyOf(dups).add("z"); System.out.println("bad"); }
    catch (UnsupportedOperationException e) { System.out.println("immutable.copyList"); }
    try { Set.of("a", "a"); System.out.println("bad"); }
    catch (IllegalArgumentException e) { System.out.println("dup.set"); }
    try { Map.of("a", 1, "a", 2); System.out.println("bad"); }
    catch (IllegalArgumentException e) { System.out.println("dup.map"); }
    try { Map.ofEntries(Map.entry("a", 1), Map.entry("a", 2)); System.out.println("bad"); }
    catch (IllegalArgumentException e) { System.out.println("dup.entries"); }
    try { List<Integer> l13 = List.of(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13);
          System.out.println("varargs13=" + l13.size() + " last=" + l13.get(12)); }
    catch (RuntimeException e) { System.out.println("bad.varargs13"); }
    System.out.println("done");
  }
}
