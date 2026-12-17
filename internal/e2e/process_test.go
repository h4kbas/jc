package e2e

import (
	"os"
	"path/filepath"
	"runtime"
	"testing"
)

// TestProcessAPI exercises ProcessBuilder redirects/env/cwd, Process streams,
// exit/signal handling, ProcessHandle info/parent/children, pipelines and
// Runtime.exec against HotSpot.
func TestProcessAPI(t *testing.T) {
	if runtime.GOOS == "windows" {
		t.Skip("POSIX process semantics")
	}
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "ProcessProbe.java")
	code := `import java.io.*;
import java.lang.ProcessHandle;
import java.nio.file.Files;
import java.util.*;
import java.util.concurrent.*;

public class ProcessProbe {
    static String flat(String s) { return s.replace("\n", "|"); }
    static void outcome(String tag, Runnable r) {
        try { r.run(); System.out.println(tag + ":none"); }
        catch (Throwable e) { System.out.println(tag + ":" + e.getClass().getSimpleName()); }
    }
    public static void main(String[] args) throws Exception {
        File work = new File(args[0]);
        // Redirects: input file, output file, error file, append, discard.
        File in = new File(work, "in.txt");
        Files.write(in.toPath(), "hello\nworld\n".getBytes("UTF-8"));
        File out = new File(work, "out.txt");
        File err = new File(work, "err.txt");
        ProcessBuilder b = new ProcessBuilder("sh", "-c", "cat; echo ERR >&2");
        b.redirectInput(in).redirectOutput(out).redirectError(err);
        Process p = b.start();
        System.out.println("redir=" + p.waitFor() + ":" + flat(new String(Files.readAllBytes(out.toPath()), "UTF-8")) + ":" + flat(new String(Files.readAllBytes(err.toPath()), "UTF-8")));

        File app = new File(work, "app.txt");
        Files.write(app.toPath(), "start\n".getBytes("UTF-8"));
        Process p2 = new ProcessBuilder("sh", "-c", "echo more")
            .redirectOutput(ProcessBuilder.Redirect.appendTo(app)).start();
        p2.waitFor();
        System.out.println("append=" + flat(new String(Files.readAllBytes(app.toPath()), "UTF-8")));

        Process p3 = new ProcessBuilder("sh", "-c", "echo both; echo bad >&2")
            .redirectErrorStream(true).start();
        System.out.println("merged=" + flat(new String(p3.getInputStream().readAllBytes(), "UTF-8"))
            + ":" + new String(p3.getErrorStream().readAllBytes(), "UTF-8") + ":" + p3.waitFor());

        Process p4 = new ProcessBuilder("sh", "-c", "printf hi; echo bad >&2")
            .redirectOutput(ProcessBuilder.Redirect.DISCARD)
            .redirectError(ProcessBuilder.Redirect.DISCARD).start();
        System.out.println("discard=" + p4.getInputStream().read() + ":" + p4.waitFor());

        // stdin/stdout/stderr streams, environment, cwd.
        ProcessBuilder sb = new ProcessBuilder("sh", "-c", "pwd; echo $FOO; echo err >&2; read x; echo got:$x");
        sb.directory(work);
        sb.environment().clear();
        sb.environment().put("FOO", "bar");
        sb.environment().put("PATH", System.getenv("PATH"));
        Process sp = sb.start();
        sp.getOutputStream().write("hello\n".getBytes("UTF-8"));
        sp.getOutputStream().close();
        String stdout = flat(new String(sp.getInputStream().readAllBytes(), "UTF-8"));
        String stderr = flat(new String(sp.getErrorStream().readAllBytes(), "UTF-8"));
        System.out.println("streams=" + stdout.equals(work.getAbsolutePath() + "|bar|got:hello|") + ":" + stderr + ":" + sp.waitFor());

        // inputReader/outputWriter and redirect types.
        Process rw = new ProcessBuilder("cat").start();
        BufferedWriter w = rw.outputWriter();
        w.write("abc\n");
        w.close();
        BufferedReader rd = rw.inputReader();
        System.out.println("rw=" + rd.readLine() + ":" + rw.waitFor());

        ProcessBuilder.Redirect[] redirs = {
            ProcessBuilder.Redirect.PIPE, ProcessBuilder.Redirect.INHERIT, ProcessBuilder.Redirect.DISCARD,
            ProcessBuilder.Redirect.from(new File("x")), ProcessBuilder.Redirect.to(new File("x")),
            ProcessBuilder.Redirect.appendTo(new File("x"))
        };
        for (ProcessBuilder.Redirect r : redirs) {
            System.out.println("redirect=" + r + ":" + r.type() + ":"
                + (r.file() == null ? "null" : r.file().getName()) + ":" + r.equals(r)
                + ":" + r.equals(ProcessBuilder.Redirect.PIPE));
        }
        System.out.println("types=" + Arrays.toString(ProcessBuilder.Redirect.Type.values()) + ":"
            + ProcessBuilder.Redirect.Type.valueOf("APPEND"));
        System.out.println("inheritIO=" + new ProcessBuilder("true").inheritIO().redirectInput() + ":"
            + new ProcessBuilder("true").inheritIO().redirectOutput() + ":"
            + new ProcessBuilder("true").inheritIO().redirectError());

        // Command list aliasing and invalid setup errors.
        List<String> cmd = new ArrayList<>(Arrays.asList("echo", "a"));
        ProcessBuilder cb = new ProcessBuilder(cmd);
        cmd.add("b");
        Process cp = cb.start();
        System.out.println("cmd=" + flat(new String(cp.getInputStream().readAllBytes(), "UTF-8")).trim()
            + ":" + cb.command());
        cp.waitFor();
        outcome("badIn", () -> new ProcessBuilder("x").redirectInput(ProcessBuilder.Redirect.to(new File("x"))));
        outcome("badOut", () -> new ProcessBuilder("x").redirectOutput(ProcessBuilder.Redirect.from(new File("x"))));
        outcome("missing", () -> { try { new ProcessBuilder("jc-definitely-missing-cmd").start(); } catch (IOException e) { throw new RuntimeException(e); } });
        outcome("badDir", () -> { try { new ProcessBuilder("echo", "x").directory(new File("/does/not/exist")).start(); } catch (IOException e) { throw new RuntimeException(e); } });
        outcome("nullEnv", () -> { ProcessBuilder nb = new ProcessBuilder("echo", "x"); nb.environment().put("A", null); try { nb.start(); } catch (IOException e) { throw new RuntimeException(e); } });

        // exitValue, waitFor timeout, destroy/destroyForcibly and signal code.
        Process sl = new ProcessBuilder("sleep", "2").start();
        outcome("exitEarly", () -> sl.exitValue());
        boolean timed = sl.waitFor(40, TimeUnit.MILLISECONDS);
        System.out.println("timeout=" + timed + ":" + sl.isAlive());
        sl.destroy();
        System.out.println("term=" + sl.waitFor());

        Process sig = new ProcessBuilder("sh", "-c", "kill -TERM $$").start();
        System.out.println("signal=" + sig.waitFor());

        Process kill = new ProcessBuilder("sleep", "2").start();
        Process same = kill.destroyForcibly();
        System.out.println("forcible=" + (same == kill) + ":" + kill.waitFor());

        // Interrupted waitFor clears the flag and throws.
        Process intp = new ProcessBuilder("sleep", "2").start();
        Thread.currentThread().interrupt();
        outcome("interrupt", () -> { try { intp.waitFor(); } catch (InterruptedException e) { throw new RuntimeException(e); } });
        System.out.println("interruptedFlag=" + Thread.currentThread().isInterrupted());
        intp.destroyForcibly();
        intp.waitFor();

        // ProcessHandle: info, parent, of, children/descendants, destroy, onExit.
        ProcessHandle cur = ProcessHandle.current();
        ProcessHandle.Info ci = cur.info();
        System.out.println("selfInfo=" + ci.command().isPresent() + ":" + ci.arguments().isPresent()
            + ":" + ci.commandLine().isPresent() + ":" + ci.startInstant().isPresent()
            + ":" + ci.totalCpuDuration().isPresent() + ":" + ci.user().isPresent());
        System.out.println("allHasSelf=" + ProcessHandle.allProcesses().anyMatch(h -> h.pid() == cur.pid()));
        outcome("curExit", () -> cur.onExit());

        Process child = new ProcessBuilder("sleep", "2").start();
        ProcessHandle ch = child.toHandle();
        ProcessHandle.Info chi = ch.info();
        ProcessHandle parent = ch.parent().orElse(null);
        System.out.println("handle=" + ProcessHandle.of(child.pid()).map(h -> h.pid() == child.pid()).orElse(false)
            + ":" + ch.equals(child.toHandle()) + ":" + (parent != null && parent.pid() == cur.pid())
            + ":" + chi.command().isPresent() + ":" + chi.arguments().isPresent()
            + ":" + chi.startInstant().isPresent() + ":" + chi.user().isPresent());
        System.out.println("destroy=" + ch.destroy() + ":" + child.waitFor() + ":" + ch.destroy() + ":" + ch.isAlive());

        Process nested = new ProcessBuilder("sh", "-c", "sh -c 'sleep 2' & wait").start();
        Thread.sleep(200);
        System.out.println("descendants=" + ProcessHandle.of(nested.pid()).map(h -> h.descendants().count() >= 2).orElse(false));
        nested.destroyForcibly();
        nested.waitFor();

        Process exitp = new ProcessBuilder("sh", "-c", "sleep 0.1; exit 9").start();
        ProcessHandle eh = exitp.toHandle();
        ProcessHandle got = eh.onExit().get();
        System.out.println("handleExit=" + got.equals(eh) + ":" + eh.isAlive() + ":" + exitp.waitFor());

        // Pipeline, including file ends and validation.
        ProcessBuilder pb1 = new ProcessBuilder("sh", "-c", "printf 'b\\na\\nc\\n'");
        ProcessBuilder pb2 = new ProcessBuilder("sort");
        List<Process> pl = ProcessBuilder.startPipeline(Arrays.asList(pb1, pb2));
        String plout = flat(new String(pl.get(1).getInputStream().readAllBytes(), "UTF-8")).trim();
        System.out.println("pipeline=" + plout + ":" + pl.get(0).waitFor() + ":" + pl.get(1).waitFor());
        System.out.println("emptyPipeline=" + ProcessBuilder.startPipeline(new ArrayList<ProcessBuilder>()).size());
        outcome("badPipe", () -> { try {
            ProcessBuilder.startPipeline(Arrays.asList(
                new ProcessBuilder("echo", "a").redirectOutput(new File(work, "z")),
                new ProcessBuilder("cat")));
        } catch (IOException e) { throw new RuntimeException(e); } });

        // Runtime.exec overloads.
        Process re1 = Runtime.getRuntime().exec("echo   one   two");
        System.out.println("execStr=" + flat(new String(re1.getInputStream().readAllBytes(), "UTF-8")).trim() + ":" + re1.waitFor());
        Process re2 = Runtime.getRuntime().exec(new String[]{"sh", "-c", "pwd; echo $A"},
            new String[]{"A=1", "PATH=" + System.getenv("PATH")}, work);
        String re2out = flat(new String(re2.getInputStream().readAllBytes(), "UTF-8"));
        System.out.println("execArr=" + re2out.equals(work.getAbsolutePath() + "|1|") + ":" + re2.waitFor());
        Outcome:
        try {
            Runtime.getRuntime().exec(new String[]{"jc-definitely-missing-cmd"});
            System.out.println("execMissing:none");
        } catch (IOException e) {
            System.out.println("execMissing:IOException");
        }
    }
}
`
	// Remove the accidental label (kept source generation simple).
	code = replaceAll(code, "\n        Outcome:\n", "\n")
	if err := os.WriteFile(src, []byte(code), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "17", "-d", classes, src)
	javaDir := filepath.Join(tmp, "java-work")
	jcDir := filepath.Join(tmp, "jc-work")
	for _, d := range []string{javaDir, jcDir} {
		if err := os.MkdirAll(d, 0o755); err != nil {
			t.Fatal(err)
		}
	}
	want := run(t, javaDir, "java", "-cp", classes, "ProcessProbe", javaDir)
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "probe")
	if r := run(t, "", jc, "build", "-release", "17", "-o", bin, src); r.code != 0 {
		t.Fatalf("jc build failed: %s", r.err)
	}
	got := run(t, jcDir, bin, jcDir)
	if got.code != 0 {
		t.Fatalf("jc run failed: exit %d: %s", got.code, got.err)
	}
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s--- jc ---\n%s--- stderr ---\n%s",
			want.out, got.out, got.err)
	}
}

func replaceAll(s, old, new string) string {
	for {
		i := indexOf(s, old)
		if i < 0 {
			return s
		}
		s = s[:i] + new + s[i+len(old):]
	}
}

func indexOf(s, sub string) int {
	for i := 0; i+len(sub) <= len(s); i++ {
		if s[i:i+len(sub)] == sub {
			return i
		}
	}
	return -1
}
