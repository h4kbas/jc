// TreeViewMutation.java covers live TreeMap range view mutation: writes,
// removals, clears and nested views update the backing map like the JDK.
import java.util.NavigableMap;
import java.util.SortedMap;
import java.util.TreeMap;

public class TreeViewMutation {
  public static void main(String[] a) {
    TreeMap<Integer, String> m = new TreeMap<Integer, String>();
    for (int i = 0; i < 10; i++) m.put(i, "v" + i);

    NavigableMap<Integer, String> sub = m.subMap(2, true, 7, true);
    sub.put(5, "changed");
    System.out.println("put-in sub=" + sub + " m5=" + m.get(5));
    try {
      sub.put(8, "bad");
      System.out.println("put-out=no-throw");
    } catch (IllegalArgumentException e) {
      System.out.println("put-out=IAE m8=" + m.get(8));
    }
    m.put(4, "root");
    System.out.println("root-to-view sub=" + sub + " has4=" + sub.get(4));
    System.out.println("remove-in=" + sub.remove(6) + " m6=" + m.get(6));
    System.out.println("remove-out=" + sub.remove(9) + " sub=" + sub);

    NavigableMap<Integer, String> head = m.headMap(5, true);
    head.put(5, "head-edge");
    System.out.println("head=" + head + " m5=" + m.get(5));
    try {
      head.put(6, "bad");
      System.out.println("head-out=no-throw");
    } catch (IllegalArgumentException e) {
      System.out.println("head-out=IAE");
    }

    NavigableMap<Integer, String> tail = m.tailMap(7, false);
    tail.put(8, "tail");
    System.out.println("tail=" + tail + " m8=" + m.get(8));
    try {
      tail.put(7, "bad");
      System.out.println("tail-out=no-throw");
    } catch (IllegalArgumentException e) {
      System.out.println("tail-out=IAE");
    }

    SortedMap<Integer, String> plainSub = m.subMap(1, 4);
    plainSub.put(3, "plain");
    System.out.println("plain-sub=" + plainSub + " m3=" + m.get(3));
    try {
      plainSub.put(4, "bad");
      System.out.println("plain-out=no-throw");
    } catch (IllegalArgumentException e) {
      System.out.println("plain-out=IAE");
    }

    NavigableMap<Integer, String> nested = sub.headMap(5, true);
    nested.put(3, "nested");
    System.out.println("nested=" + nested + " sub=" + sub + " m3=" + m.get(3));
    try {
      nested.put(6, "bad");
      System.out.println("nested-out=no-throw");
    } catch (IllegalArgumentException e) {
      System.out.println("nested-out=IAE");
    }

    NavigableMap<Integer, String> desc = m.descendingMap();
    desc.put(11, "desc");
    System.out.println("desc-first=" + desc.firstKey() + " m11=" + m.get(11));
    NavigableMap<Integer, String> dsub = desc.subMap(9, true, 3, true);
    dsub.put(7, "dsub");
    System.out.println("dsub=" + dsub + " m7=" + m.get(7));
    try {
      dsub.put(2, "bad");
      System.out.println("dsub-out=no-throw");
    } catch (IllegalArgumentException e) {
      System.out.println("dsub-out=IAE");
    }

    SortedMap<Integer, String> keys = m.subMap(2, 5);
    keys.keySet().remove(2);
    System.out.println("keyset-remove=" + keys + " m2=" + m.get(2));

    NavigableMap<Integer, String> clearView = m.subMap(3, true, 7, true);
    clearView.clear();
    System.out.println("cleared m=" + m + " view=" + clearView + " sub=" + sub);
    System.out.println("done");
  }
}
