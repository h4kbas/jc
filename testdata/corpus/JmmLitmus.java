// JmmLitmus.java validates Java memory model behavior for volatile and final
// fields: message passing visibility, sequential consistency (store buffering),
// volatile long atomicity, and final-field freeze semantics.
import java.util.concurrent.CyclicBarrier;

public class JmmLitmus {
    static class Cell {
        int data;
        volatile int flag;
        volatile int ack;
    }

    static class StaticCell {
        static int data;
        static volatile int flag;
        static volatile int ack;
    }

    static class LongCell {
        volatile long value;
        volatile int started;
        volatile int done;
    }

    static class StoreBuffering {
        volatile int x;
        volatile int y;
        volatile int r1;
        volatile int r2;
        final CyclicBarrier start = new CyclicBarrier(3);
        final CyclicBarrier done = new CyclicBarrier(3);
    }

    static class FinalBase {
        final int base;
        FinalBase(int v) { base = v; }
    }

    static class FinalBox extends FinalBase {
        final int x;
        final long y;
        final int[] arr;
        final String name;
        int plain;

        FinalBox(int v) {
            super(v);
            x = v;
            y = ((long) v) * 1000000007L;
            arr = new int[2];
            // Mutate the object referenced by a final field after assigning it;
            // the constructor-exit freeze must publish these writes too.
            arr[0] = v * 2;
            arr[1] = v * 2 + 1;
            name = "n" + v;
            plain = v * 3;
        }
    }

    static FinalBox published;
    static volatile int finalDone;

    static Thread start(Runnable r) {
        Thread t = new Thread(r);
        t.start();
        return t;
    }

    static String messagePassing() throws Exception {
        final Cell c = new Cell();
        final int n = 500;
        final int[] errors = new int[1];
        Thread w = start(() -> {
            for (int i = 1; i <= n; i++) {
                while (c.ack != i - 1) Thread.yield();
                c.data = i;
                c.flag = i;
            }
        });
        Thread r = start(() -> {
            for (int i = 1; i <= n; i++) {
                while (c.flag != i) Thread.yield();
                if (c.data != i) errors[0]++;
                c.ack = i;
            }
        });
        w.join();
        r.join();
        return errors[0] == 0 ? "ok" : "err";
    }

    static String staticMessagePassing() throws Exception {
        final int n = 500;
        final int[] errors = new int[1];
        Thread w = start(() -> {
            for (int i = 1; i <= n; i++) {
                while (StaticCell.ack != i - 1) Thread.yield();
                StaticCell.data = i;
                StaticCell.flag = i;
            }
        });
        Thread r = start(() -> {
            for (int i = 1; i <= n; i++) {
                while (StaticCell.flag != i) Thread.yield();
                if (StaticCell.data != i) errors[0]++;
                StaticCell.ack = i;
            }
        });
        w.join();
        r.join();
        return errors[0] == 0 ? "ok" : "err";
    }

    static String storeBuffering() throws Exception {
        final StoreBuffering sb = new StoreBuffering();
        final int rounds = 100;
        Thread t1 = start(() -> {
            for (int i = 0; i < rounds; i++) {
                try {
                    sb.start.await();
                    sb.x = 1;
                    sb.r1 = sb.y;
                    sb.done.await();
                } catch (Exception e) {
                    throw new RuntimeException(e);
                }
            }
        });
        Thread t2 = start(() -> {
            for (int i = 0; i < rounds; i++) {
                try {
                    sb.start.await();
                    sb.y = 1;
                    sb.r2 = sb.x;
                    sb.done.await();
                } catch (Exception e) {
                    throw new RuntimeException(e);
                }
            }
        });
        int bothZero = 0;
        for (int i = 0; i < rounds; i++) {
            sb.x = 0;
            sb.y = 0;
            sb.r1 = 1;
            sb.r2 = 1;
            sb.start.await();
            sb.done.await();
            if (sb.r1 == 0 && sb.r2 == 0) bothZero++;
        }
        t1.join();
        t2.join();
        return bothZero == 0 ? "ok" : "err";
    }

    static String volatileLong() throws Exception {
        final LongCell c = new LongCell();
        final long a = 0x1111111111111111L;
        final long b = 0x2222222222222222L;
        final int n = 200000;
        final int[] errors = new int[1];
        Thread w = start(() -> {
            c.value = a;
            c.started = 1;
            for (int i = 0; i < n; i++) c.value = (i & 1) == 0 ? a : b;
            c.done = 1;
        });
        Thread r = start(() -> {
            while (c.started == 0) Thread.yield();
            while (c.done == 0) {
                long v = c.value;
                if (v != a && v != b) errors[0]++;
            }
        });
        w.join();
        r.join();
        long last = c.value;
        if (last != a && last != b) errors[0]++;
        return errors[0] == 0 ? "ok" : "err";
    }

    static void checkFinal(FinalBox b, int[] errors) {
        int v = b.x;
        if (v <= 0 || b.base != v || b.y != ((long) v) * 1000000007L ||
            b.arr == null || b.arr.length != 2 || b.arr[0] != v * 2 || b.arr[1] != v * 2 + 1 ||
            b.name == null || b.name.length() == 0 || b.name.charAt(0) != 'n') {
            errors[0]++;
        }
    }

    static String finalFields() throws Exception {
        published = null;
        finalDone = 0;
        final int n = 5000;
        final int[] errors = new int[1];
        Thread w = start(() -> {
            for (int i = 1; i <= n; i++) {
                FinalBox b = new FinalBox(i);
                published = b;
                if ((i & 63) == 0) Thread.yield();
            }
            finalDone = 1;
        });
        Thread r = start(() -> {
            while (true) {
                // The volatile read prevents hoisting the plain reference read
                // out of the loop while keeping publication unsynchronized.
                if (finalDone != 0) break;
                FinalBox b = published;
                if (b != null) checkFinal(b, errors);
            }
        });
        w.join();
        r.join();
        FinalBox last = published;
        if (last == null) errors[0]++;
        else checkFinal(last, errors);
        return errors[0] == 0 ? "ok" : "err";
    }

    public static void main(String[] args) throws Exception {
        System.out.println("message=" + messagePassing());
        System.out.println("staticMessage=" + staticMessagePassing());
        System.out.println("storeBuffering=" + storeBuffering());
        System.out.println("volatileLong=" + volatileLong());
        System.out.println("finalFields=" + finalFields());
    }
}
