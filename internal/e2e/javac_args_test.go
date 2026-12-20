package e2e

import (
	"os"
	"path/filepath"
	"testing"
)

// TestJavacArgParameters builds a .java input directly with forwarded javac
// options and verifies reflection observes the real parameter names.
func TestJavacArgParameters(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "JavacArgProbe.java")
	if err := os.WriteFile(src, []byte(`import java.lang.reflect.*;

public class JavacArgProbe {
    static String greet(String greeting, int count) {
        return greeting + count;
    }

    public static void main(String[] args) throws Exception {
        Method m = JavacArgProbe.class.getDeclaredMethod("greet", String.class, int.class);
        Parameter[] ps = m.getParameters();
        System.out.println(ps[0].getName() + ":" + ps[1].getName() + ":"
            + ps[0].isNamePresent() + ":" + ps[1].isNamePresent());
    }
}
`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "17", "-parameters", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "JavacArgProbe")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}

	cases := []struct {
		name string
		args []string
	}{
		{"parameters", []string{"-parameters"}},
		{"javac-arg", []string{"-javac-arg", "-parameters", "-javac-arg", "-g:none"}},
	}
	for _, tc := range cases {
		t.Run(tc.name, func(t *testing.T) {
			bin := filepath.Join(tmp, "probe-"+tc.name)
			args := append([]string{"build", "-release", "17"}, tc.args...)
			args = append(args, "-o", bin, src)
			build := run(t, "", jc, args...)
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
		})
	}
}
