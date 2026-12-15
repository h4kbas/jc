// ClassInit.java covers class initialization semantics: recursive and
// concurrent initialization, ExceptionInInitializerError wrapping, erroneous
// state / NoClassDefFoundError, interface initialization rules, and
// superclass/default-interface initialization order.
public class ClassInit {
    static StringBuilder log = new StringBuilder();

    static int mark(String s) {
        log.append(s).append(',');
        return 1;
    }

    static void reset() {
        log.setLength(0);
    }

    // Recursive static-method call on a class that is still initializing.
    static class SelfRec {
        static int before = peek();
        static int value = 42;
        static { log.append("SelfRec,"); }
        static int peek() { return value; }
    }

    // Two classes recursively referencing each other on the initializing thread.
    static class CycleA {
        static int fromB = CycleB.value;
        static int value = 7;
        static { log.append("CycleA,"); }
    }
    static class CycleB {
        static int fromA = CycleA.value;
        static int value = 5;
        static { log.append("CycleB,"); }
    }

    // Concurrent initialization must run <clinit> once and make waiters block.
    static class Slow {
        static int value;
        static {
            log.append("Slow,");
            sleep(60);
            value = 99;
        }
        static void sleep(long ms) {
            try { Thread.sleep(ms); } catch (InterruptedException e) { }
        }
    }

    static class Failing {
        static int value = fail();
        static int fail() { throw new IllegalStateException("clinit boom"); }
    }

    static class FailingError {
        static int value = fail();
        static int fail() { throw new AssertionError("error boom"); }
    }

    static class BadBase {
        static int value = fail();
        static int fail() { throw new IllegalArgumentException("base boom"); }
    }
    static class BadSub extends BadBase {
        static int other = mark("BadSub");
    }

    // Interface rules: direct interface initialization does not initialize
    // superinterfaces; class initialization initializes default-method
    // superinterfaces (but not plain superinterfaces), superinterfaces first.
    interface NoDefault {
        int VALUE = mark("NoDefault");
    }
    interface WithDefault extends NoDefault {
        int VALUE = mark("WithDefault");
        default int d() { return VALUE; }
    }
    interface SubNoDefault extends NoDefault {
        int VALUE = mark("SubNoDefault");
    }
    interface SubWithDefault extends WithDefault {
        int VALUE = mark("SubWithDefault");
    }
    static class ImplNoDefault implements NoDefault {
        static { log.append("ImplNoDefault,"); }
    }
    static class ImplWithDefault implements WithDefault {
        static { log.append("ImplWithDefault,"); }
    }
    interface BaseDefault {
        int B = mark("BaseDefault");
        default void b() { }
    }
    interface MidDefault extends BaseDefault {
        int M = mark("MidDefault");
        default void m() { }
    }
    interface LeafNoDefault extends MidDefault {
        int L = mark("LeafNoDefault");
    }
    static class ImplChain implements LeafNoDefault {
        static { log.append("ImplChain,"); }
    }
    interface ParentField {
        int F = mark("ParentField");
    }
    interface ChildField extends ParentField {
        default void d() { }
    }
    static class BaseField {
        static int G = mark("BaseField");
    }
    static class SubField extends BaseField { }

    public static void main(String[] args) throws Exception {
        System.out.println("self=" + SelfRec.before + "/" + SelfRec.value + " log=" + log);
        reset();
        System.out.println("cycle=" + CycleA.fromB + "/" + CycleB.value + " log=" + log);

        reset();
        final int[] r = new int[2];
        Thread t1 = new Thread(new Runnable() {
            public void run() { r[0] = Slow.value; }
        });
        Thread t2 = new Thread(new Runnable() {
            public void run() { r[1] = Slow.value; }
        });
        t1.start();
        Thread.sleep(25);
        t2.start();
        t1.join();
        t2.join();
        System.out.println("conc=" + r[0] + "/" + r[1] + " log=" + log);

        try {
            System.out.println(Failing.value);
        } catch (Throwable t) {
            Throwable c = t.getCause();
            System.out.println("fail1=" + t.getClass().getName() + "/" + t.getMessage()
                + "/" + (t instanceof ExceptionInInitializerError)
                + "/" + (t instanceof java.lang.ExceptionInInitializerError ? "y" : "n")
                + "/" + c.getClass().getName() + ":" + c.getMessage());
        }
        try {
            System.out.println(Failing.value);
        } catch (Throwable t) {
            System.out.println("fail2=" + t.getClass().getName() + "/" + t.getMessage()
                + "/" + (t.getCause() != null)
                + "/" + (t.getCause() instanceof ExceptionInInitializerError));
        }

        try {
            System.out.println(FailingError.value);
        } catch (Throwable t) {
            System.out.println("err1=" + t.getClass().getName() + "/" + t.getMessage()
                + "/" + (t.getCause() == null));
        }
        try {
            System.out.println(FailingError.value);
        } catch (Throwable t) {
            System.out.println("err2=" + t.getClass().getName() + "/" + t.getMessage());
        }

        reset();
        try {
            System.out.println(BadSub.other);
        } catch (Throwable t) {
            Throwable c = t.getCause();
            System.out.println("sub1=" + t.getClass().getName() + "/"
                + c.getClass().getName() + ":" + c.getMessage());
        }
        try {
            System.out.println(BadSub.other);
        } catch (Throwable t) {
            System.out.println("sub2=" + t.getClass().getName() + "/" + t.getMessage());
        }
        try {
            System.out.println(BadBase.value);
        } catch (Throwable t) {
            System.out.println("base=" + t.getClass().getName() + "/" + t.getMessage());
        }
        System.out.println("badLog=" + log);

        reset();
        new ImplNoDefault();
        System.out.println("implNo=" + log);
        reset();
        new ImplWithDefault();
        System.out.println("implWith=" + log);
        reset();
        System.out.println("subNo=" + SubNoDefault.VALUE + " log=" + log);
        reset();
        System.out.println("subWith=" + SubWithDefault.VALUE + " log=" + log);
        reset();
        System.out.println("noDef=" + NoDefault.VALUE + " log=" + log);
        reset();
        new ImplChain();
        System.out.println("implChain=" + log);
        reset();
        System.out.println("inheritedIface=" + ChildField.F + " log=" + log);
        reset();
        System.out.println("inheritedClass=" + SubField.G + " log=" + log);
    }
}
