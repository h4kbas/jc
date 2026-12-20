package e2e

import (
	"bytes"
	"encoding/binary"
	"io"
	"net"
	"os"
	"os/exec"
	"path/filepath"
	"strconv"
	"strings"
	"testing"
	"time"
)

func attachDisplay(pid int) (string, error) {
	id := strconv.Itoa(pid)
	dir := os.Getenv("JC_ATTACH_DIR")
	if dir == "" {
		dir = filepath.Join(os.TempDir(), "jc-attach-"+strconv.Itoa(os.Getuid()))
	}
	c, err := net.DialTimeout("unix", filepath.Join(dir, id+".sock"), time.Second)
	if err != nil {
		return "", err
	}
	defer c.Close()
	_ = c.SetDeadline(time.Now().Add(2 * time.Second))
	w32 := func(v uint32) error { return binary.Write(c, binary.BigEndian, v) }
	if err := w32(1); err != nil {
		return "", err
	}
	if err := w32(uint32(len("display"))); err != nil {
		return "", err
	}
	if _, err := io.WriteString(c, "display"); err != nil {
		return "", err
	}
	var st, n uint32
	if err := binary.Read(c, binary.BigEndian, &st); err != nil {
		return "", err
	}
	if err := binary.Read(c, binary.BigEndian, &n); err != nil {
		return "", err
	}
	buf := make([]byte, n)
	if _, err := io.ReadFull(c, buf); err != nil {
		return "", err
	}
	if st != 0 {
		return "", os.ErrInvalid
	}
	return string(buf), nil
}

func startCommand(t *testing.T, bin string) *exec.Cmd {
	t.Helper()
	cmd := exec.Command(bin)
	if err := cmd.Start(); err != nil {
		t.Fatal(err)
	}
	return cmd
}

func waitLine(t *testing.T, cmd *exec.Cmd, want string) string {
	t.Helper()
	deadline := time.Now().Add(10 * time.Second)
	for time.Now().Before(deadline) {
		if line, err := attachDisplay(cmd.Process.Pid); err == nil && line != "" {
			return strconv.Itoa(cmd.Process.Pid)
		}
		time.Sleep(20 * time.Millisecond)
	}
	_ = cmd.Process.Kill()
	t.Fatalf("target did not become attachable (%s)", want)
	return ""
}

