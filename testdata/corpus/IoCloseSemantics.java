import java.io.*;
import java.util.*;

// IoCloseSemantics.java regression coverage for piped reader/writer close
// semantics and virtual close dispatch through wrapper streams.
public class IoCloseSemantics {
  interface Op { Object run() throws Exception; }

  static void probe(String label, Op op) {
    try {
      Object v = op.run();
      System.out.println(label + "=" + (v == null ? "ok" : String.valueOf(v)));
    } catch (Throwable t) {
      System.out.println(label + "=" + t.getClass().getName() + ":" + t.getMessage());
    }
  }

  static class FlagIn extends InputStream {
    boolean closed;
    public int read() { return -1; }
    public void close() throws IOException { closed = true; }
  }
  static class FlagOut extends OutputStream {
    boolean closed;
    public void write(int b) { }
    public void close() throws IOException { closed = true; }
  }
  static class FlagReader extends Reader {
    boolean closed;
    public int read(char[] b, int o, int l) { return -1; }
    public void close() throws IOException { closed = true; }
  }
  static class FlagWriter extends Writer {
    boolean closed;
    public void write(char[] b, int o, int l) { }
    public void flush() { }
    public void close() throws IOException { closed = true; }
  }
  static class TrackingIn extends FilterInputStream {
    boolean closed;
    TrackingIn(InputStream in) { super(in); }
    @Override public void close() throws IOException {
      closed = true;
      super.close();
    }
  }

  public static void main(String[] args) throws Exception {
    // Piped byte streams: closing the reader must discard buffered data and
    // reject later reads/writes with IOException.
    final PipedOutputStream bo1 = new PipedOutputStream();
    final PipedInputStream bi1 = new PipedInputStream(bo1);
    bi1.close();
    probe("bpw", () -> { bo1.write(1); return null; });
    probe("bpwclose", () -> { bo1.close(); return null; });

    final PipedOutputStream bo2 = new PipedOutputStream();
    final PipedInputStream bi2 = new PipedInputStream(bo2);
    bo2.write(65);
    bi2.close();
    probe("bpr", () -> bi2.read());
    probe("bparr", () -> bi2.read(new byte[2], 0, 2));
    probe("bpavail", () -> bi2.available());
    probe("bprclose2", () -> { bi2.close(); return null; });

    final PipedOutputStream bo3 = new PipedOutputStream();
    final PipedInputStream bi3 = new PipedInputStream(bo3);
    bo3.write(66);
    bo3.close();
    probe("bpnormal", () -> bi3.read() + "," + bi3.read());
    bi3.close();

    final PipedInputStream bi4 = new PipedInputStream();
    probe("bpunconn", () -> bi4.read());
    bi4.close();
    probe("bpunconnclosed", () -> bi4.read());

    // Piped character streams: same reader-close rules, including ready/flush.
    final PipedWriter cw1 = new PipedWriter();
    final PipedReader cr1 = new PipedReader(cw1);
    cr1.close();
    probe("cpw", () -> { cw1.write(1); return null; });
    probe("cpflush", () -> { cw1.flush(); return null; });
    probe("cpwclose", () -> { cw1.close(); return null; });

    final PipedWriter cw2 = new PipedWriter();
    final PipedReader cr2 = new PipedReader(cw2);
    cw2.write(67);
    cr2.close();
    probe("cpr", () -> cr2.read());
    probe("cparr", () -> cr2.read(new char[2], 0, 2));
    probe("cprready", () -> cr2.ready());

    final PipedWriter cw3 = new PipedWriter();
    final PipedReader cr3 = new PipedReader(cw3);
    cw3.write('D');
    cw3.close();
    probe("cpnormal", () -> (char) cr3.read() + "," + cr3.read());
    cr3.close();

    // Wrapper stream close must dispatch overridden close() on the wrapped
    // object across filter, buffer, sequence, data and character wrappers.
    final FlagIn fi1 = new FlagIn();
    new FilterInputStream(fi1) {}.close();
    System.out.println("filterIn=" + fi1.closed);

    final FlagIn fi2 = new FlagIn();
    new PushbackInputStream(fi2).close();
    System.out.println("pushbackIn=" + fi2.closed);

    final FlagIn fi3 = new FlagIn();
    new BufferedInputStream(fi3).close();
    System.out.println("bufferedIn=" + fi3.closed);

    final FlagIn fi4 = new FlagIn();
    new DataInputStream(fi4).close();
    System.out.println("dataIn=" + fi4.closed);

    final FlagIn fi5 = new FlagIn();
    new InputStreamReader(fi5).close();
    System.out.println("isrIn=" + fi5.closed);

    final FlagIn sa = new FlagIn();
    final FlagIn sb = new FlagIn();
    new SequenceInputStream(sa, sb).close();
    System.out.println("seqIn=" + sa.closed + ":" + sb.closed);

    final FlagIn e1 = new FlagIn();
    final FlagIn e2 = new FlagIn();
    final FlagIn e3 = new FlagIn();
    final FlagIn[] seqParts = {e1, e2, e3};
    Enumeration<InputStream> seqEnum = new Enumeration<InputStream>() {
      int i = 0;
      public boolean hasMoreElements() { return i < seqParts.length; }
      public InputStream nextElement() { return seqParts[i++]; }
    };
    new SequenceInputStream(seqEnum).close();
    System.out.println("seqEnumIn=" + e1.closed + ":" + e2.closed + ":" + e3.closed);

    final FlagIn baseIn = new FlagIn();
    final TrackingIn tracking = new TrackingIn(baseIn);
    new FilterInputStream(tracking) {}.close();
    System.out.println("trackingIn=" + tracking.closed + ":" + baseIn.closed);

    final FlagOut fo1 = new FlagOut();
    new FilterOutputStream(fo1) {}.close();
    System.out.println("filterOut=" + fo1.closed);

    final FlagOut fo2 = new FlagOut();
    new BufferedOutputStream(fo2).close();
    System.out.println("bufferedOut=" + fo2.closed);

    final FlagOut fo3 = new FlagOut();
    new DataOutputStream(fo3).close();
    System.out.println("dataOut=" + fo3.closed);

    final FlagOut fo4 = new FlagOut();
    new PrintStream(fo4).close();
    System.out.println("printStreamOut=" + fo4.closed);

    final FlagOut fo5 = new FlagOut();
    new OutputStreamWriter(fo5).close();
    System.out.println("oswOut=" + fo5.closed);

    final FlagReader fr1 = new FlagReader();
    new FilterReader(fr1) {}.close();
    System.out.println("filterReader=" + fr1.closed);

    final FlagReader fr2 = new FlagReader();
    new BufferedReader(fr2).close();
    System.out.println("bufferedReader=" + fr2.closed);

    final FlagReader fr3 = new FlagReader();
    new PushbackReader(fr3).close();
    System.out.println("pushbackReader=" + fr3.closed);

    final FlagReader fr4 = new FlagReader();
    new LineNumberReader(fr4).close();
    System.out.println("lineReader=" + fr4.closed);

    final FlagWriter fw1 = new FlagWriter();
    new FilterWriter(fw1) {}.close();
    System.out.println("filterWriter=" + fw1.closed);

    final FlagWriter fw2 = new FlagWriter();
    new BufferedWriter(fw2).close();
    System.out.println("bufferedWriter=" + fw2.closed);

    final FlagWriter fw3 = new FlagWriter();
    new PrintWriter(fw3).close();
    System.out.println("printWriter=" + fw3.closed);
  }
}
