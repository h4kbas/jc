interface Shape { int area(); }

abstract class Base implements Shape {
    String name;
    Base(String n) { this.name = n; }
    public String toString() { return name + "(" + area() + ")"; }
}

class Rect extends Base {
    int w, h;
    Rect(int w, int h) { super("rect"); this.w = w; this.h = h; }
    public int area() { return w * h; }
}

class Square extends Rect {
    Square(int s) { super(s, s); }
    public String toString() { return "sq" + super.toString(); }
}

public class Tour {
    static int fib(int n) {
        if (n < 2) return n;
        return fib(n - 1) + fib(n - 2);
    }

    static int sum(int[] xs) {
        int s = 0;
        for (int i = 0; i < xs.length; i++) s += xs[i];
        return s;
    }

    static int safeDiv(int a, int b) {
        try {
            return a / b;
        } catch (ArithmeticException e) {
            System.out.println("caught: " + e.getMessage());
            return -1;
        } finally {
            System.out.println("finally");
        }
    }

    static void boom(int depth) {
        try {
            if (depth == 0) throw new RuntimeException("boom at 0");
            boom(depth - 1);
        } finally {
            System.out.println("unwind " + depth);
        }
    }

    public static void main(String[] args) {
        System.out.println("fib(10) = " + fib(10));
        int[] xs = {1, 2, 3, 4, 5};
        System.out.println("sum = " + sum(xs));
        Shape[] shapes = new Shape[]{new Rect(2, 3), new Square(4)};
        long total = 0;
        for (Shape s : shapes) {
            System.out.println(s.toString());
            total += s.area();
        }
        System.out.println("total = " + total);
        System.out.println("div = " + safeDiv(10, 0));
        try {
            boom(3);
        } catch (RuntimeException e) {
            System.out.println("outer: " + e.getMessage());
        }
        String s = "hello";
        System.out.println(s.length() + " " + s.charAt(1) + " " + s.substring(1, 3));
        System.out.println(42 + " " + true + " " + 'x' + " " + 3.5 + " " + 7L);
        System.out.println(Integer.parseInt("-123") + 1);
    }
}
