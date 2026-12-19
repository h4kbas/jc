//go:build !windows

package e2e

import (
	"archive/zip"
	"bytes"
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strings"
	"syscall"
	"testing"
	"time"
)

// TestProcessInteropEdges covers charset-aware child stdio, null charset
// validation, background child reaping and dead ProcessHandle operations.
func TestProcessInteropEdges(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "ProcessEdges.java")
	code := `import java.io.*;
import java.lang.ProcessHandle;
import java.nio.charset.Charset;
import java.nio.charset.StandardCharsets;

public class ProcessEdges {
    interface Action { void run() throws Exception; }
    static void outcome(String tag, Action a) {
        try { a.run(); System.out.println(tag + ":none"); }
        catch (Throwable e) { System.out.println(tag + ":" + e.getClass().getSimpleName()); }
    }
    public static void main(String[] args) throws Exception {
        Process p = new ProcessBuilder("sh", "-c", "printf 'caf\\303\\251\\n'").start();
        String line = p.inputReader(StandardCharsets.UTF_8).readLine();
        System.out.println("read=" + line + ":" + p.waitFor());

        Process cat = new ProcessBuilder("cat").start();
        Writer w = cat.outputWriter(StandardCharsets.UTF_8);
        w.write("na\u00efve\n");
        w.close();
        String back = cat.inputReader(StandardCharsets.UTF_8).readLine();
        System.out.println("write=" + back + ":" + cat.waitFor());

        Process np = new ProcessBuilder("cat").start();
        outcome("inNull", () -> np.inputReader((Charset) null));
        outcome("outNull", () -> np.outputWriter((Charset) null));
        outcome("errNull", () -> np.errorReader((Charset) null));
        np.destroyForcibly();
        np.waitFor();

        Process[] kids = new Process[8];
        long[] pids = new long[8];
        for (int i = 0; i < kids.length; i++) {
            kids[i] = new ProcessBuilder("sh", "-c", "exit 0").start();
            pids[i] = kids[i].pid();
        }
        Thread.sleep(400);
        int stillAlive = 0;
        int handlesPresent = 0;
        for (int i = 0; i < kids.length; i++) {
            if (kids[i].isAlive()) stillAlive++;
            if (ProcessHandle.of(pids[i]).isPresent()) handlesPresent++;
        }
        System.out.println("reaped=" + stillAlive + ":" + handlesPresent);

        Process dead = new ProcessBuilder("sh", "-c", "exit 3").start();
        int code = dead.waitFor();
        ProcessHandle dh = dead.toHandle();
        System.out.println("dead=" + code + ":" + dh.isAlive() + ":" + dh.destroy() + ":"
            + dh.destroyForcibly() + ":" + dh.onExit().get().equals(dh) + ":"
            + ProcessHandle.of(dead.pid()).isPresent());
    }
}
`
	if err := os.WriteFile(src, []byte(code), 0o644); err != nil {
		t.Fatal(err)
	}
	bin := filepath.Join(tmp, "processedges")
	if r := run(t, "", jc, "build", "-release", "17", "-o", bin, src); r.code != 0 {
		t.Fatalf("jc build failed: %s", r.err)
	}
	got := run(t, tmp, bin)
	if got.code != 0 {
		t.Fatalf("binary failed: code=%d stderr=%s", got.code, got.err)
	}
	want := "read=caf\u00e9:0\n" +
		"write=na\u00efve:0\n" +
		"inNull:NullPointerException\n" +
		"outNull:NullPointerException\n" +
		"errNull:NullPointerException\n" +
		"reaped=0:0\n" +
		"dead=3:false:false:false:true:false\n"
	if got.out != want {
		t.Fatalf("stdout mismatch\n--- want ---\n%s--- got ---\n%s--- stderr ---\n%s", want, got.out, got.err)
	}
}

