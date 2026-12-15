// StackTraces.java covers Throwable.getStackTrace(): class/method/file/line of
// each frame, captured at throw time, for direct throws and recursion.
public class StackTraces {
  static void inner(int x) {
    if (x > 0) throw new IllegalStateException("boom");
  }

  static void middle() {
    inner(1);
  }

  static int deep(int n) {
    if (n == 0) throw new RuntimeException("bottom");
    return deep(n - 1);
  }

  public static void main(String[] a) {
    try {
      middle();
    } catch (IllegalStateException e) {
      System.out.println("msg=" + e.getMessage());
      StackTraceElement[] st = e.getStackTrace();
      int n = st.length < 4 ? st.length : 4;
      for (int i = 0; i < n; i++) {
        System.out.println("  " + st[i].getClassName() + "." + st[i].getMethodName()
            + "(" + st[i].getFileName() + ":" + st[i].getLineNumber() + ")");
      }
      System.out.println("same=" + (st[0] == e.getStackTrace()[0]));
    }
    try {
      deep(2);
    } catch (RuntimeException e) {
      System.out.println("deep=" + e.getStackTrace()[0].getMethodName()
          + "@" + e.getStackTrace()[0].getLineNumber()
          + " frames=" + e.getStackTrace().length);
    }
    System.out.println("done");
  }
}
