// Performance corpus for jc W10. Each workload is deterministic, computes a
// checksum that must match HotSpot exactly, warms up once, then reports the
// median of three timed runs. Sizes keep each timed run around 50-150 ms so
// JIT warmup and process startup do not dominate the comparison.
public class Corpus {
    static int arith(int n) {
        int s = 0;
        for (int i = 0; i < n; i++) s += ((i * 31) ^ (i >> 2)) & 1023;
        return s;
    }

    static int arraySum(int rounds) {
        int[] a = new int[2048];
        for (int i = 0; i < a.length; i++) a[i] = (i * 37 + 11) & 2047;
        int s = 0;
        for (int r = 0; r < rounds; r++)
            for (int i = 0; i < a.length; i++) s += a[i];
        return s;
    }

    static int sieve(int n) {
        boolean[] composite = new boolean[n + 1];
        int count = 0;
        for (int i = 2; i <= n; i++) {
            if (!composite[i]) {
                count++;
                if ((long) i * i <= n)
                    for (int j = i * i; j <= n; j += i) composite[j] = true;
            }
        }
        return count;
    }

    static double mandel(int n) {
        double sum = 0;
        for (int y = 0; y < n; y++) {
            for (int x = 0; x < n; x++) {
                double cr = x * 2.0 / n - 1.5;
                double ci = y * 2.0 / n - 1.0;
                double zr = 0, zi = 0;
                int it = 0;
                while (it < 50 && zr * zr + zi * zi <= 4.0) {
                    double t = zr * zr - zi * zi + cr;
                    zi = 2 * zr * zi + ci;
                    zr = t;
                    it++;
                }
                sum += it;
            }
        }
        return sum;
    }

    static double nbody(int steps) {
        int n = 64;
        double[] x = new double[n], y = new double[n];
        double[] vx = new double[n], vy = new double[n], mass = new double[n];
        for (int i = 0; i < n; i++) {
            x[i] = i * 0.1;
            y[i] = (i % 7) * 0.2;
            vx[i] = 0.01 * i;
            vy[i] = -0.005 * i;
            mass[i] = 1.0 + (i % 5);
        }
        double dt = 0.01;
        for (int s = 0; s < steps; s++) {
            for (int i = 0; i < n; i++) {
                double ax = 0, ay = 0;
                for (int j = 0; j < n; j++) {
                    if (i == j) continue;
                    double dx = x[j] - x[i], dy = y[j] - y[i];
                    double d2 = dx * dx + dy * dy + 0.01;
                    double inv = dt * mass[j] / (d2 * Math.sqrt(d2));
                    ax += dx * inv;
                    ay += dy * inv;
                }
                vx[i] += ax;
                vy[i] += ay;
            }
            for (int i = 0; i < n; i++) {
                x[i] += vx[i] * dt;
                y[i] += vy[i] * dt;
            }
        }
        double e = 0;
        for (int i = 0; i < n; i++) e += x[i] + y[i] * 2;
        return e;
    }

    static long selectionSort(int rounds) {
        int n = 256;
        int[] a = new int[n];
        long sum = 0;
        for (int r = 0; r < rounds; r++) {
            int x = 12345 + r;
            for (int i = 0; i < n; i++) {
                x = (x * 1103515245 + 12345) & 0x7fffffff;
                a[i] = x;
            }
            for (int i = 0; i < n; i++) {
                int min = i;
                for (int j = i + 1; j < n; j++) if (a[j] < a[min]) min = j;
                int t = a[i];
                a[i] = a[min];
                a[min] = t;
            }
            sum += a[0] + a[n - 1] + a[n / 2];
        }
        return sum;
    }

    static void quickSort(int[] a, int lo, int hi) {
        int i = lo, j = hi, p = a[(lo + hi) >>> 1];
        while (i <= j) {
            while (a[i] < p) i++;
            while (a[j] > p) j--;
            if (i <= j) {
                int t = a[i];
                a[i] = a[j];
                a[j] = t;
                i++;
                j--;
            }
        }
        if (lo < j) quickSort(a, lo, j);
        if (i < hi) quickSort(a, i, hi);
    }

