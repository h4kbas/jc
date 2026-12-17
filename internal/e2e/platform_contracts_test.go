package e2e

import (
	"os"
	"path/filepath"
	"runtime"
	"strings"
	"testing"
)

// TestPlatformJavaAPIContractsDifferential compares the platform API edge
// contracts against HotSpot: region lock overloads, MappedByteBuffer bounds,
// read-only channel map/lock errors, and sun.misc.Signal validation.
func TestPlatformJavaAPIContractsDifferential(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "PlatformContracts.java")
	code := `import java.io.*;
import java.nio.*;
import java.nio.channels.*;
import sun.misc.Signal;
import sun.misc.SignalHandler;

public class PlatformContracts {
    interface Body { void run() throws Exception; }
    static void probe(String name, Body b) {
        try { b.run(); System.out.println(name + "=ok"); }
        catch (Throwable e) { System.out.println(name + "=" + e.getClass().getName()); }
    }
    public static void main(String[] args) throws Exception {
        File f = new File(args[0]);
        f.delete();
        RandomAccessFile rw = new RandomAccessFile(f, "rw");
        rw.write(new byte[]{1,2,3,4,5});
        RandomAccessFile ro = new RandomAccessFile(f, "r");
        FileChannel w = rw.getChannel();
        FileChannel r = ro.getChannel();

        probe("region_lock", () -> {
            FileLock l = w.tryLock(1, 0, true);
            System.out.println("region_lock_range=" + l.position() + ":" + l.size() + ":" + l.isShared());
            l.release();
            FileLock l2 = w.lock(0, 2, false);
            System.out.println("region_lock_excl=" + l2.position() + ":" + l2.size() + ":" + l2.isShared());
            l2.release();
        });
        probe("lock_neg_pos", () -> { w.tryLock(-1, 1, false); });
        probe("lock_neg_size", () -> { w.tryLock(0, -1, false); });
        probe("lock_overflow", () -> { w.tryLock(Long.MAX_VALUE - 2, 5, true); });

        MappedByteBuffer mb = w.map(FileChannel.MapMode.READ_WRITE, 0, 5);
        probe("force_neg", () -> { mb.force(-1, 2); });
        probe("force_hi", () -> { mb.force(0, 6); });
        probe("force_len_neg", () -> { mb.force(4, -1); });
        probe("force_past", () -> { mb.force(4, 2); });
        probe("force_ok", () -> {
            MappedByteBuffer same = mb.force(0, 5);
            System.out.println("force_ret=" + (same == mb));
        });
        probe("force_noarg", () -> {
            MappedByteBuffer same = mb.force();
            System.out.println("force_noarg_ret=" + (same == mb));
        });

        probe("ro_rw_map", () -> { r.map(FileChannel.MapMode.READ_WRITE, 0, 5); });
        probe("ro_priv_map", () -> { r.map(FileChannel.MapMode.PRIVATE, 0, 5); });
        probe("ro_excl_lock", () -> { r.tryLock(); });
        probe("ro_excl_region", () -> { r.tryLock(0, 5, false); });
        probe("ro_beyond", () -> { r.map(FileChannel.MapMode.READ_ONLY, 0, 10); });
        probe("ro_shared", () -> {
            FileLock l = r.tryLock(0, 5, true);
            System.out.println("ro_shared=" + (l != null) + ":" + (l != null && l.isShared()));
            if (l != null) l.release();
        });
        probe("rw_ro_beyond", () -> {
            MappedByteBuffer b = w.map(FileChannel.MapMode.READ_ONLY, 0, 10);
            System.out.println("rw_ro_beyond_cap=" + b.capacity() + ":" + b.get(0) + ":" + b.get(9));
        });
        probe("rw_private", () -> {
            MappedByteBuffer b = w.map(FileChannel.MapMode.PRIVATE, 0, 5);
            b.put(0, (byte)9);
            System.out.println("rw_private=" + b.isReadOnly() + ":" + b.get(0));
        });
        w.close();
        r.close();
        rw.close();
        ro.close();

        // SIGNAL-START
        final Signal sig = new Signal("USR1");
        probe("sig_sigprefix", () -> { new Signal("SIGUSR1"); });
        probe("sig_bogus", () -> { new Signal("BOGUS"); });
        probe("sig_empty", () -> { new Signal(""); });
        probe("sig_null", () -> { new Signal((String) null); });
        probe("sig_fields", () -> {
            System.out.println("sig_fields=" + sig.getName() + ":" + sig.toString() + ":" + (sig.getNumber() > 0));
        });
        probe("sig_null_handler", () -> {
            SignalHandler prev = Signal.handle(sig, null);
            System.out.println("sig_null_prev=" + (prev == SignalHandler.SIG_DFL));
            SignalHandler custom = new SignalHandler() {
                public void handle(Signal s) {}
            };
            SignalHandler p1 = Signal.handle(sig, custom);
            System.out.println("sig_custom_prev=" + (p1 == SignalHandler.SIG_DFL));
            SignalHandler p2 = Signal.handle(sig, null);
            System.out.println("sig_null_after_custom=" + (p2 == custom));
        });
        // SIGNAL-END
    }
}`
	if runtime.GOOS == "windows" {
		start := strings.Index(code, "        // SIGNAL-START")
		end := strings.Index(code, "        // SIGNAL-END")
		if start > 0 && end > start {
			code = code[:start] + code[end:]
		}
		code = strings.Replace(code, "import sun.misc.Signal;\nimport sun.misc.SignalHandler;\n", "", 1)
	}
	if err := os.WriteFile(src, []byte(code), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "21", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "PlatformContracts", filepath.Join(tmp, "java.bin"))
	if want.code != 0 {
		t.Fatalf("hotspot failed: code=%d stderr=%s", want.code, want.err)
	}
	bin := filepath.Join(tmp, "contracts")
	built := run(t, "", jc, "build", "-release", "21", "-o", bin, src)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s", built.err)
	}
	got := run(t, "", bin, filepath.Join(tmp, "jc.bin"))
	if got.code != 0 {
		t.Fatalf("jc binary failed: code=%d stderr=%s\noutput:\n%s", got.code, got.err, got.out)
	}
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s--- jc ---\n%s--- jc stderr ---\n%s", want.out, got.out, got.err)
	}
}
