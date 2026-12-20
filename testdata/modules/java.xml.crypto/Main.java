import javax.xml.crypto.dsig.XMLSignatureFactory;
public class Main {
    public static void main(String[] args) {
        System.out.println(XMLSignatureFactory.getInstance("DOM") != null);
    }
}
