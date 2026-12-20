// TreeRanges.java covers TreeMap range views: subMap/headMap/tailMap (with
// inclusive flags) and descendingMap.
import java.util.NavigableMap;
import java.util.SortedMap;
import java.util.TreeMap;

public class TreeRanges {
  public static void main(String[] a) {
    TreeMap<Integer, String> m = new TreeMap<Integer, String>();
    for (int i = 0; i < 12; i++) m.put(i, "v" + i);
    System.out.println("all=" + m);
    SortedMap<Integer, String> sub = m.subMap(3, 8);
    System.out.println("sub=" + sub + " size=" + sub.size() + " first=" + sub.firstKey()
        + " get5=" + sub.get(5) + " has8=" + sub.containsKey(8));
    NavigableMap<Integer, String> ns = m.subMap(3, true, 8, true);
    System.out.println("incl=" + ns + " first=" + ns.firstKey() + " last=" + ns.lastKey());
    System.out.println("head=" + m.headMap(4) + " headIncl=" + m.headMap(4, true));
    System.out.println("tail=" + m.tailMap(9) + " tailExcl=" + m.tailMap(9, false));
    System.out.println("desc=" + m.descendingMap() + " first=" + m.descendingMap().firstKey());
    TreeMap<String, Integer> byName = new TreeMap<String, Integer>();
    byName.put("pear", 3);
    byName.put("apple", 1);
    byName.put("fig", 2);
    byName.put("kiwi", 4);
    System.out.println("names=" + byName.subMap("b", "p") + " head=" + byName.headMap("f")
        + " tail=" + byName.tailMap("f"));
    System.out.println("empty=" + m.subMap(20, 30).size() + " done");
  }
}
