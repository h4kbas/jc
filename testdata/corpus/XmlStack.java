import java.io.*;
import javax.xml.parsers.*;
import javax.xml.transform.*;
import javax.xml.transform.stream.*;
import javax.xml.transform.dom.*;
import org.w3c.dom.*;
import org.xml.sax.*;
import org.xml.sax.helpers.*;
import javax.xml.stream.*;
import javax.xml.xpath.*;
import javax.xml.validation.*;

public class XmlStack {
    public static void main(String[] args) throws Exception {
        String xml = "<root xmlns:x='urn:x'><book id='1'><title>Alpha</title><price>10</price></book><book id='2'><title>Beta</title><price>20</price></book><x:note>hi &amp; bye</x:note></root>";
        DocumentBuilderFactory dbf = DocumentBuilderFactory.newInstance();
        dbf.setNamespaceAware(true);
        Document doc = dbf.newDocumentBuilder().parse(new InputSource(new StringReader(xml)));
        Element root = doc.getDocumentElement();
        System.out.println("dom=" + root.getTagName() + "," + root.getElementsByTagName("book").getLength());
        Element b2 = (Element) root.getElementsByTagName("book").item(1);
        System.out.println("book=" + b2.getAttribute("id") + "," + b2.getElementsByTagName("title").item(0).getTextContent());
        Element note = (Element) root.getElementsByTagNameNS("urn:x", "note").item(0);
        System.out.println("ns=" + note.getPrefix() + "," + note.getLocalName() + "," + note.getTextContent());
        Element made = doc.createElement("made");
        made.setAttribute("v", "ok");
        made.appendChild(doc.createTextNode("text"));
        root.appendChild(made);
        StringWriter domOut = new StringWriter();
        TransformerFactory.newInstance().newTransformer().transform(new DOMSource(doc), new StreamResult(domOut));
        System.out.println("serialize=" + domOut.toString());

        Document plain = DocumentBuilderFactory.newInstance().newDocumentBuilder().parse(new InputSource(new StringReader("<p:a xmlns:p='urn:p'/>")));
        System.out.println("plain=" + plain.getDocumentElement().getTagName() + "," + plain.getDocumentElement().getLocalName());

        final StringBuilder sax = new StringBuilder();
        DefaultHandler h = new DefaultHandler() {
            public void startElement(String u, String l, String q, Attributes a) {
                sax.append("S:").append(l).append(':').append(a.getValue("id")).append(';');
            }
            public void endElement(String u, String l, String q) { sax.append("E:").append(l).append(';'); }
            public void characters(char[] c, int s, int n) {
                String t = new String(c, s, n).trim();
                if (!t.isEmpty()) sax.append("C:").append(t).append(';');
            }
        };
        SAXParserFactory spf = SAXParserFactory.newInstance();
        spf.setNamespaceAware(true);
        spf.newSAXParser().parse(new InputSource(new StringReader(xml)), h);
        System.out.println("sax=" + sax);

        XMLInputFactory xif = XMLInputFactory.newInstance();
        XMLStreamReader r = xif.createXMLStreamReader(new StringReader(xml));
        StringBuilder stax = new StringBuilder();
        while (r.hasNext()) {
            int e = r.next();
            if (e == XMLStreamConstants.START_ELEMENT) {
                stax.append("S:").append(r.getLocalName()).append(':').append(r.getAttributeCount()).append(';');
            } else if (e == XMLStreamConstants.CHARACTERS) {
                String t = r.getText().trim();
                if (!t.isEmpty()) stax.append("T:").append(t).append(';');
            } else if (e == XMLStreamConstants.END_ELEMENT) {
                stax.append("E:").append(r.getLocalName()).append(';');
            }
        }
        System.out.println("stax=" + stax);
        StringWriter wsw = new StringWriter();
        XMLStreamWriter w = XMLOutputFactory.newInstance().createXMLStreamWriter(wsw);
        w.writeStartDocument();
        w.writeStartElement("a");
        w.writeAttribute("k", "v&");
        w.writeCharacters("x<y");
        w.writeEmptyElement("b");
        w.writeEndElement();
        w.writeEndDocument();
        w.close();
        System.out.println("staxw=" + wsw.toString());

        XPath xp = XPathFactory.newInstance().newXPath();
        System.out.println("xp=" + xp.evaluate("count(//book)", doc) + ","
                + xp.evaluate("string(/root/book[@id='2']/title)", doc) + ","
                + ((Number) xp.evaluate("sum(//price)", doc, XPathConstants.NUMBER)).intValue() + ","
                + xp.evaluate("/root/book[@id='2']/title/text()", doc, XPathConstants.STRING));
        NodeList xnodes = (NodeList) xp.evaluate("//book/title", doc, XPathConstants.NODESET);
        System.out.println("xpnodes=" + xnodes.getLength() + ":" + xnodes.item(0).getTextContent() + "," + xnodes.item(1).getTextContent());
        System.out.println("xpbool=" + xp.evaluate("boolean(//book[@id='2'])", doc) + "," + xp.evaluate("name(/root/*[1])", doc));

        String xsl = "<xsl:stylesheet version='1.0' xmlns:xsl='http://www.w3.org/1999/XSL/Transform'>"
                + "<xsl:output method='xml' omit-xml-declaration='yes'/>"
                + "<xsl:template match='/'><catalog><xsl:for-each select='//book'>"
                + "<item id='{@id}'><xsl:value-of select='title'/></item></xsl:for-each>"
                + "<total><xsl:value-of select='sum(//price)'/></total></catalog></xsl:template></xsl:stylesheet>";
        Transformer tr = TransformerFactory.newInstance().newTransformer(new StreamSource(new StringReader(xsl)));
        StringWriter xsout = new StringWriter();
        tr.transform(new StreamSource(new StringReader(xml)), new StreamResult(xsout));
        System.out.println("xslt=" + xsout.toString());

        String xsd = "<xs:schema xmlns:xs='http://www.w3.org/2001/XMLSchema'>"
                + "<xs:element name='root'><xs:complexType><xs:sequence>"
                + "<xs:element name='item' maxOccurs='unbounded'><xs:complexType><xs:simpleContent>"
                + "<xs:extension base='xs:int'><xs:attribute name='id' use='required'/></xs:extension>"
                + "</xs:simpleContent></xs:complexType></xs:element>"
                + "</xs:sequence></xs:complexType></xs:element></xs:schema>";
        SchemaFactory sf = SchemaFactory.newInstance("http://www.w3.org/2001/XMLSchema");
        Schema schema = sf.newSchema(new StreamSource(new StringReader(xsd)));
        schema.newValidator().validate(new StreamSource(new StringReader("<root><item id='a'>1</item><item id='b'>2</item></root>")));
        System.out.println("schema=ok");
        try {
            schema.newValidator().validate(new StreamSource(new StringReader("<root><item id='a'>bad</item></root>")));
            System.out.println("schema=bad");
        } catch (SAXException e) {
            System.out.println("schema=reject");
        }
        System.out.println("schemaSupport=" + sf.isSchemaLanguageSupported("http://www.w3.org/2001/XMLSchema"));
    }
}
