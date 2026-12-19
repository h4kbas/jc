package e2e

import (
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"testing"
)

// TestHeapSizingLimitsAndOOM checks heap configuration via JC_MAX_HEAP /
// JC_INITIAL_HEAP (including suffix parsing and >4GiB limits), Runtime and
// MemoryMXBean accounting, the reference-representation strategy property, and
// catchable OutOfMemoryError recovery.
func TestHeapSizingLimitsAndOOM(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "HeapLimits.java")
	if err := os.WriteFile(src, []byte(`import java.lang.management.*;

public class HeapLimits {
    static volatile byte[] keep;
    static Object staticRef;
    static String staticStr = "init";
    public static void main(String[] args) throws Exception {
        Runtime r = Runtime.getRuntime();
        MemoryUsage h = ManagementFactory.getMemoryMXBean().getHeapMemoryUsage();
        System.out.println("max=" + r.maxMemory());
        System.out.println("mx=" + (h.getMax() == r.maxMemory()));
        System.out.println("init=" + h.getInit());
        System.out.println("order=" + (r.freeMemory() <= r.totalMemory() && r.totalMemory() <= r.maxMemory())
            + ":" + (h.getUsed() >= 0 && h.getCommitted() >= h.getUsed()));
        System.out.println("flags=" + (r.availableProcessors() > 0)
            + ":" + (System.getProperty("sun.arch.data.model").equals("64") || System.getProperty("sun.arch.data.model").equals("32"))
            + ":" + System.getProperty("java.vm.name"));
        System.out.println("ref=" + System.getProperty("jc.reference.strategy")
            + ":" + System.getProperty("jc.reference.compressed"));
        String vmOops = ManagementFactory.getPlatformMXBean(
            com.sun.management.HotSpotDiagnosticMXBean.class).getVMOption("UseCompressedOops").getValue();
        System.out.println("vmOops=" + vmOops);
        System.out.println("heapProp=" + System.getProperty("jc.heap.max")
            + ":" + System.getProperty("jc.heap.initial"));
        int h0 = Integer.parseInt(System.getProperty("jc.reference.handles"));
        staticRef = new byte[64];
        int h1 = Integer.parseInt(System.getProperty("jc.reference.handles"));
        staticRef = null;
        int h2 = Integer.parseInt(System.getProperty("jc.reference.handles"));
        System.out.println("handles=" + (h1 > h0) + ":" + (h2 < h1) + ":" + (h0 >= 0));
        staticRef = new byte[64];
        staticStr = "changed";
        r.gc();
        System.out.println("staticRef=" + (staticRef instanceof byte[]) + ":" + staticStr.equals("changed"));
        int hBefore = Integer.parseInt(System.getProperty("jc.reference.handles"));
        for (int i = 0; i < 100000; i++) staticRef = new byte[1024];
        int hAfter = Integer.parseInt(System.getProperty("jc.reference.handles"));
        staticRef = null;
        r.gc();
        System.out.println("handlesBounded=" + (hAfter <= hBefore + 8));
        System.out.println("gc=true");
        if (args.length > 0 && args[0].equals("oom")) {
            try {
                keep = new byte[40 * 1024 * 1024];
                keep = new byte[40 * 1024 * 1024];
                System.out.println("oom=no");
            } catch (OutOfMemoryError e) {
                System.out.println("oom=caught:" + e.getMessage());
            }
            keep = null;
            r.gc();
            keep = new byte[1024 * 1024];
            System.out.println("recovered=" + (keep.length == 1024 * 1024));
        }
    }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	bin := filepath.Join(tmp, "heaplimits")
	if out := run(t, "", jc, "build", "-release", "8", "-cp", classes, "-o", bin, src); out.code != 0 {
		t.Fatalf("jc build failed: %s", out.err)
	}

	runEnv := func(env []string, args ...string) (string, string) {
		cmd := exec.Command(bin, args...)
		cmd.Env = append(os.Environ(), env...)
		var out, errb strings.Builder
		cmd.Stdout = &out
		cmd.Stderr = &errb
		if err := cmd.Run(); err != nil {
			t.Fatalf("run %v failed: %v\nstdout:\n%sstderr:\n%s", args, err, out.String(), errb.String())
		}
		return out.String(), errb.String()
	}

	const max64 = "67108864"
	out, errb := runEnv([]string{"JC_MAX_HEAP=64m", "JC_INITIAL_HEAP=8m"}, "oom")
	for _, want := range []string{
		"max=" + max64 + "\n",
		"mx=true\n",
		"init=8388608\n",
		"order=true:true\n",
		"flags=true:true:jc\n",
		"ref=compressed:true\n",
		"vmOops=true\n",
		"heapProp=" + max64 + ":8388608\n",
		"handles=true:true:true\n",
		"staticRef=true:true\n",
		"handlesBounded=true\n",
		"gc=true\n",
		"oom=caught:Java heap space\n",
		"recovered=true\n",
	} {
		if !strings.Contains(out, want) {
			t.Fatalf("64m auto output missing %q:\n%s\nstderr:\n%s", want, out, errb)
		}
	}
	if errb != "" {
		t.Fatalf("unexpected stderr from heap probe: %s", errb)
	}

	out, errb = runEnv([]string{"JC_MAX_HEAP=64m", "JC_INITIAL_HEAP=8m", "JC_REF_STRATEGY=uncompressed"}, "oom")
	for _, want := range []string{
		"max=" + max64 + "\n",
		"ref=uncompressed:false\n",
		"vmOops=false\n",
		"handles=false:false:true\n",
		"staticRef=true:true\n",
		"handlesBounded=true\n",
		"oom=caught:Java heap space\n",
		"recovered=true\n",
	} {
		if !strings.Contains(out, want) {
			t.Fatalf("64m uncompressed output missing %q:\n%s\nstderr:\n%s", want, out, errb)
		}
	}
	if errb != "" {
		t.Fatalf("unexpected stderr from uncompressed heap probe: %s", errb)
	}

	const max5g = "5368709120"
	for _, strategy := range []string{"compressed", "auto"} {
		out, errb = runEnv([]string{"JC_MAX_HEAP=5g", "JC_REF_STRATEGY=" + strategy})
		for _, want := range []string{
			"max=" + max5g + "\n",
			"mx=true\n",
			"ref=compressed:true\n",
			"vmOops=true\n",
			"heapProp=" + max5g + ":4194304\n",
		} {
			if !strings.Contains(out, want) {
				t.Fatalf("5g %s output missing %q:\n%s\nstderr:\n%s", strategy, want, out, errb)
			}
		}
		if errb != "" {
			t.Fatalf("unexpected stderr from 5g %s probe: %s", strategy, errb)
		}
	}
}

// TestStaticReferenceUnsafeVarHandleCompressed verifies that static reference
// fields accessed through Unsafe and VarHandle convert compressed handles under
// auto/compressed strategies and remain compatible with uncompressed storage.
func TestStaticReferenceUnsafeVarHandleCompressed(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	src := filepath.Join(tmp, "StaticRefAccess.java")
	if err := os.WriteFile(src, []byte(`import jdk.internal.misc.Unsafe;
import java.lang.reflect.Field;
import java.lang.invoke.MethodHandles;
import java.lang.invoke.VarHandle;

public class StaticRefAccess {
    static Object obj;
    static String label = "init";
    public static void main(String[] args) throws Exception {
        Unsafe u = Unsafe.getUnsafe();
        Field f = StaticRefAccess.class.getDeclaredField("obj");
        long off = u.staticFieldOffset(f);
        Object base = u.staticFieldBase(f);
        System.out.println("u0=" + (u.getObject(base, off) == null));
        Object a = "alpha";
        u.putObject(base, off, a);
        System.out.println("u1=" + (u.getObject(base, off) == a) + ":" + (obj == a));
        Object b = new byte[32];
        System.out.println("u2=" + u.compareAndSetObject(base, off, a, b) + ":" + (obj == b));
        Object prev = u.getAndSetObject(base, off, a);
        System.out.println("u3=" + (prev == b) + ":" + (obj == a));
        u.putObjectVolatile(base, off, b);
        System.out.println("u4=" + (u.getObjectVolatile(base, off) == b) + ":"
            + (u.getObjectAcquire(base, off) == b) + ":" + (u.getObjectOpaque(base, off) == b));
        u.putObjectRelease(base, off, a);
        System.out.println("u5=" + (obj == a) + ":" + (u.getObject(base, off) == a));
        obj = b;
        System.out.println("u6=" + (u.getObject(base, off) == b));
        Field lf = StaticRefAccess.class.getDeclaredField("label");
        long loff = u.staticFieldOffset(lf);
        Object lbase = u.staticFieldBase(lf);
        System.out.println("u7=" + "init".equals(u.getObject(lbase, loff)));
        u.putObject(lbase, loff, "unsafe");
        System.out.println("u8=" + "unsafe".equals(label) + ":" + "unsafe".equals(u.getObject(lbase, loff)));

        VarHandle vh = MethodHandles.lookup().findStaticVarHandle(StaticRefAccess.class, "obj", Object.class);
        vh.set(a);
        System.out.println("v1=" + (obj == a) + ":" + (vh.get() == a));
        vh.setVolatile(b);
        System.out.println("v2=" + (obj == b) + ":" + (vh.getVolatile() == b) + ":"
            + (vh.getAcquire() == b) + ":" + (vh.getOpaque() == b));
        vh.setRelease(a);
        System.out.println("v3=" + (obj == a) + ":" + (vh.getVolatile() == a));
        System.out.println("v4=" + vh.compareAndSet(a, b) + ":" + (obj == b));
        Object old = vh.getAndSet(a);
        System.out.println("v5=" + (old == b) + ":" + (obj == a));
        Object old2 = vh.compareAndExchange(a, b);
        System.out.println("v6=" + (old2 == a) + ":" + (vh.get() == b));
        vh.set(null);
        System.out.println("v7=" + (obj == null) + ":" + (vh.get() == null));
    }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	exportFlag := "java.base/jdk.internal.misc=ALL-UNNAMED"
	javac(t, "--add-exports", exportFlag, "-d", classes, src)
	bin := filepath.Join(tmp, "staticrefs")
	if out := run(t, "", jc, "build", "-cp", classes, "-main", "StaticRefAccess", "-o", bin, classes); out.code != 0 {
		t.Fatalf("jc build failed: %s", out.err)
	}
	want := []string{
		"u0=true",
		"u1=true:true",
		"u2=true:true",
		"u3=true:true",
		"u4=true:true:true",
		"u5=true:true",
		"u6=true",
		"u7=true",
		"u8=true:true",
		"v1=true:true",
		"v2=true:true:true:true",
		"v3=true:true",
		"v4=true:true",
		"v5=true:true",
		"v6=true:true",
		"v7=true:true",
	}
	for _, strategy := range []string{"", "auto", "compressed", "uncompressed"} {
		env := []string{"JC_MAX_HEAP=64m"}
		if strategy != "" {
			env = append(env, "JC_REF_STRATEGY="+strategy)
		}
		cmd := exec.Command(bin)
		cmd.Env = append(os.Environ(), env...)
		var out, errb strings.Builder
		cmd.Stdout = &out
		cmd.Stderr = &errb
		if err := cmd.Run(); err != nil {
			t.Fatalf("strategy %q failed: %v\nstdout:\n%sstderr:\n%s", strategy, err, out.String(), errb.String())
		}
		for _, line := range want {
			if !strings.Contains(out.String(), line+"\n") {
				t.Fatalf("strategy %q output missing %q:\n%s\nstderr:\n%s", strategy, line, out.String(), errb.String())
			}
		}
		if errb.Len() != 0 {
			t.Fatalf("strategy %q unexpected stderr: %s", strategy, errb.String())
		}
	}
}
