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
