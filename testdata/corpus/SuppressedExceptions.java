// SuppressedExceptions.java covers stack traces captured at Throwable
// construction/fillInStackTrace, fillInStackTrace overrides, suppressed
// exceptions and try-with-resources close order.
public class SuppressedExceptions {
  static class Res implements AutoCloseable {
    final String name;
    final boolean fail;
    Res(String n, boolean f) { name = n; fail = f; }
    public void close() throws Exception {
      System.out.println("close " + name);
      if (fail) throw new IllegalStateException("close-" + name);
    }
  }
  static class MyException extends RuntimeException {
    MyException(String m) { super(m); }
  }
  static class Quiet extends RuntimeException {
    Quiet(String m) { super(m); }
    @Override public Throwable fillInStackTrace() { return this; }
  }
  static class Loud extends RuntimeException {
    Loud(String m) { super(m); }
    @Override public Throwable fillInStackTrace() { return super.fillInStackTrace(); }
  }

  static Throwable build() {
    return new IllegalStateException("built");
  }

  static void rethrow(Throwable t) {
    throw (RuntimeException) t;
  }

  static Throwable refill(Throwable t) {
    return t.fillInStackTrace();
  }

  static void refillDynamic(Throwable t) {
    t.fillInStackTrace();
  }

  public static void main(String[] args) {
    Throwable built = build();
    System.out.println("ctor=" + built.getStackTrace()[0].getMethodName());
    try {
      rethrow(built);
    } catch (RuntimeException e) {
      System.out.println("thrown=" + e.getStackTrace()[0].getMethodName()
          + " line=" + e.getStackTrace()[0].getLineNumber());
    }
    StackTraceElement[] a1 = built.getStackTrace();
    StackTraceElement[] a2 = built.getStackTrace();
    System.out.println("clone=" + (a1 != a2) + " sameElem=" + (a1[0] == a2[0]));
    Throwable refilled = refill(built);
    System.out.println("fillsame=" + (refilled == built)
        + " filltop=" + built.getStackTrace()[0].getMethodName());

    MyException sub = new MyException("mine");
    System.out.println("sub=" + sub.getStackTrace()[0].getMethodName() + ":" + sub.getMessage());
    Throwable quiet = new Quiet("quiet");
    refillDynamic(quiet);
    System.out.println("quiet=" + quiet.getStackTrace().length);
    Throwable loud = new Loud("loud");
    refillDynamic(loud);
    System.out.println("loud=" + loud.getStackTrace()[0].getMethodName());

    Throwable outer = new IllegalStateException("outer");
    Throwable s1 = new IllegalArgumentException("s1");
    Throwable s2 = new RuntimeException("s2");
    outer.addSuppressed(s1);
    outer.addSuppressed(s2);
    Throwable[] sup = outer.getSuppressed();
    System.out.println("sup=" + sup.length + ":" + sup[0].getMessage()
        + "," + sup[1].getMessage());
    sup[0] = null;
    System.out.println("defensive=" + outer.getSuppressed()[0].getMessage());
    try {
      outer.addSuppressed(outer);
    } catch (IllegalArgumentException e) {
      System.out.println("self=" + e.getMessage() + " causeSelf=" + (e.getCause() == outer));
    }
    try {
      outer.addSuppressed(null);
    } catch (NullPointerException e) {
      System.out.println("null=" + e.getMessage());
    }

    Throwable root = new RuntimeException("root");
    Throwable wrapped = new IllegalStateException(root);
    System.out.println("cause=" + (wrapped.getCause() == root) + " msg=" + wrapped.getMessage());
    Throwable manual = new RuntimeException("manual");
    manual.initCause(root);
    System.out.println("initCause=" + (manual.getCause() == root));
    try {
      root.initCause(root);
    } catch (IllegalArgumentException e) {
      System.out.println("selfCause=" + e.getMessage());
    }

    try {
      try (Res r1 = new Res("1", true); Res r2 = new Res("2", true)) {
        System.out.println("body");
        throw new RuntimeException("body-boom");
      }
    } catch (Throwable e) {
      System.out.println("twr=" + e.getMessage());
      for (Throwable x : e.getSuppressed()) System.out.println("  sup=" + x.getMessage());
    }
    try {
      try (Res r1 = new Res("1", true); Res r2 = new Res("2", true)) {
        System.out.println("body-normal");
      }
    } catch (Throwable e) {
      System.out.println("twrNormal=" + e.getMessage());
      for (Throwable x : e.getSuppressed()) System.out.println("  sup=" + x.getMessage());
    }
    System.out.println("done");
  }
}
