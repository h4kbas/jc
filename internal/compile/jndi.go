package compile

import (
	"fmt"
	"strings"
)

// JNDI (javax.naming / javax.naming.directory / javax.naming.spi) runtime
// surface. Contexts, names, references, object factories and the DNS, LDAP
// and RMI providers are implemented in runtime/jc_naming.c and
// runtime/jc_rmi.c.

var jndiStrings = []string{
	"java.naming.factory.initial",
	"java.naming.factory.object",
	"java.naming.factory.state",
	"java.naming.factory.url.pkgs",
	"java.naming.factory.control",
	"java.naming.provider.url",
	"java.naming.dns.url",
	"java.naming.security.principal",
	"java.naming.security.credentials",
	"java.naming.security.authentication",
	"java.naming.security.protocol",
	"java.naming.language",
	"java.naming.applet",
	"java.naming.ldap.starttls",
	"java.naming.authoritative",
	"java.naming.batchsize",
	"java.naming.ldap.version",
	"java.naming.referral",
	"java.naming.ldap.criticality",
	"java.naming.ldap.attributes.binary",
	"java.naming.ldap.factory.socket",
	"java.naming.ldap.referrals",
	"java.naming.ldap.derefAliases",
	"java.naming.ldap.typesOnly",
	"java.naming.ldap.controls",
	"java.naming.ldap.sortkey",
	"java.naming.ldap.sortkeys",
	"java.naming.ldap.typesOnly",
	"java.naming.sasl",
	"java.naming.corba.orb",
	"java.naming.rmi.security.manager",
	"java.naming.version",
	"jndi.properties",
	"LinkAddress",
	"factory",
	"factory.location",
	"javaReferenceAddress",
	"javaClassName",
	"javaSerializedData",
	"javaFactory",
	"javaCodeBase",
	"javaNamingReference",
	"dns",
	"ldap",
	"rmi",
	"com.sun.jndi.dns.DnsContextFactory",
	"com.sun.jndi.ldap.LdapCtxFactory",
	"com.sun.jndi.rmi.registry.RegistryContextFactory",
	"com.sun.jndi.url.dns.dnsURLContextFactory",
	"com.sun.jndi.url.ldap.ldapURLContextFactory",
	"com.sun.jndi.url.rmi.rmiURLContextFactory",
	"com.sun.jndi.rmi.registry.RegistryContext",
	"com.sun.jndi.ldap.LdapCtx",
	"com.sun.jndi.dns.DnsContext",
	"java:comp/env",
}

var jndiReq = []string{
	"javax/naming/Context", "javax/naming/InitialContext",
	"javax/naming/Name", "javax/naming/CompositeName", "javax/naming/CompoundName",
	"javax/naming/NameParser", "javax/naming/NamingEnumeration",
	"javax/naming/Binding", "javax/naming/NameClassPair", "javax/naming/Reference",
	"javax/naming/RefAddr", "javax/naming/StringRefAddr", "javax/naming/BinaryRefAddr",
	"javax/naming/LinkRef", "javax/naming/directory/DirContext",
	"javax/naming/directory/InitialDirContext", "javax/naming/directory/Attributes",
	"javax/naming/directory/BasicAttributes", "javax/naming/directory/Attribute",
	"javax/naming/directory/BasicAttribute", "javax/naming/directory/SearchControls",
	"javax/naming/directory/SearchResult", "javax/naming/directory/ModificationItem",
	"javax/naming/spi/NamingManager", "javax/naming/spi/DirectoryManager",
	"javax/naming/spi/ObjectFactory", "javax/naming/spi/DirObjectFactory",
	"javax/naming/spi/StateFactory", "javax/naming/spi/DirStateFactory",
	"javax/naming/spi/InitialContextFactory", "javax/naming/spi/InitialContextFactoryBuilder",
	"javax/naming/spi/ObjectFactoryBuilder", "javax/naming/spi/Resolver",
	"javax/naming/spi/ResolveResult", "javax/naming/ldap/LdapContext",
	"javax/naming/ldap/InitialLdapContext", "javax/naming/ldap/LdapName",
	"javax/naming/NamingException", "javax/naming/NameNotFoundException",
	"javax/naming/NameAlreadyBoundException", "javax/naming/NotContextException",
	"javax/naming/ContextNotEmptyException", "javax/naming/OperationNotSupportedException",
	"javax/naming/ConfigurationException", "javax/naming/NoInitialContextException",
	"javax/naming/CommunicationException", "javax/naming/AuthenticationException",
	"javax/naming/PartialResultException", "javax/naming/InvalidNameException",
	"javax/naming/LinkException", "javax/naming/CannotProceedException",
	"javax/naming/ReferralException", "javax/naming/ldap/LdapReferralException",
	"jc/JndiContext", "jc/JndiEnum", "jc/JndiNameParser",
	"java/lang/Object", "java/lang/String", "java/lang/Throwable", "java/lang/Exception",
	"java/lang/RuntimeException", "java/lang/IllegalArgumentException",
	"java/lang/IllegalStateException", "java/lang/NullPointerException",
	"java/lang/UnsupportedOperationException", "java/lang/Class",
	"java/io/Serializable", "java/io/IOException",
	"java/util/Hashtable", "java/util/Properties", "java/util/Enumeration",
	"java/util/Iterator", "java/util/ArrayList", "java/util/List", "java/util/Map",
	"java/util/HashMap", "java/util/LinkedHashMap", "java/util/Vector", "java/util/Set",
	"java/util/HashSet", "javax/naming/directory/ModificationItem",
	"[Ljava/lang/String;", "[Ljava/lang/Object;", "[B", "[C", "[I",
	"java/net/URL", "java/net/URLClassLoader", "java/net/URI",
	"java/io/ByteArrayInputStream", "java/io/ByteArrayOutputStream",
	"java/io/ObjectInputStream", "java/io/ObjectOutputStream",
	"java/util/ServiceLoader",
}

func jndiStr(owner, field, val string) {
	idx := -1
	for i, s := range jndiStrings {
		if s == val {
			idx = i
			break
		}
	}
	if idx < 0 {
		idx = len(jndiStrings)
		jndiStrings = append(jndiStrings, val)
	}
	staticKinds[owner+"."+field] = fmt.Sprintf("naming_str_%d", idx)
}

