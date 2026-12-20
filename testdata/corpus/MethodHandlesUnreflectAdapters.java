// release: 21
// preview: true
// MethodHandlesUnreflectAdapters.java covers Lookup.unreflect* access
// semantics and the VarHandle coordinate/filter adapters.
import java.lang.invoke.*;
import java.lang.reflect.*;
import java.util.*;

public class MethodHandlesUnreflectAdapters {
  int field = 5;
  static int sfield = 7;
  final int fin;
  MethodHandlesUnreflectAdapters() { fin = 3; }
  static final int sfin = 4;

  static int parse(String s) { return Integer.parseInt(s); }
  static String str(int x) { return Integer.toString(x); }
  static int mulFilter(int m, int v) { return m * v; }
  static int divFilter(int m, int t) { return t / m; }
  static int parseOffset(String s, int off) { return Integer.parseInt(s) + off; }
  static int sum(int... xs) { int s = 0; for (int x : xs) s += x; return s; }

  interface ThrowingRunnable { void run() throws Throwable; }
  static String ex(ThrowingRunnable r) {
    try { r.run(); return "ok"; }
    catch (Throwable t) { return t.getClass().getSimpleName(); }
  }

  public static void main(String[] args) throws Throwable {
    MethodHandles.Lookup lk = MethodHandles.lookup();
    MethodHandlesUnreflectAdapters inst = new MethodHandlesUnreflectAdapters();

    // unreflect access checks and accessible-flag overrides.
    Method secret = OtherUnreflect.class.getDeclaredMethod("secretMethod", int.class);
    Field secretField = OtherUnreflect.class.getDeclaredField("secret");
    System.out.println("unreflectDenied="
        + ex(() -> lk.unreflect(secret)) + ","
        + ex(() -> lk.unreflectGetter(secretField)) + ","
        + ex(() -> lk.unreflectSetter(secretField)) + ","
        + ex(() -> lk.unreflectVarHandle(secretField)));
    secret.setAccessible(true);
    secretField.setAccessible(true);
    OtherUnreflect other = OtherUnreflect.make();
    MethodHandle uSecret = lk.unreflect(secret);
    MethodHandle getSecret = lk.unreflectGetter(secretField);
    MethodHandle setSecret = lk.unreflectSetter(secretField);
    setSecret.invoke(other, 20);
    System.out.println("unreflectAccessible="
        + (int) uSecret.invoke(other, 4) + "," + (int) getSecret.invoke(other)
        + "," + ex(() -> lk.unreflectVarHandle(secretField)));

    // unreflect varargs, constructor and final setter semantics.
    Method stat = OtherUnreflect.class.getDeclaredMethod("stat", int[].class);
    MethodHandle uStat = lk.unreflect(stat);
    Constructor ctor = OtherUnreflect.class.getDeclaredConstructor();
    String ctorDenied = ex(() -> lk.unreflectConstructor(ctor));
    ctor.setAccessible(true);
    MethodHandle uCtor = lk.unreflectConstructor(ctor);
    Object made = (Object) uCtor.invoke();
    Field finF = MethodHandlesUnreflectAdapters.class.getDeclaredField("fin");
    Field sfinF = MethodHandlesUnreflectAdapters.class.getDeclaredField("sfin");
    System.out.println("unreflectMisc="
        + uStat.isVarargsCollector() + ":" + (int) uStat.invoke(1, 2, 3) + ","
        + ctorDenied + ":" + (made instanceof OtherUnreflect) + ","
        + ex(() -> lk.unreflectSetter(finF)) + ","
        + ex(() -> lk.unreflectSetter(sfinF)));
    finF.setAccessible(true);
    sfinF.setAccessible(true);
    MethodHandle finSet = lk.unreflectSetter(finF);
    finSet.invoke(inst, 8);
    System.out.println("unreflectFinal=" + inst.fin
        + "," + ex(() -> lk.unreflectSetter(sfinF)));

    // filterValue with and without extra coordinates.
    MethodHandle toInt = lk.findStatic(MethodHandlesUnreflectAdapters.class, "parse",
        MethodType.methodType(int.class, String.class));
    MethodHandle fromInt = lk.findStatic(MethodHandlesUnreflectAdapters.class, "str",
        MethodType.methodType(String.class, int.class));
    VarHandle intVH = lk.findVarHandle(MethodHandlesUnreflectAdapters.class, "field", int.class);
    VarHandle fv = MethodHandles.filterValue(intVH, toInt, fromInt);
    fv.set(inst, "42");
    System.out.println("filterValue=" + fv.varType() + "," + fv.coordinateTypes()
        + ":" + fv.get(inst) + ":" + fv.getAndSet(inst, "7") + ":" + fv.get(inst)
        + ":" + fv.compareAndSet(inst, "7", "9")
        + ":" + fv.compareAndExchange(inst, "9", "12") + ":" + fv.get(inst));
    MethodHandle mulTo = lk.findStatic(MethodHandlesUnreflectAdapters.class, "mulFilter",
        MethodType.methodType(int.class, int.class, int.class));
    MethodHandle divFrom = lk.findStatic(MethodHandlesUnreflectAdapters.class, "divFilter",
        MethodType.methodType(int.class, int.class, int.class));
    VarHandle fv2 = MethodHandles.filterValue(intVH, mulTo, divFrom);
    fv2.set(inst, 2, 5);
    System.out.println("filterValueCoords=" + fv2.coordinateTypes() + ":"
        + fv2.get(inst, 2) + ":" + fv2.getAndSet(inst, 2, 7)
        + ":" + fv2.get(inst, 2) + ":" + fv2.compareAndSet(inst, 2, 7, 8)
        + ":" + fv2.compareAndExchange(inst, 2, 8, 9) + ":" + fv2.get(inst, 2));

    // Coordinate adapters on array and static-field var handles.
    int[] arr = new int[5];
    VarHandle arrVH = MethodHandles.arrayElementVarHandle(int[].class);
    VarHandle fc = MethodHandles.filterCoordinates(arrVH, 1, toInt);
    fc.set(arr, "2", 33);
    System.out.println("filterCoords=" + fc.coordinateTypes() + ":" + fc.get(arr, "2")
        + ":" + fc.compareAndSet(arr, "2", 33, 44) + ":" + fc.get(arr, "2"));

    VarHandle ic = MethodHandles.insertCoordinates(arrVH, 1, Integer.valueOf(3));
    ic.set(arr, 55);
    System.out.println("insertCoords=" + ic.coordinateTypes() + ":" + ic.get(arr)
        + ":" + ic.compareAndSet(arr, 55, 66) + ":" + ic.get(arr));

    VarHandle pc = MethodHandles.permuteCoordinates(arrVH,
        Arrays.asList(int.class, int[].class), new int[]{1, 0});
    pc.set(2, arr, 77);
    System.out.println("permuteCoords=" + pc.coordinateTypes() + ":" + pc.get(2, arr)
        + ":" + pc.compareAndSet(2, arr, 77, 88) + ":" + pc.get(2, arr));

    MethodHandle parseOff = lk.findStatic(MethodHandlesUnreflectAdapters.class, "parseOffset",
        MethodType.methodType(int.class, String.class, int.class));
    VarHandle cc = MethodHandles.collectCoordinates(arrVH, 1, parseOff);
    cc.set(arr, "3", 1, 99);
    System.out.println("collectCoords=" + cc.coordinateTypes() + ":" + cc.get(arr, "3", 0)
        + ":" + cc.compareAndSet(arr, "3", 0, 99, 100) + ":" + cc.get(arr, "3", 0));

    VarHandle dc = MethodHandles.dropCoordinates(arrVH, 0, String.class);
    dc.set("ignored", arr, 4, 42);
    VarHandle sfVH = lk.findStaticVarHandle(MethodHandlesUnreflectAdapters.class, "sfield", int.class);
    VarHandle dc2 = MethodHandles.dropCoordinates(sfVH, 0, String.class, long.class);
    dc2.set("s", 9L, 314);
    System.out.println("dropCoords=" + dc.coordinateTypes() + ":" + dc.get("ignored", arr, 4)
        + ":" + dc2.coordinateTypes() + ":" + dc2.get("s", 9L));

    System.out.println("adapterMeta="
        + fv.accessModeType(VarHandle.AccessMode.GET) + ","
        + fv.accessModeType(VarHandle.AccessMode.SET) + ","
        + fv2.accessModeType(VarHandle.AccessMode.COMPARE_AND_SET) + ","
        + fc.accessModeType(VarHandle.AccessMode.GET) + ","
        + cc.accessModeType(VarHandle.AccessMode.GET));

    System.out.println("adapterErrors="
        + ex(() -> MethodHandles.filterValue(intVH, toInt, mulTo)) + ","
        + ex(() -> MethodHandles.filterCoordinates(arrVH, 5, toInt)) + ","
        + ex(() -> MethodHandles.filterCoordinates(arrVH, 1, (MethodHandle) null)) + ","
        + ex(() -> MethodHandles.insertCoordinates(arrVH, 1, 1, 2)) + ","
        + ex(() -> MethodHandles.permuteCoordinates(arrVH,
            Arrays.asList(int[].class, int.class), new int[]{0})) + ","
        + ex(() -> MethodHandles.collectCoordinates(arrVH, 1, fromInt)) + ","
        + ex(() -> MethodHandles.dropCoordinates(arrVH, 3, int.class)));
  }
}

class OtherUnreflect {
  private OtherUnreflect() {}
  static OtherUnreflect make() { return new OtherUnreflect(); }
  private int secret = 11;
  private int secretMethod(int x) { return x + 1; }
  public static int stat(int... xs) { return xs.length; }
}
