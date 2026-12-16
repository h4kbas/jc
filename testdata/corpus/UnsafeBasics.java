// release: 21
import java.lang.reflect.Field;
import sun.misc.Unsafe;

// UnsafeBasics.java covers sun.misc.Unsafe: memory access, CAS, object and
// array offsets, allocateInstance, static fields, park/unpark and fences.
public class UnsafeBasics {
  static class Node {
    static int inits;
    static int ctors;
    static { inits++; }
    int i;
    long l;
    Object o;
    Node() { ctors++; i = 99; o = "ctor"; }
  }

  static class StaticBox {
    static int value = 13;
  }

  static class Later {
    static { System.out.println("later-init"); }
  }

  public static void main(String[] args) throws Exception {
    Field f = Unsafe.class.getDeclaredField("theUnsafe");
    f.setAccessible(true);
    Unsafe u = (Unsafe) f.get(null);

    System.out.println("addr=" + u.addressSize() + " page=" + (u.pageSize() > 0));
    System.out.println("const=" + Unsafe.ARRAY_BYTE_BASE_OFFSET + ","
        + Unsafe.ARRAY_INT_INDEX_SCALE + "," + Unsafe.ADDRESS_SIZE);
    double[] load = new double[4];
    load[3] = 42.5;
    int ln = u.getLoadAverage(load, 3);
    System.out.println("load=" + ln + "," + Double.isFinite(load[0]) + ","
        + Double.isFinite(load[1]) + "," + Double.isFinite(load[2]) + "," + load[3]);
    try {
      u.getLoadAverage(load, 4);
      System.out.println("loadOob=no");
    } catch (ArrayIndexOutOfBoundsException e) {
      System.out.println("loadOob=yes");
    }

    System.out.println("should=" + u.shouldBeInitialized(Node.class));
    Node n = (Node) u.allocateInstance(Node.class);
    System.out.println("alloc=" + Node.inits + "," + Node.ctors + "," + n.i + "," + n.o);

    long oi = u.objectFieldOffset(Node.class.getDeclaredField("i"));
    long ol = u.objectFieldOffset(Node.class.getDeclaredField("l"));
    long oo = u.objectFieldOffset(Node.class.getDeclaredField("o"));
    u.putInt(n, oi, 42);
    u.putLong(n, ol, 1234567890123L);
    u.putObject(n, oo, "via-unsafe");
    System.out.println("fields=" + n.i + "," + n.l + "," + n.o);
    System.out.println("raw=" + u.getInt(n, oi) + "," + u.getLong(n, ol) + "," + u.getObject(n, oo));

    u.putIntVolatile(n, oi, 7);
    System.out.println("volatile=" + u.getIntVolatile(n, oi));
    u.putOrderedLong(n, ol, 8L);
    System.out.println("ordered=" + u.getLongVolatile(n, ol));

    System.out.println("cas=" + u.compareAndSwapInt(n, oi, 7, 8) + ","
        + u.compareAndSwapInt(n, oi, 7, 9) + "," + n.i);
    System.out.println("anda=" + u.getAndAddInt(n, oi, 5) + "," + u.getAndSetInt(n, oi, 100)
        + "," + n.i);

    int[] ia = new int[4];
    long ib = u.arrayBaseOffset(int[].class);
    long is = u.arrayIndexScale(int[].class);
    u.putInt(ia, ib + 2 * is, 77);
    System.out.println("iarr=" + ia[2] + "," + u.getInt(ia, ib + 2 * is));

    String[] sa = new String[3];
    long sb = u.arrayBaseOffset(String[].class);
    long ss = u.arrayIndexScale(String[].class);
    u.putObject(sa, sb + 1 * ss, "obj");
    System.out.println("oarr=" + sa[1] + "," + (u.getObject(sa, sb + ss) == sa[1]));

    byte[] ba = new byte[4];
    long bb = u.arrayBaseOffset(byte[].class);
    long bs = u.arrayIndexScale(byte[].class);
    u.putByte(ba, bb + bs, (byte) 0xCA);
    System.out.println("barr=" + ba[1] + "," + u.getByte(ba, bb + bs));

    long mem = u.allocateMemory(16);
    u.setMemory(mem, 16, (byte) 0);
    u.putInt(mem, 0x12345678);
    u.putLong(mem + 8, 0x1122334455667788L);
    long mem2 = u.allocateMemory(16);
    u.copyMemory(mem, mem2, 16);
    System.out.println("mem=" + Integer.toHexString(u.getInt(mem)) + ","
        + Long.toHexString(u.getLong(mem2 + 8)));
    long grown = u.reallocateMemory(mem2, 32);
    System.out.println("grown=" + Long.toHexString(u.getLong(grown + 8)));
    u.freeMemory(mem);
    u.freeMemory(grown);

    Field sf = StaticBox.class.getDeclaredField("value");
    long so = u.staticFieldOffset(sf);
    Object base = u.staticFieldBase(sf);
    System.out.println("staticBefore=" + u.shouldBeInitialized(StaticBox.class));
    u.ensureClassInitialized(StaticBox.class);
    System.out.println("static=" + u.getInt(base, so) + " after="
        + u.shouldBeInitialized(StaticBox.class));
    u.putInt(base, so, 21);
    System.out.println("staticSet=" + StaticBox.value);

    System.out.println("laterBefore=" + u.shouldBeInitialized(Later.class));
    u.ensureClassInitialized(Later.class);
    System.out.println("laterAfter=" + u.shouldBeInitialized(Later.class));

    u.unpark(Thread.currentThread());
    u.park(false, 0);
    u.park(false, 1000000L);
    u.loadFence();
    u.storeFence();
    u.fullFence();
    System.out.println("parked+fenced");

    try {
      u.throwException(new IllegalStateException("thrown"));
      System.out.println("not-thrown");
    } catch (IllegalStateException e) {
      System.out.println("thrown=" + e.getMessage());
    }

    try {
      Unsafe.getUnsafe();
      System.out.println("unsafe-open");
    } catch (SecurityException e) {
      System.out.println("unsafe-security");
    }
  }
}
