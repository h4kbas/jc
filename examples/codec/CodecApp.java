import java.nio.charset.StandardCharsets;
import org.apache.commons.codec.binary.Base64;
import org.apache.commons.codec.binary.Hex;
import org.apache.commons.codec.digest.DigestUtils;

public class CodecApp {
    public static void main(String[] args) throws Exception {
        byte[] data = "jc native runtime".getBytes(StandardCharsets.UTF_8);
        String b64 = Base64.encodeBase64String(data);
        System.out.println("b64=" + b64);
        System.out.println("decoded=" + new String(Base64.decodeBase64(b64), StandardCharsets.UTF_8));
        System.out.println("hex=" + Hex.encodeHexString(new byte[]{0, 1, 15, 16, (byte) 255}));
        System.out.println("bytes=" + new String(Hex.decodeHex("6a63"), StandardCharsets.UTF_8));
        System.out.println("sha256=" + DigestUtils.sha256Hex("jc"));
        System.out.println("md5=" + DigestUtils.md5Hex("jc"));
    }
}