// TestExitAndSignalEdges covers temp-file creation and cleanup, stream copy
// overloads, Runtime.halt, shutdown hooks on termination signals and chaining
// a custom signal handler to the previous default handler.
func TestExitAndSignalEdges(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "ExitEdges.java")
	code := `import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import sun.misc.Signal;
import sun.misc.SignalHandler;

public class ExitEdges {
    static SignalHandler previous;
    public static void main(String[] args) throws Exception {
        String tmpDir = args[0];
        String ready = args[1];
        String mode = args[2];
        final File f = File.createTempFile("jcedge", ".tmp", new File(tmpDir));
        System.out.println("file=" + f.getAbsolutePath());
        f.deleteOnExit();
        Runtime.getRuntime().addShutdownHook(new Thread(new Runnable() {
            public void run() { System.out.println("hook"); }
        }));
        if (mode.equals("normal") || mode.equals("exit")) {
            Path dir = new File(tmpDir).toPath();
            Path p = Files.createTempFile(dir, "jcpath", ".dat");
            System.out.println("path=" + p.toString());
            p.toFile().deleteOnExit();
            byte[] data = "hello\n".getBytes(StandardCharsets.UTF_8);
            Path copied = Files.createTempFile(dir, "jccopy", ".dat");
            System.out.println("copy=" + copied.toString());
            copied.toFile().deleteOnExit();
            long n = Files.copy(new ByteArrayInputStream(data), copied, StandardCopyOption.REPLACE_EXISTING);
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            long m = Files.copy(copied, out);
            System.out.println("streams=" + n + ":" + m + ":" + new String(out.toByteArray(), StandardCharsets.UTF_8).trim());
            if (mode.equals("exit")) System.exit(5);
            return;
        }
        if (mode.equals("halt")) {
            Runtime.getRuntime().halt(7);
            System.out.println("after-halt");
            return;
        }
        if (mode.equals("custom")) {
            final Signal term = new Signal("TERM");
            previous = Signal.handle(term, new SignalHandler() {
                public void handle(Signal s) {
                    System.out.println("custom");
                    previous.handle(s);
                }
            });
        }
        System.out.println("ready");
        System.out.flush();
        new FileOutputStream(ready).close();
        while (true) Thread.sleep(100);
    }
}
`
	if err := os.WriteFile(src, []byte(code), 0o644); err != nil {
		t.Fatal(err)
	}
	bin := filepath.Join(tmp, "exitedges")
	if r := run(t, "", jc, "build", "-release", "17", "-o", bin, src); r.code != 0 {
		t.Fatalf("jc build failed: %s", r.err)
	}

	tempPaths := func(out string) []string {
		var files []string
		for _, line := range strings.Split(strings.TrimRight(out, "\n"), "\n") {
			parts := strings.SplitN(line, "=", 2)
			if len(parts) == 2 && (parts[0] == "file" || parts[0] == "path" || parts[0] == "copy") {
				files = append(files, parts[1])
			}
		}
		return files
	}

	for _, tc := range []struct {
		mode     string
		wantExit int
	}{
		{"normal", 0},
		{"exit", 5},
		{"halt", 7},
	} {
		work := t.TempDir()
		ready := filepath.Join(work, "ready")
		r := run(t, work, bin, work, ready, tc.mode)
		if r.code != tc.wantExit {
			t.Fatalf("%s: exit code=%d want %d stderr=%s", tc.mode, r.code, tc.wantExit, r.err)
		}
		files := tempPaths(r.out)
		if len(files) == 0 {
			t.Fatalf("%s: no temp paths in output:\n%s", tc.mode, r.out)
		}
		switch tc.mode {
		case "normal", "exit":
			if len(files) != 3 {
				t.Fatalf("%s: temp paths = %v\n%s", tc.mode, files, r.out)
			}
			if !strings.Contains(r.out, "streams=6:6:hello") {
				t.Fatalf("%s: stream copy missing:\n%s", tc.mode, r.out)
			}
			if tc.mode == "exit" && !strings.Contains(r.out, "hook") {
				t.Fatalf("exit: shutdown hook missing:\n%s", r.out)
			}
			for _, p := range files {
				if _, err := os.Stat(p); !os.IsNotExist(err) {
					t.Fatalf("%s: temp file %s not cleaned up: %v", tc.mode, p, err)
				}
			}
		case "halt":
			if strings.Contains(r.out, "hook") || strings.Contains(r.out, "after-halt") {
				t.Fatalf("halt ran hook or continued:\n%s", r.out)
			}
			for _, p := range files {
				if _, err := os.Stat(p); err != nil {
					t.Fatalf("halt should leave temp file %s: %v", p, err)
				}
				os.Remove(p)
			}
		}
	}

	for _, mode := range []string{"signal", "custom"} {
		work := t.TempDir()
		ready := filepath.Join(work, "ready")
		var out, errb bytes.Buffer
		cmd := exec.Command(bin, work, ready, mode)
		cmd.Dir = work
		cmd.Stdout = &out
		cmd.Stderr = &errb
		if err := cmd.Start(); err != nil {
			t.Fatalf("%s: start: %v", mode, err)
		}
		deadline := time.Now().Add(5 * time.Second)
		for {
			if _, err := os.Stat(ready); err == nil {
				break
			}
			if time.Now().After(deadline) {
				cmd.Process.Kill()
				cmd.Wait()
				t.Fatalf("%s: ready marker not created; stdout=%s stderr=%s", mode, out.String(), errb.String())
			}
			time.Sleep(10 * time.Millisecond)
		}
		if err := cmd.Process.Signal(syscall.SIGTERM); err != nil {
			t.Fatalf("%s: signal: %v", mode, err)
		}
		done := make(chan error, 1)
		go func() { done <- cmd.Wait() }()
		select {
		case <-done:
		case <-time.After(5 * time.Second):
			cmd.Process.Kill()
			<-done
			t.Fatalf("%s: did not terminate after SIGTERM; stdout=%s stderr=%s", mode, out.String(), errb.String())
		}
		if code := cmd.ProcessState.ExitCode(); code != -1 {
			t.Fatalf("%s: exit code=%d, want signal termination (-1); stdout=%s stderr=%s",
				mode, code, out.String(), errb.String())
		}
		text := out.String()
		if !strings.Contains(text, "ready") || !strings.Contains(text, "hook") {
			t.Fatalf("%s: missing ready/hook output:\n%s", mode, text)
		}
		if mode == "custom" {
			ci := strings.Index(text, "custom")
			hi := strings.Index(text, "hook")
			if ci < 0 || hi < 0 || ci > hi {
				t.Fatalf("custom signal handler did not chain to default:\n%s", text)
			}
		}
		for _, p := range tempPaths(text) {
			if _, err := os.Stat(p); !os.IsNotExist(err) {
				t.Fatalf("%s: temp file %s not cleaned up on signal: %v", mode, p, err)
			}
		}
	}
}

