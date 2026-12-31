package e2e

import (
	"os"
	"path/filepath"
	"testing"
)

// TestMinecraftLog4jLevelConstantsBuildAndRun verifies the Log4j 1.2 Level
// constants lower to the runtime helper and link into a real binary.
func TestMinecraftLog4jLevelConstantsBuildAndRun(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()

	stubSrc := filepath.Join(tmp, "stub-src")
	stubs := filepath.Join(tmp, "stubs")
	classes := filepath.Join(tmp, "classes")
	for _, dir := range []string{
		filepath.Join(stubSrc, "org", "apache", "log4j"),
		stubs,
		classes,
	} {
		if err := os.MkdirAll(dir, 0o755); err != nil {
			t.Fatal(err)
		}
	}
	priority := `package org.apache.log4j;
public class Priority {}
`
	level := `package org.apache.log4j;
public class Level extends Priority {
    public static final Level TRACE = new Level();
    public static final Level DEBUG = new Level();
    public static final Level INFO = new Level();
    public static final Level WARN = new Level();
    public static final Level ERROR = new Level();
    public static final Level FATAL = new Level();
    public static final Level ALL = new Level();
    public static final Level OFF = new Level();
    public String toString() { return ""; }
    public String getName() { return ""; }
    public int toInt() { return 0; }
}
`
	mainSrc := `import org.apache.log4j.Level;

public class McLog4jLevels {
    public static void main(String[] args) {
        System.out.println(Level.TRACE.getName() + ":" + Level.DEBUG.getName()
                + ":" + Level.INFO.getName() + ":" + Level.WARN.getName()
                + ":" + Level.ERROR.getName() + ":" + Level.FATAL.getName()
                + ":" + Level.ALL.getName() + ":" + Level.OFF.getName()
                + ":" + Level.WARN.toInt() + ":" + (Level.INFO == Level.INFO)
                + ":" + (Level.ERROR == Level.WARN));
    }
}
`
	stubPriority := filepath.Join(stubSrc, "org", "apache", "log4j", "Priority.java")
	stubLevel := filepath.Join(stubSrc, "org", "apache", "log4j", "Level.java")
	mainJava := filepath.Join(tmp, "McLog4jLevels.java")
	for path, content := range map[string]string{
		stubPriority: priority, stubLevel: level, mainJava: mainSrc,
	} {
		if err := os.WriteFile(path, []byte(content), 0o644); err != nil {
			t.Fatal(err)
		}
	}
	javac(t, "--release", "8", "-d", stubs, stubPriority, stubLevel)
	javac(t, "--release", "8", "-cp", stubs, "-d", classes, mainJava)

	bin := filepath.Join(tmp, "mc-log4j-levels")
	if r := run(t, tmp, jc, "build", "-release", "8", "-o", bin,
		filepath.Join(classes, "McLog4jLevels.class")); r.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", r.err, r.out)
	}
	got := run(t, tmp, bin)
	if got.code != 0 {
		t.Fatalf("jc binary failed: code=%d\n%s\n%s", got.code, got.out, got.err)
	}
	if want := "TRACE:DEBUG:INFO:WARN:ERROR:FATAL:ALL:OFF:30000:true:false\n"; got.out != want {
		t.Fatalf("stdout = %q, want %q", got.out, want)
	}
}