// TestAttachDiagnostics verifies the native Attach API, Java agent loading
// and the jcmd/jmap/jstack/jstat command equivalents against a live target.
func TestAttachDiagnostics(t *testing.T) {
	need(t, "javac", "jar")
	jc := buildJC(t)
	tmp := t.TempDir()
	attachDir := filepath.Join(tmp, "attach")
	if err := os.MkdirAll(attachDir, 0o700); err != nil {
		t.Fatal(err)
	}
	t.Setenv("JC_ATTACH_DIR", attachDir)

	targetSrc := `public class TargetAttach {
  static void waitLoop() throws Exception {
    Thread t = new Thread(new Runnable() { public void run() {
      try { Thread.sleep(20000); } catch (Exception e) {}
    }}, "worker");
    t.setDaemon(true);
    t.start();
    for (int i = 0; i < 100; i++) {
      byte[][] junk = new byte[20][];
      for (int j = 0; j < junk.length; j++) junk[j] = new byte[256];
      Thread.sleep(100);
    }
  }
  public static void main(String[] a) throws Exception {
    System.out.println("ready");
    System.out.flush();
    waitLoop();
  }
}`
	writeFileT(t, filepath.Join(tmp, "TargetAttach.java"), targetSrc)
	tclasses := filepath.Join(tmp, "tclasses")
	javac(t, "--release", "8", "-g", "-d", tclasses, filepath.Join(tmp, "TargetAttach.java"))
	bin := filepath.Join(tmp, "target")
	built := run(t, "", jc, "build", "-o", bin, filepath.Join(tclasses, "TargetAttach.class"))
	if built.code != 0 {
		t.Fatalf("build target: %s\n%s", built.err, built.out)
	}
	cmd := exec.Command(bin)
	var targetOut bytes.Buffer
	cmd.Stdout = &targetOut
	cmd.Stderr = &targetOut
	if err := cmd.Start(); err != nil {
		t.Fatal(err)
	}
	defer cmd.Process.Kill()
	line := waitLine(t, cmd, "ready")

	callerSrc := `import com.sun.tools.attach.*;
import com.sun.tools.attach.spi.AttachProvider;
import java.util.*;
public class Caller {
  public static void main(String[] a) throws Exception {
    String pid = a[0];
    List<VirtualMachineDescriptor> ds = VirtualMachine.list();
    boolean found = false;
    for (VirtualMachineDescriptor d : ds) if (d.id().equals(pid)) found = true;
    System.out.println("listed=" + found + ":" + AttachProvider.providers().size());
    VirtualMachine vm = VirtualMachine.attach(pid);
    System.out.println("id=" + vm.id() + ":true");
    System.out.println("props=" + (vm.getSystemProperties().getProperty("java.version") != null));
    if (a.length > 1) vm.loadAgent(a[1], "hello");
    vm.detach();
    System.out.println("detached");
  }
}`
	writeFileT(t, filepath.Join(tmp, "Caller.java"), callerSrc)
	agentSrc := `import java.lang.instrument.Instrumentation;
public class AgentMain {
  public static void agentmain(String opts, Instrumentation inst) {
    System.out.println("agent=" + opts + ":" + (inst != null));
    System.out.flush();
  }
}`
	writeFileT(t, filepath.Join(tmp, "AgentMain.java"), agentSrc)
	cclasses := filepath.Join(tmp, "cclasses")
	aclasses := filepath.Join(tmp, "aclasses")
	javac(t, "--release", "21", "--add-modules", "jdk.attach", "-d", cclasses, filepath.Join(tmp, "Caller.java"))
	javac(t, "--release", "8", "-d", aclasses, filepath.Join(tmp, "AgentMain.java"))
	manifest := filepath.Join(tmp, "MANIFEST.MF")
	if err := os.WriteFile(manifest, []byte("Agent-Class: AgentMain\n"), 0o644); err != nil {
		t.Fatal(err)
	}
	agentJar := filepath.Join(tmp, "agent.jar")
	run(t, aclasses, "jar", "cfm", agentJar, manifest, "AgentMain.class")
	callerBin := filepath.Join(tmp, "caller")
	built = run(t, "", jc, "build", "-cp", cclasses, "-main", "Caller", "-o", callerBin, filepath.Join(cclasses, "Caller.class"))
	if built.code != 0 {
		t.Fatalf("build caller: %s\n%s", built.err, built.out)
	}
	got := run(t, "", callerBin, line, agentJar)
	if got.code != 0 {
		t.Fatalf("caller failed: %s\n%s", got.err, got.out)
	}
	for _, want := range []string{"listed=true:1", "id=" + line + ":true", "props=true", "detached"} {
		if !strings.Contains(got.out, want) {
			t.Fatalf("missing %q in caller output:\n%s", want, got.out)
		}
	}
	time.Sleep(100 * time.Millisecond)
	if !strings.Contains(targetOut.String(), "agent=hello:true") {
		t.Fatalf("agent did not run; target output:\n%s", targetOut.String())
	}
	// Diagnostic commands operate on the live target.
	for _, args := range [][]string{
		{"jcmd", line, "VM.version"},
		{"jcmd", line, "Thread.print"},
		{"jcmd", line, "GC.class_histogram"},
		{"jstack", line},
		{"jmap", "-histo", line},
		{"jstat", "-gcutil", line},
		{"jps"},
	} {
		res := run(t, "", jc, args...)
		if res.code != 0 {
			t.Fatalf("jc %v failed: %s\n%s", args, res.err, res.out)
		}
		if len(args) >= 2 && args[1] == line {
			switch args[0] {
			case "jcmd":
				if len(args) > 2 && args[2] == "Thread.print" && !strings.Contains(res.out, "Full thread dump") {
					t.Fatalf("bad thread dump:\n%s", res.out)
				}
				if len(args) > 2 && args[2] == "GC.class_histogram" && !strings.Contains(res.out, "Total") {
					t.Fatalf("bad histogram:\n%s", res.out)
				}
			case "jstack":
				if !strings.Contains(res.out, "Full thread dump") {
					t.Fatalf("bad jstack:\n%s", res.out)
				}
			case "jmap":
				if !strings.Contains(res.out, "Total") {
					t.Fatalf("bad jmap:\n%s", res.out)
				}
			case "jstat":
				if !strings.Contains(res.out, "YGC") {
					t.Fatalf("bad jstat:\n%s", res.out)
				}
			}
		}
	}
	_ = cmd.Process.Kill()
}
