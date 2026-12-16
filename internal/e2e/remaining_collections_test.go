package e2e

import (
	"os"
	"path/filepath"
	"testing"
)

// TestWeakHashMapGC verifies that WeakHashMap entries disappear after their
// key becomes unreachable, while null and strongly reachable keys survive.
// This runs on the host runtime where Boehm GC is enabled; cross-compiled
// no-GC targets only cover the deterministic WeakHashMap operations in the
// corpus.
func TestWeakHashMapGC(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "WeakMapGC.java")
	if err := os.WriteFile(src, []byte(`import java.util.WeakHashMap;

public class WeakMapGC {
    static WeakHashMap<Object, String> makeMap() {
        WeakHashMap<Object, String> map = new WeakHashMap<Object, String>();
        map.put(new Object(), "gone");
        map.put(null, "null-key");
        map.put("kept", "string-key");
        return map;
    }

    static void churn() {
        long sum = 0;
        for (int i = 0; i < 2000; i++) {
            byte[] b = new byte[64];
            b[0] = (byte)i;
            sum += b[0];
        }
        if (sum == 123456789L) System.out.println("unreachable");
    }

    public static void main(String[] args) {
        WeakHashMap<Object, String> map = makeMap();
        for (int i = 0; i < 40 && map.size() > 2; i++) {
            churn();
            System.gc();
        }
        System.out.println("weak.size=" + map.size());
        System.out.println("weak.null=" + map.get(null));
        System.out.println("weak.kept=" + map.get("kept"));
        map.remove(null);
        System.out.println("weak.removed.size=" + map.size());
        System.out.println("weak.removed.hasKept=" + map.containsKey("kept"));
        map.clear();
        System.out.println("weak.cleared=" + map.isEmpty());
    }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "WeakMapGC")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "weakmapgc")
	run(t, "", jc, "build", "-release", "8", "-cp", classes, "-o", bin, src)
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("jc run failed: exit %d: %s", got.code, got.err)
	}
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s--- jc ---\n%s--- stderr ---\n%s",
			want.out, got.out, got.err)
	}
}
