// release: 17
public class RecordLocal {
  record Top(int x, String y) {}

  static class Nested {
    static String run() {
      record LocalRec(int x, String y) {}
      return "nested=" + new LocalRec(3, "c");
    }
  }

  public static void main(String[] args) {
    record LocalRec(int x, String y) {}
    LocalRec l = new LocalRec(2, "b");
    LocalRec same = new LocalRec(2, "b");
    System.out.println("l=" + l);
    System.out.println("s=" + String.valueOf(l));
    System.out.println("eq=" + l.equals(same) + " hash=" + (l.hashCode() == same.hashCode()));
    System.out.println("top=" + new Top(1, "a"));
    System.out.println(Nested.run());
  }
}
