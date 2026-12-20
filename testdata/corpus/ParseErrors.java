// ParseErrors.java covers Integer/Long parse failures: Java rejects empty
// strings, whitespace and trailing junk with NumberFormatException.
public class ParseErrors {
  static void bad(String s) {
    try {
      Integer.parseInt(s);
      System.out.println("[" + s + "] parsed");
    } catch (NumberFormatException e) {
      System.out.println("[" + s + "] -> " + e.getMessage());
    }
  }

  public static void main(String[] a) {
    System.out.println(Integer.parseInt("42") + " " + Integer.parseInt("-7") + " "
        + Integer.parseInt("+13") + " " + Integer.parseInt("ff", 16));
    System.out.println(Long.parseLong("9223372036854775807") + " "
        + Long.parseLong("9223372036854775808".substring(0, 18)) + " "
        + Long.parseLong("101", 2));
    bad("");
    bad(" 12");
    bad("12 ");
    bad("12x");
    bad("9999999999999");
    try {
      Long.parseLong("9223372036854775808");
    } catch (NumberFormatException e) {
      System.out.println("long overflow -> " + e.getMessage());
    }
    try {
      Integer.parseInt("10", 99);
    } catch (IllegalArgumentException e) {
      System.out.println("radix -> " + e.getMessage());
    }
    System.out.println("done");
  }
}
