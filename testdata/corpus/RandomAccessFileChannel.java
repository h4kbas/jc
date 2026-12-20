// RandomAccessFileChannel.java covers RandomAccessFile (read/write/seek/
// length/setLength/readFully) and FileChannel over the same file with
// ByteBuffer reads/writes, positional IO, truncate and force.
import java.io.RandomAccessFile;
import java.nio.ByteBuffer;
import java.nio.channels.FileChannel;
import java.nio.charset.StandardCharsets;

public class RandomAccessFileChannel {
  public static void main(String[] a) throws Exception {
    String file = "raf_test.bin";
    RandomAccessFile raf = new RandomAccessFile(file, "rw");
    raf.setLength(0);
    raf.write("hello".getBytes(StandardCharsets.UTF_8));
    raf.write('!');
    System.out.println("len=" + raf.length() + " pos=" + raf.getFilePointer());
    raf.seek(1);
    System.out.println("read=" + (char) raf.read() + " pos=" + raf.getFilePointer());
    raf.seek(0);
    byte[] buf = new byte[6];
    raf.readFully(buf);
    System.out.println("all=" + new String(buf, "UTF-8"));
    raf.seek(raf.length());
    raf.write("tail".getBytes("UTF-8"));
    System.out.println("len2=" + raf.length());

    FileChannel ch = raf.getChannel();
    System.out.println("chSize=" + ch.size() + " chPos=" + ch.position());
    ByteBuffer read = ByteBuffer.allocate(4);
    ch.position(1);
    int n = ch.read(read);
    read.flip();
    StringBuilder sb = new StringBuilder();
    while (read.hasRemaining()) sb.append((char) read.get());
    System.out.println("chRead n=" + n + " text=" + sb);

    ByteBuffer write = ByteBuffer.wrap("XYZ".getBytes("UTF-8"));
    ch.position(0);
    int w = ch.write(write);
    System.out.println("chWrite=" + w + " size=" + ch.size());
    ByteBuffer at = ByteBuffer.allocate(3);
    System.out.println("readAt=" + ch.read(at, 5) + " first=" + (char) at.get(0));
    ch.truncate(6);
    System.out.println("trunc size=" + ch.size());
    ch.force(true);
    ch.close();
    System.out.println("closed");

    RandomAccessFile r2 = new RandomAccessFile(file, "rw");
    byte[] all = new byte[(int) r2.length()];
    r2.readFully(all);
    System.out.println("final=" + new String(all, "UTF-8"));
    r2.close();
    new java.io.File(file).delete();
    System.out.println("done");
  }
}
