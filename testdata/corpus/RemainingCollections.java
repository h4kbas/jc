import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.BitSet;
import java.util.Collection;
import java.util.Collections;
import java.util.Deque;
import java.util.EnumMap;
import java.util.EnumSet;
import java.util.HashMap;
import java.util.HashSet;
import java.util.IdentityHashMap;
import java.util.Iterator;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.NavigableSet;
import java.util.Set;
import java.util.SortedMap;
import java.util.SortedSet;
import java.util.TreeMap;
import java.util.TreeSet;
import java.util.WeakHashMap;

// RemainingCollections.java covers the W4 collections tail: BitSet, EnumMap,
// EnumSet, WeakHashMap, IdentityHashMap, LinkedHashMap access order,
// ArrayDeque edge cases and unmodifiable/synchronized collection wrappers.
public class RemainingCollections {
    enum Color { RED, GREEN, BLUE, GOLD }

    static class Key {
        final int id;
        Key(int id) { this.id = id; }
        public String toString() { return "K" + id; }
    }

    static class LRU extends LinkedHashMap<String, Integer> {
        final int capacity;
        LRU(int capacity) {
            super(16, 0.75f, true);
            this.capacity = capacity;
        }
        protected boolean removeEldestEntry(Map.Entry<String, Integer> eldest) {
            return size() > capacity;
        }
    }

    static void bitSetChecks() {
        BitSet b = new BitSet();
        System.out.println("bitset.empty=" + b + " size=" + b.size() + " len=" + b.length()
                + " card=" + b.cardinality() + " isEmpty=" + b.isEmpty());
        BitSet sized = new BitSet(100);
        System.out.println("bitset.sized=" + sized.size() + " zero=" + new BitSet(0).size());
        b.set(1);
        b.set(3);
        b.set(65);
        b.set(70, 73);
        System.out.println("bitset.basic=" + b + " len=" + b.length() + " size=" + b.size()
                + " card=" + b.cardinality() + " get=" + b.get(3) + "," + b.get(4)
                + " hash=" + b.hashCode());
        System.out.println("bitset.next=" + b.nextSetBit(2) + "," + b.nextClearBit(1)
                + " prev=" + b.previousSetBit(64) + "," + b.previousClearBit(66));
        b.clear(3);
        b.flip(2);
        b.flip(67, 69);
        System.out.println("bitset.edited=" + b);
        b.clear(60, 66);
        b.clear();
        System.out.println("bitset.cleared=" + b + " empty=" + b.isEmpty());
        b.set(2, 5);
        System.out.println("bitset.range=" + b + " slice=" + b.get(3, 6));
        b.set(4, false);
        System.out.println("bitset.value=" + b + " clearRange=" + applyClear(b));
        BitSet other = new BitSet();
        other.set(1);
        other.set(4);
        BitSet inter = (BitSet) b.clone();
        inter.and(other);
        BitSet uni = (BitSet) b.clone();
        uni.or(other);
        BitSet x = (BitSet) b.clone();
        x.xor(other);
        BitSet diff = (BitSet) b.clone();
        diff.andNot(other);
        System.out.println("bitset.ops=" + inter + " " + uni + " " + x + " " + diff
                + " intersects=" + b.intersects(other) + " eq=" + b.equals((BitSet) b.clone()));
        long[] longs = b.toLongArray();
        byte[] bytes = b.toByteArray();
        System.out.println("bitset.arrays=" + Arrays.toString(longs) + " " + Arrays.toString(bytes)
                + " roundLong=" + BitSet.valueOf(longs) + " roundByte=" + BitSet.valueOf(bytes));
        System.out.println("bitset.stream=" + Arrays.toString(b.stream().toArray()));
    }

    static String applyClear(BitSet b) {
        b.clear(1, 3);
        return b.toString();
    }

