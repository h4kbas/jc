package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

const instrumentAgentSrc = `import java.lang.instrument.*;
import java.security.ProtectionDomain;

public class Agent {
  public static void premain(String opts, Instrumentation inst) {
    System.out.println("premain=" + opts + " inst=" + (inst != null));
    inst.addTransformer(new ClassFileTransformer() {
      public byte[] transform(ClassLoader loader, String name, Class<?> cls,
                              ProtectionDomain pd, byte[] bytes) {
        if (!"Target".equals(name)) return null;
        for (int i = 0; i + 4 <= bytes.length; i++) {
          if (bytes[i] == 'o' && bytes[i + 1] == 'r' &&
              bytes[i + 2] == 'i' && bytes[i + 3] == 'g') {
            bytes[i] = 'e'; bytes[i + 1] = 'v';
            bytes[i + 2] = 'i'; bytes[i + 3] = 'l';
          }
        }
        return bytes;
      }
    });
  }
}`

const instrumentTargetSrc = `public class Target {
  public String value() { return "orig"; }
}`

const instrumentMainSrc = `import java.lang.invoke.*;
import java.lang.reflect.*;
import java.nio.file.*;

public class Main {
  public static void main(String[] a) throws Throwable {
    byte[] b = Files.readAllBytes(Paths.get(a[0]));
    Class<?> c = MethodHandles.lookup().defineClass(b);
    Object o = c.getDeclaredConstructor().newInstance();
    System.out.println("value=" + c.getMethod("value").invoke(o));
  }
}`

func TestInstrumentationAgentTransform(t *testing.T) {
	need(t, "javac", "java", "jar")
	jc := buildJC(t)
	tmp := t.TempDir()
	agentClasses := filepath.Join(tmp, "agent")
	mainClasses := filepath.Join(tmp, "main")
	targetClasses := filepath.Join(tmp, "target")
	writeFileT(t, filepath.Join(tmp, "Agent.java"), instrumentAgentSrc)
	writeFileT(t, filepath.Join(tmp, "Target.java"), instrumentTargetSrc)
	writeFileT(t, filepath.Join(tmp, "Main.java"), instrumentMainSrc)
	javac(t, "--release", "21", "-d", agentClasses, filepath.Join(tmp, "Agent.java"))
	javac(t, "--release", "8", "-d", targetClasses, filepath.Join(tmp, "Target.java"))
	javac(t, "--release", "21", "-d", mainClasses, filepath.Join(tmp, "Main.java"))
	manifest := filepath.Join(tmp, "MANIFEST.MF")
	if err := os.WriteFile(manifest, []byte("Manifest-Version: 1.0\nPremain-Class: Agent\n\n"), 0o644); err != nil {
		t.Fatal(err)
	}
	agentJar := filepath.Join(tmp, "agent.jar")
	run(t, agentClasses, "jar", "cfm", agentJar, manifest, "Agent.class", "Agent$1.class")
	targetPath := filepath.Join(targetClasses, "Target.class")
	want := run(t, "", "java", "-javaagent:"+agentJar+"=hello",
		"-cp", mainClasses, "Main", targetPath)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "bin")
	built := run(t, "", jc, "build", "-javaagent", agentJar+"=hello",
		"-cp", mainClasses, "-main", "Main", "-o", bin, mainClasses)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin, targetPath)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("instrumentation mismatch\n--- java ---\n%s--- jc (%d) ---\n%s--- stderr ---\n%s",
			want.out, got.code, got.out, got.err)
	}
	for _, line := range []string{"premain=hello inst=true", "value=evil"} {
		if !strings.Contains(got.out, line) {
			t.Fatalf("missing %q in output:\n%s", line, got.out)
		}
	}
}
