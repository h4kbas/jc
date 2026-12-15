import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.Base64;
import java.util.List;

// NioBasics.java covers the java.nio subset: Paths/Files read-write, charsets,
// ByteBuffer primitives with byte order, and java.util.Base64.
public class NioBasics {
  public static void main(String[] a) throws Exception {
    Path dir = Paths.get("nio-work");
    Files.createDirectories(dir);
    Path file = dir.resolve("data.txt");
    Files.write(file, "héllo\nworld\n".getBytes(StandardCharsets.UTF_8));
    System.out.println("exists=" + Files.exists(file) + " size=" + Files.size(file)
        + " name=" + file.getFileName() + " parent=" + file.getParent());
    byte[] bytes = Files.readAllBytes(file);
    System.out.println("bytes=" + bytes.length + " text="
        + new String(bytes, StandardCharsets.UTF_8).replace('\n', '|'));
    System.out.println("latin=" + new String("héllo".getBytes(StandardCharsets.ISO_8859_1),
        StandardCharsets.ISO_8859_1));
    List<String> lines = Files.readAllLines(file);
    System.out.println("lines=" + lines.size() + ":" + lines.get(0) + "," + lines.get(1));

    ByteBuffer buf = ByteBuffer.allocate(32);
    buf.putInt(42).putLong(1234567890123L).put((byte) 7).putShort((short) 300);
    buf.flip();
    System.out.println("bb=" + buf.getInt() + "," + buf.getLong() + "," + buf.get() + ","
        + buf.getShort() + " rem=" + buf.remaining());
    buf.clear();
    buf.order(ByteOrder.LITTLE_ENDIAN);
    buf.putInt(0x01020304);
    buf.flip();
    byte[] raw = new byte[4];
    buf.get(raw);
    System.out.println("le=" + (raw[0] == 4 && raw[3] == 1));
    ByteBuffer copy = ByteBuffer.wrap("abc".getBytes(StandardCharsets.US_ASCII));
    System.out.println("wrap=" + (char) copy.get() + (char) copy.get() + (char) copy.get());

    Base64.Encoder enc = Base64.getEncoder();
    String b64 = enc.encodeToString("hello world".getBytes(StandardCharsets.UTF_8));
    System.out.println("b64=" + b64 + " back="
        + new String(Base64.getDecoder().decode(b64), StandardCharsets.UTF_8));
    System.out.println("url=" + Base64.getUrlEncoder().encodeToString(new byte[]{-5, 1, 2}));

    Files.delete(file);
    Files.delete(dir);
    System.out.println("deleted=" + Files.notExists(file));
  }
}
