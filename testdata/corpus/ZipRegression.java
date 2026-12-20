// ZipRegression.java covers Deflater/Inflater streaming and flush modes,
// DeflaterOutputStream constructors, GZIP sync flush, Manifest live entries,
// Attributes.Name hashing and ZipEntry timestamps.
import java.io.*;
import java.util.Map;
import java.util.zip.*;
import java.util.jar.*;

public class ZipRegression {
  static boolean eq(byte[] a, byte[] b) {
    if (a.length != b.length) return false;
    for (int i = 0; i < a.length; i++) if (a[i] != b[i]) return false;
    return true;
  }

  static byte[] readAll(InputStream in) throws Exception {
    ByteArrayOutputStream out = new ByteArrayOutputStream();
    byte[] b = new byte[257];
    int n;
    while ((n = in.read(b)) > 0) out.write(b, 0, n);
    return out.toByteArray();
  }

  public static void main(String[] args) throws Exception {
    byte[] big = new byte[50000];
    int seed = 1;
    for (int i = 0; i < big.length; i++) {
      seed = seed * 1103515245 + 12345;
      big[i] = (byte) ((seed >>> 16) & 15);
    }

    // Deflater streaming output before finish and SYNC_FLUSH.
    Deflater d = new Deflater();
    d.setInput(big);
    byte[] buf = new byte[256];
    int n1 = d.deflate(buf, 0, buf.length, Deflater.SYNC_FLUSH);
    ByteArrayOutputStream streamed = new ByteArrayOutputStream();
    streamed.write(buf, 0, n1);
    int n2 = d.deflate(buf);
    streamed.write(buf, 0, n2);
    d.finish();
    while (!d.finished()) {
      int n = d.deflate(buf);
      if (n > 0) streamed.write(buf, 0, n);
    }
    d.end();
    Inflater inf = new Inflater();
    inf.setInput(streamed.toByteArray());
    ByteArrayOutputStream back = new ByteArrayOutputStream();
    while (!inf.finished()) {
      int n = inf.inflate(buf);
      if (n > 0) back.write(buf, 0, n);
    }
    inf.end();
    System.out.println("stream=" + (n1 > 0) + "," + (n2 > 0) + "," + eq(big, back.toByteArray()));

    // Chunked Inflater input (13-byte chunks) and needsInput termination.
    Deflater packer = new Deflater();
    packer.setInput(big);
    packer.finish();
    ByteArrayOutputStream packedOut = new ByteArrayOutputStream();
    while (!packer.finished()) {
      int n = packer.deflate(buf);
      if (n > 0) packedOut.write(buf, 0, n);
    }
    packer.end();
    byte[] packed = packedOut.toByteArray();
    Inflater chunkInf = new Inflater();
    ByteArrayOutputStream chunkOut = new ByteArrayOutputStream();
    byte[] tmp = new byte[1000];
    for (int off = 0; off < packed.length; off += 13) {
      int len = Math.min(13, packed.length - off);
      byte[] chunk = new byte[len];
      System.arraycopy(packed, off, chunk, 0, len);
      chunkInf.setInput(chunk);
      while (!chunkInf.needsInput()) {
        int n = chunkInf.inflate(tmp);
        if (n > 0) chunkOut.write(tmp, 0, n);
      }
    }
    while (!chunkInf.finished()) {
      int n = chunkInf.inflate(tmp);
      if (n > 0) chunkOut.write(tmp, 0, n);
      else break;
    }
    System.out.println("chunked=" + eq(big, chunkOut.toByteArray()) + ","
        + chunkInf.finished() + "," + chunkInf.needsInput());
    chunkInf.end();

    // DeflaterOutputStream constructors (default, Deflater, Deflater+size).
    byte[] msg = "deflater output stream payload".getBytes("UTF-8");
    ByteArrayOutputStream dos1 = new ByteArrayOutputStream();
    DeflaterOutputStream out1 = new DeflaterOutputStream(dos1);
    out1.write(msg);
    out1.close();
    byte[] plain1 = readAll(new InflaterInputStream(new ByteArrayInputStream(dos1.toByteArray())));
    ByteArrayOutputStream dos2 = new ByteArrayOutputStream();
    Deflater rawDef = new Deflater(6, true);
    DeflaterOutputStream out2 = new DeflaterOutputStream(dos2, rawDef);
    out2.write(msg);
    out2.close();
    Inflater rawInf = new Inflater(true);
    rawInf.setInput(dos2.toByteArray());
    ByteArrayOutputStream plain2 = new ByteArrayOutputStream();
    while (!rawInf.finished()) {
      int n = rawInf.inflate(tmp);
      if (n > 0) plain2.write(tmp, 0, n);
    }
    rawInf.end();
    ByteArrayOutputStream dos3 = new ByteArrayOutputStream();
    DeflaterOutputStream out3 = new DeflaterOutputStream(dos3, new Deflater(), 128);
    out3.write(msg);
    out3.close();
    byte[] plain3 = readAll(new InflaterInputStream(new ByteArrayInputStream(dos3.toByteArray())));
    System.out.println("dos=" + eq(msg, plain1) + "," + eq(msg, plain2.toByteArray())
        + "," + eq(msg, plain3));

    // GZIPOutputStream syncFlush emits data on flush; write after finish throws.
    ByteArrayOutputStream gzBuf = new ByteArrayOutputStream();
    GZIPOutputStream gz = new GZIPOutputStream(gzBuf, true);
    gz.write("sync flush".getBytes("UTF-8"));
    gz.flush();
    boolean flushedBytes = gzBuf.size() > 0;
    gz.close();
    byte[] gunzipped = readAll(new GZIPInputStream(new ByteArrayInputStream(gzBuf.toByteArray())));
    ByteArrayOutputStream gz2Buf = new ByteArrayOutputStream();
    GZIPOutputStream gz2 = new GZIPOutputStream(gz2Buf);
    gz2.write("x".getBytes("UTF-8"));
    gz2.finish();
    boolean threw = false;
    try {
      gz2.write(2);
    } catch (IOException e) {
      threw = true;
    }
    System.out.println("gzip=" + flushedBytes + "," + new String(gunzipped, "UTF-8")
        + "," + threw);

    // Manifest.getEntries is a live view and Attributes.Name hashes uppercase.
    Manifest man = new Manifest();
    man.getMainAttributes().put(Attributes.Name.MANIFEST_VERSION, "1.0");
    Attributes entryAttrs = new Attributes();
    entryAttrs.putValue("X-Test", "yes");
    Map<String, Attributes> entries = man.getEntries();
    entries.put("a/b.txt", entryAttrs);
    ByteArrayOutputStream mb = new ByteArrayOutputStream();
    man.write(mb);
    Manifest readBack = new Manifest(new ByteArrayInputStream(mb.toByteArray()));
    Attributes got = readBack.getAttributes("a/b.txt");
    Attributes same = man.getAttributes("a/b.txt");
    System.out.println("manifest=" + (readBack.getEntries().containsKey("a/b.txt")) + ","
        + (got != null ? got.getValue("X-Test") : "null") + ","
        + (same != null ? same.getValue("X-Test") : "null"));
    System.out.println("nameHash=" + new Attributes.Name("Foo").hashCode());

    // ZipEntry timestamp round-trip.
    ByteArrayOutputStream zipBuf = new ByteArrayOutputStream();
    ZipOutputStream zos = new ZipOutputStream(zipBuf);
    ZipEntry ze = new ZipEntry("t.txt");
    ze.setTime(1000000000000L);
    zos.putNextEntry(ze);
    zos.write('a');
    zos.closeEntry();
    zos.close();
    ZipInputStream zis = new ZipInputStream(new ByteArrayInputStream(zipBuf.toByteArray()));
    ZipEntry readEntry = zis.getNextEntry();
    System.out.println("time=" + readEntry.getTime());
    zis.close();
    System.out.println("done");
  }
}
