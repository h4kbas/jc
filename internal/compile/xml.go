package compile

import (
	"fmt"

	"github.com/h4kbas/jc/internal/classfile"
)

// Java XML/JAXP runtime surface. All public API classes are runtime builtins
// dispatching to the native XML implementation in runtime/jc_xml.c.

var xmlReq = []string{
	"javax/xml/parsers/DocumentBuilderFactory", "javax/xml/parsers/DocumentBuilder",
	"javax/xml/parsers/SAXParserFactory", "javax/xml/parsers/SAXParser",
	"javax/xml/parsers/ParserConfigurationException", "javax/xml/parsers/FactoryConfigurationError",
	"org/w3c/dom/Node", "org/w3c/dom/Element", "org/w3c/dom/Document", "org/w3c/dom/DocumentFragment",
	"org/w3c/dom/DocumentType", "org/w3c/dom/Attr", "org/w3c/dom/CharacterData", "org/w3c/dom/Text",
	"org/w3c/dom/Comment", "org/w3c/dom/CDATASection", "org/w3c/dom/ProcessingInstruction",
	"org/w3c/dom/NodeList", "org/w3c/dom/NamedNodeMap", "org/w3c/dom/DOMImplementation",
	"org/w3c/dom/DOMException", "org/w3c/dom/TypeInfo",
	"org/xml/sax/ContentHandler", "org/xml/sax/DTDHandler", "org/xml/sax/EntityResolver",
	"org/xml/sax/ErrorHandler", "org/xml/sax/LexicalHandler", "org/xml/sax/Attributes",
	"org/xml/sax/Locator", "org/xml/sax/InputSource", "org/xml/sax/DefaultHandler", "org/xml/sax/helpers/DefaultHandler",
	"org/xml/sax/XMLReader", "org/xml/sax/SAXException", "org/xml/sax/SAXParseException",
	"javax/xml/stream/XMLInputFactory", "javax/xml/stream/XMLOutputFactory",
	"javax/xml/stream/XMLStreamReader", "javax/xml/stream/XMLStreamWriter",
	"javax/xml/stream/XMLStreamException", "javax/xml/stream/Location",
	"javax/xml/namespace/QName", "javax/xml/namespace/NamespaceContext", "javax/xml/XMLConstants", "javax/xml/xpath/XPathFactory",
	"javax/xml/xpath/XPath", "javax/xml/xpath/XPathExpression", "javax/xml/xpath/XPathFactoryConfigurationException",
	"javax/xml/xpath/XPathExpressionException", "javax/xml/xpath/XPathException",
	"javax/xml/xpath/XPathVariableResolver", "javax/xml/xpath/XPathFunctionResolver",
	"javax/xml/xpath/XPathFunction",
	"javax/xml/transform/TransformerFactory", "javax/xml/transform/Transformer",
	"javax/xml/transform/Templates", "javax/xml/transform/Source", "javax/xml/transform/Result",
	"javax/xml/transform/stream/StreamSource", "javax/xml/transform/stream/StreamResult",
	"javax/xml/transform/dom/DOMSource", "javax/xml/transform/dom/DOMResult",
	"javax/xml/transform/sax/SAXSource", "javax/xml/transform/sax/SAXResult",
	"javax/xml/transform/stax/StAXSource", "javax/xml/transform/stax/StAXResult",
	"javax/xml/transform/TransformerException", "javax/xml/transform/TransformerConfigurationException",
	"javax/xml/transform/ErrorListener", "javax/xml/transform/URIResolver",
	"javax/xml/validation/SchemaFactory", "javax/xml/validation/Schema",
	"javax/xml/validation/Validator", "javax/xml/validation/ValidationException",
	"javax/xml/validation/SchemaFactoryConfigurationError",
	"javax/xml/crypto/XMLStructure", "javax/xml/crypto/KeySelector", "javax/xml/crypto/KeySelectorResult",
	"javax/xml/crypto/dsig/XMLValidateContext", "javax/xml/crypto/dsig/XMLSignContext", "javax/xml/crypto/dsig/XMLSignature$SignatureValue",
	"javax/xml/crypto/MarshalException", "javax/xml/crypto/NoSuchMechanismException",
	"javax/xml/crypto/URIReferenceException", "javax/xml/crypto/KeySelectorException",
	"javax/xml/crypto/dom/DOMSubTreeData",
	"javax/xml/crypto/dsig/XMLSignatureFactory", "javax/xml/crypto/dsig/XMLSignature",
	"javax/xml/crypto/dsig/SignedInfo", "javax/xml/crypto/dsig/Reference",
	"javax/xml/crypto/dsig/DigestMethod", "javax/xml/crypto/dsig/SignatureMethod",
	"javax/xml/crypto/dsig/CanonicalizationMethod", "javax/xml/crypto/dsig/Transform",
	"javax/xml/crypto/dsig/XMLObject", "javax/xml/crypto/dsig/SignatureValue",
	"javax/xml/crypto/dsig/XMLSignatureException", "javax/xml/crypto/dsig/TransformException",
	"javax/xml/crypto/dsig/dom/DOMSignContext", "javax/xml/crypto/dsig/dom/DOMValidateContext",
	"javax/xml/crypto/dsig/keyinfo/KeyInfoFactory", "javax/xml/crypto/dsig/keyinfo/KeyInfo",
	"javax/xml/crypto/dsig/keyinfo/KeyName", "javax/xml/crypto/dsig/spec/C14NMethodParameterSpec", "javax/xml/crypto/dsig/spec/DigestMethodParameterSpec", "javax/xml/crypto/dsig/spec/TransformParameterSpec", "javax/xml/crypto/dsig/spec/SignatureMethodParameterSpec",
	"javax/crypto/SecretKey", "javax/crypto/spec/SecretKeySpec", "java/security/Key",
	"java/util/List", "java/util/ArrayList", "java/util/Properties", "java/lang/String",
	"java/io/InputStream", "java/io/Reader", "java/io/OutputStream", "java/io/Writer",
	"java/io/File", "java/io/ByteArrayInputStream", "java/io/ByteArrayOutputStream",
	"java/io/StringReader", "java/io/StringWriter", "java/io/FileInputStream", "java/io/FileOutputStream",
	"java/lang/Boolean", "java/lang/Integer", "java/lang/Double", "java/lang/StringBuilder",
	"java/lang/IllegalArgumentException", "java/lang/IllegalStateException",
}

