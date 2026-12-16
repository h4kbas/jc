// release: 21
// VarHandles.java covers VarHandle-backed atomics on fields and arrays.
import java.lang.invoke.*;
import java.util.concurrent.atomic.*;

public class VarHandles {
  volatile boolean z; volatile byte b; volatile short s; volatile char c;
  volatile int i; volatile long l; volatile float f; volatile double d; volatile String o;
  static volatile int si; static volatile String so;

  static class Box { volatile int n; }

  static String vhError(MethodHandles.Lookup lk, boolean isStatic, Class<?> owner, String name, Class<?> type) {
    try {
      if (isStatic) lk.findStaticVarHandle(owner, name, type);
      else lk.findVarHandle(owner, name, type);
      return "ok";
    } catch (Throwable t) {
      return t.getClass().getSimpleName();
    }
  }

  public static void main(String[] args) throws Throwable {
    VarHandles v = new VarHandles();
    MethodHandles.Lookup lk = MethodHandles.lookup();
    VarHandle hz = lk.findVarHandle(VarHandles.class, "z", boolean.class);
    VarHandle hb = lk.findVarHandle(VarHandles.class, "b", byte.class);
    VarHandle hs = lk.findVarHandle(VarHandles.class, "s", short.class);
    VarHandle hc = lk.findVarHandle(VarHandles.class, "c", char.class);
    VarHandle hi = lk.findVarHandle(VarHandles.class, "i", int.class);
    VarHandle hl = lk.findVarHandle(VarHandles.class, "l", long.class);
    VarHandle hf = lk.findVarHandle(VarHandles.class, "f", float.class);
    VarHandle hd = lk.findVarHandle(VarHandles.class, "d", double.class);
    VarHandle ho = lk.findVarHandle(VarHandles.class, "o", String.class);
    hz.set(v, true); hb.set(v, (byte)-5); hs.set(v, (short)-1234); hc.set(v, 'Z');
    hi.setVolatile(v, 10); hl.setOpaque(v, 10000000000L); hf.setRelease(v, 1.5f); hd.setOpaque(v, 2.25); ho.set(v, "hi");
    System.out.println("fields=" + hz.get(v) + "," + hb.get(v) + "," + hs.get(v) + "," + hc.get(v)
        + "," + hi.getAcquire(v) + "," + hl.getVolatile(v) + "," + hf.get(v) + "," + hd.get(v) + "," + ho.get(v));
    System.out.println("boxed=" + hz.get(v) + "|" + hb.get(v) + "|" + hs.get(v) + "|" + hc.get(v)
        + "|" + hi.get(v) + "|" + hl.get(v) + "|" + hf.get(v) + "|" + hd.get(v) + "|" + ho.get(v));
    System.out.println("cas=" + hi.compareAndSet(v, 10, 11) + "," + hi.weakCompareAndSet(v, 10, 12)
        + "," + hi.weakCompareAndSetPlain(v, 11, 12) + "," + hi.weakCompareAndSetAcquire(v, 12, 13)
        + "," + hi.weakCompareAndSetRelease(v, 13, 14) + "," + hi.get(v));
    System.out.println("cx=" + hi.compareAndExchange(v, 14, 20) + "," + hi.compareAndExchange(v, 14, 21)
        + "," + hi.compareAndExchangeAcquire(v, 20, 22) + "," + hi.compareAndExchangeRelease(v, 22, 23)
        + "," + hi.get(v));
    hi.set(v, 5);
    System.out.println("add=" + hi.getAndAdd(v, 3) + "," + hi.getAndAddAcquire(v, 2)
        + "," + hi.getAndAddRelease(v, 4) + "," + hi.get(v));
    System.out.println("bit=" + hi.getAndBitwiseOr(v, 8) + "," + hi.getAndBitwiseOrAcquire(v, 1)
        + "," + hi.getAndBitwiseOrRelease(v, 2) + "," + hi.getAndBitwiseAnd(v, 0x0f)
        + "," + hi.getAndBitwiseAndAcquire(v, 0x0e) + "," + hi.getAndBitwiseAndRelease(v, 0x0c)
        + "," + hi.getAndBitwiseXor(v, 3) + "," + hi.getAndBitwiseXorAcquire(v, 1)
        + "," + hi.getAndBitwiseXorRelease(v, 2) + "," + hi.get(v));
    System.out.println("swap=" + hi.getAndSet(v, 40) + "," + hi.getAndSetAcquire(v, 41)
        + "," + hi.getAndSetRelease(v, 42) + "," + hi.get(v));

    VarHandle vsi = lk.findStaticVarHandle(VarHandles.class, "si", int.class);
    VarHandle vso = lk.findStaticVarHandle(VarHandles.class, "so", String.class);
    vsi.set(7); vso.set("static");
    System.out.println("static=" + vsi.get() + "," + vsi.getAndAdd(5) + "," + vsi.getVolatile()
        + "," + vso.get() + "," + vso.compareAndSet("static", "next") + "," + vso.get());

    System.out.println("vhType=" + vhError(lk, false, VarHandles.class, "i", long.class)
        + "," + vhError(lk, true, VarHandles.class, "si", long.class)
        + "," + vhError(lk, false, VarHandles.class, "o", Integer.class)
        + "," + vhError(lk, false, VarHandles.class, "l", int.class)
        + "," + vhError(lk, true, VarHandles.class, "so", int.class)
        + "," + vhError(lk, false, VarHandles.class, "missing", int.class)
        + "," + vhError(lk, false, VarHandles.class, "i", int.class)
        + "," + vhError(lk, true, VarHandles.class, "si", int.class)
        + "," + vhError(lk, false, VarHandles.class, "o", String.class)
        + "," + vhError(lk, false, VarHandles.class, "i", null));

    int[] ia = new int[3];
    VarHandle vai = MethodHandles.arrayElementVarHandle(int[].class);
    vai.set(ia, 1, 100);
    System.out.println("ia=" + vai.get(ia, 1) + "," + vai.getAndAdd(ia, 1, 5)
        + "," + vai.compareAndSet(ia, 1, 105, 106) + "," + vai.getVolatile(ia, 1)
        + "," + vai.compareAndExchange(ia, 1, 106, 107) + "," + vai.get(ia, 1));
    byte[] ba = new byte[2];
    VarHandle vab = MethodHandles.arrayElementVarHandle(byte[].class);
    vab.set(ba, 0, (byte)-9);
    System.out.println("ba=" + vab.get(ba, 0) + "," + vab.getAndAdd(ba, 0, (byte)4) + "," + vab.get(ba, 0));
    short[] sa = new short[2]; VarHandle vas = MethodHandles.arrayElementVarHandle(short[].class);
    vas.set(sa, 0, (short)-300);
    System.out.println("sa=" + vas.get(sa, 0) + "," + vas.getAndBitwiseXor(sa, 0, (short)-1) + "," + vas.get(sa, 0));
    char[] ca = new char[2]; VarHandle vac = MethodHandles.arrayElementVarHandle(char[].class);
    vac.set(ca, 1, 'q');
    System.out.println("ca=" + vac.get(ca, 1) + "," + vac.getAndAdd(ca, 1, (char)1) + "," + vac.get(ca, 1));
    long[] la = new long[2]; VarHandle val = MethodHandles.arrayElementVarHandle(long[].class);
    val.set(la, 0, 1234567890123L);
    System.out.println("la=" + val.getAndAdd(la, 0, 7L) + "," + val.get(la, 0));
    float[] fa = new float[2]; VarHandle vaf = MethodHandles.arrayElementVarHandle(float[].class);
    vaf.set(fa, 0, 1.25f);
    System.out.println("fa=" + vaf.getAndAdd(fa, 0, 0.75f) + "," + vaf.get(fa, 0));
    double[] da = new double[2]; VarHandle vad = MethodHandles.arrayElementVarHandle(double[].class);
    vad.set(da, 0, 2.5);
    System.out.println("da=" + vad.getAndAdd(da, 0, 1.25) + "," + vad.get(da, 0));
    boolean[] za = new boolean[2]; VarHandle vaz = MethodHandles.arrayElementVarHandle(boolean[].class);
    vaz.set(za, 0, true);
    System.out.println("za=" + vaz.getAndBitwiseXor(za, 0, true) + "," + vaz.get(za, 0));
    String[] oa = new String[2]; VarHandle vao = MethodHandles.arrayElementVarHandle(String[].class);
    vao.set(oa, 1, "arr");
    System.out.println("oa=" + vao.get(oa, 1) + "," + vao.getAndSet(oa, 1, "arr2") + "," + vao.get(oa, 1));

    final LongAdder la2 = new LongAdder();
    final LongAccumulator lacc = new LongAccumulator((x, y) -> x + y, 0L);
    final Box[] boxes = new Box[4];
    for (int k = 0; k < boxes.length; k++) boxes[k] = new Box();
    final AtomicIntegerFieldUpdater<Box> up = AtomicIntegerFieldUpdater.newUpdater(Box.class, "n");
    final VarHandle hv = lk.findVarHandle(Box.class, "n", int.class);
    Thread[] ts = new Thread[4];
    for (int t = 0; t < ts.length; t++) {
      final int id = t;
      ts[t] = new Thread(new Runnable() { public void run() {
        for (int j = 0; j < 3000; j++) {
          la2.increment();
          lacc.accumulate(1);
          up.incrementAndGet(boxes[id % boxes.length]);
          hv.getAndAdd(boxes[(id + 1) % boxes.length], 1);
        }
      }});
      ts[t].start();
    }
    for (Thread t : ts) t.join();
    int total = 0;
    for (Box bx : boxes) total += bx.n;
    System.out.println("conc=" + la2.sum() + "," + lacc.get() + "," + total);
    VarHandle.fullFence(); VarHandle.acquireFence(); VarHandle.releaseFence();
    VarHandle.loadLoadFence(); VarHandle.storeStoreFence();
    System.out.println("done");
  }
}
