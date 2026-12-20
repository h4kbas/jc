public class Numeric {
    static long[] la = new long[3];
    static int[][] grid = new int[3][4];
    static int idx = 1;

    public static void main(String[] a) {
        double d = 2.5;
        double e = 1.5;
        System.out.println((d > e) + " " + (d < e) + " " + (d == e) + " " + (d != e));
        System.out.println(Double.isNaN(d) + " " + (0.0 / 0.0 > 1) + " " + (0.0 / 0.0 == 0.0 / 0.0));
        float f = 3.25f;
        System.out.println(f * 2 + " " + (f > 3.0f) + " " + (float) d);
        la[0] = 10L;
        la[1] = 20L;
        la[idx] += 5L;
        la[idx] *= 3L;
        System.out.println(la[0] + " " + la[1] + " " + la[2]);
        grid[1][2] = 7;
        grid[2][3] += 4;
        int sum = 0;
        for (int[] row : grid) for (int v : row) sum += v;
        System.out.println("sum=" + sum + " " + grid.length + " " + grid[2].length);
        long big = 1234567890123L;
        System.out.println(big + " " + (big % 1000) + " " + (big / 7));
        char c = 'A';
        c += 2;
        System.out.println(c + " " + ((int) c) + " " + (c == 'C'));
        int x = 5;
        x += x++ + ++x;
        System.out.println("x=" + x);
        boolean[] flags = new boolean[2];
        flags[0] = true;
        System.out.println(flags[0] + " " + flags[1]);
    }
}