func init() {
	xb := func(name, super string, size int, iface bool) {
		builtinDefs[name] = builtinDef{Name: name, Super: super, Size: size, IsIface: iface}
	}
	// DOM nodes/interfaces.
	xb("org/w3c/dom/Node", "java/lang/Object", 16, true)
	for _, n := range []string{"Element", "Attr", "Document", "DocumentFragment", "DocumentType", "CharacterData", "ProcessingInstruction"} {
		xb("org/w3c/dom/"+n, "org/w3c/dom/Node", 16, true)
	}
	xb("org/w3c/dom/Text", "org/w3c/dom/CharacterData", 16, true)
	xb("org/w3c/dom/Comment", "org/w3c/dom/CharacterData", 16, true)
	xb("org/w3c/dom/CDATASection", "org/w3c/dom/Text", 16, true)
	xb("org/w3c/dom/NodeList", "java/lang/Object", 16, true)
	xb("org/w3c/dom/NamedNodeMap", "java/lang/Object", 16, true)
	xb("org/w3c/dom/DOMImplementation", "java/lang/Object", 16, true)
	xb("org/w3c/dom/DOMException", "java/lang/RuntimeException", 64, false)
	xb("org/w3c/dom/TypeInfo", "java/lang/Object", 16, true)

	// SAX interfaces/classes.
	saxIfaces := map[string][][2]string{
		"org/xml/sax/ContentHandler": {
			{"setDocumentLocator", "(Lorg/xml/sax/Locator;)V"}, {"startDocument", "()V"}, {"endDocument", "()V"},
			{"startPrefixMapping", "(Ljava/lang/String;Ljava/lang/String;)V"},
			{"endPrefixMapping", "(Ljava/lang/String;)V"},
			{"startElement", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Lorg/xml/sax/Attributes;)V"},
			{"endElement", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V"},
			{"characters", "([CII)V"}, {"ignorableWhitespace", "([CII)V"},
			{"processingInstruction", "(Ljava/lang/String;Ljava/lang/String;)V"}, {"skippedEntity", "(Ljava/lang/String;)V"}},
		"org/xml/sax/DTDHandler": {
			{"notationDecl", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V"},
			{"unparsedEntityDecl", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V"}},
		"org/xml/sax/EntityResolver": {{"resolveEntity", "(Ljava/lang/String;Ljava/lang/String;)Lorg/xml/sax/InputSource;"}},
		"org/xml/sax/ErrorHandler": {
			{"warning", "(Lorg/xml/sax/SAXParseException;)V"},
			{"error", "(Lorg/xml/sax/SAXParseException;)V"},
			{"fatalError", "(Lorg/xml/sax/SAXParseException;)V"}},
		"org/xml/sax/LexicalHandler": {
			{"startDTD", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V"},
			{"endDTD", "()V"}, {"startEntity", "(Ljava/lang/String;)V"}, {"endEntity", "(Ljava/lang/String;)V"},
			{"startCDATA", "()V"}, {"endCDATA", "()V"}, {"comment", "([CII)V"}},
		"org/xml/sax/XMLReader": {
			{"parse", "(Lorg/xml/sax/InputSource;)V"}, {"setContentHandler", "(Lorg/xml/sax/ContentHandler;)V"},
			{"getContentHandler", "()Lorg/xml/sax/ContentHandler;"},
			{"setErrorHandler", "(Lorg/xml/sax/ErrorHandler;)V"}, {"getErrorHandler", "()Lorg/xml/sax/ErrorHandler;"}},
	}
	for n, ms := range saxIfaces {
		builtinDefs[n] = builtinDef{Name: n, Super: "java/lang/Object", Size: 16, IsIface: true, Methods: ms}
	}
	for _, n := range []string{"Attributes", "Locator"} {
		xb("org/xml/sax/"+n, "java/lang/Object", 16, true)
	}
	xb("org/xml/sax/InputSource", "java/lang/Object", 16, false)
	xb("org/xml/sax/DefaultHandler", "java/lang/Object", 16, false)
	xb("org/xml/sax/helpers/DefaultHandler", "java/lang/Object", 16, false)
	xb("org/xml/sax/SAXException", "java/lang/Exception", 64, false)
	xb("org/xml/sax/SAXParseException", "org/xml/sax/SAXException", 64, false)
	for _, n := range []string{"org/xml/sax/DefaultHandler", "org/xml/sax/helpers/DefaultHandler"} {
		builtinIfaces[n] = []string{
			"org/xml/sax/ContentHandler", "org/xml/sax/DTDHandler",
			"org/xml/sax/EntityResolver", "org/xml/sax/ErrorHandler",
		}
	}

	// Parsers.
	xb("javax/xml/parsers/DocumentBuilderFactory", "java/lang/Object", 16, false)
	xb("javax/xml/parsers/DocumentBuilder", "java/lang/Object", 16, false)
	xb("javax/xml/parsers/SAXParserFactory", "java/lang/Object", 16, false)
	xb("javax/xml/parsers/SAXParser", "java/lang/Object", 16, false)
	xb("javax/xml/parsers/ParserConfigurationException", "java/lang/Exception", 64, false)
	xb("javax/xml/parsers/FactoryConfigurationError", "java/lang/Error", 64, false)

	// StAX.
	xb("javax/xml/stream/XMLInputFactory", "java/lang/Object", 16, false)
	xb("javax/xml/stream/XMLOutputFactory", "java/lang/Object", 16, false)
	xb("javax/xml/stream/XMLStreamReader", "java/lang/Object", 16, true)
	xb("javax/xml/stream/XMLStreamWriter", "java/lang/Object", 16, true)
	xb("javax/xml/stream/Location", "java/lang/Object", 16, true)
	xb("javax/xml/stream/XMLStreamException", "java/lang/Exception", 64, false)

	// Namespaces/QName.
	xb("javax/xml/namespace/QName", "java/lang/Object", 16, false)
	xb("javax/xml/XMLConstants", "java/lang/Object", 16, false)
	builtinDefs["javax/xml/namespace/NamespaceContext"] = builtinDef{Name: "javax/xml/namespace/NamespaceContext", Super: "java/lang/Object", Size: 16, IsIface: true,
		Methods: [][2]string{{"getNamespaceURI", "(Ljava/lang/String;)Ljava/lang/String;"},
			{"getPrefix", "(Ljava/lang/String;)Ljava/lang/String;"},
			{"getPrefixes", "(Ljava/lang/String;)Ljava/util/Iterator;"}}}

	// XPath.
	xb("javax/xml/xpath/XPathFactory", "java/lang/Object", 16, false)
	xb("javax/xml/xpath/XPath", "java/lang/Object", 16, true)
	xb("javax/xml/xpath/XPathExpression", "java/lang/Object", 16, true)
	for _, n := range []string{"XPathException", "XPathExpressionException", "XPathFactoryConfigurationException"} {
		xb("javax/xml/xpath/"+n, "java/lang/Exception", 64, false)
	}
	builtinDefs["javax/xml/xpath/XPathException"] = builtinDef{Name: "javax/xml/xpath/XPathException", Super: "java/lang/Exception", Size: 64}
	builtinDefs["javax/xml/xpath/XPathExpressionException"] = builtinDef{Name: "javax/xml/xpath/XPathExpressionException", Super: "javax/xml/xpath/XPathException", Size: 64}
	builtinDefs["javax/xml/xpath/XPathFactoryConfigurationException"] = builtinDef{Name: "javax/xml/xpath/XPathFactoryConfigurationException", Super: "javax/xml/xpath/XPathException", Size: 64}
	builtinDefs["javax/xml/xpath/XPathVariableResolver"] = builtinDef{Name: "javax/xml/xpath/XPathVariableResolver", Super: "java/lang/Object", Size: 16, IsIface: true,
		Methods: [][2]string{{"resolveVariable", "(Ljavax/xml/namespace/QName;)Ljava/lang/Object;"}}}
	builtinDefs["javax/xml/xpath/XPathFunctionResolver"] = builtinDef{Name: "javax/xml/xpath/XPathFunctionResolver", Super: "java/lang/Object", Size: 16, IsIface: true,
		Methods: [][2]string{{"resolveFunction", "(Ljavax/xml/namespace/QName;I)Ljavax/xml/xpath/XPathFunction;"}}}
	builtinDefs["javax/xml/xpath/XPathFunction"] = builtinDef{Name: "javax/xml/xpath/XPathFunction", Super: "java/lang/Object", Size: 16, IsIface: true,
		Methods: [][2]string{{"evaluate", "(Ljava/util/List;)Ljava/lang/Object;"}}}

	// Transform.
	xb("javax/xml/transform/TransformerFactory", "java/lang/Object", 16, false)
	xb("javax/xml/transform/Transformer", "java/lang/Object", 16, false)
	xb("javax/xml/transform/Templates", "java/lang/Object", 16, true)
	xb("javax/xml/transform/Source", "java/lang/Object", 16, true)
	xb("javax/xml/transform/Result", "java/lang/Object", 16, true)
	for _, n := range []string{"stream/StreamSource", "stream/StreamResult", "dom/DOMSource", "dom/DOMResult",
		"sax/SAXSource", "sax/SAXResult", "stax/StAXSource", "stax/StAXResult"} {
		xb("javax/xml/transform/"+n, "java/lang/Object", 16, false)
	}
	builtinIfaces["javax/xml/transform/stream/StreamSource"] = []string{"javax/xml/transform/Source"}
	builtinIfaces["javax/xml/transform/dom/DOMSource"] = []string{"javax/xml/transform/Source"}
	builtinIfaces["javax/xml/transform/sax/SAXSource"] = []string{"javax/xml/transform/Source"}
	builtinIfaces["javax/xml/transform/stax/StAXSource"] = []string{"javax/xml/transform/Source"}
	builtinIfaces["javax/xml/transform/stream/StreamResult"] = []string{"javax/xml/transform/Result"}
	builtinIfaces["javax/xml/transform/dom/DOMResult"] = []string{"javax/xml/transform/Result"}
	builtinIfaces["javax/xml/transform/sax/SAXResult"] = []string{"javax/xml/transform/Result"}
	builtinIfaces["javax/xml/transform/stax/StAXResult"] = []string{"javax/xml/transform/Result"}
	xb("javax/xml/transform/TransformerException", "java/lang/Exception", 64, false)
	builtinDefs["javax/xml/transform/TransformerConfigurationException"] = builtinDef{Name: "javax/xml/transform/TransformerConfigurationException", Super: "javax/xml/transform/TransformerException", Size: 64}
	xb("javax/xml/transform/ErrorListener", "java/lang/Object", 16, true)
	xb("javax/xml/transform/URIResolver", "java/lang/Object", 16, true)
	builtinDefs["javax/xml/transform/ErrorListener"] = builtinDef{Name: "javax/xml/transform/ErrorListener", Super: "java/lang/Object", Size: 16, IsIface: true,
		Methods: [][2]string{{"warning", "(Ljavax/xml/transform/TransformerException;)V"},
			{"error", "(Ljavax/xml/transform/TransformerException;)V"},
			{"fatalError", "(Ljavax/xml/transform/TransformerException;)V"}}}
	builtinDefs["javax/xml/transform/URIResolver"] = builtinDef{Name: "javax/xml/transform/URIResolver", Super: "java/lang/Object", Size: 16, IsIface: true,
		Methods: [][2]string{{"resolve", "(Ljava/lang/String;Ljava/lang/String;)Ljavax/xml/transform/Source;"}}}

	// Validation.
	xb("javax/xml/validation/SchemaFactory", "java/lang/Object", 16, false)
	xb("javax/xml/validation/Schema", "java/lang/Object", 16, false)
	xb("javax/xml/validation/Validator", "java/lang/Object", 16, false)
	xb("javax/xml/validation/ValidationException", "java/lang/Exception", 64, false)
	xb("javax/xml/validation/SchemaFactoryConfigurationError", "java/lang/Error", 64, false)

	// XML crypto.
	for _, n := range []string{"XMLStructure", "KeySelectorResult"} {
		xb("javax/xml/crypto/"+n, "java/lang/Object", 16, true)
	}
	xb("javax/xml/crypto/dsig/XMLValidateContext", "java/lang/Object", 16, true)
	xb("javax/xml/crypto/dsig/XMLSignContext", "java/lang/Object", 16, true)
	xb("javax/xml/crypto/dsig/XMLSignature$SignatureValue", "java/lang/Object", 16, true)
	xb("javax/xml/crypto/KeySelector", "java/lang/Object", 16, true)
	builtinDefs["javax/xml/crypto/KeySelector"] = builtinDef{Name: "javax/xml/crypto/KeySelector", Super: "java/lang/Object", Size: 16, IsIface: true,
		Methods: [][2]string{{"select", "(Ljavax/xml/crypto/dsig/XMLValidateContext;)Ljavax/xml/crypto/KeySelectorResult;"}}}
	builtinDefs["javax/xml/crypto/KeySelectorResult"] = builtinDef{Name: "javax/xml/crypto/KeySelectorResult", Super: "java/lang/Object", Size: 16, IsIface: true,
		Methods: [][2]string{{"getKey", "()Ljava/security/Key;"}}}
	for _, n := range []string{"MarshalException", "URIReferenceException", "KeySelectorException"} {
		xb("javax/xml/crypto/"+n, "java/lang/Exception", 64, false)
	}
	xb("javax/xml/crypto/NoSuchMechanismException", "java/lang/RuntimeException", 64, false)
	xb("javax/xml/crypto/dom/DOMSubTreeData", "java/lang/Object", 16, false)
	xb("javax/xml/crypto/dsig/XMLSignatureFactory", "java/lang/Object", 16, false)
	xb("javax/xml/crypto/dsig/XMLSignature", "java/lang/Object", 16, false)
	for _, n := range []string{"SignedInfo", "Reference", "DigestMethod", "SignatureMethod",
		"CanonicalizationMethod", "Transform", "XMLObject", "SignatureValue"} {
		builtinDefs["javax/xml/crypto/dsig/"+n] = builtinDef{Name: "javax/xml/crypto/dsig/" + n, Super: "java/lang/Object", Size: 16, IsIface: true}
	}
	// Getter methods are used for casts/reflective dispatch in signatures.
	builtinDefs["javax/xml/crypto/dsig/DigestMethod"] = builtinDef{Name: "javax/xml/crypto/dsig/DigestMethod", Super: "java/lang/Object", Size: 16, IsIface: true,
		Methods: [][2]string{{"getAlgorithm", "()Ljava/lang/String;"}, {"getParameters", "()Ljava/security/spec/AlgorithmParameterSpec;"}}}
	builtinDefs["javax/xml/crypto/dsig/CanonicalizationMethod"] = builtinDef{Name: "javax/xml/crypto/dsig/CanonicalizationMethod", Super: "java/lang/Object", Size: 16, IsIface: true,
		Methods: [][2]string{{"getAlgorithm", "()Ljava/lang/String;"}, {"getParameters", "()Ljava/security/spec/AlgorithmParameterSpec;"}}}
	builtinDefs["javax/xml/crypto/dsig/SignatureMethod"] = builtinDef{Name: "javax/xml/crypto/dsig/SignatureMethod", Super: "java/lang/Object", Size: 16, IsIface: true,
		Methods: [][2]string{{"getAlgorithm", "()Ljava/lang/String;"}, {"getParameters", "()Ljava/security/spec/AlgorithmParameterSpec;"}}}
	builtinDefs["javax/xml/crypto/dsig/Transform"] = builtinDef{Name: "javax/xml/crypto/dsig/Transform", Super: "java/lang/Object", Size: 16, IsIface: true,
		Methods: [][2]string{{"getAlgorithm", "()Ljava/lang/String;"}, {"getParameters", "()Ljava/security/spec/AlgorithmParameterSpec;"}}}
	builtinDefs["javax/xml/crypto/dsig/Reference"] = builtinDef{Name: "javax/xml/crypto/dsig/Reference", Super: "java/lang/Object", Size: 16, IsIface: true,
		Methods: [][2]string{{"getURI", "()Ljava/lang/String;"}, {"getDigestValue", "()[B"}, {"getDigestMethod", "()Ljavax/xml/crypto/dsig/DigestMethod;"},
			{"getTransforms", "()Ljava/util/List;"}, {"getType", "()Ljava/lang/String;"}, {"getId", "()Ljava/lang/String;"},
			{"validate", "(Ljavax/xml/crypto/dsig/XMLValidateContext;)Z"}}}
	builtinDefs["javax/xml/crypto/dsig/SignedInfo"] = builtinDef{Name: "javax/xml/crypto/dsig/SignedInfo", Super: "java/lang/Object", Size: 16, IsIface: true,
		Methods: [][2]string{{"getCanonicalizationMethod", "()Ljavax/xml/crypto/dsig/CanonicalizationMethod;"},
			{"getSignatureMethod", "()Ljavax/xml/crypto/dsig/SignatureMethod;"}, {"getReferences", "()Ljava/util/List;"},
			{"getId", "()Ljava/lang/String;"}, {"getObjects", "()Ljava/util/List;"}}}
	builtinDefs["javax/xml/crypto/dsig/SignatureValue"] = builtinDef{Name: "javax/xml/crypto/dsig/SignatureValue", Super: "java/lang/Object", Size: 16, IsIface: true,
		Methods: [][2]string{{"getValue", "()[B"}, {"getId", "()Ljava/lang/String;"}, {"validate", "(Ljavax/xml/crypto/dsig/XMLValidateContext;)Z"}}}
	builtinDefs["javax/xml/crypto/dsig/XMLObject"] = builtinDef{Name: "javax/xml/crypto/dsig/XMLObject", Super: "java/lang/Object", Size: 16, IsIface: true,
		Methods: [][2]string{{"getContent", "()Ljava/util/List;"}, {"getId", "()Ljava/lang/String;"}, {"getMimeType", "()Ljava/lang/String;"}, {"getEncoding", "()Ljava/lang/String;"}}}
	for _, n := range []string{"XMLSignatureException", "TransformException"} {
		xb("javax/xml/crypto/dsig/"+n, "java/lang/Exception", 64, false)
	}
	xb("javax/xml/crypto/dsig/dom/DOMSignContext", "javax/xml/crypto/dsig/XMLSignContext", 16, false)
	xb("javax/xml/crypto/dsig/dom/DOMValidateContext", "javax/xml/crypto/dsig/XMLValidateContext", 16, false)
	xb("javax/xml/crypto/dsig/keyinfo/KeyInfoFactory", "java/lang/Object", 16, false)
	builtinDefs["javax/xml/crypto/dsig/keyinfo/KeyInfo"] = builtinDef{Name: "javax/xml/crypto/dsig/keyinfo/KeyInfo", Super: "java/lang/Object", Size: 16, IsIface: true,
		Methods: [][2]string{{"getContent", "()Ljava/util/List;"}, {"getId", "()Ljava/lang/String;"}}}
	builtinDefs["javax/xml/crypto/dsig/keyinfo/KeyName"] = builtinDef{Name: "javax/xml/crypto/dsig/keyinfo/KeyName", Super: "java/lang/Object", Size: 16, IsIface: true,
		Methods: [][2]string{{"getName", "()Ljava/lang/String;"}}}
	xb("javax/xml/validation/ValidatorHandler", "java/lang/Object", 16, false)
	xb("javax/xml/stream/XMLEventReader", "java/lang/Object", 16, true)
	xb("javax/xml/stream/XMLEventWriter", "java/lang/Object", 16, true)
	xb("org/w3c/dom/ls/LSResourceResolver", "java/lang/Object", 16, true)
	xb("javax/xml/validation/TypeInfoProvider", "java/lang/Object", 16, false)
	for _, n := range []string{"DigestMethodParameterSpec", "TransformParameterSpec", "SignatureMethodParameterSpec", "C14NMethodParameterSpec"} {
		xb("javax/xml/crypto/dsig/spec/"+n, "java/lang/Object", 16, true)
	}
	xb("javax/crypto/spec/SecretKeySpec", "javax/crypto/SecretKey", 16, false)
	xb("javax/crypto/SecretKey", "java/security/Key", 16, true)
	xb("java/security/Key", "java/lang/Object", 16, true)
	builtinIfaces["javax/crypto/spec/SecretKeySpec"] = []string{"javax/crypto/SecretKey", "java/security/Key"}

	// Static constants.
	for k, v := range xmlIntConstDefs {
		staticKinds[k] = fmt.Sprintf("lit_%d", v)
	}
	for id, c := range xmlStringConstDefs {
		staticKinds[c.owner+"."+c.field] = fmt.Sprintf("xml_str_%d", id)
		if c.owner == "javax/xml/namespace/XMLConstants" {
			staticKinds["javax/xml/XMLConstants."+c.field] = fmt.Sprintf("xml_str_%d", id)
		}
	}
	for i, field := range []string{"NUMBER", "STRING", "BOOLEAN", "NODESET", "NODE"} {
		staticKinds["javax/xml/xpath/XPathConstants."+field] = fmt.Sprintf("xml_qname_%d", i)
	}
	builtinIfaces["org/w3c/dom/Element"] = []string{"org/w3c/dom/Node"}
	builtinIfaces["org/w3c/dom/Document"] = []string{"org/w3c/dom/Node"}
	builtinIfaces["org/w3c/dom/Attr"] = []string{"org/w3c/dom/Node"}
	builtinIfaces["org/w3c/dom/Text"] = []string{"org/w3c/dom/CharacterData", "org/w3c/dom/Node"}
	builtinIfaces["org/w3c/dom/Comment"] = []string{"org/w3c/dom/CharacterData", "org/w3c/dom/Node"}
	builtinIfaces["org/w3c/dom/CDATASection"] = []string{"org/w3c/dom/Text", "org/w3c/dom/CharacterData", "org/w3c/dom/Node"}
	builtinIfaces["org/w3c/dom/CharacterData"] = []string{"org/w3c/dom/Node"}
	builtinIfaces["javax/xml/transform/stream/StreamSource"] = []string{"javax/xml/transform/Source"}
	builtinIfaces["javax/xml/transform/dom/DOMSource"] = []string{"javax/xml/transform/Source"}
	builtinIfaces["javax/xml/transform/stream/StreamResult"] = []string{"javax/xml/transform/Result"}
	builtinIfaces["javax/xml/transform/dom/DOMResult"] = []string{"javax/xml/transform/Result"}
	builtinIfaces["javax/xml/transform/sax/SAXSource"] = []string{"javax/xml/transform/Source"}
	builtinIfaces["javax/xml/transform/sax/SAXResult"] = []string{"javax/xml/transform/Result"}
	builtinIfaces["javax/xml/transform/stax/StAXSource"] = []string{"javax/xml/transform/Source"}
	builtinIfaces["javax/xml/transform/stax/StAXResult"] = []string{"javax/xml/transform/Result"}
}

var xmlOpIDs = map[string]int{
	"node_getNodeName":                                0,
	"node_getNodeValue":                               1,
	"node_setNodeValue":                               2,
	"node_getNodeType":                                3,
	"node_getParentNode":                              4,
	"node_getChildNodes":                              5,
	"node_getFirstChild":                              6,
	"node_getLastChild":                               7,
	"node_getPreviousSibling":                         8,
	"node_getNextSibling":                             9,
	"node_getAttributes":                              10,
	"node_getOwnerDocument":                           11,
	"node_insertBefore":                               12,
	"node_replaceChild":                               13,
	"node_removeChild":                                14,
	"node_appendChild":                                15,
	"node_hasChildNodes":                              16,
	"node_cloneNode":                                  17,
	"node_normalize":                                  18,
	"node_getNamespaceURI":                            19,
	"node_getPrefix":                                  20,
	"node_setPrefix":                                  21,
	"node_getLocalName":                               22,
	"node_hasAttributes":                              23,
	"node_getTextContent":                             24,
	"node_setTextContent":                             25,
	"node_isSameNode":                                 26,
	"node_lookupNamespaceURI":                         27,
	"node_lookupPrefix":                               28,
	"node_isDefaultNamespace":                         29,
	"node_getBaseURI":                                 30,
	"node_compareDocumentPosition":                    31,
	"node_getFeature":                                 32,
	"node_getUserData":                                33,
	"node_setUserData":                                34,
	"elem_getTagName":                                 35,
	"elem_getAttribute":                               36,
	"elem_setAttribute":                               37,
	"elem_removeAttribute":                            38,
	"elem_hasAttribute":                               39,
	"elem_getAttributeNode":                           40,
	"elem_setAttributeNode":                           41,
	"elem_removeAttributeNode":                        42,
	"elem_getElementsByTagName":                       43,
	"elem_getAttributeNS":                             44,
	"elem_setAttributeNS":                             45,
	"elem_removeAttributeNS":                          46,
	"elem_hasAttributeNS":                             47,
	"elem_getAttributeNodeNS":                         48,
	"elem_setAttributeNodeNS":                         49,
	"elem_getElementsByTagNameNS":                     50,
	"elem_setIdAttribute":                             51,
	"elem_setIdAttributeNS":                           52,
	"elem_getSchemaTypeInfo":                          53,
	"attr_getName":                                    54,
	"attr_getValue":                                   55,
	"attr_setValue":                                   56,
	"attr_getOwnerElement":                            57,
	"attr_getSpecified":                               58,
	"attr_isId":                                       59,
	"cdata_getData":                                   60,
	"cdata_setData":                                   61,
	"cdata_getLength":                                 62,
	"cdata_substringData":                             63,
	"cdata_appendData":                                64,
	"cdata_insertData":                                65,
	"cdata_deleteData":                                66,
	"cdata_replaceData":                               67,
	"text_splitText":                                  68,
	"text_getWholeText":                               69,
	"text_isElementContentWhitespace":                 70,
	"doc_getDocumentElement":                          71,
	"doc_getDoctype":                                  72,
	"doc_getImplementation":                           73,
	"doc_createElement":                               74,
	"doc_createElementNS":                             75,
	"doc_createTextNode":                              76,
	"doc_createComment":                               77,
	"doc_createCDATASection":                          78,
	"doc_createProcessingInstruction":                 79,
	"doc_createAttribute":                             80,
	"doc_createAttributeNS":                           81,
	"doc_createDocumentFragment":                      82,
	"doc_getElementsByTagName":                        83,
	"doc_getElementsByTagNameNS":                      84,
	"doc_importNode":                                  85,
	"doc_adoptNode":                                   86,
	"doc_getElementById":                              87,
	"doc_renameNode":                                  88,
	"doc_normalizeDocument":                           89,
	"domimpl_createDocument":                          90,
	"domimpl_hasFeature":                              91,
	"nodelist_getLength":                              92,
	"nodelist_item":                                   93,
	"nnm_getLength":                                   94,
	"nnm_item":                                        95,
	"nnm_getNamedItem":                                96,
	"nnm_setNamedItem":                                97,
	"nnm_removeNamedItem":                             98,
	"nnm_getNamedItemNS":                              99,
	"nnm_removeNamedItemNS":                           100,
	"nnm_setNamedItemNS":                              101,
	"domexc_getCode":                                  102,
	"xml_struct_noop":                                 103,
	"exc_init_msg":                                    104,
	"exc_init_msg_cause":                              105,
	"exc_getCause2":                                   106,
	"exc_getMessage2":                                 107,
	"exc_toString2":                                   108,
	"sax_inputsource_init0":                           109,
	"sax_inputsource_init_sysid":                      110,
	"sax_inputsource_init_stream":                     111,
	"sax_inputsource_init_reader":                     112,
	"sax_inputsource_setPublicId":                     113,
	"sax_inputsource_getPublicId":                     114,
	"sax_inputsource_setSystemId":                     115,
	"sax_inputsource_getSystemId":                     116,
	"sax_inputsource_setEncoding":                     117,
	"sax_inputsource_getEncoding":                     118,
	"sax_inputsource_setByteStream":                   119,
	"sax_inputsource_getByteStream":                   120,
	"sax_inputsource_setCharacterStream":              121,
	"sax_inputsource_getCharacterStream":              122,
	"sax_attrs_getLength":                             123,
	"sax_attrs_getValue_i":                            124,
	"sax_attrs_getType_i":                             125,
	"sax_attrs_getQName_i":                            126,
	"sax_attrs_getValue_name":                         127,
	"sax_attrs_getValue_ns":                           128,
	"sax_attrs_getType_name":                          129,
	"sax_attrs_getType_ns":                            130,
	"sax_attrs_getIndex_name":                         131,
	"sax_attrs_getIndex_ns":                           132,
	"sax_attrs_getLocalName_i":                        133,
	"sax_attrs_getURI_i":                              134,
	"sax_locator_getPublicId":                         135,
	"sax_locator_getSystemId":                         136,
	"sax_locator_getLineNumber":                       137,
	"sax_locator_getColumnNumber":                     138,
	"sax_default_resolveEntity":                       139,
	"sax_default_error":                               140,
	"sax_factory_newInstance":                         141,
	"sax_factory_setNamespaceAware":                   142,
	"sax_factory_isNamespaceAware":                    143,
	"sax_factory_setValidating":                       144,
	"sax_factory_isValidating":                        145,
	"sax_factory_setFeature":                          146,
	"sax_factory_getFeature":                          147,
	"sax_factory_setXIncludeAware":                    148,
	"sax_factory_setSchema":                           149,
	"sax_factory_newSAXParser":                        150,
	"sax_parser_parse_inputsource":                    151,
	"sax_parser_parse_string":                         152,
	"sax_parser_parse_stream":                         153,
	"sax_parser_parse_file":                           154,
	"sax_parser_getXMLReader":                         155,
	"sax_parser_getProperty":                          156,
	"sax_parser_setProperty":                          157,
	"sax_parser_isNamespaceAware":                     158,
	"sax_parser_isValidating":                         159,
	"sax_parser_setFeature":                           160,
	"sax_parser_getFeature":                           161,
	"sax_parser_reset":                                162,
	"xmlreader_parse":                                 163,
	"xmlreader_parse_systemId":                        164,
	"xmlreader_setContentHandler":                     165,
	"xmlreader_getContentHandler":                     166,
	"xmlreader_setErrorHandler":                       167,
	"xmlreader_getErrorHandler":                       168,
	"xmlreader_setDTDHandler":                         169,
	"xmlreader_setEntityResolver":                     170,
	"xmlreader_setFeature":                            171,
	"xmlreader_getFeature":                            172,
	"xmlreader_setProperty":                           173,
	"xmlreader_getProperty":                           174,
	"stax_in_factory_newInstance":                     175,
	"stax_in_factory_newFactory":                      176,
	"stax_in_factory_setProperty":                     177,
	"stax_in_factory_getProperty":                     178,
	"stax_in_factory_setNamespaceAware":               179,
	"stax_in_factory_isNamespaceAware":                180,
	"stax_in_factory_setCoalescing":                   181,
	"stax_in_factory_isCoalescing":                    182,
	"stax_in_factory_setValidating":                   183,
	"stax_in_factory_isValidating":                    184,
	"stax_in_factory_setSupportDTD":                   185,
	"stax_in_factory_isSupportDTD":                    186,
	"stax_in_factory_create_stream":                   187,
	"stax_in_factory_create_stream_enc":               188,
	"stax_in_factory_create_stream_reader":            189,
	"stax_in_factory_create_stream_sid_stream":        190,
	"stax_in_factory_create_stream_sid_reader":        191,
	"stax_in_factory_create_stream_str":               192,
	"stax_reader_hasNext":                             193,
	"stax_reader_next":                                194,
	"stax_reader_nextTag":                             195,
	"stax_reader_getEventType":                        196,
	"stax_reader_getName":                             197,
	"stax_reader_getLocalName":                        198,
	"stax_reader_getPrefix":                           199,
	"stax_reader_getNamespaceURI":                     200,
	"stax_reader_isStartElement":                      201,
	"stax_reader_isEndElement":                        202,
	"stax_reader_isCharacters":                        203,
	"stax_reader_isWhiteSpace":                        204,
	"stax_reader_isStartDocument":                     205,
	"stax_reader_isEndDocument":                       206,
	"stax_reader_getText":                             207,
	"stax_reader_getTextCharacters":                   208,
	"stax_reader_getTextCharacters_range":             209,
	"stax_reader_getTextLength":                       210,
	"stax_reader_getTextStart":                        211,
	"stax_reader_getElementText":                      212,
	"stax_reader_getAttributeCount":                   213,
	"stax_reader_getAttributeName":                    214,
	"stax_reader_getAttributeValue_i":                 215,
	"stax_reader_getAttributeValue_ns":                216,
	"stax_reader_getAttributeLocalName":               217,
	"stax_reader_getAttributePrefix":                  218,
	"stax_reader_getAttributeNamespace":               219,
	"stax_reader_getNamespaceCount":                   220,
	"stax_reader_getNamespacePrefix":                  221,
	"stax_reader_getNamespaceURI_i":                   222,
	"stax_reader_getLocation":                         223,
	"stax_reader_close":                               224,
	"stax_reader_getProperty":                         225,
	"stax_out_factory_newInstance":                    226,
	"stax_out_factory_newFactory":                     227,
	"stax_out_factory_setProperty":                    228,
	"stax_out_factory_getProperty":                    229,
	"stax_out_factory_isPropertySupported":            230,
	"stax_out_factory_create_writer":                  231,
	"stax_out_factory_create_writer_stream":           232,
	"stax_out_factory_create_writer_stream_enc":       233,
	"stax_writer_writeStartDocument":                  234,
	"stax_writer_writeStartDocument_ver":              235,
	"stax_writer_writeStartDocument_ver_enc":          236,
	"stax_writer_writeEndDocument":                    237,
	"stax_writer_writeStartElement":                   238,
	"stax_writer_writeStartElement_ns":                239,
	"stax_writer_writeStartElement_ns2":               240,
	"stax_writer_writeEmptyElement":                   241,
	"stax_writer_writeEmptyElement_ns":                242,
	"stax_writer_writeEmptyElement_ns2":               243,
	"stax_writer_writeEndElement":                     244,
	"stax_writer_writeAttribute":                      245,
	"stax_writer_writeAttribute_ns":                   246,
	"stax_writer_writeAttribute_ns2":                  247,
	"stax_writer_writeNamespace":                      248,
	"stax_writer_writeDefaultNamespace":               249,
	"stax_writer_writeCharacters":                     250,
	"stax_writer_writeCharacters_range":               251,
	"stax_writer_writeCData":                          252,
	"stax_writer_writeComment":                        253,
	"stax_writer_writePI":                             254,
	"stax_writer_writePI_data":                        255,
	"stax_writer_writeEntityRef":                      256,
	"stax_writer_writeDTD":                            257,
	"stax_writer_flush":                               258,
	"stax_writer_close":                               259,
	"stax_location_getLineNumber":                     260,
	"stax_location_getColumnNumber":                   261,
	"stax_location_getCharacterOffset":                262,
	"stax_location_getPublicId":                       263,
	"stax_location_getSystemId":                       264,
	"qname_init_local":                                265,
	"qname_init_ns":                                   266,
	"qname_init_prefix":                               267,
	"qname_getNamespaceURI":                           268,
	"qname_getLocalPart":                              269,
	"qname_getPrefix":                                 270,
	"qname_toString":                                  271,
	"qname_equals":                                    272,
	"qname_hashCode":                                  273,
	"qname_valueOf":                                   274,
	"xpath_factory_newInstance":                       275,
	"xpath_factory_newInstance_uri":                   276,
	"xpath_factory_newXPath":                          277,
	"xpath_factory_setFeature":                        278,
	"xpath_factory_getFeature":                        279,
	"xpath_factory_setNamespaceContext":               280,
	"xpath_factory_getNamespaceContext":               281,
	"xpath_factory_setVariableResolver":               282,
	"xpath_factory_getVariableResolver":               283,
	"xpath_factory_setXPathFunctionResolver":          284,
	"xpath_factory_getXPathFunctionResolver":          285,
	"xpath_compile":                                   286,
	"xpath_evaluate_obj_qname":                        287,
	"xpath_evaluate_obj":                              288,
	"xpath_evaluate_inputsource":                      289,
	"xpath_evaluate_expr_obj_qname":                   290,
	"xpath_evaluate_expr_obj":                         291,
	"xpath_setNamespaceContext":                       292,
	"xpath_getNamespaceContext":                       293,
	"xpath_setVariableResolver":                       294,
	"xpath_getVariableResolver":                       295,
	"xpath_setXPathFunctionResolver":                  296,
	"xpath_getXPathFunctionResolver":                  297,
	"xpath_reset":                                     298,
	"xp_expr_evaluate_obj_qname":                      299,
	"xp_expr_evaluate_obj":                            300,
	"xp_expr_evaluate_inputsource_qname":              301,
	"xp_expr_evaluate_inputsource":                    302,
	"xpath_other_noop":                                303,
	"tf_factory_newInstance":                          304,
	"tf_factory_newInstance_uri":                      305,
	"tf_factory_setFeature":                           306,
	"tf_factory_getFeature":                           307,
	"tf_factory_setAttribute":                         308,
	"tf_factory_getAttribute":                         309,
	"tf_factory_newTransformer":                       310,
	"tf_factory_newTransformer_source":                311,
	"tf_factory_newTemplates":                         312,
	"tf_factory_setURIResolver":                       313,
	"tf_factory_getURIResolver":                       314,
	"tf_factory_setErrorListener":                     315,
	"tf_factory_getErrorListener":                     316,
	"tf_factory_getAssociatedStylesheet":              317,
	"transformer_transform":                           318,
	"transformer_getOutputProperties":                 319,
	"transformer_setOutputProperty":                   320,
	"transformer_getOutputProperty":                   321,
	"transformer_setParameter":                        322,
	"transformer_getParameter":                        323,
	"transformer_clearParameters":                     324,
	"transformer_reset":                               325,
	"transformer_setURIResolver":                      326,
	"transformer_getURIResolver":                      327,
	"transformer_setErrorListener":                    328,
	"transformer_getErrorListener":                    329,
	"templates_newTransformer":                        330,
	"templates_getOutputProperties":                   331,
	"streamsource_init0":                              332,
	"streamsource_init_sysid":                         333,
	"streamsource_init_file":                          334,
	"streamsource_init_stream":                        335,
	"streamsource_init_reader":                        336,
	"streamsource_setSystemId":                        337,
	"streamsource_getSystemId":                        338,
	"streamsource_setInputStream":                     339,
	"streamsource_getInputStream":                     340,
	"streamsource_setReader":                          341,
	"streamsource_getReader":                          342,
	"streamsource_setPublicId":                        343,
	"streamsource_getPublicId":                        344,
	"streamresult_init0":                              345,
	"streamresult_init_sysid":                         346,
	"streamresult_init_file":                          347,
	"streamresult_init_stream":                        348,
	"streamresult_init_writer":                        349,
	"streamresult_setSystemId":                        350,
	"streamresult_getSystemId":                        351,
	"streamresult_setOutputStream":                    352,
	"streamresult_getOutputStream":                    353,
	"streamresult_setWriter":                          354,
	"streamresult_getWriter":                          355,
	"domsource_init0":                                 356,
	"domsource_init_node":                             357,
	"domsource_setNode":                               358,
	"domsource_getNode":                               359,
	"domsource_setSystemId":                           360,
	"domsource_getSystemId":                           361,
	"domresult_init0":                                 362,
	"domresult_init_node":                             363,
	"domresult_init_node_sysid":                       364,
	"domresult_setNode":                               365,
	"domresult_getNode":                               366,
	"domresult_setSystemId":                           367,
	"domresult_getSystemId":                           368,
	"domresult_setNextSibling":                        369,
	"domresult_getNextSibling":                        370,
	"saxsource_init0":                                 371,
	"saxsource_init_inputsource":                      372,
	"saxsource_getInputSource":                        373,
	"saxsource_setInputSource":                        374,
	"saxsource_setSystemId":                           375,
	"saxsource_getSystemId":                           376,
	"saxresult_init0":                                 377,
	"saxresult_init_handler":                          378,
	"saxresult_setHandler":                            379,
	"saxresult_getHandler":                            380,
	"saxresult_setSystemId":                           381,
	"saxresult_getSystemId":                           382,
	"staxsource_init0":                                383,
	"staxsource_init_reader":                          384,
	"staxsource_getXMLStreamReader":                   385,
	"staxsource_getXMLEventReader":                    386,
	"staxresult_init0":                                387,
	"staxresult_init_writer":                          388,
	"staxresult_init_streamwriter":                    389,
	"staxresult_getXMLStreamWriter":                   390,
	"staxresult_getXMLEventWriter":                    391,
	"sf_factory_newInstance":                          392,
	"sf_factory_newInstance_lang":                     393,
	"sf_factory_newSchema":                            394,
	"sf_factory_newSchema_source":                     395,
	"sf_factory_newSchema_sources":                    396,
	"sf_factory_newSchema_file":                       397,
	"sf_factory_newSchema_url":                        398,
	"sf_factory_setErrorHandler":                      399,
	"sf_factory_getErrorHandler":                      400,
	"sf_factory_setResourceResolver":                  401,
	"sf_factory_getResourceResolver":                  402,
	"sf_factory_setFeature":                           403,
	"sf_factory_getFeature":                           404,
	"sf_factory_setProperty":                          405,
	"sf_factory_getProperty":                          406,
	"sf_factory_isSchemaLanguageSupported":            407,
	"schema_newValidator":                             408,
	"schema_newValidatorHandler":                      409,
	"validator_validate_source":                       410,
	"validator_validate_source_result":                411,
	"validator_reset":                                 412,
	"validator_setErrorHandler":                       413,
	"validator_getErrorHandler":                       414,
	"validator_setResourceResolver":                   415,
	"validator_getResourceResolver":                   416,
	"validator_setFeature":                            417,
	"validator_getFeature":                            418,
	"validator_setProperty":                           419,
	"validator_getProperty":                           420,
	"validator_getTypeInfoProvider":                   421,
	"xsf_newInstance":                                 422,
	"xsf_newInstance_str":                             423,
	"xsf_getInstance":                                 424,
	"xsf_newDigestMethod":                             425,
	"xsf_newCanonicalizationMethod":                   426,
	"xsf_newSignatureMethod":                          427,
	"xsf_newReference_5":                              428,
	"xsf_newReference_4":                              429,
	"xsf_newReference_3":                              430,
	"xsf_newReference_2":                              431,
	"xsf_newSignedInfo_3":                             432,
	"xsf_newSignedInfo_4":                             433,
	"xsf_newXMLObject":                                434,
	"xsf_newKeyInfo":                                  435,
	"xsf_newKeyInfo_id":                               436,
	"xsf_newTransform":                                437,
	"xsf_unmarshalXMLSignature":                       438,
	"digest_getAlgorithm":                             439,
	"digest_getParameters":                            440,
	"c14n_getAlgorithm":                               441,
	"c14n_getParameters":                              442,
	"sigmethod_getAlgorithm":                          443,
	"sigmethod_getParameters":                         444,
	"transform_getAlgorithm":                          445,
	"transform_getParameters":                         446,
	"ref_getURI":                                      447,
	"ref_getDigestMethod":                             448,
	"ref_getDigestValue":                              449,
	"ref_getTransforms":                               450,
	"ref_getType":                                     451,
	"ref_getId":                                       452,
	"ref_validate":                                    453,
	"signedinfo_getCanonicalizationMethod":            454,
	"signedinfo_getSignatureMethod":                   455,
	"signedinfo_getReferences":                        456,
	"signedinfo_getId":                                457,
	"sigvalue_getValue":                               458,
	"sigvalue_getId":                                  459,
	"sigvalue_validate":                               460,
	"keyinfo_getContent":                              461,
	"keyinfo_getId":                                   462,
	"keyname_getName":                                 463,
	"xmlsig_sign":                                     464,
	"xmlsig_validate":                                 465,
	"xmlsig_getSignedInfo":                            466,
	"xmlsig_getKeyInfo":                               467,
	"xmlsig_getObjects":                               468,
	"xmlsig_getSignatureValue":                        469,
	"xmlsig_getId":                                    470,
	"kif_newInstance":                                 471,
	"kif_newInstance_str":                             472,
	"kif_newKeyInfo":                                  473,
	"kif_newKeyInfo_id":                               474,
	"kif_newKeyName":                                  475,
	"context_init_key_node":                           476,
	"context_init_key_node_sibling":                   477,
	"context_setProperty":                             478,
	"context_getProperty":                             479,
	"context_getKey":                                  480,
	"context_setKey":                                  481,
	"context_getParent":                               482,
	"context_getNextSibling":                          483,
	"secretkeyspec_init":                              484,
	"secretkeyspec_getEncoded":                        485,
	"secretkeyspec_getAlgorithm":                      486,
	"secretkeyspec_getFormat":                         487,
	"xmlsig_noop":                                     488,
	"stax_reader_getNamespaceURI_pfx":                 489,
	"stax_reader_hasName":                             490,
	"stax_reader_hasText":                             491,
	"stax_reader_getPITarget":                         492,
	"stax_reader_getPIData":                           493,
	"stax_reader_getEncoding":                         494,
	"stax_reader_getVersion":                          495,
	"stax_reader_getCharacterEncodingScheme":          496,
	"stax_reader_isStandalone":                        497,
	"stax_reader_standaloneSet":                       498,
	"stax_reader_getAttributeType":                    499,
	"stax_reader_isAttributeSpecified":                500,
	"stax_reader_require":                             501,
	"stax_writer_getPrefix":                           502,
	"stax_writer_setPrefix":                           503,
	"stax_writer_setDefaultNamespace":                 504,
	"stax_writer_setNamespaceContext":                 505,
	"stax_writer_getNamespaceContext":                 506,
	"stax_writer_getProperty":                         507,
	"streamsource_init_stream_sysid":                  508,
	"streamsource_init_reader_sysid":                  509,
	"streamsource_isEmpty":                            510,
	"domsource_isEmpty":                               511,
	"domsource_init_node_sysid":                       512,
	"domresult_init_node_next":                        513,
	"domresult_init_node_next_sysid":                  514,
	"doc_getXmlEncoding":                              515,
	"doc_getInputEncoding":                            516,
	"doc_getXmlVersion":                               517,
	"doc_getXmlStandalone":                            518,
	"xsf_newXMLSignature_2":                           519,
	"xsf_newXMLSignature_5":                           520,
	"xsf_getInstance0":                                521,
	"kif_getInstance":                                 522,
	"kif_getInstance_str":                             523,
	"domctx_setNode":                                  524,
	"domctx_getNode":                                  525,
	"domctx_setParent":                                526,
	"domctx_setNextSibling":                           527,
	"xpath_factory_isObjectModelSupported":            528,
	"xmlin_newDefault":                                529,
	"xmlout_newDefault":                               530,
	"doc_factory_newDefaultInstance":                  531,
	"xsf_newReference_6":                              532,
	"doc_factory_newInstance":                         533,
	"doc_factory_newInstance_uri":                     534,
	"doc_factory_newDocumentBuilder":                  535,
	"doc_factory_setNamespaceAware":                   536,
	"doc_factory_isNamespaceAware":                    537,
	"doc_factory_setValidating":                       538,
	"doc_factory_isValidating":                        539,
	"doc_factory_setCoalescing":                       540,
	"doc_factory_isCoalescing":                        541,
	"doc_factory_setIgnoringComments":                 542,
	"doc_factory_isIgnoringComments":                  543,
	"doc_factory_setIgnoringElementContentWhitespace": 544,
	"doc_factory_isIgnoringElementContentWhitespace":  545,
	"doc_factory_setExpandEntityReferences":           546,
	"doc_factory_isExpandEntityReferences":            547,
	"doc_factory_setXIncludeAware":                    548,
	"doc_factory_isXIncludeAware":                     549,
	"doc_factory_setFeature":                          550,
	"doc_factory_getFeature":                          551,
	"doc_factory_setAttribute":                        552,
	"doc_factory_getAttribute":                        553,
	"doc_factory_setSchema":                           554,
	"doc_factory_getSchema":                           555,
	"builder_newDocument":                             556,
	"builder_parse_inputsource":                       557,
	"builder_parse_stream":                            558,
	"builder_parse_string":                            559,
	"builder_parse_file":                              560,
	"builder_isNamespaceAware":                        561,
	"builder_isValidating":                            562,
	"builder_setFeature":                              563,
	"builder_getFeature":                              564,
	"builder_getDOMImplementation":                    565,
}

var xmlStringConstDefs = []struct{ owner, field, val string }{
	{"javax/xml/namespace/XMLConstants", "NULL_NS_URI", ""},
	{"javax/xml/namespace/XMLConstants", "DEFAULT_NS_PREFIX", ""},
	{"javax/xml/namespace/XMLConstants", "XML_NS_URI", "http://www.w3.org/XML/1998/namespace"},
	{"javax/xml/namespace/XMLConstants", "XML_NS_PREFIX", "xml"},
	{"javax/xml/namespace/XMLConstants", "XMLNS_ATTRIBUTE_NS_URI", "http://www.w3.org/2000/xmlns/"},
	{"javax/xml/namespace/XMLConstants", "XMLNS_ATTRIBUTE", "xmlns"},
	{"javax/xml/namespace/XMLConstants", "W3C_XML_SCHEMA_NS_URI", "http://www.w3.org/2001/XMLSchema"},
	{"javax/xml/namespace/XMLConstants", "W3C_XML_SCHEMA_INSTANCE_NS_URI", "http://www.w3.org/2001/XMLSchema-instance"},
	{"javax/xml/namespace/XMLConstants", "W3C_XPATH_DATATYPE_NS_URI", "http://www.w3.org/2003/11/xpath-datatypes"},
	{"javax/xml/namespace/XMLConstants", "XML_DTD_NS_URI", "http://www.w3.org/TR/REC-xml"},
	{"javax/xml/namespace/XMLConstants", "RELAXNG_NS_URI", "http://relaxng.org/ns/structure/1.0"},
	{"javax/xml/namespace/XMLConstants", "FEATURE_SECURE_PROCESSING", "http://javax.xml.XMLConstants/feature/secure-processing"},
	{"javax/xml/namespace/XMLConstants", "ACCESS_EXTERNAL_DTD", "http://javax.xml.XMLConstants/property/accessExternalDTD"},
	{"javax/xml/namespace/XMLConstants", "ACCESS_EXTERNAL_SCHEMA", "http://javax.xml.XMLConstants/property/accessExternalSchema"},
	{"javax/xml/namespace/XMLConstants", "ACCESS_EXTERNAL_STYLESHEET", "http://javax.xml.XMLConstants/property/accessExternalStylesheet"},
	{"javax/xml/xpath/XPathConstants", "NODESET", "nodeset"},
	{"javax/xml/xpath/XPathConstants", "NODE", "node"},
	{"javax/xml/xpath/XPathConstants", "STRING", "string"},
	{"javax/xml/xpath/XPathConstants", "BOOLEAN", "boolean"},
	{"javax/xml/xpath/XPathConstants", "NUMBER", "number"},
	{"javax/xml/xpath/XPathConstants", "DOM_OBJECT_MODEL", "http://java.sun.com/jaxp/xpath/dom"},
	{"javax/xml/xpath/XPathFactory", "DEFAULT_OBJECT_MODEL_URI", "http://java.sun.com/jaxp/xpath/dom"},
	{"javax/xml/xpath/XPathFactory", "DEFAULT_NAMESPACE", ""},
	{"javax/xml/transform/OutputKeys", "METHOD", "method"},
	{"javax/xml/transform/OutputKeys", "VERSION", "version"},
	{"javax/xml/transform/OutputKeys", "ENCODING", "encoding"},
	{"javax/xml/transform/OutputKeys", "OMIT_XML_DECLARATION", "omit-xml-declaration"},
	{"javax/xml/transform/OutputKeys", "STANDALONE", "standalone"},
	{"javax/xml/transform/OutputKeys", "DOCTYPE_PUBLIC", "doctype-public"},
	{"javax/xml/transform/OutputKeys", "DOCTYPE_SYSTEM", "doctype-system"},
	{"javax/xml/transform/OutputKeys", "CDATA_SECTION_ELEMENTS", "cdata-section-elements"},
	{"javax/xml/transform/OutputKeys", "INDENT", "indent"},
	{"javax/xml/transform/OutputKeys", "MEDIA_TYPE", "media-type"},
	{"javax/xml/stream/XMLInputFactory", "IS_NAMESPACE_AWARE", "javax.xml.stream.isNamespaceAware"},
	{"javax/xml/stream/XMLInputFactory", "IS_VALIDATING", "javax.xml.stream.isValidating"},
	{"javax/xml/stream/XMLInputFactory", "IS_COALESCING", "javax.xml.stream.isCoalescing"},
	{"javax/xml/stream/XMLInputFactory", "IS_REPLACING_ENTITY_REFERENCES", "javax.xml.stream.isReplacingEntityReferences"},
	{"javax/xml/stream/XMLInputFactory", "IS_SUPPORTING_EXTERNAL_ENTITIES", "javax.xml.stream.isSupportingExternalEntities"},
	{"javax/xml/stream/XMLInputFactory", "SUPPORT_DTD", "javax.xml.stream.supportDTD"},
	{"javax/xml/stream/XMLInputFactory", "REPORTER", "javax.xml.stream.reporter"},
	{"javax/xml/stream/XMLInputFactory", "RESOLVER", "javax.xml.stream.resolver"},
	{"javax/xml/stream/XMLInputFactory", "ALLOCATOR", "javax.xml.stream.allocator"},
	{"javax/xml/stream/XMLOutputFactory", "IS_REPAIRING_NAMESPACES", "javax.xml.stream.isRepairingNamespaces"},
	{"javax/xml/crypto/dsig/DigestMethod", "SHA1", "http://www.w3.org/2000/09/xmldsig#sha1"},
	{"javax/xml/crypto/dsig/DigestMethod", "SHA256", "http://www.w3.org/2001/04/xmlenc#sha256"},
	{"javax/xml/crypto/dsig/DigestMethod", "SHA384", "http://www.w3.org/2001/04/xmldsig-more#sha384"},
	{"javax/xml/crypto/dsig/DigestMethod", "SHA512", "http://www.w3.org/2001/04/xmlenc#sha512"},
	{"javax/xml/crypto/dsig/DigestMethod", "RIPEMD160", "http://www.w3.org/2001/04/ripemd160"},
	{"javax/xml/crypto/dsig/SignatureMethod", "DSA_SHA1", "http://www.w3.org/2000/09/xmldsig#dsa-sha1"},
	{"javax/xml/crypto/dsig/SignatureMethod", "HMAC_SHA1", "http://www.w3.org/2000/09/xmldsig#hmac-sha1"},
	{"javax/xml/crypto/dsig/SignatureMethod", "RSA_SHA1", "http://www.w3.org/2000/09/xmldsig#rsa-sha1"},
	{"javax/xml/crypto/dsig/SignatureMethod", "HMAC_SHA224", "http://www.w3.org/2001/04/xmldsig-more#hmac-sha224"},
	{"javax/xml/crypto/dsig/SignatureMethod", "RSA_SHA224", "http://www.w3.org/2001/04/xmldsig-more#rsa-sha224"},
	{"javax/xml/crypto/dsig/SignatureMethod", "DSA_SHA224", "http://www.w3.org/2001/04/xmldsig-more#dsa-sha224"},
	{"javax/xml/crypto/dsig/SignatureMethod", "ECDSA_SHA224", "http://www.w3.org/2001/04/xmldsig-more#ecdsa-sha224"},
	{"javax/xml/crypto/dsig/SignatureMethod", "HMAC_SHA256", "http://www.w3.org/2001/04/xmldsig-more#hmac-sha256"},
	{"javax/xml/crypto/dsig/SignatureMethod", "RSA_SHA256", "http://www.w3.org/2001/04/xmldsig-more#rsa-sha256"},
	{"javax/xml/crypto/dsig/SignatureMethod", "DSA_SHA256", "http://www.w3.org/2001/04/xmldsig-more#dsa-sha256"},
	{"javax/xml/crypto/dsig/SignatureMethod", "ECDSA_SHA256", "http://www.w3.org/2001/04/xmldsig-more#ecdsa-sha256"},
	{"javax/xml/crypto/dsig/SignatureMethod", "HMAC_SHA384", "http://www.w3.org/2001/04/xmldsig-more#hmac-sha384"},
	{"javax/xml/crypto/dsig/SignatureMethod", "RSA_SHA384", "http://www.w3.org/2001/04/xmldsig-more#rsa-sha384"},
	{"javax/xml/crypto/dsig/SignatureMethod", "ECDSA_SHA384", "http://www.w3.org/2001/04/xmldsig-more#ecdsa-sha384"},
	{"javax/xml/crypto/dsig/SignatureMethod", "HMAC_SHA512", "http://www.w3.org/2001/04/xmldsig-more#hmac-sha512"},
	{"javax/xml/crypto/dsig/SignatureMethod", "RSA_SHA512", "http://www.w3.org/2001/04/xmldsig-more#rsa-sha512"},
	{"javax/xml/crypto/dsig/SignatureMethod", "DSA_SHA512", "http://www.w3.org/2001/04/xmldsig-more#dsa-sha512"},
	{"javax/xml/crypto/dsig/SignatureMethod", "ECDSA_SHA512", "http://www.w3.org/2001/04/xmldsig-more#ecdsa-sha512"},
	{"javax/xml/crypto/dsig/CanonicalizationMethod", "INCLUSIVE", "http://www.w3.org/TR/2001/REC-xml-c14n-20010315"},
	{"javax/xml/crypto/dsig/CanonicalizationMethod", "INCLUSIVE_WITH_COMMENTS", "http://www.w3.org/TR/2001/REC-xml-c14n-20010315#WithComments"},
	{"javax/xml/crypto/dsig/CanonicalizationMethod", "EXCLUSIVE", "http://www.w3.org/2001/10/xml-exc-c14n#"},
	{"javax/xml/crypto/dsig/CanonicalizationMethod", "EXCLUSIVE_WITH_COMMENTS", "http://www.w3.org/2001/10/xml-exc-c14n#WithComments"},
	{"javax/xml/crypto/dsig/CanonicalizationMethod", "INCLUSIVE_11", "http://www.w3.org/2006/12/xml-c14n11"},
	{"javax/xml/crypto/dsig/CanonicalizationMethod", "INCLUSIVE_11_WITH_COMMENTS", "http://www.w3.org/2006/12/xml-c14n11#WithComments"},
	{"javax/xml/crypto/dsig/Transform", "BASE64", "http://www.w3.org/2000/09/xmldsig#base64"},
	{"javax/xml/crypto/dsig/Transform", "ENVELOPED", "http://www.w3.org/2000/09/xmldsig#enveloped-signature"},
	{"javax/xml/crypto/dsig/Transform", "XSLT", "http://www.w3.org/TR/1999/XSL/Transform"},
	{"javax/xml/crypto/dsig/Transform", "XPATH", "http://www.w3.org/TR/1999/REC-xpath-19991116"},
	{"javax/xml/crypto/dsig/Transform", "XPATH2", "http://www.w3.org/2002/06/xmldsig-filter2"},
	{"javax/xml/crypto/dsig/Transform", "XSLT2", "http://www.w3.org/2005/02/xpath2"},
	{"javax/xml/crypto/dsig/XMLSignature", "XMLNS", "http://www.w3.org/2000/09/xmldsig#"},
}

var xmlIntConstDefs = map[string]int{
	"org/w3c/dom/Node.ELEMENT_NODE":                              1,
	"org/w3c/dom/Node.ATTRIBUTE_NODE":                            2,
	"org/w3c/dom/Node.TEXT_NODE":                                 3,
	"org/w3c/dom/Node.CDATA_SECTION_NODE":                        4,
	"org/w3c/dom/Node.ENTITY_REFERENCE_NODE":                     5,
	"org/w3c/dom/Node.ENTITY_NODE":                               6,
	"org/w3c/dom/Node.PROCESSING_INSTRUCTION_NODE":               7,
	"org/w3c/dom/Node.COMMENT_NODE":                              8,
	"org/w3c/dom/Node.DOCUMENT_NODE":                             9,
	"org/w3c/dom/Node.DOCUMENT_TYPE_NODE":                        10,
	"org/w3c/dom/Node.DOCUMENT_FRAGMENT_NODE":                    11,
	"org/w3c/dom/Node.NOTATION_NODE":                             12,
	"org/w3c/dom/Node.DOCUMENT_POSITION_DISCONNECTED":            1,
	"org/w3c/dom/Node.DOCUMENT_POSITION_PRECEDING":               2,
	"org/w3c/dom/Node.DOCUMENT_POSITION_FOLLOWING":               4,
	"org/w3c/dom/Node.DOCUMENT_POSITION_CONTAINS":                8,
	"org/w3c/dom/Node.DOCUMENT_POSITION_CONTAINED_BY":            16,
	"org/w3c/dom/Node.DOCUMENT_POSITION_IMPLEMENTATION_SPECIFIC": 32,
	"org/w3c/dom/DOMException.INDEX_SIZE_ERR":                    1,
	"org/w3c/dom/DOMException.DOMSTRING_SIZE_ERR":                2,
	"org/w3c/dom/DOMException.HIERARCHY_REQUEST_ERR":             3,
	"org/w3c/dom/DOMException.WRONG_DOCUMENT_ERR":                4,
	"org/w3c/dom/DOMException.INVALID_CHARACTER_ERR":             5,
	"org/w3c/dom/DOMException.NO_DATA_ALLOWED_ERR":               6,
	"org/w3c/dom/DOMException.NO_MODIFICATION_ALLOWED_ERR":       7,
	"org/w3c/dom/DOMException.NOT_FOUND_ERR":                     8,
	"org/w3c/dom/DOMException.NOT_SUPPORTED_ERR":                 9,
	"org/w3c/dom/DOMException.INUSE_ATTRIBUTE_ERR":               10,
	"org/w3c/dom/DOMException.INVALID_STATE_ERR":                 11,
	"org/w3c/dom/DOMException.SYNTAX_ERR":                        12,
	"org/w3c/dom/DOMException.INVALID_MODIFICATION_ERR":          13,
	"org/w3c/dom/DOMException.NAMESPACE_ERR":                     14,
	"org/w3c/dom/DOMException.INVALID_ACCESS_ERR":                15,
	"org/w3c/dom/DOMException.VALIDATION_ERR":                    16,
	"org/w3c/dom/DOMException.TYPE_MISMATCH_ERR":                 17,
	"javax/xml/stream/XMLStreamConstants.START_ELEMENT":          1,
	"javax/xml/stream/XMLStreamConstants.END_ELEMENT":            2,
	"javax/xml/stream/XMLStreamConstants.PROCESSING_INSTRUCTION": 3,
	"javax/xml/stream/XMLStreamConstants.CHARACTERS":             4,
	"javax/xml/stream/XMLStreamConstants.COMMENT":                5,
	"javax/xml/stream/XMLStreamConstants.SPACE":                  6,
	"javax/xml/stream/XMLStreamConstants.START_DOCUMENT":         7,
	"javax/xml/stream/XMLStreamConstants.END_DOCUMENT":           8,
	"javax/xml/stream/XMLStreamConstants.ENTITY_REFERENCE":       9,
	"javax/xml/stream/XMLStreamConstants.ATTRIBUTE":              10,
	"javax/xml/stream/XMLStreamConstants.DTD":                    11,
	"javax/xml/stream/XMLStreamConstants.CDATA":                  12,
	"javax/xml/stream/XMLStreamConstants.NAMESPACE":              13,
}

func xmlReg(m map[string]*Intrinsic, owner, name, desc, op string, inst bool) {
	id, ok := xmlOpIDs[op]
	if !ok {
		panic("missing XML op " + op)
	}
	sig, err := classfile.ParseMethodSig(desc)
	if err != nil {
		panic(err)
	}
	n := len(sig.Params)
	if n > 6 {
		panic("XML intrinsic too many args: " + owner + "." + name + desc)
	}
	kind := "ref"
	switch sig.Return.Kind {
	case classfile.Boolean, classfile.Byte, classfile.Char, classfile.Short, classfile.Int:
		kind = "int"
	}
	ret := "i64"
	if kind == "int" {
		ret = "i32"
	}
	extra := []string{}
	for i := 0; i < 6-n; i++ {
		extra = append(extra, "i64 0")
	}
	extra = append(extra, fmt.Sprintf("i32 %d", id))
	params := []string{}
	if inst {
		params = append(params, "i64")
	}
	for i := 0; i < 6; i++ {
		params = append(params, "i64")
	}
	params = append(params, "i32")
	sym := "jc_xml_sref"
	if inst {
		sym = "jc_xml_ref"
	}
	if kind == "int" {
		if inst {
			sym = "jc_xml_int"
		} else {
			sym = "jc_xml_sint"
		}
	}
	m[intKey(owner, name, desc)] = &Intrinsic{Sym: sym, Ret: ret, Params: params, Extra: extra,
		Instance: inst, Recv: inst, Requires: xmlReq}
}

func init() {
	m := intrinsics
	x := func(owner, name, desc, op string) { xmlReg(m, owner, name, desc, op, true) }
	s := func(owner, name, desc, op string) { xmlReg(m, owner, name, desc, op, false) }

	// ---------------- DOM
	x("org/w3c/dom/Node", "getNodeName", "()Ljava/lang/String;", "node_getNodeName")
	x("org/w3c/dom/Node", "getNodeValue", "()Ljava/lang/String;", "node_getNodeValue")
	x("org/w3c/dom/Node", "setNodeValue", "(Ljava/lang/String;)V", "node_setNodeValue")
	x("org/w3c/dom/Node", "getNodeType", "()S", "node_getNodeType")
	x("org/w3c/dom/Node", "getParentNode", "()Lorg/w3c/dom/Node;", "node_getParentNode")
	x("org/w3c/dom/Node", "getChildNodes", "()Lorg/w3c/dom/NodeList;", "node_getChildNodes")
	x("org/w3c/dom/Node", "getFirstChild", "()Lorg/w3c/dom/Node;", "node_getFirstChild")
	x("org/w3c/dom/Node", "getLastChild", "()Lorg/w3c/dom/Node;", "node_getLastChild")
	x("org/w3c/dom/Node", "getPreviousSibling", "()Lorg/w3c/dom/Node;", "node_getPreviousSibling")
	x("org/w3c/dom/Node", "getNextSibling", "()Lorg/w3c/dom/Node;", "node_getNextSibling")
	x("org/w3c/dom/Node", "getAttributes", "()Lorg/w3c/dom/NamedNodeMap;", "node_getAttributes")
	x("org/w3c/dom/Node", "getOwnerDocument", "()Lorg/w3c/dom/Document;", "node_getOwnerDocument")
	x("org/w3c/dom/Node", "insertBefore", "(Lorg/w3c/dom/Node;Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", "node_insertBefore")
	x("org/w3c/dom/Node", "replaceChild", "(Lorg/w3c/dom/Node;Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", "node_replaceChild")
	x("org/w3c/dom/Node", "removeChild", "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", "node_removeChild")
	x("org/w3c/dom/Node", "appendChild", "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", "node_appendChild")
	x("org/w3c/dom/Node", "hasChildNodes", "()Z", "node_hasChildNodes")
	x("org/w3c/dom/Node", "cloneNode", "(Z)Lorg/w3c/dom/Node;", "node_cloneNode")
	x("org/w3c/dom/Node", "normalize", "()V", "node_normalize")
	x("org/w3c/dom/Node", "getNamespaceURI", "()Ljava/lang/String;", "node_getNamespaceURI")
	x("org/w3c/dom/Node", "getPrefix", "()Ljava/lang/String;", "node_getPrefix")
	x("org/w3c/dom/Node", "setPrefix", "(Ljava/lang/String;)V", "node_setPrefix")
	x("org/w3c/dom/Node", "getLocalName", "()Ljava/lang/String;", "node_getLocalName")
	x("org/w3c/dom/Node", "hasAttributes", "()Z", "node_hasAttributes")
	x("org/w3c/dom/Node", "getTextContent", "()Ljava/lang/String;", "node_getTextContent")
	x("org/w3c/dom/Node", "setTextContent", "(Ljava/lang/String;)V", "node_setTextContent")
	x("org/w3c/dom/Node", "isSameNode", "(Lorg/w3c/dom/Node;)Z", "node_isSameNode")
	x("org/w3c/dom/Node", "lookupNamespaceURI", "(Ljava/lang/String;)Ljava/lang/String;", "node_lookupNamespaceURI")
	x("org/w3c/dom/Node", "lookupPrefix", "(Ljava/lang/String;)Ljava/lang/String;", "node_lookupPrefix")
	x("org/w3c/dom/Node", "isDefaultNamespace", "(Ljava/lang/String;)Z", "node_isDefaultNamespace")
	x("org/w3c/dom/Node", "getBaseURI", "()Ljava/lang/String;", "node_getBaseURI")
	x("org/w3c/dom/Node", "compareDocumentPosition", "(Lorg/w3c/dom/Node;)S", "node_compareDocumentPosition")
	x("org/w3c/dom/Node", "getFeature", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/Object;", "node_getFeature")
	x("org/w3c/dom/Node", "getUserData", "(Ljava/lang/String;)Ljava/lang/Object;", "node_getUserData")
	x("org/w3c/dom/Node", "setUserData", "(Ljava/lang/String;Ljava/lang/Object;Lorg/w3c/dom/UserDataHandler;)Ljava/lang/Object;", "node_setUserData")
	x("org/w3c/dom/Element", "getTagName", "()Ljava/lang/String;", "elem_getTagName")
	x("org/w3c/dom/Element", "getAttribute", "(Ljava/lang/String;)Ljava/lang/String;", "elem_getAttribute")
	x("org/w3c/dom/Element", "setAttribute", "(Ljava/lang/String;Ljava/lang/String;)V", "elem_setAttribute")
	x("org/w3c/dom/Element", "removeAttribute", "(Ljava/lang/String;)V", "elem_removeAttribute")
	x("org/w3c/dom/Element", "hasAttribute", "(Ljava/lang/String;)Z", "elem_hasAttribute")
	x("org/w3c/dom/Element", "getAttributeNode", "(Ljava/lang/String;)Lorg/w3c/dom/Attr;", "elem_getAttributeNode")
	x("org/w3c/dom/Element", "setAttributeNode", "(Lorg/w3c/dom/Attr;)Lorg/w3c/dom/Attr;", "elem_setAttributeNode")
	x("org/w3c/dom/Element", "removeAttributeNode", "(Lorg/w3c/dom/Attr;)Lorg/w3c/dom/Attr;", "elem_removeAttributeNode")
	x("org/w3c/dom/Element", "getElementsByTagName", "(Ljava/lang/String;)Lorg/w3c/dom/NodeList;", "elem_getElementsByTagName")
	x("org/w3c/dom/Element", "getAttributeNS", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", "elem_getAttributeNS")
	x("org/w3c/dom/Element", "setAttributeNS", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", "elem_setAttributeNS")
	x("org/w3c/dom/Element", "removeAttributeNS", "(Ljava/lang/String;Ljava/lang/String;)V", "elem_removeAttributeNS")
	x("org/w3c/dom/Element", "hasAttributeNS", "(Ljava/lang/String;Ljava/lang/String;)Z", "elem_hasAttributeNS")
	x("org/w3c/dom/Element", "getAttributeNodeNS", "(Ljava/lang/String;Ljava/lang/String;)Lorg/w3c/dom/Attr;", "elem_getAttributeNodeNS")
	x("org/w3c/dom/Element", "setAttributeNodeNS", "(Lorg/w3c/dom/Attr;)Lorg/w3c/dom/Attr;", "elem_setAttributeNodeNS")
	x("org/w3c/dom/Element", "getElementsByTagNameNS", "(Ljava/lang/String;Ljava/lang/String;)Lorg/w3c/dom/NodeList;", "elem_getElementsByTagNameNS")
	x("org/w3c/dom/Element", "setIdAttribute", "(Ljava/lang/String;Z)V", "elem_setIdAttribute")
	x("org/w3c/dom/Element", "setIdAttributeNS", "(Ljava/lang/String;Ljava/lang/String;Z)V", "elem_setIdAttributeNS")
	x("org/w3c/dom/Element", "getSchemaTypeInfo", "()Lorg/w3c/dom/TypeInfo;", "elem_getSchemaTypeInfo")
	x("org/w3c/dom/Attr", "getName", "()Ljava/lang/String;", "attr_getName")
	x("org/w3c/dom/Attr", "getValue", "()Ljava/lang/String;", "attr_getValue")
	x("org/w3c/dom/Attr", "setValue", "(Ljava/lang/String;)V", "attr_setValue")
	x("org/w3c/dom/Attr", "getOwnerElement", "()Lorg/w3c/dom/Element;", "attr_getOwnerElement")
	x("org/w3c/dom/Attr", "getSpecified", "()Z", "attr_getSpecified")
	x("org/w3c/dom/Attr", "isId", "()Z", "attr_isId")
	x("org/w3c/dom/CharacterData", "getData", "()Ljava/lang/String;", "cdata_getData")
	x("org/w3c/dom/CharacterData", "setData", "(Ljava/lang/String;)V", "cdata_setData")
	x("org/w3c/dom/CharacterData", "getLength", "()I", "cdata_getLength")
	x("org/w3c/dom/CharacterData", "substringData", "(II)Ljava/lang/String;", "cdata_substringData")
	x("org/w3c/dom/CharacterData", "appendData", "(Ljava/lang/String;)V", "cdata_appendData")
	x("org/w3c/dom/CharacterData", "insertData", "(ILjava/lang/String;)V", "cdata_insertData")
	x("org/w3c/dom/CharacterData", "deleteData", "(II)V", "cdata_deleteData")
	x("org/w3c/dom/CharacterData", "replaceData", "(IILjava/lang/String;)V", "cdata_replaceData")
	x("org/w3c/dom/Text", "splitText", "(I)Lorg/w3c/dom/Text;", "text_splitText")
	x("org/w3c/dom/Text", "getWholeText", "()Ljava/lang/String;", "text_getWholeText")
	x("org/w3c/dom/Text", "isElementContentWhitespace", "()Z", "text_isElementContentWhitespace")
	x("org/w3c/dom/Document", "getDocumentElement", "()Lorg/w3c/dom/Element;", "doc_getDocumentElement")
	x("org/w3c/dom/Document", "getDoctype", "()Lorg/w3c/dom/DocumentType;", "doc_getDoctype")
	x("org/w3c/dom/Document", "getImplementation", "()Lorg/w3c/dom/DOMImplementation;", "doc_getImplementation")
	x("org/w3c/dom/Document", "createElement", "(Ljava/lang/String;)Lorg/w3c/dom/Element;", "doc_createElement")
	x("org/w3c/dom/Document", "createElementNS", "(Ljava/lang/String;Ljava/lang/String;)Lorg/w3c/dom/Element;", "doc_createElementNS")
	x("org/w3c/dom/Document", "createTextNode", "(Ljava/lang/String;)Lorg/w3c/dom/Text;", "doc_createTextNode")
	x("org/w3c/dom/Document", "createComment", "(Ljava/lang/String;)Lorg/w3c/dom/Comment;", "doc_createComment")
	x("org/w3c/dom/Document", "createCDATASection", "(Ljava/lang/String;)Lorg/w3c/dom/CDATASection;", "doc_createCDATASection")
	x("org/w3c/dom/Document", "createProcessingInstruction", "(Ljava/lang/String;Ljava/lang/String;)Lorg/w3c/dom/ProcessingInstruction;", "doc_createProcessingInstruction")
	x("org/w3c/dom/Document", "createAttribute", "(Ljava/lang/String;)Lorg/w3c/dom/Attr;", "doc_createAttribute")
	x("org/w3c/dom/Document", "createAttributeNS", "(Ljava/lang/String;Ljava/lang/String;)Lorg/w3c/dom/Attr;", "doc_createAttributeNS")
	x("org/w3c/dom/Document", "createDocumentFragment", "()Lorg/w3c/dom/DocumentFragment;", "doc_createDocumentFragment")
	x("org/w3c/dom/Document", "getElementsByTagName", "(Ljava/lang/String;)Lorg/w3c/dom/NodeList;", "doc_getElementsByTagName")
	x("org/w3c/dom/Document", "getElementsByTagNameNS", "(Ljava/lang/String;Ljava/lang/String;)Lorg/w3c/dom/NodeList;", "doc_getElementsByTagNameNS")
	x("org/w3c/dom/Document", "importNode", "(Lorg/w3c/dom/Node;Z)Lorg/w3c/dom/Node;", "doc_importNode")
	x("org/w3c/dom/Document", "adoptNode", "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", "doc_adoptNode")
	x("org/w3c/dom/Document", "getElementById", "(Ljava/lang/String;)Lorg/w3c/dom/Element;", "doc_getElementById")
	x("org/w3c/dom/Document", "renameNode", "(Lorg/w3c/dom/Node;Ljava/lang/String;Ljava/lang/String;)Lorg/w3c/dom/Node;", "doc_renameNode")
	x("org/w3c/dom/Document", "normalizeDocument", "()V", "doc_normalizeDocument")
	x("org/w3c/dom/DOMImplementation", "createDocument", "(Ljava/lang/String;Ljava/lang/String;Lorg/w3c/dom/DocumentType;)Lorg/w3c/dom/Document;", "domimpl_createDocument")
	x("org/w3c/dom/DOMImplementation", "hasFeature", "(Ljava/lang/String;Ljava/lang/String;)Z", "domimpl_hasFeature")
	x("org/w3c/dom/NodeList", "getLength", "()I", "nodelist_getLength")
	x("org/w3c/dom/NodeList", "item", "(I)Lorg/w3c/dom/Node;", "nodelist_item")
	x("org/w3c/dom/NamedNodeMap", "getLength", "()I", "nnm_getLength")
	x("org/w3c/dom/NamedNodeMap", "item", "(I)Lorg/w3c/dom/Node;", "nnm_item")
	x("org/w3c/dom/NamedNodeMap", "getNamedItem", "(Ljava/lang/String;)Lorg/w3c/dom/Node;", "nnm_getNamedItem")
	x("org/w3c/dom/NamedNodeMap", "setNamedItem", "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", "nnm_setNamedItem")
	x("org/w3c/dom/NamedNodeMap", "removeNamedItem", "(Ljava/lang/String;)Lorg/w3c/dom/Node;", "nnm_removeNamedItem")
	x("org/w3c/dom/NamedNodeMap", "getNamedItemNS", "(Ljava/lang/String;Ljava/lang/String;)Lorg/w3c/dom/Node;", "nnm_getNamedItemNS")
	x("org/w3c/dom/NamedNodeMap", "removeNamedItemNS", "(Ljava/lang/String;Ljava/lang/String;)Lorg/w3c/dom/Node;", "nnm_removeNamedItemNS")
	x("org/w3c/dom/NamedNodeMap", "setNamedItemNS", "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", "nnm_setNamedItemNS")
	x("org/w3c/dom/DOMException", "getCode", "()S", "domexc_getCode")
	x("org/w3c/dom/Node", "getMessage", "()Ljava/lang/String;", "exc_getMessage2")
	x("org/w3c/dom/DOMException", "getMessage", "()Ljava/lang/String;", "exc_getMessage2")

	// ---------------- Parsers
	s("javax/xml/parsers/DocumentBuilderFactory", "newDefaultInstance", "()Ljavax/xml/parsers/DocumentBuilderFactory;", "doc_factory_newDefaultInstance")
	s("javax/xml/parsers/DocumentBuilderFactory", "newInstance", "()Ljavax/xml/parsers/DocumentBuilderFactory;", "doc_factory_newInstance")
	s("javax/xml/parsers/DocumentBuilderFactory", "newInstance", "(Ljava/lang/String;Ljava/lang/ClassLoader;)Ljavax/xml/parsers/DocumentBuilderFactory;", "doc_factory_newInstance_uri")
	x("javax/xml/parsers/DocumentBuilderFactory", "newDocumentBuilder", "()Ljavax/xml/parsers/DocumentBuilder;", "doc_factory_newDocumentBuilder")
	x("javax/xml/parsers/DocumentBuilderFactory", "setNamespaceAware", "(Z)V", "doc_factory_setNamespaceAware")
	x("javax/xml/parsers/DocumentBuilderFactory", "isNamespaceAware", "()Z", "doc_factory_isNamespaceAware")
	x("javax/xml/parsers/DocumentBuilderFactory", "setValidating", "(Z)V", "doc_factory_setValidating")
	x("javax/xml/parsers/DocumentBuilderFactory", "isValidating", "()Z", "doc_factory_isValidating")
	x("javax/xml/parsers/DocumentBuilderFactory", "setCoalescing", "(Z)V", "doc_factory_setCoalescing")
	x("javax/xml/parsers/DocumentBuilderFactory", "isCoalescing", "()Z", "doc_factory_isCoalescing")
	x("javax/xml/parsers/DocumentBuilderFactory", "setIgnoringComments", "(Z)V", "doc_factory_setIgnoringComments")
	x("javax/xml/parsers/DocumentBuilderFactory", "isIgnoringComments", "()Z", "doc_factory_isIgnoringComments")
	x("javax/xml/parsers/DocumentBuilderFactory", "setIgnoringElementContentWhitespace", "(Z)V", "doc_factory_setIgnoringElementContentWhitespace")
	x("javax/xml/parsers/DocumentBuilderFactory", "isIgnoringElementContentWhitespace", "()Z", "doc_factory_isIgnoringElementContentWhitespace")
	x("javax/xml/parsers/DocumentBuilderFactory", "setExpandEntityReferences", "(Z)V", "doc_factory_setExpandEntityReferences")
	x("javax/xml/parsers/DocumentBuilderFactory", "isExpandEntityReferences", "()Z", "doc_factory_isExpandEntityReferences")
	x("javax/xml/parsers/DocumentBuilderFactory", "setXIncludeAware", "(Z)V", "doc_factory_setXIncludeAware")
	x("javax/xml/parsers/DocumentBuilderFactory", "isXIncludeAware", "()Z", "doc_factory_isXIncludeAware")
	x("javax/xml/parsers/DocumentBuilderFactory", "setFeature", "(Ljava/lang/String;Z)V", "doc_factory_setFeature")
	x("javax/xml/parsers/DocumentBuilderFactory", "getFeature", "(Ljava/lang/String;)Z", "doc_factory_getFeature")
	x("javax/xml/parsers/DocumentBuilderFactory", "setAttribute", "(Ljava/lang/String;Ljava/lang/Object;)V", "doc_factory_setAttribute")
	x("javax/xml/parsers/DocumentBuilderFactory", "getAttribute", "(Ljava/lang/String;)Ljava/lang/Object;", "doc_factory_getAttribute")
	x("javax/xml/parsers/DocumentBuilderFactory", "setSchema", "(Ljavax/xml/validation/Schema;)V", "doc_factory_setSchema")
	x("javax/xml/parsers/DocumentBuilderFactory", "getSchema", "()Ljavax/xml/validation/Schema;", "doc_factory_getSchema")
	x("javax/xml/parsers/DocumentBuilder", "newDocument", "()Lorg/w3c/dom/Document;", "builder_newDocument")
	x("javax/xml/parsers/DocumentBuilder", "parse", "(Lorg/xml/sax/InputSource;)Lorg/w3c/dom/Document;", "builder_parse_inputsource")
	x("javax/xml/parsers/DocumentBuilder", "parse", "(Ljava/io/InputStream;)Lorg/w3c/dom/Document;", "builder_parse_stream")
	x("javax/xml/parsers/DocumentBuilder", "parse", "(Ljava/io/InputStream;Ljava/lang/String;)Lorg/w3c/dom/Document;", "builder_parse_stream")
	x("javax/xml/parsers/DocumentBuilder", "parse", "(Ljava/lang/String;)Lorg/w3c/dom/Document;", "builder_parse_string")
	x("javax/xml/parsers/DocumentBuilder", "parse", "(Ljava/io/File;)Lorg/w3c/dom/Document;", "builder_parse_file")
	x("javax/xml/parsers/DocumentBuilder", "setEntityResolver", "(Lorg/xml/sax/EntityResolver;)V", "xmlreader_setEntityResolver")
	x("javax/xml/parsers/DocumentBuilder", "getEntityResolver", "()Lorg/xml/sax/EntityResolver;", "xmlreader_setEntityResolver")
	x("javax/xml/parsers/DocumentBuilder", "setErrorHandler", "(Lorg/xml/sax/ErrorHandler;)V", "xmlreader_setErrorHandler")
	x("javax/xml/parsers/DocumentBuilder", "getErrorHandler", "()Lorg/xml/sax/ErrorHandler;", "xmlreader_getErrorHandler")
	x("javax/xml/parsers/DocumentBuilder", "isNamespaceAware", "()Z", "builder_isNamespaceAware")
	x("javax/xml/parsers/DocumentBuilder", "isValidating", "()Z", "builder_isValidating")
	x("javax/xml/parsers/DocumentBuilder", "getDOMImplementation", "()Lorg/w3c/dom/DOMImplementation;", "builder_getDOMImplementation")
	x("javax/xml/parsers/DocumentBuilder", "setFeature", "(Ljava/lang/String;Z)V", "builder_setFeature")
	x("javax/xml/parsers/DocumentBuilder", "getFeature", "(Ljava/lang/String;)Z", "builder_getFeature")
	s("javax/xml/parsers/SAXParserFactory", "newInstance", "()Ljavax/xml/parsers/SAXParserFactory;", "sax_factory_newInstance")
	s("javax/xml/parsers/SAXParserFactory", "newInstance", "(Ljava/lang/String;Ljava/lang/ClassLoader;)Ljavax/xml/parsers/SAXParserFactory;", "sax_factory_newInstance")
	x("javax/xml/parsers/SAXParserFactory", "newSAXParser", "()Ljavax/xml/parsers/SAXParser;", "sax_factory_newSAXParser")
	x("javax/xml/parsers/SAXParserFactory", "setNamespaceAware", "(Z)V", "sax_factory_setNamespaceAware")
	x("javax/xml/parsers/SAXParserFactory", "isNamespaceAware", "()Z", "sax_factory_isNamespaceAware")
	x("javax/xml/parsers/SAXParserFactory", "setValidating", "(Z)V", "sax_factory_setValidating")
	x("javax/xml/parsers/SAXParserFactory", "isValidating", "()Z", "sax_factory_isValidating")
	x("javax/xml/parsers/SAXParserFactory", "setFeature", "(Ljava/lang/String;Z)V", "sax_factory_setFeature")
	x("javax/xml/parsers/SAXParserFactory", "getFeature", "(Ljava/lang/String;)Z", "sax_factory_getFeature")
	x("javax/xml/parsers/SAXParserFactory", "setXIncludeAware", "(Z)V", "sax_factory_setXIncludeAware")
	x("javax/xml/parsers/SAXParserFactory", "setSchema", "(Ljavax/xml/validation/Schema;)V", "sax_factory_setSchema")
	x("javax/xml/parsers/SAXParser", "parse", "(Lorg/xml/sax/InputSource;Lorg/xml/sax/helpers/DefaultHandler;)V", "sax_parser_parse_inputsource")
	x("javax/xml/parsers/SAXParser", "parse", "(Lorg/xml/sax/InputSource;Lorg/xml/sax/DefaultHandler;)V", "sax_parser_parse_inputsource")
	x("javax/xml/parsers/SAXParser", "parse", "(Lorg/xml/sax/InputSource;Lorg/xml/sax/ContentHandler;)V", "sax_parser_parse_inputsource")
	x("javax/xml/parsers/SAXParser", "parse", "(Ljava/lang/String;Lorg/xml/sax/helpers/DefaultHandler;)V", "sax_parser_parse_string")
	x("javax/xml/parsers/SAXParser", "parse", "(Ljava/lang/String;Lorg/xml/sax/DefaultHandler;)V", "sax_parser_parse_string")
	x("javax/xml/parsers/SAXParser", "parse", "(Ljava/io/File;Lorg/xml/sax/helpers/DefaultHandler;)V", "sax_parser_parse_file")
	x("javax/xml/parsers/SAXParser", "parse", "(Ljava/io/File;Lorg/xml/sax/DefaultHandler;)V", "sax_parser_parse_file")
	x("javax/xml/parsers/SAXParser", "parse", "(Ljava/io/InputStream;Lorg/xml/sax/helpers/DefaultHandler;)V", "sax_parser_parse_stream")
	x("javax/xml/parsers/SAXParser", "parse", "(Ljava/io/InputStream;Lorg/xml/sax/DefaultHandler;)V", "sax_parser_parse_stream")
	x("javax/xml/parsers/SAXParser", "parse", "(Ljava/io/InputStream;Lorg/xml/sax/helpers/DefaultHandler;Ljava/lang/String;)V", "sax_parser_parse_stream")
	x("javax/xml/parsers/SAXParser", "parse", "(Ljava/io/InputStream;Lorg/xml/sax/DefaultHandler;Ljava/lang/String;)V", "sax_parser_parse_stream")
	x("javax/xml/parsers/SAXParser", "getXMLReader", "()Lorg/xml/sax/XMLReader;", "sax_parser_getXMLReader")
	x("javax/xml/parsers/SAXParser", "getProperty", "(Ljava/lang/String;)Ljava/lang/Object;", "sax_parser_getProperty")
	x("javax/xml/parsers/SAXParser", "setProperty", "(Ljava/lang/String;Ljava/lang/Object;)V", "sax_parser_setProperty")
	x("javax/xml/parsers/SAXParser", "isNamespaceAware", "()Z", "sax_parser_isNamespaceAware")
	x("javax/xml/parsers/SAXParser", "isValidating", "()Z", "sax_parser_isValidating")
	x("javax/xml/parsers/SAXParser", "setFeature", "(Ljava/lang/String;Z)V", "sax_parser_setFeature")
	x("javax/xml/parsers/SAXParser", "getFeature", "(Ljava/lang/String;)Z", "sax_parser_getFeature")
	x("javax/xml/parsers/SAXParser", "reset", "()V", "sax_parser_reset")

	// ---------------- SAX support classes
	x("org/xml/sax/InputSource", "<init>", "()V", "sax_inputsource_init0")
	x("org/xml/sax/InputSource", "<init>", "(Ljava/lang/String;)V", "sax_inputsource_init_sysid")
	x("org/xml/sax/InputSource", "<init>", "(Ljava/io/InputStream;)V", "sax_inputsource_init_stream")
	x("org/xml/sax/InputSource", "<init>", "(Ljava/io/Reader;)V", "sax_inputsource_init_reader")
	for _, p := range [][2]string{
		{"setPublicId", "(Ljava/lang/String;)V"}, {"getPublicId", "()Ljava/lang/String;"},
		{"setSystemId", "(Ljava/lang/String;)V"}, {"getSystemId", "()Ljava/lang/String;"},
		{"setEncoding", "(Ljava/lang/String;)V"}, {"getEncoding", "()Ljava/lang/String;"},
		{"setByteStream", "(Ljava/io/InputStream;)V"}, {"getByteStream", "()Ljava/io/InputStream;"},
		{"setCharacterStream", "(Ljava/io/Reader;)V"}, {"getCharacterStream", "()Ljava/io/Reader;"},
	} {
		op := "sax_inputsource_" + map[string]string{
			"setPublicId": "setPublicId", "getPublicId": "getPublicId", "setSystemId": "setSystemId",
			"getSystemId": "getSystemId", "setEncoding": "setEncoding", "getEncoding": "getEncoding",
			"setByteStream": "setByteStream", "getByteStream": "getByteStream",
			"setCharacterStream": "setCharacterStream", "getCharacterStream": "getCharacterStream",
		}[p[0]]
		x("org/xml/sax/InputSource", p[0], p[1], op)
	}
	x("org/xml/sax/Attributes", "getLength", "()I", "sax_attrs_getLength")
	x("org/xml/sax/Attributes", "getValue", "(I)Ljava/lang/String;", "sax_attrs_getValue_i")
	x("org/xml/sax/Attributes", "getType", "(I)Ljava/lang/String;", "sax_attrs_getType_i")
	x("org/xml/sax/Attributes", "getQName", "(I)Ljava/lang/String;", "sax_attrs_getQName_i")
	x("org/xml/sax/Attributes", "getValue", "(Ljava/lang/String;)Ljava/lang/String;", "sax_attrs_getValue_name")
	x("org/xml/sax/Attributes", "getValue", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", "sax_attrs_getValue_ns")
	x("org/xml/sax/Attributes", "getType", "(Ljava/lang/String;)Ljava/lang/String;", "sax_attrs_getType_name")
	x("org/xml/sax/Attributes", "getType", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", "sax_attrs_getType_ns")
	x("org/xml/sax/Attributes", "getIndex", "(Ljava/lang/String;)I", "sax_attrs_getIndex_name")
	x("org/xml/sax/Attributes", "getIndex", "(Ljava/lang/String;Ljava/lang/String;)I", "sax_attrs_getIndex_ns")
	x("org/xml/sax/Attributes", "getLocalName", "(I)Ljava/lang/String;", "sax_attrs_getLocalName_i")
	x("org/xml/sax/Attributes", "getURI", "(I)Ljava/lang/String;", "sax_attrs_getURI_i")
	x("org/xml/sax/Locator", "getPublicId", "()Ljava/lang/String;", "sax_locator_getPublicId")
	x("org/xml/sax/Locator", "getSystemId", "()Ljava/lang/String;", "sax_locator_getSystemId")
	x("org/xml/sax/Locator", "getLineNumber", "()I", "sax_locator_getLineNumber")
	x("org/xml/sax/Locator", "getColumnNumber", "()I", "sax_locator_getColumnNumber")
	x("org/xml/sax/SAXException", "<init>", "()V", "exc_init_msg")
	x("org/xml/sax/SAXException", "<init>", "(Ljava/lang/String;)V", "exc_init_msg")
	x("org/xml/sax/SAXException", "<init>", "(Ljava/lang/Exception;)V", "exc_init_msg_cause")
	x("org/xml/sax/SAXException", "<init>", "(Ljava/lang/String;Ljava/lang/Exception;)V", "exc_init_msg_cause")
	x("org/xml/sax/SAXException", "getMessage", "()Ljava/lang/String;", "exc_getMessage2")
	x("org/xml/sax/SAXException", "getException", "()Ljava/lang/Exception;", "exc_getCause2")
	x("org/xml/sax/SAXParseException", "<init>", "(Ljava/lang/String;Lorg/xml/sax/Locator;)V", "exc_init_msg")
	x("org/xml/sax/SAXParseException", "<init>", "(Ljava/lang/String;Lorg/xml/sax/Locator;Ljava/lang/Exception;)V", "exc_init_msg_cause")
	x("org/xml/sax/SAXParseException", "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;II)V", "exc_init_msg")
	x("org/xml/sax/SAXParseException", "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;IILjava/lang/Exception;)V", "exc_init_msg_cause")
	x("org/xml/sax/SAXParseException", "getLineNumber", "()I", "sax_locator_getLineNumber")
	x("org/xml/sax/SAXParseException", "getColumnNumber", "()I", "sax_locator_getColumnNumber")
	x("org/xml/sax/SAXParseException", "getPublicId", "()Ljava/lang/String;", "sax_locator_getPublicId")
	x("org/xml/sax/SAXParseException", "getSystemId", "()Ljava/lang/String;", "sax_locator_getSystemId")
	// DefaultHandler no-ops and XMLReader.
	noop := func(name, desc string) {
		x("org/xml/sax/DefaultHandler", name, desc, "xml_struct_noop")
		x("org/xml/sax/helpers/DefaultHandler", name, desc, "xml_struct_noop")
	}
	x("org/xml/sax/DefaultHandler", "<init>", "()V", "xml_struct_noop")
	x("org/xml/sax/helpers/DefaultHandler", "<init>", "()V", "xml_struct_noop")
	noop("setDocumentLocator", "(Lorg/xml/sax/Locator;)V")
	noop("startDocument", "()V")
	noop("endDocument", "()V")
	noop("startPrefixMapping", "(Ljava/lang/String;Ljava/lang/String;)V")
	noop("endPrefixMapping", "(Ljava/lang/String;)V")
	noop("startElement", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Lorg/xml/sax/Attributes;)V")
	noop("endElement", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V")
	noop("characters", "([CII)V")
	noop("ignorableWhitespace", "([CII)V")
	noop("processingInstruction", "(Ljava/lang/String;Ljava/lang/String;)V")
	noop("skippedEntity", "(Ljava/lang/String;)V")
	noop("notationDecl", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V")
	noop("unparsedEntityDecl", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V")
	noop("warning", "(Lorg/xml/sax/SAXParseException;)V")
	noop("error", "(Lorg/xml/sax/SAXParseException;)V")
	x("org/xml/sax/DefaultHandler", "fatalError", "(Lorg/xml/sax/SAXParseException;)V", "sax_default_error")
	x("org/xml/sax/helpers/DefaultHandler", "fatalError", "(Lorg/xml/sax/SAXParseException;)V", "sax_default_error")
	x("org/xml/sax/DefaultHandler", "resolveEntity", "(Ljava/lang/String;Ljava/lang/String;)Lorg/xml/sax/InputSource;", "sax_default_resolveEntity")
	x("org/xml/sax/helpers/DefaultHandler", "resolveEntity", "(Ljava/lang/String;Ljava/lang/String;)Lorg/xml/sax/InputSource;", "sax_default_resolveEntity")
	noop("startDTD", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V")
	noop("endDTD", "()V")
	noop("startEntity", "(Ljava/lang/String;)V")
	noop("endEntity", "(Ljava/lang/String;)V")
	noop("startCDATA", "()V")
	noop("endCDATA", "()V")
	noop("comment", "([CII)V")
	x("org/xml/sax/XMLReader", "parse", "(Lorg/xml/sax/InputSource;)V", "xmlreader_parse")
	x("org/xml/sax/XMLReader", "parse", "(Ljava/lang/String;)V", "xmlreader_parse_systemId")
	x("org/xml/sax/XMLReader", "setContentHandler", "(Lorg/xml/sax/ContentHandler;)V", "xmlreader_setContentHandler")
	x("org/xml/sax/XMLReader", "getContentHandler", "()Lorg/xml/sax/ContentHandler;", "xmlreader_getContentHandler")
	x("org/xml/sax/XMLReader", "setErrorHandler", "(Lorg/xml/sax/ErrorHandler;)V", "xmlreader_setErrorHandler")
	x("org/xml/sax/XMLReader", "getErrorHandler", "()Lorg/xml/sax/ErrorHandler;", "xmlreader_getErrorHandler")
	x("org/xml/sax/XMLReader", "setDTDHandler", "(Lorg/xml/sax/DTDHandler;)V", "xmlreader_setDTDHandler")
	x("org/xml/sax/XMLReader", "setEntityResolver", "(Lorg/xml/sax/EntityResolver;)V", "xmlreader_setEntityResolver")
	x("org/xml/sax/XMLReader", "setFeature", "(Ljava/lang/String;Z)V", "xmlreader_setFeature")
	x("org/xml/sax/XMLReader", "getFeature", "(Ljava/lang/String;)Z", "xmlreader_getFeature")
	x("org/xml/sax/XMLReader", "setProperty", "(Ljava/lang/String;Ljava/lang/Object;)V", "xmlreader_setProperty")
	x("org/xml/sax/XMLReader", "getProperty", "(Ljava/lang/String;)Ljava/lang/Object;", "xmlreader_getProperty")

	// ---------------- StAX
	s("javax/xml/stream/XMLInputFactory", "newDefaultFactory", "()Ljavax/xml/stream/XMLInputFactory;", "xmlin_newDefault")
	s("javax/xml/stream/XMLInputFactory", "newInstance", "()Ljavax/xml/stream/XMLInputFactory;", "stax_in_factory_newInstance")
	s("javax/xml/stream/XMLInputFactory", "newInstance", "(Ljava/lang/String;Ljava/lang/ClassLoader;)Ljavax/xml/stream/XMLInputFactory;", "stax_in_factory_newInstance")
	s("javax/xml/stream/XMLInputFactory", "newFactory", "()Ljavax/xml/stream/XMLInputFactory;", "stax_in_factory_newFactory")
	s("javax/xml/stream/XMLInputFactory", "newFactory", "(Ljava/lang/String;Ljava/lang/ClassLoader;)Ljavax/xml/stream/XMLInputFactory;", "stax_in_factory_newFactory")
	x("javax/xml/stream/XMLInputFactory", "setProperty", "(Ljava/lang/String;Ljava/lang/Object;)V", "stax_in_factory_setProperty")
	x("javax/xml/stream/XMLInputFactory", "getProperty", "(Ljava/lang/String;)Ljava/lang/Object;", "stax_in_factory_getProperty")
	x("javax/xml/stream/XMLInputFactory", "setNamespaceAware", "(Z)V", "stax_in_factory_setNamespaceAware")
	x("javax/xml/stream/XMLInputFactory", "isNamespaceAware", "()Z", "stax_in_factory_isNamespaceAware")
	x("javax/xml/stream/XMLInputFactory", "setCoalescing", "(Z)V", "stax_in_factory_setCoalescing")
	x("javax/xml/stream/XMLInputFactory", "isCoalescing", "()Z", "stax_in_factory_isCoalescing")
	x("javax/xml/stream/XMLInputFactory", "setValidating", "(Z)V", "stax_in_factory_setValidating")
	x("javax/xml/stream/XMLInputFactory", "isValidating", "()Z", "stax_in_factory_isValidating")
	x("javax/xml/stream/XMLInputFactory", "setSupportDTD", "(Z)V", "stax_in_factory_setSupportDTD")
	x("javax/xml/stream/XMLInputFactory", "isSupportingExternalEntities", "()Z", "stax_in_factory_isSupportDTD")
	x("javax/xml/stream/XMLInputFactory", "createXMLStreamReader", "(Ljava/io/InputStream;)Ljavax/xml/stream/XMLStreamReader;", "stax_in_factory_create_stream")
	x("javax/xml/stream/XMLInputFactory", "createXMLStreamReader", "(Ljava/io/InputStream;Ljava/lang/String;)Ljavax/xml/stream/XMLStreamReader;", "stax_in_factory_create_stream_enc")
	x("javax/xml/stream/XMLInputFactory", "createXMLStreamReader", "(Ljava/io/Reader;)Ljavax/xml/stream/XMLStreamReader;", "stax_in_factory_create_stream_reader")
	x("javax/xml/stream/XMLInputFactory", "createXMLStreamReader", "(Ljava/lang/String;Ljava/io/InputStream;)Ljavax/xml/stream/XMLStreamReader;", "stax_in_factory_create_stream_sid_stream")
	x("javax/xml/stream/XMLInputFactory", "createXMLStreamReader", "(Ljava/lang/String;Ljava/io/Reader;)Ljavax/xml/stream/XMLStreamReader;", "stax_in_factory_create_stream_sid_reader")
	x("javax/xml/stream/XMLInputFactory", "createXMLStreamReader", "(Ljava/lang/String;)Ljavax/xml/stream/XMLStreamReader;", "stax_in_factory_create_stream_str")
	x("javax/xml/stream/XMLStreamReader", "hasNext", "()Z", "stax_reader_hasNext")
	x("javax/xml/stream/XMLStreamReader", "next", "()I", "stax_reader_next")
	x("javax/xml/stream/XMLStreamReader", "nextTag", "()I", "stax_reader_nextTag")
	x("javax/xml/stream/XMLStreamReader", "getEventType", "()I", "stax_reader_getEventType")
	x("javax/xml/stream/XMLStreamReader", "getName", "()Ljavax/xml/namespace/QName;", "stax_reader_getName")
	x("javax/xml/stream/XMLStreamReader", "getLocalName", "()Ljava/lang/String;", "stax_reader_getLocalName")
	x("javax/xml/stream/XMLStreamReader", "getPrefix", "()Ljava/lang/String;", "stax_reader_getPrefix")
	x("javax/xml/stream/XMLStreamReader", "getNamespaceURI", "()Ljava/lang/String;", "stax_reader_getNamespaceURI")
	x("javax/xml/stream/XMLStreamReader", "isStartElement", "()Z", "stax_reader_isStartElement")
	x("javax/xml/stream/XMLStreamReader", "isEndElement", "()Z", "stax_reader_isEndElement")
	x("javax/xml/stream/XMLStreamReader", "isCharacters", "()Z", "stax_reader_isCharacters")
	x("javax/xml/stream/XMLStreamReader", "isWhiteSpace", "()Z", "stax_reader_isWhiteSpace")
	x("javax/xml/stream/XMLStreamReader", "isStartDocument", "()Z", "stax_reader_isStartDocument")
	x("javax/xml/stream/XMLStreamReader", "isEndDocument", "()Z", "stax_reader_isEndDocument")
	x("javax/xml/stream/XMLStreamReader", "getText", "()Ljava/lang/String;", "stax_reader_getText")
	x("javax/xml/stream/XMLStreamReader", "getTextCharacters", "()[C", "stax_reader_getTextCharacters")
	x("javax/xml/stream/XMLStreamReader", "getTextCharacters", "(I[CII)I", "stax_reader_getTextCharacters_range")
	x("javax/xml/stream/XMLStreamReader", "getTextLength", "()I", "stax_reader_getTextLength")
	x("javax/xml/stream/XMLStreamReader", "getTextStart", "()I", "stax_reader_getTextStart")
	x("javax/xml/stream/XMLStreamReader", "getElementText", "()Ljava/lang/String;", "stax_reader_getElementText")
	x("javax/xml/stream/XMLStreamReader", "getAttributeCount", "()I", "stax_reader_getAttributeCount")
	x("javax/xml/stream/XMLStreamReader", "getAttributeName", "(I)Ljavax/xml/namespace/QName;", "stax_reader_getAttributeName")
	x("javax/xml/stream/XMLStreamReader", "getAttributeValue", "(I)Ljava/lang/String;", "stax_reader_getAttributeValue_i")
	x("javax/xml/stream/XMLStreamReader", "getAttributeValue", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", "stax_reader_getAttributeValue_ns")
	x("javax/xml/stream/XMLStreamReader", "getAttributeLocalName", "(I)Ljava/lang/String;", "stax_reader_getAttributeLocalName")
	x("javax/xml/stream/XMLStreamReader", "getAttributePrefix", "(I)Ljava/lang/String;", "stax_reader_getAttributePrefix")
	x("javax/xml/stream/XMLStreamReader", "getAttributeNamespace", "(I)Ljava/lang/String;", "stax_reader_getAttributeNamespace")
	x("javax/xml/stream/XMLStreamReader", "getNamespaceCount", "()I", "stax_reader_getNamespaceCount")
	x("javax/xml/stream/XMLStreamReader", "getNamespacePrefix", "(I)Ljava/lang/String;", "stax_reader_getNamespacePrefix")
	x("javax/xml/stream/XMLStreamReader", "getNamespaceURI", "(I)Ljava/lang/String;", "stax_reader_getNamespaceURI_i")
	x("javax/xml/stream/XMLStreamReader", "getLocation", "()Ljavax/xml/stream/Location;", "stax_reader_getLocation")
	x("javax/xml/stream/XMLStreamReader", "close", "()V", "stax_reader_close")
	x("javax/xml/stream/XMLStreamReader", "getProperty", "(Ljava/lang/String;)Ljava/lang/Object;", "stax_reader_getProperty")
	x("javax/xml/stream/Location", "getLineNumber", "()I", "stax_location_getLineNumber")
	x("javax/xml/stream/Location", "getColumnNumber", "()I", "stax_location_getColumnNumber")
	x("javax/xml/stream/Location", "getCharacterOffset", "()I", "stax_location_getCharacterOffset")
	x("javax/xml/stream/Location", "getPublicId", "()Ljava/lang/String;", "stax_location_getPublicId")
	x("javax/xml/stream/Location", "getSystemId", "()Ljava/lang/String;", "stax_location_getSystemId")
	s("javax/xml/stream/XMLOutputFactory", "newDefaultFactory", "()Ljavax/xml/stream/XMLOutputFactory;", "xmlout_newDefault")
	s("javax/xml/stream/XMLOutputFactory", "newInstance", "()Ljavax/xml/stream/XMLOutputFactory;", "stax_out_factory_newInstance")
	s("javax/xml/stream/XMLOutputFactory", "newInstance", "(Ljava/lang/String;Ljava/lang/ClassLoader;)Ljavax/xml/stream/XMLOutputFactory;", "stax_out_factory_newInstance")
	s("javax/xml/stream/XMLOutputFactory", "newFactory", "()Ljavax/xml/stream/XMLOutputFactory;", "stax_out_factory_newFactory")
	s("javax/xml/stream/XMLOutputFactory", "newFactory", "(Ljava/lang/String;Ljava/lang/ClassLoader;)Ljavax/xml/stream/XMLOutputFactory;", "stax_out_factory_newFactory")
	x("javax/xml/stream/XMLOutputFactory", "setProperty", "(Ljava/lang/String;Ljava/lang/Object;)V", "stax_out_factory_setProperty")
	x("javax/xml/stream/XMLOutputFactory", "getProperty", "(Ljava/lang/String;)Ljava/lang/Object;", "stax_out_factory_getProperty")
	x("javax/xml/stream/XMLOutputFactory", "isPropertySupported", "(Ljava/lang/String;)Z", "stax_out_factory_isPropertySupported")
	x("javax/xml/stream/XMLOutputFactory", "createXMLStreamWriter", "(Ljava/io/Writer;)Ljavax/xml/stream/XMLStreamWriter;", "stax_out_factory_create_writer")
	x("javax/xml/stream/XMLOutputFactory", "createXMLStreamWriter", "(Ljava/io/OutputStream;)Ljavax/xml/stream/XMLStreamWriter;", "stax_out_factory_create_writer_stream")
	x("javax/xml/stream/XMLOutputFactory", "createXMLStreamWriter", "(Ljava/io/OutputStream;Ljava/lang/String;)Ljavax/xml/stream/XMLStreamWriter;", "stax_out_factory_create_writer_stream_enc")
	x("javax/xml/stream/XMLStreamWriter", "writeStartDocument", "()V", "stax_writer_writeStartDocument")
	x("javax/xml/stream/XMLStreamWriter", "writeStartDocument", "(Ljava/lang/String;)V", "stax_writer_writeStartDocument_ver")
	x("javax/xml/stream/XMLStreamWriter", "writeStartDocument", "(Ljava/lang/String;Ljava/lang/String;)V", "stax_writer_writeStartDocument_ver_enc")
	x("javax/xml/stream/XMLStreamWriter", "writeEndDocument", "()V", "stax_writer_writeEndDocument")
	for _, p := range [][2]string{
		{"writeStartElement", "(Ljava/lang/String;)V"}, {"writeStartElement", "(Ljava/lang/String;Ljava/lang/String;)V"},
		{"writeStartElement", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V"},
		{"writeEmptyElement", "(Ljava/lang/String;)V"}, {"writeEmptyElement", "(Ljava/lang/String;Ljava/lang/String;)V"},
		{"writeEmptyElement", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V"},
	} {
		op := map[string]string{
			"writeStartElement(Ljava/lang/String;)V":                                     "stax_writer_writeStartElement",
			"writeStartElement(Ljava/lang/String;Ljava/lang/String;)V":                   "stax_writer_writeStartElement_ns",
			"writeStartElement(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V": "stax_writer_writeStartElement_ns2",
			"writeEmptyElement(Ljava/lang/String;)V":                                     "stax_writer_writeEmptyElement",
			"writeEmptyElement(Ljava/lang/String;Ljava/lang/String;)V":                   "stax_writer_writeEmptyElement_ns",
			"writeEmptyElement(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V": "stax_writer_writeEmptyElement_ns2",
		}[p[0]+p[1]]
		x("javax/xml/stream/XMLStreamWriter", p[0], p[1], op)
	}
	x("javax/xml/stream/XMLStreamWriter", "writeEndElement", "()V", "stax_writer_writeEndElement")
	x("javax/xml/stream/XMLStreamWriter", "writeAttribute", "(Ljava/lang/String;Ljava/lang/String;)V", "stax_writer_writeAttribute")
	x("javax/xml/stream/XMLStreamWriter", "writeAttribute", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", "stax_writer_writeAttribute_ns")
	x("javax/xml/stream/XMLStreamWriter", "writeAttribute", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", "stax_writer_writeAttribute_ns2")
	x("javax/xml/stream/XMLStreamWriter", "writeNamespace", "(Ljava/lang/String;Ljava/lang/String;)V", "stax_writer_writeNamespace")
	x("javax/xml/stream/XMLStreamWriter", "writeDefaultNamespace", "(Ljava/lang/String;)V", "stax_writer_writeDefaultNamespace")
	x("javax/xml/stream/XMLStreamWriter", "writeCharacters", "(Ljava/lang/String;)V", "stax_writer_writeCharacters")
	x("javax/xml/stream/XMLStreamWriter", "writeCharacters", "([CII)V", "stax_writer_writeCharacters_range")
	x("javax/xml/stream/XMLStreamWriter", "writeCData", "(Ljava/lang/String;)V", "stax_writer_writeCData")
	x("javax/xml/stream/XMLStreamWriter", "writeComment", "(Ljava/lang/String;)V", "stax_writer_writeComment")
	x("javax/xml/stream/XMLStreamWriter", "writeProcessingInstruction", "(Ljava/lang/String;)V", "stax_writer_writePI")
	x("javax/xml/stream/XMLStreamWriter", "writeProcessingInstruction", "(Ljava/lang/String;Ljava/lang/String;)V", "stax_writer_writePI_data")
	x("javax/xml/stream/XMLStreamWriter", "writeEntityRef", "(Ljava/lang/String;)V", "stax_writer_writeEntityRef")
	x("javax/xml/stream/XMLStreamWriter", "writeDTD", "(Ljava/lang/String;)V", "stax_writer_writeDTD")
	x("javax/xml/stream/XMLStreamWriter", "flush", "()V", "stax_writer_flush")
	x("javax/xml/stream/XMLStreamWriter", "close", "()V", "stax_writer_close")
	x("javax/xml/stream/XMLStreamException", "getLocation", "()Ljavax/xml/stream/Location;", "stax_reader_getLocation")

	// ---------------- QName
	x("javax/xml/namespace/QName", "<init>", "(Ljava/lang/String;)V", "qname_init_local")
	x("javax/xml/namespace/QName", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", "qname_init_ns")
	x("javax/xml/namespace/QName", "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", "qname_init_prefix")
	x("javax/xml/namespace/QName", "getNamespaceURI", "()Ljava/lang/String;", "qname_getNamespaceURI")
	x("javax/xml/namespace/QName", "getLocalPart", "()Ljava/lang/String;", "qname_getLocalPart")
	x("javax/xml/namespace/QName", "getPrefix", "()Ljava/lang/String;", "qname_getPrefix")
	x("javax/xml/namespace/QName", "toString", "()Ljava/lang/String;", "qname_toString")
	x("javax/xml/namespace/QName", "equals", "(Ljava/lang/Object;)Z", "qname_equals")
	x("javax/xml/namespace/QName", "hashCode", "()I", "qname_hashCode")
	s("javax/xml/namespace/QName", "valueOf", "(Ljava/lang/String;)Ljavax/xml/namespace/QName;", "qname_valueOf")

	// ---------------- XPath
	s("javax/xml/xpath/XPathFactory", "newInstance", "()Ljavax/xml/xpath/XPathFactory;", "xpath_factory_newInstance")
	s("javax/xml/xpath/XPathFactory", "newInstance", "(Ljava/lang/String;)Ljavax/xml/xpath/XPathFactory;", "xpath_factory_newInstance_uri")
	s("javax/xml/xpath/XPathFactory", "isObjectModelSupported", "(Ljava/lang/String;)Z", "xpath_factory_isObjectModelSupported")
	x("javax/xml/xpath/XPathFactory", "newXPath", "()Ljavax/xml/xpath/XPath;", "xpath_factory_newXPath")
	x("javax/xml/xpath/XPathFactory", "setFeature", "(Ljava/lang/String;Z)V", "xpath_factory_setFeature")
	x("javax/xml/xpath/XPathFactory", "getFeature", "(Ljava/lang/String;)Z", "xpath_factory_getFeature")
	x("javax/xml/xpath/XPathFactory", "setNamespaceContext", "(Ljavax/xml/namespace/NamespaceContext;)V", "xpath_factory_setNamespaceContext")
	x("javax/xml/xpath/XPathFactory", "getNamespaceContext", "()Ljavax/xml/namespace/NamespaceContext;", "xpath_factory_getNamespaceContext")
	x("javax/xml/xpath/XPathFactory", "setXPathVariableResolver", "(Ljavax/xml/xpath/XPathVariableResolver;)V", "xpath_factory_setVariableResolver")
	x("javax/xml/xpath/XPathFactory", "getXPathVariableResolver", "()Ljavax/xml/xpath/XPathVariableResolver;", "xpath_factory_getVariableResolver")
	x("javax/xml/xpath/XPathFactory", "setXPathFunctionResolver", "(Ljavax/xml/xpath/XPathFunctionResolver;)V", "xpath_factory_setXPathFunctionResolver")
	x("javax/xml/xpath/XPathFactory", "getXPathFunctionResolver", "()Ljavax/xml/xpath/XPathFunctionResolver;", "xpath_factory_getXPathFunctionResolver")
	x("javax/xml/xpath/XPath", "compile", "(Ljava/lang/String;)Ljavax/xml/xpath/XPathExpression;", "xpath_compile")
	x("javax/xml/xpath/XPath", "evaluate", "(Ljava/lang/String;Ljava/lang/Object;Ljavax/xml/namespace/QName;)Ljava/lang/Object;", "xpath_evaluate_obj_qname")
	x("javax/xml/xpath/XPath", "evaluate", "(Ljava/lang/String;Ljava/lang/Object;)Ljava/lang/String;", "xpath_evaluate_obj")
	x("javax/xml/xpath/XPath", "evaluate", "(Ljava/lang/String;Lorg/xml/sax/InputSource;Ljavax/xml/namespace/QName;)Ljava/lang/Object;", "xpath_evaluate_expr_obj_qname")
	x("javax/xml/xpath/XPath", "evaluate", "(Ljava/lang/String;Lorg/xml/sax/InputSource;)Ljava/lang/String;", "xpath_evaluate_inputsource")
	x("javax/xml/xpath/XPath", "setNamespaceContext", "(Ljavax/xml/namespace/NamespaceContext;)V", "xpath_setNamespaceContext")
	x("javax/xml/xpath/XPath", "getNamespaceContext", "()Ljavax/xml/namespace/NamespaceContext;", "xpath_getNamespaceContext")
	x("javax/xml/xpath/XPath", "setXPathVariableResolver", "(Ljavax/xml/xpath/XPathVariableResolver;)V", "xpath_setVariableResolver")
	x("javax/xml/xpath/XPath", "getXPathVariableResolver", "()Ljavax/xml/xpath/XPathVariableResolver;", "xpath_getVariableResolver")
	x("javax/xml/xpath/XPath", "setXPathFunctionResolver", "(Ljavax/xml/xpath/XPathFunctionResolver;)V", "xpath_setXPathFunctionResolver")
	x("javax/xml/xpath/XPath", "getXPathFunctionResolver", "()Ljavax/xml/xpath/XPathFunctionResolver;", "xpath_getXPathFunctionResolver")
	x("javax/xml/xpath/XPath", "reset", "()V", "xpath_reset")
	x("javax/xml/xpath/XPathExpression", "evaluate", "(Ljava/lang/Object;Ljavax/xml/namespace/QName;)Ljava/lang/Object;", "xp_expr_evaluate_obj_qname")
	x("javax/xml/xpath/XPathExpression", "evaluate", "(Ljava/lang/Object;)Ljava/lang/String;", "xp_expr_evaluate_obj")
	x("javax/xml/xpath/XPathExpression", "evaluate", "(Lorg/xml/sax/InputSource;Ljavax/xml/namespace/QName;)Ljava/lang/Object;", "xp_expr_evaluate_inputsource_qname")
	x("javax/xml/xpath/XPathExpression", "evaluate", "(Lorg/xml/sax/InputSource;)Ljava/lang/String;", "xp_expr_evaluate_inputsource")

	// ---------------- Transform
	s("javax/xml/transform/TransformerFactory", "newInstance", "()Ljavax/xml/transform/TransformerFactory;", "tf_factory_newInstance")
	s("javax/xml/transform/TransformerFactory", "newInstance", "(Ljava/lang/String;Ljava/lang/ClassLoader;)Ljavax/xml/transform/TransformerFactory;", "tf_factory_newInstance_uri")
	x("javax/xml/transform/TransformerFactory", "setFeature", "(Ljava/lang/String;Z)V", "tf_factory_setFeature")
	x("javax/xml/transform/TransformerFactory", "getFeature", "(Ljava/lang/String;)Z", "tf_factory_getFeature")
	x("javax/xml/transform/TransformerFactory", "setAttribute", "(Ljava/lang/String;Ljava/lang/Object;)V", "tf_factory_setAttribute")
	x("javax/xml/transform/TransformerFactory", "getAttribute", "(Ljava/lang/String;)Ljava/lang/Object;", "tf_factory_getAttribute")
	x("javax/xml/transform/TransformerFactory", "newTransformer", "()Ljavax/xml/transform/Transformer;", "tf_factory_newTransformer")
	x("javax/xml/transform/TransformerFactory", "newTransformer", "(Ljavax/xml/transform/Source;)Ljavax/xml/transform/Transformer;", "tf_factory_newTransformer_source")
	x("javax/xml/transform/TransformerFactory", "newTemplates", "(Ljavax/xml/transform/Source;)Ljavax/xml/transform/Templates;", "tf_factory_newTemplates")
	x("javax/xml/transform/TransformerFactory", "setURIResolver", "(Ljavax/xml/transform/URIResolver;)V", "tf_factory_setURIResolver")
	x("javax/xml/transform/TransformerFactory", "getURIResolver", "()Ljavax/xml/transform/URIResolver;", "tf_factory_getURIResolver")
	x("javax/xml/transform/TransformerFactory", "setErrorListener", "(Ljavax/xml/transform/ErrorListener;)V", "tf_factory_setErrorListener")
	x("javax/xml/transform/TransformerFactory", "getErrorListener", "()Ljavax/xml/transform/ErrorListener;", "tf_factory_getErrorListener")
	x("javax/xml/transform/TransformerFactory", "getAssociatedStylesheet", "(Ljavax/xml/transform/Source;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)Ljavax/xml/transform/Source;", "tf_factory_getAssociatedStylesheet")
	x("javax/xml/transform/Transformer", "transform", "(Ljavax/xml/transform/Source;Ljavax/xml/transform/Result;)V", "transformer_transform")
	x("javax/xml/transform/Transformer", "getOutputProperties", "()Ljava/util/Properties;", "transformer_getOutputProperties")
	x("javax/xml/transform/Transformer", "setOutputProperty", "(Ljava/lang/String;Ljava/lang/String;)V", "transformer_setOutputProperty")
	x("javax/xml/transform/Transformer", "getOutputProperty", "(Ljava/lang/String;)Ljava/lang/String;", "transformer_getOutputProperty")
	x("javax/xml/transform/Transformer", "setParameter", "(Ljava/lang/String;Ljava/lang/Object;)V", "transformer_setParameter")
	x("javax/xml/transform/Transformer", "getParameter", "(Ljava/lang/String;)Ljava/lang/Object;", "transformer_getParameter")
	x("javax/xml/transform/Transformer", "clearParameters", "()V", "transformer_clearParameters")
	x("javax/xml/transform/Transformer", "reset", "()V", "transformer_reset")
	x("javax/xml/transform/Transformer", "setURIResolver", "(Ljavax/xml/transform/URIResolver;)V", "transformer_setURIResolver")
	x("javax/xml/transform/Transformer", "getURIResolver", "()Ljavax/xml/transform/URIResolver;", "transformer_getURIResolver")
	x("javax/xml/transform/Transformer", "setErrorListener", "(Ljavax/xml/transform/ErrorListener;)V", "transformer_setErrorListener")
	x("javax/xml/transform/Transformer", "getErrorListener", "()Ljavax/xml/transform/ErrorListener;", "transformer_getErrorListener")
	x("javax/xml/transform/Templates", "newTransformer", "()Ljavax/xml/transform/Transformer;", "templates_newTransformer")
	x("javax/xml/transform/Templates", "getOutputProperties", "()Ljava/util/Properties;", "templates_getOutputProperties")
	x("javax/xml/transform/stream/StreamSource", "<init>", "()V", "streamsource_init0")
	x("javax/xml/transform/stream/StreamSource", "<init>", "(Ljava/lang/String;)V", "streamsource_init_sysid")
	x("javax/xml/transform/stream/StreamSource", "<init>", "(Ljava/io/File;)V", "streamsource_init_file")
	x("javax/xml/transform/stream/StreamSource", "<init>", "(Ljava/io/InputStream;)V", "streamsource_init_stream")
	x("javax/xml/transform/stream/StreamSource", "<init>", "(Ljava/io/Reader;)V", "streamsource_init_reader")
	for _, p := range [][3]string{
		{"setSystemId", "(Ljava/lang/String;)V", "streamsource_setSystemId"},
		{"getSystemId", "()Ljava/lang/String;", "streamsource_getSystemId"},
		{"setInputStream", "(Ljava/io/InputStream;)V", "streamsource_setInputStream"},
		{"getInputStream", "()Ljava/io/InputStream;", "streamsource_getInputStream"},
		{"setReader", "(Ljava/io/Reader;)V", "streamsource_setReader"},
		{"getReader", "()Ljava/io/Reader;", "streamsource_getReader"},
		{"setPublicId", "(Ljava/lang/String;)V", "streamsource_setPublicId"},
		{"getPublicId", "()Ljava/lang/String;", "streamsource_getPublicId"},
	} {
		x("javax/xml/transform/stream/StreamSource", p[0], p[1], p[2])
	}
	x("javax/xml/transform/stream/StreamResult", "<init>", "()V", "streamresult_init0")
	x("javax/xml/transform/stream/StreamResult", "<init>", "(Ljava/lang/String;)V", "streamresult_init_sysid")
	x("javax/xml/transform/stream/StreamResult", "<init>", "(Ljava/io/File;)V", "streamresult_init_file")
	x("javax/xml/transform/stream/StreamResult", "<init>", "(Ljava/io/OutputStream;)V", "streamresult_init_stream")
	x("javax/xml/transform/stream/StreamResult", "<init>", "(Ljava/io/Writer;)V", "streamresult_init_writer")
	for _, p := range [][3]string{
		{"setSystemId", "(Ljava/lang/String;)V", "streamresult_setSystemId"},
		{"getSystemId", "()Ljava/lang/String;", "streamresult_getSystemId"},
		{"setOutputStream", "(Ljava/io/OutputStream;)V", "streamresult_setOutputStream"},
		{"getOutputStream", "()Ljava/io/OutputStream;", "streamresult_getOutputStream"},
		{"setWriter", "(Ljava/io/Writer;)V", "streamresult_setWriter"},
		{"getWriter", "()Ljava/io/Writer;", "streamresult_getWriter"},
	} {
		x("javax/xml/transform/stream/StreamResult", p[0], p[1], p[2])
	}
	x("javax/xml/transform/dom/DOMSource", "<init>", "()V", "domsource_init0")
	x("javax/xml/transform/dom/DOMSource", "<init>", "(Lorg/w3c/dom/Node;)V", "domsource_init_node")
	x("javax/xml/transform/dom/DOMSource", "setNode", "(Lorg/w3c/dom/Node;)V", "domsource_setNode")
	x("javax/xml/transform/dom/DOMSource", "getNode", "()Lorg/w3c/dom/Node;", "domsource_getNode")
	x("javax/xml/transform/dom/DOMSource", "setSystemId", "(Ljava/lang/String;)V", "domsource_setSystemId")
	x("javax/xml/transform/dom/DOMSource", "getSystemId", "()Ljava/lang/String;", "domsource_getSystemId")
	x("javax/xml/transform/dom/DOMResult", "<init>", "()V", "domresult_init0")
	x("javax/xml/transform/dom/DOMResult", "<init>", "(Lorg/w3c/dom/Node;)V", "domresult_init_node")
	x("javax/xml/transform/dom/DOMResult", "<init>", "(Lorg/w3c/dom/Node;Ljava/lang/String;)V", "domresult_init_node_sysid")
	x("javax/xml/transform/dom/DOMResult", "setNode", "(Lorg/w3c/dom/Node;)V", "domresult_setNode")
	x("javax/xml/transform/dom/DOMResult", "getNode", "()Lorg/w3c/dom/Node;", "domresult_getNode")
	x("javax/xml/transform/dom/DOMResult", "setSystemId", "(Ljava/lang/String;)V", "domresult_setSystemId")
	x("javax/xml/transform/dom/DOMResult", "getSystemId", "()Ljava/lang/String;", "domresult_getSystemId")
	x("javax/xml/transform/dom/DOMResult", "setNextSibling", "(Lorg/w3c/dom/Node;)V", "domresult_setNextSibling")
	x("javax/xml/transform/dom/DOMResult", "getNextSibling", "()Lorg/w3c/dom/Node;", "domresult_getNextSibling")
	x("javax/xml/transform/sax/SAXSource", "<init>", "()V", "saxsource_init0")
	x("javax/xml/transform/sax/SAXSource", "<init>", "(Lorg/xml/sax/InputSource;)V", "saxsource_init_inputsource")
	x("javax/xml/transform/sax/SAXSource", "getInputSource", "()Lorg/xml/sax/InputSource;", "saxsource_getInputSource")
	x("javax/xml/transform/sax/SAXSource", "setInputSource", "(Lorg/xml/sax/InputSource;)V", "saxsource_setInputSource")
	x("javax/xml/transform/sax/SAXSource", "setSystemId", "(Ljava/lang/String;)V", "saxsource_setSystemId")
	x("javax/xml/transform/sax/SAXSource", "getSystemId", "()Ljava/lang/String;", "saxsource_getSystemId")
	x("javax/xml/transform/sax/SAXResult", "<init>", "()V", "saxresult_init0")
	x("javax/xml/transform/sax/SAXResult", "<init>", "(Lorg/xml/sax/ContentHandler;)V", "saxresult_init_handler")
	x("javax/xml/transform/sax/SAXResult", "setHandler", "(Lorg/xml/sax/ContentHandler;)V", "saxresult_setHandler")
	x("javax/xml/transform/sax/SAXResult", "getHandler", "()Lorg/xml/sax/ContentHandler;", "saxresult_getHandler")
	x("javax/xml/transform/sax/SAXResult", "setSystemId", "(Ljava/lang/String;)V", "saxresult_setSystemId")
	x("javax/xml/transform/sax/SAXResult", "getSystemId", "()Ljava/lang/String;", "saxresult_getSystemId")
	x("javax/xml/transform/stax/StAXSource", "<init>", "()V", "staxsource_init0")
	x("javax/xml/transform/stax/StAXSource", "<init>", "(Ljavax/xml/stream/XMLStreamReader;)V", "staxsource_init_reader")
	x("javax/xml/transform/stax/StAXSource", "getXMLStreamReader", "()Ljavax/xml/stream/XMLStreamReader;", "staxsource_getXMLStreamReader")
	x("javax/xml/transform/stax/StAXSource", "getXMLEventReader", "()Ljavax/xml/stream/XMLEventReader;", "staxsource_getXMLEventReader")
	x("javax/xml/transform/stax/StAXResult", "<init>", "()V", "staxresult_init0")
	x("javax/xml/transform/stax/StAXResult", "<init>", "(Ljavax/xml/stream/XMLStreamWriter;)V", "staxresult_init_writer")
	x("javax/xml/transform/stax/StAXResult", "getXMLStreamWriter", "()Ljavax/xml/stream/XMLStreamWriter;", "staxresult_getXMLStreamWriter")
	x("javax/xml/transform/stax/StAXResult", "getXMLEventWriter", "()Ljavax/xml/stream/XMLEventWriter;", "staxresult_getXMLEventWriter")

	// ---------------- Validation
	s("javax/xml/validation/SchemaFactory", "newInstance", "(Ljava/lang/String;)Ljavax/xml/validation/SchemaFactory;", "sf_factory_newInstance_lang")
	s("javax/xml/validation/SchemaFactory", "newInstance", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/ClassLoader;)Ljavax/xml/validation/SchemaFactory;", "sf_factory_newInstance_lang")
	x("javax/xml/validation/SchemaFactory", "newSchema", "()Ljavax/xml/validation/Schema;", "sf_factory_newSchema")
	x("javax/xml/validation/SchemaFactory", "newSchema", "(Ljavax/xml/transform/Source;)Ljavax/xml/validation/Schema;", "sf_factory_newSchema_source")
	x("javax/xml/validation/SchemaFactory", "newSchema", "([Ljavax/xml/transform/Source;)Ljavax/xml/validation/Schema;", "sf_factory_newSchema_sources")
	x("javax/xml/validation/SchemaFactory", "newSchema", "(Ljava/io/File;)Ljavax/xml/validation/Schema;", "sf_factory_newSchema_file")
	x("javax/xml/validation/SchemaFactory", "newSchema", "(Ljava/net/URL;)Ljavax/xml/validation/Schema;", "sf_factory_newSchema_url")
	x("javax/xml/validation/SchemaFactory", "setErrorHandler", "(Lorg/xml/sax/ErrorHandler;)V", "sf_factory_setErrorHandler")
	x("javax/xml/validation/SchemaFactory", "getErrorHandler", "()Lorg/xml/sax/ErrorHandler;", "sf_factory_getErrorHandler")
	x("javax/xml/validation/SchemaFactory", "setResourceResolver", "(Lorg/w3c/dom/ls/LSResourceResolver;)V", "sf_factory_setResourceResolver")
	x("javax/xml/validation/SchemaFactory", "getResourceResolver", "()Lorg/w3c/dom/ls/LSResourceResolver;", "sf_factory_getResourceResolver")
	x("javax/xml/validation/SchemaFactory", "setFeature", "(Ljava/lang/String;Z)V", "sf_factory_setFeature")
	x("javax/xml/validation/SchemaFactory", "getFeature", "(Ljava/lang/String;)Z", "sf_factory_getFeature")
	x("javax/xml/validation/SchemaFactory", "setProperty", "(Ljava/lang/String;Ljava/lang/Object;)V", "sf_factory_setProperty")
	x("javax/xml/validation/SchemaFactory", "getProperty", "(Ljava/lang/String;)Ljava/lang/Object;", "sf_factory_getProperty")
	s("javax/xml/validation/SchemaFactory", "isSchemaLanguageSupported", "(Ljava/lang/String;)Z", "sf_factory_isSchemaLanguageSupported")
	x("javax/xml/validation/Schema", "newValidator", "()Ljavax/xml/validation/Validator;", "schema_newValidator")
	x("javax/xml/validation/Schema", "newValidatorHandler", "()Ljavax/xml/validation/ValidatorHandler;", "schema_newValidatorHandler")
	x("javax/xml/validation/Validator", "validate", "(Ljavax/xml/transform/Source;)V", "validator_validate_source")
	x("javax/xml/validation/Validator", "validate", "(Ljavax/xml/transform/Source;Ljavax/xml/transform/Result;)V", "validator_validate_source_result")
	x("javax/xml/validation/Validator", "reset", "()V", "validator_reset")
	x("javax/xml/validation/Validator", "setErrorHandler", "(Lorg/xml/sax/ErrorHandler;)V", "validator_setErrorHandler")
	x("javax/xml/validation/Validator", "getErrorHandler", "()Lorg/xml/sax/ErrorHandler;", "validator_getErrorHandler")
	x("javax/xml/validation/Validator", "setResourceResolver", "(Lorg/w3c/dom/ls/LSResourceResolver;)V", "validator_setResourceResolver")
	x("javax/xml/validation/Validator", "getResourceResolver", "()Lorg/w3c/dom/ls/LSResourceResolver;", "validator_getResourceResolver")
	x("javax/xml/validation/Validator", "setFeature", "(Ljava/lang/String;Z)V", "validator_setFeature")
	x("javax/xml/validation/Validator", "getFeature", "(Ljava/lang/String;)Z", "validator_getFeature")
	x("javax/xml/validation/Validator", "setProperty", "(Ljava/lang/String;Ljava/lang/Object;)V", "validator_setProperty")
	x("javax/xml/validation/Validator", "getProperty", "(Ljava/lang/String;)Ljava/lang/Object;", "validator_getProperty")
	x("javax/xml/validation/Validator", "getTypeInfoProvider", "()Ljavax/xml/validation/TypeInfoProvider;", "validator_getTypeInfoProvider")

	// ---------------- XML Signature / Crypto
	s("javax/xml/crypto/dsig/XMLSignatureFactory", "newInstance", "()Ljavax/xml/crypto/dsig/XMLSignatureFactory;", "xsf_newInstance")
	s("javax/xml/crypto/dsig/XMLSignatureFactory", "newInstance", "(Ljava/lang/String;)Ljavax/xml/crypto/dsig/XMLSignatureFactory;", "xsf_newInstance_str")
	s("javax/xml/crypto/dsig/XMLSignatureFactory", "newInstance", "(Ljava/lang/String;Ljava/lang/ClassLoader;)Ljavax/xml/crypto/dsig/XMLSignatureFactory;", "xsf_newInstance_str")
	s("javax/xml/crypto/dsig/XMLSignatureFactory", "getInstance", "(Ljava/lang/String;)Ljavax/xml/crypto/dsig/XMLSignatureFactory;", "xsf_getInstance")
	s("javax/xml/crypto/dsig/XMLSignatureFactory", "getInstance", "(Ljava/lang/String;Ljava/lang/ClassLoader;)Ljavax/xml/crypto/dsig/XMLSignatureFactory;", "xsf_getInstance")
	x("javax/xml/crypto/dsig/XMLSignatureFactory", "newDigestMethod", "(Ljava/lang/String;Ljavax/xml/crypto/dsig/spec/DigestMethodParameterSpec;)Ljavax/xml/crypto/dsig/DigestMethod;", "xsf_newDigestMethod")
	x("javax/xml/crypto/dsig/XMLSignatureFactory", "newCanonicalizationMethod", "(Ljava/lang/String;Ljavax/xml/crypto/dsig/spec/C14NMethodParameterSpec;)Ljavax/xml/crypto/dsig/CanonicalizationMethod;", "xsf_newCanonicalizationMethod")
	x("javax/xml/crypto/dsig/XMLSignatureFactory", "newCanonicalizationMethod", "(Ljava/lang/String;Ljavax/xml/crypto/XMLStructure;)Ljavax/xml/crypto/dsig/CanonicalizationMethod;", "xsf_newCanonicalizationMethod")
	x("javax/xml/crypto/dsig/XMLSignatureFactory", "newSignatureMethod", "(Ljava/lang/String;Ljavax/xml/crypto/dsig/spec/SignatureMethodParameterSpec;)Ljavax/xml/crypto/dsig/SignatureMethod;", "xsf_newSignatureMethod")
	x("javax/xml/crypto/dsig/XMLSignatureFactory", "newReference", "(Ljava/lang/String;Ljavax/xml/crypto/dsig/DigestMethod;Ljava/util/List;)Ljavax/xml/crypto/dsig/Reference;", "xsf_newReference_3")
	x("javax/xml/crypto/dsig/XMLSignatureFactory", "newReference", "(Ljava/lang/String;Ljavax/xml/crypto/dsig/DigestMethod;Ljava/util/List;Ljava/lang/String;)Ljavax/xml/crypto/dsig/Reference;", "xsf_newReference_4")
	x("javax/xml/crypto/dsig/XMLSignatureFactory", "newReference", "(Ljava/lang/String;Ljavax/xml/crypto/dsig/DigestMethod;Ljava/util/List;Ljava/lang/String;Ljava/lang/String;)Ljavax/xml/crypto/dsig/Reference;", "xsf_newReference_5")
	x("javax/xml/crypto/dsig/XMLSignatureFactory", "newSignedInfo", "(Ljavax/xml/crypto/dsig/CanonicalizationMethod;Ljavax/xml/crypto/dsig/SignatureMethod;Ljava/util/List;)Ljavax/xml/crypto/dsig/SignedInfo;", "xsf_newSignedInfo_3")
	x("javax/xml/crypto/dsig/XMLSignatureFactory", "newSignedInfo", "(Ljavax/xml/crypto/dsig/CanonicalizationMethod;Ljavax/xml/crypto/dsig/SignatureMethod;Ljava/util/List;Ljava/lang/String;)Ljavax/xml/crypto/dsig/SignedInfo;", "xsf_newSignedInfo_4")
	x("javax/xml/crypto/dsig/XMLSignatureFactory", "newXMLObject", "(Ljava/util/List;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)Ljavax/xml/crypto/dsig/XMLObject;", "xsf_newXMLObject")
	x("javax/xml/crypto/dsig/XMLSignatureFactory", "newKeyInfo", "(Ljava/util/List;)Ljavax/xml/crypto/dsig/keyinfo/KeyInfo;", "xsf_newKeyInfo")
	x("javax/xml/crypto/dsig/XMLSignatureFactory", "newKeyInfo", "(Ljava/util/List;Ljava/lang/String;)Ljavax/xml/crypto/dsig/keyinfo/KeyInfo;", "xsf_newKeyInfo_id")
	x("javax/xml/crypto/dsig/XMLSignatureFactory", "newTransform", "(Ljava/lang/String;)Ljavax/xml/crypto/dsig/Transform;", "xsf_newTransform")
	x("javax/xml/crypto/dsig/XMLSignatureFactory", "newTransform", "(Ljava/lang/String;Ljavax/xml/crypto/dsig/spec/TransformParameterSpec;)Ljavax/xml/crypto/dsig/Transform;", "xsf_newTransform")
	x("javax/xml/crypto/dsig/XMLSignatureFactory", "newTransform", "(Ljava/lang/String;Ljavax/xml/crypto/XMLStructure;)Ljavax/xml/crypto/dsig/Transform;", "xsf_newTransform")
	x("javax/xml/crypto/dsig/XMLSignatureFactory", "unmarshalXMLSignature", "(Ljavax/xml/crypto/dsig/XMLValidateContext;)Ljavax/xml/crypto/dsig/XMLSignature;", "xsf_unmarshalXMLSignature")
	x("javax/xml/crypto/dsig/DigestMethod", "getAlgorithm", "()Ljava/lang/String;", "digest_getAlgorithm")
	x("javax/xml/crypto/dsig/DigestMethod", "getParameters", "()Ljava/security/spec/AlgorithmParameterSpec;", "digest_getParameters")
	x("javax/xml/crypto/dsig/CanonicalizationMethod", "getAlgorithm", "()Ljava/lang/String;", "c14n_getAlgorithm")
	x("javax/xml/crypto/dsig/CanonicalizationMethod", "getParameters", "()Ljava/security/spec/AlgorithmParameterSpec;", "c14n_getParameters")
	x("javax/xml/crypto/dsig/SignatureMethod", "getAlgorithm", "()Ljava/lang/String;", "sigmethod_getAlgorithm")
	x("javax/xml/crypto/dsig/SignatureMethod", "getParameters", "()Ljava/security/spec/AlgorithmParameterSpec;", "sigmethod_getParameters")
	x("javax/xml/crypto/dsig/Transform", "getAlgorithm", "()Ljava/lang/String;", "transform_getAlgorithm")
	x("javax/xml/crypto/dsig/Transform", "getParameters", "()Ljava/security/spec/AlgorithmParameterSpec;", "transform_getParameters")
	x("javax/xml/crypto/dsig/Reference", "getURI", "()Ljava/lang/String;", "ref_getURI")
	x("javax/xml/crypto/dsig/Reference", "getDigestMethod", "()Ljavax/xml/crypto/dsig/DigestMethod;", "ref_getDigestMethod")
	x("javax/xml/crypto/dsig/Reference", "getDigestValue", "()[B", "ref_getDigestValue")
	x("javax/xml/crypto/dsig/Reference", "getTransforms", "()Ljava/util/List;", "ref_getTransforms")
	x("javax/xml/crypto/dsig/Reference", "getType", "()Ljava/lang/String;", "ref_getType")
	x("javax/xml/crypto/dsig/Reference", "getId", "()Ljava/lang/String;", "ref_getId")
	x("javax/xml/crypto/dsig/Reference", "validate", "(Ljavax/xml/crypto/dsig/XMLValidateContext;)Z", "ref_validate")
	x("javax/xml/crypto/dsig/SignedInfo", "getCanonicalizationMethod", "()Ljavax/xml/crypto/dsig/CanonicalizationMethod;", "signedinfo_getCanonicalizationMethod")
	x("javax/xml/crypto/dsig/SignedInfo", "getSignatureMethod", "()Ljavax/xml/crypto/dsig/SignatureMethod;", "signedinfo_getSignatureMethod")
	x("javax/xml/crypto/dsig/SignedInfo", "getReferences", "()Ljava/util/List;", "signedinfo_getReferences")
	x("javax/xml/crypto/dsig/SignedInfo", "getId", "()Ljava/lang/String;", "signedinfo_getId")
	x("javax/xml/crypto/dsig/XMLSignature$SignatureValue", "getValue", "()[B", "sigvalue_getValue")
	x("javax/xml/crypto/dsig/XMLSignature$SignatureValue", "getId", "()Ljava/lang/String;", "sigvalue_getId")
	x("javax/xml/crypto/dsig/XMLSignature$SignatureValue", "validate", "(Ljavax/xml/crypto/dsig/XMLValidateContext;)Z", "sigvalue_validate")
	x("javax/xml/crypto/dsig/keyinfo/KeyInfo", "getContent", "()Ljava/util/List;", "keyinfo_getContent")
	x("javax/xml/crypto/dsig/keyinfo/KeyInfo", "getId", "()Ljava/lang/String;", "keyinfo_getId")
	x("javax/xml/crypto/dsig/keyinfo/KeyName", "getName", "()Ljava/lang/String;", "keyname_getName")
	x("javax/xml/crypto/dsig/XMLSignature", "sign", "(Ljavax/xml/crypto/dsig/XMLSignContext;)V", "xmlsig_sign")
	x("javax/xml/crypto/dsig/XMLSignature", "validate", "(Ljavax/xml/crypto/dsig/XMLValidateContext;)Z", "xmlsig_validate")
	x("javax/xml/crypto/dsig/XMLSignature", "getSignedInfo", "()Ljavax/xml/crypto/dsig/SignedInfo;", "xmlsig_getSignedInfo")
	x("javax/xml/crypto/dsig/XMLSignature", "getKeyInfo", "()Ljavax/xml/crypto/dsig/keyinfo/KeyInfo;", "xmlsig_getKeyInfo")
	x("javax/xml/crypto/dsig/XMLSignature", "getObjects", "()Ljava/util/List;", "xmlsig_getObjects")
	x("javax/xml/crypto/dsig/XMLSignature", "getSignatureValue", "()Ljavax/xml/crypto/dsig/XMLSignature$SignatureValue;", "xmlsig_getSignatureValue")
	x("javax/xml/crypto/dsig/XMLSignature", "getId", "()Ljava/lang/String;", "xmlsig_getId")
	s("javax/xml/crypto/dsig/XMLSignatureFactory", "getInstance", "()Ljavax/xml/crypto/dsig/XMLSignatureFactory;", "xsf_getInstance0")
	x("javax/xml/crypto/dsig/XMLSignatureFactory", "newXMLSignature", "(Ljavax/xml/crypto/dsig/SignedInfo;Ljavax/xml/crypto/dsig/keyinfo/KeyInfo;)Ljavax/xml/crypto/dsig/XMLSignature;", "xsf_newXMLSignature_2")
	x("javax/xml/crypto/dsig/XMLSignatureFactory", "newXMLSignature", "(Ljavax/xml/crypto/dsig/SignedInfo;Ljavax/xml/crypto/dsig/keyinfo/KeyInfo;Ljava/util/List;Ljava/lang/String;Ljava/lang/String;)Ljavax/xml/crypto/dsig/XMLSignature;", "xsf_newXMLSignature_5")
	x("javax/xml/crypto/dsig/XMLSignatureFactory", "newReference", "(Ljava/lang/String;Ljavax/xml/crypto/dsig/DigestMethod;)Ljavax/xml/crypto/dsig/Reference;", "xsf_newReference_2")
	x("javax/xml/crypto/dsig/XMLSignatureFactory", "newReference", "(Ljava/lang/String;Ljavax/xml/crypto/dsig/DigestMethod;Ljava/util/List;Ljava/lang/String;Ljava/lang/String;[B)Ljavax/xml/crypto/dsig/Reference;", "xsf_newReference_6")
	s("javax/xml/crypto/dsig/keyinfo/KeyInfoFactory", "getInstance", "()Ljavax/xml/crypto/dsig/keyinfo/KeyInfoFactory;", "kif_getInstance")
	s("javax/xml/crypto/dsig/keyinfo/KeyInfoFactory", "getInstance", "(Ljava/lang/String;)Ljavax/xml/crypto/dsig/keyinfo/KeyInfoFactory;", "kif_getInstance_str")
	s("javax/xml/crypto/dsig/keyinfo/KeyInfoFactory", "newInstance", "()Ljavax/xml/crypto/dsig/keyinfo/KeyInfoFactory;", "kif_newInstance")
	s("javax/xml/crypto/dsig/keyinfo/KeyInfoFactory", "newInstance", "(Ljava/lang/String;)Ljavax/xml/crypto/dsig/keyinfo/KeyInfoFactory;", "kif_newInstance_str")
	x("javax/xml/crypto/dsig/keyinfo/KeyInfoFactory", "newKeyInfo", "(Ljava/util/List;)Ljavax/xml/crypto/dsig/keyinfo/KeyInfo;", "kif_newKeyInfo")
	x("javax/xml/crypto/dsig/keyinfo/KeyInfoFactory", "newKeyInfo", "(Ljava/util/List;Ljava/lang/String;)Ljavax/xml/crypto/dsig/keyinfo/KeyInfo;", "kif_newKeyInfo_id")
	x("javax/xml/crypto/dsig/keyinfo/KeyInfoFactory", "newKeyName", "(Ljava/lang/String;)Ljavax/xml/crypto/dsig/keyinfo/KeyName;", "kif_newKeyName")
	x("javax/xml/crypto/dsig/dom/DOMSignContext", "<init>", "(Ljava/security/Key;Lorg/w3c/dom/Node;)V", "context_init_key_node")
	x("javax/xml/crypto/dsig/dom/DOMSignContext", "<init>", "(Ljava/security/Key;Lorg/w3c/dom/Node;Lorg/w3c/dom/Node;)V", "context_init_key_node_sibling")
	x("javax/xml/crypto/dsig/dom/DOMSignContext", "<init>", "(Ljavax/xml/crypto/KeySelector;Lorg/w3c/dom/Node;)V", "context_init_key_node")
	x("javax/xml/crypto/dsig/dom/DOMValidateContext", "<init>", "(Ljava/security/Key;Lorg/w3c/dom/Node;)V", "context_init_key_node")
	x("javax/xml/crypto/dsig/dom/DOMValidateContext", "<init>", "(Ljavax/xml/crypto/KeySelector;Lorg/w3c/dom/Node;)V", "context_init_key_node")
	x("javax/xml/crypto/dsig/dom/DOMValidateContext", "setNode", "(Lorg/w3c/dom/Node;)V", "domctx_setNode")
	x("javax/xml/crypto/dsig/dom/DOMValidateContext", "getNode", "()Lorg/w3c/dom/Node;", "domctx_getNode")
	x("javax/xml/crypto/dsig/dom/DOMSignContext", "setParent", "(Lorg/w3c/dom/Node;)V", "domctx_setParent")
	x("javax/xml/crypto/dsig/dom/DOMSignContext", "setNextSibling", "(Lorg/w3c/dom/Node;)V", "domctx_setNextSibling")
	x("javax/xml/crypto/dsig/dom/DOMValidateContext", "setProperty", "(Ljava/lang/String;Ljava/lang/Object;)V", "context_setProperty")
	x("javax/xml/crypto/dsig/dom/DOMValidateContext", "getProperty", "(Ljava/lang/String;)Ljava/lang/Object;", "context_getProperty")
	x("javax/xml/crypto/dsig/dom/DOMSignContext", "setProperty", "(Ljava/lang/String;Ljava/lang/Object;)V", "context_setProperty")
	x("javax/xml/crypto/dsig/dom/DOMSignContext", "getProperty", "(Ljava/lang/String;)Ljava/lang/Object;", "context_getProperty")
	x("javax/crypto/spec/SecretKeySpec", "<init>", "([BLjava/lang/String;)V", "secretkeyspec_init")
	x("javax/crypto/spec/SecretKeySpec", "<init>", "([BIILjava/lang/String;)V", "secretkeyspec_init")
	x("javax/crypto/spec/SecretKeySpec", "getEncoded", "()[B", "secretkeyspec_getEncoded")
	x("javax/crypto/spec/SecretKeySpec", "getAlgorithm", "()Ljava/lang/String;", "secretkeyspec_getAlgorithm")
	x("javax/crypto/spec/SecretKeySpec", "getFormat", "()Ljava/lang/String;", "secretkeyspec_getFormat")
	x("java/security/Key", "getEncoded", "()[B", "secretkeyspec_getEncoded")
	x("java/security/Key", "getAlgorithm", "()Ljava/lang/String;", "secretkeyspec_getAlgorithm")
	x("java/security/Key", "getFormat", "()Ljava/lang/String;", "secretkeyspec_getFormat")
	x("javax/crypto/SecretKey", "getEncoded", "()[B", "secretkeyspec_getEncoded")
	x("javax/crypto/SecretKey", "getAlgorithm", "()Ljava/lang/String;", "secretkeyspec_getAlgorithm")
	x("javax/crypto/SecretKey", "getFormat", "()Ljava/lang/String;", "secretkeyspec_getFormat")

	// Extra common StAX/DOM/Transform methods
	x("javax/xml/stream/XMLStreamReader", "getNamespaceURI", "(Ljava/lang/String;)Ljava/lang/String;", "stax_reader_getNamespaceURI_pfx")
	x("javax/xml/stream/XMLStreamReader", "hasName", "()Z", "stax_reader_hasName")
	x("javax/xml/stream/XMLStreamReader", "hasText", "()Z", "stax_reader_hasText")
	x("javax/xml/stream/XMLStreamReader", "getPITarget", "()Ljava/lang/String;", "stax_reader_getPITarget")
	x("javax/xml/stream/XMLStreamReader", "getPIData", "()Ljava/lang/String;", "stax_reader_getPIData")
	x("javax/xml/stream/XMLStreamReader", "getEncoding", "()Ljava/lang/String;", "stax_reader_getEncoding")
	x("javax/xml/stream/XMLStreamReader", "getVersion", "()Ljava/lang/String;", "stax_reader_getVersion")
	x("javax/xml/stream/XMLStreamReader", "getCharacterEncodingScheme", "()Ljava/lang/String;", "stax_reader_getCharacterEncodingScheme")
	x("javax/xml/stream/XMLStreamReader", "isStandalone", "()Z", "stax_reader_isStandalone")
	x("javax/xml/stream/XMLStreamReader", "standaloneSet", "()Z", "stax_reader_standaloneSet")
	x("javax/xml/stream/XMLStreamReader", "getAttributeType", "(I)Ljava/lang/String;", "stax_reader_getAttributeType")
	x("javax/xml/stream/XMLStreamReader", "isAttributeSpecified", "(I)Z", "stax_reader_isAttributeSpecified")
	x("javax/xml/stream/XMLStreamReader", "require", "(ILjava/lang/String;Ljava/lang/String;)V", "stax_reader_require")
	x("javax/xml/stream/XMLStreamWriter", "getPrefix", "(Ljava/lang/String;)Ljava/lang/String;", "stax_writer_getPrefix")
	x("javax/xml/stream/XMLStreamWriter", "setPrefix", "(Ljava/lang/String;Ljava/lang/String;)V", "stax_writer_setPrefix")
	x("javax/xml/stream/XMLStreamWriter", "setDefaultNamespace", "(Ljava/lang/String;)V", "stax_writer_setDefaultNamespace")
	x("javax/xml/stream/XMLStreamWriter", "setNamespaceContext", "(Ljavax/xml/namespace/NamespaceContext;)V", "stax_writer_setNamespaceContext")
	x("javax/xml/stream/XMLStreamWriter", "getNamespaceContext", "()Ljavax/xml/namespace/NamespaceContext;", "stax_writer_getNamespaceContext")
	x("javax/xml/stream/XMLStreamWriter", "getProperty", "(Ljava/lang/String;)Ljava/lang/Object;", "stax_writer_getProperty")
	x("javax/xml/transform/stream/StreamSource", "<init>", "(Ljava/io/InputStream;Ljava/lang/String;)V", "streamsource_init_stream_sysid")
	x("javax/xml/transform/stream/StreamSource", "<init>", "(Ljava/io/Reader;Ljava/lang/String;)V", "streamsource_init_reader_sysid")
	x("javax/xml/transform/stream/StreamSource", "isEmpty", "()Z", "streamsource_isEmpty")
	x("javax/xml/transform/dom/DOMSource", "isEmpty", "()Z", "domsource_isEmpty")
	x("javax/xml/transform/dom/DOMSource", "<init>", "(Lorg/w3c/dom/Node;Ljava/lang/String;)V", "domsource_init_node_sysid")
	x("javax/xml/transform/dom/DOMResult", "<init>", "(Lorg/w3c/dom/Node;Lorg/w3c/dom/Node;)V", "domresult_init_node_next")
	x("javax/xml/transform/dom/DOMResult", "<init>", "(Lorg/w3c/dom/Node;Lorg/w3c/dom/Node;Ljava/lang/String;)V", "domresult_init_node_next_sysid")
	x("org/w3c/dom/Document", "getXmlEncoding", "()Ljava/lang/String;", "doc_getXmlEncoding")
	x("org/w3c/dom/Document", "getInputEncoding", "()Ljava/lang/String;", "doc_getInputEncoding")
	x("org/w3c/dom/Document", "getXmlVersion", "()Ljava/lang/String;", "doc_getXmlVersion")
	x("org/w3c/dom/Document", "getXmlStandalone", "()Z", "doc_getXmlStandalone")

	// Exception common constructors/getters.
	for _, owner := range []string{
		"javax/xml/parsers/ParserConfigurationException", "javax/xml/stream/XMLStreamException",
		"javax/xml/xpath/XPathExpressionException", "javax/xml/xpath/XPathFactoryConfigurationException",
		"javax/xml/transform/TransformerException", "javax/xml/transform/TransformerConfigurationException",
		"javax/xml/validation/ValidationException", "javax/xml/crypto/MarshalException",
		"javax/xml/crypto/dsig/XMLSignatureException",
	} {
		x(owner, "<init>", "()V", "exc_init_msg")
		x(owner, "<init>", "(Ljava/lang/String;)V", "exc_init_msg")
		x(owner, "getMessage", "()Ljava/lang/String;", "exc_getMessage2")
		x(owner, "getCause", "()Ljava/lang/Throwable;", "exc_getCause2")
	}
}
