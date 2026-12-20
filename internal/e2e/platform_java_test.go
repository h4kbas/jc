package e2e

import (
	"os"
	"path/filepath"
	"runtime"
	"strings"
	"testing"
)

// TestPlatformJavaAPIs exercises sun.misc.Signal, java.util.Timer,
// FileChannel.map/MappedByteBuffer and FileChannel.lock/FileLock.
func TestPlatformJavaAPIs(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "PlatformAPIs.java")
	code := `import java.io.*;
import java.nio.*;
import java.nio.channels.*;
import java.util.*;
import sun.misc.Signal;
import sun.misc.SignalHandler;

public class PlatformAPIs {
    static volatile int ticks;
    static volatile String signalSeen = "";
    static class Task extends TimerTask { public void run() { ticks++; } }
    public static void main(String[] args) throws Exception {
        String path = args[0];
        File f = new File(path);
        if (f.exists()) f.delete();
        RandomAccessFile raf = new RandomAccessFile(f, "rw");
        FileChannel ch = raf.getChannel();
        FileLock lock = ch.tryLock();
        System.out.println("lock=" + (lock != null) + ":" + lock.isValid() + ":" + lock.isShared() + ":" + lock.position() + ":" + (lock.size() == Long.MAX_VALUE));
        RandomAccessFile raf2 = new RandomAccessFile(f, "rw");
        FileChannel ch2 = raf2.getChannel();
        String overlap = "no";
        try { ch2.tryLock(); } catch (OverlappingFileLockException e) { overlap = "yes"; }
        System.out.println("overlap=" + overlap);
        lock.release();
        System.out.println("released=" + !lock.isValid());
        FileLock l2 = ch2.tryLock();
        System.out.println("relock=" + (l2 != null));
        l2.release();

        ch.write(ByteBuffer.wrap("hello".getBytes("UTF-8")));
        ch.force(true);
        MappedByteBuffer mb = ch.map(FileChannel.MapMode.READ_WRITE, 0, 5);
        System.out.println("mapped=" + (char)mb.get(0) + (char)mb.get(1) + ":" + mb.capacity() + ":" + mb.isReadOnly());
        mb.putInt(0, 0x48656c6c);
        mb.force();
        byte[] b = new byte[5];
        raf.seek(0);
        raf.readFully(b);
        System.out.println("after=" + new String(b, "UTF-8"));
        MappedByteBuffer ro = ch.map(FileChannel.MapMode.READ_ONLY, 0, 5);
        String roput = "no";
        try { ro.put(0, (byte)'x'); } catch (ReadOnlyBufferException e) { roput = "yes"; }
        System.out.println("ro=" + ro.isReadOnly() + ":" + roput);
        ch.close();
        raf2.close();
        raf.close();

        Timer timer = new Timer(true);
        timer.schedule(new Task(), 20, 20);
        long deadline = System.currentTimeMillis() + 5000;
        while (ticks < 2 && System.currentTimeMillis() < deadline) Thread.sleep(10);
        timer.cancel();
        System.out.println("ticks=" + (ticks >= 2));

        final Signal sig = new Signal("USR1");
        SignalHandler prev = Signal.handle(sig, new SignalHandler() {
            public void handle(Signal s) { signalSeen = s.getName() + ":" + s.getNumber(); }
        });
        Signal.raise(sig);
        Thread.sleep(20);
        System.out.println("signal=" + sig.getName() + ":" + sig.toString() + ":" + (prev == SignalHandler.SIG_DFL) + ":" + signalSeen);
        Signal.handle(sig, SignalHandler.SIG_IGN);
        Signal.raise(sig);
        Thread.sleep(20);
        System.out.println("ignored=" + signalSeen);
        Signal.handle(sig, SignalHandler.SIG_DFL);
    }
}`
	if runtime.GOOS == "windows" {
		// sun.misc.Signal and SIGUSR1 are POSIX-only in this harness.
		start := strings.Index(code, "        final Signal sig")
		end := strings.Index(code, "        Signal.handle(sig, SignalHandler.SIG_DFL);")
		if start > 0 && end > start {
			end += len("        Signal.handle(sig, SignalHandler.SIG_DFL);")
			code = code[:start] + code[end:]
		}
		code = strings.Replace(code, "import sun.misc.Signal;\nimport sun.misc.SignalHandler;\n", "", 1)
	}
	if err := os.WriteFile(src, []byte(code), 0o644); err != nil {
		t.Fatal(err)
	}
	bin := filepath.Join(tmp, "platformapis")
	built := run(t, "", jc, "build", "-release", "21", "-o", bin, src)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s", built.err)
	}
	data := filepath.Join(tmp, "data.bin")
	got := run(t, "", bin, data)
	if got.code != 0 {
		t.Fatalf("binary failed: code=%d stderr=%s", got.code, got.err)
	}
	lines := strings.Split(strings.TrimRight(got.out, "\n"), "\n")
	want := []string{
		"lock=true:true:false:0:true",
		"overlap=yes",
		"released=true",
		"relock=true",
		"mapped=he:5:false",
		"after=Hello",
		"ro=true:yes",
		"ticks=true",
	}
	if len(lines) < len(want) {
		t.Fatalf("short output:\n%s", got.out)
	}
	for i, w := range want {
		if lines[i] != w {
			t.Fatalf("line %d = %q, want %q\nfull:\n%s", i, lines[i], w, got.out)
		}
	}
	if runtime.GOOS != "windows" {
		if len(lines) < 10 {
			t.Fatalf("missing signal output:\n%s", got.out)
		}
		if !strings.HasPrefix(lines[8], "signal=USR1:SIGUSR1:true:USR1:") {
			t.Fatalf("signal line = %q", lines[8])
		}
		numsuffix := strings.TrimPrefix(lines[8], "signal=USR1:SIGUSR1:true:")
		if lines[9] != "ignored="+numsuffix {
			t.Fatalf("ignored line = %q, want %q", lines[9], "ignored="+numsuffix)
		}
	}
}
