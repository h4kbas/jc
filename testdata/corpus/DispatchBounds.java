public class DispatchBounds {
    interface Op {
        int apply(int x);
    }

    static class Add implements Op {
        public int apply(int x) { return x + 3; }
    }

    static class Mul implements Op {
        public int apply(int x) { return x * 2; }
    }

    abstract static class Base {
        int tag() { return 11; }
        abstract int id();
    }

    static class Left extends Base {
        int id() { return 1; }
    }

    static class Right extends Base {
        int id() { return 2; }
    }

    static int call(Op op, int x) { return op.apply(x); }

    static int inherited(Base base) { return base.tag() + base.id(); }

    static int sum(int[] a) {
        int total = 0;
        for (int i = 0; i < a.length; i++) total += a[i];
        return total;
    }

    static int sumWithLength(int[] a) {
        int n = a.length;
        int total = 0;
        for (int i = 0; i < n; i++) total += a[i];
        return total;
    }

    static int doubled(int[] a) {
        int total = 0;
        for (int i = 0; i < a.length; i++) {
            a[i] = a[i] * 2;
            total += a[i];
        }
        return total;
    }

    static int guarded(int[] a, int i) {
        if (i < 0 || i >= a.length) return -1;
        return a[i];
    }

    static int raw(int[] a, int i) {
        return a[i];
    }

    public static void main(String[] args) {
        Op[] ops = {new Add(), new Mul()};
        int acc = 0;
        for (int i = 0; i < 12; i++) acc += call(ops[i & 1], i);
        System.out.println("ops=" + acc);

        Base[] bases = {new Left(), new Right()};
        for (int i = 0; i < bases.length; i++) {
            System.out.println("base=" + inherited(bases[i]));
        }

        int[] a = {1, 2, 3, 4, 5};
        System.out.println("sum=" + sum(a) + " alias=" + sumWithLength(a) + " doubled=" + doubled(a));
        System.out.println("guarded=" + guarded(a, 2) + "," + guarded(a, 5) + "," + guarded(a, -1));

        int caught = 0;
        try {
            raw(a, -1);
        } catch (ArrayIndexOutOfBoundsException e) {
            caught++;
        }
        try {
            raw(a, a.length);
        } catch (ArrayIndexOutOfBoundsException e) {
            caught++;
        }
        try {
            int[] empty = new int[0];
            raw(empty, 0);
        } catch (ArrayIndexOutOfBoundsException e) {
            caught++;
        }
        System.out.println("caught=" + caught);
    }
}
