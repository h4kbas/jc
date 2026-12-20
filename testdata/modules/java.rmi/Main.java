import java.rmi.server.UID;
public class Main {
    public static void main(String[] args) {
        System.out.println(new UID().toString().length() > 0);
    }
}