    static void enumChecks() {
        EnumSet<Color> none = EnumSet.noneOf(Color.class);
        EnumSet<Color> all = EnumSet.allOf(Color.class);
        EnumSet<Color> set = EnumSet.of(Color.BLUE, Color.RED);
        System.out.println("enumset.none=" + none + " all=" + all + " set=" + set
                + " size=" + set.size() + " hasRed=" + set.contains(Color.RED));
        EnumSet<Color> three = EnumSet.of(Color.GOLD, Color.GREEN, Color.BLUE);
        System.out.println("enumset.three=" + three + " range=" + EnumSet.range(Color.GREEN, Color.GOLD)
                + " comp=" + EnumSet.complementOf(set));
        set.add(Color.GREEN);
        System.out.println("enumset.add=" + set + " remove=" + set.remove(Color.RED) + " " + set
                + " containsAll=" + set.containsAll(EnumSet.of(Color.GREEN, Color.BLUE)));
        set.addAll(Arrays.asList(Color.RED, Color.GOLD));
        System.out.println("enumset.addAll=" + set + " retain=" + set.retainAll(EnumSet.of(Color.RED, Color.BLUE))
                + " " + set);
        set.removeAll(EnumSet.of(Color.RED));
        System.out.println("enumset.removeAll=" + set + " copy=" + EnumSet.copyOf(set)
                + " collCopy=" + EnumSet.copyOf(Arrays.asList(Color.GOLD, Color.GREEN))
                + " clone=" + set.clone());
        Color[] arr = set.toArray(new Color[0]);
        System.out.println("enumset.array=" + Arrays.toString(arr) + " empty=" + none.isEmpty());

        EnumMap<Color, Integer> map = new EnumMap<Color, Integer>(Color.class);
        map.put(Color.BLUE, 3);
        map.put(Color.RED, 1);
        map.put(Color.BLUE, 4);
        System.out.println("enummap=" + map + " size=" + map.size() + " get=" + map.get(Color.BLUE)
                + " has=" + map.containsKey(Color.RED) + " hasValue=" + map.containsValue(4));
        System.out.println("enummap.keys=" + map.keySet() + " values=" + map.values()
                + " entries=" + map.entrySet());
        Map<Color, Integer> copy = new EnumMap<Color, Integer>(map);
        Map<Color, Integer> fromMap = new EnumMap<Color, Integer>(new HashMap<Color, Integer>(map));
        System.out.println("enummap.copy=" + copy + " fromMap=" + fromMap + " eq=" + copy.equals(fromMap)
                + " clone=" + map.clone());
        map.remove(Color.BLUE);
        System.out.println("enummap.removed=" + map + " absent=" + map.get(Color.GOLD)
                + " default=" + map.getOrDefault(Color.GOLD, -1));
    }

    static void mapChecks() {
        IdentityHashMap<String, Integer> id = new IdentityHashMap<String, Integer>();
        String a = new String("same");
        String b = new String("same");
        id.put(a, 10);
        id.put(b, 20);
        id.put(null, 30);
        System.out.println("identity.size=" + id.size() + " a=" + id.get(a) + " b=" + id.get(b)
                + " null=" + id.get(null) + " keyEq=" + a.equals(b));
        id.remove(b);
        System.out.println("identity.removed=" + id.size() + " hasB=" + id.containsKey(b));

        HashMap<String, Integer> normal = new HashMap<String, Integer>();
        normal.put(a, 10);
        normal.put(b, 20);
        System.out.println("identity.normalSize=" + normal.size());

        LinkedHashMap<String, Integer> ins = new LinkedHashMap<String, Integer>();
        ins.put("a", 1);
        ins.put("b", 2);
        ins.put("c", 3);
        ins.get("a");
        ins.put("b", 4);
        System.out.println("linked.insertion=" + ins + " removed=" + ins.remove("a") + " " + ins);
        LinkedHashMap<String, Integer> access = new LinkedHashMap<String, Integer>(16, 0.75f, true);
        access.put("a", 1);
        access.put("b", 2);
        access.put("c", 3);
        access.get("a");
        access.getOrDefault("b", -1);
        access.put("c", 30);
        System.out.println("linked.access=" + access + " first=" + access.keySet().iterator().next());
        LRU lru = new LRU(2);
        lru.put("x", 1);
        lru.put("y", 2);
        lru.get("x");
        lru.put("z", 3);
        System.out.println("linked.lru=" + lru + " size=" + lru.size());

        WeakHashMap<Object, String> weak = new WeakHashMap<Object, String>();
        weak.put(null, "null-key");
        weak.put("kept", "string-key");
        System.out.println("weak.basic=" + weak.size() + " null=" + weak.get(null)
                + " kept=" + weak.get("kept") + " containsKept=" + weak.containsKey("kept"));
        weak.remove(null);
        System.out.println("weak.removed=" + weak.size() + " containsKept=" + weak.containsKey("kept")
                + " absent=" + weak.get("missing"));
        weak.clear();
        System.out.println("weak.cleared=" + weak.size() + " empty=" + weak.isEmpty());
    }

