// release: 21
// MethodHandlesAdvanced.java covers MethodHandle combinators, loops, unreflect,
// MethodHandleInfo, VarHandle invokers and view VarHandles beyond lambdas.
import java.lang.invoke.*;
import java.lang.reflect.*;
import java.nio.*;
import java.util.*;
import static java.lang.invoke.MethodHandles.*;
import static java.lang.invoke.MethodType.*;

public class MethodHandlesAdvanced {
  int field = 5;
  static int sfield = 7;

  static int add(int a, int b) { return a + b; }
  static int mul(int a, int b) { return a * b; }
  static int sub(int a, int b) { return a - b; }
  static int id(int x) { return x; }
  static int thrower(int x) { if (x < 0) throw new IllegalArgumentException("neg"); return x * 2; }
  static int onEx(IllegalArgumentException e, int x) { return -x; }
  static int cleanupNormal(Throwable t, int r, int x) { return r + (t == null ? 100 : -100); }
  static int cleanupThrow(Throwable t, int r, int x) throws Throwable {
    if (t != null) throw new IllegalStateException("clean", t);
    return r;
  }
  static int boom(int x) { throw new RuntimeException("boom"); }
  static int noopClean(Throwable t, int r) { return r + 1; }
  static boolean lt(int i, int n) { return i < n; }
  static int inc(int i, int n) { return i + 1; }
  static int inc(int i, int acc, int k) { return i + 1; }
  static int sumIdx(int v, int i) { return v + i; }
  static int sumN(int v, int i, int n) { return v + i + n; }
  static int one(int k) { return 1; }
  static int mult3(int i, int acc, int k) { return i * acc; }
  static boolean pred3(int i, int acc, int k) { return i < k; }
  static int fin3(int i, int acc, int k) { return acc; }
  static int initZero(int n) { return 0; }
  static List<String> newList() { return new ArrayList<>(); }
  static List<String> collectRev(List<String> l, Object o) { l.add(0, (String) o); return l; }
  static Iterator<String> iters(List<String> l) { return l.iterator(); }
  static List<String> stepRev(List<String> l, String s) { l.add(0, s); return l; }
  static void void0() {}
  static void trace(String tag, int x) { System.out.println("trace=" + tag + x); }

  static class Base { int v(int x) { return x + 1; } }
  static class Sub extends Base {
    int v(int x) { return x + 10; }
    int priv(int x) { return x + 20; }
  }

  interface ThrowingRunnable { void run() throws Throwable; }

  static String errorOf(ThrowingRunnable r) {
    try { r.run(); return "ok"; }
    catch (Throwable t) {
      Throwable c = t.getCause();
      return (c != null ? c : t).getClass().getSimpleName();
    }
  }

