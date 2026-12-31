import org.mindrot.jbcrypt.BCrypt;

public class BcryptProbe {
    public static void main(String[] args) {
        String hash = BCrypt.hashpw("secret", BCrypt.gensalt(4));
        System.out.println(BCrypt.checkpw("secret", hash) + ":" + BCrypt.checkpw("wrong", hash) + ":" + hash.startsWith("$2a$04$"));
    }
}
