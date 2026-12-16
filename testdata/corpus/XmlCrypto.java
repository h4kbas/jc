import javax.xml.crypto.dsig.*;
import javax.xml.crypto.dsig.dom.*;
import javax.xml.crypto.dsig.keyinfo.*;
import javax.xml.crypto.dsig.spec.*;
import javax.xml.parsers.*;
import javax.xml.transform.*;
import javax.xml.transform.dom.*;
import javax.xml.transform.stream.*;
import org.w3c.dom.*;
import javax.crypto.spec.SecretKeySpec;
import java.io.*;
import java.util.*;

public class XmlCrypto {
    public static void main(String[] args) throws Exception {
        DocumentBuilderFactory dbf = DocumentBuilderFactory.newInstance();
        dbf.setNamespaceAware(true);
        Document doc = dbf.newDocumentBuilder().parse(new ByteArrayInputStream("<doc><v>hello</v></doc>".getBytes("UTF-8")));
        XMLSignatureFactory fac = XMLSignatureFactory.getInstance("DOM");
        Reference ref = fac.newReference("", fac.newDigestMethod(DigestMethod.SHA256, null),
                Collections.singletonList(fac.newTransform(Transform.ENVELOPED, (TransformParameterSpec) null)), null, null);
        SignedInfo si = fac.newSignedInfo(
                fac.newCanonicalizationMethod(CanonicalizationMethod.INCLUSIVE, (C14NMethodParameterSpec) null),
                fac.newSignatureMethod(SignatureMethod.HMAC_SHA1, (SignatureMethodParameterSpec) null),
                Collections.singletonList(ref));
        KeyInfoFactory kif = KeyInfoFactory.getInstance();
        KeyInfo ki = kif.newKeyInfo(Collections.singletonList(kif.newKeyName("key1")));
        XMLSignature sig = fac.newXMLSignature(si, ki);
        SecretKeySpec key = new SecretKeySpec("secret".getBytes("UTF-8"), "HmacSHA1");
        sig.sign(new DOMSignContext(key, doc.getDocumentElement()));
        Node sigNode = doc.getElementsByTagNameNS(XMLSignature.XMLNS, "Signature").item(0);
        StringWriter sw = new StringWriter();
        TransformerFactory.newInstance().newTransformer().transform(new DOMSource(doc), new StreamResult(sw));
        System.out.println("signed=" + (sigNode != null) + "," + sig.getSignatureValue().getValue().length + "," + ref.getDigestValue().length);
        System.out.println("doc=" + sw.toString());
        System.out.println("digest=" + Base64.getEncoder().encodeToString(ref.getDigestValue()));
        System.out.println("sig=" + Base64.getEncoder().encodeToString(sig.getSignatureValue().getValue()));
        XMLSignature sig2 = fac.unmarshalXMLSignature(new DOMValidateContext(key, sigNode));
        System.out.println("valid=" + sig2.validate(new DOMValidateContext(key, sigNode)));
        SecretKeySpec bad = new SecretKeySpec("wrong".getBytes("UTF-8"), "HmacSHA1");
        XMLSignature sig3 = fac.unmarshalXMLSignature(new DOMValidateContext(bad, sigNode));
        System.out.println("badvalid=" + sig3.validate(new DOMValidateContext(bad, sigNode)));
        System.out.println("keyinfo=" + sig2.getKeyInfo().getContent().size() + "," + sig2.getSignedInfo().getReferences().size());
    }
}
