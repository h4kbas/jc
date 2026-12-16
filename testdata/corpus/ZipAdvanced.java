// ZipAdvanced.java covers real Deflater levels/strategies/dictionaries,
// GZIPOutputStream, Checked streams, deflated ZipOutputStream and Jar streams.
import java.io.*;
import java.util.zip.*;
import java.util.jar.*;

public class ZipAdvanced {
  static boolean eq(byte[] a, byte[] b) {
    if (a.length != b.length) return false;
    for (int i = 0; i < a.length; i++) if (a[i] != b[i]) return false;
    return true;
  }

  static byte[] readAll(InputStream in) throws Exception {
    ByteArrayOutputStream out = new ByteArrayOutputStream();
    byte[] b = new byte[97];
    int n;
    while ((n = in.read(b)) > 0) out.write(b, 0, n);
    return out.toByteArray();
  }

  static byte[] deflate(byte[] data, int level, int strategy, byte[] dict, boolean nowrap) throws Exception {
    Deflater d = new Deflater(level, nowrap);
    if (dict != null) d.setDictionary(dict);
    d.setStrategy(strategy);
    d.setInput(data);
    d.finish();
    ByteArrayOutputStream out = new ByteArrayOutputStream();
    byte[] buf = new byte[37];
    while (!d.finished()) {
      int n = d.deflate(buf);
      if (n > 0) out.write(buf, 0, n);
    }
    if (d.getTotalIn() != data.length) throw new RuntimeException("totalIn");
    if (d.getTotalOut() != out.size()) throw new RuntimeException("totalOut");
    d.end();
    return out.toByteArray();
  }

  static byte[] inflate(byte[] packed, boolean nowrap, byte[] dict) throws Exception {
    Inflater inf = new Inflater(nowrap);
    if (dict != null && nowrap) inf.setDictionary(dict);
    inf.setInput(packed);
    ByteArrayOutputStream out = new ByteArrayOutputStream();
    byte[] buf = new byte[53];
    while (!inf.finished()) {
      int n = inf.inflate(buf);
      if (n > 0) out.write(buf, 0, n);
      if (inf.needsDictionary()) inf.setDictionary(dict);
    }
    inf.end();
    return out.toByteArray();
  }

