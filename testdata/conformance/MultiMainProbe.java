// MultiMainProbe.java has more than one entry class. The manifest's main
// column must select the entry class for both HotSpot and jc (-main).
public class MultiMainProbe {
  public static void main(String[] args) {
    System.out.println("multi-main=MultiMainProbe");
  }
}

class OtherMain {
  public static void main(String[] args) {
    System.out.println("multi-main=OtherMain");
  }
}
