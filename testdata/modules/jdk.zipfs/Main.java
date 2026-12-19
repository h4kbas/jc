import java.net.URI;
import java.nio.file.*;
import java.util.*;
public class Main {
    public static void main(String[] args) throws Exception {
        Path zip = Paths.get("parity.zip").toAbsolutePath();
        Files.deleteIfExists(zip);
        Map<String, String> env = new HashMap<>();
        env.put("create", "true");
        try (FileSystem fs = FileSystems.newFileSystem(URI.create("jar:" + zip.toUri()), env)) {
            Path p = fs.getPath("hello.txt");
            Files.write(p, "zipfs".getBytes("UTF-8"));
            System.out.println(new String(Files.readAllBytes(p), "UTF-8"));
        }
        Files.deleteIfExists(zip);
    }
}
