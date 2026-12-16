// release: 17
// ZipFsChannelOptions.java checks jdk.zipfs SeekableByteChannel open options:
// WRITE/READ_WRITE replace existing entries, APPEND preserves and appends,
// and APPEND + TRUNCATE_EXISTING is rejected.
import java.net.URI;
import java.nio.ByteBuffer;
import java.nio.channels.SeekableByteChannel;
import java.nio.file.FileSystem;
import java.nio.file.FileSystems;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.nio.file.StandardOpenOption;
import java.util.Collections;
import java.util.EnumSet;
import java.util.HashMap;
import java.util.Map;

public class ZipFsChannelOptions {
  static String read(Path p) throws Exception {
    return new String(Files.readAllBytes(p), "UTF-8");
  }

  public static void main(String[] args) throws Exception {
    Path zip = Paths.get("zipfs_channel_options.zip");
    Files.deleteIfExists(zip);
    URI uri = URI.create("jar:" + zip.toUri());
    Map<String, String> env = new HashMap<>();
    env.put("create", "true");
    try (FileSystem zfs = FileSystems.newFileSystem(uri, env)) {
      Path f = zfs.getPath("/f.txt");
      Files.write(f, "abcdef".getBytes("UTF-8"));
      try (SeekableByteChannel ch = Files.newByteChannel(f, StandardOpenOption.WRITE)) {
        System.out.println("writeOnly=" + ch.size() + "," + ch.position());
        ch.write(ByteBuffer.wrap("XY".getBytes("UTF-8")));
      }
      System.out.println("writeOnlyData=" + read(f));

      Files.write(f, "abcdef".getBytes("UTF-8"));
      try (SeekableByteChannel ch = Files.newByteChannel(f,
          EnumSet.of(StandardOpenOption.READ, StandardOpenOption.WRITE))) {
        System.out.println("readWrite=" + ch.size() + "," + ch.position());
        ch.write(ByteBuffer.wrap("123".getBytes("UTF-8")));
      }
      System.out.println("readWriteData=" + read(f));

      Files.write(f, "abcdef".getBytes("UTF-8"));
      try (SeekableByteChannel ch = Files.newByteChannel(f, StandardOpenOption.APPEND)) {
        System.out.println("append=" + ch.size() + "," + ch.position());
        ch.write(ByteBuffer.wrap("Z".getBytes("UTF-8")));
      }
      System.out.println("appendData=" + read(f));

      try (SeekableByteChannel ch = Files.newByteChannel(f,
          StandardOpenOption.APPEND, StandardOpenOption.TRUNCATE_EXISTING)) {
        System.out.println("appendTruncate=none");
      } catch (Exception e) {
        System.out.println("appendTruncate=" + e.getClass().getName());
      }
      System.out.println("afterAppendTruncate=" + read(f));
    }
    Files.deleteIfExists(zip);
    System.out.println("done");
  }
}
