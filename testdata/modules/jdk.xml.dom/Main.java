import java.io.StringReader;
import javax.xml.parsers.DocumentBuilderFactory;
import org.w3c.dom.Document;
import org.w3c.dom.Element;
import org.w3c.dom.Node;
import org.w3c.dom.css.CSSPrimitiveValue;
import org.w3c.dom.css.CSSRule;
import org.w3c.dom.css.CSSStyleSheet;
import org.w3c.dom.css.CSSValue;
import org.w3c.dom.html.HTMLCollection;
import org.w3c.dom.html.HTMLDOMImplementation;
import org.w3c.dom.html.HTMLDocument;
import org.w3c.dom.html.HTMLElement;
import org.w3c.dom.stylesheets.StyleSheet;
import org.w3c.dom.views.AbstractView;
import org.w3c.dom.css.ViewCSS;
import org.w3c.dom.xpath.XPathException;
import org.w3c.dom.xpath.XPathNSResolver;
import org.w3c.dom.xpath.XPathNamespace;
import org.w3c.dom.xpath.XPathResult;
import org.xml.sax.InputSource;

public class Main {
    static class SimpleValue implements CSSValue {
        String text;
        short kind;

        SimpleValue(String text, short kind) {
            this.text = text;
            this.kind = kind;
        }

        public String getCssText() { return text; }
        public void setCssText(String text) { this.text = text; }
        public short getCssValueType() { return kind; }
    }

    static class OneNodeCollection implements HTMLCollection {
        final Node node;

        OneNodeCollection(Node node) { this.node = node; }
        public int getLength() { return 1; }
        public Node item(int index) { return index == 0 ? node : null; }
        public Node namedItem(String name) {
            return node.getNodeName().equals(name) ? node : null;
        }
    }

    static class PrefixResolver implements XPathNSResolver {
        public String lookupNamespaceURI(String prefix) {
            return "x".equals(prefix) ? "urn:jc" : null;
        }
    }

    public static void main(String[] args) throws Exception {
        Document doc = DocumentBuilderFactory.newInstance().newDocumentBuilder()
                .parse(new InputSource(new StringReader(
                        "<html><body><p id='p'>ok</p></body></html>")));
        Element p = (Element) doc.getElementsByTagName("p").item(0);
        System.out.println("doc=" + doc.getDocumentElement().getTagName() + "," + p.getTextContent());

        System.out.println("types="
                + Document.class.isAssignableFrom(HTMLDocument.class) + ","
                + Node.class.isAssignableFrom(HTMLDocument.class) + ","
                + Element.class.isAssignableFrom(HTMLElement.class) + ","
                + StyleSheet.class.isAssignableFrom(CSSStyleSheet.class) + ","
                + CSSValue.class.isAssignableFrom(CSSPrimitiveValue.class) + ","
                + Node.class.isAssignableFrom(XPathNamespace.class) + ","
                + AbstractView.class.isAssignableFrom(ViewCSS.class) + ","
                + org.w3c.dom.DOMImplementation.class.isAssignableFrom(HTMLDOMImplementation.class));
        System.out.println("docHtml=" + (doc instanceof HTMLDocument) + ","
                + (doc.getImplementation() instanceof HTMLDOMImplementation));

        System.out.println("consts="
                + CSSPrimitiveValue.CSS_PX + ","
                + CSSPrimitiveValue.CSS_RGBCOLOR + ","
                + CSSRule.STYLE_RULE + ","
                + CSSValue.CSS_VALUE_LIST + ","
                + XPathResult.FIRST_ORDERED_NODE_TYPE + ","
                + XPathNamespace.XPATH_NAMESPACE_NODE);

        CSSValue value = new SimpleValue("red", CSSValue.CSS_CUSTOM);
        value.setCssText("blue");
        System.out.println("css=" + value.getCssValueType() + ":" + value.getCssText());

        HTMLCollection items = new OneNodeCollection(p);
        System.out.println("coll=" + items.getLength() + ":" + items.item(0).getNodeName()
                + ":" + (items.namedItem("p") == p));

        XPathNSResolver resolver = new PrefixResolver();
        System.out.println("xpns=" + resolver.lookupNamespaceURI("x"));

        XPathException ex = new XPathException(XPathException.TYPE_ERR, "bad type");
        System.out.println("xe=" + ex.code + ":" + ex.getMessage() + ":"
                + ex.getClass().getName() + ":" + (ex instanceof RuntimeException));
        System.out.println("xpconsts=" + XPathException.INVALID_EXPRESSION_ERR + ","
                + XPathException.TYPE_ERR);
    }
}
