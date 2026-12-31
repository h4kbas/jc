import org.mindrot.jbcrypt.BCrypt;

public class BcryptApp {
    public static void main(String[] args) {
        String hash = BCrypt.hashpw("secret", BCrypt.gensalt(4));
        System.out.println("match=" + BCrypt.checkpw("secret", hash));
        System.out.println("mismatch=" + BCrypt.checkpw("wrong", hash));
        System.out.println("prefix=" + hash.startsWith("$2a$04$") + ",length=" + hash.length());
    }
}
