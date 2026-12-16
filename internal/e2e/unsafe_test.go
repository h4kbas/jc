package e2e

import (
	"fmt"
	"os"
	"path/filepath"
	"testing"
)

// TestInternalUnsafe exercises jdk.internal.misc.Unsafe directly, including
// memory access, CAS/bitwise atomics, arrays, park/unpark, reflection access
// and defineClass for a class compiled into the native image from the classpath.
func TestInternalUnsafe(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	helper := filepath.Join(tmp, "Helper.java")
	if err := os.WriteFile(helper, []byte(`public class Helper {
    int x = 3;
    public Helper() {}
    public int twice() { return x * 2; }
    public String greet() { return "hi" + x; }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	helperClass := filepath.Join(classes, "Helper.class")
	mainSrc := fmt.Sprintf(`import jdk.internal.misc.Unsafe;
import java.lang.reflect.Constructor;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.nio.file.Files;
import java.nio.file.Paths;

public class Main {
  static class Box { int v; static int s = 11; }
  static Unsafe u;
  static volatile boolean go;
  static class Worker extends Thread {
    public void run() {
      while (!go) u.park(false, 0);
      System.out.println("unparked");
      u.park(false, 1000000L);
      System.out.println("timed");
    }
  }
  public static void main(String[] a) throws Exception {
    u = Unsafe.getUnsafe();
    System.out.println("const=" + Unsafe.ARRAY_BYTE_BASE_OFFSET + ","
        + Unsafe.ARRAY_BOOLEAN_INDEX_SCALE + "," + Unsafe.ADDRESS_SIZE);
    System.out.println("sizes=" + u.addressSize() + "," + (u.pageSize() > 0));

    Box b = new Box();
    long off = u.objectFieldOffset(Box.class, "v");
    u.putInt(b, off, 5);
    System.out.println("v=" + b.v + "," + u.getInt(b, off));
    System.out.println("cas=" + u.compareAndSetInt(b, off, 5, 6) + ","
        + u.getAndAddInt(b, off, 2) + "," + b.v);
    System.out.println("exch=" + u.compareAndExchangeInt(b, off, 8, 20) + ","
        + u.getAndBitwiseXorInt(b, off, 1));
    System.out.println("set=" + u.getAndSetInt(b, off, 3) + "," + b.v);
    System.out.println("vol=" + u.getIntAcquire(b, off) + "," + u.getIntOpaque(b, off));
    u.putIntRelease(b, off, 12);
    System.out.println("rel=" + u.getIntVolatile(b, off));

    boolean[] bs = new boolean[3];
    long bb = u.arrayBaseOffset(boolean[].class);
    long bsc = u.arrayIndexScale(boolean[].class);
    u.putBoolean(bs, bb + 2 * bsc, true);
    System.out.println("bool=" + bs[2] + "," + u.getBoolean(bs, bb + 2 * bsc));

    byte[] by = new byte[4];
    long yb = u.arrayBaseOffset(byte[].class);
    long ys = u.arrayIndexScale(byte[].class);
    u.putByte(by, yb, (byte) 0x80);
    System.out.println("byte=" + u.compareAndSetByte(by, yb, (byte) 0x80, (byte) 0x7f)
        + "," + u.getAndBitwiseOrByte(by, yb, (byte) 0x0f) + "," + by[0]);

    int[] ia = (int[]) u.allocateUninitializedArray(int.class, 2);
    u.putInt(ia, u.arrayBaseOffset(int[].class), 9);
    System.out.println("allocArr=" + ia.length + "," + ia[0]);

    long mem = u.allocateMemory(16);
    u.setMemory(mem, 16, (byte) 0);
    u.putInt(mem, 0x12345678);
    long mem2 = u.allocateMemory(16);
    u.copyMemory(mem, mem2, 16);
    u.copySwapMemory(mem2, mem2 + 8, 4, 4);
    System.out.println("mem=" + Integer.toHexString(u.getInt(mem2)) + ","
        + Long.toHexString(u.getLong(mem + 0)));
    u.freeMemory(mem);
    u.freeMemory(mem2);

    Field sf = Box.class.getDeclaredField("s");
    long so = u.staticFieldOffset(sf);
    Object sb = u.staticFieldBase(sf);
    u.ensureClassInitialized(Box.class);
    System.out.println("static=" + u.getInt(sb, so));
    u.putInt(sb, so, 21);
    System.out.println("staticSet=" + Box.s);

    Worker w = new Worker();
    w.start();
    Thread.sleep(20);
    go = true;
    u.unpark(w);
    w.join(1000);
    System.out.println("workerAlive=" + w.isAlive());

    u.loadFence();
    u.storeFence();
    u.fullFence();
    System.out.println("fenced=" + u.isBigEndian() + "," + u.unalignedAccess());

    byte[] bytes = Files.readAllBytes(Paths.get(%q));
    Class<?> c = u.defineClass(null, bytes, 0, bytes.length, null, null);
    System.out.println("defined=" + c.getName() + "," + c.getSimpleName());
    Constructor<?> ctor = c.getDeclaredConstructor();
    ctor.setAccessible(true);
    Object o = ctor.newInstance();
    Field xf = c.getDeclaredField("x");
    xf.setAccessible(true);
    xf.setInt(o, 10);
    Method m = c.getDeclaredMethod("twice");
    m.setAccessible(true);
    Method g = c.getDeclaredMethod("greet");
    g.setAccessible(true);
    System.out.println("reflect=" + xf.getInt(o) + "," + m.invoke(o) + "," + g.invoke(o));
  }
}`, helperClass)
	srcPath := filepath.Join(tmp, "Main.java")
	if err := os.WriteFile(srcPath, []byte(mainSrc), 0o644); err != nil {
		t.Fatal(err)
	}
	exportFlag := "java.base/jdk.internal.misc=ALL-UNNAMED"
	javac(t, "--add-exports", exportFlag, "-d", classes, helper, srcPath)

	want := run(t, "", "java", "--add-exports", exportFlag, "-cp", classes, "Main")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "unsafe")
	built := run(t, "", jc, "build", "-cp", classes, "-main", "Main", "-o", bin, classes)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s", built.err)
	}
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("binary failed: exit %d: %s", got.code, got.err)
	}
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s--- jc ---\n%s--- stderr ---\n%s",
			want.out, got.out, got.err)
	}
}
