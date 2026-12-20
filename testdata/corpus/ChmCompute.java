// ConcurrentHashMap compute family, replace and conditional remove.
import java.util.concurrent.ConcurrentHashMap;

public class ChmCompute {
  public static void main(String[] a) {
    ConcurrentHashMap<String, Integer> m = new ConcurrentHashMap<String, Integer>();
    m.put("a", 1);
    System.out.println("getOrDefault=" + m.getOrDefault("a", 9) + "," + m.getOrDefault("z", 9));
    System.out.println("putIfAbsent=" + m.putIfAbsent("a", 2) + " now=" + m.get("a"));
    System.out.println("replace=" + m.replace("a", 5) + " now=" + m.get("a")
        + " cond=" + m.replace("a", 4, 6) + " after=" + m.get("a"));
    System.out.println("removeCond=" + m.remove("a", 1) + "," + m.remove("a", 6) + " size=" + m.size());
    m.put("k", 10);
    System.out.println("computeIfPresent=" + m.computeIfPresent("k", (key, v) -> v + 5)
        + " compAbsent=" + m.computeIfAbsent("k", key -> 99)
        + " new=" + m.computeIfAbsent("n", key -> key.length() * 100));
    System.out.println("computeNull=" + m.compute("n", (key, v) -> null) + " hasN=" + m.containsKey("n"));
    m.put("c", 3);
    System.out.println("compute=" + m.compute("c", (key, v) -> v * 7));
    m.put("m", 1);
    System.out.println("merge=" + m.merge("m", 4, (x, y) -> x + y)
        + " merge2=" + m.merge("m", 4, (x, y) -> x * y));
    System.out.println("mergeNew=" + m.merge("fresh", 2, (x, y) -> x + y));
    System.out.println("getOrDefaultMissing=" + m.getOrDefault("nope", 42) + " size=" + m.size());
    System.out.println("done");
  }
}
