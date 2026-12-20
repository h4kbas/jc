// release: 9
// StackTraceElementApi.java covers the public constructors, accessors, equality
// and default Object printing/string concatenation dispatch.
public class StackTraceElementApi {
  static void show(String label, StackTraceElement e) {
    System.out.println(label + ":" + e);
    System.out.println(label + "hash=" + e.hashCode());
  }

  public static void main(String[] args) {
    StackTraceElement a = new StackTraceElement("p.C", "m", "C.java", 12);
    System.out.println(a);
    System.out.println("concat=" + a);
    System.out.println("toString=" + a.toString());
    System.out.println("fields=" + a.getClassName() + "|" + a.getMethodName() + "|"
        + a.getFileName() + "|" + a.getLineNumber() + "|" + a.getClassLoaderName()
        + "|" + a.getModuleName() + "|" + a.getModuleVersion() + "|" + a.isNativeMethod());
    show("a", a);

    StackTraceElement b = new StackTraceElement("app", "mod", "1.2.3", "p.C", "m", "C.java", 12);
    System.out.println(b);
    System.out.println("concat=" + b);
    System.out.println("fields=" + b.getClassName() + "|" + b.getMethodName() + "|"
        + b.getFileName() + "|" + b.getLineNumber() + "|" + b.getClassLoaderName()
        + "|" + b.getModuleName() + "|" + b.getModuleVersion() + "|" + b.isNativeMethod());
    System.out.println("eq=" + a.equals(b) + ","
        + a.equals(new StackTraceElement("p.C", "m", "C.java", 12)) + "," + a.equals("x"));

    StackTraceElement loaderOnly = new StackTraceElement("app", null, null, "p.C", "m", "C.java", 12);
    System.out.println(loaderOnly);
    StackTraceElement moduleOnly = new StackTraceElement(null, "mod", null, "p.C", "m", null, 12);
    System.out.println(moduleOnly);
    StackTraceElement nativeMethod = new StackTraceElement("p.C", "nativeM", "C.java", -2);
    System.out.println(nativeMethod + "," + nativeMethod.isNativeMethod());
    StackTraceElement unknownLine = new StackTraceElement("p.C", "m", "C.java", -1);
    System.out.println(unknownLine);
    StackTraceElement noFile = new StackTraceElement("p.C", "m", null, 12);
    System.out.println(noFile);
    StackTraceElement lowerNegative = new StackTraceElement("p.C", "m", "C.java", -3);
    System.out.println(lowerNegative);

    try {
      new StackTraceElement(null, "m", "C.java", 1);
      System.out.println("nullClass=no");
    } catch (NullPointerException e) {
      System.out.println("nullClass=" + e.getMessage());
    }
    try {
      new StackTraceElement("p.C", null, "C.java", 1);
      System.out.println("nullMethod=no");
    } catch (NullPointerException e) {
      System.out.println("nullMethod=" + e.getMessage());
    }
    try {
      new StackTraceElement("app", "mod", "1", null, "m", "C.java", 1);
      System.out.println("nullClass7=no");
    } catch (NullPointerException e) {
      System.out.println("nullClass7=" + e.getMessage());
    }
    try {
      new StackTraceElement("app", "mod", "1", "p.C", null, "C.java", 1);
      System.out.println("nullMethod7=no");
    } catch (NullPointerException e) {
      System.out.println("nullMethod7=" + e.getMessage());
    }

    StackTraceElement s = new Throwable().getStackTrace()[0];
    System.out.println(s);
    System.out.println("x=" + s);
  }
}
