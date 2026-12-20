import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
import java.util.ArrayDeque;
import java.util.Deque;
import java.util.HashMap;
import java.util.LinkedList;
import java.util.List;
import java.util.Map;
import java.util.Optional;
import java.util.TreeMap;
import java.util.TreeSet;

// CollectionsText.java covers the W4 milestone: collection utilities and
// views, Optional, String text APIs and the formatted-output subset.
public class CollectionsText {
    static class Person {
        final String name;
        final int age;

        Person(String name, int age) {
            this.name = name;
            this.age = age;
        }

        public String toString() {
            return name + "(" + age + ")";
        }
    }

    public static void main(String[] args) {
        List<String> words = new ArrayList<String>();
        words.add("pear");
        words.add("fig");
        words.add("apple");
        words.add("kiwi");
        System.out.println("words=" + words + " empty=" + words.isEmpty());

        Collections.sort(words);
        System.out.println("natural=" + words);

        Comparator<String> byLength = new Comparator<String>() {
            public int compare(String a, String b) {
                int d = Integer.compare(a.length(), b.length());
                return d != 0 ? d : a.compareTo(b);
            }
        };
        Collections.sort(words, byLength);
        System.out.println("byLength=" + words);

        Collections.reverse(words);
        System.out.println("reversed=" + words);
        Collections.swap(words, 0, 1);
        System.out.println("swapped=" + words);
        System.out.println("frequency=" + Collections.frequency(words, "fig"));
        System.out.println("emptyList=" + Collections.emptyList().size()
                + " singleton=" + Collections.singletonList("one"));
        List<String> frozen = Collections.unmodifiableList(words);
        System.out.println("unmodifiable=" + frozen.size());

        List<Person> people = new ArrayList<Person>();
        people.add(new Person("ana", 34));
        people.add(new Person("bo", 27));
        people.add(new Person("cy", 41));
        Collections.sort(people, new Comparator<Person>() {
            public int compare(Person a, Person b) {
                return Integer.compare(a.age, b.age);
            }
        });
        System.out.println("people=" + people);

        Map<String, Integer> stock = new HashMap<String, Integer>();
        stock.put("apple", 3);
        stock.put("fig", 7);
        System.out.println("stock=" + stock + " has7=" + stock.containsValue(7));
        System.out.println("getOrDefault=" + stock.getOrDefault("kiwi", -1)
                + "," + stock.getOrDefault("fig", -1));
        Map<String, Integer> copy = new HashMap<String, Integer>();
        copy.putAll(stock);
        System.out.println("copySize=" + copy.size() + " values=" + copy.values());
        System.out.println("removeKV=" + copy.remove("apple", 1) + "," + copy.remove("apple", 3)
                + " size=" + copy.size());
        System.out.println("mapIsEmpty=" + copy.isEmpty() + " emptyMap=" + Collections.emptyMap().isEmpty());

        Optional<String> some = Optional.of("value");
        Optional<String> none = Optional.empty();
        System.out.println("some=" + some.isPresent() + "," + some.get() + "," + some.orElse("x"));
        System.out.println("none=" + none.isPresent() + "," + none.orElse("fallback"));
        some.ifPresent(v -> System.out.println("present " + v));
        none.ifPresent(v -> System.out.println("never " + v));
        System.out.println("supplied=" + none.orElseGet(() -> "generated"));
        System.out.println("toText=" + some.toString());

        TreeMap<String, Integer> sorted = new TreeMap<String, Integer>();
        sorted.put("pear", 3);
        sorted.put("apple", 1);
        sorted.put("fig", 2);
        sorted.put("apple", 5);
        System.out.println("tree=" + sorted + " first=" + sorted.firstKey()
                + " last=" + sorted.lastKey() + " apple=" + sorted.get("apple"));
        System.out.println("treeKeys=" + sorted.keySet() + " removed=" + sorted.remove("pear"));

        TreeSet<Integer> nums = new TreeSet<Integer>();
        nums.add(5);
        nums.add(1);
        nums.add(9);
        nums.add(3);
        StringBuilder order = new StringBuilder();
        for (int n : nums) order.append(n);
        System.out.println("nums=" + nums + " order=" + order + " first=" + nums.first());

        LinkedList<String> queue = new LinkedList<String>();
        queue.add("b");
        queue.addFirst("a");
        queue.addLast("c");
        System.out.println("linked=" + queue + " first=" + queue.getFirst() + " poll=" + queue.poll() + " now=" + queue);

        ArrayDeque<Integer> stack = new ArrayDeque<Integer>();
        stack.push(1);
        stack.push(2);
        stack.push(3);
        StringBuilder popped = new StringBuilder();
        while (!stack.isEmpty()) popped.append(stack.pop());
        System.out.println("deque=" + stack + " popped=" + popped);
        Deque<String> deck = new ArrayDeque<String>();
        deck.addLast("x");
        deck.addFirst("w");
        System.out.println("deck=" + deck + " last=" + deck.peekLast());

        String csv = "ana,34;bo,27;cy,41";
        String[] rows = csv.split(";");
        StringBuilder report = new StringBuilder();
        int total = 0;
        for (int i = 0; i < rows.length; i++) {
            String[] kv = rows[i].split(",");
            int age = Integer.parseInt(kv[1]);
            total += age;
            report.append(String.format("%-4s %03d%n", kv[0], age));
        }
        System.out.print(report);
        System.out.println("total=" + total + " avg=" + String.format("%.2f", total / 3.0));

        System.out.println("matches=" + "abc123".matches("[a-z]+\\d+")
                + " digits=" + "a1b22c".replaceAll("\\d+", "#")
                + " first=" + "a1b22c".replaceFirst("\\d+", "#"));
        System.out.println("contains=" + csv.contains("bo,") + " lastIdx=" + csv.lastIndexOf(';')
                + " join=" + String.join("|", rows));
        System.out.println("parse=" + Boolean.parseBoolean("TRUE") + "," + Boolean.parseBoolean("no"));

        // Mini templating pass: replace {{name}} placeholders from a TreeMap.
        TreeMap<String, String> vars = new TreeMap<String, String>();
        vars.put("name", "Ada");
        vars.put("count", "3");
        String template = "Hello {{name}}, you have {{count}} messages.";
        StringBuilder out = new StringBuilder(template);
        int open = out.indexOf("{{");
        while (open >= 0) {
            int close = out.indexOf("}}");
            String key = out.substring(open + 2, close);
            String value = vars.get(key);
            out.replace(open, close + 2, value == null ? "?" : value);
            open = out.indexOf("{{");
        }
        System.out.println("rendered=" + out);

        // Mini parser: aggregate rows into a sorted report.
        String data = "north:12;east:7;north:5;south:9";
        TreeMap<String, Integer> totals = new TreeMap<String, Integer>();
        String[] parts = data.split(";");
        for (int i = 0; i < parts.length; i++) {
            String[] pair = parts[i].split(":");
            String key = pair[0].trim();
            int value = Integer.parseInt(pair[1].trim());
            Integer prev = totals.get(key);
            totals.put(key, prev == null ? value : prev + value);
        }
        StringBuilder summary = new StringBuilder();
        for (Map.Entry<String, Integer> e : totals.entrySet()) {
            summary.append(e.getKey()).append('=').append(e.getValue()).append(';');
        }
        System.out.println("parsed=" + summary + " first=" + totals.firstKey()
                + " largest=" + Collections.max(totals.values()));
        System.out.println("arrays=" + java.util.Arrays.toString(new int[]{3, 1, 2})
                + " list=" + java.util.Arrays.asList("a", "b")
                + " builder=" + new StringBuilder("hi").insert(0, '>').append('!').toString());
    }
}
