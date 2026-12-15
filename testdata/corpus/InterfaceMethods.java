// InterfaceMethods.java covers default and static interface methods,
// invokespecial super calls (class and interface defaults), inherited and
// overridden defaults, default-method initialization, and compiler bridges.
public class InterfaceMethods {
    static StringBuilder log = new StringBuilder();

    static int mark(String name) {
        log.append(name).append(',');
        return 1;
    }

    interface Greeter {
        String PREFIX = "hi";
        default String greet(String name) { return PREFIX + " " + name; }
        default String chain() { return "[" + greet("chain") + "]"; }
        static String shout(String s) { return s.toUpperCase(); }
    }

    interface Loud extends Greeter {
        @Override default String greet(String name) { return Greeter.super.greet(name) + "!"; }
        @Override default String chain() { return Greeter.super.chain() + ":loud"; }
    }

    static class Base implements Greeter {
        @Override public String chain() {
            return Greeter.super.greet("base-ivs") + "|" + Greeter.super.chain();
        }
    }

    static class Child extends Base {
        @Override public String chain() {
            return super.chain() + ":" + greet("child");
        }
    }

    static class Louder implements Loud {}

    static class Muted implements Greeter {
        @Override public String greet(String name) { return "muted " + name; }
    }

    interface Box<T> {
        T get();
        default T or(T fallback) {
            T value = get();
            return value == null ? fallback : value;
        }
    }

    static class StringBox implements Box<String> {
        @Override public String get() { return "boxed"; }
    }

    static class SubStringBox extends StringBox {
        @Override public String get() { return "sub-" + super.get(); }
    }

    interface StringBoxDefault extends Box<String> {
        @Override default String get() { return "iface-default"; }
    }

    static class DefaultImpl implements StringBoxDefault {}

    static class DefaultOverride implements StringBoxDefault {
        @Override public String get() { return "override"; }
    }

    static abstract class Holder<T> {
        abstract T value();
    }

    static class IntHolder extends Holder<Integer> {
        @Override Integer value() { return 42; }
    }

    interface Registry {
        int[] COUNT = {0};
        static int next() {
            COUNT[0]++;
            return COUNT[0];
        }
        static String label(String s) { return "registry:" + s; }
    }

    interface Tracked {
        int[] INIT = {mark("Tracked")};
        default int initial() { return INIT[0]; }
    }

    static class TrackedImpl implements Tracked {}

    public static void main(String[] args) {
        Greeter g = new Base();
        System.out.println(g.greet("a"));
        System.out.println(g.chain());

        System.out.println(Greeter.shout("hello"));
        Loud loud = new Louder();
        System.out.println(loud.greet("b"));
        System.out.println(loud.chain());

        Greeter child = new Child();
        System.out.println(child.chain());
        System.out.println(child.greet("z"));

        Greeter muted = new Muted();
        System.out.println(muted.greet("m"));
        System.out.println(muted.chain());

        Box<String> box = new StringBox();
        System.out.println(box.get() + "/" + box.or("fallback"));
        Box<String> sub = new SubStringBox();
        System.out.println(sub.get() + "/" + sub.or("fallback"));

        Box<String> def = new DefaultImpl();
        System.out.println(def.get() + "/" + def.or("fallback"));
        StringBoxDefault ov = new DefaultOverride();
        System.out.println(ov.get() + "/" + ov.or("fallback"));

        Holder<Integer> holder = new IntHolder();
        System.out.println(holder.value() + 1);

        System.out.println(Registry.next() + "," + Registry.next() + "," + Registry.label("ok"));

        log.setLength(0);
        System.out.println("before=" + log);
        Tracked tracked = new TrackedImpl();
        System.out.println("initial=" + tracked.initial() + " log=" + log);
    }
}
