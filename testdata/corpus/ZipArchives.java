// ZipArchives.java covers ZipOutputStream/ZipInputStream/ZipEntry: reading a
// JDK-produced archive (stored + deflated + directory entries), writing a new
// archive and reading it back.
import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;
import java.util.zip.ZipOutputStream;

public class ZipArchives {
  static byte[] readAll(InputStream in) throws Exception {
    ByteArrayOutputStream out = new ByteArrayOutputStream();
    byte[] b = new byte[64];
    int n;
    while ((n = in.read(b)) > 0) out.write(b, 0, n);
    return out.toByteArray();
  }

  public static void main(String[] a) throws Exception {
    InputStream in = ZipArchives.class.getResourceAsStream("/sample.zip");
    ZipInputStream zis = new ZipInputStream(in);
    List<String> lines = new ArrayList<String>();
    ZipEntry e;
    while ((e = zis.getNextEntry()) != null) {
      byte[] data = readAll(zis);
      String desc = e.getName() + " dir=" + e.isDirectory() + " size=" + e.getSize();
      if (e.isDirectory()) {
        lines.add(desc);
      } else if (e.getName().endsWith(".bin")) {
        StringBuilder sb = new StringBuilder();
        for (byte x : data) sb.append(x).append(',');
        lines.add(desc + " bytes=" + sb);
      } else {
        lines.add(desc + " text=" + new String(data, "UTF-8").substring(0, Math.min(12, data.length)));
      }
      zis.closeEntry();
    }
    zis.close();
    Collections.sort(lines);
    for (String l : lines) System.out.println("in " + l);

    ByteArrayOutputStream bos = new ByteArrayOutputStream();
    ZipOutputStream zos = new ZipOutputStream(bos);
    zos.putNextEntry(new ZipEntry("x.txt"));
    zos.write("hello zip".getBytes("UTF-8"));
    zos.closeEntry();
    zos.putNextEntry(new ZipEntry("sub/"));
    zos.closeEntry();
    zos.putNextEntry(new ZipEntry("sub/y.txt"));
    zos.write("nested".getBytes("UTF-8"));
    zos.closeEntry();
    zos.close();
    byte[] archive = bos.toByteArray();
    System.out.println("archive positive=" + (archive.length > 60));

    ZipInputStream back = new ZipInputStream(new ByteArrayInputStream(archive));
    List<String> names = new ArrayList<String>();
    ZipEntry z;
    while ((z = back.getNextEntry()) != null) {
      byte[] data = readAll(back);
      names.add(z.getName() + ":" + data.length + ":" + (z.isDirectory() ? "d" : new String(data, "UTF-8")));
    }
    back.close();
    System.out.println("back=" + names);
    System.out.println("done");
  }
}
