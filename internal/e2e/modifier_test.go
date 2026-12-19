package e2e

import (
	"os"
	"path/filepath"
	"testing"
)

// TestModifierToString compares java.lang.reflect.Modifier.toString(int) with
// HotSpot for single bits, combined class/method/field masks, zero and unknown
// bits, and masks read from reflected members.
func TestModifierToString(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	srcDir := filepath.Join(tmp, "src")
	classes := filepath.Join(tmp, "classes")
	for _, dir := range []string{srcDir, classes} {
		if err := os.MkdirAll(dir, 0o755); err != nil {
			t.Fatal(err)
		}
	}
	src := filepath.Join(srcDir, "ModifierProbe.java")
	if err := os.WriteFile(src, []byte(`import java.lang.reflect.Modifier;

public class ModifierProbe {
  interface I {}
  public static final class C {
    private static transient volatile int g;
    protected final synchronized native strictfp void m();
  }

  public static void main(String[] args) throws Exception {
    int[] masks = {
      0,
      0x1000,
      0x80000000,
      Modifier.PUBLIC,
      Modifier.PRIVATE | Modifier.STATIC | Modifier.FINAL,
      Modifier.PROTECTED | Modifier.ABSTRACT | Modifier.INTERFACE,
      Modifier.PUBLIC | Modifier.PROTECTED | Modifier.PRIVATE | Modifier.ABSTRACT
          | Modifier.STATIC | Modifier.FINAL | Modifier.TRANSIENT | Modifier.VOLATILE
          | Modifier.SYNCHRONIZED | Modifier.NATIVE | Modifier.STRICT | Modifier.INTERFACE,
    };
    for (int m : masks) {
      System.out.println(Integer.toHexString(m) + "=[" + Modifier.toString(m) + "]");
    }
    System.out.println("class=" + Modifier.toString(C.class.getModifiers()));
    System.out.println("iface=" + Modifier.toString(I.class.getModifiers()));
    System.out.println("field=" + Modifier.toString(C.class.getDeclaredField("g").getModifiers()));
    System.out.println("method=" + Modifier.toString(C.class.getDeclaredMethod("m").getModifiers()));
  }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "ModifierProbe")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "probe")
	build := run(t, "", jc, "build", "-cp", classes, "-o", bin,
		filepath.Join(classes, "ModifierProbe.class"))
	if build.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", build.err, build.out)
	}
	got := run(t, "", bin)
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s\n--- jc ---\n%s\n--- jc stderr ---\n%s",
			want.out, got.out, got.err)
	}
	if got.code != want.code {
		t.Fatalf("exit code %d, want %d (stderr: %s)", got.code, want.code, got.err)
	}
}
