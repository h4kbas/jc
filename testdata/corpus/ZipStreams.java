// ZipStreams.java covers Deflater/Inflater round trips (our Deflater emits
// stored blocks, the Inflater decodes fixed/dynamic Huffman streams),
// InflaterInputStream and GZIPInputStream over bundled .bin resources.
import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.util.Arrays;
import java.util.zip.Deflater;
import java.util.zip.GZIPInputStream;
import java.util.zip.Inflater;
import java.util.zip.InflaterInputStream;

public class ZipStreams {
  public static void main(String[] a) throws Exception {
    try { run(); } catch (Throwable t) { System.out.println("ERR " + t + " at " + (t.getStackTrace().length > 0 ? t.getStackTrace()[0].toString() : "?")); }
  }

  static void run() throws Exception {
    byte[] data = "jc compression round trip 0123456789 jc jc jc".getBytes("UTF-8");
    Deflater def = new Deflater(6);
    def.setInput(data);
    def.finish();
    ByteArrayOutputStream out = new ByteArrayOutputStream();
    byte[] buf = new byte[16];
    while (!def.finished()) {
      int n = def.deflate(buf);
      out.write(buf, 0, n);
    }
    def.end();
    byte[] packed = out.toByteArray();
    System.out.println("packed=" + (packed.length > 0) + " totalOut=" + 0);

    Inflater inf = new Inflater();
    inf.setInput(packed);
    byte[] back = new byte[256];
    int n = inf.inflate(back);
    System.out.println("roundtrip=" + new String(back, 0, n, "UTF-8") + " finished=" + inf.finished()
        + " remaining=" + inf.getRemaining());
    inf.end();

    InputStream z = ZipStreams.class.getResourceAsStream("/deflated.bin");
    byte[] zdata = readAll(z);
    System.out.println("zdata=" + zdata.length + " buf=" + buf.length);
    Inflater inf2 = new Inflater();
    inf2.setInput(zdata);
    ByteArrayOutputStream zout = new ByteArrayOutputStream();
    while (!inf2.finished()) {
      int got = inf2.inflate(buf);
      zout.write(buf, 0, got);
    }
    inf2.end();
    String text = new String(zout.toByteArray(), "UTF-8");
    System.out.println("deflatedLen=" + text.length() + " first=" + text.substring(0, 44));
    System.out.println("secondLine=" + text.substring(text.indexOf("Second")));

    InputStream zs = ZipStreams.class.getResourceAsStream("/deflated.bin");
    InputStream is = new InflaterInputStream(zs);
    System.out.println("stream=" + new String(readAll(is), "UTF-8").length());
    is.close();

    InputStream gz = ZipStreams.class.getResourceAsStream("/gzip.bin");
    InputStream gis = new GZIPInputStream(gz);
    String gtext = new String(readAll(gis), "UTF-8");
    gis.close();
    System.out.println("gzip=" + gtext.substring(0, 19) + "," + gtext.length());

    System.out.println("done");
  }

  static byte[] readAll(InputStream in) throws Exception {
    ByteArrayOutputStream out = new ByteArrayOutputStream();
    byte[] b = new byte[64];
    int n;
    while ((n = in.read(b)) > 0) out.write(b, 0, n);
    return out.toByteArray();
  }
}
