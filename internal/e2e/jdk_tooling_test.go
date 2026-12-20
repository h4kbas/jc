package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestJDKTooling(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()

	// JFR recording + RecordingFile + platform MXBean.
	jfrSrc := `import jdk.jfr.*;
import jdk.jfr.consumer.*;
import jdk.management.jfr.FlightRecorderMXBean;
import java.lang.management.ManagementFactory;
import java.nio.file.*;
import java.time.Duration;

public class JfrProbe {
  public static void main(String[] args) throws Exception {
    Path p = Files.createTempFile("jc-jfr-probe", ".jfr");
    try {
      try (Recording r = new Recording()) {
        r.enable("jdk.ThreadSleep").withThreshold(Duration.ZERO);
        r.start();
        Thread.sleep(2);
        r.stop();
        r.dump(p);
      }
      System.out.println("avail=" + FlightRecorder.isAvailable());
      boolean found = false;
      try (RecordingFile f = new RecordingFile(p)) {
        while (f.hasMoreEvents()) {
          RecordedEvent e = f.readEvent();
          if (e.getEventType().getName().equals("jdk.ThreadSleep")) found = true;
        }
      }
      System.out.println("sleep=" + found);
      FlightRecorderMXBean bean = ManagementFactory.getPlatformMXBean(FlightRecorderMXBean.class);
      System.out.println("mx=" + (bean != null && !bean.getEventTypes().isEmpty()));
    } finally {
      Files.deleteIfExists(p);
    }
  }
}`
	jfrClasses := filepath.Join(tmp, "jfrclasses")
	if err := os.MkdirAll(jfrClasses, 0o755); err != nil {
		t.Fatal(err)
	}
	writeFileT(t, filepath.Join(tmp, "JfrProbe.java"), jfrSrc)
	javac(t, "--release", "21", "-d", jfrClasses, filepath.Join(tmp, "JfrProbe.java"))
	jfrBin := filepath.Join(tmp, "jfrprobe")
	built := run(t, "", jc, "build", "-o", jfrBin, filepath.Join(jfrClasses, "JfrProbe.class"))
	if built.code != 0 {
		t.Fatalf("build jfr probe: %s\n%s", built.err, built.out)
	}
	got := run(t, "", jfrBin)
	if got.code != 0 {
		t.Fatalf("jfr probe failed: %s\n%s", got.err, got.out)
	}
	for _, want := range []string{"avail=true", "sleep=true", "mx=true"} {
		if !strings.Contains(got.out, want) {
			t.Fatalf("jfr probe missing %q in:\n%s", want, got.out)
		}
	}

	// JShell eval with persistent state.
	jshellSrc := `import jdk.jshell.JShell;
import jdk.jshell.SnippetEvent;

public class JshellProbe {
  public static void main(String[] args) {
    try (JShell js = JShell.create()) {
      SnippetEvent v = js.eval("int x = 4;").get(0);
      SnippetEvent e = js.eval("x * 3").get(0);
      System.out.println(v.status() + ":" + e.status() + ":" + e.value());
      System.out.println(js.variables().count());
    }
  }
}`
	jshellClasses := filepath.Join(tmp, "jshellclasses")
	if err := os.MkdirAll(jshellClasses, 0o755); err != nil {
		t.Fatal(err)
	}
	writeFileT(t, filepath.Join(tmp, "JshellProbe.java"), jshellSrc)
	javac(t, "--release", "21", "-d", jshellClasses, filepath.Join(tmp, "JshellProbe.java"))
	jshellBin := filepath.Join(tmp, "jshellprobe")
	built = run(t, "", jc, "build", "-o", jshellBin, filepath.Join(jshellClasses, "JshellProbe.class"))
	if built.code != 0 {
		t.Fatalf("build jshell probe: %s\n%s", built.err, built.out)
	}
	got = run(t, "", jshellBin)
	if got.code != 0 {
		t.Fatalf("jshell probe failed: %s\n%s", got.err, got.out)
	}
	if !strings.Contains(got.out, "VALID:VALID:12") || !strings.Contains(got.out, "1") {
		t.Fatalf("jshell probe output:\n%s", got.out)
	}

	// CLI replacements: jar, javap, jdeps.
	cliClasses := filepath.Join(tmp, "cliclasses")
	if err := os.MkdirAll(cliClasses, 0o755); err != nil {
		t.Fatal(err)
	}
	cliSrc := `import java.util.ArrayList;
import java.util.List;
public class CliProbe {
  public static int answer() { return 42; }
  public static void main(String[] args) {
    List<String> xs = new ArrayList<>();
    xs.add("hi");
    System.out.println(answer() + xs.size());
  }
}`
	writeFileT(t, filepath.Join(tmp, "CliProbe.java"), cliSrc)
	javac(t, "--release", "21", "-d", cliClasses, filepath.Join(tmp, "CliProbe.java"))
	appJar := filepath.Join(tmp, "cli.jar")
	res := run(t, "", jc, "jar", "cf", appJar, "-C", cliClasses, ".")
	if res.code != 0 {
		t.Fatalf("jc jar cf: %s\n%s", res.err, res.out)
	}
	res = run(t, "", jc, "jar", "tf", appJar)
	if res.code != 0 || !strings.Contains(res.out, "CliProbe.class") || !strings.Contains(res.out, "META-INF/MANIFEST.MF") {
		t.Fatalf("jc jar tf: code=%d out=%q err=%q", res.code, res.out, res.err)
	}
	res = run(t, "", jc, "javap", "-c", "-p", "-cp", appJar, "CliProbe")
	if res.code != 0 || !strings.Contains(res.out, "answer") || !strings.Contains(res.out, "invokevirtual") || !strings.Contains(res.out, "java.util.ArrayList") {
		t.Fatalf("jc javap: code=%d out=%s err=%s", res.code, res.out, res.err)
	}
	res = run(t, "", jc, "jdeps", "-s", appJar)
	if res.code != 0 || !strings.Contains(res.out, "java.base") {
		t.Fatalf("jc jdeps: code=%d out=%s err=%s", res.code, res.out, res.err)
	}
}
