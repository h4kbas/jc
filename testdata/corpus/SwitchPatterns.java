// release: 21
public class SwitchPatterns {
    sealed interface Expr permits Num, Add, Neg {}
    record Num(int v) implements Expr {}
    record Add(Expr l, Expr r) implements Expr {}
    record Neg(Expr e) implements Expr {}

    enum Color { RED, GREEN, BLUE }

    static int eval(Expr e) {
        return switch (e) {
            case Num(int v) -> v;
            case Add(Num(int a), Num(int b)) -> a + b;
            case Add(Expr l, Expr r) -> eval(l) + eval(r);
            case Neg(Expr inner) -> -eval(inner);
        };
    }

    static String describe(Object o) {
        return switch (o) {
            case Num(int v) when v > 10 -> "big num " + v;
            case Num(int v) -> "num " + v;
            case Add(Num(int a), Num(int b)) -> "pair " + a + "," + b;
            case String s when s.length() > 2 -> "long " + s;
            case String s -> "str " + s;
            case Integer i -> "int " + i;
            case Color c -> "color " + c.name();
            case null -> "null";
            default -> "other";
        };
    }

    static String color(Color c) {
        return switch (c) {
            case RED -> "r";
            case GREEN -> "g";
            case null -> "none";
            case BLUE -> "b";
        };
    }

    static String boxed(Integer x) {
        return switch (x) {
            case null -> "null";
            case 1 -> "one";
            case 2 -> "two";
            default -> "other";
        };
    }

    static String recordInstanceof(Object o) {
        if (o instanceof Add(Num(int a), Num(int b))) {
            return "add " + a + "+" + b;
        }
        if (o instanceof Num(int v)) {
            return "num " + v;
        }
        return "none";
    }

    public static void main(String[] args) {
        Expr[] exprs = {
            new Num(5),
            new Add(new Num(2), new Num(3)),
            new Add(new Add(new Num(1), new Num(2)), new Num(3)),
            new Neg(new Add(new Num(4), new Num(5)))
        };
        for (Expr e : exprs) {
            System.out.println(describe(e) + " = " + eval(e));
        }
        Object[] vals = {
            new Num(3), new Num(20), new Add(new Num(1), new Num(2)),
            "hi", "hello", Integer.valueOf(7), Color.GREEN, null, new Object()
        };
        for (Object v : vals) {
            System.out.println(describe(v) + " | " + recordInstanceof(v));
        }
        System.out.println(color(Color.RED) + color(Color.GREEN) + color(null) + color(Color.BLUE));
        System.out.println(boxed(1) + " " + boxed(2) + " " + boxed(3) + " " + boxed(null));
        Object o = new Add(new Num(4), new Num(6));
        System.out.println(o instanceof Add a && a.l() instanceof Num n ? n.v() + a.r().toString() : "no");
    }
}