    static void dequeChecks() {
        ArrayDeque<String> dq = new ArrayDeque<String>(Arrays.asList("a", "b", "c"));
        dq.addFirst("z");
        dq.addLast("y");
        dq.offerFirst("f");
        dq.offerLast("l");
        System.out.println("deque.basic=" + dq + " first=" + dq.peekFirst() + " last=" + dq.peekLast()
                + " size=" + dq.size() + " get=" + dq.getFirst() + "," + dq.getLast());
        StringBuilder rev = new StringBuilder();
        Iterator<String> it = dq.descendingIterator();
        while (it.hasNext()) rev.append(it.next());
        System.out.println("deque.desc=" + rev + " remFirst=" + dq.removeFirstOccurrence("b")
                + " remLast=" + dq.removeLastOccurrence("a") + " now=" + dq);
        dq.removeFirst();
        dq.removeLast();
        System.out.println("deque.ends=" + dq + " poll=" + dq.pollFirst() + " " + dq.pollLast() + " " + dq);
        ArrayDeque<String> grown = new ArrayDeque<String>(2);
        for (int i = 0; i < 80; i++) grown.add("v" + i);
        for (int i = 0; i < 60; i++) grown.pollFirst();
        for (int i = 0; i < 40; i++) grown.addFirst("f" + i);
        grown.addAll(Arrays.asList("tail1", "tail2"));
        System.out.println("deque.grown=" + grown.size() + " first=" + grown.peekFirst()
                + " last=" + grown.peekLast() + " has=" + grown.contains("v79"));
        ArrayDeque<String> empty = new ArrayDeque<String>();
        try { empty.removeFirst(); System.out.println("bad"); } catch (java.util.NoSuchElementException e) { System.out.println("deque.emptyRemove"); }
        try { empty.removeLast(); System.out.println("bad"); } catch (java.util.NoSuchElementException e) { System.out.println("deque.emptyRemoveLast"); }
        try { empty.pop(); System.out.println("bad"); } catch (java.util.NoSuchElementException e) { System.out.println("deque.emptyPop"); }
        try { empty.add(null); System.out.println("bad"); } catch (NullPointerException e) { System.out.println("deque.null"); }
        try { empty.offerFirst(null); System.out.println("bad"); } catch (NullPointerException e) { System.out.println("deque.nullFirst"); }
        Deque<Integer> stack = new ArrayDeque<Integer>();
        stack.push(1);
        stack.push(2);
        stack.push(3);
        System.out.println("deque.stack=" + stack + " pop=" + stack.pop() + " now=" + stack);
    }

