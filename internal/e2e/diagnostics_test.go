package e2e

import (
	"bufio"
	"bytes"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strings"
	"testing"
	"time"
)

const diagFlagsProbe = `import java.lang.management.*;
import java.util.*;
import com.sun.management.HotSpotDiagnosticMXBean;

public class DiagFlags {
  static String opt(HotSpotDiagnosticMXBean b, String n) {
    return b.getVMOption(n).getValue();
  }
  public static void main(String[] args) {
    Runtime r = Runtime.getRuntime();
    MemoryUsage h = ManagementFactory.getMemoryMXBean().getHeapMemoryUsage();
    HotSpotDiagnosticMXBean b = ManagementFactory.getPlatformMXBean(HotSpotDiagnosticMXBean.class);
    System.out.println("max=" + r.maxMemory() + " init=" + h.getInit());
    System.out.println("ref=" + System.getProperty("jc.reference.strategy")
        + ":" + System.getProperty("jc.reference.compressed"));
    System.out.println("vm=" + opt(b, "MaxHeapSize") + ":"
        + opt(b, "InitialHeapSize") + ":" + opt(b, "UseCompressedOops")
        + ":" + opt(b, "PrintGC") + ":" + opt(b, "PrintGCDetails")
        + ":" + opt(b, "PrintGCTimeStamps"));
    List<String> input = ManagementFactory.getRuntimeMXBean().getInputArguments();
    StringBuilder sb = new StringBuilder();
    for (String s : input) {
      if (sb.length() > 0) sb.append(',');
      sb.append(s);
    }
    System.out.println("in=" + sb);
    System.out.println("args=" + args.length + (args.length > 0 ? ":" + args[0] : ""));
    for (int i = 0; i < 4; i++) {
      byte[] junk = new byte[1024];
      junk[0] = (byte) i;
      System.gc();
    }
  }
}`

// TestW11RuntimeOptionsAndGCLogs checks -Xmx/-Xms/-XX/-Xlog parsing through
// baked build options, JC_OPTS and runtime arguments, plus VM option reporting
// through management beans and GC log output to stderr and a file.
func TestW11RuntimeOptionsAndGCLogs(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "DiagFlags.java")
	writeFileT(t, src, diagFlagsProbe)
	bin := filepath.Join(tmp, "diagflags")
	built := run(t, "", jc, "build", "-release", "8",
		"-Xmx64m", "-Xms8m", "-XX:-UseCompressedOops", "-XX:+PrintGC",
		"-o", bin, src)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}

	// Baked options apply by default and their GC logging reaches stderr.
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("baked run failed: code=%d stderr=%s", got.code, got.err)
	}
	for _, want := range []string{
		"max=67108864 init=8388608\n",
		"ref=uncompressed:false\n",
		"vm=67108864:8388608:false:true:false:false\n",
		"-Xmx64m",
		"-Xms8m",
		"-XX:-UseCompressedOops",
		"-XX:+PrintGC",
		"args=0\n",
	} {
		if !strings.Contains(got.out, want) {
			t.Fatalf("baked stdout missing %q:\n%s\nstderr:\n%s", want, got.out, got.err)
		}
	}
	if !strings.Contains(got.err, "[info][gc] GC(") {
		t.Fatalf("baked stderr missing GC log:\n%s", got.err)
	}

	// JC_OPTS applies and -Xlog redirects GC events to a file.
	envLog := filepath.Join(tmp, "env-gc.log")
	cmd := exec.Command(bin)
	cmd.Env = append(os.Environ(), "JC_OPTS=-Xmx32m -Xms4m -XX:+UseCompressedOops -XX:+PrintGCDetails -Xlog:gc:file="+envLog+":time")
	var out, errb strings.Builder
	cmd.Stdout = &out
	cmd.Stderr = &errb
	if err := cmd.Run(); err != nil {
		t.Fatalf("JC_OPTS run failed: %v\nstdout:\n%sstderr:\n%s", err, out.String(), errb.String())
	}
	for _, want := range []string{
		"max=33554432 init=4194304\n",
		"ref=compressed:true\n",
		"vm=33554432:4194304:true:true:true:true\n",
		"-Xmx32m",
		"-XX:+PrintGCDetails",
		"-Xlog:gc:file=" + envLog + ":time",
		"args=0\n",
	} {
		if !strings.Contains(out.String(), want) {
			t.Fatalf("JC_OPTS stdout missing %q:\n%s\nstderr:\n%s", want, out.String(), errb.String())
		}
	}
	if !strings.Contains(errb.String(), "[info][gc] GC(") {
		t.Fatalf("JC_OPTS stderr missing GC log:\n%s", errb.String())
	}
	envData, err := os.ReadFile(envLog)
	if err != nil {
		t.Fatalf("read env GC log: %v", err)
	}
	if !strings.Contains(string(envData), "[info][gc] GC(") || !strings.Contains(string(envData), "s]") {
		t.Fatalf("env GC log missing timestamped GC event:\n%s", envData)
	}

	// Runtime command-line options override baked/env values and are stripped
	// from the program's own arguments.
	argLog := filepath.Join(tmp, "arg-gc.log")
	got = run(t, "", bin,
		"-Xmx128m", "-Xms16m", "-XX:+UseCompressedOops",
		"-XX:+PrintGCDetails", "-XX:+PrintGCTimeStamps",
		"-Xlog:gc:file="+argLog+":time,uptime", "hello")
	if got.code != 0 {
		t.Fatalf("runtime flag run failed: code=%d stderr=%s", got.code, got.err)
	}
	for _, want := range []string{
		"max=134217728 init=16777216\n",
		"ref=compressed:true\n",
		"vm=134217728:16777216:true:true:true:true\n",
		"-Xmx128m",
		"-Xms16m",
		"-XX:+PrintGCTimeStamps",
		"-Xlog:gc:file=" + argLog + ":time,uptime",
		"args=1:hello\n",
	} {
		if !strings.Contains(got.out, want) {
			t.Fatalf("runtime flag stdout missing %q:\n%s\nstderr:\n%s", want, got.out, got.err)
		}
	}
	if !strings.Contains(got.err, "[info][gc] GC(") {
		t.Fatalf("runtime flag stderr missing GC details:\n%s", got.err)
	}
	argData, err := os.ReadFile(argLog)
	if err != nil {
		t.Fatalf("read runtime GC log: %v", err)
	}
	if !strings.Contains(string(argData), "[info][gc] GC(") || !strings.Contains(string(argData), "s]") {
		t.Fatalf("runtime GC log missing timestamped GC event:\n%s", argData)
	}
}

