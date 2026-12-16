// release: 17
// FileSystemProviderZipFs.java covers the FileSystemProvider API, the default
// file provider, jdk.zipfs (jar:) filesystems and PathMatcher glob syntax.
import java.io.BufferedReader;
import java.io.BufferedWriter;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.URI;
import java.nio.ByteBuffer;
import java.nio.channels.SeekableByteChannel;
import java.nio.file.AccessMode;
import java.nio.file.DirectoryStream;
import java.nio.file.FileAlreadyExistsException;
import java.nio.file.FileStore;
import java.nio.file.FileSystem;
import java.nio.file.FileSystemAlreadyExistsException;
import java.nio.file.FileSystemNotFoundException;
import java.nio.file.FileSystems;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.nio.file.PathMatcher;
import java.nio.file.Paths;
import java.nio.file.SimpleFileVisitor;
import java.nio.file.StandardCopyOption;
import java.nio.file.StandardOpenOption;
import java.nio.file.attribute.BasicFileAttributes;
import java.nio.file.attribute.FileTime;
import java.nio.file.spi.FileSystemProvider;
import java.util.ArrayList;
import java.util.Collections;
import java.util.EnumSet;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

public class FileSystemProviderZipFs {
  static String sortedList(List<String> values) {
    Collections.sort(values);
    return values.toString();
  }

