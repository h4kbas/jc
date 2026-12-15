// ZipFileBasics.java covers random-access ZipFile: size/name, entries()
// enumeration, getEntry, getInputStream for deflated and stored entries.
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Enumeration;
import java.util.List;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

public class ZipFileBasics {
  public static void main(String[] a) throws Exception {
    InputStream in = ZipFileBasics.class.getResourceAsStream("/sample.zip");
    ByteArrayOutputStream bos = new ByteArrayOutputStream();
    byte[] b = new byte[128];
    int n;
    while ((n = in.read(b)) > 0) bos.write(b, 0, n);
    File tmp = new File("zf_sample.zip");
    FileOutputStream fos = new FileOutputStream(tmp);
    fos.write(bos.toByteArray());
    fos.close();

    ZipFile zf = new ZipFile(tmp);
    System.out.println("size=" + zf.size() + " name=" + zf.getName());
    Enumeration<? extends ZipEntry> en = zf.entries();
    List<String> names = new ArrayList<String>();
    while (en.hasMoreElements()) {
      ZipEntry e = en.nextElement();
      names.add(e.getName() + ":" + e.getSize() + ":" + e.isDirectory());
    }
    Collections.sort(names);
    System.out.println("entries=" + names);
    ZipEntry alpha = zf.getEntry("dir/alpha.txt");
    InputStream is = zf.getInputStream(alpha);
    byte[] data = new byte[400];
    int got = 0;
    while (true) {
      int r = is.read(data, got, 400 - got);
      if (r <= 0) break;
      got += r;
    }
    is.close();
    System.out.println("alpha len=" + got + " head=" + new String(data, 0, 6, "UTF-8"));
    ZipEntry missing = zf.getEntry("nope.txt");
    System.out.println("missing=" + (missing == null));
    ZipEntry beta = zf.getEntry("beta.txt");
    byte[] bd = new byte[(int) beta.getSize()];
    InputStream bis = zf.getInputStream(beta);
    int bgot = 0;
    while (bgot < bd.length) {
      int r = bis.read(bd, bgot, bd.length - bgot);
      if (r <= 0) break;
      bgot += r;
    }
    bis.close();
    System.out.println("beta=" + new String(bd, "UTF-8"));
    zf.close();
    tmp.delete();
    System.out.println("done");
  }
}
