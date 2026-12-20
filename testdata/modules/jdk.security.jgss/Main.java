import com.sun.security.jgss.AuthorizationDataEntry;
import com.sun.security.jgss.GSSUtil;
import com.sun.security.jgss.InquireSecContextPermission;
import com.sun.security.jgss.InquireType;
import javax.security.auth.Subject;
import org.ietf.jgss.GSSManager;
import org.ietf.jgss.GSSName;

public class Main {
    public static void main(String[] args) throws Exception {
        GSSName name = GSSManager.getInstance().createName(
            "a@EXAMPLE.COM", GSSName.NT_USER_NAME);
        Subject subject = GSSUtil.createSubject(name, null);
        System.out.println("subject=" + (subject.getPrincipals().size() > 0) + ":"
            + subject.getPrincipals().iterator().next());
        AuthorizationDataEntry entry = new AuthorizationDataEntry(5, new byte[]{1, 2, 3});
        System.out.println("authz=" + entry.getType() + ":" + entry.getData().length);
        System.out.println("inquire=" + InquireType.values().length + ":"
            + InquireType.valueOf("KRB5_GET_TKT_FLAGS").ordinal() + ":"
            + InquireType.KRB5_GET_SESSION_KEY.name());
        InquireSecContextPermission permission =
            new InquireSecContextPermission("KRB5_GET_SESSION_KEY");
        System.out.println("permission=" + permission.getName() + ":"
            + permission.implies(new InquireSecContextPermission("KRB5_GET_SESSION_KEY")));
    }
}
