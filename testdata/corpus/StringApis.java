// release: 11
// StringApis.java covers Java 11 string helpers: strip/stripLeading/
// stripTrailing, isBlank, repeat, lines, chars and codePoints streams.
import java.util.stream.Collectors;

public class StringApis {
  public static void main(String[] a) {
    String s = "  Hello Java 11  ";
    System.out.println("strip=[" + s.strip() + "] lead=[" + s.stripLeading() + "] trail=[" + s.stripTrailing() + "]");
    System.out.println("blank=" + "   \t\n".isBlank() + "," + " x ".isBlank() + " emptyBlank=" + "".isBlank());
    System.out.println("repeat=" + "ab".repeat(3) + " zero=[" + "ab".repeat(0) + "]");
    String text = "alpha\nbeta\r\ngamma\rdelta";
    System.out.println("lines=" + text.lines().collect(Collectors.toList()));
    System.out.println("count=" + text.lines().count());
    System.out.println("chars=" + "abc".chars().sum() + " cps=" + "a\u00e9b".codePoints().count()
        + " cpsSum=" + "abc".codePoints().map(x -> x - 96).sum());
    System.out.println("done");
  }
}
