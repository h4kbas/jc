package e2e

import (
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"testing"
	"time"

	"github.com/h4kbas/jc/internal/hprof"
)

func checkHeapDump(t *testing.T, path, wantClass string) *hprof.Dump {
	t.Helper()
	data, err := os.ReadFile(path)
	if err != nil {
		t.Fatalf("read heap dump: %v", err)
	}
	if !strings.HasPrefix(string(data), hprof.MagicV102+"\x00") {
		t.Fatalf("heap dump has bad header %q", data[:min(len(data), 32)])
	}
	d, err := hprof.Parse(data)
	if err != nil {
		t.Fatalf("parse heap dump %s: %v", path, err)
	}
	if d.Header.IDSize != 8 {
		t.Fatalf("heap dump id size = %d, want 8", d.Header.IDSize)
	}
	if len(d.Classes) == 0 || len(d.Strings) == 0 || len(d.Instances) == 0 || len(d.PrimArrays) == 0 {
		t.Fatalf("heap dump missing data: classes=%d strings=%d instances=%d prim_arrays=%d object_arrays=%d roots=%d",
			len(d.Classes), len(d.Strings), len(d.Instances), len(d.PrimArrays), len(d.ObjectArrays), len(d.Roots))
	}
	if len(d.Roots) == 0 {
		t.Fatalf("heap dump has no roots")
	}
	if wantClass != "" {
		found := false
		for _, c := range d.Classes {
			if c.Name == wantClass {
				found = true
				break
			}
		}
		if !found {
			t.Fatalf("heap dump missing %s class", wantClass)
		}
	}
	return d
}

func TestAttachHeapDumpAndThreadDumpLocks(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	// Keep the attach directory short: macOS sockaddr_un.sun_path is 104 bytes.
	attachDir, err := os.MkdirTemp("/tmp", "jc-attach-")
	if err != nil {
		attachDir = filepath.Join(tmp, "attach")
		if err := os.MkdirAll(attachDir, 0o700); err != nil {
			t.Fatal(err)
		}
	}
	t.Cleanup(func() { os.RemoveAll(attachDir) })
	t.Setenv("JC_ATTACH_DIR", attachDir)

	targetSrc := `public class DumpTarget {
  static final Object heldLock = new Object();
  static final Object waitLock = new Object();
  static final Object[] keep = new Object[]{
    "jc-heap-marker", new byte[2048], new int[]{1, 2, 3, 4}, new long[]{5L, 6L}
  };
  static void holder() {
    synchronized (heldLock) {
      try { Thread.sleep(15000); } catch (InterruptedException e) {}
    }
  }
  static void waiter() {
    synchronized (waitLock) {
      try { waitLock.wait(); } catch (InterruptedException e) {}
    }
  }
  public static void main(String[] args) throws Exception {
    Thread holder = new Thread(new Runnable() { public void run() { holder(); } }, "dump-holder");
    holder.setDaemon(true);
    Thread waiter = new Thread(new Runnable() { public void run() { waiter(); } }, "dump-waiter");
    waiter.setDaemon(true);
    holder.start();
    waiter.start();
    System.out.println("ready");
    System.out.flush();
    for (int i = 0; i < 150; i++) Thread.sleep(100);
    System.out.println("keep=" + keep.length);
  }
}`
	writeFileT(t, filepath.Join(tmp, "DumpTarget.java"), targetSrc)
	tclasses := filepath.Join(tmp, "tclasses")
	javac(t, "--release", "8", "-g", "-d", tclasses, filepath.Join(tmp, "DumpTarget.java"))
	bin := filepath.Join(tmp, "target")
	built := run(t, "", jc, "build", "-o", bin, filepath.Join(tclasses, "DumpTarget.class"))
	if built.code != 0 {
		t.Fatalf("build target: %s\n%s", built.err, built.out)
	}
	cmd := exec.Command(bin)
	if err := cmd.Start(); err != nil {
		t.Fatal(err)
	}
	defer cmd.Process.Kill()
	line := waitLine(t, cmd, "ready")
	time.Sleep(300 * time.Millisecond)

	plain := run(t, "", jc, "jcmd", line, "Thread.print")
	if plain.code != 0 {
		t.Fatalf("jcmd Thread.print failed: %s\n%s", plain.err, plain.out)
	}
	for _, want := range []string{
		"Full thread dump jc:",
		`"dump-holder"`,
		`"dump-waiter"`,
		"java.lang.Thread.State: WAITING",
		"\tat DumpTarget.holder(",
		"\tat DumpTarget.waiter(",
	} {
		if !strings.Contains(plain.out, want) {
			t.Fatalf("Thread.print missing %q:\n%s", want, plain.out)
		}
	}
	if strings.Contains(plain.out, "\t- locked <") || strings.Contains(plain.out, "\t- waiting on <") {
		t.Fatalf("Thread.print without -l included lock lines:\n%s", plain.out)
	}

	for _, args := range [][]string{
		{"jcmd", line, "Thread.print", "-l"},
		{"jstack", "-l", line},
	} {
		res := run(t, "", jc, args...)
		if res.code != 0 {
			t.Fatalf("jc %v failed: %s\n%s", args, res.err, res.out)
		}
		for _, want := range []string{
			"Full thread dump jc:",
			`"dump-holder"`,
			`"dump-waiter"`,
			"\t- locked <0x",
			"\t- waiting on <0x",
			"(a java.lang.Object)",
		} {
			if !strings.Contains(res.out, want) {
				t.Fatalf("jc %v missing %q:\n%s", args, want, res.out)
			}
		}
	}

	jcmdDump := filepath.Join(tmp, "jcmd.hprof")
	res := run(t, "", jc, "jcmd", line, "GC.heap_dump", jcmdDump)
	if res.code != 0 {
		t.Fatalf("jcmd GC.heap_dump failed: %s\n%s", res.err, res.out)
	}
	if !strings.Contains(res.out, "Heap dump file created") {
		t.Fatalf("jcmd GC.heap_dump output = %q", res.out)
	}
	checkHeapDump(t, jcmdDump, "DumpTarget")

	jmapDump := filepath.Join(tmp, "jmap-live.hprof")
	res = run(t, "", jc, "jmap", "-dump:live,format=b,file="+jmapDump, line)
	if res.code != 0 {
		t.Fatalf("jmap -dump failed: %s\n%s", res.err, res.out)
	}
	if !strings.Contains(res.out, "Heap dump file created") {
		t.Fatalf("jmap -dump output = %q", res.out)
	}
	checkHeapDump(t, jmapDump, "DumpTarget")

	_ = cmd.Process.Kill()
}

