// release: 21
// MethodHandlesAdapters.java covers Lookup modes, find* factories, adapters,
// constants, array handles, MethodType and CallSite.
import java.lang.invoke.*;
import java.util.*;

public class MethodHandlesAdapters {
  int field = 5;
  static int sfield = 7;

  static int add(int a, int b) { return a + b; }
  static int add3(int a, int b, int c) { return a + b + c; }
  static int mul(int x) { return x * 2; }
  static int neg(int x) { return -x; }
  static boolean isEven(int x) { return (x & 1) == 0; }
  static int sum(int[] xs) { int s = 0; for (int x : xs) s += x; return s; }
  static int sum2(int a, int[] xs) { return a + sum(xs); }
  static String label(String tag, int x) { return tag + "=" + x; }
  static int id(int x) { return x; }
  static Object echo(Object o) { return o; }

  static class Base { int v(int x) { return x + 1; } }
  static class Sub extends Base {
    int v(int x) { return x + 10; }
    static int superV(int x) throws Throwable {
      MethodHandles.Lookup lk = MethodHandles.lookup();
      MethodHandle h = lk.findSpecial(Base.class, "v",
          MethodType.methodType(int.class, int.class), Sub.class);
      return (int) h.invokeExact(new Sub(), x);
    }
  }
  interface Def { default int twice(int x) { return x * 2; } }
  static class Impl implements Def {}

  static String errorOf(Runnable r) {
    try { r.run(); return "ok"; }
    catch (Throwable t) { return t.getClass().getSimpleName(); }
  }

