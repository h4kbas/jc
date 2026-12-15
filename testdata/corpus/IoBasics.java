import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.FileReader;
import java.io.FileWriter;
import java.io.InputStreamReader;
import java.io.PrintWriter;

// IoBasics.java covers the java.io milestone: file metadata, text and byte
// streams, PrintWriter formatting and reading from standard input.
public class IoBasics {
    public static void main(String[] args) throws Exception {
        File dir = new File("work");
        if (!dir.exists()) System.out.println("mkdir=" + dir.mkdir());
        System.out.println("dir?" + dir.isDirectory() + " file?" + dir.isFile());

        File text = new File(dir, "notes.txt");
        PrintWriter pw = new PrintWriter(new FileWriter(text));
        pw.println("first line");
        pw.println("second line");
        pw.printf("%s=%d%n", "count", 42);
        pw.printf("%5.2f|%-4s|%03d%n", 3.14159, "ab", 7);
        pw.close();

        System.out.println("exists=" + text.exists() + " len=" + text.length());
        System.out.println("name=" + text.getName());
        System.out.println("parent=" + text.getParentFile().getName());
        System.out.println("dirList=" + dir.list().length);

        BufferedReader br = new BufferedReader(new FileReader(text));
        String line;
        int lines = 0;
        while ((line = br.readLine()) != null) {
            lines++;
            System.out.println("line " + lines + ": " + line);
        }
        br.close();

        File bin = new File(dir, "bytes.bin");
        FileOutputStream out = new FileOutputStream(bin);
        out.write(new byte[]{1, 2, 3, 4, (byte) 250});
        out.write("AB".getBytes("UTF-8"));
        out.close();

        FileInputStream in = new FileInputStream(bin);
        byte[] buf = new byte[64];
        int n = in.read(buf);
        in.close();
        System.out.println("bytes=" + n + " first=" + buf[0] + " last=" + buf[n - 1]);

        System.out.println("format=" + String.format("%s-%d-%05.1f", "x", -3, 2.25));
        System.out.println("sep=" + System.getProperty("file.separator").length());
        System.out.println("prop=" + System.getProperty("no.such.property"));

        BufferedReader stdin = new BufferedReader(new InputStreamReader(System.in));
        String first = stdin.readLine();
        System.out.println("stdin=" + (first == null ? "eof" : first));

        System.out.println("delete=" + bin.delete() + " text=" + text.delete() + " dir=" + dir.delete());
    }
}
