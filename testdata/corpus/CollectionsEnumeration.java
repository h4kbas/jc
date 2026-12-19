import java.util.AbstractCollection;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collection;
import java.util.Collections;
import java.util.Enumeration;
import java.util.Iterator;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.NoSuchElementException;
import java.util.Set;

public class CollectionsEnumeration {
    static class Custom extends AbstractCollection<String> {
        final List<String> items = new ArrayList<String>(Arrays.asList("x", "y"));
        public Iterator<String> iterator() {
            return new Iterator<String>() {
                int i = 0;
                public boolean hasNext() { return i < items.size(); }
                public String next() {
                    if (i >= items.size()) throw new NoSuchElementException();
                    return items.get(i++);
                }
            };
        }
        public int size() { return items.size(); }
    }

    static void dump(String label, Collection<String> c) {
        Enumeration<String> e = Collections.enumeration(c);
        StringBuilder sb = new StringBuilder(label).append('=');
        boolean first = true;
        while (e.hasMoreElements()) {
            if (!first) sb.append(',');
            first = false;
            sb.append(e.nextElement());
        }
        System.out.println(sb);
    }

    public static void main(String[] args) {
        dump("list", Arrays.asList("a", "b", "c"));
        dump("empty", new ArrayList<String>());
        Set<String> set = new LinkedHashSet<String>(Arrays.asList("s1", "s2", "s3"));
        dump("set", set);
        dump("custom", new Custom());

        Custom live = new Custom();
        live.items.clear();
        live.items.add("one");
        live.items.add("two");
        Enumeration<String> e = Collections.enumeration(live);
        System.out.println("first=" + e.nextElement());
        live.items.add("three");
        StringBuilder rest = new StringBuilder();
        while (e.hasMoreElements()) rest.append(e.nextElement()).append(';');
        System.out.println("rest=" + rest + ":" + e.hasMoreElements());
        try {
            e.nextElement();
            System.out.println("bad");
        } catch (NoSuchElementException ex) {
            System.out.println("exhausted");
        }
        try {
            Collections.enumeration(null);
            System.out.println("bad");
        } catch (NullPointerException ex) {
            System.out.println("null");
        }

        Collection<Integer> custom = new AbstractCollection<Integer>() {
            public Iterator<Integer> iterator() {
                return new Iterator<Integer>() {
                    int i = 0;
                    public boolean hasNext() { return i < 3; }
                    public Integer next() {
                        if (i >= 3) throw new NoSuchElementException();
                        return i++;
                    }
                };
            }
            public int size() { return 3; }
        };
        Enumeration<Integer> ce = Collections.enumeration(custom);
        System.out.println("iter=" + ce.nextElement() + ce.nextElement()
                + ce.hasMoreElements() + ce.nextElement() + ce.hasMoreElements());
        System.out.println("isEnum=" + (ce instanceof Enumeration));
    }
}
