import java.util.logging.*;
public class Main {
    public static void main(String[] args) {
        Logger l = Logger.getLogger("parity");
        l.setLevel(Level.WARNING);
        System.out.println(l.getName() + ":" + l.isLoggable(Level.INFO));
    }
}
