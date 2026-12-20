package e2e

import (
	"os"
	"path/filepath"
	"testing"
)

// TestJdkRandom differential-checks the jdk.random provider algorithms and
// RandomGenerator/RandomGeneratorFactory contracts against HotSpot.
func TestJdkRandom(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "JdkRandom.java")
	code := `import java.util.random.RandomGenerator;
import java.util.random.RandomGeneratorFactory;
import jdk.random.L32X64MixRandom;
import jdk.random.L64X128MixRandom;
import jdk.random.L64X256MixRandom;
import jdk.random.L128X128MixRandom;
import jdk.random.L128X256MixRandom;
import jdk.random.Xoroshiro128PlusPlus;
import jdk.random.Xoshiro256PlusPlus;

public class JdkRandom {
    interface Body { void run(); }
    static void probe(String name, Body b) {
        try { b.run(); }
        catch (Throwable e) {
            String msg = (e instanceof IllegalArgumentException) ? ":" + e.getMessage() : "";
            System.out.println(name + "=" + e.getClass().getName() + msg);
        }
    }
    static String bytes(byte[] a) {
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < a.length; i++) { if (i > 0) sb.append(','); sb.append(a[i]); }
        return sb.toString();
    }
    static void provider(String name, long seed) {
        RandomGeneratorFactory<RandomGenerator> f = RandomGeneratorFactory.of(name);
        RandomGenerator g = f.create(seed);
        System.out.println(name + "|" + g.getClass().getName() + "|" + f.group() + "|"
            + f.stateBits() + "|" + f.equidistribution() + "|" + f.period() + "|"
            + f.isStatistical() + "|" + f.isStochastic() + "|" + f.isHardware() + "|"
            + f.isArbitrarilyJumpable() + "|" + f.isJumpable() + "|" + f.isLeapable() + "|"
            + f.isSplittable() + "|" + f.isStreamable() + "|" + f.isDeprecated());
        RandomGenerator a = f.create(seed);
        System.out.println(name + "=" + Long.toHexString(a.nextLong()) + ","
            + Long.toHexString(a.nextLong()) + "," + a.nextInt() + ","
            + a.nextInt(37) + "," + a.nextInt(-9, 11) + "," + a.nextLong(101L) + ","
            + a.nextLong(-50L, 50L) + "," + a.nextBoolean() + ","
            + Long.toHexString(Float.floatToRawIntBits(a.nextFloat())) + ","
            + Long.toHexString(Double.doubleToRawLongBits(a.nextDouble())) + ","
            + Long.toHexString(Double.doubleToRawLongBits(a.nextGaussian())) + ","
            + Long.toHexString(Double.doubleToRawLongBits(a.nextGaussian(-1.5, 2.25))) + ","
            + Long.toHexString(Double.doubleToRawLongBits(a.nextExponential())));
        byte[] buf = new byte[17];
        RandomGenerator b = f.create(seed);
        b.nextBytes(buf);
        System.out.println(name + ".bytes=" + bytes(buf));
        byte[] sd = {9, 8, 7, 6, 5, 4, 3, 2, 1, 0, -1, -2};
        System.out.println(name + ".seed=" + Long.toHexString(f.create(sd).nextLong())
            + ":" + Long.toHexString(f.create(sd).nextLong()));
    }
    public static void main(String[] args) {
        String[] names = {
            "L32X64MixRandom", "L64X128MixRandom", "L64X128StarStarRandom",
            "L64X256MixRandom", "L64X1024MixRandom", "L128X128MixRandom",
            "L128X256MixRandom", "L128X1024MixRandom", "Xoroshiro128PlusPlus",
            "Xoshiro256PlusPlus"
        };
        for (int i = 0; i < names.length; i++) provider(names[i], 0x123456789abcdefL);
        System.out.println("defaults=" + RandomGenerator.getDefault().getClass().getName()
            + ":" + RandomGeneratorFactory.getDefault().name());

        L32X64MixRandom l32 = new L32X64MixRandom(3, 5, 7, 9);
        L64X128MixRandom l64 = new L64X128MixRandom(3L, 5L, 7L, 9L);
        L64X256MixRandom l256 = new L64X256MixRandom(3L, 5L, 7L, 9L, 11L, 13L);
        L128X128MixRandom l128 = new L128X128MixRandom(3L, 5L, 7L, 9L, 11L, 13L);
        L128X256MixRandom l128256 = new L128X256MixRandom(3L, 5L, 7L, 9L, 11L, 13L, 15L, 17L);
        Xoroshiro128PlusPlus xo = new Xoroshiro128PlusPlus(3L, 5L);
        Xoshiro256PlusPlus xs = new Xoshiro256PlusPlus(3L, 5L, 7L, 9L);
        System.out.println("ctors=" + Long.toHexString(l32.nextLong()) + ":"
            + Long.toHexString(l64.nextLong()) + ":" + Long.toHexString(l256.nextLong()) + ":"
            + Long.toHexString(l128.nextLong()) + ":" + Long.toHexString(l128256.nextLong()) + ":"
            + Long.toHexString(xo.nextLong()) + ":" + Long.toHexString(xs.nextLong()));

        RandomGenerator.SplittableGenerator sp =
            ((RandomGenerator.SplittableGenerator) RandomGeneratorFactory.of("L32X64MixRandom").create(42L)).split();
        RandomGenerator.SplittableGenerator spSrc =
            (RandomGenerator.SplittableGenerator) RandomGeneratorFactory.of("L64X128MixRandom").create(42L);
        System.out.println("split=" + Long.toHexString(sp.nextInt()) + ":"
            + Long.toHexString(spSrc.split(spSrc).nextLong()) + ":"
            + Long.toHexString(((L64X128MixRandom) spSrc).split(spSrc, 99L).nextLong()));

        RandomGenerator.LeapableGenerator lp =
            (RandomGenerator.LeapableGenerator) RandomGeneratorFactory.of("Xoshiro256PlusPlus").create(42L);
        RandomGenerator.LeapableGenerator cp = lp.copy();
        lp.jump();
        RandomGenerator.LeapableGenerator cp2 = lp.copy();
        lp.leap();
        System.out.println("jump=" + Long.toHexString(cp.nextLong()) + ":"
            + Long.toHexString(cp2.nextLong()) + ":" + Long.toHexString(lp.nextLong()) + ":"
            + lp.jumpDistance() + ":" + lp.leapDistance());

        RandomGenerator s = RandomGeneratorFactory.of("L64X256MixRandom").create(42L);
        int[] ia = s.ints(3).toArray();
        int[] ib = s.ints(3, -5, 5).toArray();
        long[] la = s.longs(3).toArray();
        double[] da = s.doubles(3, 1.0, 2.0).toArray();
        System.out.println("streams=" + ia[0] + "," + ia[1] + "," + ia[2] + ":"
            + ib[0] + "," + ib[1] + "," + ib[2] + ":" + la[0] + "," + la[1] + "," + la[2] + ":"
            + Long.toHexString(Double.doubleToRawLongBits(da[0])) + ","
            + Long.toHexString(Double.doubleToRawLongBits(da[1])) + ","
            + Long.toHexString(Double.doubleToRawLongBits(da[2])));

        probe("unknown", () -> RandomGeneratorFactory.of("MissingAlgorithm"));
        probe("null", () -> RandomGenerator.of((String) null));
        probe("intBound0", () -> RandomGenerator.of("L32X64MixRandom").nextInt(0));
        probe("intRangeEq", () -> RandomGenerator.of("L32X64MixRandom").nextInt(4, 4));
        probe("longBoundNeg", () -> RandomGenerator.of("L32X64MixRandom").nextLong(-1L));
        probe("doubleBound0", () -> RandomGenerator.of("L32X64MixRandom").nextDouble(0.0));
        probe("doubleRange", () -> RandomGenerator.of("L32X64MixRandom").nextDouble(2.0, 1.0));
        probe("gaussSd", () -> RandomGenerator.of("L32X64MixRandom").nextGaussian(0.0, -1.0));
        probe("badCat", () -> RandomGenerator.SplittableGenerator.of("Xoshiro256PlusPlus"));
        probe("badLeap", () -> RandomGenerator.LeapableGenerator.of("L32X64MixRandom"));
        probe("bytesNull", () -> RandomGenerator.of("L32X64MixRandom").nextBytes(null));
    }
}`
	if err := os.WriteFile(src, []byte(code), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	// jdk.random is not in the --release 21 symbol set and its package is not
	// exported to unnamed modules, so compile and run the HotSpot reference
	// with explicit module flags.
	javac(t, "--add-modules", "jdk.random", "--add-exports", "jdk.random/jdk.random=ALL-UNNAMED", "-d", classes, src)
	want := run(t, "", "java", "--add-modules", "jdk.random", "--add-exports", "jdk.random/jdk.random=ALL-UNNAMED", "-cp", classes, "JdkRandom")
	if want.code != 0 {
		t.Fatalf("hotspot failed: code=%d stderr=%s", want.code, want.err)
	}
	bin := filepath.Join(tmp, "jdkrandom")
	// Build from the compiled classes: jc's javac invocation uses --release,
	// which cannot resolve the jdk.random module.
	built := run(t, "", jc, "build", "-cp", classes, "-o", bin, filepath.Join(classes, "JdkRandom.class"))
	if built.code != 0 {
		t.Fatalf("jc build failed: code=%d\nstdout:\n%s\nstderr:\n%s", built.code, built.out, built.err)
	}
	got := run(t, "", bin)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("native mismatch\nexit jc=%d java=%d\n--- java ---\n%s\n--- jc ---\n%s\nstderr:\n%s",
			got.code, want.code, want.out, got.out, got.err)
	}
}
