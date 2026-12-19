import com.sun.security.jgss.GSSUtil;
import org.ietf.jgss.GSSManager;
import org.ietf.jgss.GSSName;
public class Main {
    public static void main(String[] args) throws Exception {
        GSSName name = GSSManager.getInstance().createName(
            "a@EXAMPLE.COM", GSSName.NT_USER_NAME);
        System.out.println(GSSUtil.createSubject(name, null).getPrincipals().size() > 0);
    }
}
