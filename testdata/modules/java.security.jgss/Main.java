import org.ietf.jgss.ChannelBinding;
import org.ietf.jgss.GSSManager;
import org.ietf.jgss.GSSName;
import org.ietf.jgss.MessageProp;
import org.ietf.jgss.Oid;

public class Main {
    public static void main(String[] args) throws Exception {
        GSSManager manager = GSSManager.getInstance();
        Oid[] mechs = manager.getMechs();
        System.out.println("mechs=" + mechs.length + ":" + mechs[0] + ":" + mechs[1]);
        Oid userType = GSSName.NT_USER_NAME;
        GSSName user = manager.createName("alice@EXAMPLE.COM", userType);
        System.out.println("name=" + user + ":" + user.getStringNameType()
            + ":" + user.isAnonymous() + ":" + user.isMN());
        byte[] exported = user.export();
        GSSName imported = manager.createName(exported, GSSName.NT_EXPORT_NAME);
        System.out.println("export=" + exported.length + ":" + imported + ":"
            + imported.equals(user) + ":" + imported.getStringNameType());
        MessageProp prop = new MessageProp(0, true);
        prop.setSupplementaryStates(true, false, true, false, 7, "minor");
        System.out.println("prop=" + prop.getQOP() + ":" + prop.getPrivacy() + ":"
            + prop.isDuplicateToken() + ":" + prop.isOldToken() + ":"
            + prop.isUnseqToken() + ":" + prop.isGapToken() + ":"
            + prop.getMinorStatus() + ":" + prop.getMinorString());
        ChannelBinding binding = new ChannelBinding(new byte[]{1, 2, 3});
        System.out.println("binding=" + binding.getApplicationData().length + ":"
            + binding.equals(new ChannelBinding(new byte[]{1, 2, 3})));
    }
}
