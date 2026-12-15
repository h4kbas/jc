// MapScale.java stresses the map index: many inserts, lookups, updates and
// removals on HashMap/HashSet/ConcurrentHashMap/Properties while keeping
// insertion order for iteration.
import java.util.HashMap;
import java.util.HashSet;
import java.util.Map;
import java.util.Properties;
import java.util.Set;
import java.util.concurrent.ConcurrentHashMap;

public class MapScale {
  public static void main(String[] a) {
    Map<Integer, String> m = new HashMap<Integer, String>();
    for (int i = 0; i < 5000; i++) m.put(i, "v" + i);
    int found = 0;
    for (int i = 0; i < 5000; i += 3) if (m.containsKey(i)) found++;
    System.out.println("size=" + m.size() + " found=" + found + " get=" + m.get(4321)
        + " missing=" + m.get(9999));
    for (int i = 0; i < 5000; i += 2) m.remove(i);
    System.out.println("after remove=" + m.size() + " has2=" + m.containsKey(2)
        + " has3=" + m.containsKey(3));
    m.put(1, "updated");
    int first = -1;
    for (Map.Entry<Integer, String> e : m.entrySet()) {
      first = e.getKey();
      break;
    }
    System.out.println("firstKey=" + first + " one=" + m.get(1));

    Set<String> set = new HashSet<String>();
    for (int i = 0; i < 2000; i++) set.add("s" + i);
    int dup = 0;
    for (int i = 0; i < 2000; i += 4) if (!set.add("s" + i)) dup++;
    System.out.println("set=" + set.size() + " dups=" + dup + " has1999=" + set.contains("s1999"));

    ConcurrentHashMap<String, Integer> chm = new ConcurrentHashMap<String, Integer>();
    for (int i = 0; i < 1000; i++) chm.put("k" + i, i);
    long sum = 0;
    for (int i = 0; i < 1000; i++) sum += chm.get("k" + i);
    System.out.println("chm=" + chm.size() + " sum=" + sum + " contains=" + chm.containsKey("k500"));

    Properties p = new Properties();
    for (int i = 0; i < 300; i++) p.setProperty("p" + i, "x" + i);
    System.out.println("props=" + p.size() + " p299=" + p.getProperty("p299")
        + " missing=" + p.getProperty("nope"));
    StringBuilder order = new StringBuilder();
    for (int i = 0; i < 5; i++) order.append(m.containsKey(i * 2 + 3) ? 'y' : 'n');
    System.out.println("order=" + order + " done");
  }
}