    static long quickSortRounds(int rounds) {
        int n = 512;
        int[] a = new int[n];
        long sum = 0;
        for (int r = 0; r < rounds; r++) {
            int x = 12345 + r;
            for (int i = 0; i < n; i++) {
                x = (x * 1103515245 + 12345) & 0x7fffffff;
                a[i] = x;
            }
            quickSort(a, 0, n - 1);
            sum += a[0] + a[n - 1] + a[n / 2];
        }
        return sum;
    }

    static long matrix(int rounds) {
        int n = 96;
        double[] a = new double[n * n], b = new double[n * n], c = new double[n * n];
        for (int i = 0; i < n * n; i++) {
            a[i] = ((i % 17) - 8) * 0.125;
            b[i] = ((i % 13) - 6) * 0.25;
        }
        for (int r = 0; r < rounds; r++) {
            for (int i = 0; i < n; i++) {
                for (int j = 0; j < n; j++) {
                    double s = 0;
                    for (int k = 0; k < n; k++) s += a[i * n + k] * b[k * n + j];
                    c[i * n + j] = s;
                }
            }
        }
        double sum = 0;
        for (int i = 0; i < n * n; i++) sum += c[i];
        return (long) sum;
    }

    static int binarySearch(int rounds) {
        int n = 1024;
        int[] a = new int[n];
        for (int i = 0; i < n; i++) a[i] = i * 3;
        int s = 0;
        for (int i = 0; i < rounds; i++) {
            int key = (i * 37) % (n * 3);
            int lo = 0, hi = n - 1, pos = -1;
            while (lo <= hi) {
                int m = (lo + hi) >>> 1;
                if (a[m] == key) {
                    pos = m;
                    break;
                }
                if (a[m] < key) lo = m + 1;
                else hi = m - 1;
            }
            s += pos;
        }
        return s;
    }

    static long xorCipher(int rounds) {
        byte[] buf = new byte[4096];
        for (int i = 0; i < buf.length; i++) buf[i] = (byte) (i * 13 + 7);
        long s = 0;
        for (int r = 0; r < rounds; r++) {
            for (int i = 0; i < buf.length; i++) {
                buf[i] = (byte) (buf[i] ^ 0x5a);
                s += buf[i] & 255;
            }
        }
        return s;
    }

    static long run(String name) {
        switch (name) {
            case "arith":
                return arith(200000000);
            case "arrays":
                return arraySum(100000);
            case "sieve":
                return sieve(20000000);
            case "mandelbrot":
                return (long) mandel(1200);
            case "nbody":
                return (long) nbody(3000);
            case "selection":
                return selectionSort(3000);
            case "quicksort":
                return quickSortRounds(4000);
            case "matrix":
                return matrix(120);
            case "bsearch":
                return binarySearch(8000000);
            case "cipher":
                return xorCipher(50000);
            default:
                throw new IllegalArgumentException("unknown benchmark: " + name);
        }
    }

    public static void main(String[] args) {
        if (args.length != 1) throw new IllegalArgumentException("usage: Corpus <name>");
        String name = args[0];
        run(name); // warm up HotSpot's JIT before timing
        long[] times = new long[3];
        long checksum = 0;
        for (int i = 0; i < times.length; i++) {
            long t0 = System.nanoTime();
            checksum = run(name);
            long t1 = System.nanoTime();
            times[i] = (t1 - t0) / 1000;
        }
        if (times[0] > times[1]) { long t = times[0]; times[0] = times[1]; times[1] = t; }
        if (times[1] > times[2]) { long t = times[1]; times[1] = times[2]; times[2] = t; }
        if (times[0] > times[1]) { long t = times[0]; times[0] = times[1]; times[1] = t; }
        System.out.println("checksum=" + checksum + " time_us=" + times[1]);
    }
}
