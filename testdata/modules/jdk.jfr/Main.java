import jdk.jfr.Recording;
public class Main {
    public static void main(String[] args) {
        try (Recording r = new Recording()) {
            r.start();
            r.stop();
            System.out.println(r.getSize() >= 0);
        }
    }
}
