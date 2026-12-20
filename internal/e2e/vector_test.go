package e2e

import (
	"os"
	"path/filepath"
	"testing"
)

// TestVectorDifferential compares the jdk.incubator.vector species, vector
// operations, masks and reductions against HotSpot.
func TestVectorDifferential(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	src := filepath.Join(tmp, "VectorDifferential.java")
	if err := os.WriteFile(src, []byte(vectorDifferentialProgram), 0o644); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "21", "--add-modules", "jdk.incubator.vector", "-d", classes, src)
	want := run(t, tmp, "java", "--add-modules", "jdk.incubator.vector", "-cp", classes, "VectorDifferential")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "vector")
	built := run(t, tmp, jc, "build", "-release", "21", "--add-modules", "jdk.incubator.vector",
		"-cp", classes, "-o", bin, filepath.Join(classes, "VectorDifferential.class"))
	if built.code != 0 {
		t.Fatalf("jc build failed: %s", built.err)
	}
	got := run(t, tmp, bin)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("native mismatch\n--- java (exit %d) ---\n%s--- jc (exit %d) ---\n%s--- stderr ---\n%s",
			want.code, want.out, got.code, got.out, got.err)
	}
}

const vectorDifferentialProgram = `import jdk.incubator.vector.*;
import java.util.Arrays;

public class VectorDifferential {
    public static void main(String[] args) {
        IntVector a = IntVector.fromArray(IntVector.SPECIES_128, new int[]{1, 2, 3, 4}, 0);
        IntVector b = IntVector.fromArray(IntVector.SPECIES_128, new int[]{10, 20, 30, 40}, 0);
        System.out.println(a.add(b));
        System.out.println(a.mul(3).sub(1));
        VectorMask<Integer> mask = a.compare(VectorOperators.GT, 2);
        System.out.println(mask + ":" + mask.toLong() + ":" + mask.anyTrue() + ":" + mask.allTrue()
                + ":" + mask.trueCount() + ":" + mask.firstTrue() + ":" + mask.lastTrue());
        System.out.println(Arrays.toString(mask.toArray()));
        System.out.println(mask.laneIsSet(1) + ":" + mask.laneIsSet(3));
        System.out.println(mask.andNot(IntVector.SPECIES_128.indexInRange(0, 3)));
        System.out.println(IntVector.SPECIES_128.maskAll(true).toLong() + ":"
                + IntVector.SPECIES_128.maskAll(false).toLong());
        System.out.println(VectorMask.fromLong(IntVector.SPECIES_128, 5));
        IntVector m = a.blend(b, mask);
        System.out.println(m);
        System.out.println(a.reduceLanes(VectorOperators.ADD) + ":" + a.reduceLanes(VectorOperators.MUL)
                + ":" + a.reduceLanes(VectorOperators.MIN) + ":" + a.reduceLanes(VectorOperators.MAX));
        System.out.println(b.reduceLanes(VectorOperators.AND) + ":" + b.reduceLanes(VectorOperators.OR)
                + ":" + b.reduceLanes(VectorOperators.XOR));
        System.out.println(b.reduceLanes(VectorOperators.ADD, mask));
        System.out.println(a.lanewise(VectorOperators.NEG) + ":" + a.lanewise(VectorOperators.ABS));
        System.out.println(a.compare(VectorOperators.LE, 2) + ":" + a.test(VectorOperators.IS_NEGATIVE));
        System.out.println(a.lane(2) + ":" + a.withLane(1, 9));
        System.out.println(a.addIndex(2));
        System.out.println(a.species().length() + ":" + a.species().elementSize() + ":"
                + a.species().vectorBitSize() + ":" + a.species().vectorShape());
        System.out.println(VectorSpecies.of(int.class, VectorShape.S_128_BIT).equals(IntVector.SPECIES_128));
        System.out.println(IntVector.SPECIES_128.withShape(VectorShape.S_256_BIT).length() + ":"
                + IntVector.SPECIES_128.withLanes(long.class).length());
        System.out.println(IntVector.SPECIES_128.loopBound(10) + ":"
                + IntVector.SPECIES_128.indexInRange(1, 3));
        int[] out = new int[4];
        a.intoArray(out, 0);
        System.out.println(Arrays.toString(out));
        int[] maskedOut = new int[4];
        b.intoArray(maskedOut, 0, mask);
        System.out.println(Arrays.toString(maskedOut));
        LongVector lv = LongVector.fromArray(LongVector.SPECIES_128, new long[]{1L, 2L, 3L, 4L}, 0);
        System.out.println(lv.mul(10000000000L).add(3L) + ":" + lv.reduceLanes(VectorOperators.ADD));
        FloatVector fv = FloatVector.fromArray(FloatVector.SPECIES_128,
                new float[]{1.5f, 2.5f, 3.5f, 4.5f}, 0);
        System.out.println(fv.add(1.0f) + ":" + fv.mul(2.0f) + ":" + fv.sqrt());
        System.out.println(fv.reduceLanes(VectorOperators.ADD) + ":"
                + fv.reduceLanes(VectorOperators.MAX) + ":" + fv.lt(3.0f));
        System.out.println(fv.fma(2.0f, 0.5f));
        DoubleVector dv = DoubleVector.fromArray(DoubleVector.SPECIES_128,
                new double[]{1.5, 2.5, 3.5, 4.5}, 0);
        System.out.println(dv.add(2.0) + ":" + dv.reduceLanes(VectorOperators.ADD));
        ByteVector bv = ByteVector.fromArray(ByteVector.SPECIES_64, new byte[]{1, 2, 3, 4, 5, 6, 7, 8}, 0);
        System.out.println(bv.add((byte) 2) + ":" + bv.reduceLanes(VectorOperators.ADD));
        ShortVector sv = ShortVector.fromArray(ShortVector.SPECIES_64, new short[]{1, 2, 3, 4}, 0);
        System.out.println(sv.sub((short) 1) + ":" + sv.reduceLanes(VectorOperators.MUL));
        System.out.println(VectorMask.fromValues(FloatVector.SPECIES_128, true, false, true, false));
        System.out.println(IntVector.SPECIES_128.maskAll(true).toVector());
    }
}
`