const oomHookProbe = `public class OomHook {
  static volatile byte[] keep;
  public static void main(String[] args) {
    try {
      keep = new byte[40 * 1024 * 1024];
      keep = new byte[40 * 1024 * 1024];
      System.out.println("oom=no");
    } catch (OutOfMemoryError e) {
      System.out.println("oom=caught");
    }
    keep = null;
    Runtime.getRuntime().gc();
  }
}`

// TestW11OOMHooks checks -XX:+HeapDumpOnOutOfMemoryError with HeapDumpPath and
// -XX:OnOutOfMemoryError on a catchable OOM.
func TestW11OOMHooks(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "OomHook.java")
	writeFileT(t, src, oomHookProbe)
	bin := filepath.Join(tmp, "oomhook")
	if built := run(t, "", jc, "build", "-release", "8", "-o", bin, src); built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	dump := filepath.Join(tmp, "oom.hprof")
	marker := filepath.Join(tmp, "oom-command.txt")
	got := run(t, "", bin,
		"-Xmx64m",
		"-XX:+HeapDumpOnOutOfMemoryError",
		"-XX:HeapDumpPath="+dump,
		"-XX:OnOutOfMemoryError=touch "+marker)
	if got.code != 0 {
		t.Fatalf("oom hook run failed: code=%d stderr=%s", got.code, got.err)
	}
	if !strings.Contains(got.out, "oom=caught\n") {
		t.Fatalf("stdout = %q", got.out)
	}
	if !strings.Contains(got.err, "Dumping heap to "+dump) ||
		!strings.Contains(got.err, "Heap dump file created") {
		t.Fatalf("stderr missing heap-dump messages:\n%s", got.err)
	}
	if _, err := os.Stat(marker); err != nil {
		t.Fatalf("OnOutOfMemoryError command did not run: %v", err)
	}
	checkHeapDump(t, dump, "OomHook")
}

const crashReportProbe = `public class CrashReport {
  static long work() {
    long x = 1;
    for (;;) {
      x = x * 3 + 1;
      if (x == 0) return x;
    }
  }
  static void spin() { work(); }
  public static void main(String[] args) {
    System.out.println("ready");
    System.out.flush();
    spin();
  }
}`