  public static void main(String[] args) throws Throwable {
    Lookup lk = lookup();
    MethodType ii_i = methodType(int.class, int.class, int.class);
    MethodHandle addH = lk.findStatic(MethodHandlesAdvanced.class, "add", ii_i);
    MethodHandle mulH = lk.findStatic(MethodHandlesAdvanced.class, "mul", ii_i);
    MethodHandle subH = lk.findStatic(MethodHandlesAdvanced.class, "sub", ii_i);
    MethodHandle idH = lk.findStatic(MethodHandlesAdvanced.class, "id", methodType(int.class, int.class));

    // permuteArguments: swap, duplicate and drop arguments.
    MethodHandle p1 = permuteArguments(subH, ii_i, new int[]{1, 0});
    MethodHandle p2 = permuteArguments(addH, methodType(int.class, int.class), new int[]{0, 0});
    MethodHandle p3 = permuteArguments(addH, methodType(int.class, int.class, int.class, int.class), new int[]{2, 0});
    System.out.println("perm=" + (int) p1.invokeExact(10, 3) + ","
        + (int) p2.invokeExact(5) + "," + (int) p3.invokeExact(1, 9, 4));

    // fold/collect/filter adapters including void-returning helpers.
    MethodHandle traceTrace = lk.findStatic(MethodHandlesAdvanced.class, "trace",
        methodType(void.class, String.class, int.class));
    MethodHandle traceVoid = insertArguments(traceTrace, 0, "f");
    MethodHandle foldVoid = foldArguments(addH, traceVoid);
    System.out.println("foldVoid=" + (int) foldVoid.invokeExact(4, 6));
    MethodHandle collectVoid = collectArguments(addH, 1, traceVoid);
    System.out.println("collectVoid=" + collectVoid.type() + ":" + (int) collectVoid.invokeExact(4, 9, 6));
    MethodHandle filterNull = filterArguments(addH, 0, new MethodHandle[]{null, null});
    System.out.println("filterNull=" + (int) filterNull.invokeExact(8, 9));
    MethodHandle voidTarget = lk.findStatic(MethodHandlesAdvanced.class, "void0", methodType(void.class));
    MethodHandle voidFilter = lk.findStatic(MethodHandlesAdvanced.class, "initZero",
        methodType(int.class, int.class));
    MethodHandle voidRetFilter = filterReturnValue(voidTarget, constant(int.class, 5));
    System.out.println("voidRetFilter=" + (int) voidRetFilter.invokeExact());

    // catchException / throwException.
    MethodHandle thr = lk.findStatic(MethodHandlesAdvanced.class, "thrower", methodType(int.class, int.class));
    MethodHandle onEx = lk.findStatic(MethodHandlesAdvanced.class, "onEx",
        methodType(int.class, IllegalArgumentException.class, int.class));
    MethodHandle caught = catchException(thr, IllegalArgumentException.class, onEx);
    System.out.println("catch=" + (int) caught.invokeExact(3) + "," + (int) caught.invokeExact(-4));
    MethodHandle thrower2 = throwException(String.class, IllegalStateException.class);
    System.out.println("throwType=" + thrower2.type() + ":"
        + errorOf(() -> { String s = (String) thrower2.invokeExact(new IllegalStateException("x")); })
        + ":" + errorOf(() -> { int x = (int) caught.invokeExact(1); }));

    // tableSwitch.
    MethodHandle concatDummy = dropArguments(lk.findVirtual(String.class, "concat",
        methodType(String.class, String.class)), 0, int.class);
    MethodHandle swFallback = insertArguments(concatDummy, 1, "D:");
    MethodHandle sw0 = insertArguments(concatDummy, 1, "A:");
    MethodHandle sw1 = insertArguments(concatDummy, 1, "B:");
    MethodHandle sw = tableSwitch(swFallback, sw0, sw1);
    System.out.println("switch=" + (String) sw.invokeExact(0, "x") + ","
        + (String) sw.invokeExact(1, "y") + "," + (String) sw.invokeExact(5, "z"));

    // whileLoop, doWhileLoop, countedLoop (3 and 4 arg) and iteratedLoop.
    MethodHandle wInit = dropArguments(constant(int.class, 0), 0, int.class);
    MethodHandle wPred = lk.findStatic(MethodHandlesAdvanced.class, "lt",
        methodType(boolean.class, int.class, int.class));
    MethodHandle wBody = lk.findStatic(MethodHandlesAdvanced.class, "inc",
        methodType(int.class, int.class, int.class));
    MethodHandle wh = whileLoop(wInit, wPred, wBody);
    MethodHandle dh = doWhileLoop(wInit, wBody, wPred);
    System.out.println("loops=" + (int) wh.invokeExact(5) + "," + (int) dh.invokeExact(5));
    MethodHandle cnt = constant(int.class, 5);
    MethodHandle cbody = lk.findStatic(MethodHandlesAdvanced.class, "sumIdx",
        methodType(int.class, int.class, int.class));
    MethodHandle cl3 = countedLoop(cnt, null, cbody);
    MethodHandle cl4 = countedLoop(constant(int.class, 2), cnt, constant(int.class, 0), cbody);
    MethodHandle clExt = countedLoop(identity(int.class),
        lk.findStatic(MethodHandlesAdvanced.class, "initZero", methodType(int.class, int.class)),
        lk.findStatic(MethodHandlesAdvanced.class, "sumN",
            methodType(int.class, int.class, int.class, int.class)));
    System.out.println("counted=" + (int) cl3.invokeExact() + "," + (int) cl4.invokeExact()
        + "," + clExt.type() + ":" + (int) clExt.invokeExact(10));
    MethodHandle iinit = lk.findStatic(MethodHandlesAdvanced.class, "newList", methodType(List.class));
    MethodHandle ibody = lk.findStatic(MethodHandlesAdvanced.class, "collectRev",
        methodType(List.class, List.class, Object.class));
    MethodHandle il = iteratedLoop(null, iinit, ibody);
    System.out.println("iter=" + il.type() + ":" + il.invoke(Arrays.asList("a", "b", "c")));
    MethodHandle it = lk.findStatic(MethodHandlesAdvanced.class, "iters",
        methodType(Iterator.class, List.class));
    MethodHandle istep = lk.findStatic(MethodHandlesAdvanced.class, "stepRev",
        methodType(List.class, List.class, String.class));
    MethodHandle il2 = iteratedLoop(it, iinit, istep);
    System.out.println("iter2=" + il2.invoke(Arrays.asList("x", "y", "z")));

    // Generic loop combinator.
    MethodHandle[] c1 = new MethodHandle[]{null,
        lk.findStatic(MethodHandlesAdvanced.class, "inc",
            methodType(int.class, int.class, int.class, int.class))};
    MethodHandle[] c2 = new MethodHandle[]{
        lk.findStatic(MethodHandlesAdvanced.class, "one", methodType(int.class, int.class)),
        lk.findStatic(MethodHandlesAdvanced.class, "mult3",
            methodType(int.class, int.class, int.class, int.class)),
        lk.findStatic(MethodHandlesAdvanced.class, "pred3",
            methodType(boolean.class, int.class, int.class, int.class)),
        lk.findStatic(MethodHandlesAdvanced.class, "fin3",
            methodType(int.class, int.class, int.class, int.class))};
    MethodHandle loopH = loop(c1, c2);
    System.out.println("loop=" + loopH.type() + ":" + (int) loopH.invokeExact(5));

    // tryFinally normal and exceptional cleanup.
    MethodHandle tf = tryFinally(thr, lk.findStatic(MethodHandlesAdvanced.class, "cleanupNormal",
        methodType(int.class, Throwable.class, int.class, int.class)));
    MethodHandle tf2 = tryFinally(lk.findStatic(MethodHandlesAdvanced.class, "inc",
        methodType(int.class, int.class, int.class)),
        lk.findStatic(MethodHandlesAdvanced.class, "noopClean",
            methodType(int.class, Throwable.class, int.class)));
    MethodHandle tfThrow = tryFinally(lk.findStatic(MethodHandlesAdvanced.class, "boom",
        methodType(int.class, int.class)),
        lk.findStatic(MethodHandlesAdvanced.class, "cleanupThrow",
            methodType(int.class, Throwable.class, int.class, int.class)));
    System.out.println("tryFinally=" + (int) tf.invokeExact(7) + "," + (int) tf2.invokeExact(4, 2)
        + "," + errorOf(() -> { int v = (int) tf.invokeExact(-3); })
        + "," + errorOf(() -> { int v = (int) tfThrow.invokeExact(1); }));

    // dropReturn / dropArgumentsToMatch / asType / explicitCastArguments.
    MethodHandle dr = dropReturn(addH);
    MethodHandle dtm = dropArgumentsToMatch(addH, 1, Arrays.asList(int.class, String.class, int.class), 0);
    System.out.println("adapters=" + dr.type() + "," + dtm.type() + ":" + (int) dtm.invokeExact(3, 0, "x", 4));
    System.out.println("asType=" + errorOf(() -> {
          addH.asType(methodType(long.class, long.class, long.class));
        })
        + ":" + errorOf(() -> {
          long l = (long) explicitCastArguments(addH, methodType(long.class, long.class, long.class))
              .invokeExact(5L, 7L);
        })
        + ":" + (int) explicitCastArguments(addH, methodType(int.class, long.class, long.class))
              .invokeExact(5L, 7L)
        + ":" + (int) lk.findStatic(MethodHandlesAdvanced.class, "void0", methodType(void.class))
              .asType(methodType(int.class)).invokeExact());

    // unreflect family and MethodHandleInfo.
    Method mAdd = MethodHandlesAdvanced.class.getDeclaredMethod("add", int.class, int.class);
    MethodHandle uAdd = lk.unreflect(mAdd);
    Constructor ctor = MethodHandlesAdvanced.class.getDeclaredConstructor();
    MethodHandle uCtor = lk.unreflectConstructor(ctor);
    MethodHandlesAdvanced inst = (MethodHandlesAdvanced) uCtor.invokeExact();
    Field f = MethodHandlesAdvanced.class.getDeclaredField("field");
    Field sf = MethodHandlesAdvanced.class.getDeclaredField("sfield");
    MethodHandle getF = lk.unreflectGetter(f);
    MethodHandle setF = lk.unreflectSetter(f);
    setF.invokeExact(inst, 42);
    lk.unreflectSetter(sf).invokeExact(99);
    VarHandle uvh = lk.unreflectVarHandle(f);
    uvh.set(inst, 55);
    Method mPriv = Sub.class.getDeclaredMethod("priv", int.class);
    Method mBase = Base.class.getDeclaredMethod("v", int.class);
    MethodHandle uSpec = lk.in(Sub.class).unreflectSpecial(mBase, Sub.class);
    System.out.println("unreflect=" + (int) uAdd.invokeExact(4, 5) + ","
        + (int) getF.invokeExact(inst) + "," + (int) lk.unreflectGetter(sf).invokeExact()
        + "," + uvh.get(inst) + "," + (int) lk.unreflect(mPriv).invokeExact(new Sub(), 1)
        + "," + (int) uSpec.invokeExact(new Sub(), 1));

    MethodHandleInfo info = lk.revealDirect(addH);
    System.out.println("info=" + info.getReferenceKind() + ","
        + info.getDeclaringClass().getSimpleName() + "," + info.getName() + ","
        + info.getMethodType() + "," + info.getModifiers() + "," + info.isVarArgs()
        + "," + info);
    Method reflected = info.reflectAs(Method.class, lk);
    Method reflected2 = MethodHandles.reflectAs(Method.class, addH);
    MethodHandleInfo fanInfo = lk.revealDirect(lk.findGetter(MethodHandlesAdvanced.class, "field", int.class));
    System.out.println("infoReflect=" + reflected.getName() + "," + reflected2.getName()
        + ",fan=" + fanInfo.getReferenceKind() + "," + fanInfo.getMethodType() + "," + fanInfo);
    System.out.println("rk=" + MethodHandleInfo.referenceKindToString(6) + ":"
        + MethodHandleInfo.toString(5, String.class, "length", methodType(int.class)));

    // VarHandle invokers and view handles.
    VarHandle vh = lk.findVarHandle(MethodHandlesAdvanced.class, "field", int.class);
    MethodHandle vhGet = varHandleInvoker(VarHandle.AccessMode.GET, methodType(int.class, MethodHandlesAdvanced.class));
    MethodHandle vhSet = varHandleInvoker(VarHandle.AccessMode.SET,
        methodType(void.class, MethodHandlesAdvanced.class, int.class));
    vhSet.invokeExact(vh, inst, 77);
    MethodHandle vhGetExact = varHandleExactInvoker(VarHandle.AccessMode.GET,
        methodType(int.class, MethodHandlesAdvanced.class));
    System.out.println("vhInv=" + vhGet.type() + ":" + (int) vhGet.invokeExact(vh, inst)
        + ":" + (int) vhGetExact.invokeExact(vh, inst));

    VarHandle bav = byteArrayViewVarHandle(int[].class, ByteOrder.BIG_ENDIAN);
    byte[] ba = new byte[8];
    bav.set(ba, 1, 0x01020304);
    VarHandle bavLe = byteArrayViewVarHandle(int[].class, ByteOrder.LITTLE_ENDIAN);
    bavLe.setVolatile(ba, 4, 10);
    int old = (int) bavLe.getAndAdd(ba, 4, 5);
    boolean cas = bavLe.compareAndSet(ba, 4, 15, 20);
    VarHandle bbv = byteBufferViewVarHandle(short[].class, ByteOrder.LITTLE_ENDIAN);
    ByteBuffer bb = ByteBuffer.allocate(8);
    bbv.set(bb, 0, (short) 0x1234);
    VarHandle bavExact = bavLe.withInvokeExactBehavior();
    System.out.println("viewExact=" + bavExact.hasInvokeExactBehavior() + ":" + bavExact.get(ba, 4));
    System.out.println("views=" + Arrays.toString(ba) + ":" + Integer.toHexString((int) bav.get(ba, 1))
        + ":" + old + "," + cas + "," + bavLe.get(ba, 4) + ":" + bb.get(0) + "," + bb.get(1)
        + ":" + bbv.get(bb, 0) + ":" + bav.varType() + ":" + bav.coordinateTypes()
        + ":" + bav.accessModeType(VarHandle.AccessMode.GET));
    System.out.println("done");
  }
}
