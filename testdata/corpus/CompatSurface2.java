// release: 21
// CompatSurface2.java covers the second popular-JAR compatibility surface:
// ranged array ops, boxed helpers, buffer views, collection defaults and time.
import java.math.BigInteger;
import java.nio.ByteBuffer;
import java.nio.IntBuffer;
import java.time.Duration;
import java.time.temporal.ChronoUnit;
import java.util.AbstractMap;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.List;
import java.util.concurrent.TimeUnit;

public class CompatSurface2 {
  public static void main(String[] args) {
    byte[] a = {1, 2, 3, 4};
    byte[] b = {0, 2, 3, 9};
    System.out.println("arr=" + Arrays.equals(a, 1, 3, b, 1, 3)
        + "," + Arrays.compareUnsigned(a, 1, 4, b, 1, 4)
        + "," + Arrays.mismatch(a, 0, 4, b, 0, 4));
    int[] ia = {1, 2, 3};
    Integer[] boxed = Arrays.copyOfRange(new Integer[] {1, 2, 3, 4}, 1, 3, Integer[].class);
    System.out.println("arr2=" + boxed.length + "," + Arrays.deepHashCode(new Object[] {ia, a}));

    System.out.println("box=" + Byte.compare((byte) -1, (byte) 1)
        + "," + Short.compare((short) -2, (short) 2)
        + "," + Integer.compare(Integer.valueOf(3), Integer.valueOf(4))
        + "," + Byte.toUnsignedInt((byte) -1)
        + "," + Short.reverseBytes((short) 0x0102)
        + "," + Boolean.getBoolean("jc.no.such.property"));
    NumberFormatHolder.check();

    ByteBuffer bb = ByteBuffer.allocate(24);
    bb.putInt(7).putInt(9).putFloat(1.5f).putLong(1234567890123L);
    ByteBuffer dup = bb.duplicate();
    dup.flip();
    IntBuffer ints = dup.asIntBuffer();
    ints.position(1);
    System.out.println("buf=" + ints.get() + "," + dup.order() + "," + dup.asReadOnlyBuffer().isReadOnly());
    bb.flip();
    System.out.println("buf2=" + bb.getInt() + "," + bb.slice().remaining());

    List<Integer> list = new ArrayList<>(Arrays.asList(1, 2, 3, 4));
    Collections.shuffle(list, new java.util.Random(1));
    Collections.shuffle(list);
    Collections.sort(list);
    System.out.println("coll=" + Collections.binarySearch(list, 3)
        + "," + Collections.disjoint(list, Arrays.asList(9))
        + "," + list.subList(1, 3));
    System.out.println("time=" + TimeUnit.values().length
        + "," + Duration.ofNanos(1500000000L).getSeconds()
        + "," + Duration.of(2, ChronoUnit.SECONDS).toMillis()
        + "," + Duration.ofSeconds(1, 500000000L).getNano());

    System.out.println("math=" + Math.getExponent(8.0)
        + "," + Double.hashCode(1.25)
        + "," + Float.hashCode(1.25f)
        + "," + Math.nextUp(1.0)
        + "," + Math.scalb(1.0, 3));

    AbstractMap.SimpleEntry<String, Integer> e = new AbstractMap.SimpleEntry<>("k", 1);
    e.setValue(2);
    AbstractMap.SimpleImmutableEntry<String, Integer> ie = new AbstractMap.SimpleImmutableEntry<>(e);
    System.out.println("entry=" + e + "," + ie + "," + ie.hashCode());
    BigInteger bi = new BigInteger("10");
    System.out.println("big=" + bi.max(new BigInteger("7")) + "," + bi.min(new BigInteger("7")));

    String latin = new String(new byte[] {(byte) 0xC3, (byte) 0xA9}, 0);
    System.out.println("str=" + "abc".intern().length() + "," + latin);
    System.out.println("rt=" + Runtime.version().feature());
    System.out.println("done");
  }

  static class NumberFormatHolder {
    static void check() {
      try {
        throw new StringIndexOutOfBoundsException(3);
      } catch (StringIndexOutOfBoundsException ex) {
        System.out.println("sioobe=" + ex.getMessage());
      }
      try {
        System.out.println("dec=" + Byte.decode("0x10") + "," + Short.decode("#10"));
      } catch (NumberFormatException ex) {
        System.out.println("bad");
      }
    }
  }
}
