import java.util.ArrayList;
import java.util.Collections;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;

// Core.java exercises the language and library surface that predates the I/O,
// thread and lambda milestones: generics, inner classes, arrays, strings,
// collections, exceptions and try-with-resources.
public class Core {
    static class Point implements Comparable<Point> {
        final int x, y;

        Point(int x, int y) {
            this.x = x;
            this.y = y;
        }

        public int compareTo(Point o) {
            if (x != o.x) return x < o.x ? -1 : 1;
            if (y != o.y) return y < o.y ? -1 : 1;
            return 0;
        }

        public String toString() {
            return "(" + x + "," + y + ")";
        }
    }

    static int sum(int[] xs) {
        int total = 0;
        for (int x : xs) total += x;
        return total;
    }

    static String classify(int n) {
        if (n < 0) return "negative";
        switch (n % 3) {
            case 0: return "zero";
            case 1: return "one";
            default: return "two";
        }
    }

    interface Shape {
        int area();
    }

    static class Square implements Shape {
        final int side;

        Square(int side) {
            this.side = side;
        }

        public int area() {
            return side * side;
        }
    }

    public static void main(String[] args) {
        int[] xs = {5, 3, 9, 1};
        System.out.println("sum=" + sum(xs));
        java.util.Arrays.sort(xs);
        System.out.println("sorted=" + xs[0] + xs[1] + xs[2] + xs[3]);

        Point[] ps = {new Point(2, 1), new Point(1, 5), new Point(1, 2)};
        java.util.Arrays.sort(ps);
        for (Point p : ps) System.out.println("point " + p);

        List<String> names = new ArrayList<String>();
        names.add("alpha");
        names.add("beta");
        names.add("gamma");
        System.out.println("names=" + names.size() + ":" + names.get(1));

        Map<String, Integer> freq = new HashMap<String, Integer>();
        for (int i = 0; i < 5; i++) {
            String k = "k" + (i % 3);
            Integer old = freq.get(k);
            freq.put(k, old == null ? 1 : old + 1);
        }
        System.out.println("freq size=" + freq.size());
        for (Map.Entry<String, Integer> e : freq.entrySet()) {
            System.out.println("entry " + e.getKey() + "=" + e.getValue());
        }

        Set<String> seen = Collections.newSetFromMap(new HashMap<String, Boolean>());
        seen.add("x");
        seen.add("x");
        seen.add("y");
        System.out.println("seen=" + seen.size() + " contains x=" + seen.contains("x"));

        for (int i = -1; i <= 3; i++) System.out.println(i + " -> " + classify(i));

        Shape s = new Square(6);
        System.out.println("area=" + s.area());

        try {
            System.out.println("div=" + (10 / (names.size() - 3)));
        } catch (ArithmeticException e) {
            System.out.println("caught " + e.getMessage());
        } finally {
            System.out.println("finally");
        }

        System.out.println("upper=" + "Mixed Case".toUpperCase());
        System.out.println("hex=" + Integer.toHexString(255));
    }
}
