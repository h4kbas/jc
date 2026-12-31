import java.io.*;
import java.nio.charset.StandardCharsets;
import org.apache.commons.io.IOUtils;
import org.apache.commons.io.FilenameUtils;
import org.apache.commons.io.LineIterator;

public class CommonsIOProbe {
    public static void main(String[] args) throws Exception {
        String text = IOUtils.toString(new ByteArrayInputStream("alpha\nbeta\n".getBytes(StandardCharsets.UTF_8)), StandardCharsets.UTF_8);
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        IOUtils.copy(new ByteArrayInputStream("copy".getBytes(StandardCharsets.UTF_8)), out);
        LineIterator lines = IOUtils.lineIterator(new StringReader(text));
        int n = 0;
        while (lines.hasNext()) { lines.nextLine(); n++; }
        System.out.println(text.replace("\n", "|") + ":" + out + ":" + n + ":" + FilenameUtils.getExtension("a/b.txt"));
    }
}
