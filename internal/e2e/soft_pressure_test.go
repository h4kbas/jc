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
        int i = 0;
        for (; i < 300 && only.get() != null; i++) {
            byte[] tmp = new byte[2 * 1024 * 1024];
            tmp[0] = (byte) i;
        }
        for (int j = 0; j < 20; j++) {
            byte[] tmp = new byte[2 * 1024 * 1024];
            tmp[0] = (byte) j;
        }
        System.out.println("onlyCleared=" + (only.get() == null) +
                           " strongAlive=" + (sr.get() == strong));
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
	const want = "onlyCleared=true strongAlive=true\n"
	if out.String() != want {
		t.Fatalf("stdout mismatch\n--- got ---\n%s--- want ---\n%s--- stderr ---\n%s",
			out.String(), want, errb.String())
	}
}