// TestW11FatalSignalCrashReport checks fatal-signal handling, the hs_err-style
// report with Java frames, native symbolization, and -XX:ErrorFile.
func TestW11FatalSignalCrashReport(t *testing.T) {
	if runtime.GOOS == "windows" {
		t.Skip("POSIX fatal signal diagnostics only")
	}
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "CrashReport.java")
	writeFileT(t, src, crashReportProbe)
	bin := filepath.Join(tmp, "crashreport")
	if built := run(t, "", jc, "build", "-release", "8", "-o", bin, src); built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	errFile := filepath.Join(tmp, "crash-report.log")
	cmd := exec.Command(bin, "-XX:ErrorFile="+errFile)
	stdout, err := cmd.StdoutPipe()
	if err != nil {
		t.Fatal(err)
	}
	var errb bytes.Buffer
	cmd.Stderr = &errb
	if err := cmd.Start(); err != nil {
		t.Fatal(err)
	}
	ready := make(chan string, 1)
	go func() {
		line, _ := bufio.NewReader(stdout).ReadString('\n')
		ready <- line
	}()
	select {
	case line := <-ready:
		if strings.TrimSpace(line) != "ready" {
			_ = cmd.Process.Kill()
			t.Fatalf("crash probe first line = %q", line)
		}
	case <-time.After(10 * time.Second):
		_ = cmd.Process.Kill()
		t.Fatal("crash probe did not start")
	}
	time.Sleep(50 * time.Millisecond)
	kill := exec.Command("sh", "-c", "kill -SEGV "+itoa(cmd.Process.Pid))
	if out, err := kill.CombinedOutput(); err != nil {
		_ = cmd.Process.Kill()
		t.Fatalf("send SIGSEGV: %v: %s", err, out)
	}
	done := make(chan error, 1)
	go func() { done <- cmd.Wait() }()
	select {
	case werr := <-done:
		if werr == nil {
			t.Fatal("crash probe exited successfully after SIGSEGV")
		}
	case <-time.After(10 * time.Second):
		_ = cmd.Process.Kill()
		t.Fatal("crash probe did not terminate")
	}
	report := errb.String()
	for _, want := range []string{
		"# A fatal error has been detected by the Java Runtime Environment:",
		"#  SEGV (11)",
		"# Java frames on the crashing thread:",
		"J  CrashReport.work(CrashReport.java:",
		"J  CrashReport.spin(CrashReport.java:",
		"# Native frames (symbolized):",
		"# An error report file with more information is saved as:",
	} {
		if !strings.Contains(report, want) {
			t.Fatalf("crash stderr missing %q:\n%s", want, report)
		}
	}
	nativeIdx := strings.Index(report, "# Native frames (symbolized):")
	nativePart := report[nativeIdx:]
	if !strings.Contains(nativePart, "CrashReport.work") &&
		!strings.Contains(nativePart, "CrashReport.spin") {
		t.Fatalf("native backtrace missing symbolized CrashReport frame:\n%s", nativePart)
	}
	fileData, err := os.ReadFile(errFile)
	if err != nil {
		t.Fatalf("read ErrorFile: %v", err)
	}
	fileReport := string(fileData)
	for _, want := range []string{
		"#  SEGV (11)",
		"J  CrashReport.work(CrashReport.java:",
		"# Native frames (symbolized):",
	} {
		if !strings.Contains(fileReport, want) {
			t.Fatalf("ErrorFile missing %q:\n%s", want, fileReport)
		}
	}
}

func itoa(v int) string {
	if v == 0 {
		return "0"
	}
	var b [20]byte
	i := len(b)
	for v > 0 {
		i--
		b[i] = byte('0' + v%10)
		v /= 10
	}
	return string(b[i:])
}

const uncaughtTraceProbe = `public class UncaughtTrace {
  static void leaf(RuntimeException cause) {
    IllegalStateException top = new IllegalStateException("top-boom", cause);
    top.addSuppressed(new IllegalArgumentException("suppressed-boom"));
    throw top;
  }
  static void middle(RuntimeException cause) {
    leaf(cause);
  }
  public static void main(String[] args) {
    RuntimeException cause = new RuntimeException("root-cause");
    middle(cause);
  }
}`

// TestW11UncaughtStackTrace checks default uncaught output includes the full
// Java frame stack, suppressed exceptions and causes with their own frames.
func TestW11UncaughtStackTrace(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "UncaughtTrace.java")
	writeFileT(t, src, uncaughtTraceProbe)
	bin := filepath.Join(tmp, "uncaughttrace")
	if built := run(t, "", jc, "build", "-release", "8", "-o", bin, src); built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin)
	if got.code != 1 {
		t.Fatalf("exit code = %d, want 1; stderr:\n%s", got.code, got.err)
	}
	report := got.err
	for _, want := range []string{
		"Exception in thread \"main\" java.lang.IllegalStateException: top-boom",
		"\tat UncaughtTrace.leaf(",
		"\tat UncaughtTrace.middle(",
		"\tat UncaughtTrace.main(",
		"Suppressed: java.lang.IllegalArgumentException: suppressed-boom",
		"Caused by: java.lang.RuntimeException: root-cause",
	} {
		if !strings.Contains(report, want) {
			t.Fatalf("uncaught stderr missing %q:\n%s", want, report)
		}
	}
	supIdx := strings.Index(report, "Suppressed: java.lang.IllegalArgumentException")
	causeIdx := strings.Index(report, "Caused by: java.lang.RuntimeException")
	if supIdx < 0 || causeIdx < 0 || causeIdx <= supIdx {
		t.Fatalf("unexpected cause/suppressed order:\n%s", report)
	}
	supPart := report[supIdx:causeIdx]
	if !strings.Contains(supPart, "\tat UncaughtTrace.main(") {
		t.Fatalf("suppressed exception missing its stack frame:\n%s", supPart)
	}
	causePart := report[causeIdx:]
	if !strings.Contains(causePart, "\tat UncaughtTrace.main(") {
		t.Fatalf("cause missing its stack frame:\n%s", causePart)
	}
}
