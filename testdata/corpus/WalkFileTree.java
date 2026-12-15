// WalkFileTree.java covers Files.walkFileTree with a SimpleFileVisitor:
// pre/visit/post callbacks, BasicFileAttributes, SKIP_SIBLINGS, TERMINATE and
// a delete-tree visitor.
import java.io.IOException;
import java.nio.file.FileVisitResult;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.nio.file.SimpleFileVisitor;
import java.nio.file.attribute.BasicFileAttributes;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

public class WalkFileTree {
  public static void main(String[] a) throws Exception {
    Path root = Paths.get("wft_tree");
    delete(root);
    Files.createDirectories(root.resolve("sub/deep"));
    Files.write(root.resolve("a.txt"), "1111".getBytes("UTF-8"));
    Files.write(root.resolve("sub/b.txt"), "22".getBytes("UTF-8"));
    Files.write(root.resolve("sub/deep/c.txt"), "3".getBytes("UTF-8"));
    Files.write(root.resolve("sub/deep/d.bin"), "000000".getBytes("UTF-8"));

    final List<String> files = new ArrayList<String>();
    final List<String> dirs = new ArrayList<String>();
    final List<String> order = new ArrayList<String>();
    Files.walkFileTree(root, new SimpleFileVisitor<Path>() {
      public FileVisitResult preVisitDirectory(Path dir, BasicFileAttributes attrs) {
        dirs.add(root.relativize(dir).toString());
        order.add("pre:" + root.relativize(dir));
        return FileVisitResult.CONTINUE;
      }
      public FileVisitResult visitFile(Path file, BasicFileAttributes attrs) {
        if (file.toString().endsWith(".bin")) return FileVisitResult.SKIP_SIBLINGS;
        files.add(file.getFileName() + ":" + attrs.size() + ":" + attrs.isDirectory());
        order.add("file:" + root.relativize(file));
        return FileVisitResult.CONTINUE;
      }
      public FileVisitResult postVisitDirectory(Path dir, IOException exc) {
        order.add("post:" + root.relativize(dir));
        return FileVisitResult.CONTINUE;
      }
    });
    Collections.sort(files);
    Collections.sort(dirs);
    System.out.println("files=" + files);
    System.out.println("dirs=" + dirs);
    Collections.sort(order);
    System.out.println("events=" + order.size());

    final int[] seen = new int[1];
    Files.walkFileTree(root, new SimpleFileVisitor<Path>() {
      public FileVisitResult visitFile(Path file, BasicFileAttributes attrs) {
        seen[0]++;
        return seen[0] >= 2 ? FileVisitResult.TERMINATE : FileVisitResult.CONTINUE;
      }
    });
    System.out.println("terminated at=" + seen[0]);
    delete(root);
    System.out.println("exists=" + Files.exists(root) + " done");
  }

  static void delete(Path p) throws Exception {
    if (!Files.exists(p)) return;
    List<Path> all = new ArrayList<Path>();
    Files.walkFileTree(p, new SimpleFileVisitor<Path>() {
      public FileVisitResult visitFile(Path f, BasicFileAttributes at) throws IOException {
        Files.delete(f);
        return FileVisitResult.CONTINUE;
      }
      public FileVisitResult postVisitDirectory(Path d, IOException e) throws IOException {
        Files.delete(d);
        return FileVisitResult.CONTINUE;
      }
    });
  }
}
