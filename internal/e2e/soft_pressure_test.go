package e2e

import (
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"testing"
)

// TestSoftReferencePressureStrongReachable checks that a heap-pressure sweep
// clears only softly reachable referents and leaves strongly reachable ones
// intact.
func TestSoftReferencePressureStrongReachable(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "SoftPressure.java")
	if err := os.WriteFile(src, []byte(`import java.lang.ref.*;

public class SoftPressure {
    static volatile Object sink;
    static SoftReference<byte[]> makeSoftOnly() {
        byte[] o = new byte[512 * 1024];
        return new SoftReference<>(o);
    }

    static class Maker extends Thread {
        SoftReference<byte[]> ref;
        public void run() { ref = makeSoftOnly(); }
    }

    public static void main(String[] args) throws Exception {
        Maker m = new Maker();
        m.start();
        m.join();
        SoftReference<byte[]> only = m.ref;
        m = null;

        byte[] strong = new byte[1024 * 1024];
        SoftReference<byte[]> sr = new SoftReference<>(strong);
        // Keep live data just above half of the 64 MiB cap so the next
        // allocation always triggers a soft-reference pressure sweep,
        // without filling the heap close enough to the cap that large-object
        // fragmentation can turn transient churn into an OOM. Use 1 MiB
        // chunks and only a few transient allocations: the retained arrays
        // drive the pressure check, and the small churn guarantees a check
        // after they are rooted without accumulating more live data. Keep the
        // retained array reachable through a static root, and do not call
        // only.get() until after the pressure sweep so a conservative stack
        // scan cannot retain the softly reachable referent from an earlier
        // get() return.
        byte[][] retained = new byte[36][];
        for (int i = 0; i < retained.length; i++) {
            byte[] tmp = new byte[1024 * 1024];
            tmp[0] = (byte) i;
            retained[i] = tmp;
        }
        sink = retained;
        for (int j = 0; j < 4; j++) {
            byte[] tmp = new byte[1024 * 1024];
            tmp[0] = (byte) j;
        }
        System.out.println("onlyCleared=" + (only.get() == null) +
                           " strongAlive=" + (sr.get() == strong) +
                           " kept=" + ((byte[][]) sink).length);
        sink = null;
    }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "17", "-d", classes, src)
	bin := filepath.Join(tmp, "soft-pressure")
	built := run(t, "", jc, "build", "-release", "17", "-cp", classes, "-o", bin, src)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	cmd := exec.Command(bin)
	cmd.Env = append(os.Environ(), "JC_MAX_HEAP=67108864")
	var out, errb strings.Builder
	cmd.Stdout = &out
	cmd.Stderr = &errb
	if err := cmd.Run(); err != nil {
		t.Fatalf("jc run failed: %v\nstderr: %s\nstdout: %s", err, errb.String(), out.String())
	}
	const want = "onlyCleared=true strongAlive=true kept=36\n"
	if out.String() != want {
		t.Fatalf("stdout mismatch\n--- got ---\n%s--- want ---\n%s--- stderr ---\n%s",
			out.String(), want, errb.String())
	}
}
