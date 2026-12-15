// NioFiles.java covers Files.lines/list/walk, newInputStream/newOutputStream,
// File.toPath, Path.relativize and Stream.reduce over a small directory tree.
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.stream.Collectors;
import java.util.stream.Stream;

public class NioFiles {
  public static void main(String[] a) throws Exception {
    Path root = Paths.get("nio_tree");
    deleteTree(root);
    Files.createDirectories(root.resolve("sub/deep"));
    Files.write(root.resolve("a.txt"), "alpha\nbeta\n".getBytes(StandardCharsets.UTF_8));
    Files.write(root.resolve("sub/b.txt"), "gamma\n".getBytes(StandardCharsets.UTF_8));
    Files.write(root.resolve("sub/deep/c.txt"), "delta\nepsilon\n".getBytes(StandardCharsets.UTF_8));

    System.out.println("lines=" + Files.lines(root.resolve("a.txt")).collect(Collectors.toList()));
    long total = Files.walk(root).filter(p -> p.toString().endsWith(".txt"))
        .map(p -> {
          try { return Files.readAllBytes(p).length; } catch (Exception e) { return 0; }
        }).reduce(0, Integer::sum);
    System.out.println("bytes=" + total);
    List<String> names = Files.walk(root).map(p -> root.relativize(p).toString())
        .filter(s -> s.length() > 0).collect(Collectors.toList());
    Collections.sort(names);
    System.out.println("walk=" + names);
    List<String> listed = Files.list(root).map(p -> p.getFileName().toString()).collect(Collectors.toList());
    Collections.sort(listed);
    System.out.println("list=" + listed);
    System.out.println("count=" + Files.walk(root).count());

    try (OutputStream os = Files.newOutputStream(root.resolve("out.bin"))) {
      os.write(new byte[]{10, 20, 30});
    }
    try (InputStream is = Files.newInputStream(root.resolve("out.bin"))) {
      int x = is.read();
      int y = is.read();
      int z = is.read();
      System.out.println("read=" + x + "," + y + "," + z + " eof=" + is.read());
    }
    Path p = root.resolve("a.txt").toFile().toPath();
    System.out.println("toPath=" + p.getFileName() + " abs=" + p.isAbsolute()
        + " exists=" + Files.exists(p) + " size=" + Files.size(p));
    deleteTree(root);
    System.out.println("exists=" + Files.exists(root));
    System.out.println("done");
  }

  static void deleteTree(Path p) throws Exception {
    if (!Files.exists(p)) return;
    List<Path> all = Files.walk(p).collect(Collectors.toList());
    Collections.reverse(all);
    for (Path x : all) Files.delete(x);
  }
}
