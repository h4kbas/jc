import com.sun.security.auth.NTUserPrincipal;
public class Main {
    public static void main(String[] args) {
        System.out.println(new NTUserPrincipal("user").getName());
    }
}
