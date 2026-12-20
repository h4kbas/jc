import org.ietf.jgss.GSSManager;
public class Main {
    public static void main(String[] args) throws Exception {
        System.out.println(GSSManager.getInstance() != null);
    }
}
