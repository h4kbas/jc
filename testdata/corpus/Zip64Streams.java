// Zip64Streams.java exercises ZIP64 entry-count handling by writing and
// reading an archive with more than 65535 entries.
import java.io.*;
import java.util.zip.*;

public class Zip64Streams {
  public static void main(String[] a) throws Exception {
    int n = 65540;
    ByteArrayOutputStream buf = new ByteArrayOutputStream();
    ZipOutputStream zos = new ZipOutputStream(buf);
    CRC32 crc = new CRC32();
    for (int i = 0; i < n; i++) {
      int b = 'a' + (i % 26);
      crc.reset();
      crc.update(b);
      ZipEntry e = new ZipEntry("e" + i + ".txt");
      e.setMethod(ZipEntry.STORED);
      e.setSize(1);
      e.setCompressedSize(1);
      e.setCrc(crc.getValue());
      zos.putNextEntry(e);
      zos.write(b);
      zos.closeEntry();
    }
    zos.close();
    byte[] archive = buf.toByteArray();
    ZipInputStream zis = new ZipInputStream(new ByteArrayInputStream(archive));
    int count = 0;
    String last = "";
    ZipEntry e;
    while ((e = zis.getNextEntry()) != null) {
      count++;
      last = e.getName();
      zis.closeEntry();
    }
    zis.close();
    boolean zip64 = false;
    for (int i = 0; i + 3 < archive.length; i++) {
      if (archive[i] == 0x50 && archive[i + 1] == 0x4b && archive[i + 2] == 6 && archive[i + 3] == 6) zip64 = true;
    }
    System.out.println("zip64=" + zip64 + " count=" + count + " last=" + last);
  }
}
