import java.util.function.Function;
import java.util.function.Supplier;

// LambdaBasics.java covers the invokedynamic milestone: lambdas, capturing
// lambdas, static/instance/bound/unbound method references, constructor
// references and the boxing bridges the metafactory inserts.
public class LambdaBasics {
    interface IntOp {
        int apply(int a, int b);
    }

    interface Maker {
        StringBuilder make(String s);
    }

    interface Pick {
        char at(String s, int i);
    }

    interface Sink {
        void accept(String s);
    }

    interface Compare {
        int compare(String a, String b);
    }

    interface Wide {
        long mix(long a, double b, char c, boolean f);
    }

    interface Unary {
        int apply(int v);
    }

    static class Counter {
        final int base;

        Counter(int base) {
            this.base = base;
        }

        int add(int v) {
            return v + base;
        }
    }

    static int run(IntOp op, int a, int b) {
        return op.apply(a, b);
    }

    static <T> T apply(Function<T, T> f, T v) {
        return f.apply(v);
    }

    static String maxOf(String a, String b, Compare c) {
        return c.compare(a, b) >= 0 ? a : b;
    }

    static int twice(int v) {
        return v * 2;
    }

    public static void main(String[] args) {
        Runnable plain = new Runnable() {
            public void run() {
                System.out.println("anonymous");
            }
        };
        plain.run();

        Runnable lambda = () -> System.out.println("lambda");
        lambda.run();

        int base = 10;
        IntOp add = (a, b) -> a + b + base;
        IntOp mul = (a, b) -> a * b;
        System.out.println("add=" + run(add, 2, 3));
        System.out.println("mul=" + run(mul, 6, 7));

        String text = "  Hello  ";
        Runnable capture = () -> System.out.println("captured [" + text.trim() + "]");
        capture.run();

        Function<String, Integer> length = String::length;
        System.out.println("length=" + length.apply("hello"));

        Function<String, String> trim = String::trim;
        System.out.println("trim=" + trim.apply("  pad  "));

        Supplier<StringBuilder> fresh = StringBuilder::new;
        System.out.println("fresh=" + fresh.get().append("made").toString());

        Maker maker = StringBuilder::new;
        System.out.println("maker=" + maker.make("x").append("!").toString());

        Pick pick = String::charAt;
        System.out.println("pick=" + pick.at("abc", 1));

        Sink sink = System.out::println;
        sink.accept("from method reference");

        Compare cmp = (a, b) -> a.compareTo(b);
        System.out.println("max=" + maxOf("apple", "banana", cmp));

        Function<Integer, Integer> twiceRef = LambdaBasics::twice;
        System.out.println("twice=" + twiceRef.apply(21));

        String suffix = "-suffix";
        IntOp scaled = (a, b) -> (a + b) * suffix.length();
        System.out.println("scaled=" + run(scaled, 1, 2));

        Supplier<IntOp> nested = () -> (a, b) -> a - b;
        System.out.println("nested=" + run(nested.get(), 9, 4));

        long lv = 7;
        double dv = 2.5;
        char cv = 'x';
        boolean bv = true;
        Wide wide = (x, y, c, f) -> (long) (x + lv) + (long) (y + dv) + c + (f ? 1 : 0);
        System.out.println("wide=" + wide.mix(1, 0.5, cv, bv));

        Counter counter = new Counter(5);
        Unary boundAdd = counter::add;
        System.out.println("boundAdd=" + boundAdd.apply(10));
    }
}
