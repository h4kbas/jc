// MapCompute.java covers the Java 8 Map default methods on HashMap
// (putIfAbsent, compute/computeIfAbsent/computeIfPresent, merge, replace,
// conditional remove, forEach, replaceAll), ConcurrentHashMap search and
// TreeMap getOrDefault/clear.
import java.util.HashMap;
import java.util.Map;
import java.util.TreeMap;

public class MapCompute {
  public static void main(String[] a) {
    Map<String, Integer> m = new HashMap<String, Integer>();
    m.put("a", 1);
    System.out.println("pia=" + m.putIfAbsent("a", 9) + "," + m.putIfAbsent("b", 2));
    System.out.println("cia=" + m.computeIfAbsent("c", k -> k.length() * 10)
        + " getc=" + m.get("c") + " absent=" + m.computeIfAbsent("b", k -> 99));
    System.out.println("cip=" + m.computeIfPresent("a", (k, v) -> v + 10)
        + " removed=" + m.computeIfPresent("zz", (k, v) -> 1));
    System.out.println("compute=" + m.compute("b", (k, v) -> v * 5)
        + " null=" + m.compute("b", (k, v) -> null) + " hasB=" + m.containsKey("b"));
    System.out.println("merge=" + m.merge("a", 7, (x, y) -> x + y)
        + " new=" + m.merge("d", 4, (x, y) -> x + y));
    System.out.println("replace=" + m.replace("a", 100) + "," + m.replace("nope", 5));
    System.out.println("replaceKV=" + m.replace("a", 100, 1) + "," + m.replace("a", 100, 2)
        + " get=" + m.get("a"));
    System.out.println("removeKV=" + m.remove("a", 1) + "," + m.remove("d", 4) + " size=" + m.size());

    final int[] sum = new int[1];
    final StringBuilder keys = new StringBuilder();
    m.forEach((k, v) -> { sum[0] += v; keys.append(k); });
    System.out.println("forEach sum=" + sum[0] + " keys=" + keys);
    m.replaceAll((k, v) -> v + 1000);
    System.out.println("replaceAll=" + (m.get("c") == 1010) + " " + m.get("a"));
    java.util.concurrent.ConcurrentHashMap<String, Integer> cm = new java.util.concurrent.ConcurrentHashMap<String, Integer>();
    cm.put("x", 1);
    cm.put("y", 2);
    cm.put("z", 3);
    System.out.println("search=" + cm.search(1L, (k, v) -> v > 1 ? k : null)
        + " none=" + cm.search(1L, (k, v) -> null));

    TreeMap<Integer, String> t = new TreeMap<Integer, String>();
    t.put(1, "one");
    t.put(2, "two");
    System.out.println("tree=" + t.getOrDefault(1, "?") + "," + t.getOrDefault(9, "?"));
    t.clear();
    System.out.println("treeEmpty=" + t.isEmpty() + " size=" + t.size());
    System.out.println("done");
  }
}
