// release: 21
// VarHandlesFull.java covers full VarHandle access modes, validation,
// boxing, metadata and AccessMode support.
import java.lang.invoke.*;
public class VarHandlesFull {
  boolean z; byte b; short s; char c; int i; long l; float f; double d; String o; Object obj; final int fin=9;
  static boolean sz; static byte sb; static short ss; static char sc; static int si; static long sl; static float sf; static double sd; static String so;
  static class Base { int x; } static class Sub extends Base { }
  static String ex(ThrowingRunnable r) { try { r.run(); return "ok"; } catch(Throwable t) { return t.getClass().getSimpleName(); } }
  interface ThrowingRunnable { void run() throws Throwable; }
  public static void main(String[] args) throws Throwable {
    VarHandlesFull v = new VarHandlesFull();
    MethodHandles.Lookup lk = MethodHandles.lookup();
    VarHandle hi = lk.findVarHandle(VarHandlesFull.class,"i",int.class);
    VarHandle hz = lk.findVarHandle(VarHandlesFull.class,"z",boolean.class);
    VarHandle ho = lk.findVarHandle(VarHandlesFull.class,"obj",Object.class);
    VarHandle hstr = lk.findVarHandle(VarHandlesFull.class,"o",String.class);
    VarHandle hfin = lk.findVarHandle(VarHandlesFull.class,"fin",int.class);
    VarHandle hsi = lk.findStaticVarHandle(VarHandlesFull.class,"si",int.class);
    VarHandle hsstr = lk.findStaticVarHandle(VarHandlesFull.class,"so",String.class);
    System.out.println("objbox=" + ex(()->ho.set(v, 5)) + "," + v.obj + "," + ho.get(v).getClass().getSimpleName()
      + ";" + ex(()->ho.set(v, true)) + "," + v.obj + ";" + ex(()->ho.set(v, 'q')) + "," + v.obj
      + ";" + ex(()->ho.set(v, 1.5f)) + "," + v.obj);
    System.out.println("unbox=" + ex(()->hi.set(v, Integer.valueOf(7))) + "," + v.i + ";" + ex(()->hi.set(v, (short)8)) + "," + v.i
      + ";" + ex(()->hi.set(v, (byte)9)) + "," + v.i + ";" + ex(()->hi.set(v, 'A')) + "," + v.i);
    System.out.println("refcc=" + ex(()->hstr.set(v, new Object())) + ";" + ex(()->hstr.set(v, "ok")) + "," + v.o
      + ";" + ex(()->{ Object x = hstr.get(v); return; }));
    System.out.println("final=" + hfin.get(v) + ";" + ex(()->hfin.set(v, 2)) + ";" + ex(()->hfin.compareAndSet(v, 9, 3)));
    System.out.println("static=" + hsi.get() + "," + hsi.getVolatile() + "," + hsi.getOpaque() + "," + hsi.getAcquire());
    hsi.set(10); System.out.println("s1=" + hsi.get() + "," + hsi.getAndSet(11) + "," + hsi.getAndAdd(3) + "," + hsi.getAndBitwiseOr(8) + "," + hsi.get());
    hsi.setVolatile(20); hsi.setOpaque(21); hsi.setRelease(22);
    System.out.println("s2=" + hsi.compareAndSet(22,23) + "," + hsi.compareAndExchange(22,24) + "," + hsi.compareAndExchange(23,25) + "," + hsi.get());
    hsstr.set("a"); System.out.println("sref=" + hsstr.get() + "," + hsstr.compareAndSet("a","b") + "," + hsstr.compareAndExchange("x","c") + "," + hsstr.get());
    VarHandle hb = lk.findVarHandle(VarHandlesFull.class,"b",byte.class);
    VarHandle hs = lk.findVarHandle(VarHandlesFull.class,"s",short.class);
    VarHandle hc = lk.findVarHandle(VarHandlesFull.class,"c",char.class);
    hb.set(v,(byte)-1); hs.set(v,(short)-2); hc.set(v,'Z');
    System.out.println("types=" + hb.get(v) + "," + hs.get(v) + "," + hc.get(v));
    System.out.println("weak=" + hi.weakCompareAndSetPlain(v,1,1) + "," + hi.compareAndSet(v,1,2) + "," + hi.weakCompareAndSetPlain(v,2,3) + "," + hi.get(v));
    Base base = new Sub();
    VarHandle hsub = lk.findVarHandle(Sub.class,"x",int.class);
    hsub.set((Sub)base, 33);
    System.out.println("inherit=" + hsub.get((Sub)base) + "," + ex(()->hsub.get(base)) + "," + hsub.coordinateTypes() + "," + hsub.varType());
    VarHandle hai = MethodHandles.arrayElementVarHandle(int[].class);
    int[] ia = {10,20};
    System.out.println("arrcx=" + hai.compareAndExchange(ia,0,99,5) + "," + hai.get(ia,0) + "," + hai.compareAndExchange(ia,0,10,5) + "," + hai.get(ia,0));
    System.out.println("arrerr=" + ex(()->hai.get(new String[1],0)) + "," + ex(()->hai.get(null,0)) + "," + ex(()->hai.get(ia,-1)) + "," + ex(()->hai.get(ia,2))
      + "," + ex(()->hai.get(ia,0L)) + "," + ex(()->hai.set(ia,0,1L)));
    VarHandle hoz = MethodHandles.arrayElementVarHandle(boolean[].class);
    boolean[] za = {true};
    System.out.println("boolbit=" + hoz.getAndBitwiseOr(za,0,true) + "," + hoz.get(za,0) + "," + hoz.getAndBitwiseAnd(za,0,false) + "," + hoz.get(za,0)
      + "," + hoz.getAndBitwiseXor(za,0,true) + "," + hoz.get(za,0));
    System.out.println("meta=" + hi.varType() + "," + hi.coordinateTypes() + "," + hsi.coordinateTypes() + "," + hai.varType() + "," + hai.coordinateTypes());
    System.out.println("str=" + hi.toString() + "," + hsi.toString() + "," + hai.toString());
    System.out.println("exact=" + hi.hasInvokeExactBehavior() + "," + hi.withInvokeExactBehavior().hasInvokeExactBehavior() + "," + hi.withInvokeExactBehavior().withInvokeBehavior().hasInvokeExactBehavior());
    System.out.println("support=" + hi.isAccessModeSupported(VarHandle.AccessMode.GET_AND_BITWISE_OR) + "," + ho.isAccessModeSupported(VarHandle.AccessMode.GET_AND_ADD) + "," + hfin.isAccessModeSupported(VarHandle.AccessMode.SET) + "," + hfin.isAccessModeSupported(VarHandle.AccessMode.GET));
    System.out.println("mtype=" + hi.accessModeType(VarHandle.AccessMode.GET) + "," + hi.accessModeType(VarHandle.AccessMode.COMPARE_AND_SET) + "," + hai.accessModeType(VarHandle.AccessMode.GET_AND_ADD));
    MethodHandle mh = hi.toMethodHandle(VarHandle.AccessMode.GET);
    System.out.println("tomh=" + mh.type() + "," + mh.invoke(v) + "," + (int) mh.invokeExact(v));
    System.out.println("find=" + fe(()->lk.findVarHandle(VarHandlesFull.class,"si",int.class)) + "," + fe(()->lk.findStaticVarHandle(VarHandlesFull.class,"i",int.class)) + "," + fe(()->MethodHandles.publicLookup().findVarHandle(VarHandlesFull.class,"i",int.class)));
    StringBuilder sb = new StringBuilder();
    for (VarHandle.AccessMode m : VarHandle.AccessMode.values()) {
      sb.append(m.ordinal()).append(':').append(m.name()).append(':')
        .append(hi.isAccessModeSupported(m) ? "1" : "0")
        .append(hsi.isAccessModeSupported(m) ? "1" : "0")
        .append(hfin.isAccessModeSupported(m) ? "1" : "0")
        .append(hai.isAccessModeSupported(m) ? "1" : "0").append(';');
    }
    System.out.println("modes=" + sb);
    System.out.println("enum=" + VarHandle.AccessMode.valueOf("GET").ordinal() + ","
      + VarHandle.AccessMode.valueOf("GET_AND_BITWISE_XOR_ACQUIRE").name() + ","
      + ex(() -> VarHandle.AccessMode.valueOf("NOPE")));
    VarHandle hex = hi.withInvokeExactBehavior();
    System.out.println("exactOps=" + ex(() -> hex.set(v, (short) 1)) + "," + ex(() -> hex.set(v, 1))
      + "," + ex(() -> { int q = (int) hex.get(v); return; }) + "," + ex(() -> { Object q = hex.get(v); return; }));
    System.out.println("arrcls=" + ex(() -> MethodHandles.arrayElementVarHandle(int.class)) + ","
      + ex(() -> MethodHandles.arrayElementVarHandle(null)));
    System.out.println("done");
  }
  static String fe(ThrowingRunnable r) { return ex(r); }
}
