import java.util.Random;

// RandomBasics.java covers java.util.Random's JVM-compatible LCG: seeded
// sequences, bounded ints, longs, doubles and bucket distribution.
public class RandomBasics {
  public static void main(String[] a) {
    Random r = new Random(42L);
    System.out.println("a=" + r.nextInt() + "," + r.nextInt(100) + "," + r.nextInt(1000) + ","
        + r.nextLong() + "," + r.nextBoolean() + "," + r.nextDouble() + "," + r.nextFloat());
    r.setSeed(7L);
    System.out.println("b=" + r.nextInt() + "," + r.nextInt(16) + "," + r.nextLong()
        + "," + r.nextDouble());
    Random q = new Random(123456789L);
    int[] buckets = new int[10];
    for (int i = 0; i < 1000; i++) buckets[q.nextInt(10)]++;
    StringBuilder sb = new StringBuilder();
    for (int i = 0; i < buckets.length; i++) sb.append(buckets[i]).append(' ');
    System.out.println("buckets=" + sb.toString().trim());
  }
}