// TestJarNativeLibraryExtractionArch verifies that jar native-library
// extraction selects the host architecture even when a foreign-architecture
// decoy is embedded first, loads the library and removes extracted temp files.
func TestJarNativeLibraryExtractionArch(t *testing.T) {
	need(t, "clang", "javac")
	jc := buildJC(t)
	tmp := t.TempDir()

	var hostArch, foreignArch, ext string
	switch runtime.GOARCH {
	case "amd64":
		hostArch, foreignArch = "x86_64", "aarch64"
	case "arm64":
		hostArch, foreignArch = "aarch64", "x86_64"
	default:
		t.Skipf("unsupported architecture %s", runtime.GOARCH)
	}
	var platform string
	compileArgs := []string{"-shared", "-fPIC"}
	ext = ".so"
	switch runtime.GOOS {
	case "linux":
		platform = "linux"
	case "darwin":
		platform = "macos"
		ext = ".dylib"
		compileArgs = []string{"-dynamiclib", "-fPIC"}
	default:
		t.Skipf("unsupported OS %s", runtime.GOOS)
	}

	cSrc := filepath.Join(tmp, "loadedge.c")
	if err := os.WriteFile(cSrc, []byte("int Java_LoadEdge_probe(void *env, void *cls) { (void)env; (void)cls; return 42; }\n"), 0o644); err != nil {
		t.Fatal(err)
	}
	lib := filepath.Join(tmp, "libjcedge"+ext)
	compileArgs = append(compileArgs, cSrc, "-o", lib)
	if r := run(t, tmp, "clang", compileArgs...); r.code != 0 {
		t.Fatalf("compile native library: %s", r.err)
	}
	libData, err := os.ReadFile(lib)
	if err != nil {
		t.Fatal(err)
	}

	jarPath := filepath.Join(tmp, "edge.jar")
	zf, err := os.Create(jarPath)
	if err != nil {
		t.Fatal(err)
	}
	zw := zip.NewWriter(zf)
	addEntry := func(name string, data []byte) {
		w, err := zw.Create(name)
		if err != nil {
			t.Fatal(err)
		}
		if _, err := w.Write(data); err != nil {
			t.Fatal(err)
		}
	}
	addEntry(fmt.Sprintf("%s-%s/libjcedge%s", platform, foreignArch, ext), []byte("not a native library"))
	addEntry(fmt.Sprintf("%s-%s/libjcedge%s", platform, hostArch, ext), libData)
	if err := zw.Close(); err != nil {
		t.Fatal(err)
	}
	if err := zf.Close(); err != nil {
		t.Fatal(err)
	}

	src := filepath.Join(tmp, "LoadEdge.java")
	if err := os.WriteFile(src, []byte(`public class LoadEdge {
    static native int probe();
    public static void main(String[] args) {
        System.setProperty("java.library.path", args[0]);
        System.loadLibrary("jcedge");
        System.out.println("probe=" + probe());
    }
}
`), 0o644); err != nil {
		t.Fatal(err)
	}
	bin := filepath.Join(tmp, "loaded")
	if r := run(t, "", jc, "build", "-release", "17", "-cp", jarPath, "-o", bin, src); r.code != 0 {
		t.Fatalf("jc build failed: %s", r.err)
	}

	work := t.TempDir()
	extractDir := t.TempDir()
	cmd := exec.Command(bin, work)
	cmd.Dir = work
	cmd.Env = append(os.Environ(), "TMPDIR="+extractDir)
	var out, errb bytes.Buffer
	cmd.Stdout = &out
	cmd.Stderr = &errb
	if err := cmd.Run(); err != nil {
		t.Fatalf("run failed: %v\nstdout=%s\nstderr=%s", err, out.String(), errb.String())
	}
	if out.String() != "probe=42\n" {
		t.Fatalf("stdout = %q, stderr = %q", out.String(), errb.String())
	}
	entries, err := os.ReadDir(extractDir)
	if err != nil {
		t.Fatal(err)
	}
	for _, ent := range entries {
		if strings.HasPrefix(ent.Name(), "jc-nativelib-") {
			t.Fatalf("extracted library temp file left behind: %s", ent.Name())
		}
	}
}
