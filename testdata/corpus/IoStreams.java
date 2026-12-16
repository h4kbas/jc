import java.io.*;
import java.util.*;

// IoStreams.java covers W3 java.io breadth: filter streams, pushback, sequence,
// piped streams, LineNumberReader, StreamTokenizer, FileDescriptor, and the
// complete PrintStream/PrintWriter/Reader/Writer APIs.
public class IoStreams {
  static class CountingIn extends FilterInputStream {
    int count = 0;
    CountingIn(InputStream in) { super(in); }
    @Override public int read() throws IOException {
      int c = super.read();
      if (c >= 0) count++;
      return c;
    }
  }
  static class UpperOut extends FilterOutputStream {
    int count = 0;
    UpperOut(OutputStream out) { super(out); }
    @Override public void write(int b) throws IOException {
      count++;
      if (b >= 'a' && b <= 'z') b = b - 'a' + 'A';
      super.write(b);
    }
  }
  static class TransformReader extends FilterReader {
    TransformReader(Reader in) { super(in); }
  }
  static class PrefixWriter extends FilterWriter {
    PrefixWriter(Writer out) { super(out); }
    @Override public void write(int c) throws IOException { super.write(c); }
  }

  public static void main(String[] args) throws Exception {
    // Filter streams over memory/file streams.
    CountingIn ci = new CountingIn(new ByteArrayInputStream("hello".getBytes("UTF-8")));
    byte[] buf = new byte[8];
    int n = ci.read(buf);
    System.out.println("fin=" + n + ":" + new String(buf, 0, n, "UTF-8") + ":" + ci.count + ":" + ci.markSupported());
    ci.close();

    ByteArrayOutputStream bo = new ByteArrayOutputStream();
    FilterOutputStream fo = new UpperOut(bo);
    fo.write('a');
    fo.write("bc".getBytes("UTF-8"));
    fo.flush();
    fo.close();
    System.out.println("fout=" + bo.toString("UTF-8"));

    TransformReader tr = new TransformReader(new StringReader("reader"));
    char[] cbuf = new char[6];
    int rn = tr.read(cbuf);
    System.out.println("fr=" + rn + ":" + new String(cbuf) + ":" + tr.markSupported());
    tr.close();

    StringWriter sw0 = new StringWriter();
    FilterWriter fw = new PrefixWriter(sw0);
    fw.write('x');
    fw.write("yz".toCharArray());
    fw.write("12", 0, 1);
    fw.flush();
    fw.close();
    System.out.println("fw=" + sw0.toString());

    // PushbackInputStream / PushbackReader.
    PushbackInputStream pbi = new PushbackInputStream(
        new ByteArrayInputStream("abcdef".getBytes("UTF-8")), 8);
    int pb1 = pbi.read();
    int pb2 = pbi.read();
    pbi.unread(pb2);
    pbi.unread(pb1);
    pbi.unread("XY".getBytes("UTF-8"));
    byte[] pbuf = new byte[6];
    int pn = pbi.read(pbuf);
    System.out.println("pbi=" + new String(pbuf, 0, pn, "UTF-8") + ":" + pbi.read()
        + ":" + pbi.available() + ":" + pbi.markSupported());
    pbi.close();

    PushbackReader pbr = new PushbackReader(new StringReader("hello world"), 6);
    int pbr1 = pbr.read();
    int pbr2 = pbr.read();
    pbr.unread(pbr2);
    pbr.unread(pbr1);
    char[] pchars = new char[4];
    int prn = pbr.read(pchars);
    System.out.println("pbr=" + new String(pchars, 0, prn) + ":" + (char) pbr.read()
        + ":" + pbr.ready() + ":" + pbr.markSupported());
    pbr.close();

    // SequenceInputStream with two streams and an Enumeration.
    SequenceInputStream seq = new SequenceInputStream(
        new ByteArrayInputStream("ab".getBytes("UTF-8")),
        new ByteArrayInputStream("cd".getBytes("UTF-8")));
    byte[] sbuf = new byte[4];
    int sn = seq.read(sbuf);
    System.out.println("seq=" + sn + ":" + new String(sbuf, 0, sn, "UTF-8")
        + ":" + seq.read());
    seq.close();

    final InputStream[] parts = {
        new ByteArrayInputStream("one".getBytes("UTF-8")),
        new ByteArrayInputStream("two".getBytes("UTF-8"))
    };
    Enumeration<InputStream> en = new Enumeration<InputStream>() {
      int i = 0;
      public boolean hasMoreElements() { return i < parts.length; }
      public InputStream nextElement() { return parts[i++]; }
    };
    SequenceInputStream se = new SequenceInputStream(en);
    byte[] ebuf = new byte[6];
    int enN = 0;
    while (enN < ebuf.length) {
      int got = se.read(ebuf, enN, ebuf.length - enN);
      if (got < 0) break;
      enN += got;
    }
    System.out.println("seqe=" + enN + ":" + new String(ebuf, 0, enN, "UTF-8"));
    se.close();

    // LineNumberReader and StreamTokenizer.
    LineNumberReader lnr = new LineNumberReader(new StringReader("a\nb\r\nc"));
    StringBuilder linesOut = new StringBuilder();
    String line;
    while ((line = lnr.readLine()) != null) {
      linesOut.append(line).append('@').append(lnr.getLineNumber()).append(';');
    }
    lnr.setLineNumber(7);
    System.out.println("lnr=" + linesOut + ":" + lnr.getLineNumber() + ":" + lnr.read());
    lnr.close();

    StreamTokenizer st = new StreamTokenizer(
        new StringReader("foo 12.5\n-bar 'q u' // c\n/*x*/ end"));
    StringBuilder tok = new StringBuilder();
    int tt;
    while ((tt = st.nextToken()) != StreamTokenizer.TT_EOF) {
      if (tt == StreamTokenizer.TT_WORD) tok.append("W(").append(st.sval).append(')');
      else if (tt == StreamTokenizer.TT_NUMBER) tok.append("N(").append(st.nval).append(')');
      else tok.append("C(").append((char) tt).append(')');
      tok.append(';');
    }
    System.out.println("st=" + tok + ":" + st.lineno() + ":" + st.ttype);
    StreamTokenizer st2 = new StreamTokenizer(new StringReader("a\nb\nc"));
    st2.eolIsSignificant(true);
    int t1 = st2.nextToken();
    int t2 = st2.nextToken();
    int t3 = st2.nextToken();
    System.out.println("st2=" + t1 + "," + t2 + "," + t3 + ":" + st2.lineno());
    StreamTokenizer st3 = new StreamTokenizer(
        new ByteArrayInputStream("AbC #note\n42".getBytes("UTF-8")));
    st3.lowerCaseMode(true);
    st3.commentChar('#');
    st3.slashSlashComments(true);
    int t4 = st3.nextToken();
    String w4 = st3.sval;
    int t5 = st3.nextToken();
    double n5 = st3.nval;
    st3.pushBack();
    int t6 = st3.nextToken();
    System.out.println("st3=" + t4 + ":" + w4 + ":" + t5 + ":" + n5 + ":" + t6 + ":" + st3.toString());

    // FileDescriptor and descriptor-based streams.
    System.out.println("fd=" + FileDescriptor.out.valid() + ":" + new FileDescriptor().valid());
    File f = new File("io-streams.bin");
    FileOutputStream fos = new FileOutputStream(f);
    fos.write("descriptor".getBytes("UTF-8"));
    FileDescriptor fd = fos.getFD();
    FileOutputStream fos2 = new FileOutputStream(fd);
    fos2.write("!".getBytes("UTF-8"));
    fos2.close();
    fos.close();
    System.out.println("getfd=" + fd.valid());
    FileInputStream fis = new FileInputStream(f);
    FileDescriptor readFd = fis.getFD();
    byte[] fbuf = new byte[20];
    int fn = fis.read(fbuf);
    fis.close();
    System.out.println("fdio=" + new String(fbuf, 0, fn, "UTF-8") + ":" + readFd.valid());
    FileWriter fdw = new FileWriter(f);
    fdw.write("fw");
    fdw.close();
    FileReader fdr = new FileReader(f);
    char[] fcb = new char[8];
    int fcn = fdr.read(fcb);
    fdr.close();
    System.out.println("fdfw=" + new String(fcb, 0, fcn));
    f.delete();

    // Complete PrintStream / PrintWriter APIs.
    ByteArrayOutputStream psb = new ByteArrayOutputStream();
    PrintStream ps = new PrintStream(psb, true, "UTF-8");
    char[] pc = {'x', 'y'};
    ps.print(pc);
    ps.print(' ');
    ps.println(pc);
    ps.append("ab").append("01234", 1, 3).append('Z');
    ps.printf(Locale.ROOT, "|%d|", 7);
    ps.write('!');
    ps.write(new byte[]{'?'});
    ps.println();
    ps.flush();
    System.out.println("ps=" + psb.toString("UTF-8").replace("\n", "\\n") + ":" + ps.checkError());
    ps.close();

    ByteArrayOutputStream pwb = new ByteArrayOutputStream();
    PrintWriter pw = new PrintWriter(new OutputStreamWriter(pwb, "UTF-8"), true);
    pw.print(pc);
    pw.println();
    pw.write("hi");
    pw.write("there", 1, 3);
    pw.write(pc);
    pw.append("++").append("wxyz", 2, 4).append('!');
    pw.printf(Locale.ROOT, "%s=%d", "n", 3);
    pw.println();
    pw.flush();
    System.out.println("pw=" + pwb.toString("UTF-8").replace("\n", "\\n") + ":" + pw.checkError());
    pw.close();

    // Readers and writers: mark/reset, lines, encoding, StringWriter buffer.
    BufferedReader br = new BufferedReader(new StringReader("l1\nl2\r\nl3"));
    System.out.println("lines=" + br.lines().toArray().length + ":" + br.ready());
    br.close();
    BufferedReader bmr = new BufferedReader(new StringReader("abcdef"));
    bmr.read();
    bmr.read();
    bmr.mark(10);
    bmr.read();
    bmr.read();
    bmr.reset();
    System.out.println("bmark=" + (char) bmr.read() + (char) bmr.read() + ":" + bmr.markSupported());
    bmr.close();

    InputStreamReader isr = new InputStreamReader(
        new ByteArrayInputStream("héllo".getBytes("UTF-8")));
    System.out.println("isr=" + (char) isr.read() + (char) isr.read() + ":"
        + isr.getEncoding() + ":" + isr.markSupported());
    isr.close();
    ByteArrayOutputStream osb = new ByteArrayOutputStream();
    OutputStreamWriter osw = new OutputStreamWriter(osb, "UTF-8");
    osw.write("hé");
    osw.append('!');
    osw.flush();
    System.out.println("osw=" + osb.toString("UTF-8") + ":" + osw.getEncoding());
    osw.close();
    System.out.println("oswClosed=" + osw.getEncoding());

    StringReader sr = new StringReader("abc");
    sr.mark(2);
    sr.read();
    sr.read();
    sr.reset();
    System.out.println("sr=" + (char) sr.read() + ":" + sr.ready() + ":" + sr.markSupported());
    sr.close();
    StringWriter sw = new StringWriter();
    sw.write('A');
    sw.write("BC");
    sw.write("DEF", 1, 2);
    sw.append("gh").append("ijk", 1, 2).append('!');
    System.out.println("sw=" + sw.toString() + ":" + sw.getBuffer().toString());
    sw.close();

    // Buffered input/output mark, reset and newLine.
    BufferedInputStream bis = new BufferedInputStream(
        new ByteArrayInputStream("abcdef".getBytes("UTF-8")));
    bis.read();
    bis.mark(10);
    bis.read();
    bis.read();
    bis.reset();
    System.out.println("bis=" + (char) bis.read() + ":" + bis.markSupported());
    bis.close();
    ByteArrayOutputStream bbos = new ByteArrayOutputStream();
    BufferedWriter bw = new BufferedWriter(new OutputStreamWriter(bbos, "UTF-8"));
    bw.write("x");
    bw.newLine();
    bw.write("y");
    bw.close();
    System.out.println("bw=" + bbos.toString("UTF-8").replace("\n", "\\n"));

    // Piped byte and character streams across threads.
    final PipedOutputStream po = new PipedOutputStream();
    final PipedInputStream pi = new PipedInputStream(po, 16);
    Thread bt = new Thread(new Runnable() {
      public void run() {
        try {
          po.write("pipe bytes".getBytes("UTF-8"));
          po.close();
        } catch (Exception e) {
        }
      }
    });
    bt.start();
    ByteArrayOutputStream pipeBytes = new ByteArrayOutputStream();
    int pc1;
    while ((pc1 = pi.read()) != -1) pipeBytes.write(pc1);
    bt.join();
    pi.close();
    System.out.println("pipeb=" + pipeBytes.toString("UTF-8"));

    final PipedWriter pw2 = new PipedWriter();
    final PipedReader pr2 = new PipedReader(pw2);
    Thread ct = new Thread(new Runnable() {
      public void run() {
        try {
          pw2.write("pipe chars");
          pw2.close();
        } catch (Exception e) {
        }
      }
    });
    ct.start();
    StringBuilder pipeChars = new StringBuilder();
    int pc2;
    while ((pc2 = pr2.read()) != -1) pipeChars.append((char) pc2);
    ct.join();
    pr2.close();
    System.out.println("pipec=" + pipeChars.toString());
  }
}