func TestJMXHeapDumpAndThreadInfo(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	dumpPath := filepath.Join(tmp, "jmx.hprof")
	src := filepath.Join(tmp, "JmxDumpProbe.java")
	if err := os.WriteFile(src, []byte(`import com.sun.management.HotSpotDiagnosticMXBean;
import java.io.File;
import java.lang.management.*;
import java.util.*;

public class JmxDumpProbe {
  static class InfoWorker extends Thread {
    InfoWorker() { super("info-worker"); }
    public void run() {
      synchronized (JmxDumpProbe.class) {
        try { JmxDumpProbe.class.wait(); } catch (InterruptedException e) {}
      }
    }
  }
  public static void main(String[] args) throws Exception {
    String path = args[0];
    HotSpotDiagnosticMXBean bean = ManagementFactory.getPlatformMXBean(HotSpotDiagnosticMXBean.class);
    bean.dumpHeap(path, true);
    System.out.println("dump=" + (new File(path).length() > 0));

    InfoWorker w = new InfoWorker();
    w.start();
    ThreadMXBean tm = ManagementFactory.getThreadMXBean();
    ThreadInfo info = null;
    long deadline = System.currentTimeMillis() + 2000;
    while (System.currentTimeMillis() < deadline) {
      info = tm.getThreadInfo(w.getId(), -1);
      if (info != null && info.getThreadState() == Thread.State.WAITING) break;
      Thread.sleep(10);
    }
    System.out.println("info=" + (info != null) + ":" + (info != null && "info-worker".equals(info.getThreadName())));
    System.out.println("state=" + (info != null && info.getThreadState() == Thread.State.WAITING));
    StackTraceElement[] st = info == null ? new StackTraceElement[0] : info.getStackTrace();
    boolean frame = false;
    for (StackTraceElement e : st) {
      if (e.toString().contains("JmxDumpProbe$InfoWorker.run")) frame = true;
    }
    System.out.println("frame=" + frame + ":" + (st.length > 0));
    String ts = String.valueOf(info);
    System.out.println("toString=" + ts.contains("\"info-worker\" Id=") + ":"
        + ts.contains("WAITING") + ":" + ts.contains("JmxDumpProbe$InfoWorker.run"));
    synchronized (JmxDumpProbe.class) { JmxDumpProbe.class.notifyAll(); }
    w.join(2000);

    boolean badExt = false;
    try { bean.dumpHeap(path + ".txt", false); }
    catch (IllegalArgumentException e) { badExt = true; }
    System.out.println("badExt=" + badExt);
    boolean exists = false;
    try { bean.dumpHeap(path, false); }
    catch (java.io.IOException e) { exists = true; }
    System.out.println("exists=" + exists);
  }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	bin := filepath.Join(tmp, "jmxprobe")
	built := run(t, "", jc, "build", "-o", bin, src)
	if built.code != 0 {
		t.Fatalf("build probe: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin, dumpPath)
	if got.code != 0 {
		t.Fatalf("probe failed: %s\n%s", got.err, got.out)
	}
	want := "dump=true\n" +
		"info=true:true\n" +
		"state=true\n" +
		"frame=true:true\n" +
		"toString=true:true:true\n" +
		"badExt=true\n" +
		"exists=true\n"
	if got.out != want {
		t.Fatalf("stdout mismatch\n--- want ---\n%s--- got ---\n%s\nstderr:\n%s", want, got.out, got.err)
	}
	checkHeapDump(t, dumpPath, "")
}
