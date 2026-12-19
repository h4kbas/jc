import java.security.Security;
public class Main {
    public static void main(String[] args) {
        System.out.println(Security.getProvider("SunEC") != null);
    }
}
