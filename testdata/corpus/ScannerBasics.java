import java.io.File;
import java.io.PrintWriter;
import java.util.Scanner;

// ScannerBasics.java covers java.util.Scanner over strings, files and custom
// delimiters: tokens, nextLine, typed tokens and hasNext.
public class ScannerBasics {
  public static void main(String[] a) throws Exception {
    Scanner s = new Scanner("10 20 30\nalpha beta\n3.5 true");
    System.out.println("has=" + s.hasNext());
    System.out.println("ints=" + s.nextInt() + "," + s.nextInt() + "," + s.nextInt());
    System.out.println("line=" + s.nextLine());
    System.out.println("nextLine2=" + s.nextLine());
    System.out.println("rest=" + s.nextDouble() + "," + s.nextBoolean() + "," + s.hasNext());
    s.close();

    Scanner csv = new Scanner("a,b,c");
    csv.useDelimiter(",");
    System.out.println("csv=" + csv.next() + "|" + csv.next() + "|" + csv.next()
        + " has=" + csv.hasNext());

    File file = new File("scan.txt");
    PrintWriter out = new PrintWriter(file);
    out.println("42");
    out.println("hello world");
    out.println("2.75 false");
    out.close();
    Scanner f = new Scanner(file);
    System.out.println("file=" + f.nextInt() + "," + f.nextLine() + "," + f.nextLine() + ","
        + f.nextDouble() + "," + f.nextBoolean() + "," + f.hasNext());
    f.close();
    System.out.println("deleted=" + file.delete());

    Scanner words = new Scanner("one two three");
    StringBuilder all = new StringBuilder();
    while (words.hasNext()) all.append(words.next()).append('-');
    System.out.println("words=" + all);
    words.close();
  }
}
