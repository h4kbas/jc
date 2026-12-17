// JarManifestZip64.java covers Manifest/Attributes APIs, JarEntry manifest
// attributes, JarFile overloads, and ZIP64 extra fields / EOCD reading with
// encrypted entries continuing to be rejected by existing ZipAdvanced coverage.
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.*;
import java.util.jar.*;
import java.util.zip.*;

public class JarManifestZip64 {
  static void p16(ByteArrayOutputStream b, int v) {
    b.write(v & 255);
    b.write((v >>> 8) & 255);
  }

  static void p32(ByteArrayOutputStream b, long v) {
    for (int i = 0; i < 4; i++) b.write((int) ((v >> (8 * i)) & 255));
  }

  static void p64(ByteArrayOutputStream b, long v) {
    for (int i = 0; i < 8; i++) b.write((int) ((v >> (8 * i)) & 255));
  }

  static byte[] readAll(InputStream in) throws Exception {
    ByteArrayOutputStream out = new ByteArrayOutputStream();
    byte[] b = new byte[128];
    int n;
    while ((n = in.read(b)) > 0) out.write(b, 0, n);
    return out.toByteArray();
  }

  public static void main(String[] args) throws Exception {
    String mf = "Manifest-Version: 1.0\r\nMain-Class: A\r\nLong: abc\r\n def\r\n\r\n"
        + "Name: a/b.txt\r\nX-Test: one\r\n\r\nName: c.txt\r\nX-Test: two\r\n\r\n";
    Manifest m = new Manifest(new ByteArrayInputStream(mf.getBytes(StandardCharsets.UTF_8)));
    System.out.println("parse=" + m.getMainAttributes().getValue("Manifest-Version") + ","
        + m.getMainAttributes().getValue("Long") + "," + m.getEntries().size() + ","
        + m.getAttributes("a/b.txt").getValue("X-Test") + ","
        + m.getAttributes("c.txt").getValue("X-Test"));

    String[] badManifests = {
        " foo\r\nManifest-Version: 1.0\r\n\r\n",
        "NoColon\r\nManifest-Version: 1.0\r\n\r\n",
        "Manifest-Version: 1.0\r\n\r\nName: a\r\nNoColon\r\n\r\n"
    };
    StringBuilder badOut = new StringBuilder();
    for (int i = 0; i < badManifests.length; i++) {
      if (i > 0) badOut.append(",");
      try {
        new Manifest(new ByteArrayInputStream(badManifests[i].getBytes(StandardCharsets.UTF_8)));
        badOut.append("ok");
      } catch (IOException e) {
        badOut.append(e.getClass().getName());
      }
    }
    System.out.println("badManifest=" + badOut);

    String longValue = "01234567890123456789012345678901234567890123456789012345678901234567890123456789";
    m.getMainAttributes().putValue("Longer", longValue);
    ByteArrayOutputStream mb = new ByteArrayOutputStream();
    m.write(mb);
    byte[] written = mb.toByteArray();
    boolean folded = false;
    boolean allLinesWithin72 = true;
    int start = 0;
    for (int i = 0; i <= written.length; i++) {
      if (i == written.length || (written[i] == '\r' && i + 1 < written.length && written[i + 1] == '\n')) {
        if (i - start > 72) allLinesWithin72 = false;
        if (i + 2 < written.length && written[i + 2] == ' ') folded = true;
        i++;
        start = i + 1;
      }
    }
    Manifest readBack = new Manifest(new ByteArrayInputStream(written));
    System.out.println("write=" + folded + "," + allLinesWithin72 + ","
        + readBack.getMainAttributes().getValue("Longer") + "," + readBack.equals(m) + ","
        + (readBack.hashCode() == m.hashCode()));

    Attributes a = new Attributes();
    a.putValue("Foo", "Bar");
    a.put(Attributes.Name.MAIN_CLASS, "X");
    System.out.println("attrs=" + a.size() + "," + a.getValue("foo") + ","
        + a.getValue(new Attributes.Name("Foo")) + ","
        + a.containsKey(new Attributes.Name("FOO")) + "," + a.containsValue("X") + ","
        + a.keySet().size() + "," + a.keySet().contains(new Attributes.Name("Foo")) + ","
        + a.values().contains("Bar") + "," + a.entrySet().size());
    Attributes b = new Attributes();
    b.putAll(a);
    Attributes cloned = (Attributes) a.clone();
    System.out.println("attrsCopy=" + a.equals(b) + "," + a.equals(cloned) + ","
        + (a.hashCode() == cloned.hashCode()) + "," + a.remove("Foo") + "," + a.size());

    Attributes nullVal = new Attributes();
    nullVal.putValue("Foo", null);
    System.out.println("attrsNullVal=" + nullVal.getValue("Foo") + ","
        + nullVal.containsKey(new Attributes.Name("Foo")) + ","
        + nullVal.containsValue(null) + "," + nullVal.size());
    Attributes nullKey = new Attributes();
    Object oldNullKey = nullKey.put(null, "v");
    System.out.println("attrsNullKey=" + oldNullKey + "," + nullKey.size() + ","
        + nullKey.get(null) + "," + nullKey.containsKey(null) + ","
        + nullKey.remove(null) + "," + nullKey.size());

    Manifest nullMan = new Manifest();
    nullMan.getMainAttributes().put(Attributes.Name.MANIFEST_VERSION, "1.0");
    nullMan.getMainAttributes().putValue("X-Null", null);
    ByteArrayOutputStream nullBytes = new ByteArrayOutputStream();
    nullMan.write(nullBytes);
    System.out.println("nullWrite=" + new String(nullBytes.toByteArray(), StandardCharsets.UTF_8)
        .contains("X-Null: null"));

    Manifest man = new Manifest();
    man.getMainAttributes().put(Attributes.Name.MANIFEST_VERSION, "1.0");
    man.getMainAttributes().put(Attributes.Name.MAIN_CLASS, "JarManifestZip64");
    Attributes ea = new Attributes();
    ea.putValue("X-A", "1");
    man.getEntries().put("a.txt", ea);
    ByteArrayOutputStream jb = new ByteArrayOutputStream();
    JarOutputStream jos = new JarOutputStream(jb, man);
    jos.putNextEntry(new JarEntry("a.txt"));
    jos.write("hello".getBytes(StandardCharsets.UTF_8));
    jos.closeEntry();
    jos.close();
    byte[] jar = jb.toByteArray();

    JarInputStream jis = new JarInputStream(new ByteArrayInputStream(jar));
    JarEntry jie = jis.getNextJarEntry();
    byte[] jid = readAll(jis);
    System.out.println("jarIn=" + jis.getManifest().getMainAttributes().getValue("Main-Class") + ","
        + jie.getAttributes().getValue("X-A") + "," + new String(jid, StandardCharsets.UTF_8));
    jis.close();

    File jfFile = new File("jm_manifest.jar");
    FileOutputStream jfo = new FileOutputStream(jfFile);
    jfo.write(jar);
    jfo.close();
    JarFile jf = new JarFile(jfFile, false);
    JarEntry je = jf.getJarEntry("a.txt");
    ZipEntry ze = jf.getEntry("a.txt");
    System.out.println("jarFile=" + jf.getManifest().getAttributes("a.txt").getValue("X-A") + ","
        + je.getAttributes().getValue("X-A") + "," + (ze instanceof JarEntry) + ","
        + (je.getCertificates() == null) + "," + (je.getCodeSigners() == null) + ","
        + jf.getManifest().equals(man) + ","
        + (jf.getManifest().hashCode() == man.hashCode()));
    jf.close();
    jfFile.delete();

    ByteArrayOutputStream commentBuf = new ByteArrayOutputStream();
    ZipOutputStream commentOut = new ZipOutputStream(commentBuf);
    commentOut.putNextEntry(new ZipEntry("c.txt"));
    commentOut.write("c".getBytes(StandardCharsets.UTF_8));
    commentOut.closeEntry();
    commentOut.setComment("hello comment");
    commentOut.close();
    File commentFile = new File("jm_comment.zip");
    FileOutputStream cfo = new FileOutputStream(commentFile);
    cfo.write(commentBuf.toByteArray());
    cfo.close();
    ZipFile commentIn = new ZipFile(commentFile);
    System.out.println("comment=" + commentIn.getComment() + "," + commentIn.size());
    commentIn.close();
    commentFile.delete();
    try {
      ZipOutputStream longCommentOut = new ZipOutputStream(new ByteArrayOutputStream());
      char[] many = new char[70000];
      Arrays.fill(many, 'a');
      longCommentOut.setComment(new String(many));
      System.out.println("longComment=ok");
    } catch (IllegalArgumentException e) {
      System.out.println("longComment=IAE");
    }

    File modeFile = new File("jm_mode.zip");
    FileOutputStream mfo = new FileOutputStream(modeFile);
    mfo.write(jar);
    mfo.close();
    int[] badModes = {0, 2, 3, 4, 7, 999};
    StringBuilder modeOut = new StringBuilder();
    for (int i = 0; i < badModes.length; i++) {
      if (i > 0) modeOut.append(",");
      int md = badModes[i];
      try {
        new ZipFile(modeFile, md).close();
        modeOut.append("zip:ok");
      } catch (IllegalArgumentException e) {
        modeOut.append("zip:IAE");
      } catch (Throwable e) {
        modeOut.append("zip:" + e.getClass().getName());
      }
      modeOut.append("/");
      try {
        new JarFile(modeFile, false, md).close();
        modeOut.append("jar:ok");
      } catch (IllegalArgumentException e) {
        modeOut.append("jar:IAE");
      } catch (Throwable e) {
        modeOut.append("jar:" + e.getClass().getName());
      }
    }
    System.out.println("modes=" + modeOut);
    ZipFile deleteZip = new ZipFile(modeFile, ZipFile.OPEN_READ | ZipFile.OPEN_DELETE);
    deleteZip.close();
    System.out.println("deleteOnClose=" + !modeFile.exists());

    // Hand-built ZIP64 archive using small values but 0xFFFFFFFF placeholders
    // and ZIP64 extra fields / ZIP64 EOCD record. Also exercises archive comment.
    byte[] name = "z.txt".getBytes(StandardCharsets.UTF_8);
    byte[] data = "hello".getBytes(StandardCharsets.UTF_8);
    CRC32 crc = new CRC32();
    crc.update(data);
    long crcVal = crc.getValue();
    ByteArrayOutputStream out = new ByteArrayOutputStream();
    p32(out, 0x04034b50L);
    p16(out, 45);
    p16(out, 0);
    p16(out, 0);
    p16(out, 0);
    p16(out, 0);
    p32(out, crcVal);
    p32(out, 0xFFFFFFFFL);
    p32(out, 0xFFFFFFFFL);
    p16(out, name.length);
    p16(out, 20);
    out.write(name);
    p16(out, 0x0001);
    p16(out, 16);
    p64(out, data.length);
    p64(out, data.length);
    out.write(data);
    long cdOff = out.size();
    p32(out, 0x02014b50L);
    p16(out, 45);
    p16(out, 45);
    p16(out, 0);
    p16(out, 0);
    p16(out, 0);
    p16(out, 0);
    p32(out, crcVal);
    p32(out, 0xFFFFFFFFL);
    p32(out, 0xFFFFFFFFL);
    p16(out, name.length);
    p16(out, 28);
    p16(out, 0);
    p16(out, 0);
    p16(out, 0);
    p32(out, 0);
    p32(out, 0xFFFFFFFFL);
    out.write(name);
    p16(out, 0x0001);
    p16(out, 24);
    p64(out, data.length);
    p64(out, data.length);
    p64(out, 0);
    long cdSize = out.size() - cdOff;
    long z64off = out.size();
    p32(out, 0x06064b50L);
    p64(out, 44);
    p16(out, 45);
    p16(out, 45);
    p32(out, 0);
    p32(out, 0);
    p64(out, 1);
    p64(out, 1);
    p64(out, cdSize);
    p64(out, cdOff);
    p32(out, 0x07064b50L);
    p32(out, 0);
    p64(out, z64off);
    p32(out, 1);
    byte[] comment = "test comment".getBytes(StandardCharsets.UTF_8);
    p32(out, 0x06054b50L);
    p16(out, 0);
    p16(out, 0);
    p16(out, 0xFFFF);
    p16(out, 0xFFFF);
    p32(out, 0xFFFFFFFFL);
    p32(out, 0xFFFFFFFFL);
    p16(out, comment.length);
    out.write(comment);
    File zfFile = new File("jm_zip64.zip");
    FileOutputStream zfo = new FileOutputStream(zfFile);
    zfo.write(out.toByteArray());
    zfo.close();

    ZipFile zf = new ZipFile(zfFile);
    ZipEntry z64 = zf.getEntry("z.txt");
    byte[] zdata = readAll(zf.getInputStream(z64));
    System.out.println("zip64=" + zf.size() + "," + zf.getComment() + "," + z64.getName() + ","
        + z64.getSize() + "," + z64.getCompressedSize() + "," + z64.getCrc() + ","
        + new String(zdata, StandardCharsets.UTF_8));
    zf.close();
    ZipFile zf2 = new ZipFile(zfFile, ZipFile.OPEN_READ);
    System.out.println("zip64Read=" + zf2.size() + "," + (zf2.getEntry("z.txt") != null));
    zf2.close();
    ZipInputStream zis = new ZipInputStream(new FileInputStream(zfFile));
    ZipEntry zs = zis.getNextEntry();
    byte[] zsdata = readAll(zis);
    System.out.println("zip64Stream=" + zs.getName() + "," + zs.getSize() + ","
        + new String(zsdata, StandardCharsets.UTF_8) + "," + (zis.getNextEntry() == null));
    zis.close();
    zfFile.delete();
    System.out.println("done");
  }
}
