// FilesFind.java covers Files.find with attributes predicates and depth limits,
// Files.walk with a max depth, and BasicFileAttributes.isRegularFile/size.
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.stream.Collectors;

public class FilesFind {
  public static void main(String[] a) throws Exception {
    Path root = Paths.get("find_tree");
    delete(root);
    Files.createDirectories(root.resolve("sub/deep"));
    Files.write(root.resolve("a.txt"), "1111".getBytes());
    Files.write(root.resolve("b.log"), "22".getBytes());
    Files.write(root.resolve("sub/c.txt"), "333".getBytes());
    Files.write(root.resolve("sub/deep/d.txt"), "4444".getBytes());
    Files.write(root.resolve("sub/deep/e.log"), "5".getBytes());

    List<String> found = Files.find(root, 3, (p, attrs) -> p.toString().endsWith(".txt")
        && attrs.isDirectory() == false).map(p -> root.relativize(p).toString()).collect(Collectors.toList());
    Collections.sort(found);
    System.out.println("txt=" + found);
    List<String> shallow = Files.find(root, 1, (p, attrs) -> true)
        .map(p -> root.relativize(p).toString()).collect(Collectors.toList());
    Collections.sort(shallow);
    System.out.println("depth1=" + shallow);
    List<String> big = Files.find(root, 9, (p, attrs) -> attrs.isRegularFile() && attrs.size() >= 3)
        .map(p -> p.getFileName().toString()).collect(Collectors.toList());
    Collections.sort(big);
    System.out.println("big=" + big);
    System.out.println("count=" + Files.find(root, 9, (p, attrs) -> true).count());
    List<String> walk2 = Files.walk(root, 2).map(p -> root.relativize(p).toString())
        .filter(s -> s.length() > 0).collect(Collectors.toList());
    Collections.sort(walk2);
    System.out.println("walk2=" + walk2);
    delete(root);
    System.out.println("exists=" + Files.exists(root) + " done");
  }

  static void delete(Path p) throws Exception {
    if (!Files.exists(p)) return;
    List<Path> all = Files.walk(p).collect(Collectors.toList());
    Collections.reverse(all);
    for (Path x : all) Files.delete(x);
  }
}
