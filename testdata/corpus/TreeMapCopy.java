// TreeMapCopy.java covers the TreeMap(Map) and TreeMap(SortedMap) copy
// constructors, including natural ordering, comparator preservation and
// JDK null/exception behavior.
import java.util.Collections;
import java.util.Comparator;
import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.SortedMap;
import java.util.TreeMap;

public class TreeMapCopy {
  public static void main(String[] args) {
    Map<String, Integer> src = new LinkedHashMap<String, Integer>();
    src.put("b", 2);
    src.put("a", 1);
    src.put("c", null);
    TreeMap<String, Integer> natural = new TreeMap<String, Integer>(src);
    System.out.println("map=" + natural + " size=" + natural.size()
        + " hasC=" + natural.containsKey("c") + " c=" + natural.get("c")
        + " cmp=" + natural.comparator());

    TreeMap<String, Integer> reverse = new TreeMap<String, Integer>(Collections.reverseOrder());
    reverse.put("a", 1);
    reverse.put("b", 2);
    reverse.put("c", 3);
    TreeMap<String, Integer> fromSortedMapArg = new TreeMap<String, Integer>(reverse);
    System.out.println("map-from-reverse=" + fromSortedMapArg
        + " sameCmp=" + (fromSortedMapArg.comparator() == reverse.comparator()));

    TreeMap<String, Integer> sortedCopy =
        new TreeMap<String, Integer>((SortedMap<String, Integer>) reverse);
    System.out.println("sorted=" + sortedCopy
        + " sameCmp=" + (sortedCopy.comparator() == reverse.comparator())
        + " first=" + sortedCopy.firstKey());

    TreeMap<String, Integer> emptyReverse =
        new TreeMap<String, Integer>(Collections.<String>reverseOrder());
    TreeMap<String, Integer> emptyCopy =
        new TreeMap<String, Integer>((SortedMap<String, Integer>) emptyReverse);
    System.out.println("empty=" + emptyCopy.size()
        + " sameCmp=" + (emptyCopy.comparator() == emptyReverse.comparator()));

    TreeMap<String, Integer> naturalSource = new TreeMap<String, Integer>();
    naturalSource.put("y", 2);
    naturalSource.put("x", 1);
    TreeMap<String, Integer> naturalSorted =
        new TreeMap<String, Integer>((SortedMap<String, Integer>) naturalSource);
    System.out.println("naturalSorted=" + naturalSorted
        + " cmp=" + naturalSorted.comparator());

    SortedMap<String, Integer> wrapped = Collections.unmodifiableSortedMap(reverse);
    TreeMap<String, Integer> wrappedCopy =
        new TreeMap<String, Integer>(wrapped);
    System.out.println("wrapped=" + wrappedCopy
        + " sameCmp=" + (wrappedCopy.comparator() == reverse.comparator()));

    TreeMap<String, Integer> descendingCopy =
        new TreeMap<String, Integer>(reverse.descendingMap());
    System.out.println("descending=" + descendingCopy
        + " first=" + descendingCopy.firstKey()
        + " nonNullCmp=" + (descendingCopy.comparator() != null));

    Comparator<String> nullsFirst =
        Comparator.nullsFirst(Comparator.<String>naturalOrder());
    TreeMap<String, Integer> nullKeySource = new TreeMap<String, Integer>(nullsFirst);
    nullKeySource.put(null, 0);
    nullKeySource.put("a", 1);
    TreeMap<String, Integer> nullKeyCopy =
        new TreeMap<String, Integer>((SortedMap<String, Integer>) nullKeySource);
    System.out.println("nullKeySorted=" + nullKeyCopy + " hasNull="
        + nullKeyCopy.containsKey(null)
        + " sameCmp=" + (nullKeyCopy.comparator() == nullsFirst));

    try {
      new TreeMap<String, Integer>((Map<String, Integer>) null);
      System.out.println("nullMap=no-throw");
    } catch (NullPointerException e) {
      System.out.println("nullMap=NPE");
    }
    try {
      new TreeMap<String, Integer>((SortedMap<String, Integer>) null);
      System.out.println("nullSorted=no-throw");
    } catch (NullPointerException e) {
      System.out.println("nullSorted=NPE");
    }
    Map<String, Integer> withNullKey = new HashMap<String, Integer>();
    withNullKey.put("a", 1);
    withNullKey.put(null, 9);
    try {
      new TreeMap<String, Integer>(withNullKey);
      System.out.println("nullKeyMap=no-throw");
    } catch (NullPointerException e) {
      System.out.println("nullKeyMap=NPE");
    }
    try {
      new TreeMap<String, Integer>((Map<String, Integer>) nullKeySource);
      System.out.println("nullKeyMapCustom=no-throw");
    } catch (NullPointerException e) {
      System.out.println("nullKeyMapCustom=NPE");
    }
    System.out.println("done");
  }
}