  public static void main(String[] args) throws Throwable {
    MethodHandles.Lookup lk = MethodHandles.lookup();
    MethodHandles.Lookup pub = MethodHandles.publicLookup();
    System.out.println("lookup=" + lk.lookupClass().getSimpleName() + "," + lk.lookupModes()
        + "," + lk.hasPrivateAccess() + "," + lk.hasFullPrivilegeAccess());
    System.out.println("pub=" + pub.lookupClass().getSimpleName() + "," + pub.lookupModes()
        + "," + pub.hasPrivateAccess() + "," + pub);
    MethodHandles.Lookup lpi = MethodHandles.privateLookupIn(MethodHandlesAdapters.class, lk);
    System.out.println("lpi=" + lpi.lookupClass().getSimpleName() + "," + lpi.lookupModes());
    System.out.println("privPub=" + errorOf(() -> {
      try { MethodHandles.privateLookupIn(MethodHandlesAdapters.class, pub); }
      catch (Throwable t) { throw new RuntimeException(t); }
    }));
    MethodHandles.Lookup dropped = lk.dropLookupMode(MethodHandles.Lookup.PRIVATE);
    System.out.println("drop=" + dropped.lookupModes() + "," + dropped.hasPrivateAccess());
    System.out.println("in=" + lk.in(String.class).lookupModes() + ","
        + (lk.in(String.class).previousLookupClass() == MethodHandlesAdapters.class));

    MethodType addType = MethodType.methodType(int.class, int.class, int.class);
    MethodType mt = MethodType.methodType(int.class, String.class, long.class, int[].class);
    System.out.println("mt=" + mt + "," + mt.toMethodDescriptorString() + ","
        + mt.parameterCount() + "," + mt.parameterType(0).getSimpleName() + ","
        + mt.lastParameterType().getSimpleName());
    System.out.println("mt2=" + mt.changeReturnType(long.class).dropParameterTypes(1, 2)
        .insertParameterTypes(1, double.class).appendParameterTypes(boolean.class));
    System.out.println("mtEq=" + MethodType.methodType(int.class, String.class, long.class)
        .equals(MethodType.methodType(int.class, Arrays.asList(String.class, long.class)))
        + "," + MethodType.fromMethodDescriptorString("(I)I", null)
        + "," + MethodType.methodType(int.class, int.class).wrap().unwrap());

    MethodHandle addH = lk.findStatic(MethodHandlesAdapters.class, "add", addType);
    MethodHandle add3H = lk.findStatic(MethodHandlesAdapters.class, "add3",
        MethodType.methodType(int.class, int.class, int.class, int.class));
    MethodHandle mulH = lk.findStatic(MethodHandlesAdapters.class, "mul",
        MethodType.methodType(int.class, int.class));
    MethodHandle negH = lk.findStatic(MethodHandlesAdapters.class, "neg",
        MethodType.methodType(int.class, int.class));
    MethodHandle idH = lk.findStatic(MethodHandlesAdapters.class, "id",
        MethodType.methodType(int.class, int.class));
    MethodHandle evenH = lk.findStatic(MethodHandlesAdapters.class, "isEven",
        MethodType.methodType(boolean.class, int.class));
    MethodHandle sumH = lk.findStatic(MethodHandlesAdapters.class, "sum",
        MethodType.methodType(int.class, int[].class));
    MethodHandle sum2H = lk.findStatic(MethodHandlesAdapters.class, "sum2",
        MethodType.methodType(int.class, int.class, int[].class));
    MethodHandle labelH = lk.findStatic(MethodHandlesAdapters.class, "label",
        MethodType.methodType(String.class, String.class, int.class));
    MethodHandle echoH = lk.findStatic(MethodHandlesAdapters.class, "echo",
        MethodType.methodType(Object.class, Object.class));

    System.out.println("find=" + addH.type() + ":" + (int) addH.invokeExact(3, 4));
    MethodHandle ins = MethodHandles.insertArguments(addH, 0, 10);
    System.out.println("ins=" + ins.type() + ":" + (int) ins.invokeExact(5));
    MethodHandle filt = MethodHandles.filterArguments(add3H, 0, mulH, negH);
    System.out.println("filt=" + filt.type() + ":" + (int) filt.invokeExact(5, 3, 1));
    MethodHandle fold = MethodHandles.foldArguments(add3H, mulH);
    System.out.println("fold=" + fold.type() + ":" + (int) fold.invokeExact(5, 1));
    MethodHandle foldPos = MethodHandles.foldArguments(add3H, 1, mulH);
    System.out.println("foldPos=" + foldPos.type() + ":" + (int) foldPos.invokeExact(1, 5));
    MethodHandle coll = MethodHandles.collectArguments(labelH, 1, mulH);
    String collRes = (String) coll.invokeExact("t", 5);
    System.out.println("coll=" + coll.type() + ":" + collRes);
    MethodHandle drop = MethodHandles.dropArguments(addH, 0, String.class);
    System.out.println("drop=" + drop.type() + ":" + (int) drop.invokeExact("x", 3, 4));
    MethodHandle toStr = lk.findStatic(MethodHandlesAdapters.class, "label",
        MethodType.methodType(String.class, String.class, int.class));
    MethodHandle intToStr = MethodHandles.insertArguments(toStr, 0, "n");
    MethodHandle filtered = MethodHandles.filterReturnValue(idH, intToStr);
    String frRes = (String) filtered.invokeExact(6);
    System.out.println("fr=" + filtered.type() + ":" + frRes);
    MethodHandle guard = MethodHandles.guardWithTest(evenH, idH, negH);
    System.out.println("guard=" + (int) guard.invokeExact(4) + ":" + (int) guard.invokeExact(3));

    MethodHandle spread = addH.asSpreader(int[].class, 2);
    MethodHandle spreadPos = add3H.asSpreader(1, int[].class, 2);
    System.out.println("spread=" + spread.type() + ":" + (int) spread.invokeExact(new int[]{3, 4})
        + ":" + (int) spreadPos.invokeExact(1, new int[]{3, 4}));
    MethodHandle collector = sumH.asCollector(int[].class, 3);
    MethodHandle collectorPos = sum2H.asCollector(1, int[].class, 2);
    System.out.println("collect=" + collector.type() + ":" + (int) collector.invokeExact(1, 2, 3)
        + ":" + (int) collectorPos.invokeExact(1, 3, 4));
    MethodHandle va = sumH.asVarargsCollector(int[].class);
    System.out.println("va=" + va.type() + ":" + va.isVarargsCollector() + ":"
        + va.asFixedArity().isVarargsCollector() + ":" + (int) va.invoke(1, 2, 3)
        + ":" + va.invokeWithArguments(4, 5));

    MethodHandle asT = addH.asType(MethodType.methodType(long.class, int.class, int.class));
    long asRes = (long) asT.invokeExact(3, 4);
    Object conv = addH.invoke(Integer.valueOf(5), Integer.valueOf(6));
    MethodHandle boxH = idH.asType(MethodType.methodType(Integer.class, Integer.class));
    Integer boxed = (Integer) boxH.invokeExact(Integer.valueOf(8));
    System.out.println("as=" + asT.type() + ":" + asRes + ":" + conv + ":" + boxed);

    MethodHandle ag = MethodHandles.arrayElementGetter(String[].class);
    MethodHandle as = MethodHandles.arrayElementSetter(String[].class);
    MethodHandle al = MethodHandles.arrayLength(String[].class);
    MethodHandle ac = MethodHandles.arrayConstructor(String[].class);
    String[] sa = (String[]) ac.invokeExact(4);
    as.invokeExact(sa, 2, "z");
    System.out.println("array=" + (int) al.invokeExact(sa) + ":" + (String) ag.invokeExact(sa, 2));

    MethodHandle c = MethodHandles.constant(int.class, 7);
    MethodHandle cr = MethodHandles.constant(String.class, null);
    MethodHandle identity = MethodHandles.identity(String.class);
    MethodHandle zero = MethodHandles.zero(double.class);
    MethodHandle empty = MethodHandles.empty(MethodType.methodType(int.class, String.class));
    System.out.println("const=" + (int) c.invokeExact() + ":" + (String) cr.invokeExact()
        + ":" + (String) identity.invokeExact("x") + ":" + (double) zero.invokeExact()
        + ":" + (int) empty.invokeExact("ignored"));
    MethodHandle zeroVoid = MethodHandles.zero(void.class);
    zeroVoid.invokeExact();
    System.out.println("constErr="
        + errorOf(() -> { MethodHandles.constant(int.class, Long.valueOf(1)); })
        + ":" + errorOf(() -> { MethodHandles.constant(int.class, null); })
        + ":" + errorOf(() -> { MethodHandles.constant(void.class, null); })
        + ":" + errorOf(() -> { MethodHandles.identity(void.class); })
        + ":" + zeroVoid.type()
        + ":" + MethodHandles.identity(int.class).type()
        + ":" + (int) MethodHandles.identity(int.class).invokeExact(9));

    MethodHandle virt = lk.findVirtual(Base.class, "v", MethodType.methodType(int.class, int.class));
    MethodHandle def = lk.findVirtual(Def.class, "twice", MethodType.methodType(int.class, int.class));
    System.out.println("virt=" + (int) virt.invokeExact((Base) new Sub(), 2)
        + ":" + (int) def.invokeExact((Def) new Impl(), 4)
        + ":" + Sub.superV(2));
    MethodHandle strLen = lk.findVirtual(String.class, "length", MethodType.methodType(int.class));
    System.out.println("strLen=" + (int) strLen.invokeExact("hello"));

    MethodHandlesAdapters obj = new MethodHandlesAdapters();
    MethodHandle ctor = lk.findConstructor(MethodHandlesAdapters.class,
        MethodType.methodType(void.class));
    MethodHandlesAdapters obj2 = (MethodHandlesAdapters) ctor.invokeExact();
    MethodHandle fg = lk.findGetter(MethodHandlesAdapters.class, "field", int.class);
    MethodHandle fs = lk.findSetter(MethodHandlesAdapters.class, "field", int.class);
    MethodHandle sfg = lk.findStaticGetter(MethodHandlesAdapters.class, "sfield", int.class);
    MethodHandle sfs = lk.findStaticSetter(MethodHandlesAdapters.class, "sfield", int.class);
    fs.invokeExact(obj2, 44);
    sfs.invokeExact(88);
    System.out.println("fields=" + (int) fg.invokeExact(obj2) + ":" + (int) sfg.invokeExact()
        + ":" + obj.field + ":" + sfield);
    MethodHandle bound = lk.bind(obj, "toString", MethodType.methodType(String.class));
    System.out.println("bind=" + (((String) bound.invokeExact()).startsWith("MethodHandlesAdapters@")));

    ConstantCallSite ccs = new ConstantCallSite(addH);
    MutableCallSite mcs = new MutableCallSite(addH);
    System.out.println("cs=" + (int) ccs.dynamicInvoker().invokeExact(2, 3) + ":"
        + ccs.getTarget().type() + ":" + (int) mcs.dynamicInvoker().invokeExact(4, 5));
    mcs.setTarget(lk.findStatic(MethodHandlesAdapters.class, "add",
        MethodType.methodType(int.class, int.class, int.class)));
    VolatileCallSite vcs = new VolatileCallSite(addH);
    System.out.println("cs2=" + (int) vcs.dynamicInvoker().invokeExact(1, 2) + ":" + vcs.type());
    System.out.println("ccsSet=" + errorOf(() -> {
      try { ccs.setTarget(addH); }
      catch (Throwable t) { throw new RuntimeException(t); }
    }));
    System.out.println("done");
  }
}