func init() {
	// Interfaces with complete method tables so custom providers and
	// contexts can implement them and runtime dispatch can use itables.
	contextMethods := [][2]string{
		{"lookup", "(Ljava/lang/String;)Ljava/lang/Object;"},
		{"lookup", "(Ljavax/naming/Name;)Ljava/lang/Object;"},
		{"bind", "(Ljava/lang/String;Ljava/lang/Object;)V"},
		{"bind", "(Ljavax/naming/Name;Ljava/lang/Object;)V"},
		{"rebind", "(Ljava/lang/String;Ljava/lang/Object;)V"},
		{"rebind", "(Ljavax/naming/Name;Ljava/lang/Object;)V"},
		{"unbind", "(Ljava/lang/String;)V"},
		{"unbind", "(Ljavax/naming/Name;)V"},
		{"rename", "(Ljava/lang/String;Ljava/lang/String;)V"},
		{"rename", "(Ljavax/naming/Name;Ljavax/naming/Name;)V"},
		{"list", "(Ljava/lang/String;)Ljavax/naming/NamingEnumeration;"},
		{"list", "(Ljavax/naming/Name;)Ljavax/naming/NamingEnumeration;"},
		{"listBindings", "(Ljava/lang/String;)Ljavax/naming/NamingEnumeration;"},
		{"listBindings", "(Ljavax/naming/Name;)Ljavax/naming/NamingEnumeration;"},
		{"destroySubcontext", "(Ljava/lang/String;)V"},
		{"destroySubcontext", "(Ljavax/naming/Name;)V"},
		{"createSubcontext", "(Ljava/lang/String;)Ljavax/naming/Context;"},
		{"createSubcontext", "(Ljavax/naming/Name;)Ljavax/naming/Context;"},
		{"lookupLink", "(Ljava/lang/String;)Ljava/lang/Object;"},
		{"lookupLink", "(Ljavax/naming/Name;)Ljava/lang/Object;"},
		{"getNameParser", "(Ljava/lang/String;)Ljavax/naming/NameParser;"},
		{"getNameParser", "(Ljavax/naming/Name;)Ljavax/naming/NameParser;"},
		{"composeName", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;"},
		{"composeName", "(Ljavax/naming/Name;Ljavax/naming/Name;)Ljavax/naming/Name;"},
		{"addToEnvironment", "(Ljava/lang/String;Ljava/lang/Object;)Ljava/lang/Object;"},
		{"removeFromEnvironment", "(Ljava/lang/String;)Ljava/lang/Object;"},
		{"getEnvironment", "()Ljava/util/Hashtable;"},
		{"close", "()V"},
		{"getNameInNamespace", "()Ljava/lang/String;"},
	}
	nameMethods := [][2]string{
		{"toString", "()Ljava/lang/String;"}, {"equals", "(Ljava/lang/Object;)Z"},
		{"hashCode", "()I"}, {"compareTo", "(Ljava/lang/Object;)I"},
		{"size", "()I"}, {"isEmpty", "()Z"}, {"getAll", "()Ljava/util/Enumeration;"},
		{"get", "(I)Ljava/lang/String;"}, {"getPrefix", "(I)Ljavax/naming/Name;"},
		{"getSuffix", "(I)Ljavax/naming/Name;"}, {"clone", "()Ljava/lang/Object;"},
		{"startsWith", "(Ljavax/naming/Name;)Z"}, {"endsWith", "(Ljavax/naming/Name;)Z"},
		{"add", "(Ljava/lang/String;)Ljavax/naming/Name;"},
		{"add", "(ILjava/lang/String;)Ljavax/naming/Name;"},
		{"addAll", "(Ljavax/naming/Name;)Ljavax/naming/Name;"},
		{"addAll", "(ILjavax/naming/Name;)Ljavax/naming/Name;"},
		{"remove", "(I)Ljava/lang/Object;"}, {"getAll", "()Ljava/util/Enumeration;"},
	}
	dirMethods := append([][2]string{
		{"getAttributes", "(Ljava/lang/String;)Ljavax/naming/directory/Attributes;"},
		{"getAttributes", "(Ljava/lang/String;[Ljava/lang/String;)Ljavax/naming/directory/Attributes;"},
		{"getAttributes", "(Ljavax/naming/Name;)Ljavax/naming/directory/Attributes;"},
		{"getAttributes", "(Ljavax/naming/Name;[Ljava/lang/String;)Ljavax/naming/directory/Attributes;"},
		{"search", "(Ljava/lang/String;Ljavax/naming/directory/Attributes;)Ljavax/naming/NamingEnumeration;"},
		{"search", "(Ljava/lang/String;Ljavax/naming/directory/Attributes;[Ljava/lang/String;)Ljavax/naming/NamingEnumeration;"},
		{"search", "(Ljava/lang/String;Ljavax/naming/directory/Attributes;[Ljava/lang/String;Ljavax/naming/directory/SearchControls;)Ljavax/naming/NamingEnumeration;"},
		{"search", "(Ljavax/naming/Name;Ljavax/naming/directory/Attributes;)Ljavax/naming/NamingEnumeration;"},
		{"search", "(Ljavax/naming/Name;Ljavax/naming/directory/Attributes;[Ljava/lang/String;)Ljavax/naming/NamingEnumeration;"},
		{"search", "(Ljavax/naming/Name;Ljavax/naming/directory/Attributes;[Ljava/lang/String;Ljavax/naming/directory/SearchControls;)Ljavax/naming/NamingEnumeration;"},
		{"bind", "(Ljava/lang/String;Ljava/lang/Object;Ljavax/naming/directory/Attributes;)V"},
		{"bind", "(Ljavax/naming/Name;Ljava/lang/Object;Ljavax/naming/directory/Attributes;)V"},
		{"rebind", "(Ljava/lang/String;Ljava/lang/Object;Ljavax/naming/directory/Attributes;)V"},
		{"rebind", "(Ljavax/naming/Name;Ljava/lang/Object;Ljavax/naming/directory/Attributes;)V"},
		{"createSubcontext", "(Ljava/lang/String;Ljavax/naming/directory/Attributes;)Ljavax/naming/directory/DirContext;"},
		{"createSubcontext", "(Ljavax/naming/Name;Ljavax/naming/directory/Attributes;)Ljavax/naming/directory/DirContext;"},
		{"modifyAttributes", "(Ljava/lang/String;[Ljavax/naming/directory/ModificationItem;)V"},
		{"modifyAttributes", "(Ljavax/naming/Name;[Ljavax/naming/directory/ModificationItem;)V"},
		{"modifyAttributes", "(Ljava/lang/String;I[Ljavax/naming/directory/Attributes;)V"},
		{"modifyAttributes", "(Ljavax/naming/Name;I[Ljavax/naming/directory/Attributes;)V"},
		{"getSchema", "(Ljava/lang/String;)Ljavax/naming/directory/DirContext;"},
		{"getSchema", "(Ljavax/naming/Name;)Ljavax/naming/directory/DirContext;"},
		{"getSchemaClassDefinition", "(Ljava/lang/String;)Ljavax/naming/directory/DirContext;"},
		{"getSchemaClassDefinition", "(Ljavax/naming/Name;)Ljavax/naming/directory/DirContext;"},
	}, contextMethods...)

	classes := map[string]builtinDef{
		"javax/naming/Context": {Name: "javax/naming/Context", Super: "java/lang/Object", IsIface: true, Size: 8, Methods: contextMethods},
		"javax/naming/Name":    {Name: "javax/naming/Name", Super: "java/lang/Object", IsIface: true, Size: 8, Methods: nameMethods},
		"javax/naming/NameParser": {Name: "javax/naming/NameParser", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"parse", "(Ljava/lang/String;)Ljavax/naming/Name;"}}},
		"javax/naming/NamingEnumeration": {Name: "javax/naming/NamingEnumeration", Super: "java/util/Enumeration", IsIface: true, Size: 8,
			Methods: [][2]string{{"next", "()Ljava/lang/Object;"}, {"hasMore", "()Z"}, {"close", "()V"}}},
		"javax/naming/directory/DirContext": {Name: "javax/naming/directory/DirContext", Super: "javax/naming/Context", IsIface: true, Size: 8, Methods: dirMethods},
		"javax/naming/directory/Attributes": {Name: "javax/naming/directory/Attributes", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"isCaseIgnored", "()Z"}, {"size", "()I"},
				{"get", "(Ljava/lang/String;)Ljavax/naming/directory/Attribute;"},
				{"getAll", "()Ljavax/naming/NamingEnumeration;"},
				{"getIDs", "()Ljavax/naming/NamingEnumeration;"},
				{"put", "(Ljava/lang/String;Ljava/lang/Object;)Ljavax/naming/directory/Attribute;"},
				{"put", "(Ljavax/naming/directory/Attribute;)Ljavax/naming/directory/Attribute;"},
				{"remove", "(Ljava/lang/String;)Ljavax/naming/directory/Attribute;"},
				{"clear", "()V"}, {"clone", "()Ljava/lang/Object;"},
				{"toString", "()Ljava/lang/String;"},
			}},
		"javax/naming/directory/Attribute": {Name: "javax/naming/directory/Attribute", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getID", "()Ljava/lang/String;"}, {"contains", "(Ljava/lang/Object;)Z"},
				{"add", "(Ljava/lang/Object;)Z"}, {"add", "(ILjava/lang/Object;)V"},
				{"remove", "(Ljava/lang/Object;)Z"}, {"remove", "(I)Ljava/lang/Object;"},
				{"clear", "()V"}, {"get", "()Ljava/lang/Object;"},
				{"get", "(I)Ljava/lang/Object;"}, {"size", "()I"},
				{"getID", "()Ljava/lang/String;"}, {"getAll", "()Ljavax/naming/NamingEnumeration;"},
				{"isOrdered", "()Z"}, {"equals", "(Ljava/lang/Object;)Z"},
				{"hashCode", "()I"}, {"toString", "()Ljava/lang/String;"},
				{"getAttributeDefinition", "()Ljavax/naming/directory/DirContext;"},
				{"getAttributeSyntaxDefinition", "()Ljavax/naming/directory/DirContext;"},
			}},
		"javax/naming/spi/ObjectFactory": {Name: "javax/naming/spi/ObjectFactory", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getObjectInstance", "(Ljava/lang/Object;Ljavax/naming/Name;Ljavax/naming/Context;Ljava/util/Hashtable;)Ljava/lang/Object;"}}},
		"javax/naming/spi/DirObjectFactory": {Name: "javax/naming/spi/DirObjectFactory", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getObjectInstance", "(Ljava/lang/Object;Ljavax/naming/Name;Ljavax/naming/Context;Ljava/util/Hashtable;)Ljava/lang/Object;"},
				{"getObjectInstance", "(Ljava/lang/Object;Ljavax/naming/Name;Ljavax/naming/Context;Ljava/util/Hashtable;Ljavax/naming/directory/Attributes;)Ljava/lang/Object;"},
			}},
		"javax/naming/spi/StateFactory": {Name: "javax/naming/spi/StateFactory", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getStateToBind", "(Ljava/lang/Object;Ljavax/naming/Name;Ljavax/naming/Context;Ljava/util/Hashtable;)Ljavax/naming/spi/State;"}}},
		"javax/naming/spi/DirStateFactory": {Name: "javax/naming/spi/DirStateFactory", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getStateToBind", "(Ljava/lang/Object;Ljavax/naming/Name;Ljavax/naming/Context;Ljava/util/Hashtable;)Ljavax/naming/spi/State;"},
				{"getStateToBind", "(Ljava/lang/Object;Ljavax/naming/Name;Ljavax/naming/Context;Ljava/util/Hashtable;Ljavax/naming/directory/Attributes;)Ljavax/naming/spi/DirStateFactory$Result;"},
			}},
		"javax/naming/spi/InitialContextFactory": {Name: "javax/naming/spi/InitialContextFactory", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getInitialContext", "(Ljava/util/Hashtable;)Ljavax/naming/Context;"}}},
		"javax/naming/spi/InitialContextFactoryBuilder": {Name: "javax/naming/spi/InitialContextFactoryBuilder", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"createInitialContextFactory", "(Ljava/util/Hashtable;)Ljavax/naming/spi/InitialContextFactory;"}}},
		"javax/naming/spi/ObjectFactoryBuilder": {Name: "javax/naming/spi/ObjectFactoryBuilder", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"createObjectFactory", "(Ljava/lang/Object;Ljava/util/Hashtable;)Ljavax/naming/spi/ObjectFactory;"}}},
		"javax/naming/spi/Resolver": {Name: "javax/naming/spi/Resolver", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"resolve", "(Ljavax/naming/Name;)Ljavax/naming/spi/ResolveResult;"}, {"resolve", "(Ljava/lang/String;)Ljavax/naming/spi/ResolveResult;"}}},
		"javax/naming/Referenceable": {Name: "javax/naming/Referenceable", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getReference", "()Ljavax/naming/Reference;"}}},
		"javax/naming/spi/State": {Name: "javax/naming/spi/State", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getObject", "()Ljava/lang/Object;"}}},
		"javax/naming/spi/DirStateFactory$Result": {Name: "javax/naming/spi/DirStateFactory$Result", Super: "java/lang/Object", Size: 24},
		"javax/naming/spi/ResolveResult":          {Name: "javax/naming/spi/ResolveResult", Super: "java/lang/Object", Size: 24},
		"javax/naming/ldap/LdapContext":           {Name: "javax/naming/ldap/LdapContext", Super: "javax/naming/directory/DirContext", IsIface: true, Size: 8},
		"javax/naming/ldap/Control":               {Name: "javax/naming/ldap/Control", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/naming/ldap/ExtendedRequest":       {Name: "javax/naming/ldap/ExtendedRequest", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/naming/ldap/ExtendedResponse":      {Name: "javax/naming/ldap/ExtendedResponse", Super: "java/lang/Object", IsIface: true, Size: 8},

		// Concrete core classes.
		"javax/naming/InitialContext":              {Name: "javax/naming/InitialContext", Super: "java/lang/Object", Size: 24},
		"javax/naming/directory/InitialDirContext": {Name: "javax/naming/directory/InitialDirContext", Super: "javax/naming/InitialContext", Size: 24},
		"javax/naming/ldap/InitialLdapContext":     {Name: "javax/naming/ldap/InitialLdapContext", Super: "javax/naming/directory/InitialDirContext", Size: 24},
		"javax/naming/NameClassPair":               {Name: "javax/naming/NameClassPair", Super: "java/lang/Object", Size: 16},
		"javax/naming/Binding":                     {Name: "javax/naming/Binding", Super: "javax/naming/NameClassPair", Size: 16},
		"javax/naming/directory/SearchResult":      {Name: "javax/naming/directory/SearchResult", Super: "javax/naming/Binding", Size: 16},
		"javax/naming/Reference":                   {Name: "javax/naming/Reference", Super: "java/lang/Object", Size: 16},
		"javax/naming/RefAddr":                     {Name: "javax/naming/RefAddr", Super: "java/lang/Object", Size: 16},
		"javax/naming/StringRefAddr":               {Name: "javax/naming/StringRefAddr", Super: "javax/naming/RefAddr", Size: 16},
		"javax/naming/BinaryRefAddr":               {Name: "javax/naming/BinaryRefAddr", Super: "javax/naming/RefAddr", Size: 16},
		"javax/naming/LinkRef":                     {Name: "javax/naming/LinkRef", Super: "javax/naming/Reference", Size: 16},
		"javax/naming/CompositeName":               {Name: "javax/naming/CompositeName", Super: "java/lang/Object", Size: 16},
		"javax/naming/CompoundName":                {Name: "javax/naming/CompoundName", Super: "java/lang/Object", Size: 16},
		"javax/naming/directory/BasicAttributes":   {Name: "javax/naming/directory/BasicAttributes", Super: "java/lang/Object", Size: 16},
		"javax/naming/directory/BasicAttribute":    {Name: "javax/naming/directory/BasicAttribute", Super: "java/lang/Object", Size: 16},
		"javax/naming/directory/SearchControls":    {Name: "javax/naming/directory/SearchControls", Super: "java/lang/Object", Size: 32},
		"javax/naming/directory/ModificationItem":  {Name: "javax/naming/directory/ModificationItem", Super: "java/lang/Object", Size: 16},
		"javax/naming/spi/NamingManager":           {Name: "javax/naming/spi/NamingManager", Super: "java/lang/Object", Size: 8},
		"javax/naming/spi/DirectoryManager":        {Name: "javax/naming/spi/DirectoryManager", Super: "java/lang/Object", Size: 8},
		"jc/JndiContext":                           {Name: "jc/JndiContext", Super: "java/lang/Object", Size: 16},
		"jc/JndiEnum":                              {Name: "jc/JndiEnum", Super: "java/lang/Object", Size: 16},
		"jc/JndiNameParser":                        {Name: "jc/JndiNameParser", Super: "java/lang/Object", Size: 16},
		"jc/JndiRefAddr":                           {Name: "jc/JndiRefAddr", Super: "javax/naming/RefAddr", Size: 16},

		// Exceptions.
		"javax/naming/NamingException":                {Name: "javax/naming/NamingException", Super: "java/lang/Exception", Size: 96},
		"javax/naming/NameNotFoundException":          {Name: "javax/naming/NameNotFoundException", Super: "javax/naming/NamingException", Size: 96},
		"javax/naming/NameAlreadyBoundException":      {Name: "javax/naming/NameAlreadyBoundException", Super: "javax/naming/NamingException", Size: 96},
		"javax/naming/NotContextException":            {Name: "javax/naming/NotContextException", Super: "javax/naming/NamingException", Size: 96},
		"javax/naming/ContextNotEmptyException":       {Name: "javax/naming/ContextNotEmptyException", Super: "javax/naming/NamingException", Size: 96},
		"javax/naming/OperationNotSupportedException": {Name: "javax/naming/OperationNotSupportedException", Super: "javax/naming/NamingException", Size: 96},
		"javax/naming/ConfigurationException":         {Name: "javax/naming/ConfigurationException", Super: "javax/naming/NamingException", Size: 96},
		"javax/naming/NoInitialContextException":      {Name: "javax/naming/NoInitialContextException", Super: "javax/naming/NamingException", Size: 96},
		"javax/naming/CommunicationException":         {Name: "javax/naming/CommunicationException", Super: "javax/naming/NamingException", Size: 96},
		"javax/naming/AuthenticationException":        {Name: "javax/naming/AuthenticationException", Super: "javax/naming/NamingException", Size: 96},
		"javax/naming/PartialResultException":         {Name: "javax/naming/PartialResultException", Super: "javax/naming/NamingException", Size: 96},
		"javax/naming/InvalidNameException":           {Name: "javax/naming/InvalidNameException", Super: "javax/naming/NamingException", Size: 96},
		"javax/naming/LinkException":                  {Name: "javax/naming/LinkException", Super: "javax/naming/NamingException", Size: 120},
		"javax/naming/CannotProceedException":         {Name: "javax/naming/CannotProceedException", Super: "javax/naming/NamingException", Size: 120},
		"javax/naming/ReferralException":              {Name: "javax/naming/ReferralException", Super: "java/lang/Exception", Size: 96},
		"javax/naming/ldap/LdapReferralException":     {Name: "javax/naming/ldap/LdapReferralException", Super: "javax/naming/ReferralException", Size: 96},
	}
	for name, def := range classes {
		builtinDefs[name] = def
	}

	ifaces := map[string][]string{
		"javax/naming/InitialContext":              {"javax/naming/Context"},
		"javax/naming/directory/InitialDirContext": {"javax/naming/directory/DirContext", "javax/naming/Context"},
		"javax/naming/ldap/InitialLdapContext":     {"javax/naming/ldap/LdapContext", "javax/naming/directory/DirContext", "javax/naming/Context"},
		"javax/naming/NamingEnumeration":           {"java/util/Enumeration"},
		"javax/naming/directory/DirContext":        {"javax/naming/Context"},
		"javax/naming/ldap/LdapContext":            {"javax/naming/directory/DirContext", "javax/naming/Context"},
		"javax/naming/CompositeName":               {"javax/naming/Name", "java/lang/Cloneable", "java/io/Serializable", "java/lang/Comparable"},
		"javax/naming/CompoundName":                {"javax/naming/Name", "java/lang/Cloneable", "java/io/Serializable", "java/lang/Comparable"},
		"javax/naming/ldap/LdapName":               {"javax/naming/Name", "java/lang/Cloneable", "java/io/Serializable", "java/lang/Comparable"},
		"javax/naming/ldap/Rdn":                    {"java/io/Serializable", "java/lang/Comparable"},
		"jc/JndiNameParser":                        {"javax/naming/NameParser"},
		"jc/JndiContext":                           {"javax/naming/directory/DirContext", "javax/naming/ldap/LdapContext", "javax/naming/Context"},
		"jc/JndiEnum":                              {"javax/naming/NamingEnumeration", "java/util/Enumeration"},
		"javax/naming/StringRefAddr":               {"java/io/Serializable"},
		"javax/naming/BinaryRefAddr":               {"java/io/Serializable"},
		"javax/naming/RefAddr":                     {"java/io/Serializable"},
		"javax/naming/Reference":                   {"java/lang/Cloneable", "java/io/Serializable"},
		"javax/naming/NameClassPair":               {"java/io/Serializable"},
		"javax/naming/directory/BasicAttributes":   {"javax/naming/directory/Attributes", "java/lang/Cloneable", "java/io/Serializable"},
		"javax/naming/directory/BasicAttribute":    {"javax/naming/directory/Attribute", "java/lang/Cloneable", "java/io/Serializable"},
		"javax/naming/directory/SearchControls":    {"java/io/Serializable"},
		"javax/naming/directory/ModificationItem":  {"java/io/Serializable"},
		"javax/naming/NamingException":             {"java/io/Serializable"},
		"javax/naming/LinkException":               nil,
		"javax/naming/CannotProceedException":      nil,
		"javax/naming/ReferralException":           {"java/io/Serializable"},
		"javax/naming/ldap/LdapReferralException":  nil,
		"javax/naming/spi/DirStateFactory":         {"javax/naming/spi/StateFactory"},
		"javax/naming/spi/DirObjectFactory":        {"javax/naming/spi/ObjectFactory"},
		"jc/JndiRefAddr":                           nil,
	}
	for cls, list := range ifaces {
		existing := builtinIfaces[cls]
		seen := map[string]bool{}
		for _, in := range existing {
			seen[in] = true
		}
		for _, in := range list {
			if in != "" && !seen[in] {
				existing = append(existing, in)
				seen[in] = true
			}
		}
		builtinIfaces[cls] = existing
	}

	// Context environment property names and search control constants.
	ctxConsts := map[string]string{
		"INITIAL_CONTEXT_FACTORY": "java.naming.factory.initial",
		"OBJECT_FACTORIES":        "java.naming.factory.object",
		"STATE_FACTORIES":         "java.naming.factory.state",
		"URL_PKG_PREFIXES":        "java.naming.factory.url.pkgs",
		"PROVIDER_URL":            "java.naming.provider.url",
		"DNS_URL":                 "java.naming.dns.url",
		"SECURITY_PRINCIPAL":      "java.naming.security.principal",
		"SECURITY_CREDENTIALS":    "java.naming.security.credentials",
		"SECURITY_AUTHENTICATION": "java.naming.security.authentication",
		"SECURITY_PROTOCOL":       "java.naming.security.protocol",
		"AUTHORITATIVE":           "java.naming.authoritative",
		"BATCHSIZE":               "java.naming.batchsize",
		"REFERRAL":                "java.naming.referral",
		"LANGUAGE":                "java.naming.language",
		"APPLET":                  "java.naming.applet",
		"LDAP_VERSION":            "java.naming.ldap.version",
	}
	for f, v := range ctxConsts {
		if strings.HasPrefix(v, "java.naming.") {
			jndiStr("javax/naming/Context", f, v)
			jndiStr("javax/naming/directory/DirContext", f, v)
		}
	}
	// Correct the LDAP version constant placed above.
	jndiStr("javax/naming/ldap/LdapContext", "CONTROL_FACTORIES", "java.naming.factory.control")
	jndiStr("javax/naming/ldap/LdapContext", "CRITICALITY", "java.naming.ldap.criticality")
	jndiStr("javax/naming/ldap/LdapContext", "STARTTLS_REQOPTS", "java.naming.ldap.starttls")
	for k, v := range map[string]string{
		"javax/naming/directory/SearchControls.OBJECT_SCOPE":     "lit_0",
		"javax/naming/directory/SearchControls.ONELEVEL_SCOPE":   "lit_1",
		"javax/naming/directory/SearchControls.SUBTREE_SCOPE":    "lit_2",
		"javax/naming/directory/SearchControls.TERMINATE":        "lit_1",
		"javax/naming/directory/SearchControls.IGNORE":           "lit_0",
		"javax/naming/directory/SearchControls.RETURN_OBJ":       "lit_2",
		"javax/naming/directory/SearchControls.RETURN_OBJ_ERROR": "lit_3",
		"javax/naming/directory/DirContext.ADD_ATTRIBUTE":        "lit_1",
		"javax/naming/directory/DirContext.REPLACE_ATTRIBUTE":    "lit_2",
		"javax/naming/directory/DirContext.REMOVE_ATTRIBUTE":     "lit_3",
	} {
		staticKinds[k] = v
	}
	jndiStr("javax/naming/LinkRef", "LINK_ADDRESS", "LinkAddress")
	staticKinds["javax/naming/Context.INITIAL_CONTEXT_FACTORY"] = fmt.Sprintf("naming_str_%d", jndiIndex("java.naming.factory.initial"))

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if in.Requires == nil {
			in.Requires = jndiReq
		}
		registerRuntimeDecl(in)
		intrinsics[intKey(owner, name, desc)] = in
	}
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: append([]string{"i64"}, params...), Instance: true})
	}
	stat := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params})
	}

	// InitialContext / InitialDirContext / InitialLdapContext constructors.
	for _, owner := range []string{"javax/naming/InitialContext", "javax/naming/directory/InitialDirContext", "javax/naming/ldap/InitialLdapContext"} {
		inst(owner, "<init>", "()V", "jc_jndi_init", "void")
		inst(owner, "<init>", "(Z)V", "jc_jndi_init_lazy", "void", "i32")
		inst(owner, "<init>", "(Ljava/util/Hashtable;)V", "jc_jndi_init_env", "void", "i64")
		inst(owner, "<init>", "(Ljava/util/Hashtable;Z)V", "jc_jndi_init_env_lazy", "void", "i64", "i32")
	}
	add("javax/naming/ldap/InitialLdapContext", "<init>", "(Ljava/util/Hashtable;[Ljavax/naming/ldap/Control;)V",
		&Intrinsic{Sym: "jc_jndi_init_env_ctrls", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})

	// Context methods on both the interface and all context classes.
	for _, owner := range []string{
		"javax/naming/Context", "javax/naming/InitialContext",
		"javax/naming/directory/DirContext", "javax/naming/directory/InitialDirContext",
		"javax/naming/ldap/LdapContext", "javax/naming/ldap/InitialLdapContext",
		"jc/JndiContext",
	} {
		inst(owner, "lookup", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_jndi_ctx_lookup_str", "i64", "i64")
		inst(owner, "lookup", "(Ljavax/naming/Name;)Ljava/lang/Object;", "jc_jndi_ctx_lookup_name", "i64", "i64")
		inst(owner, "bind", "(Ljava/lang/String;Ljava/lang/Object;)V", "jc_jndi_ctx_bind_str", "void", "i64", "i64")
		inst(owner, "bind", "(Ljavax/naming/Name;Ljava/lang/Object;)V", "jc_jndi_ctx_bind_name", "void", "i64", "i64")
		inst(owner, "rebind", "(Ljava/lang/String;Ljava/lang/Object;)V", "jc_jndi_ctx_rebind_str", "void", "i64", "i64")
		inst(owner, "rebind", "(Ljavax/naming/Name;Ljava/lang/Object;)V", "jc_jndi_ctx_rebind_name", "void", "i64", "i64")
		inst(owner, "unbind", "(Ljava/lang/String;)V", "jc_jndi_ctx_unbind_str", "void", "i64")
		inst(owner, "unbind", "(Ljavax/naming/Name;)V", "jc_jndi_ctx_unbind_name", "void", "i64")
		inst(owner, "rename", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_jndi_ctx_rename_str", "void", "i64", "i64")
		inst(owner, "rename", "(Ljavax/naming/Name;Ljavax/naming/Name;)V", "jc_jndi_ctx_rename_name", "void", "i64", "i64")
		inst(owner, "list", "(Ljava/lang/String;)Ljavax/naming/NamingEnumeration;", "jc_jndi_ctx_list_str", "i64", "i64")
		inst(owner, "list", "(Ljavax/naming/Name;)Ljavax/naming/NamingEnumeration;", "jc_jndi_ctx_list_name", "i64", "i64")
		inst(owner, "listBindings", "(Ljava/lang/String;)Ljavax/naming/NamingEnumeration;", "jc_jndi_ctx_listBindings_str", "i64", "i64")
		inst(owner, "listBindings", "(Ljavax/naming/Name;)Ljavax/naming/NamingEnumeration;", "jc_jndi_ctx_listBindings_name", "i64", "i64")
		inst(owner, "destroySubcontext", "(Ljava/lang/String;)V", "jc_jndi_ctx_destroySub_str", "void", "i64")
		inst(owner, "destroySubcontext", "(Ljavax/naming/Name;)V", "jc_jndi_ctx_destroySub_name", "void", "i64")
		inst(owner, "createSubcontext", "(Ljava/lang/String;)Ljavax/naming/Context;", "jc_jndi_ctx_createSub_str", "i64", "i64")
		inst(owner, "createSubcontext", "(Ljavax/naming/Name;)Ljavax/naming/Context;", "jc_jndi_ctx_createSub_name", "i64", "i64")
		inst(owner, "lookupLink", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_jndi_ctx_lookupLink_str", "i64", "i64")
		inst(owner, "lookupLink", "(Ljavax/naming/Name;)Ljava/lang/Object;", "jc_jndi_ctx_lookupLink_name", "i64", "i64")
		inst(owner, "getNameParser", "(Ljava/lang/String;)Ljavax/naming/NameParser;", "jc_jndi_ctx_getNameParser_str", "i64", "i64")
		inst(owner, "getNameParser", "(Ljavax/naming/Name;)Ljavax/naming/NameParser;", "jc_jndi_ctx_getNameParser_name", "i64", "i64")
		inst(owner, "composeName", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", "jc_jndi_ctx_composeName_str", "i64", "i64", "i64")
		inst(owner, "composeName", "(Ljavax/naming/Name;Ljavax/naming/Name;)Ljavax/naming/Name;", "jc_jndi_ctx_composeName_name", "i64", "i64", "i64")
		inst(owner, "addToEnvironment", "(Ljava/lang/String;Ljava/lang/Object;)Ljava/lang/Object;", "jc_jndi_ctx_addEnv", "i64", "i64", "i64")
		inst(owner, "removeFromEnvironment", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_jndi_ctx_removeEnv", "i64", "i64")
		inst(owner, "getEnvironment", "()Ljava/util/Hashtable;", "jc_jndi_ctx_getEnv", "i64")
		inst(owner, "close", "()V", "jc_jndi_ctx_close", "void")
		inst(owner, "getNameInNamespace", "()Ljava/lang/String;", "jc_jndi_ctx_getNameInNamespace", "i64")
	}
	// DirContext-only methods.
	for _, owner := range []string{"javax/naming/directory/DirContext", "javax/naming/directory/InitialDirContext", "javax/naming/ldap/LdapContext", "javax/naming/ldap/InitialLdapContext", "jc/JndiContext"} {
		for _, sig := range [][2]string{
			{"getAttributes", "(Ljava/lang/String;)Ljavax/naming/directory/Attributes;"},
			{"getAttributes", "(Ljava/lang/String;[Ljava/lang/String;)Ljavax/naming/directory/Attributes;"},
			{"getAttributes", "(Ljavax/naming/Name;)Ljavax/naming/directory/Attributes;"},
			{"getAttributes", "(Ljavax/naming/Name;[Ljava/lang/String;)Ljavax/naming/directory/Attributes;"},
		} {
			if strings.Contains(sig[1], "[Ljava/lang/String;") {
				inst(owner, sig[0], sig[1], "jc_jndi_dir_getAttributes_attrs", "i64", "i64", "i64")
			} else if strings.HasPrefix(sig[1], "(Ljavax/naming/Name;") {
				inst(owner, sig[0], sig[1], "jc_jndi_dir_getAttributes_name", "i64", "i64")
			} else {
				inst(owner, sig[0], sig[1], "jc_jndi_dir_getAttributes_str", "i64", "i64")
			}
		}
		for _, sig := range [][2]string{
			{"search", "(Ljava/lang/String;Ljavax/naming/directory/Attributes;)Ljavax/naming/NamingEnumeration;"},
			{"search", "(Ljava/lang/String;Ljavax/naming/directory/Attributes;[Ljava/lang/String;)Ljavax/naming/NamingEnumeration;"},
			{"search", "(Ljava/lang/String;Ljavax/naming/directory/Attributes;[Ljava/lang/String;Ljavax/naming/directory/SearchControls;)Ljavax/naming/NamingEnumeration;"},
			{"search", "(Ljavax/naming/Name;Ljavax/naming/directory/Attributes;)Ljavax/naming/NamingEnumeration;"},
			{"search", "(Ljavax/naming/Name;Ljavax/naming/directory/Attributes;[Ljava/lang/String;)Ljavax/naming/NamingEnumeration;"},
			{"search", "(Ljavax/naming/Name;Ljavax/naming/directory/Attributes;[Ljava/lang/String;Ljavax/naming/directory/SearchControls;)Ljavax/naming/NamingEnumeration;"},
		} {
			n := 2
			if strings.Contains(sig[1], "[Ljava/lang/String;") {
				n = 3
			}
			if strings.Contains(sig[1], "SearchControls") {
				n = 4
			}
			params := make([]string, n)
			for i := range params {
				params[i] = "i64"
			}
			inst(owner, sig[0], sig[1], "jc_jndi_dir_search_"+fmt.Sprint(n), "i64", params...)
		}
		inst(owner, "bind", "(Ljava/lang/String;Ljava/lang/Object;Ljavax/naming/directory/Attributes;)V", "jc_jndi_dir_bind_str", "void", "i64", "i64", "i64")
		inst(owner, "bind", "(Ljavax/naming/Name;Ljava/lang/Object;Ljavax/naming/directory/Attributes;)V", "jc_jndi_dir_bind_name", "void", "i64", "i64", "i64")
		inst(owner, "rebind", "(Ljava/lang/String;Ljava/lang/Object;Ljavax/naming/directory/Attributes;)V", "jc_jndi_dir_rebind_str", "void", "i64", "i64", "i64")
		inst(owner, "rebind", "(Ljavax/naming/Name;Ljava/lang/Object;Ljavax/naming/directory/Attributes;)V", "jc_jndi_dir_rebind_name", "void", "i64", "i64", "i64")
		inst(owner, "createSubcontext", "(Ljava/lang/String;Ljavax/naming/directory/Attributes;)Ljavax/naming/directory/DirContext;", "jc_jndi_dir_createSub_str", "i64", "i64", "i64")
		inst(owner, "createSubcontext", "(Ljavax/naming/Name;Ljavax/naming/directory/Attributes;)Ljavax/naming/directory/DirContext;", "jc_jndi_dir_createSub_name", "i64", "i64", "i64")
		inst(owner, "modifyAttributes", "(Ljava/lang/String;[Ljavax/naming/directory/ModificationItem;)V", "jc_jndi_dir_modify_str", "void", "i64", "i64")
		inst(owner, "modifyAttributes", "(Ljavax/naming/Name;[Ljavax/naming/directory/ModificationItem;)V", "jc_jndi_dir_modify_name", "void", "i64", "i64")
		inst(owner, "modifyAttributes", "(Ljava/lang/String;I[Ljavax/naming/directory/Attributes;)V", "jc_jndi_dir_modify_op_str", "void", "i64", "i32", "i64")
		inst(owner, "modifyAttributes", "(Ljavax/naming/Name;I[Ljavax/naming/directory/Attributes;)V", "jc_jndi_dir_modify_op_name", "void", "i64", "i32", "i64")
		inst(owner, "getSchema", "(Ljava/lang/String;)Ljavax/naming/directory/DirContext;", "jc_jndi_dir_getSchema_str", "i64", "i64")
		inst(owner, "getSchema", "(Ljavax/naming/Name;)Ljavax/naming/directory/DirContext;", "jc_jndi_dir_getSchema_name", "i64", "i64")
		inst(owner, "getSchemaClassDefinition", "(Ljava/lang/String;)Ljavax/naming/directory/DirContext;", "jc_jndi_dir_getSchema_str", "i64", "i64")
		inst(owner, "getSchemaClassDefinition", "(Ljavax/naming/Name;)Ljavax/naming/directory/DirContext;", "jc_jndi_dir_getSchema_name", "i64", "i64")
	}

	// Names.
	for _, owner := range []string{"javax/naming/CompositeName", "javax/naming/CompoundName"} {
		inst(owner, "<init>", "()V", "jc_jndi_name_init", "void")
		inst(owner, "<init>", "(Ljava/lang/String;)V", "jc_jndi_name_init_str", "void", "i64")
		inst(owner, "<init>", "(Ljava/util/Enumeration;)V", "jc_jndi_name_init_enum", "void", "i64")
	}
	inst("javax/naming/CompoundName", "<init>", "(Ljava/lang/String;Ljava/util/Properties;)V", "jc_jndi_name_init_syntax", "void", "i64", "i64")
	for _, owner := range []string{"javax/naming/Name", "javax/naming/CompositeName", "javax/naming/CompoundName"} {
		inst(owner, "toString", "()Ljava/lang/String;", "jc_jndi_name_toString", "i64")
		inst(owner, "equals", "(Ljava/lang/Object;)Z", "jc_jndi_name_equals", "i32", "i64")
		inst(owner, "hashCode", "()I", "jc_jndi_name_hashCode", "i32")
		inst(owner, "compareTo", "(Ljava/lang/Object;)I", "jc_jndi_name_compareTo", "i32", "i64")
		inst(owner, "size", "()I", "jc_jndi_name_size", "i32")
		inst(owner, "isEmpty", "()Z", "jc_jndi_name_isEmpty", "i32")
		inst(owner, "getAll", "()Ljava/util/Enumeration;", "jc_jndi_name_getAll", "i64")
		inst(owner, "get", "(I)Ljava/lang/String;", "jc_jndi_name_get", "i64", "i32")
		inst(owner, "getPrefix", "(I)Ljavax/naming/Name;", "jc_jndi_name_getPrefix", "i64", "i32")
		inst(owner, "getSuffix", "(I)Ljavax/naming/Name;", "jc_jndi_name_getSuffix", "i64", "i32")
		inst(owner, "clone", "()Ljava/lang/Object;", "jc_jndi_name_clone", "i64")
		inst(owner, "startsWith", "(Ljavax/naming/Name;)Z", "jc_jndi_name_startsWith", "i32", "i64")
		inst(owner, "endsWith", "(Ljavax/naming/Name;)Z", "jc_jndi_name_endsWith", "i32", "i64")
		inst(owner, "add", "(Ljava/lang/String;)Ljavax/naming/Name;", "jc_jndi_name_add", "i64", "i64")
		inst(owner, "add", "(ILjava/lang/String;)Ljavax/naming/Name;", "jc_jndi_name_add_at", "i64", "i32", "i64")
		inst(owner, "addAll", "(Ljavax/naming/Name;)Ljavax/naming/Name;", "jc_jndi_name_addAll", "i64", "i64")
		inst(owner, "addAll", "(ILjavax/naming/Name;)Ljavax/naming/Name;", "jc_jndi_name_addAll_at", "i64", "i32", "i64")
		inst(owner, "remove", "(I)Ljava/lang/Object;", "jc_jndi_name_remove", "i64", "i32")
	}
	inst("javax/naming/ldap/LdapName", "<init>", "()V", "jc_jndi_ldapname_init", "void")
	inst("javax/naming/ldap/LdapName", "<init>", "(Ljava/lang/String;)V", "jc_jndi_ldapname_init_str", "void", "i64")
	inst("javax/naming/ldap/LdapName", "<init>", "(Ljava/util/List;)V", "jc_jndi_ldapname_init_list", "void", "i64")
	inst("javax/naming/ldap/LdapName", "getRdns", "()Ljava/util/List;", "jc_jndi_ldapname_getRdns", "i64")
	inst("javax/naming/ldap/LdapName", "getRdn", "(I)Ljavax/naming/ldap/Rdn;", "jc_jndi_ldapname_getRdn", "i64", "i32")
	for _, sig := range [][2]string{
		{"toString", "()Ljava/lang/String;"}, {"equals", "(Ljava/lang/Object;)Z"},
		{"hashCode", "()I"}, {"compareTo", "(Ljava/lang/Object;)I"}, {"size", "()I"},
		{"isEmpty", "()Z"}, {"getAll", "()Ljava/util/Enumeration;"}, {"get", "(I)Ljava/lang/String;"},
		{"getPrefix", "(I)Ljavax/naming/Name;"}, {"getSuffix", "(I)Ljavax/naming/Name;"},
		{"clone", "()Ljava/lang/Object;"}, {"startsWith", "(Ljavax/naming/Name;)Z"},
		{"endsWith", "(Ljavax/naming/Name;)Z"}, {"add", "(Ljava/lang/String;)Ljavax/naming/Name;"},
		{"add", "(ILjava/lang/String;)Ljavax/naming/Name;"}, {"addAll", "(Ljavax/naming/Name;)Ljavax/naming/Name;"},
		{"addAll", "(ILjavax/naming/Name;)Ljavax/naming/Name;"}, {"remove", "(I)Ljava/lang/Object;"},
	} {
		sym := map[string]string{
			"toString": "jc_jndi_name_toString", "equals": "jc_jndi_name_equals", "hashCode": "jc_jndi_name_hashCode",
			"compareTo": "jc_jndi_name_compareTo", "size": "jc_jndi_name_size", "isEmpty": "jc_jndi_name_isEmpty",
			"getAll": "jc_jndi_name_getAll", "get": "jc_jndi_name_get", "getPrefix": "jc_jndi_name_getPrefix",
			"getSuffix": "jc_jndi_name_getSuffix", "clone": "jc_jndi_name_clone", "startsWith": "jc_jndi_name_startsWith",
			"endsWith": "jc_jndi_name_endsWith", "add": "jc_jndi_name_add", "addAll": "jc_jndi_name_addAll",
			"remove": "jc_jndi_name_remove",
		}[sig[0]]
		if sig[0] == "add" && strings.Contains(sig[1], "(I") {
			sym = "jc_jndi_name_add_at"
		}
		if sig[0] == "addAll" && strings.Contains(sig[1], "(I") {
			sym = "jc_jndi_name_addAll_at"
		}
		ret := "i64"
		params := []string{"i64"}
		if sig[0] == "equals" || sig[0] == "startsWith" || sig[0] == "endsWith" {
			ret = "i32"
			params = append(params, "i64")
		}
		if sig[0] == "hashCode" || sig[0] == "compareTo" || sig[0] == "size" || sig[0] == "isEmpty" {
			ret = "i32"
			if sig[0] == "compareTo" {
				params = append(params, "i64")
			}
		}
		if sig[0] == "getPrefix" || sig[0] == "getSuffix" || sig[0] == "get" || sig[0] == "remove" {
			params = append(params, "i32")
		}
		if sig[0] == "add" || sig[0] == "addAll" {
			if strings.Contains(sig[1], "(I") {
				params = []string{"i64", "i32", "i64"}
			} else {
				params = []string{"i64", "i64"}
			}
		}
		inst("javax/naming/ldap/LdapName", sig[0], sig[1], sym, ret, params[1:]...)
	}
	inst("javax/naming/ldap/Rdn", "<init>", "(Ljava/lang/String;)V", "jc_jndi_rdn_init_str", "void", "i64")
	inst("javax/naming/ldap/Rdn", "<init>", "(Ljava/lang/String;Ljava/lang/Object;)V", "jc_jndi_rdn_init", "void", "i64", "i64")
	inst("javax/naming/ldap/Rdn", "getType", "()Ljava/lang/String;", "jc_jndi_rdn_getType", "i64")
	inst("javax/naming/ldap/Rdn", "getValue", "()Ljava/lang/Object;", "jc_jndi_rdn_getValue", "i64")
	inst("javax/naming/ldap/Rdn", "size", "()I", "jc_jndi_rdn_size", "i32")
	inst("javax/naming/ldap/Rdn", "toString", "()Ljava/lang/String;", "jc_jndi_rdn_toString", "i64")
	inst("javax/naming/ldap/Rdn", "equals", "(Ljava/lang/Object;)Z", "jc_jndi_rdn_equals", "i32", "i64")
	inst("javax/naming/ldap/Rdn", "hashCode", "()I", "jc_jndi_rdn_hashCode", "i32")
	inst("javax/naming/ldap/Rdn", "compareTo", "(Ljava/lang/Object;)I", "jc_jndi_rdn_compareTo", "i32", "i64")

	inst("jc/JndiNameParser", "<init>", "()V", "jc_jndi_nameparser_init", "void")
	inst("javax/naming/NameParser", "parse", "(Ljava/lang/String;)Ljavax/naming/Name;", "jc_jndi_parse_name", "i64", "i64")
	inst("jc/JndiNameParser", "parse", "(Ljava/lang/String;)Ljavax/naming/Name;", "jc_jndi_parse_name", "i64", "i64")

	// NamingEnumeration implementation.
	for _, owner := range []string{"javax/naming/NamingEnumeration", "jc/JndiEnum"} {
		inst(owner, "next", "()Ljava/lang/Object;", "jc_jndi_enum_next", "i64")
		inst(owner, "hasMore", "()Z", "jc_jndi_enum_hasMore", "i32")
		inst(owner, "close", "()V", "jc_jndi_enum_close", "void")
		inst(owner, "nextElement", "()Ljava/lang/Object;", "jc_jndi_enum_next", "i64")
		inst(owner, "hasMoreElements", "()Z", "jc_jndi_enum_hasMore", "i32")
	}

	// NameClassPair / Binding / SearchResult.
	inst("javax/naming/NameClassPair", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_jndi_ncp_init", "void", "i64", "i64")
	inst("javax/naming/NameClassPair", "<init>", "(Ljava/lang/String;Ljava/lang/String;Z)V", "jc_jndi_ncp_init_rel", "void", "i64", "i64", "i32")
	inst("javax/naming/NameClassPair", "getName", "()Ljava/lang/String;", "jc_jndi_ncp_getName", "i64")
	inst("javax/naming/NameClassPair", "getClassName", "()Ljava/lang/String;", "jc_jndi_ncp_getClassName", "i64")
	inst("javax/naming/NameClassPair", "isRelative", "()Z", "jc_jndi_ncp_isRelative", "i32")
	inst("javax/naming/NameClassPair", "setName", "(Ljava/lang/String;)V", "jc_jndi_ncp_setName", "void", "i64")
	inst("javax/naming/NameClassPair", "setClassName", "(Ljava/lang/String;)V", "jc_jndi_ncp_setClassName", "void", "i64")
	inst("javax/naming/NameClassPair", "setRelative", "(Z)V", "jc_jndi_ncp_setRelative", "void", "i32")
	inst("javax/naming/NameClassPair", "toString", "()Ljava/lang/String;", "jc_jndi_ncp_toString", "i64")
	inst("javax/naming/Binding", "<init>", "(Ljava/lang/String;Ljava/lang/Object;)V", "jc_jndi_binding_init", "void", "i64", "i64")
	inst("javax/naming/Binding", "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/Object;)V", "jc_jndi_binding_init_cls", "void", "i64", "i64", "i64")
	inst("javax/naming/Binding", "<init>", "(Ljava/lang/String;Ljava/lang/Object;Z)V", "jc_jndi_binding_init_rel", "void", "i64", "i64", "i32")
	inst("javax/naming/Binding", "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/Object;Z)V", "jc_jndi_binding_init_cls_rel", "void", "i64", "i64", "i64", "i32")
	inst("javax/naming/Binding", "getObject", "()Ljava/lang/Object;", "jc_jndi_binding_getObject", "i64")
	inst("javax/naming/Binding", "setObject", "(Ljava/lang/Object;)V", "jc_jndi_binding_setObject", "void", "i64")
	inst("javax/naming/Binding", "getClassName", "()Ljava/lang/String;", "jc_jndi_binding_getClassName", "i64")
	inst("javax/naming/Binding", "toString", "()Ljava/lang/String;", "jc_jndi_binding_toString", "i64")
	inst("javax/naming/directory/SearchResult", "<init>", "(Ljava/lang/String;Ljava/lang/Object;Ljavax/naming/directory/Attributes;)V", "jc_jndi_sr_init", "void", "i64", "i64", "i64")
	inst("javax/naming/directory/SearchResult", "<init>", "(Ljava/lang/String;Ljava/lang/Object;Ljavax/naming/directory/Attributes;Z)V", "jc_jndi_sr_init_rel", "void", "i64", "i64", "i64", "i32")
	inst("javax/naming/directory/SearchResult", "getAttributes", "()Ljavax/naming/directory/Attributes;", "jc_jndi_sr_getAttributes", "i64")
	inst("javax/naming/directory/SearchResult", "setAttributes", "(Ljavax/naming/directory/Attributes;)V", "jc_jndi_sr_setAttributes", "void", "i64")
	inst("javax/naming/directory/SearchResult", "toString", "()Ljava/lang/String;", "jc_jndi_sr_toString", "i64")

	// Reference / RefAddr / LinkRef.
	inst("javax/naming/RefAddr", "<init>", "(Ljava/lang/String;)V", "jc_jndi_refaddr_init", "void", "i64")
	for _, owner := range []string{"javax/naming/RefAddr", "javax/naming/StringRefAddr", "javax/naming/BinaryRefAddr"} {
		inst(owner, "getType", "()Ljava/lang/String;", "jc_jndi_refaddr_getType", "i64")
		inst(owner, "getContent", "()Ljava/lang/Object;", "jc_jndi_refaddr_getContent", "i64")
		inst(owner, "equals", "(Ljava/lang/Object;)Z", "jc_jndi_refaddr_equals", "i32", "i64")
		inst(owner, "hashCode", "()I", "jc_jndi_refaddr_hashCode", "i32")
		inst(owner, "toString", "()Ljava/lang/String;", "jc_jndi_refaddr_toString", "i64")
	}
	inst("javax/naming/StringRefAddr", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_jndi_sref_init", "void", "i64", "i64")
	inst("javax/naming/BinaryRefAddr", "<init>", "(Ljava/lang/String;[B)V", "jc_jndi_bref_init", "void", "i64", "i64")
	inst("javax/naming/BinaryRefAddr", "<init>", "(Ljava/lang/String;[BII)V", "jc_jndi_bref_init_range", "void", "i64", "i64", "i32", "i32")
	inst("javax/naming/Reference", "<init>", "(Ljava/lang/String;)V", "jc_jndi_reference_init", "void", "i64")
	inst("javax/naming/Reference", "<init>", "(Ljava/lang/String;Ljavax/naming/RefAddr;)V", "jc_jndi_reference_init_addr", "void", "i64", "i64")
	inst("javax/naming/Reference", "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", "jc_jndi_reference_init_fac", "void", "i64", "i64", "i64")
	inst("javax/naming/Reference", "<init>", "(Ljava/lang/String;Ljavax/naming/RefAddr;Ljava/lang/String;Ljava/lang/String;)V", "jc_jndi_reference_init_full", "void", "i64", "i64", "i64", "i64")
	inst("javax/naming/Reference", "getClassName", "()Ljava/lang/String;", "jc_jndi_reference_getClassName", "i64")
	inst("javax/naming/Reference", "getFactoryClassName", "()Ljava/lang/String;", "jc_jndi_reference_getFactoryClassName", "i64")
	inst("javax/naming/Reference", "getFactoryClassLocation", "()Ljava/lang/String;", "jc_jndi_reference_getFactoryClassLocation", "i64")
	inst("javax/naming/Reference", "size", "()I", "jc_jndi_reference_size", "i32")
	inst("javax/naming/Reference", "get", "(I)Ljavax/naming/RefAddr;", "jc_jndi_reference_get_i", "i64", "i32")
	inst("javax/naming/Reference", "get", "(Ljava/lang/String;)Ljavax/naming/RefAddr;", "jc_jndi_reference_get_s", "i64", "i64")
	inst("javax/naming/Reference", "getAll", "()Ljava/util/Enumeration;", "jc_jndi_reference_getAll", "i64")
	inst("javax/naming/Reference", "add", "(Ljavax/naming/RefAddr;)V", "jc_jndi_reference_add", "void", "i64")
	inst("javax/naming/Reference", "add", "(ILjavax/naming/RefAddr;)V", "jc_jndi_reference_add_at", "void", "i32", "i64")
	inst("javax/naming/Reference", "remove", "(I)Ljavax/naming/RefAddr;", "jc_jndi_reference_remove", "i64", "i32")
	inst("javax/naming/Reference", "clear", "()V", "jc_jndi_reference_clear", "void")
	inst("javax/naming/Reference", "clone", "()Ljava/lang/Object;", "jc_jndi_reference_clone", "i64")
	inst("javax/naming/Reference", "hashCode", "()I", "jc_jndi_reference_hashCode", "i32")
	inst("javax/naming/Reference", "equals", "(Ljava/lang/Object;)Z", "jc_jndi_reference_equals", "i32", "i64")
	inst("javax/naming/Reference", "toString", "()Ljava/lang/String;", "jc_jndi_reference_toString", "i64")
	inst("javax/naming/LinkRef", "<init>", "(Ljava/lang/String;)V", "jc_jndi_linkref_init", "void", "i64")
	inst("javax/naming/LinkRef", "getLinkName", "()Ljava/lang/String;", "jc_jndi_linkref_getLinkName", "i64")
	inst("javax/naming/LinkRef", "getLinkName", "()Ljava/lang/String;", "jc_jndi_linkref_getLinkName", "i64")

	// Attributes / Attribute.
	for _, owner := range []string{"javax/naming/directory/Attributes", "javax/naming/directory/BasicAttributes"} {
		inst(owner, "isCaseIgnored", "()Z", "jc_jndi_attrs_isCaseIgnored", "i32")
		inst(owner, "size", "()I", "jc_jndi_attrs_size", "i32")
		inst(owner, "get", "(Ljava/lang/String;)Ljavax/naming/directory/Attribute;", "jc_jndi_attrs_get", "i64", "i64")
		inst(owner, "getAll", "()Ljavax/naming/NamingEnumeration;", "jc_jndi_attrs_getAll", "i64")
		inst(owner, "getIDs", "()Ljavax/naming/NamingEnumeration;", "jc_jndi_attrs_getIDs", "i64")
		inst(owner, "put", "(Ljava/lang/String;Ljava/lang/Object;)Ljavax/naming/directory/Attribute;", "jc_jndi_attrs_put_sv", "i64", "i64", "i64")
		inst(owner, "put", "(Ljavax/naming/directory/Attribute;)Ljavax/naming/directory/Attribute;", "jc_jndi_attrs_put_attr", "i64", "i64")
		inst(owner, "remove", "(Ljava/lang/String;)Ljavax/naming/directory/Attribute;", "jc_jndi_attrs_remove", "i64", "i64")
		inst(owner, "clear", "()V", "jc_jndi_attrs_clear", "void")
		inst(owner, "clone", "()Ljava/lang/Object;", "jc_jndi_attrs_clone", "i64")
		inst(owner, "toString", "()Ljava/lang/String;", "jc_jndi_attrs_toString", "i64")
	}
	for _, owner := range []string{"javax/naming/directory/Attribute", "javax/naming/directory/BasicAttribute"} {
		inst(owner, "getID", "()Ljava/lang/String;", "jc_jndi_attr_getID", "i64")
		inst(owner, "contains", "(Ljava/lang/Object;)Z", "jc_jndi_attr_contains", "i32", "i64")
		inst(owner, "add", "(Ljava/lang/Object;)Z", "jc_jndi_attr_add", "i32", "i64")
		inst(owner, "add", "(ILjava/lang/Object;)V", "jc_jndi_attr_add_at", "void", "i32", "i64")
		inst(owner, "remove", "(Ljava/lang/Object;)Z", "jc_jndi_attr_remove_obj", "i32", "i64")
		inst(owner, "remove", "(I)Ljava/lang/Object;", "jc_jndi_attr_remove_at", "i64", "i32")
		inst(owner, "clear", "()V", "jc_jndi_attr_clear", "void")
		inst(owner, "get", "()Ljava/lang/Object;", "jc_jndi_attr_get0", "i64")
		inst(owner, "get", "(I)Ljava/lang/Object;", "jc_jndi_attr_get", "i64", "i32")
		inst(owner, "size", "()I", "jc_jndi_attr_size", "i32")
		inst(owner, "getAll", "()Ljavax/naming/NamingEnumeration;", "jc_jndi_attr_getAll", "i64")
		inst(owner, "isOrdered", "()Z", "jc_jndi_attr_isOrdered", "i32")
		inst(owner, "equals", "(Ljava/lang/Object;)Z", "jc_jndi_attr_equals", "i32", "i64")
		inst(owner, "hashCode", "()I", "jc_jndi_attr_hashCode", "i32")
		inst(owner, "toString", "()Ljava/lang/String;", "jc_jndi_attr_toString", "i64")
		inst(owner, "getAttributeDefinition", "()Ljavax/naming/directory/DirContext;", "jc_jndi_dir_unsupported", "i64")
		inst(owner, "getAttributeSyntaxDefinition", "()Ljavax/naming/directory/DirContext;", "jc_jndi_dir_unsupported", "i64")
	}
	inst("javax/naming/directory/BasicAttributes", "<init>", "()V", "jc_jndi_battrs_init", "void")
	inst("javax/naming/directory/BasicAttributes", "<init>", "(Z)V", "jc_jndi_battrs_init_ci", "void", "i32")
	inst("javax/naming/directory/BasicAttributes", "<init>", "(ZLjava/lang/String;Ljava/lang/Object;)V", "jc_jndi_battrs_init_ci_sv", "void", "i32", "i64", "i64")
	inst("javax/naming/directory/BasicAttribute", "<init>", "(Ljava/lang/String;)V", "jc_jndi_battr_init", "void", "i64")
	inst("javax/naming/directory/BasicAttribute", "<init>", "(Ljava/lang/String;Ljava/lang/Object;)V", "jc_jndi_battr_init_v", "void", "i64", "i64")
	inst("javax/naming/directory/BasicAttribute", "<init>", "(Ljava/lang/String;Z)V", "jc_jndi_battr_init_ord", "void", "i64", "i32")
	inst("javax/naming/directory/BasicAttribute", "<init>", "(Ljava/lang/String;Ljava/lang/Object;Z)V", "jc_jndi_battr_init_v_ord", "void", "i64", "i64", "i32")

	// SearchControls & ModificationItem.
	inst("javax/naming/directory/SearchControls", "<init>", "()V", "jc_jndi_sc_init", "void")
	inst("javax/naming/directory/SearchControls", "getSearchScope", "()I", "jc_jndi_sc_getScope", "i32")
	inst("javax/naming/directory/SearchControls", "setSearchScope", "(I)V", "jc_jndi_sc_setScope", "void", "i32")
	inst("javax/naming/directory/SearchControls", "getReturningAttributes", "()[Ljava/lang/String;", "jc_jndi_sc_getAttrs", "i64")
	inst("javax/naming/directory/SearchControls", "setReturningAttributes", "([Ljava/lang/String;)V", "jc_jndi_sc_setAttrs", "void", "i64")
	inst("javax/naming/directory/SearchControls", "getReturningObjFlag", "()Z", "jc_jndi_sc_getRetObj", "i32")
	inst("javax/naming/directory/SearchControls", "setReturningObjFlag", "(Z)V", "jc_jndi_sc_setRetObj", "void", "i32")
	inst("javax/naming/directory/SearchControls", "getCountLimit", "()J", "jc_jndi_sc_getCountLimit", "i64")
	inst("javax/naming/directory/SearchControls", "setCountLimit", "(J)V", "jc_jndi_sc_setCountLimit", "void", "i64")
	inst("javax/naming/directory/SearchControls", "getTimeLimit", "()I", "jc_jndi_sc_getTimeLimit", "i32")
	inst("javax/naming/directory/SearchControls", "setTimeLimit", "(I)V", "jc_jndi_sc_setTimeLimit", "void", "i32")
	inst("javax/naming/directory/SearchControls", "getDerefLinkFlag", "()Z", "jc_jndi_sc_getDeref", "i32")
	inst("javax/naming/directory/SearchControls", "setDerefLinkFlag", "(Z)V", "jc_jndi_sc_setDeref", "void", "i32")
	inst("javax/naming/directory/ModificationItem", "<init>", "(ILjavax/naming/directory/Attribute;)V", "jc_jndi_moditem_init", "void", "i32", "i64")
	inst("javax/naming/directory/ModificationItem", "getModificationOp", "()I", "jc_jndi_moditem_getOp", "i32")
	inst("javax/naming/directory/ModificationItem", "getAttribute", "()Ljavax/naming/directory/Attribute;", "jc_jndi_moditem_getAttr", "i64")

	// NamingManager / DirectoryManager.
	for _, owner := range []string{"javax/naming/spi/NamingManager", "javax/naming/spi/DirectoryManager"} {
		stat(owner, "getInitialContext", "(Ljava/util/Hashtable;)Ljavax/naming/Context;", "jc_jndi_getInitialContext", "i64", "i64")
		stat(owner, "getURLContext", "(Ljava/lang/String;Ljava/util/Hashtable;)Ljavax/naming/Context;", "jc_jndi_getURLContext", "i64", "i64", "i64")
		stat(owner, "getObjectInstance", "(Ljava/lang/Object;Ljavax/naming/Name;Ljavax/naming/Context;Ljava/util/Hashtable;)Ljava/lang/Object;", "jc_jndi_getObjectInstance", "i64", "i64", "i64", "i64", "i64")
		stat(owner, "getStateToBind", "(Ljava/lang/Object;Ljavax/naming/Name;Ljavax/naming/Context;Ljava/util/Hashtable;)Ljavax/naming/spi/State;", "jc_jndi_getStateToBind", "i64", "i64", "i64", "i64", "i64")
		stat(owner, "setInitialContextFactoryBuilder", "(Ljavax/naming/spi/InitialContextFactoryBuilder;)V", "jc_jndi_setICFBuilder", "void", "i64")
		stat(owner, "getInitialContextFactoryBuilder", "()Ljavax/naming/spi/InitialContextFactoryBuilder;", "jc_jndi_getICFBuilder", "i64")
		stat(owner, "setObjectFactoryBuilder", "(Ljavax/naming/spi/ObjectFactoryBuilder;)V", "jc_jndi_setOFBuilder", "void", "i64")
		stat(owner, "getObjectFactoryBuilder", "()Ljavax/naming/spi/ObjectFactoryBuilder;", "jc_jndi_getOFBuilder", "i64")
	}
	inst("javax/naming/spi/DirectoryManager", "getObjectInstance", "(Ljava/lang/Object;Ljavax/naming/Name;Ljavax/naming/Context;Ljava/util/Hashtable;Ljavax/naming/directory/Attributes;)Ljava/lang/Object;",
		"jc_jndi_dir_getObjectInstance", "i64", "i64", "i64", "i64", "i64", "i64")
	inst("javax/naming/spi/DirectoryManager", "getStateToBind", "(Ljava/lang/Object;Ljavax/naming/Name;Ljavax/naming/Context;Ljava/util/Hashtable;Ljavax/naming/directory/Attributes;)Ljavax/naming/spi/DirStateFactory$Result;",
		"jc_jndi_dir_getStateToBind", "i64", "i64", "i64", "i64", "i64", "i64")

	// ResolveResult / DirState Result.
	inst("javax/naming/spi/ResolveResult", "<init>", "(Ljava/lang/Object;Ljavax/naming/Name;)V", "jc_jndi_rr_init", "void", "i64", "i64")
	inst("javax/naming/spi/ResolveResult", "<init>", "(Ljava/lang/Object;Ljavax/naming/Name;Ljava/lang/Object;Ljavax/naming/Name;)V", "jc_jndi_rr_init_full", "void", "i64", "i64", "i64", "i64")
	inst("javax/naming/spi/ResolveResult", "getResolvedObj", "()Ljava/lang/Object;", "jc_jndi_rr_getResolvedObj", "i64")
	inst("javax/naming/spi/ResolveResult", "getRemainingName", "()Ljavax/naming/Name;", "jc_jndi_rr_getRemainingName", "i64")
	inst("javax/naming/spi/ResolveResult", "getResolvedName", "()Ljavax/naming/Name;", "jc_jndi_rr_getResolvedName", "i64")
	inst("javax/naming/spi/DirStateFactory$Result", "<init>", "(Ljavax/naming/spi/State;Ljavax/naming/directory/Attributes;)V", "jc_jndi_dsfres_init", "void", "i64", "i64")

	// NamingException hierarchy constructors and fields.
	for _, exc := range []string{
		"javax/naming/NamingException", "javax/naming/NameNotFoundException",
		"javax/naming/NameAlreadyBoundException", "javax/naming/NotContextException",
		"javax/naming/ContextNotEmptyException", "javax/naming/OperationNotSupportedException",
		"javax/naming/ConfigurationException", "javax/naming/NoInitialContextException",
		"javax/naming/CommunicationException", "javax/naming/AuthenticationException",
		"javax/naming/PartialResultException", "javax/naming/InvalidNameException",
		"javax/naming/LinkException", "javax/naming/CannotProceedException",
		"javax/naming/ReferralException", "javax/naming/ldap/LdapReferralException",
	} {
		inst(exc, "<init>", "()V", "jc_jndi_exc_init0", "void")
		inst(exc, "<init>", "(Ljava/lang/String;)V", "jc_jndi_exc_init_msg", "void", "i64")
		inst(exc, "<init>", "(Ljava/lang/Throwable;)V", "jc_jndi_exc_init_cause", "void", "i64")
		inst(exc, "<init>", "(Ljava/lang/String;Ljava/lang/Throwable;)V", "jc_jndi_exc_init_msg_cause", "void", "i64", "i64")
		inst(exc, "getExplanation", "()Ljava/lang/String;", "jc_jndi_namingexc_getExplanation", "i64")
		inst(exc, "getResolvedName", "()Ljavax/naming/Name;", "jc_jndi_namingexc_getResolvedName", "i64")
		inst(exc, "getRemainingName", "()Ljavax/naming/Name;", "jc_jndi_namingexc_getRemainingName", "i64")
		inst(exc, "getResolvedObj", "()Ljava/lang/Object;", "jc_jndi_namingexc_getResolvedObj", "i64")
		inst(exc, "setResolvedName", "(Ljavax/naming/Name;)V", "jc_jndi_namingexc_setResolvedName", "void", "i64")
		inst(exc, "setRemainingName", "(Ljavax/naming/Name;)V", "jc_jndi_namingexc_setRemainingName", "void", "i64")
		inst(exc, "setResolvedObj", "(Ljava/lang/Object;)V", "jc_jndi_namingexc_setResolvedObj", "void", "i64")
		inst(exc, "getRootCause", "()Ljava/lang/Throwable;", "jc_jndi_namingexc_getRootCause", "i64")
		inst(exc, "setRootCause", "(Ljava/lang/Throwable;)V", "jc_jndi_namingexc_setRootCause", "void", "i64")
		inst(exc, "appendRemainingName", "(Ljavax/naming/Name;)V", "jc_jndi_namingexc_appendRemainingName", "void", "i64")
		inst(exc, "appendRemainingComponent", "(Ljava/lang/String;)V", "jc_jndi_namingexc_appendRemainingComponent", "void", "i64")
		inst(exc, "setResolvedObj", "(Ljava/lang/Object;)V", "jc_jndi_namingexc_setResolvedObj", "void", "i64")
		inst(exc, "toString", "()Ljava/lang/String;", "jc_jndi_namingexc_toString", "i64")
	}
	for _, exc := range []string{"javax/naming/NamingException", "javax/naming/LinkException", "javax/naming/CannotProceedException"} {
		inst(exc, "<init>", "(Ljavax/naming/Name;)V", "jc_jndi_exc_init_name", "void", "i64")
		inst(exc, "<init>", "(Ljava/lang/String;Ljavax/naming/Name;)V", "jc_jndi_exc_init_msg_name", "void", "i64", "i64")
		inst(exc, "<init>", "(Ljava/lang/String;Ljava/lang/Object;)V", "jc_jndi_exc_init_msg_obj", "void", "i64", "i64")
		inst(exc, "<init>", "(Ljava/lang/String;Ljavax/naming/Name;Ljava/lang/Object;)V", "jc_jndi_exc_init_msg_name_obj", "void", "i64", "i64", "i64")
	}
	inst("javax/naming/LinkException", "getLinkName", "()Ljavax/naming/Name;", "jc_jndi_linkexc_getLinkName", "i64")
	inst("javax/naming/LinkException", "setLinkName", "(Ljavax/naming/Name;)V", "jc_jndi_linkexc_setLinkName", "void", "i64")
	inst("javax/naming/LinkException", "getLinkResolvedObj", "()Ljava/lang/Object;", "jc_jndi_linkexc_getResolvedObj", "i64")
	inst("javax/naming/CannotProceedException", "getAltName", "()Ljavax/naming/Name;", "jc_jndi_cpe_getAltName", "i64")
	inst("javax/naming/CannotProceedException", "setAltName", "(Ljavax/naming/Name;)V", "jc_jndi_cpe_setAltName", "void", "i64")
	inst("javax/naming/CannotProceedException", "getAltNameCtx", "()Ljavax/naming/Context;", "jc_jndi_cpe_getAltNameCtx", "i64")
	inst("javax/naming/CannotProceedException", "setAltNameCtx", "(Ljavax/naming/Context;)V", "jc_jndi_cpe_setAltNameCtx", "void", "i64")
	inst("javax/naming/CannotProceedException", "getEnvironment", "()Ljava/util/Hashtable;", "jc_jndi_cpe_getEnvironment", "i64")
	inst("javax/naming/CannotProceedException", "setEnvironment", "(Ljava/util/Hashtable;)V", "jc_jndi_cpe_setEnvironment", "void", "i64")
	inst("javax/naming/CannotProceedException", "getRemainingNewName", "()Ljavax/naming/Name;", "jc_jndi_cpe_getRemainingNewName", "i64")
	inst("javax/naming/CannotProceedException", "setRemainingNewName", "(Ljavax/naming/Name;)V", "jc_jndi_cpe_setRemainingNewName", "void", "i64")
	inst("javax/naming/ReferralException", "getReferralInfo", "()Ljava/lang/Object;", "jc_jndi_referral_getInfo", "i64")
	inst("javax/naming/ReferralException", "skipReferral", "()Z", "jc_jndi_referral_skip", "i32")
	inst("javax/naming/ReferralException", "retryReferral", "()V", "jc_jndi_referral_noop", "void")
	inst("javax/naming/ReferralException", "getReferralContext", "()Ljavax/naming/Context;", "jc_jndi_referral_getCtx", "i64")
}

func jndiIndex(s string) int {
	for i, v := range jndiStrings {
		if v == s {
			return i
		}
	}
	jndiStrings = append(jndiStrings, s)
	return len(jndiStrings) - 1
}
