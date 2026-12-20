import java.util.random.RandomGenerator;
import java.util.random.RandomGeneratorFactory;

public class Main {
    static final String[] NAMES = {
        "L32X64MixRandom", "L64X128MixRandom", "L64X128StarStarRandom",
        "L64X256MixRandom", "L64X1024MixRandom", "L128X128MixRandom",
        "L128X256MixRandom", "L128X1024MixRandom", "Xoroshiro128PlusPlus",
        "Xoshiro256PlusPlus"
    };

    static void dump(String name, long seed) {
        RandomGeneratorFactory<RandomGenerator> f = RandomGeneratorFactory.of(name);
        RandomGenerator g = f.create(seed);
        System.out.println(name + ".class=" + g.getClass().getName());
        System.out.println(name + ".meta=" + f.group() + ":" + f.stateBits() + ":"
            + f.equidistribution() + ":" + f.isStatistical() + ":" + f.isStochastic()
            + ":" + f.isHardware() + ":" + f.isJumpable() + ":" + f.isLeapable()
            + ":" + f.isSplittable() + ":" + f.isStreamable() + ":" + f.isDeprecated());
        System.out.println(name + ".period=" + f.period());
        RandomGenerator a = f.create(seed);
        System.out.println(name + ".longs=" + Long.toHexString(a.nextLong()) + ":"
            + Long.toHexString(a.nextLong()) + ":" + Long.toHexString(a.nextLong()));
        RandomGenerator b = f.create(seed);
        System.out.println(name + ".ints=" + b.nextInt() + ":" + b.nextInt()
            + ":" + b.nextInt(100) + ":" + b.nextInt(-50, 50));
        RandomGenerator c = f.create(seed);
        System.out.println(name + ".ranges=" + c.nextLong(1000L) + ":"
            + c.nextLong(-20L, 20L) + ":" + c.nextBoolean() + ":"
            + c.nextFloat() + ":" + Integer.toHexString(Float.floatToRawIntBits(c.nextFloat()))
            + ":" + Long.toHexString(Double.doubleToRawLongBits(c.nextDouble())));
        RandomGenerator d = f.create(seed);
        long gb = Double.doubleToRawLongBits(d.nextGaussian());
        long gb2 = Double.doubleToRawLongBits(d.nextGaussian(2.0, 0.5));
        long eb = Double.doubleToRawLongBits(d.nextExponential());
        System.out.println(name + ".dist=" + Long.toHexString(gb) + ":"
            + Long.toHexString(gb2) + ":" + Long.toHexString(eb));
        RandomGenerator e = f.create(seed);
        byte[] bytes = new byte[11];
        e.nextBytes(bytes);
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < bytes.length; i++) {
            if (i > 0) sb.append(',');
            sb.append(bytes[i]);
        }
        System.out.println(name + ".bytes=" + sb);
    }

    public static void main(String[] args) {
        System.out.println("default=" + RandomGenerator.getDefault().getClass().getName());
        System.out.println("factoryDefault=" + RandomGeneratorFactory.getDefault().name());
        for (int i = 0; i < NAMES.length; i++) dump(NAMES[i], 42L);

        RandomGeneratorFactory<RandomGenerator> f = RandomGeneratorFactory.of("L32X64MixRandom");
        byte[] seed = {1, 2, 3, 4, 5, 6, 7, 8, 9};
        System.out.println("bytesSeed=" + Long.toHexString(f.create(seed).nextLong()));
        try { RandomGeneratorFactory.of("NoSuchAlgorithm"); }
        catch (IllegalArgumentException ex) { System.out.println("unknown=" + ex.getMessage()); }
        try { RandomGeneratorFactory.of((String) null); }
        catch (NullPointerException ex) { System.out.println("null=" + ex.getMessage()); }
        try { f.create(42L).nextInt(0); }
        catch (IllegalArgumentException ex) { System.out.println("bound=" + ex.getMessage()); }
        try { f.create(42L).nextInt(5, 5); }
        catch (IllegalArgumentException ex) { System.out.println("range=" + ex.getMessage()); }

        RandomGenerator.SplittableGenerator sp =
            (RandomGenerator.SplittableGenerator) RandomGeneratorFactory.of("L64X128MixRandom").create(42L);
        RandomGenerator.SplittableGenerator sp2 = sp.split(sp);
        System.out.println("split=" + Long.toHexString(sp.nextLong()) + ":"
            + Long.toHexString(sp2.nextLong()));

        RandomGenerator.LeapableGenerator lp =
            (RandomGenerator.LeapableGenerator) RandomGeneratorFactory.of("Xoroshiro128PlusPlus").create(42L);
        RandomGenerator.LeapableGenerator cp = lp.copy();
        lp.jump();
        System.out.println("jump=" + Long.toHexString(cp.nextLong()) + ":"
            + Long.toHexString(lp.nextLong()) + ":" + lp.jumpDistance()
            + ":" + lp.leapDistance());
        RandomGenerator.LeapableGenerator lp2 = lp.copy();
        lp2.leap();
        System.out.println("leap=" + Long.toHexString(lp2.nextLong()));

        RandomGenerator s = RandomGeneratorFactory.of("Xoshiro256PlusPlus").create(42L);
        int[] ia = s.ints(4).toArray();
        long[] la = s.longs(3).toArray();
        double[] da = s.doubles(2).toArray();
        System.out.println("streams=" + ia[0] + "," + ia[1] + "," + ia[2] + "," + ia[3]
            + ":" + la[0] + "," + la[1] + "," + la[2] + ":"
            + Long.toHexString(Double.doubleToRawLongBits(da[0])) + ","
            + Long.toHexString(Double.doubleToRawLongBits(da[1])));
    }
}
