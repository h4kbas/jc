// FilesystemSemantics.java covers platform filesystem semantics: path
// normalization/relativize/absolute, case sensitivity, Posix attributes and
// permissions, FileTime, symlinks with NOFOLLOW_LINKS, copy/move options,
// path matchers and the polling watch service.
import java.io.File;
import java.io.IOException;
import java.nio.file.FileSystems;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.nio.file.PathMatcher;
import java.nio.file.Paths;
import java.nio.file.StandardCopyOption;
import java.nio.file.StandardWatchEventKinds;
import java.nio.file.WatchEvent;
import java.nio.file.WatchKey;
import java.nio.file.WatchService;
import java.nio.file.attribute.BasicFileAttributeView;
import java.nio.file.attribute.BasicFileAttributes;
import java.nio.file.attribute.DosFileAttributes;
import java.nio.file.attribute.DosFileAttributeView;
import java.nio.file.attribute.FileTime;
import java.nio.file.attribute.PosixFileAttributes;
import java.nio.file.attribute.PosixFilePermission;
import java.nio.file.attribute.PosixFilePermissions;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.Set;
import java.util.concurrent.TimeUnit;

public class FilesystemSemantics {
  public static void main(String[] args) throws Exception {
    Path root = Paths.get("fs_semantics");
    deleteTree(root);
    Files.createDirectories(root.resolve("sub/deep"));

    System.out.println("norm=" + Paths.get("a/b/../c").normalize()
        + " normUp=" + Paths.get("a/../../b").normalize()
        + " rel=" + Paths.get("a/b").relativize(Paths.get("a/c/d")));
    System.out.println("parts=" + Paths.get("/a/b/c").getRoot()
        + "," + Paths.get("/a/b/c").getFileName()
        + "," + Paths.get("/a/b/c").getParent()
        + "," + Paths.get("a/b/c").getNameCount()
        + "," + Paths.get("a/b/c").getName(1)
        + "," + Paths.get("a/b/c").subpath(1, 3));
    System.out.println("match=" + Paths.get("a/b").startsWith(Paths.get("a"))
        + "," + Paths.get("a/b").endsWith(Paths.get("b"))
        + "," + Paths.get("a/b").resolve("c")
        + "," + Paths.get("a/b/c").resolveSibling("d")
        + "," + Paths.get("x").toAbsolutePath().isAbsolute());
    System.out.println("caseEq=" + Paths.get("A").equals(Paths.get("a"))
        + " globCase=" + FileSystems.getDefault().getPathMatcher("glob:*.TXT")
            .matches(Paths.get("a.txt")));
    PathMatcher glob = FileSystems.getDefault().getPathMatcher("glob:**.txt");
    System.out.println("glob=" + glob.matches(Paths.get("a/b/c.txt"))
        + "," + glob.matches(Paths.get("a/b/c.bin")));
    PathMatcher globDir = FileSystems.getDefault().getPathMatcher("glob:**/*.txt");
    System.out.println("globDir=" + globDir.matches(Paths.get("b.txt"))
        + "," + globDir.matches(Paths.get("a/b.txt"))
        + "," + globDir.matches(Paths.get("a/b/c.txt")));
    PathMatcher brace = FileSystems.getDefault().getPathMatcher("glob:{*.txt,*.java}");
    System.out.println("brace=" + brace.matches(Paths.get("x.java"))
        + "," + brace.matches(Paths.get("x.txt"))
        + "," + brace.matches(Paths.get("x.bin")));
    System.out.println("separators=" + File.separator + "," + File.pathSeparator
        + "," + FileSystems.getDefault().getSeparator());

    Path file = root.resolve("sub/data.txt");
    Files.write(file, "hello".getBytes("UTF-8"));
    Path copy = root.resolve("copy.txt");
    Files.copy(file, copy, StandardCopyOption.REPLACE_EXISTING,
        StandardCopyOption.COPY_ATTRIBUTES);
    Path moved = root.resolve("moved.txt");
    Files.move(copy, moved, StandardCopyOption.REPLACE_EXISTING);
    System.out.println("copyMove=" + new String(Files.readAllBytes(moved), "UTF-8")
        + "," + Files.exists(copy)
        + "," + Files.isSameFile(file, root.resolve("sub").resolve(".")
            .resolve("data.txt")));

    BasicFileAttributes basic = Files.readAttributes(file, BasicFileAttributes.class);
    FileTime fixed = FileTime.fromMillis(1000000000000L);
    Files.setLastModifiedTime(file, fixed);
    BasicFileAttributeView view = Files.getFileAttributeView(file, BasicFileAttributeView.class);
    System.out.println("basic=" + basic.size() + "," + basic.isRegularFile()
        + "," + basic.isDirectory() + "," + basic.isSymbolicLink()
        + "," + basic.isOther() + "," + (basic.fileKey() != null)
        + "," + view.name() + "," + view.readAttributes().size()
        + "," + Files.getLastModifiedTime(file).toMillis()
        + "," + FileTime.from(2, TimeUnit.SECONDS).toMillis()
        + "," + fixed.toInstant().getEpochSecond());

    Set<PosixFilePermission> perms = PosixFilePermissions.fromString("rw-------");
    Files.setPosixFilePermissions(file, perms);
    PosixFileAttributes posix = Files.readAttributes(file, PosixFileAttributes.class);
    System.out.println("posix=" + PosixFilePermissions.toString(perms)
        + "," + PosixFilePermissions.toString(Files.getPosixFilePermissions(file))
        + "," + PosixFilePermissions.toString(posix.permissions())
        + "," + (posix.owner() != null) + "," + (posix.group() != null));
    boolean dosSupported = FileSystems.getDefault().supportedFileAttributeViews().contains("dos");
    System.out.println("dosSupported=" + dosSupported);
    if (dosSupported) {
      DosFileAttributes dos = Files.readAttributes(file, DosFileAttributes.class);
      System.out.println("dos=" + dos.isHidden() + "," + dos.isReadOnly()
          + "," + dos.isArchive() + "," + dos.isSystem());
      DosFileAttributeView dosView = Files.getFileAttributeView(file, DosFileAttributeView.class);
      dosView.setHidden(true);
      dosView.setArchive(true);
      DosFileAttributes dosSet = Files.readAttributes(file, DosFileAttributes.class);
      System.out.println("dosSet=" + dosSet.isHidden() + "," + dosSet.isArchive()
          + "," + Files.getAttribute(file, "dos:hidden")
          + "," + Files.getAttribute(file, "dos:archive"));
      dosView.setHidden(false);
      dosView.setArchive(false);
      DosFileAttributes dosReset = Files.readAttributes(file, DosFileAttributes.class);
      System.out.println("dosReset=" + dosReset.isHidden() + "," + dosReset.isArchive());
      Files.setAttribute(file, "dos:system", true);
      System.out.println("dosAttr=" + Files.getAttribute(file, "dos:system"));
      Files.setAttribute(file, "dos:system", false);
    } else {
      System.out.println("dosView=" + Files.getFileAttributeView(file, DosFileAttributeView.class));
      try {
        Files.readAttributes(file, DosFileAttributes.class);
        System.out.println("dosRead=none");
      } catch (Exception e) {
        System.out.println("dosRead=" + e.getClass().getName());
      }
      try {
        Files.getAttribute(file, "dos:hidden");
        System.out.println("dosGet=none");
      } catch (Exception e) {
        System.out.println("dosGet=" + e.getClass().getName());
      }
      try {
        Files.setAttribute(file, "dos:hidden", true);
        System.out.println("dosSetAttr=none");
      } catch (Exception e) {
        System.out.println("dosSetAttr=" + e.getClass().getName());
      }
    }
    try {
      Files.createDirectories(file.resolve("sub"));
      System.out.println("createDirs=none");
    } catch (Exception e) {
      System.out.println("createDirs=" + e.getClass().getName());
    }
    @SuppressWarnings("unchecked")
    Set<PosixFilePermission> attrPerms = (Set<PosixFilePermission>)
        Files.getAttribute(file, "posix:permissions");
    System.out.println("attr=" + Files.getAttribute(file, "basic:size")
        + "," + PosixFilePermissions.toString(attrPerms));

    Path link = root.resolve("link.txt");
    Files.createSymbolicLink(link, Paths.get("sub/data.txt"));
    System.out.println("link=" + Files.isSymbolicLink(link)
        + "," + Files.readSymbolicLink(link)
        + "," + Files.exists(link)
        + "," + Files.exists(link, LinkOption.NOFOLLOW_LINKS)
        + "," + Files.isRegularFile(link)
        + "," + Files.isRegularFile(link, LinkOption.NOFOLLOW_LINKS)
        + "," + new String(Files.readAllBytes(link), "UTF-8")
        + "," + link.toRealPath().getFileName());
    BasicFileAttributes linkAttrs = Files.readAttributes(link,
        BasicFileAttributes.class, LinkOption.NOFOLLOW_LINKS);
    System.out.println("linkAttrs=" + linkAttrs.isSymbolicLink() + "," + linkAttrs.isRegularFile());

    Path hidden = root.resolve(".hidden");
    Files.write(hidden, "x".getBytes("UTF-8"));
    System.out.println("hidden=" + Files.isHidden(hidden) + "," + Files.isHidden(file));
    System.out.println("uri=" + file.toUri().getScheme() + ","
        + Paths.get(file.toUri()).getFileName());

    Path watchDir = root.resolve("watch");
    Files.createDirectories(watchDir);
    WatchService ws = FileSystems.getDefault().newWatchService();
    WatchKey key = watchDir.register(ws, StandardWatchEventKinds.ENTRY_CREATE,
        StandardWatchEventKinds.ENTRY_DELETE);
    Path created = watchDir.resolve("created.txt");
    Files.write(created, "v".getBytes("UTF-8"));
    boolean sawCreate = false;
    WatchKey polled = ws.poll(5, TimeUnit.SECONDS);
    if (polled != null) {
      for (WatchEvent<?> ev : polled.pollEvents()) {
        if (ev.kind() == StandardWatchEventKinds.ENTRY_CREATE
            && ev.context().toString().equals("created.txt")) sawCreate = true;
      }
      System.out.println("watchCreate=" + sawCreate + "," + polled.isValid()
          + "," + polled.reset());
    } else {
      System.out.println("watchCreate=false");
    }
    Files.delete(created);
    boolean sawDelete = false;
    WatchKey deleted = ws.poll(5, TimeUnit.SECONDS);
    if (deleted != null) {
      for (WatchEvent<?> ev : deleted.pollEvents()) {
        if (ev.kind() == StandardWatchEventKinds.ENTRY_DELETE
            && ev.context().toString().equals("created.txt")) sawDelete = true;
      }
      deleted.reset();
    }
    System.out.println("watchDelete=" + sawDelete);
    ws.close();

    Files.delete(link);
    deleteTree(root);
    System.out.println("deleted=" + Files.notExists(root) + " done");
  }

  static void deleteTree(Path p) throws IOException {
    if (!Files.exists(p, LinkOption.NOFOLLOW_LINKS)) return;
    List<Path> all = new ArrayList<Path>();
    Files.walk(p).forEach(x -> all.add(x));
    Collections.sort(all);
    for (int i = all.size() - 1; i >= 0; i--) {
      try {
        Files.deleteIfExists(all.get(i));
      } catch (IOException ignored) {
      }
    }
  }
}
