// ZipChecksums.java covers java.util.zip.CRC32 and Adler32: reset, byte and
// array updates (ranges and whole arrays), and getValue.
import java.util.zip.Adler32;
import java.util.zip.CRC32;

public class ZipChecksums {
  public static void main(String[] a) {
    CRC32 crc = new CRC32();
    System.out.println("zero=" + crc.getValue());
    byte[] data = "The quick brown fox jumps over the lazy dog".getBytes();
    crc.update(data);
    System.out.println("fox=" + crc.getValue());
    crc.reset();
    for (int i = 0; i < data.length; i++) crc.update(data[i]);
    System.out.println("bytewise=" + crc.getValue());
    crc.reset();
    crc.update(data, 4, 5);
    System.out.println("slice=" + crc.getValue());
    crc.update(65);
    System.out.println("plusA=" + crc.getValue());

    Adler32 ad = new Adler32();
    System.out.println("ad0=" + ad.getValue());
    ad.update("Wikipedia".getBytes());
    System.out.println("ad1=" + ad.getValue());
    ad.reset();
    byte[] big = new byte[200000];
    for (int i = 0; i < big.length; i++) big[i] = (byte)(i * 7);
    ad.update(big);
    System.out.println("adBig=" + ad.getValue());
    CRC32 bigCrc = new CRC32();
    bigCrc.update(big);
    System.out.println("crcBig=" + bigCrc.getValue());
    System.out.println("done");
  }
}
