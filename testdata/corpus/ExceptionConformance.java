// ExceptionConformance.java covers JVM exception conformance: implicit
// exception classes/messages, helpful NullPointerException texts, multi-catch
// with precise rethrow, finally completion paths, StackOverflowError and
// deterministic OutOfMemoryError (VM array-size limit).
public class ExceptionConformance {
  static class X {}
  static class Y extends X {}
  static class E1 extends Exception { E1(String m) { super(m); } }
  static class E2 extends Exception { E2(String m) { super(m); } }

  static void show(String name, Runnable r) {
    try {
      r.run();
      System.out.println(name + "=ok");
    } catch (Throwable t) {
      System.out.println(name + "=" + t.getClass().getName() + ":" + t.getMessage());
    }
  }

  static int ret(int x) {
    try {
      if (x == 1) return 10;
      if (x == 2) throw new RuntimeException("x");
      return 30;
    } finally {
      System.out.println("ret.finally=" + x);
    }
  }

  static int retOverride() {
    try { return 1; } finally { return 2; }
  }

  static int loopFinally() {
    int s = 0;
    for (int i = 0; i < 4; i++) {
      try {
        if (i == 1) continue;
        if (i == 3) break;
        s += i;
      } finally {
        s += 10;
      }
    }
    return s;
  }

  static void multi(int kind) throws E1, E2 {
    try {
      if (kind == 1) throw new E1("a");
      if (kind == 2) throw new E2("b");
      System.out.println("multi.none");
    } catch (E1 | E2 e) {
      System.out.println("multi=" + e.getClass().getSimpleName() + ":" + e.getMessage());
      throw e;
    } finally {
      System.out.println("multi.finally=" + kind);
    }
  }

  static int nestedFinally() {
    try {
      try {
        throw new RuntimeException("r");
      } finally {
        System.out.println("inner.finally");
      }
    } catch (RuntimeException e) {
      System.out.println("outer.caught=" + e.getMessage());
      return 7;
    } finally {
      System.out.println("outer.finally");
    }
  }

  static int finallyReplaces() {
    try {
      throw new IllegalArgumentException("orig");
    } finally {
      throw new IllegalStateException("final");
    }
  }

  static int depth;
  static void overflow() { depth++; overflow(); }
  static int finite(int n) { return n == 0 ? 0 : 1 + finite(n - 1); }

  static class Box {
    int value;
    Box inner;
    void noop() {}
  }

  static Box nullBox() { return null; }
  static Box boxWithNullInner() { return new Box(); }

  public static void main(String[] args) throws Exception {
    // StackOverflowError is recoverable and repeated.
    for (int i = 0; i < 2; i++) {
      depth = 0;
      try {
        overflow();
        System.out.println("overflow=none");
      } catch (StackOverflowError e) {
        System.out.println("overflow=" + e.getClass().getName() + ":" + e.getMessage()
            + ":" + (e.getStackTrace().length > 5) + ":" + (depth > 100));
      }
    }
    System.out.println("finite=" + finite(200));
    Thread overflowThread = new Thread(() -> {
      depth = 0;
      try {
        overflow();
      } catch (StackOverflowError e) {
        System.out.println("overflow.thread=" + e.getClass().getName() + ":" + e.getMessage());
      }
    });
    overflowThread.start();
    overflowThread.join();

    // OutOfMemoryError for arrays beyond the VM limit.
    show("oom.long", () -> { long[] a = new long[Integer.MAX_VALUE]; });
    show("oom.int", () -> { int[] a = new int[Integer.MAX_VALUE]; });

    // Explicit exception messages.
    show("arith", () -> { int z = 0; int q = 10 / z; });
    show("aioobe.pos", () -> { int[] a = new int[3]; int v = a[5]; });
    show("aioobe.neg", () -> { int[] a = new int[3]; int v = a[-1]; });
    show("negarr", () -> { int n = -3; int[] a = new int[n]; });
    show("negarr.min", () -> { int n = Integer.MIN_VALUE; int[] a = new int[n]; });
    show("str.charAt", () -> "abc".charAt(5));
    show("str.substring", () -> "abc".substring(2, 1));
    show("str.substring2", () -> "abc".substring(1, 5));
    show("str.substringFrom", () -> "abc".substring(9));
    show("sb.charAt", () -> new StringBuilder("abc").charAt(9));
    show("sb.substring", () -> new StringBuilder("abc").substring(2, 1));
    show("sb.delete", () -> new StringBuilder("abc").delete(5, 6));
    show("sb.insertChar", () -> new StringBuilder("x").insert(5, 'a'));
    show("sb.insertCharNeg", () -> new StringBuilder("x").insert(-1, 'a'));
    show("sb.insertStr", () -> new StringBuilder("x").insert(5, "abc"));
    show("sb.insertSeq", () -> new StringBuilder("x").insert(-1, (CharSequence) "abc"));
    show("sb.insertChars", () -> new StringBuilder("x").insert(5, new char[]{'a'}));

    show("parse.bad", () -> Integer.parseInt("abc"));
    show("parse.null", () -> Integer.parseInt(null));
    show("parse.nullRadix", () -> Integer.parseInt(null, 10));
    show("parse.longNull", () -> Long.parseLong(null));
    show("parse.radixLow", () -> Integer.parseInt("10", 1));
    show("parse.radixHigh", () -> Integer.parseInt("10", 37));
    show("parse.badDigit", () -> Integer.parseInt("2", 2));

    show("cast.app", () -> { Object o = new X(); Y y = (Y) o; });
    show("cast.iface", () -> { Object o = new X(); Runnable y = (Runnable) o; });
    show("cast.array", () -> { Object o = new int[1]; String[] a = (String[]) o; });
    show("store", () -> { Object[] a = new String[2]; a[0] = Integer.valueOf(1); });

    show("npe.invoke", () -> { Box b = null; b.noop(); });
    show("npe.field", () -> { Box b = null; int v = b.value; });
    show("npe.fieldWrite", () -> { Box b = null; b.value = 1; });
    show("npe.fieldReadReturn", () -> { int v = nullBox().value; });
    show("npe.fieldWriteReturn", () -> { nullBox().value = 1; });
    show("npe.fieldWriteReturnChain", () -> { boxWithNullInner().inner.value = 1; });
    show("npe.arrayLoad", () -> { int[] a = null; int v = a[0]; });
    show("npe.arrayStore", () -> { int[] a = null; a[0] = 1; });
    show("npe.arrayLength", () -> { int[] a = null; int n = a.length; });
    show("npe.throw", () -> { RuntimeException e = null; throw e; });
    show("npe.monitor", () -> { Object o = null; synchronized (o) { } });

    // finally completion paths.
    for (int i = 0; i < 3; i++) {
      try {
        System.out.println("ret=" + i + ":" + ret(i));
      } catch (RuntimeException e) {
        System.out.println("ret=" + i + ":caught:" + e.getMessage());
      }
    }
    System.out.println("ret.override=" + retOverride());
    System.out.println("loop.finally=" + loopFinally());
    for (int k = 1; k <= 3; k++) {
      try {
        multi(k);
      } catch (Exception e) {
        System.out.println("multi.rethrow=" + e.getClass().getSimpleName() + ":" + e.getMessage());
      }
    }
    System.out.println("nested=" + nestedFinally());
    try {
      finallyReplaces();
    } catch (Exception e) {
      System.out.println("finallyReplaces=" + e.getClass().getSimpleName() + ":"
          + e.getMessage() + ":" + e.getSuppressed().length + ":" + e.getCause());
    }
    System.out.println("done");
  }
}