    static void wrapperChecks() {
        List<String> baseList = new ArrayList<String>(Arrays.asList("a", "b"));
        List<String> ul = Collections.unmodifiableList(baseList);
        baseList.add("c");
        System.out.println("wrap.ulist=" + ul + " size=" + ul.size() + " get=" + ul.get(1)
                + " contains=" + ul.contains("c"));
        try { ul.add("d"); System.out.println("bad"); } catch (UnsupportedOperationException e) { System.out.println("wrap.listAdd"); }
        try { ul.set(0, "x"); System.out.println("bad"); } catch (UnsupportedOperationException e) { System.out.println("wrap.listSet"); }
        try { ul.remove(0); System.out.println("bad"); } catch (UnsupportedOperationException e) { System.out.println("wrap.listRemove"); }
        try { ul.remove("zzz"); System.out.println("bad"); } catch (UnsupportedOperationException e) { System.out.println("wrap.listRemoveAbsent"); }
        try { ul.remove("b"); System.out.println("bad"); } catch (UnsupportedOperationException e) { System.out.println("wrap.listRemovePresent"); }
        try { Collections.reverse(ul); System.out.println("bad"); } catch (UnsupportedOperationException e) { System.out.println("wrap.listReverse"); }
        Iterator<String> li = ul.iterator();
        li.next();
        try { li.remove(); System.out.println("bad"); } catch (UnsupportedOperationException e) { System.out.println("wrap.iterRemove"); }

        Set<String> baseSet = new HashSet<String>(Arrays.asList("p", "q"));
        Set<String> us = Collections.unmodifiableSet(baseSet);
        baseSet.add("r");
        System.out.println("wrap.uset=" + us + " has=" + us.contains("r"));
        try { us.add("z"); System.out.println("bad"); } catch (UnsupportedOperationException e) { System.out.println("wrap.setAdd"); }
        try { us.remove("p"); System.out.println("bad"); } catch (UnsupportedOperationException e) { System.out.println("wrap.setRemove"); }
        try { us.clear(); System.out.println("bad"); } catch (UnsupportedOperationException e) { System.out.println("wrap.setClear"); }

        Map<String, Integer> baseMap = new HashMap<String, Integer>();
        baseMap.put("x", 1);
        Map<String, Integer> um = Collections.unmodifiableMap(baseMap);
        baseMap.put("y", 2);
        System.out.println("wrap.umap=" + um + " keys=" + um.keySet() + " values=" + um.values()
                + " get=" + um.get("x") + " has=" + um.containsKey("y"));
        try { um.put("z", 3); System.out.println("bad"); } catch (UnsupportedOperationException e) { System.out.println("wrap.mapPut"); }
        try { um.remove("x"); System.out.println("bad"); } catch (UnsupportedOperationException e) { System.out.println("wrap.mapRemove"); }
        try { um.clear(); System.out.println("bad"); } catch (UnsupportedOperationException e) { System.out.println("wrap.mapClear"); }
        try { um.get("x"); um.replace("x", 9); System.out.println("bad"); } catch (UnsupportedOperationException e) { System.out.println("wrap.mapReplace"); }
        try { um.keySet().add("z"); System.out.println("bad"); } catch (UnsupportedOperationException e) { System.out.println("wrap.keysetAdd"); }
        try { um.entrySet().iterator().next().setValue(9); System.out.println("bad"); } catch (UnsupportedOperationException e) { System.out.println("wrap.entrySetValue"); }
        Collection<String> uc = Collections.unmodifiableCollection(baseList);
        System.out.println("wrap.ucoll=" + uc + " size=" + uc.size());
        try { uc.add("z"); System.out.println("bad"); } catch (UnsupportedOperationException e) { System.out.println("wrap.collAdd"); }

        List<String> sl = Collections.synchronizedList(new ArrayList<String>());
        sl.add("one");
        sl.add("two");
        System.out.println("wrap.slist=" + sl + " size=" + sl.size() + " removed=" + sl.remove("one") + " " + sl);
        Map<String, Integer> sm = Collections.synchronizedMap(new HashMap<String, Integer>());
        sm.put("k", 5);
        System.out.println("wrap.smap=" + sm + " get=" + sm.get("k") + " pia=" + sm.putIfAbsent("k", 9));
        Set<String> ss = Collections.synchronizedSet(new HashSet<String>());
        ss.add("s");
        System.out.println("wrap.sset=" + ss + " size=" + ss.size());

        TreeSet<String> ts = new TreeSet<String>(Arrays.asList("c", "a", "b"));
        SortedSet<String> sorted = Collections.unmodifiableSortedSet(ts);
        NavigableSet<String> nav = Collections.unmodifiableNavigableSet(new TreeSet<String>(ts));
        System.out.println("wrap.sortedSet=" + sorted + " first=" + sorted.first()
                + " last=" + sorted.last() + " navFirst=" + nav.first());
        try { sorted.add("d"); System.out.println("bad"); } catch (UnsupportedOperationException e) { System.out.println("wrap.sortedSetAdd"); }

        TreeMap<String, Integer> tm = new TreeMap<String, Integer>();
        tm.put("b", 2);
        tm.put("a", 1);
        SortedMap<String, Integer> sortedMap = Collections.unmodifiableSortedMap(tm);
        System.out.println("wrap.sortedMap=" + sortedMap + " first=" + sortedMap.firstKey()
                + " last=" + sortedMap.lastKey() + " head=" + sortedMap.headMap("b"));
        try { sortedMap.put("c", 3); System.out.println("bad"); } catch (UnsupportedOperationException e) { System.out.println("wrap.sortedMapPut"); }
    }

    public static void main(String[] args) {
        bitSetChecks();
        enumChecks();
        mapChecks();
        dequeChecks();
        wrapperChecks();
    }
}