  public static void main(String[] args) throws Exception {
    FileSystem def = FileSystems.getDefault();
    FileSystemProvider dp = def.provider();
    System.out.println("default=" + dp.getScheme() + "," + (def.provider() == dp)
        + "," + (dp.getFileSystem(URI.create("file:///")) == def));
    boolean hasFile = false;
    boolean hasJar = false;
    for (FileSystemProvider p : FileSystemProvider.installedProviders()) {
      if (p.getScheme().equals("file")) hasFile = true;
      if (p.getScheme().equals("jar")) hasJar = true;
    }
    System.out.println("installed=" + hasFile + "," + hasJar);

    Path db = Paths.get("fsprov_default.txt");
    Files.deleteIfExists(db);
    Files.write(db, "default".getBytes("UTF-8"));
    Path viaProv = dp.getPath(db.toUri());
    System.out.println("defaultPath=" + viaProv.getFileName() + "," + viaProv.isAbsolute()
        + "," + dp.isHidden(db) + "," + dp.isSameFile(db, viaProv)
        + "," + dp.readAttributes(db, BasicFileAttributes.class).isRegularFile());
    dp.checkAccess(db, AccessMode.READ, AccessMode.WRITE);
    FileStore dfs = dp.getFileStore(db);
    System.out.println("defaultStore=" + (dfs != null)
        + "," + (dfs.name() != null) + "," + dfs.isReadOnly());
    dp.copy(db, Paths.get("fsprov_default_copy.txt"));
    dp.move(Paths.get("fsprov_default_copy.txt"), Paths.get("fsprov_default_moved.txt"));
    System.out.println("defaultCopyMove=" + Files.exists(Paths.get("fsprov_default_moved.txt"))
        + "," + dp.deleteIfExists(Paths.get("fsprov_default_moved.txt"))
        + "," + dp.deleteIfExists(Paths.get("fsprov_default_moved.txt")));
    Files.deleteIfExists(db);

    Path zip = Paths.get("fsprov_zipfs.zip");
    Files.deleteIfExists(zip);
    URI uri = URI.create("jar:" + zip.toUri());
    Map<String, String> env = new HashMap<>();
    env.put("create", "true");
    FileSystem zfs = FileSystems.newFileSystem(uri, env);
    FileSystemProvider zp = zfs.provider();
    boolean views = zfs.supportedFileAttributeViews().contains("basic")
        && zfs.supportedFileAttributeViews().contains("zip");
    System.out.println("zipfs=" + zp.getScheme() + "," + zfs.isOpen()
        + "," + zfs.isReadOnly() + "," + zfs.getSeparator() + "," + views
        + "," + (FileSystems.getFileSystem(uri) == zfs)
        + "," + (zp.getFileSystem(uri) == zfs)
        + "," + (zfs.getRootDirectories().iterator().next().toString())
        + "," + (zfs.getFileStores().iterator().hasNext())
        + "," + zfs.toString().endsWith("fsprov_zipfs.zip"));
    try {
      FileSystems.newFileSystem(uri, Collections.emptyMap());
      System.out.println("duplicate=none");
    } catch (Exception e) {
      System.out.println("duplicate=" + e.getClass().getName());
    }

    Path root = zfs.getPath("/");
    Path rel = zfs.getPath("a/b");
    System.out.println("paths=" + root + "," + root.isAbsolute() + "," + root.getNameCount()
        + "," + root.getRoot() + "," + root.getParent() + "," + root.getNameCount());
    System.out.println("rel=" + rel + "," + rel.isAbsolute() + "," + rel.getRoot()
        + "," + rel.getParent() + "," + rel.getFileName() + "," + rel.getNameCount()
        + "," + rel.toAbsolutePath());
    System.out.println("resolved=" + zfs.getPath("/a/../b").normalize()
        + "," + zfs.getPath("/a/b").relativize(zfs.getPath("/a/c"))
        + "," + zfs.getPath("/a/b").resolve("c")
        + "," + zfs.getPath("/a/b/c").resolveSibling("d")
        + "," + zfs.getPath("/a/b").startsWith("/a")
        + "," + zfs.getPath("/a/b").endsWith("b"));
    System.out.println("pathEq=" + zfs.getPath("/a").equals(zfs.getPath("/a"))
        + "," + zfs.getPath("/a").equals(Paths.get("/a"))
        + "," + (zfs.getPath("/a").getFileSystem() == zfs)
        + "," + zfs.getPath("/a").compareTo(zfs.getPath("/b")));
    URI zipEntryUri = zfs.getPath("/dir/a b.txt").toUri();
    System.out.println("zipUri=" + zipEntryUri.getScheme()
        + "," + zipEntryUri.toString().endsWith("!/dir/a%20b.txt")
        + "," + Paths.get(URI.create("jar:" + zip.toUri() + "!/dir/x.txt")));
    System.out.println("providerUri=" + zp.getPath(URI.create("jar:" + zip.toUri() + "!/dir/y.txt")));

    PathMatcher g1 = zfs.getPathMatcher("glob:*.txt");
    PathMatcher g2 = zfs.getPathMatcher("glob:**.txt");
    PathMatcher g3 = zfs.getPathMatcher("glob:**/*.txt");
    PathMatcher g4 = zfs.getPathMatcher("glob:{*.txt,*.bin}");
    System.out.println("glob=" + g1.matches(zfs.getPath("/a.txt"))
        + "," + g1.matches(zfs.getPath("/dir/a.txt"))
        + "," + g2.matches(zfs.getPath("/dir/a.txt"))
        + "," + g3.matches(zfs.getPath("/dir/a.txt"))
        + "," + g3.matches(zfs.getPath("/a.txt"))
        + "," + g4.matches(zfs.getPath("/x.bin"))
        + "," + g4.matches(zfs.getPath("/x.java"))
        + "," + zfs.getPathMatcher("glob:[!a]*.txt").matches(zfs.getPath("/b.txt"))
        + "," + zfs.getPathMatcher("glob:a\\*b.txt").matches(zfs.getPath("/a*b.txt")));
    try {
      zfs.getPathMatcher("glob:[abc");
      System.out.println("badGlob=none");
    } catch (Exception e) {
      System.out.println("badGlob=" + e.getClass().getName());
    }

    Files.createDirectories(zfs.getPath("/dir/sub"));
    Files.createDirectories(zfs.getPath("/rel"));
    Files.write(zfs.getPath("/dir/a.txt"), "hello".getBytes("UTF-8"));
    Files.write(zfs.getPath("rel/b.txt"), "world\nsecond\n".getBytes("UTF-8"));
    Files.write(zfs.getPath("/keep.txt"), "keep".getBytes("UTF-8"));
    Files.createFile(zfs.getPath("/dir/empty.bin"));
    try {
      Files.createFile(zfs.getPath("/dir/empty.bin"));
      System.out.println("createExisting=none");
    } catch (Exception e) {
      System.out.println("createExisting=" + e.getClass().getName());
    }
    try {
      Files.write(zfs.getPath("/dir/a.txt"), "x".getBytes("UTF-8"),
          StandardOpenOption.CREATE_NEW);
      System.out.println("createNew=none");
    } catch (Exception e) {
      System.out.println("createNew=" + e.getClass().getName());
    }
    Files.write(zfs.getPath("/dir/a.txt"), "-more".getBytes("UTF-8"),
        StandardOpenOption.APPEND);
    System.out.println("io=" + Files.exists(zfs.getPath("/dir/a.txt"))
        + "," + Files.isDirectory(zfs.getPath("/dir"))
        + "," + Files.isRegularFile(zfs.getPath("/dir/a.txt"))
        + "," + Files.isSymbolicLink(zfs.getPath("/dir/a.txt"))
        + "," + Files.isHidden(zfs.getPath("/dir/.hidden"))
        + "," + Files.size(zfs.getPath("/dir/a.txt"))
        + "," + new String(Files.readAllBytes(zfs.getPath("/dir/a.txt")), "UTF-8"));
    System.out.println("lines=" + Files.readAllLines(zfs.getPath("/rel/b.txt"))
        + "," + Files.lines(zfs.getPath("/rel/b.txt")).count());

    List<String> listed = new ArrayList<>();
    try (DirectoryStream<Path> ds = zp.newDirectoryStream(zfs.getPath("/dir"), p -> true)) {
      for (Path p : ds) listed.add(p.getFileName().toString());
    }
    System.out.println("list=" + sortedList(listed));
    List<String> filtered = new ArrayList<>();
    try (DirectoryStream<Path> ds = Files.newDirectoryStream(zfs.getPath("/dir"),
        p -> p.toString().endsWith(".txt"))) {
      for (Path p : ds) filtered.add(p.getFileName().toString());
    }
    System.out.println("filtered=" + sortedList(filtered));
    List<String> walk = new ArrayList<>();
    Files.walk(zfs.getPath("/")).forEach(p -> walk.add(p.toString()));
    System.out.println("walk=" + sortedList(walk));
    List<String> found = new ArrayList<>();
    Files.find(zfs.getPath("/"), 3, (p, a) -> a.isRegularFile()).forEach(p -> found.add(p.toString()));
    System.out.println("find=" + sortedList(found));
    List<String> visited = new ArrayList<>();
    Files.walkFileTree(zfs.getPath("/dir"), new SimpleFileVisitor<Path>() {
      @Override
      public java.nio.file.FileVisitResult visitFile(Path file, BasicFileAttributes attrs) {
        visited.add(file.getFileName().toString());
        return java.nio.file.FileVisitResult.CONTINUE;
      }
    });
    System.out.println("walkTree=" + sortedList(visited));

    Path a = zfs.getPath("/dir/a.txt");
    BasicFileAttributes attrs = Files.readAttributes(a, BasicFileAttributes.class);
    FileTime fixed = FileTime.fromMillis(1000000000000L);
    Files.setLastModifiedTime(a, fixed);
    System.out.println("attrs=" + attrs.size() + "," + attrs.isDirectory()
        + "," + attrs.isRegularFile() + "," + attrs.isSymbolicLink()
        + "," + attrs.isOther() + "," + (attrs.fileKey() != null)
        + "," + Files.getLastModifiedTime(a).toMillis()
        + "," + Files.getAttribute(a, "basic:size")
        + "," + Files.getAttribute(a, "basic:isRegularFile")
        + "," + Files.getAttribute(a, "size", LinkOption.NOFOLLOW_LINKS));

    Path copy = zfs.getPath("/dir/copy.txt");
    Files.copy(a, copy, StandardCopyOption.REPLACE_EXISTING);
    Path moved = zfs.getPath("/dir/moved.txt");
    Files.move(copy, moved);
    System.out.println("copyMove=" + new String(Files.readAllBytes(moved), "UTF-8")
        + "," + Files.exists(copy)
        + "," + Files.isSameFile(a, zfs.getPath("/dir").resolve("a.txt")));
    Files.delete(moved);
    System.out.println("deleted=" + Files.notExists(moved) + "," + Files.deleteIfExists(moved));

    try (InputStream in = Files.newInputStream(a)) {
      System.out.println("in=" + in.read());
    }
    try (OutputStream out = Files.newOutputStream(zfs.getPath("/dir/out.txt"))) {
      out.write("out".getBytes("UTF-8"));
    }
    try (BufferedReader br = Files.newBufferedReader(zfs.getPath("/dir/out.txt"))) {
      System.out.println("br=" + br.readLine());
    }
    try (BufferedWriter bw = Files.newBufferedWriter(zfs.getPath("/dir/bw.txt"))) {
      bw.write("bwdata");
    }
    System.out.println("bw=" + new String(Files.readAllBytes(zfs.getPath("/dir/bw.txt")), "UTF-8"));

    Path chanPath = zfs.getPath("/dir/ch.txt");
    try (SeekableByteChannel ch = zp.newByteChannel(chanPath,
        EnumSet.of(StandardOpenOption.CREATE, StandardOpenOption.WRITE,
            StandardOpenOption.TRUNCATE_EXISTING))) {
      ch.write(ByteBuffer.wrap("chan".getBytes("UTF-8")));
      ch.position(1);
      ByteBuffer bb = ByteBuffer.allocate(2);
      int n = ch.read(bb);
      bb.flip();
      System.out.println("channel=" + ch.size() + "," + n + "," + bb.get() + "," + (char) bb.get()
          + "," + ch.position() + "," + ch.isOpen());
    }
    System.out.println("channelData=" + new String(Files.readAllBytes(chanPath), "UTF-8"));
    try (SeekableByteChannel ch = Files.newByteChannel(chanPath)) {
      ByteBuffer bb = ByteBuffer.allocate(4);
      System.out.println("channelRead=" + ch.read(bb) + "," + new String(bb.array(), 0, 2, "UTF-8"));
    }

    zp.createDirectory(zfs.getPath("/provdir"));
    System.out.println("provDir=" + Files.isDirectory(zfs.getPath("/provdir"))
        + "," + zp.readAttributes(zfs.getPath("/provdir"), BasicFileAttributes.class).isDirectory());
    zp.setAttribute(a, "basic:lastModifiedTime", FileTime.fromMillis(1000000000001L));
    System.out.println("provAttr=" + Files.getLastModifiedTime(a).toMillis()
        + "," + zp.getFileStore(a).type());
    try {
      Files.delete(zfs.getPath("/dir"));
      System.out.println("nonEmpty=none");
    } catch (Exception e) {
      System.out.println("nonEmpty=" + e.getClass().getName());
    }
    List<Path> all = new ArrayList<>();
    Files.walk(zfs.getPath("/")).forEach(all::add);
    Collections.sort(all);
    for (int i = all.size() - 1; i >= 0; i--) {
      String name = all.get(i).toString();
      if (!name.equals("/") && !name.equals("/keep.txt")) Files.deleteIfExists(all.get(i));
    }
    System.out.println("remaining=" + Files.exists(zfs.getPath("/dir"))
        + "," + Files.exists(zfs.getPath("/provdir")) + "," + Files.exists(zfs.getPath("/keep.txt")));
    zfs.close();
    System.out.println("closed=" + zfs.isOpen());
    try {
      Files.exists(zfs.getPath("/dir/a.txt"));
      System.out.println("closedOp=none");
    } catch (Exception e) {
      System.out.println("closedOp=" + e.getClass().getName());
    }

    try {
      FileSystems.getFileSystem(uri);
      System.out.println("getClosed=none");
    } catch (Exception e) {
      System.out.println("getClosed=" + e.getClass().getName());
    }
    try (FileSystem rfs = FileSystems.newFileSystem(zip, Collections.emptyMap())) {
      System.out.println("reopen=" + rfs.provider().getScheme() + "," + rfs.isReadOnly()
          + "," + new String(Files.readAllBytes(rfs.getPath("/keep.txt")), "UTF-8"));
    }
    try {
      FileSystems.newFileSystem(URI.create("jar:" + Paths.get("fsprov_missing.zip").toUri()),
          Collections.emptyMap());
      System.out.println("missing=none");
    } catch (Exception e) {
      System.out.println("missing=" + e.getClass().getName());
    }
    try {
      zfs.getPath("/a").toFile();
      System.out.println("toFile=none");
    } catch (Exception e) {
      System.out.println("toFile=" + e.getClass().getName());
    }
    Files.deleteIfExists(zip);
    System.out.println("done");
  }
}
