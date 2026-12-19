import java.io.StringReader;
import javax.xml.parsers.*;
import org.w3c.dom.*;
import org.xml.sax.InputSource;
public class Main {
    public static void main(String[] args) throws Exception {
        DocumentBuilderFactory f = DocumentBuilderFactory.newInstance();
        Document doc = f.newDocumentBuilder().parse(
            new InputSource(new StringReader("<a>ok</a>")));
        System.out.println(doc.getDocumentElement().getTextContent());
    }
}
