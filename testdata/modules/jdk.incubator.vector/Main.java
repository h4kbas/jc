import jdk.incubator.vector.*;

public class Main {
    public static void main(String[] args) {
        IntVector v = IntVector.fromArray(IntVector.SPECIES_128, new int[]{1, 2, 3, 4}, 0);
        IntVector w = v.mul(2).add(1);
        VectorMask<Integer> m = w.compare(VectorOperators.GT, 4);
        IntVector masked = w.blend(0, m);
        int[] out = masked.toArray();
        System.out.println(IntVector.SPECIES_PREFERRED.length() > 0);
        System.out.println(w.reduceLanes(VectorOperators.ADD) + ":" + m.trueCount()
                + ":" + m.toLong() + ":" + out[0] + "," + out[1] + "," + out[2] + "," + out[3]);
    }
}