  public static void main(String[] args) throws Exception {
    byte[] big = new byte[24000];
    int seed = 12345;
    for (int i = 0; i < big.length; i++) {
      seed = seed * 1103515245 + 12345;
      int r = (seed >>> 16) & 7;
      big[i] = (byte) (r < 5 ? ('a' + (i / 40) % 26) : (seed & 255));
    }
    byte[] l0 = deflate(big, 0, Deflater.DEFAULT_STRATEGY, null, false);
    byte[] l1 = deflate(big, 1, Deflater.DEFAULT_STRATEGY, null, false);
    byte[] l9 = deflate(big, 9, Deflater.DEFAULT_STRATEGY, null, false);
    System.out.println("levels=" + (l0.length > big.length) + "," + (l1.length < big.length)
        + "," + (l9.length < big.length) + "," + (l9.length <= l1.length));
    System.out.println("roundtrip=" + eq(big, inflate(l9, false, null))
        + "," + eq(big, inflate(deflate(big, 5, Deflater.FILTERED, null, false), false, null))
        + "," + eq(big, inflate(deflate(big, 6, Deflater.HUFFMAN_ONLY, null, false), false, null)));

    Adler32 ad = new Adler32();
    ad.update(big);
    Deflater adz = new Deflater(6);
    adz.setInput(big);
    adz.finish();
    byte[] abuf = new byte[100];
    while (!adz.finished()) adz.deflate(abuf);
    System.out.println("adler=" + (adz.getAdler() == (int) ad.getValue()));
    adz.end();

    byte[] dict = "the quick brown fox jumps over the lazy dog".getBytes("UTF-8");
    byte[] msg = "the quick brown fox jumps over the lazy dog again and again".getBytes("UTF-8");
    byte[] rawDict = deflate(msg, 9, Deflater.DEFAULT_STRATEGY, dict, true);
    System.out.println("dictRaw=" + eq(msg, inflate(rawDict, true, dict)));
    byte[] zlibDict = deflate(msg, 6, Deflater.DEFAULT_STRATEGY, dict, false);
    System.out.println("dictZlib=" + eq(msg, inflate(zlibDict, false, dict)));

    // Streaming setInput/deflate before finish.
    Deflater streamDef = new Deflater(6);
    ByteArrayOutputStream streamed = new ByteArrayOutputStream();
    byte[] tmp = new byte[64];
    for (int off = 0; off < msg.length; off += 7) {
      int len = Math.min(7, msg.length - off);
      byte[] chunk = new byte[len];
      System.arraycopy(msg, off, chunk, 0, len);
      streamDef.setInput(chunk);
      while (!streamDef.needsInput()) {
        int n = streamDef.deflate(tmp);
        if (n > 0) streamed.write(tmp, 0, n);
      }
    }
    streamDef.finish();
    while (!streamDef.finished()) {
      int n = streamDef.deflate(tmp);
      if (n > 0) streamed.write(tmp, 0, n);
    }
    streamDef.end();
    System.out.println("stream=" + eq(msg, inflate(streamed.toByteArray(), false, null)));

    ByteArrayOutputStream gzBuf = new ByteArrayOutputStream();
    GZIPOutputStream gz = new GZIPOutputStream(gzBuf, 256);
    gz.write(big, 0, big.length);
    gz.finish();
    gz.close();
    byte[] gzBytes = gzBuf.toByteArray();
    GZIPInputStream gis = new GZIPInputStream(new ByteArrayInputStream(gzBytes));
    System.out.println("gzip=" + eq(big, readAll(gis)) + "," + ((gzBytes[0] & 255) == 31 && (gzBytes[1] & 255) == 139));
    gis.close();

    ByteArrayOutputStream gz2Buf = new ByteArrayOutputStream();
    GZIPOutputStream gz2 = new GZIPOutputStream(gz2Buf, true);
    gz2.write("hello ".getBytes("UTF-8"));
    gz2.close();
    ByteArrayOutputStream joined = new ByteArrayOutputStream();
    joined.write(gzBytes);
    joined.write(gz2Buf.toByteArray());
    GZIPInputStream multi = new GZIPInputStream(new ByteArrayInputStream(joined.toByteArray()));
    byte[] multiOut = readAll(multi);
    System.out.println("gzipMulti=" + new String(multiOut, multiOut.length - 6, 6, "UTF-8"));
    multi.close();

    ByteArrayOutputStream checkedOut = new ByteArrayOutputStream();
    CheckedOutputStream cos = new CheckedOutputStream(checkedOut, new CRC32());
    cos.write(big);
    cos.close();
    CheckedInputStream cis = new CheckedInputStream(new ByteArrayInputStream(checkedOut.toByteArray()), new CRC32());
    byte[] first = new byte[5];
    cis.read(first);
    cis.skip(10);
    byte[] rest = readAll(cis);
    long crc = cis.getChecksum().getValue();
    CRC32 wantCrc = new CRC32();
    wantCrc.update(big);
    System.out.println("checked=" + (first.length == 5) + "," + (rest.length == big.length - 15)
        + "," + (crc == wantCrc.getValue()));
    cis.close();

    ByteArrayOutputStream zBuf = new ByteArrayOutputStream();
    ZipOutputStream zos = new ZipOutputStream(zBuf);
    zos.setLevel(9);
    zos.putNextEntry(new ZipEntry("big.bin"));
    zos.write(big);
    zos.closeEntry();
    ZipEntry stored = new ZipEntry("stored.bin");
    stored.setMethod(ZipEntry.STORED);
    stored.setSize(msg.length);
    stored.setCrc(crcOf(msg));
    zos.putNextEntry(stored);
    zos.write(msg);
    zos.closeEntry();
    zos.close();
    ZipInputStream zis = new ZipInputStream(new ByteArrayInputStream(zBuf.toByteArray()));
    ZipEntry e1 = zis.getNextEntry();
    byte[] z1 = readAll(zis);
    ZipEntry e2 = zis.getNextEntry();
    byte[] z2 = readAll(zis);
    System.out.println("zip=" + eq(big, z1) + "," + eq(msg, z2) + "," + e1.getMethod()
        + "," + e2.getMethod() + "," + (e1.getCompressedSize() < e1.getSize()));
    zis.close();

    Manifest man = new Manifest();
    man.getMainAttributes().put(Attributes.Name.MANIFEST_VERSION, "1.0");
    man.getMainAttributes().put(Attributes.Name.MAIN_CLASS, "ZipAdvanced");
    ByteArrayOutputStream jBuf = new ByteArrayOutputStream();
    JarOutputStream jos = new JarOutputStream(jBuf, man);
    jos.putNextEntry(new JarEntry("a/x.txt"));
    jos.write("jar payload".getBytes("UTF-8"));
    jos.closeEntry();
    jos.close();
    byte[] jarBytes = jBuf.toByteArray();
    JarInputStream jis = new JarInputStream(new ByteArrayInputStream(jarBytes));
    String mc = jis.getManifest().getMainAttributes().getValue("Main-Class");
    JarEntry je = jis.getNextJarEntry();
    byte[] jdata = readAll(jis);
    System.out.println("jar=" + mc + "," + je.getName() + "," + new String(jdata, "UTF-8")
        + "," + (jis.getNextJarEntry() == null));
    jis.close();

    File jf = new File("za_advanced.jar");
    FileOutputStream fos = new FileOutputStream(jf);
    fos.write(jarBytes);
    fos.close();
    JarFile jfile = new JarFile(jf);
    System.out.println("jarfile=" + jfile.getManifest().getMainAttributes().getValue("Main-Class")
        + "," + (jfile.getJarEntry("a/x.txt") != null) + "," + jfile.size());
    jfile.close();
    jf.delete();

    InputStream encRes = ZipAdvanced.class.getResourceAsStream("/encrypted.zip");
    ByteArrayOutputStream encBytes = new ByteArrayOutputStream();
    byte[] eb = new byte[128];
    int en;
    while ((en = encRes.read(eb)) > 0) encBytes.write(eb, 0, en);
    encRes.close();
    File ef = new File("za_encrypted.zip");
    FileOutputStream eos = new FileOutputStream(ef);
    eos.write(encBytes.toByteArray());
    eos.close();
    try {
      ZipFile ez = new ZipFile(ef);
      ZipEntry ee = ez.getEntry("a.txt");
      InputStream ein = ez.getInputStream(ee);
      ein.read();
      ez.close();
      System.out.println("encFile=none");
    } catch (Throwable t) {
      System.out.println("encFile=" + t.getClass().getName());
    }
    try {
      ZipInputStream ezis = new ZipInputStream(new FileInputStream(ef));
      ezis.getNextEntry();
      ezis.close();
      System.out.println("encStream=none");
    } catch (Throwable t) {
      System.out.println("encStream=" + t.getClass().getName());
    }
    ef.delete();
    System.out.println("done");
  }

  static long crcOf(byte[] data) {
    CRC32 c = new CRC32();
    c.update(data);
    return c.getValue();
  }
}
