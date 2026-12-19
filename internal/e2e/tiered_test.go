package e2e

import (
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"testing"
)

const tieredMainSrc = `import java.lang.invoke.*;
import java.lang.reflect.*;
import java.nio.file.*;

public class TierMain {
  public static void main(String[] a) throws Throwable {
    byte[] b = Files.readAllBytes(Paths.get(a[0]));
    Class<?> c = MethodHandles.lookup().defineClass(b);
    Object o = c.getDeclaredConstructor(int.class).newInstance(0);
    Method add = c.getMethod("add", int.class);
    Integer sum = 0;
    for (int i = 0; i < 300; i++) sum = (Integer) add.invoke(o, i);
    Method pick = c.getMethod("pick", int.class);
    System.out.println("sum=" + sum + " pick0=" + pick.invoke(o, 0)
        + " pick3=" + pick.invoke(o, 3));
  }
}`

func runWithEnv(t *testing.T, env []string, name string, args ...string) result {
	t.Helper()
	cmd := exec.Command(name, args...)
	cmd.Env = append(os.Environ(), env...)
	var out, errb strings.Builder
	cmd.Stdout = &out
	cmd.Stderr = &errb
	err := cmd.Run()
	code := 0
	if ee, ok := err.(*exec.ExitError); ok {
		code = ee.ExitCode()
	} else if err != nil {
		t.Fatalf("%s: %v", name, err)
	}
	return result{out: out.String(), err: errb.String(), code: code}
}

// TestDynamicTieredRecompilation checks that hot runtime-generated methods
// are recompiled from decoded instructions and that optional stats/profile
// output are produced without changing results. It also checks the off switch.
func TestDynamicTieredRecompilation(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	classPath := filepath.Join(tmp, "Written.class")
	if err := os.WriteFile(classPath, writerDynamicClass(t), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	writeFileT(t, filepath.Join(tmp, "TierMain.java"), tieredMainSrc)
	javac(t, "--release", "21", "-d", classes, filepath.Join(tmp, "TierMain.java"))
	bin := filepath.Join(tmp, "bin")
	built := run(t, "", jc, "build", "-main", "TierMain", "-o", bin, classes)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	want := run(t, "", "java", "-cp", classes, "TierMain", classPath)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	prof := filepath.Join(tmp, "tier.profile")
	got := runWithEnv(t, []string{
		"JC_TIERED=1", "JC_TIER_THRESHOLD=8", "JC_TIER_STATS=1",
		"JC_TIER_PROFILE=" + prof,
	}, bin, classPath)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("tiered mismatch\n--- java ---\n%s--- jc (%d) ---\n%s--- stderr ---\n%s",
			want.out, got.code, got.out, got.err)
	}
	if !strings.Contains(got.err, "jc-tier:") || !strings.Contains(got.err, "recompiled=") ||
		strings.Contains(got.err, "recompiled=0") {
		t.Fatalf("tiered stats did not report recompilation: %s", got.err)
	}
	data, err := os.ReadFile(prof)
	if err != nil {
		t.Fatalf("profile not written: %v", err)
	}
	if !strings.Contains(string(data), "# jc-tier profile v1") {
		t.Fatalf("unexpected profile:\n%s", data)
	}
	off := runWithEnv(t, []string{
		"JC_TIERED=off", "JC_TIER_STATS=1",
	}, bin, classPath)
	if off.code != want.code || off.out != want.out {
		t.Fatalf("tier-off mismatch: %+v", off)
	}
	if !strings.Contains(off.err, "recompiled=0") {
		t.Fatalf("tier off still recompiled: %s", off.err)
	}
}
