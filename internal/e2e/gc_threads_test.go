package e2e

import (
	"os"
	"path/filepath"
	"testing"
)

// TestHttpServerTimerGCThreads stresses an HTTP server accept/connection
// thread and a Timer thread while the main thread forces collections, checking
// that both runtime-created pthreads remain GC-safe.
func TestHttpServerTimerGCThreads(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "GcThreads.java")
	if err := os.WriteFile(src, []byte(gcThreadsJava), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "21", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "GcThreads")
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "gcthreads")
	if r := run(t, "", jc, "build", "-release", "21", "-cp", classes, "-o", bin, src); r.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", r.err, r.out)
	}
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("binary failed: exit %d: %s", got.code, got.err)
	}
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s--- jc ---\n%s--- stderr ---\n%s",
			want.out, got.out, got.err)
	}
}

const gcThreadsJava = `
import com.sun.net.httpserver.*;
import java.io.*;
import java.net.*;
import java.util.*;

public class GcThreads {
  static volatile int ticks;

  static class Task extends TimerTask {
    public void run() {
      String s = "tick" + ticks + ":" + new Object().hashCode();
      ticks++;
      if (s.length() == 0) System.out.println("impossible");
    }
  }

  static String read(InputStream in) throws IOException {
    ByteArrayOutputStream out = new ByteArrayOutputStream();
    byte[] buf = new byte[64];
    int n;
    while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
    return new String(out.toByteArray(), "UTF-8");
  }

  public static void main(String[] args) throws Exception {
    Timer timer = new Timer(true);
    timer.schedule(new Task(), 10, 10);
    HttpServer server = HttpServer.create(new InetSocketAddress("127.0.0.1", 0), 0);
    server.createContext("/gc", new HttpHandler() {
      public void handle(HttpExchange ex) throws IOException {
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < 200; i++) {
          sb.append(i);
          new Object();
        }
        byte[] b = ("ok:" + (sb.length() > 0)).getBytes("UTF-8");
        ex.sendResponseHeaders(200, b.length);
        ex.getResponseBody().write(b);
        ex.close();
      }
    });
    server.start();
    int port = server.getAddress().getPort();
    boolean allOk = true;
    for (int r = 0; r < 6; r++) {
      HttpURLConnection c = (HttpURLConnection) new URL(
          "http://127.0.0.1:" + port + "/gc").openConnection();
      int code = c.getResponseCode();
      String body = read(c.getInputStream());
      c.disconnect();
      if (code != 200 || !"ok:true".equals(body)) allOk = false;
      System.gc();
      System.runFinalization();
    }
    long deadline = System.currentTimeMillis() + 5000;
    while (ticks < 3 && System.currentTimeMillis() < deadline) {
      Thread.sleep(10);
      System.gc();
    }
    timer.cancel();
    server.stop(0);
    System.out.println("http=" + allOk);
    System.out.println("ticks=" + (ticks >= 3));
  }
}
`
