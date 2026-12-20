package compile

import (
	"fmt"
	"sort"
	"strings"

	"github.com/h4kbas/jc/internal/llvm"
)

// Legacy JVM security (SecurityManager, AccessController, Policy, protection
// domains, signed JAR metadata), JAAS and SASL/Kerberos/GSS surface. The
// implementation lives in runtime/jc_security.c and runtime/jc_sasl.c.

var securityReq = []string{
	"java/lang/Object", "java/lang/String", "java/lang/Class", "java/lang/Throwable",
	"java/lang/Exception", "java/lang/RuntimeException", "java/lang/SecurityException",
	"java/lang/IllegalArgumentException", "java/lang/IllegalStateException",
	"java/lang/NullPointerException", "java/lang/UnsupportedOperationException",
	"java/io/Serializable", "java/io/IOException", "java/net/URL",
	"java/net/InetAddress", "java/util/ArrayList", "java/util/List", "java/util/Set",
	"java/util/HashSet", "java/util/Map", "java/util/HashMap", "java/util/Collection",
	"java/util/Enumeration", "java/util/Date", "java/security/cert/Certificate",
	"javax/security/auth/callback/Callback", "javax/security/auth/callback/CallbackHandler",
	"javax/security/auth/login/AppConfigurationEntry",
	"javax/security/auth/login/AppConfigurationEntry$LoginModuleControlFlag",
	"javax/security/auth/spi/LoginModule", "javax/security/auth/Subject",
	"javax/security/auth/login/Configuration", "javax/security/sasl/SaslClient",
	"javax/security/sasl/SaslServer", "javax/security/sasl/AuthorizeCallback",
	"java/security/ProtectionDomain", "java/security/CodeSource",
	"java/security/PermissionCollection", "java/security/Permissions",
	"java/security/Policy", "java/lang/SecurityManager",
	"java/security/AccessControlContext", "java/security/PrivilegedAction",
	"java/security/PrivilegedExceptionAction", "java/security/PrivilegedActionException",
	"java/security/AccessControlException", "java/util/function/Function", "jc/EntryEnum",
}

func init() {
	classes := map[string]builtinDef{
		"java/lang/SecurityManager":            {Name: "java/lang/SecurityManager", Super: "java/lang/Object", Size: 16},
		"java/security/Policy":                 {Name: "java/security/Policy", Super: "java/lang/Object", Size: 16},
		"java/security/Policy$Parameters":      {Name: "java/security/Policy$Parameters", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/security/AccessControlContext":   {Name: "java/security/AccessControlContext", Super: "java/lang/Object", Size: 16},
		"java/security/AccessControlException": {Name: "java/security/AccessControlException", Super: "java/lang/SecurityException", Size: 48},
		"java/security/ProtectionDomain":       {Name: "java/security/ProtectionDomain", Super: "java/lang/Object", Size: 24},
		"java/security/CodeSource":             {Name: "java/security/CodeSource", Super: "java/lang/Object", Size: 24},
		"java/security/CodeSigner":             {Name: "java/security/CodeSigner", Super: "java/lang/Object", Size: 16},
		"java/security/Permission":             {Name: "java/security/Permission", Super: "java/lang/Object", Size: 16},
		"java/security/BasicPermission":        {Name: "java/security/BasicPermission", Super: "java/security/Permission", Size: 16},
		"java/security/AllPermission":          {Name: "java/security/AllPermission", Super: "java/security/Permission", Size: 16},
		"java/security/PermissionCollection":   {Name: "java/security/PermissionCollection", Super: "java/lang/Object", Size: 16},
		"java/security/Permissions":            {Name: "java/security/Permissions", Super: "java/security/PermissionCollection", Size: 16},
		"java/security/DomainCombiner": {Name: "java/security/DomainCombiner", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"combine", "([Ljava/security/ProtectionDomain;[Ljava/security/ProtectionDomain;)[Ljava/security/ProtectionDomain;"}}},
		"java/lang/RuntimePermission":      {Name: "java/lang/RuntimePermission", Super: "java/security/BasicPermission", Size: 16},
		"java/security/SecurityPermission": {Name: "java/security/SecurityPermission", Super: "java/security/BasicPermission", Size: 16},
		"java/security/AuthPermission":     {Name: "java/security/AuthPermission", Super: "java/security/BasicPermission", Size: 16},
		"java/security/NetPermission":      {Name: "java/security/NetPermission", Super: "java/security/BasicPermission", Size: 16},
		"java/net/SocketPermission":        {Name: "java/net/SocketPermission", Super: "java/security/BasicPermission", Size: 16},
		"java/util/PropertyPermission":     {Name: "java/util/PropertyPermission", Super: "java/security/BasicPermission", Size: 16},
		"java/io/FilePermission":           {Name: "java/io/FilePermission", Super: "java/security/Permission", Size: 16},
		"java/security/ReflectPermission":  {Name: "java/security/ReflectPermission", Super: "java/security/BasicPermission", Size: 16},
		"java/io/SerializablePermission":   {Name: "java/io/SerializablePermission", Super: "java/security/BasicPermission", Size: 16},

		// JAAS
		"javax/security/auth/Subject": {Name: "javax/security/auth/Subject", Super: "java/lang/Object", Size: 16},
		"javax/security/auth/Destroyable": {Name: "javax/security/auth/Destroyable", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"destroy", "()V"}, {"isDestroyed", "()Z"}}},
		"javax/security/auth/Refreshable": {Name: "javax/security/auth/Refreshable", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"isCurrent", "()Z"}, {"refresh", "()V"}}},
		"javax/security/auth/AuthPermission":    {Name: "javax/security/auth/AuthPermission", Super: "java/security/BasicPermission", Size: 16},
		"javax/security/auth/callback/Callback": {Name: "javax/security/auth/callback/Callback", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/security/auth/callback/CallbackHandler": {Name: "javax/security/auth/callback/CallbackHandler", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"handle", "([Ljavax/security/auth/callback/Callback;)V"}}},
		"javax/security/auth/callback/NameCallback":                              {Name: "javax/security/auth/callback/NameCallback", Super: "java/lang/Object", Size: 32},
		"javax/security/auth/callback/PasswordCallback":                          {Name: "javax/security/auth/callback/PasswordCallback", Super: "java/lang/Object", Size: 24},
		"javax/security/auth/callback/TextInputCallback":                         {Name: "javax/security/auth/callback/TextInputCallback", Super: "java/lang/Object", Size: 32},
		"javax/security/auth/callback/TextOutputCallback":                        {Name: "javax/security/auth/callback/TextOutputCallback", Super: "java/lang/Object", Size: 24},
		"javax/security/auth/callback/ChoiceCallback":                            {Name: "javax/security/auth/callback/ChoiceCallback", Super: "java/lang/Object", Size: 32},
		"javax/security/auth/callback/ConfirmationCallback":                      {Name: "javax/security/auth/callback/ConfirmationCallback", Super: "java/lang/Object", Size: 48},
		"javax/security/auth/callback/LanguageCallback":                          {Name: "javax/security/auth/callback/LanguageCallback", Super: "java/lang/Object", Size: 16},
		"javax/security/auth/callback/LocaleCallback":                            {Name: "javax/security/auth/callback/LocaleCallback", Super: "java/lang/Object", Size: 16},
		"javax/security/auth/login/LoginException":                               {Name: "javax/security/auth/login/LoginException", Super: "java/security/GeneralSecurityException", Size: 40},
		"javax/security/auth/login/FailedLoginException":                         {Name: "javax/security/auth/login/FailedLoginException", Super: "javax/security/auth/login/LoginException", Size: 40},
		"javax/security/auth/login/AccountExpiredException":                      {Name: "javax/security/auth/login/AccountExpiredException", Super: "javax/security/auth/login/LoginException", Size: 40},
		"javax/security/auth/login/AccountLockedException":                       {Name: "javax/security/auth/login/AccountLockedException", Super: "javax/security/auth/login/LoginException", Size: 40},
		"javax/security/auth/login/CredentialExpiredException":                   {Name: "javax/security/auth/login/CredentialExpiredException", Super: "javax/security/auth/login/LoginException", Size: 40},
		"javax/security/auth/login/CredentialNotFoundException":                  {Name: "javax/security/auth/login/CredentialNotFoundException", Super: "javax/security/auth/login/LoginException", Size: 40},
		"javax/security/auth/login/AppConfigurationEntry":                        {Name: "javax/security/auth/login/AppConfigurationEntry", Super: "java/lang/Object", Size: 16},
		"javax/security/auth/login/AppConfigurationEntry$LoginModuleControlFlag": {Name: "javax/security/auth/login/AppConfigurationEntry$LoginModuleControlFlag", Super: "java/lang/Enum", Size: 24},
		"javax/security/auth/login/Configuration":                                {Name: "javax/security/auth/login/Configuration", Super: "java/lang/Object", Size: 16},
		"javax/security/auth/login/Configuration$Parameters":                     {Name: "javax/security/auth/login/Configuration$Parameters", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/security/auth/login/LoginContext":                                 {Name: "javax/security/auth/login/LoginContext", Super: "java/lang/Object", Size: 16},
		"javax/security/auth/spi/LoginModule": {Name: "javax/security/auth/spi/LoginModule", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"initialize", "(Ljavax/security/auth/Subject;Ljavax/security/auth/callback/CallbackHandler;Ljava/util/Map;Ljava/util/Map;)V"},
				{"login", "()Z"}, {"commit", "()Z"}, {"abort", "()Z"}, {"logout", "()Z"},
			}},

		// SASL
		"javax/security/sasl/Sasl":          {Name: "javax/security/sasl/Sasl", Super: "java/lang/Object", Size: 8},
		"javax/security/sasl/SaslException": {Name: "javax/security/sasl/SaslException", Super: "java/io/IOException", Size: 40},
		"javax/security/sasl/SaslClient": {Name: "javax/security/sasl/SaslClient", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"hasInitialResponse", "()Z"}, {"evaluateChallenge", "([B)[B"},
				{"isComplete", "()Z"}, {"getMechanismName", "()Ljava/lang/String;"},
				{"getNegotiatedProperty", "(Ljava/lang/String;)Ljava/lang/Object;"},
				{"unwrap", "([BII)[B"}, {"wrap", "([BII)[B"}, {"dispose", "()V"},
			}},
		"javax/security/sasl/SaslServer": {Name: "javax/security/sasl/SaslServer", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"evaluateResponse", "([B)[B"}, {"isComplete", "()Z"}, {"getAuthorizationID", "()Ljava/lang/String;"},
				{"getMechanismName", "()Ljava/lang/String;"}, {"getNegotiatedProperty", "(Ljava/lang/String;)Ljava/lang/Object;"},
				{"unwrap", "([BII)[B"}, {"wrap", "([BII)[B"}, {"dispose", "()V"},
			}},
		"javax/security/sasl/SaslClientFactory": {Name: "javax/security/sasl/SaslClientFactory", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"createSaslClient", "([Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/util/Map;Ljavax/security/auth/callback/CallbackHandler;)Ljavax/security/sasl/SaslClient;"},
				{"getMechanismNames", "(Ljava/util/Map;)[Ljava/lang/String;"},
			}},
		"javax/security/sasl/SaslServerFactory": {Name: "javax/security/sasl/SaslServerFactory", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"createSaslServer", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/util/Map;Ljavax/security/auth/callback/CallbackHandler;)Ljavax/security/sasl/SaslServer;"},
				{"getMechanismNames", "(Ljava/util/Map;)[Ljava/lang/String;"},
			}},
		"javax/security/sasl/AuthorizeCallback":   {Name: "javax/security/sasl/AuthorizeCallback", Super: "java/lang/Object", Size: 32},
		"javax/security/sasl/RealmCallback":       {Name: "javax/security/sasl/RealmCallback", Super: "javax/security/auth/callback/TextInputCallback", Size: 32},
		"javax/security/sasl/RealmChoiceCallback": {Name: "javax/security/sasl/RealmChoiceCallback", Super: "javax/security/auth/callback/ChoiceCallback", Size: 32},
		"jc/SaslClientImpl":                       {Name: "jc/SaslClientImpl", Super: "java/lang/Object", Size: 16},
		"jc/SaslServerImpl":                       {Name: "jc/SaslServerImpl", Super: "java/lang/Object", Size: 16},

		// Kerberos / GSS
		"javax/security/auth/kerberos/KerberosPrincipal": {Name: "javax/security/auth/kerberos/KerberosPrincipal", Super: "java/lang/Object", Size: 16},
		"javax/security/auth/kerberos/KerberosKey":       {Name: "javax/security/auth/kerberos/KerberosKey", Super: "java/lang/Object", Size: 16},
		"javax/security/auth/kerberos/KerberosTicket":    {Name: "javax/security/auth/kerberos/KerberosTicket", Super: "java/lang/Object", Size: 16},
		"javax/security/auth/kerberos/KeyTab":            {Name: "javax/security/auth/kerberos/KeyTab", Super: "java/lang/Object", Size: 16},
		"org/ietf/jgss/Oid":                              {Name: "org/ietf/jgss/Oid", Super: "java/lang/Object", Size: 16},
		"org/ietf/jgss/GSSException":                     {Name: "org/ietf/jgss/GSSException", Super: "java/lang/Exception", Size: 48},
		"org/ietf/jgss/GSSName": {Name: "org/ietf/jgss/GSSName", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"equals", "(Ljava/lang/Object;)Z"}, {"equals", "(Lorg/ietf/jgss/GSSName;)Z"},
				{"hashCode", "()I"}, {"toString", "()Ljava/lang/String;"},
				{"getStringNameType", "()Lorg/ietf/jgss/Oid;"}, {"isAnonymous", "()Z"}, {"isMN", "()Z"},
				{"export", "()[B"}, {"canonicalize", "(Lorg/ietf/jgss/Oid;)Lorg/ietf/jgss/GSSName;"},
			}},
		"org/ietf/jgss/GSSCredential": {Name: "org/ietf/jgss/GSSCredential", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"dispose", "()V"}, {"getName", "()Lorg/ietf/jgss/GSSName;"},
				{"getName", "(Lorg/ietf/jgss/Oid;)Lorg/ietf/jgss/GSSName;"},
				{"getUsage", "()I"}, {"getUsage", "(Lorg/ietf/jgss/Oid;)I"},
				{"getMechs", "()[Lorg/ietf/jgss/Oid;"}, {"getMechanisms", "()Ljava/util/Enumeration;"},
				{"add", "(Lorg/ietf/jgss/GSSName;ILorg/ietf/jgss/Oid;II)V"},
				{"getRemainingLifetime", "()I"}, {"getRemainingInitLifetime", "(Lorg/ietf/jgss/Oid;)I"},
				{"getRemainingAcceptLifetime", "(Lorg/ietf/jgss/Oid;)I"},
				{"equals", "(Ljava/lang/Object;)Z"}, {"hashCode", "()I"},
			}},
		"org/ietf/jgss/GSSContext":      {Name: "org/ietf/jgss/GSSContext", Super: "java/lang/Object", IsIface: true, Size: 8},
		"org/ietf/jgss/MessageProp":     {Name: "org/ietf/jgss/MessageProp", Super: "java/lang/Object", Size: 24},
		"org/ietf/jgss/ChannelBinding":  {Name: "org/ietf/jgss/ChannelBinding", Super: "java/lang/Object", Size: 24},
		"org/ietf/jgss/GSSManager":      {Name: "org/ietf/jgss/GSSManager", Super: "java/lang/Object", Size: 16},
		"jc/GssNameImpl":                {Name: "jc/GssNameImpl", Super: "java/lang/Object", Size: 24},
		"jc/GssContextImpl":             {Name: "jc/GssContextImpl", Super: "java/lang/Object", Size: 24},
		"jc/GssCredentialImpl":          {Name: "jc/GssCredentialImpl", Super: "java/lang/Object", Size: 24},
		"com/sun/security/jgss/GSSUtil": {Name: "com/sun/security/jgss/GSSUtil", Super: "java/lang/Object", Size: 8},
		"com/sun/security/jgss/ExtendedGSSContext": {Name: "com/sun/security/jgss/ExtendedGSSContext", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"inquireSecContext", "(Lcom/sun/security/jgss/InquireType;)Ljava/lang/Object;"}, {"requestDelegPolicy", "(Z)V"}, {"getDelegPolicyState", "()Z"}}},
		"com/sun/security/jgss/ExtendedGSSCredential": {Name: "com/sun/security/jgss/ExtendedGSSCredential", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"impersonate", "(Lorg/ietf/jgss/GSSName;)Lorg/ietf/jgss/GSSCredential;"}}},
		"com/sun/security/jgss/InquireType":                 {Name: "com/sun/security/jgss/InquireType", Super: "java/lang/Enum", Size: 24},
		"com/sun/security/jgss/AuthorizationDataEntry":      {Name: "com/sun/security/jgss/AuthorizationDataEntry", Super: "java/lang/Object", Size: 24},
		"com/sun/security/jgss/InquireSecContextPermission": {Name: "com/sun/security/jgss/InquireSecContextPermission", Super: "java/security/BasicPermission", Size: 16},
	}
	for name, def := range classes {
		builtinDefs[name] = def
	}
	ifaces := map[string][]string{
		"javax/security/auth/callback/NameCallback":          {"javax/security/auth/callback/Callback", "java/io/Serializable"},
		"javax/security/auth/callback/PasswordCallback":      {"javax/security/auth/callback/Callback", "java/io/Serializable"},
		"javax/security/auth/callback/TextInputCallback":     {"javax/security/auth/callback/Callback", "java/io/Serializable"},
		"javax/security/auth/callback/TextOutputCallback":    {"javax/security/auth/callback/Callback", "java/io/Serializable"},
		"javax/security/auth/callback/ChoiceCallback":        {"javax/security/auth/callback/Callback", "java/io/Serializable"},
		"javax/security/auth/callback/ConfirmationCallback":  {"javax/security/auth/callback/Callback", "java/io/Serializable"},
		"javax/security/auth/callback/LanguageCallback":      {"javax/security/auth/callback/Callback", "java/io/Serializable"},
		"javax/security/auth/callback/LocaleCallback":        {"javax/security/auth/callback/Callback", "java/io/Serializable"},
		"javax/security/sasl/AuthorizeCallback":              {"javax/security/auth/callback/Callback", "java/io/Serializable"},
		"javax/security/sasl/RealmCallback":                  {"javax/security/auth/callback/Callback", "javax/security/auth/callback/TextInputCallback"},
		"javax/security/sasl/RealmChoiceCallback":            {"javax/security/auth/callback/Callback", "javax/security/auth/callback/ChoiceCallback"},
		"java/security/AccessControlException":               nil,
		"javax/security/auth/kerberos/KerberosPrincipal":     {"java/security/Principal", "java/io/Serializable"},
		"java/security/AllPermission":                        {"java/io/Serializable", "java/security/Guard"},
		"java/security/BasicPermission":                      {"java/io/Serializable", "java/security/Guard"},
		"javax/security/auth/AuthPermission":                 {"java/io/Serializable", "java/security/Guard"},
		"java/lang/RuntimePermission":                        {"java/io/Serializable", "java/security/Guard"},
		"java/security/SecurityPermission":                   {"java/io/Serializable", "java/security/Guard"},
		"java/security/AuthPermission":                       {"java/io/Serializable", "java/security/Guard"},
		"java/security/NetPermission":                        {"java/io/Serializable", "java/security/Guard"},
		"java/net/SocketPermission":                          {"java/io/Serializable", "java/security/Guard"},
		"java/util/PropertyPermission":                       {"java/io/Serializable", "java/security/Guard"},
		"java/io/FilePermission":                             {"java/io/Serializable", "java/security/Guard"},
		"javax/security/auth/kerberos/KerberosKey":           {"javax/crypto/SecretKey", "java/security/Key", "javax/security/auth/Destroyable"},
		"javax/security/auth/kerberos/KerberosTicket":        {"javax/security/auth/Destroyable", "javax/security/auth/Refreshable", "java/io/Serializable"},
		"javax/security/auth/login/Configuration$Parameters": {},
		"jc/SaslClientImpl":                                  {"javax/security/sasl/SaslClient"},
		"jc/SaslServerImpl":                                  {"javax/security/sasl/SaslServer"},
		"jc/GssNameImpl":                                     {"org/ietf/jgss/GSSName"},
		"jc/GssContextImpl":                                  {"org/ietf/jgss/GSSContext", "com/sun/security/jgss/ExtendedGSSContext"},
		"jc/GssCredentialImpl":                               {"org/ietf/jgss/GSSCredential", "com/sun/security/jgss/ExtendedGSSCredential"},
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
	// Interface method tables for the builtin callback/configuration types.

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if in.Requires == nil {
			in.Requires = securityReq
		}
		intrinsics[intKey(owner, name, desc)] = in
	}
	stat := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params})
	}
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: append([]string{"i64"}, params...), Instance: true})
	}
	virt := func(owner, name, desc, base, vsym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: base, VirtualSym: vsym, Ret: ret, Params: append([]string{"i64"}, params...), Instance: true})
	}
	// Throwable-style constructors for our exception classes.
	exCtor := func(cls string) {
		add(cls, "<init>", "()V", &Intrinsic{Sym: "jc_throwable_init", Ret: "void", Params: []string{"i64", "i64"}, Extra: []string{"i64 0"}, Instance: true})
		add(cls, "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_throwable_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
		add(cls, "<init>", "(Ljava/lang/String;Ljava/lang/Throwable;)V", &Intrinsic{Sym: "jc_throwable_init_cause", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
		add(cls, "<init>", "(Ljava/lang/Throwable;)V", &Intrinsic{Sym: "jc_throwable_init_cause_only", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	}
	for _, cls := range []string{
		"javax/security/auth/login/LoginException", "javax/security/auth/login/FailedLoginException",
		"javax/security/auth/login/AccountExpiredException", "javax/security/auth/login/AccountLockedException",
		"javax/security/auth/login/CredentialExpiredException", "javax/security/auth/login/CredentialNotFoundException",
		"javax/security/sasl/SaslException", "org/ietf/jgss/GSSException",
	} {
		exCtor(cls)
	}
	add("java/security/AccessControlException", "<init>", "()V", &Intrinsic{Sym: "jc_throwable_init", Ret: "void", Params: []string{"i64", "i64"}, Extra: []string{"i64 0"}, Instance: true})
	intrinsics[intKey("java/security/AccessControlException", "<init>", "(Ljava/lang/String;)V")] = &Intrinsic{Sym: "jc_throwable_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true}
	intrinsics[intKey("java/security/AccessControlException", "<init>", "(Ljava/lang/String;Ljava/security/Permission;)V")] = &Intrinsic{Sym: "jc_accesscontrolexception_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true}
	add("java/security/AccessControlException", "<init>", "(Ljava/lang/String;Ljava/security/Permission;)V", &Intrinsic{Sym: "jc_accesscontrolexception_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	inst("java/security/AccessControlException", "getPermission", "()Ljava/security/Permission;", "jc_accesscontrolexception_getPermission", "i64")

	// System security manager
	inst("java/security/Principal", "getName", "()Ljava/lang/String;", "jc_sign_principal_getName", "i64")
	stat("java/lang/System", "getSecurityManager", "()Ljava/lang/SecurityManager;", "jc_system_getSecurityManager", "i64")
	stat("java/lang/System", "setSecurityManager", "(Ljava/lang/SecurityManager;)V", "jc_system_setSecurityManager", "void", "i64")

	// SecurityManager
	add("java/lang/SecurityManager", "<init>", "()V", &Intrinsic{Sym: "jc_securitymanager_init", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/lang/SecurityManager", "<init>", "(Z)V", &Intrinsic{Sym: "jc_securitymanager_init", Ret: "void", Params: []string{"i64"}, Instance: true})
	vm := func(name, desc, base, vsym, ret string, params ...string) {
		virt("java/lang/SecurityManager", name, desc, base, vsym, ret, params...)
	}
	vl := func(name, desc, base, vsym, ret string, params ...string) {
		// void base methods
		virt("java/lang/SecurityManager", name, desc, base, vsym, ret, params...)
	}
	_ = vl
	vm("checkPermission", "(Ljava/security/Permission;)V", "jc_sm_checkPermission_base", "jc_sm_checkPermission", "void", "i64")
	vm("checkPermission", "(Ljava/security/Permission;Ljava/lang/Object;)V", "jc_sm_checkPermission_ctx_base", "jc_sm_checkPermission_ctx", "void", "i64", "i64")
	vm("checkExit", "(I)V", "jc_sm_checkExit_base", "jc_sm_checkExit", "void", "i32")
	vm("checkAccess", "(Ljava/lang/Thread;)V", "jc_sm_checkAccess_thread_base", "jc_sm_checkAccess_thread", "void", "i64")
	vm("checkAccess", "(Ljava/lang/ThreadGroup;)V", "jc_sm_checkAccess_threadgroup_base", "jc_sm_checkAccess_threadgroup", "void", "i64")
	vm("checkRead", "(Ljava/lang/String;)V", "jc_sm_checkRead_string_base", "jc_sm_checkRead_string", "void", "i64")
	vm("checkRead", "(Ljava/io/FileDescriptor;)V", "jc_sm_checkRead_fd_base", "jc_sm_checkRead_fd", "void", "i64")
	vm("checkRead", "(Ljava/lang/String;Ljava/lang/Object;)V", "jc_sm_checkRead_context_base", "jc_sm_checkRead_context", "void", "i64", "i64")
	vm("checkWrite", "(Ljava/lang/String;)V", "jc_sm_checkWrite_string_base", "jc_sm_checkWrite_string", "void", "i64")
	vm("checkWrite", "(Ljava/io/FileDescriptor;)V", "jc_sm_checkWrite_fd_base", "jc_sm_checkWrite_fd", "void", "i64")
	vm("checkDelete", "(Ljava/lang/String;)V", "jc_sm_checkDelete_base", "jc_sm_checkDelete", "void", "i64")
	vm("checkExec", "(Ljava/lang/String;)V", "jc_sm_checkExec_base", "jc_sm_checkExec", "void", "i64")
	vm("checkLink", "(Ljava/lang/String;)V", "jc_sm_checkLink_base", "jc_sm_checkLink", "void", "i64")
	vm("checkConnect", "(Ljava/lang/String;I)V", "jc_sm_checkConnect_base", "jc_sm_checkConnect", "void", "i64", "i32")
	vm("checkConnect", "(Ljava/lang/String;ILjava/lang/Object;)V", "jc_sm_checkConnect_context_base", "jc_sm_checkConnect_context", "void", "i64", "i32", "i64")
	vm("checkListen", "(I)V", "jc_sm_checkListen_base", "jc_sm_checkListen", "void", "i32")
	vm("checkAccept", "(Ljava/lang/String;I)V", "jc_sm_checkAccept_base", "jc_sm_checkAccept", "void", "i64", "i32")
	vm("checkMulticast", "(Ljava/net/InetAddress;)V", "jc_sm_checkMulticast_base", "jc_sm_checkMulticast", "void", "i64")
	vm("checkMulticast", "(Ljava/net/InetAddress;B)V", "jc_sm_checkMulticast_ttl_base", "jc_sm_checkMulticast_ttl", "void", "i64", "i32")
	vm("checkSetFactory", "()V", "jc_sm_checkSetFactory_base", "jc_sm_checkSetFactory", "void")
	vm("checkPrintJobAccess", "()V", "jc_sm_checkPrintJobAccess_base", "jc_sm_checkPrintJobAccess", "void")
	vm("checkCreateClassLoader", "()V", "jc_sm_checkCreateClassLoader_base", "jc_sm_checkCreateClassLoader", "void")
	vm("checkPackageAccess", "(Ljava/lang/String;)V", "jc_sm_checkPackageAccess_base", "jc_sm_checkPackageAccess", "void", "i64")
	vm("checkPackageDefinition", "(Ljava/lang/String;)V", "jc_sm_checkPackageDefinition_base", "jc_sm_checkPackageDefinition", "void", "i64")
	vm("checkPropertiesAccess", "()V", "jc_sm_checkPropertiesAccess_base", "jc_sm_checkPropertiesAccess", "void")
	vm("checkPropertyAccess", "(Ljava/lang/String;)V", "jc_sm_checkPropertyAccess_base", "jc_sm_checkPropertyAccess", "void", "i64")
	vm("checkSecurityAccess", "(Ljava/lang/String;)V", "jc_sm_checkSecurityAccess_base", "jc_sm_checkSecurityAccess", "void", "i64")
	inst("java/lang/SecurityManager", "getClassContext", "()[Ljava/lang/Class;", "jc_sm_getClassContext", "i64")
	inst("java/lang/SecurityManager", "getThreadGroup", "()Ljava/lang/ThreadGroup;", "jc_sm_getThreadGroup", "i64")

	// Permissions and permission collections
	add("java/security/Permission", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_security_permission_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Extra: []string{"i64 0"}, Instance: true})
	add("java/security/Permission", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", &Intrinsic{Sym: "jc_security_permission_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	inst("java/security/Permission", "getName", "()Ljava/lang/String;", "jc_permission_getName", "i64")
	inst("java/security/Permission", "getActions", "()Ljava/lang/String;", "jc_permission_getActions", "i64")
	virt("java/security/Permission", "implies", "(Ljava/security/Permission;)Z", "jc_permission_implies_base", "jc_permission_implies", "i32", "i64")
	virt("java/security/Permission", "equals", "(Ljava/lang/Object;)Z", "jc_permission_equals_base", "jc_permission_equals", "i32", "i64")
	virt("java/security/Permission", "hashCode", "()I", "jc_permission_hashCode_base", "jc_permission_hashCode", "i32")
	virt("java/security/Permission", "toString", "()Ljava/lang/String;", "jc_permission_toString_base", "jc_permission_toString", "i64")
	inst("java/security/Permission", "newPermissionCollection", "()Ljava/security/PermissionCollection;", "jc_permission_newCollection", "i64")
	inst("java/security/Permission", "checkGuard", "(Ljava/lang/Object;)V", "jc_permission_checkGuard", "void", "i64")
	add("java/security/BasicPermission", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_security_basicpermission_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Extra: []string{"i64 0"}, Instance: true})
	add("java/security/BasicPermission", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", &Intrinsic{Sym: "jc_security_basicpermission_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	for _, cls := range []string{"java/lang/RuntimePermission", "java/security/SecurityPermission", "java/security/AuthPermission", "javax/security/auth/AuthPermission", "java/security/NetPermission", "java/net/SocketPermission", "java/util/PropertyPermission", "java/security/ReflectPermission", "java/io/SerializablePermission"} {
		add(cls, "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_security_basicpermission_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Extra: []string{"i64 0"}, Instance: true})
		add(cls, "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", &Intrinsic{Sym: "jc_security_basicpermission_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	}
	add("java/io/FilePermission", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", &Intrinsic{Sym: "jc_security_filepermission_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/security/AllPermission", "<init>", "()V", &Intrinsic{Sym: "jc_security_allpermission_init", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/security/AllPermission", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", &Intrinsic{Sym: "jc_security_allpermission_init", Ret: "void", Params: []string{"i64"}, Instance: true})
	inst("java/security/AllPermission", "getName", "()Ljava/lang/String;", "jc_security_allpermission_name", "i64")
	inst("java/security/AllPermission", "getActions", "()Ljava/lang/String;", "jc_security_allpermission_actions", "i64")
	inst("java/security/AllPermission", "implies", "(Ljava/security/Permission;)Z", "jc_security_allpermission_implies", "i32", "i64")
	add("java/security/PermissionCollection", "<init>", "()V", &Intrinsic{Sym: "jc_permcoll_init", Ret: "void", Params: []string{"i64"}, Instance: true})
	virt("java/security/PermissionCollection", "add", "(Ljava/security/Permission;)V", "jc_permcoll_add_base", "jc_permcoll_add", "void", "i64")
	virt("java/security/PermissionCollection", "implies", "(Ljava/security/Permission;)Z", "jc_permcoll_implies_base", "jc_permcoll_implies", "i32", "i64")
	virt("java/security/PermissionCollection", "elements", "()Ljava/util/Enumeration;", "jc_permcoll_elements_base", "jc_permcoll_elements", "i64")
	virt("java/security/PermissionCollection", "setReadOnly", "()V", "jc_permcoll_setReadOnly_base", "jc_permcoll_setReadOnly", "void")
	virt("java/security/PermissionCollection", "isReadOnly", "()Z", "jc_permcoll_isReadOnly_base", "jc_permcoll_isReadOnly", "i32")
	add("java/security/PermissionCollection", "checkGuard", "(Ljava/lang/Object;)V", &Intrinsic{Sym: "jc_permcoll_checkGuard", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/security/Permissions", "<init>", "()V", &Intrinsic{Sym: "jc_permissions_init", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/security/Permissions", "<init>", "(I)V", &Intrinsic{Sym: "jc_permissions_init", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/security/Permissions", "add", "(Ljava/security/Permission;)Z", &Intrinsic{Sym: "jc_permissions_add", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	inst("java/security/Permissions", "implies", "(Ljava/security/Permission;)Z", "jc_permissions_implies", "i32", "i64")
	inst("java/security/Permissions", "elements", "()Ljava/util/Enumeration;", "jc_permissions_elements", "i64")
	inst("java/security/Permissions", "setReadOnly", "()V", "jc_permissions_setReadOnly", "void")
	inst("java/security/Permissions", "isReadOnly", "()Z", "jc_permissions_isReadOnly", "i32")

	// ProtectionDomain / CodeSource / CodeSigner
	add("java/security/ProtectionDomain", "<init>", "(Ljava/security/CodeSource;Ljava/security/PermissionCollection;)V", &Intrinsic{Sym: "jc_domain_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/security/ProtectionDomain", "<init>", "(Ljava/security/CodeSource;Ljava/security/PermissionCollection;Ljava/lang/ClassLoader;[Ljava/security/Principal;)V", &Intrinsic{Sym: "jc_domain_init_full", Ret: "void", Params: []string{"i64", "i64", "i64", "i64", "i64", "i32"}, Extra: []string{"i32 0"}, Instance: true})
	add("java/security/ProtectionDomain", "<init>", "(Ljava/security/CodeSource;Ljava/security/PermissionCollection;Ljava/lang/ClassLoader;[Ljava/security/Principal;Z)V", &Intrinsic{Sym: "jc_domain_init_full", Ret: "void", Params: []string{"i64", "i64", "i64", "i64", "i64", "i32"}, Instance: true})
	inst("java/security/ProtectionDomain", "getCodeSource", "()Ljava/security/CodeSource;", "jc_domain_getCodeSource", "i64")
	inst("java/security/ProtectionDomain", "getClassLoader", "()Ljava/lang/ClassLoader;", "jc_domain_getClassLoader", "i64")
	inst("java/security/ProtectionDomain", "getPermissions", "()Ljava/security/PermissionCollection;", "jc_domain_getPermissions", "i64")
	inst("java/security/ProtectionDomain", "getPrincipals", "()[Ljava/security/Principal;", "jc_domain_getPrincipals", "i64")
	inst("java/security/ProtectionDomain", "implies", "(Ljava/security/Permission;)Z", "jc_domain_implies", "i32", "i64")
	inst("java/security/ProtectionDomain", "staticPermissionsOnly", "()Z", "jc_domain_staticPermissionsOnly", "i32")
	inst("java/security/ProtectionDomain", "toString", "()Ljava/lang/String;", "jc_domain_toString", "i64")
	inst("java/security/ProtectionDomain", "static", "()V", "jc_domain_unused", "void")
	stat("java/security/ProtectionDomain", "getProtectionDomain", "(Ljava/lang/Class;)Ljava/security/ProtectionDomain;", "jc_domain_getProtectionDomain_static", "i64", "i64")
	add("java/lang/Class", "getProtectionDomain", "()Ljava/security/ProtectionDomain;", &Intrinsic{Sym: "jc_class_getProtectionDomain", Ret: "i64", Params: []string{"i64"}, Instance: true})
	// remove dummy unused entry
	add("java/security/CodeSource", "<init>", "(Ljava/net/URL;[Ljava/security/cert/Certificate;)V", &Intrinsic{Sym: "jc_codesource_init_url_certs", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/security/CodeSource", "<init>", "(Ljava/net/URL;[Ljava/security/CodeSigner;)V", &Intrinsic{Sym: "jc_codesource_init_url_signers", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/security/CodeSource", "<init>", "(Ljava/net/URL;[Ljava/security/cert/Certificate;[Ljava/security/CodeSigner;)V", &Intrinsic{Sym: "jc_codesource_init_url_certs_signers", Ret: "void", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true})
	inst("java/security/CodeSource", "getLocation", "()Ljava/net/URL;", "jc_codesource_getLocation", "i64")
	inst("java/security/CodeSource", "getCertificates", "()[Ljava/security/cert/Certificate;", "jc_codesource_getCertificates", "i64")
	inst("java/security/CodeSource", "getCodeSigners", "()[Ljava/security/CodeSigner;", "jc_codesource_getCodeSigners", "i64")
	inst("java/security/CodeSource", "implies", "(Ljava/security/Permission;)Z", "jc_codesource_implies", "i32", "i64")
	inst("java/security/CodeSource", "implies", "(Ljava/security/CodeSource;)Z", "jc_codesource_implies_cs", "i32", "i64")
	inst("java/security/CodeSource", "equals", "(Ljava/lang/Object;)Z", "jc_codesource_equals", "i32", "i64")
	inst("java/security/CodeSource", "hashCode", "()I", "jc_codesource_hashCode", "i32")
	inst("java/security/CodeSource", "toString", "()Ljava/lang/String;", "jc_codesource_toString", "i64")
	add("java/security/CodeSigner", "<init>", "(Ljava/security/cert/CertPath;Ljava/security/Timestamp;)V", &Intrinsic{Sym: "jc_codesigner_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	inst("java/security/CodeSigner", "getSignerCertPath", "()Ljava/security/cert/CertPath;", "jc_codesigner_getCertPath", "i64")
	inst("java/security/CodeSigner", "getTimestamp", "()Ljava/security/Timestamp;", "jc_codesigner_getTimestamp", "i64")
	inst("java/security/CodeSigner", "equals", "(Ljava/lang/Object;)Z", "jc_codesigner_equals", "i32", "i64")
	inst("java/security/CodeSigner", "hashCode", "()I", "jc_codesigner_hashCode", "i32")
	inst("java/security/CodeSigner", "toString", "()Ljava/lang/String;", "jc_codesigner_toString", "i64")

	// Policy
	add("java/security/Policy", "<init>", "()V", &Intrinsic{Sym: "jc_policy_init", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/security/Policy", "<init>", "(Ljava/security/Policy$Parameters;)V", &Intrinsic{Sym: "jc_policy_init_params", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	stat("java/security/Policy", "getPolicy", "()Ljava/security/Policy;", "jc_policy_getPolicy", "i64")
	stat("java/security/Policy", "getPolicyNoCheck", "()Ljava/security/Policy;", "jc_policy_getPolicy", "i64")
	stat("java/security/Policy", "setPolicy", "(Ljava/security/Policy;)V", "jc_policy_setPolicy", "void", "i64")
	add("java/security/Policy", "getInstance", "(Ljava/lang/String;Ljava/security/Policy$Parameters;)Ljava/security/Policy;", &Intrinsic{Sym: "jc_policy_getInstance", Ret: "i64", Params: []string{"i64", "i64"}, Requires: securityReq})
	inst("java/security/Policy", "getType", "()Ljava/lang/String;", "jc_policy_getType", "i64")
	inst("java/security/Policy", "getParameters", "()Ljava/security/Policy$Parameters;", "jc_policy_getParameters", "i64")
	inst("java/security/Policy", "getProvider", "()Ljava/security/Provider;", "jc_policy_getProvider", "i64")
	virt("java/security/Policy", "implies", "(Ljava/security/ProtectionDomain;Ljava/security/Permission;)Z", "jc_policy_implies_base", "jc_policy_implies", "i32", "i64", "i64")
	virt("java/security/Policy", "getPermissions", "(Ljava/security/CodeSource;)Ljava/security/PermissionCollection;", "jc_policy_getPermissions_cs_base", "jc_policy_getPermissions_cs", "i64", "i64")
	virt("java/security/Policy", "getPermissions", "(Ljava/security/ProtectionDomain;)Ljava/security/PermissionCollection;", "jc_policy_getPermissions_pd_base", "jc_policy_getPermissions_pd", "i64", "i64")
	virt("java/security/Policy", "refresh", "()V", "jc_policy_refresh_base", "jc_policy_refresh", "void")

	// AccessController / AccessControlContext
	stat("java/security/AccessController", "doPrivileged", "(Ljava/security/PrivilegedAction;)Ljava/lang/Object;", "jc_access_doPrivileged", "i64", "i64")
	stat("java/security/AccessController", "doPrivileged", "(Ljava/security/PrivilegedAction;Ljava/security/AccessControlContext;)Ljava/lang/Object;", "jc_access_doPrivileged2", "i64", "i64", "i64")
	stat("java/security/AccessController", "doPrivileged", "(Ljava/security/PrivilegedExceptionAction;)Ljava/lang/Object;", "jc_access_doPrivileged", "i64", "i64")
	stat("java/security/AccessController", "doPrivileged", "(Ljava/security/PrivilegedExceptionAction;Ljava/security/AccessControlContext;)Ljava/lang/Object;", "jc_access_doPrivileged2", "i64", "i64", "i64")
	stat("java/security/AccessController", "doPrivileged", "(Ljava/security/PrivilegedAction;Ljava/security/AccessControlContext;[Ljava/security/Permission;)Ljava/lang/Object;", "jc_access_doPrivileged3", "i64", "i64", "i64", "i64")
	stat("java/security/AccessController", "doPrivileged", "(Ljava/security/PrivilegedExceptionAction;Ljava/security/AccessControlContext;[Ljava/security/Permission;)Ljava/lang/Object;", "jc_access_doPrivileged3", "i64", "i64", "i64", "i64")
	stat("java/security/AccessController", "getContext", "()Ljava/security/AccessControlContext;", "jc_access_getContext", "i64")
	stat("java/security/AccessController", "checkPermission", "(Ljava/security/Permission;)V", "jc_access_checkPermission", "void", "i64")
	stat("java/security/AccessController", "checkPermission", "(Ljava/security/Permission;Ljava/security/AccessControlContext;)V", "jc_access_checkPermission_ctx", "void", "i64", "i64")
	add("java/security/AccessControlContext", "<init>", "()V", &Intrinsic{Sym: "jc_acc_init", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/security/AccessControlContext", "<init>", "([Ljava/security/ProtectionDomain;)V", &Intrinsic{Sym: "jc_acc_init_domains", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/security/AccessControlContext", "<init>", "([Ljava/security/ProtectionDomain;Ljava/security/AccessControlContext;)V", &Intrinsic{Sym: "jc_acc_init_domains_parent", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/security/AccessControlContext", "checkPermission", "(Ljava/security/Permission;)V", &Intrinsic{Sym: "jc_acc_checkPermission", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})

	// Subject / JAAS callbacks
	add("javax/security/auth/Subject", "<init>", "()V", &Intrinsic{Sym: "jc_subject_init", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("javax/security/auth/Subject", "<init>", "(ZLjava/util/Set;Ljava/util/Set;Ljava/util/Set;)V", &Intrinsic{Sym: "jc_subject_init_args", Ret: "void", Params: []string{"i64", "i32", "i64", "i64", "i64"}, Instance: true})
	inst("javax/security/auth/Subject", "getPrincipals", "()Ljava/util/Set;", "jc_subject_getPrincipals", "i64")
	inst("javax/security/auth/Subject", "getPrincipals", "(Ljava/lang/Class;)Ljava/util/Set;", "jc_subject_getPrincipals_class", "i64", "i64")
	inst("javax/security/auth/Subject", "getPublicCredentials", "()Ljava/util/Set;", "jc_subject_getPublicCredentials", "i64")
	inst("javax/security/auth/Subject", "getPublicCredentials", "(Ljava/lang/Class;)Ljava/util/Set;", "jc_subject_getPublicCredentials_class", "i64", "i64")
	inst("javax/security/auth/Subject", "getPrivateCredentials", "()Ljava/util/Set;", "jc_subject_getPrivateCredentials", "i64")
	inst("javax/security/auth/Subject", "getPrivateCredentials", "(Ljava/lang/Class;)Ljava/util/Set;", "jc_subject_getPrivateCredentials_class", "i64", "i64")
	inst("javax/security/auth/Subject", "isReadOnly", "()Z", "jc_subject_isReadOnly", "i32")
	inst("javax/security/auth/Subject", "setReadOnly", "()V", "jc_subject_setReadOnly", "void")
	stat("javax/security/auth/Subject", "doAs", "(Ljavax/security/auth/Subject;Ljava/security/PrivilegedAction;)Ljava/lang/Object;", "jc_subject_doAs", "i64", "i64", "i64")
	stat("javax/security/auth/Subject", "doAs", "(Ljavax/security/auth/Subject;Ljava/security/PrivilegedExceptionAction;)Ljava/lang/Object;", "jc_subject_doAs", "i64", "i64", "i64")
	stat("javax/security/auth/Subject", "doAsPrivileged", "(Ljavax/security/auth/Subject;Ljava/security/PrivilegedAction;Ljava/security/AccessControlContext;)Ljava/lang/Object;", "jc_subject_doAsPrivileged", "i64", "i64", "i64", "i64")
	stat("javax/security/auth/Subject", "doAsPrivileged", "(Ljavax/security/auth/Subject;Ljava/security/PrivilegedExceptionAction;Ljava/security/AccessControlContext;)Ljava/lang/Object;", "jc_subject_doAsPrivileged", "i64", "i64", "i64", "i64")
	stat("javax/security/auth/Subject", "callAs", "(Ljavax/security/auth/Subject;Ljava/util/concurrent/Callable;)Ljava/lang/Object;", "jc_subject_callAs", "i64", "i64", "i64")
	stat("javax/security/auth/Subject", "runAs", "(Ljavax/security/auth/Subject;Ljava/lang/Runnable;)V", "jc_subject_runAs", "void", "i64", "i64")
	stat("javax/security/auth/Subject", "getSubject", "(Ljava/security/AccessControlContext;)Ljavax/security/auth/Subject;", "jc_subject_getSubject", "i64", "i64")
	stat("javax/security/auth/Subject", "current", "()Ljavax/security/auth/Subject;", "jc_subject_current", "i64")
	inst("javax/security/auth/Subject", "equals", "(Ljava/lang/Object;)Z", "jc_subject_equals", "i32", "i64")
	inst("javax/security/auth/Subject", "hashCode", "()I", "jc_subject_hashCode", "i32")
	inst("javax/security/auth/Subject", "toString", "()Ljava/lang/String;", "jc_subject_toString", "i64")

	add("javax/security/auth/callback/NameCallback", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_callback_name_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Extra: []string{"i64 0"}, Instance: true})
	add("javax/security/auth/callback/NameCallback", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", &Intrinsic{Sym: "jc_callback_name_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	inst("javax/security/auth/callback/NameCallback", "getName", "()Ljava/lang/String;", "jc_callback_name_getName", "i64")
	inst("javax/security/auth/callback/NameCallback", "setName", "(Ljava/lang/String;)V", "jc_callback_name_setName", "void", "i64")
	inst("javax/security/auth/callback/NameCallback", "getDefaultName", "()Ljava/lang/String;", "jc_callback_name_getDefault", "i64")
	inst("javax/security/auth/callback/NameCallback", "setDefaultName", "(Ljava/lang/String;)V", "jc_callback_name_setDefault", "void", "i64")
	inst("javax/security/auth/callback/NameCallback", "getPrompt", "()Ljava/lang/String;", "jc_callback_name_getPrompt", "i64")
	inst("javax/security/auth/callback/NameCallback", "setPrompt", "(Ljava/lang/String;)V", "jc_callback_name_setPrompt", "void", "i64")
	add("javax/security/auth/callback/PasswordCallback", "<init>", "(Ljava/lang/String;Z)V", &Intrinsic{Sym: "jc_callback_password_init", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true})
	inst("javax/security/auth/callback/PasswordCallback", "getPassword", "()[C", "jc_callback_password_get", "i64")
	inst("javax/security/auth/callback/PasswordCallback", "setPassword", "([C)V", "jc_callback_password_set", "void", "i64")
	inst("javax/security/auth/callback/PasswordCallback", "getPrompt", "()Ljava/lang/String;", "jc_callback_password_getPrompt", "i64")
	inst("javax/security/auth/callback/PasswordCallback", "setPrompt", "(Ljava/lang/String;)V", "jc_callback_password_setPrompt", "void", "i64")
	inst("javax/security/auth/callback/PasswordCallback", "isEchoOn", "()Z", "jc_callback_password_isEchoOn", "i32")
	add("javax/security/auth/callback/TextInputCallback", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_callback_textinput_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Extra: []string{"i64 0"}, Instance: true})
	add("javax/security/auth/callback/TextInputCallback", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", &Intrinsic{Sym: "jc_callback_textinput_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	inst("javax/security/auth/callback/TextInputCallback", "getText", "()Ljava/lang/String;", "jc_callback_textinput_getText", "i64")
	inst("javax/security/auth/callback/TextInputCallback", "setText", "(Ljava/lang/String;)V", "jc_callback_textinput_setText", "void", "i64")
	inst("javax/security/auth/callback/TextInputCallback", "getDefaultText", "()Ljava/lang/String;", "jc_callback_textinput_getDefault", "i64")
	inst("javax/security/auth/callback/TextInputCallback", "setDefaultText", "(Ljava/lang/String;)V", "jc_callback_textinput_setDefault", "void", "i64")
	inst("javax/security/auth/callback/TextInputCallback", "getPrompt", "()Ljava/lang/String;", "jc_callback_textinput_getPrompt", "i64")
	inst("javax/security/auth/callback/TextInputCallback", "setPrompt", "(Ljava/lang/String;)V", "jc_callback_textinput_setPrompt", "void", "i64")
	add("javax/security/auth/callback/TextOutputCallback", "<init>", "(ILjava/lang/String;)V", &Intrinsic{Sym: "jc_callback_textoutput_init", Ret: "void", Params: []string{"i64", "i32", "i64"}, Instance: true})
	inst("javax/security/auth/callback/TextOutputCallback", "getMessage", "()Ljava/lang/String;", "jc_callback_textoutput_getMessage", "i64")
	inst("javax/security/auth/callback/TextOutputCallback", "getMessageType", "()I", "jc_callback_textoutput_getType", "i32")
	add("javax/security/auth/callback/ChoiceCallback", "<init>", "(Ljava/lang/String;[Ljava/lang/String;IZ)V", &Intrinsic{Sym: "jc_callback_choice_init", Ret: "void", Params: []string{"i64", "i64", "i64", "i32", "i32"}, Instance: true})
	inst("javax/security/auth/callback/ChoiceCallback", "getPrompt", "()Ljava/lang/String;", "jc_callback_choice_getPrompt", "i64")
	inst("javax/security/auth/callback/ChoiceCallback", "getChoices", "()[Ljava/lang/String;", "jc_callback_choice_getChoices", "i64")
	inst("javax/security/auth/callback/ChoiceCallback", "getDefaultChoice", "()I", "jc_callback_choice_getDefault", "i32")
	inst("javax/security/auth/callback/ChoiceCallback", "allowMultipleSelections", "()Z", "jc_callback_choice_allowMultiple", "i32")
	inst("javax/security/auth/callback/ChoiceCallback", "getSelectedIndexes", "()[I", "jc_callback_choice_getSelected", "i64")
	inst("javax/security/auth/callback/ChoiceCallback", "setSelectedIndexes", "([I)V", "jc_callback_choice_setSelected", "void", "i64")
	inst("javax/security/auth/callback/ChoiceCallback", "setSelectedIndex", "(I)V", "jc_callback_choice_setSelectedIndex", "void", "i32")
	// ConfirmationCallback constructors.
	add("javax/security/auth/callback/ConfirmationCallback", "<init>", "(III)V", &Intrinsic{Sym: "jc_callback_confirmation_init_num", Ret: "void", Params: []string{"i64", "i32", "i32", "i32"}, Instance: true})
	add("javax/security/auth/callback/ConfirmationCallback", "<init>", "(I[Ljava/lang/String;I)V", &Intrinsic{Sym: "jc_callback_confirmation_init_arr", Ret: "void", Params: []string{"i64", "i64", "i32", "i32", "i64", "i32"}, Extra: []string{"i64 0"}, Instance: true})
	add("javax/security/auth/callback/ConfirmationCallback", "<init>", "(Ljava/lang/String;III)V", &Intrinsic{Sym: "jc_callback_confirmation_init_prompt_num", Ret: "void", Params: []string{"i64", "i64", "i32", "i32", "i32"}, Instance: true})
	add("javax/security/auth/callback/ConfirmationCallback", "<init>", "(Ljava/lang/String;I[Ljava/lang/String;I)V", &Intrinsic{Sym: "jc_callback_confirmation_init_arr", Ret: "void", Params: []string{"i64", "i64", "i32", "i32", "i64", "i32"}, Instance: true})
	inst("javax/security/auth/callback/ConfirmationCallback", "getPrompt", "()Ljava/lang/String;", "jc_callback_confirmation_getPrompt", "i64")
	inst("javax/security/auth/callback/ConfirmationCallback", "getMessageType", "()I", "jc_callback_confirmation_getMessageType", "i32")
	inst("javax/security/auth/callback/ConfirmationCallback", "getOptionType", "()I", "jc_callback_confirmation_getOptionType", "i32")
	inst("javax/security/auth/callback/ConfirmationCallback", "getOptions", "()[Ljava/lang/String;", "jc_callback_confirmation_getOptions", "i64")
	inst("javax/security/auth/callback/ConfirmationCallback", "getDefaultOption", "()I", "jc_callback_confirmation_getDefaultOption", "i32")
	inst("javax/security/auth/callback/ConfirmationCallback", "getSelectedIndex", "()I", "jc_callback_confirmation_getSelectedIndex", "i32")
	inst("javax/security/auth/callback/ConfirmationCallback", "setSelectedIndex", "(I)V", "jc_callback_confirmation_setSelectedIndex", "void", "i32")
	add("javax/security/auth/callback/LanguageCallback", "<init>", "()V", &Intrinsic{Sym: "jc_throwable_noop", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("javax/security/auth/callback/LanguageCallback", "<init>", "(Ljava/util/Locale;)V", &Intrinsic{Sym: "jc_throwable_noop", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	inst("javax/security/auth/callback/LanguageCallback", "getLocale", "()Ljava/util/Locale;", "jc_null_obj", "i64")
	inst("javax/security/auth/callback/LanguageCallback", "setLocale", "(Ljava/util/Locale;)V", "jc_throwable_noop", "void", "i64")

	// Configuration / AppConfigurationEntry / LoginContext
	add("javax/security/auth/login/Configuration", "<init>", "()V", &Intrinsic{Sym: "jc_jaas_configuration_init", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("javax/security/auth/login/Configuration", "<init>", "(Ljavax/security/auth/login/Configuration$Parameters;)V", &Intrinsic{Sym: "jc_jaas_configuration_init_params", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	stat("javax/security/auth/login/Configuration", "getConfiguration", "()Ljavax/security/auth/login/Configuration;", "jc_jaas_configuration_get", "i64")
	stat("javax/security/auth/login/Configuration", "getConfiguration", "(Ljavax/security/auth/login/Configuration$Parameters;)Ljavax/security/auth/login/Configuration;", "jc_jaas_configuration_get_params", "i64", "i64")
	stat("javax/security/auth/login/Configuration", "setConfiguration", "(Ljavax/security/auth/login/Configuration;)V", "jc_jaas_configuration_set", "void", "i64")
	virt("javax/security/auth/login/Configuration", "getAppConfigurationEntry", "(Ljava/lang/String;)[Ljavax/security/auth/login/AppConfigurationEntry;", "jc_jaas_configuration_get_entry_base", "jc_jaas_configuration_get_entry", "i64", "i64")
	virt("javax/security/auth/login/Configuration", "refresh", "()V", "jc_jaas_configuration_refresh_base", "jc_jaas_configuration_refresh", "void")
	inst("javax/security/auth/login/Configuration", "getParameters", "()Ljavax/security/auth/login/Configuration$Parameters;", "jc_jaas_configuration_getParameters", "i64")
	add("javax/security/auth/login/AppConfigurationEntry", "<init>", "(Ljava/lang/String;Ljavax/security/auth/login/AppConfigurationEntry$LoginModuleControlFlag;Ljava/util/Map;)V", &Intrinsic{Sym: "jc_ace_init", Ret: "void", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true})
	inst("javax/security/auth/login/AppConfigurationEntry", "getLoginModuleName", "()Ljava/lang/String;", "jc_ace_getLoginModuleName", "i64")
	inst("javax/security/auth/login/AppConfigurationEntry", "getControlFlag", "()Ljavax/security/auth/login/AppConfigurationEntry$LoginModuleControlFlag;", "jc_ace_getControlFlag", "i64")
	inst("javax/security/auth/login/AppConfigurationEntry", "getOptions", "()Ljava/util/Map;", "jc_ace_getOptions", "i64")
	inst("javax/security/auth/login/AppConfigurationEntry", "toString", "()Ljava/lang/String;", "jc_ace_toString", "i64")
	for _, item := range []struct{ name, sym, desc string }{
		{"values", "jc_security_enum_values", "()[Ljavax/security/auth/login/AppConfigurationEntry$LoginModuleControlFlag;"},
		{"valueOf", "jc_security_enum_valueOf", "(Ljava/lang/String;)Ljavax/security/auth/login/AppConfigurationEntry$LoginModuleControlFlag;"},
	} {
		if item.name == "values" {
			add("javax/security/auth/login/AppConfigurationEntry$LoginModuleControlFlag", item.name, item.desc,
				&Intrinsic{Sym: item.sym, Ret: "i64", Params: []string{"i32"}, Extra: []string{"i32 0"}})
		} else {
			add("javax/security/auth/login/AppConfigurationEntry$LoginModuleControlFlag", item.name, item.desc,
				&Intrinsic{Sym: item.sym, Ret: "i64", Params: []string{"i64", "i32"}, Extra: []string{"i32 0"}})
		}
	}
	inst("javax/security/auth/login/AppConfigurationEntry$LoginModuleControlFlag", "toString", "()Ljava/lang/String;", "jc_security_loginflag_str", "i64")
	// enum methods inherited by the builtin enum
	for _, m := range [][2]string{{"name", "()Ljava/lang/String;"}, {"toString", "()Ljava/lang/String;"}} {
		if m[0] == "toString" {
			continue
		}
		add("javax/security/auth/login/AppConfigurationEntry$LoginModuleControlFlag", m[0], m[1], &Intrinsic{Sym: "jc_enum_name", Ret: "i64", Params: []string{"i64"}, Instance: true})
	}
	add("javax/security/auth/login/AppConfigurationEntry$LoginModuleControlFlag", "ordinal", "()I", &Intrinsic{Sym: "jc_enum_ordinal", Ret: "i32", Params: []string{"i64"}, Instance: true})

	add("javax/security/auth/login/LoginContext", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_login_init_name", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("javax/security/auth/login/LoginContext", "<init>", "(Ljava/lang/String;Ljavax/security/auth/Subject;)V", &Intrinsic{Sym: "jc_login_init_subject", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("javax/security/auth/login/LoginContext", "<init>", "(Ljava/lang/String;Ljavax/security/auth/callback/CallbackHandler;)V", &Intrinsic{Sym: "jc_login_init_handler", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("javax/security/auth/login/LoginContext", "<init>", "(Ljava/lang/String;Ljavax/security/auth/Subject;Ljavax/security/auth/callback/CallbackHandler;)V", &Intrinsic{Sym: "jc_login_init_subject_handler", Ret: "void", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true})
	add("javax/security/auth/login/LoginContext", "<init>", "(Ljava/lang/String;Ljavax/security/auth/Subject;Ljavax/security/auth/callback/CallbackHandler;Ljavax/security/auth/login/Configuration;)V", &Intrinsic{Sym: "jc_login_init_subject_handler_config", Ret: "void", Params: []string{"i64", "i64", "i64", "i64", "i64"}, Instance: true})
	add("javax/security/auth/login/LoginContext", "<init>", "(Ljava/lang/String;Ljavax/security/auth/Subject;Ljavax/security/auth/callback/CallbackHandler;Ljavax/security/auth/login/Configuration;Ljava/security/AccessControlContext;)V", &Intrinsic{Sym: "jc_login_init_full", Ret: "void", Params: []string{"i64", "i64", "i64", "i64", "i64", "i64"}, Instance: true})
	inst("javax/security/auth/login/LoginContext", "login", "()V", "jc_login_login", "void")
	inst("javax/security/auth/login/LoginContext", "logout", "()V", "jc_login_logout", "void")
	inst("javax/security/auth/login/LoginContext", "getSubject", "()Ljavax/security/auth/Subject;", "jc_login_getSubject", "i64")
	inst("javax/security/auth/login/LoginContext", "getPrincipals", "()Ljava/util/Set;", "jc_login_getPrincipals", "i64")
	inst("javax/security/auth/login/LoginContext", "invoke", "(Ljava/security/PrivilegedAction;)Ljava/lang/Object;", "jc_login_invoke", "i64", "i64")
	inst("javax/security/auth/login/LoginContext", "invoke", "(Ljava/security/PrivilegedExceptionAction;)Ljava/lang/Object;", "jc_login_invoke", "i64", "i64")

	// SASL
	stat("javax/security/sasl/Sasl", "createSaslClient", "([Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/util/Map;Ljavax/security/auth/callback/CallbackHandler;)Ljavax/security/sasl/SaslClient;", "jc_sasl_createClient", "i64", "i64", "i64", "i64", "i64", "i64", "i64")
	stat("javax/security/sasl/Sasl", "createSaslServer", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/util/Map;Ljavax/security/auth/callback/CallbackHandler;)Ljavax/security/sasl/SaslServer;", "jc_sasl_createServer", "i64", "i64", "i64", "i64", "i64", "i64")
	stat("javax/security/sasl/Sasl", "getQopNames", "()[Ljava/lang/String;", "jc_sasl_qop_names", "i64")
	stat("javax/security/sasl/Sasl", "getSaslClientFactories", "()Ljava/util/Enumeration;", "jc_sasl_client_factories", "i64")
	stat("javax/security/sasl/Sasl", "getSaslServerFactories", "()Ljava/util/Enumeration;", "jc_sasl_server_factories", "i64")
	// SaslClient / SaslServer interface methods dispatch to compiled custom impls or C impl.
	for _, m := range []struct {
		name, desc, sym, ret string
		params               []string
	}{
		{"hasInitialResponse", "()Z", "jc_sasl_client_hasInitialResponse", "i32", nil},
		{"evaluateChallenge", "([B)[B", "jc_sasl_client_evaluateChallenge", "i64", []string{"i64"}},
		{"isComplete", "()Z", "jc_sasl_client_isComplete", "i32", nil},
		{"getMechanismName", "()Ljava/lang/String;", "jc_sasl_client_getMechanismName", "i64", nil},
		{"getNegotiatedProperty", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_sasl_client_getNegotiatedProperty", "i64", []string{"i64"}},
		{"unwrap", "([BII)[B", "jc_sasl_client_unwrap", "i64", []string{"i64", "i32", "i32"}},
		{"wrap", "([BII)[B", "jc_sasl_client_wrap", "i64", []string{"i64", "i32", "i32"}},
		{"dispose", "()V", "jc_sasl_client_dispose", "void", nil},
	} {
		add("javax/security/sasl/SaslClient", m.name, m.desc, &Intrinsic{Sym: m.sym, Ret: m.ret, Params: append([]string{"i64"}, m.params...), Instance: true})
	}
	for _, m := range []struct {
		name, desc, sym, ret string
		params               []string
	}{
		{"evaluateResponse", "([B)[B", "jc_sasl_server_evaluateResponse", "i64", []string{"i64"}},
		{"isComplete", "()Z", "jc_sasl_server_isComplete", "i32", nil},
		{"getAuthorizationID", "()Ljava/lang/String;", "jc_sasl_server_getAuthorizationID", "i64", nil},
		{"getMechanismName", "()Ljava/lang/String;", "jc_sasl_server_getMechanismName", "i64", nil},
		{"getNegotiatedProperty", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_sasl_server_getNegotiatedProperty", "i64", []string{"i64"}},
		{"unwrap", "([BII)[B", "jc_sasl_server_unwrap", "i64", []string{"i64", "i32", "i32"}},
		{"wrap", "([BII)[B", "jc_sasl_server_wrap", "i64", []string{"i64", "i32", "i32"}},
		{"dispose", "()V", "jc_sasl_server_dispose", "void", nil},
	} {
		add("javax/security/sasl/SaslServer", m.name, m.desc, &Intrinsic{Sym: m.sym, Ret: m.ret, Params: append([]string{"i64"}, m.params...), Instance: true})
	}
	add("javax/security/sasl/AuthorizeCallback", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", &Intrinsic{Sym: "jc_sasl_authorizecb_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	inst("javax/security/sasl/AuthorizeCallback", "getAuthenticationID", "()Ljava/lang/String;", "jc_sasl_authorizecb_getAuthn", "i64")
	inst("javax/security/sasl/AuthorizeCallback", "getAuthorizationID", "()Ljava/lang/String;", "jc_sasl_authorizecb_getAuthz", "i64")
	inst("javax/security/sasl/AuthorizeCallback", "setAuthorized", "(Z)V", "jc_sasl_authorizecb_setAuthorized", "void", "i32")
	inst("javax/security/sasl/AuthorizeCallback", "isAuthorized", "()Z", "jc_sasl_authorizecb_isAuthorized", "i32")
	inst("javax/security/sasl/AuthorizeCallback", "setAuthorizedID", "(Ljava/lang/String;)V", "jc_sasl_authorizecb_setAuthorizedID", "void", "i64")
	inst("javax/security/sasl/AuthorizeCallback", "getAuthorizedID", "()Ljava/lang/String;", "jc_sasl_authorizecb_getAuthorizedID", "i64")
	add("javax/security/sasl/RealmCallback", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_callback_textinput_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Extra: []string{"i64 0"}, Instance: true})
	add("javax/security/sasl/RealmCallback", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", &Intrinsic{Sym: "jc_callback_textinput_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("javax/security/sasl/RealmChoiceCallback", "<init>", "(Ljava/lang/String;[Ljava/lang/String;IZ)V", &Intrinsic{Sym: "jc_callback_choice_init", Ret: "void", Params: []string{"i64", "i64", "i64", "i32", "i32"}, Instance: true})
	add("javax/security/sasl/SaslClientFactory", "createSaslClient", "([Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/util/Map;Ljavax/security/auth/callback/CallbackHandler;)Ljavax/security/sasl/SaslClient;", &Intrinsic{Sym: "jc_sasl_factory_createClient", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64", "i64", "i64", "i64"}, Instance: true})
	add("javax/security/sasl/SaslClientFactory", "getMechanismNames", "(Ljava/util/Map;)[Ljava/lang/String;", &Intrinsic{Sym: "jc_sasl_factory_mechanisms", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("javax/security/sasl/SaslServerFactory", "createSaslServer", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/util/Map;Ljavax/security/auth/callback/CallbackHandler;)Ljavax/security/sasl/SaslServer;", &Intrinsic{Sym: "jc_sasl_factory_createServer", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64", "i64", "i64"}, Instance: true})
	add("javax/security/sasl/SaslServerFactory", "getMechanismNames", "(Ljava/util/Map;)[Ljava/lang/String;", &Intrinsic{Sym: "jc_sasl_factory_server_mechanisms", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})

	// Kerberos
	add("javax/security/auth/kerberos/KerberosPrincipal", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_krb_principal_init", Ret: "void", Params: []string{"i64", "i64", "i32"}, Extra: []string{"i32 1"}, Instance: true})
	add("javax/security/auth/kerberos/KerberosPrincipal", "<init>", "(Ljava/lang/String;I)V", &Intrinsic{Sym: "jc_krb_principal_init", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true})
	inst("javax/security/auth/kerberos/KerberosPrincipal", "getName", "()Ljava/lang/String;", "jc_krb_principal_getName", "i64")
	inst("javax/security/auth/kerberos/KerberosPrincipal", "getRealm", "()Ljava/lang/String;", "jc_krb_principal_getRealm", "i64")
	inst("javax/security/auth/kerberos/KerberosPrincipal", "getNameType", "()I", "jc_krb_principal_getNameType", "i32")
	inst("javax/security/auth/kerberos/KerberosPrincipal", "equals", "(Ljava/lang/Object;)Z", "jc_krb_principal_equals", "i32", "i64")
	inst("javax/security/auth/kerberos/KerberosPrincipal", "hashCode", "()I", "jc_krb_principal_hashCode", "i32")
	inst("javax/security/auth/kerberos/KerberosPrincipal", "toString", "()Ljava/lang/String;", "jc_krb_principal_toString", "i64")
	add("javax/security/auth/kerberos/KerberosKey", "<init>", "(Ljavax/security/auth/kerberos/KerberosPrincipal;[CLjava/lang/String;)V", &Intrinsic{Sym: "jc_krb_key_init_pass", Ret: "void", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true})
	add("javax/security/auth/kerberos/KerberosKey", "<init>", "(Ljavax/security/auth/kerberos/KerberosPrincipal;[BII)V", &Intrinsic{Sym: "jc_krb_key_init_raw", Ret: "void", Params: []string{"i64", "i64", "i64", "i32", "i32"}, Instance: true})
	inst("javax/security/auth/kerberos/KerberosKey", "getAlgorithm", "()Ljava/lang/String;", "jc_krb_key_getAlgorithm", "i64")
	inst("javax/security/auth/kerberos/KerberosKey", "getFormat", "()Ljava/lang/String;", "jc_krb_key_getFormat", "i64")
	inst("javax/security/auth/kerberos/KerberosKey", "getEncoded", "()[B", "jc_krb_key_getEncoded", "i64")
	inst("javax/security/auth/kerberos/KerberosKey", "getKeyType", "()I", "jc_krb_key_getKeyType", "i32")
	inst("javax/security/auth/kerberos/KerberosKey", "getVersionNumber", "()I", "jc_krb_key_getVersion", "i32")
	inst("javax/security/auth/kerberos/KerberosKey", "getPrincipal", "()Ljavax/security/auth/kerberos/KerberosPrincipal;", "jc_krb_key_getPrincipal", "i64")
	inst("javax/security/auth/kerberos/KerberosKey", "destroy", "()V", "jc_krb_key_destroy", "void")
	inst("javax/security/auth/kerberos/KerberosKey", "isDestroyed", "()Z", "jc_krb_key_isDestroyed", "i32")
	inst("javax/security/auth/kerberos/KerberosKey", "toString", "()Ljava/lang/String;", "jc_krb_key_toString", "i64")
	add("javax/security/auth/kerberos/KerberosTicket", "<init>", "([BLjavax/security/auth/kerberos/KerberosPrincipal;Ljavax/security/auth/kerberos/KerberosPrincipal;[BI[ZLjava/util/Date;Ljava/util/Date;Ljava/util/Date;Ljava/util/Date;[Ljava/net/InetAddress;)V", &Intrinsic{Sym: "jc_krb_ticket_init", Ret: "void", Params: []string{"i64", "i64", "i64", "i64", "i64", "i32", "i64", "i64", "i64", "i64", "i64", "i64"}, Instance: true})
	inst("javax/security/auth/kerberos/KerberosTicket", "getClient", "()Ljavax/security/auth/kerberos/KerberosPrincipal;", "jc_krb_ticket_getClient", "i64")
	inst("javax/security/auth/kerberos/KerberosTicket", "getServer", "()Ljavax/security/auth/kerberos/KerberosPrincipal;", "jc_krb_ticket_getServer", "i64")
	inst("javax/security/auth/kerberos/KerberosTicket", "getSessionKey", "()Ljavax/crypto/SecretKey;", "jc_krb_ticket_getSessionKey", "i64")
	inst("javax/security/auth/kerberos/KerberosTicket", "getSessionKeyType", "()I", "jc_krb_ticket_getSessionKeyType", "i32")
	inst("javax/security/auth/kerberos/KerberosTicket", "isInitial", "()Z", "jc_krb_ticket_isInitial", "i32")
	inst("javax/security/auth/kerberos/KerberosTicket", "isValid", "()Z", "jc_krb_ticket_isValid", "i32")
	inst("javax/security/auth/kerberos/KerberosTicket", "isDestroyed", "()Z", "jc_krb_ticket_isDestroyed", "i32")
	inst("javax/security/auth/kerberos/KerberosTicket", "destroy", "()V", "jc_krb_ticket_destroy", "void")
	inst("javax/security/auth/kerberos/KerberosTicket", "refresh", "()V", "jc_krb_ticket_refresh", "void")
	inst("javax/security/auth/kerberos/KerberosTicket", "isCurrent", "()Z", "jc_krb_ticket_isCurrent", "i32")
	inst("javax/security/auth/kerberos/KerberosTicket", "getFlags", "()[Z", "jc_krb_ticket_getFlags", "i64")
	inst("javax/security/auth/kerberos/KerberosTicket", "getAuthTime", "()Ljava/util/Date;", "jc_krb_ticket_getAuthTime", "i64")
	inst("javax/security/auth/kerberos/KerberosTicket", "getStartTime", "()Ljava/util/Date;", "jc_krb_ticket_getStartTime", "i64")
	inst("javax/security/auth/kerberos/KerberosTicket", "getEndTime", "()Ljava/util/Date;", "jc_krb_ticket_getEndTime", "i64")
	inst("javax/security/auth/kerberos/KerberosTicket", "getRenewTill", "()Ljava/util/Date;", "jc_krb_ticket_getRenewTill", "i64")
	inst("javax/security/auth/kerberos/KerberosTicket", "getClientAddresses", "()[Ljava/net/InetAddress;", "jc_krb_ticket_getClientAddresses", "i64")
	inst("javax/security/auth/kerberos/KerberosTicket", "getEncoded", "()[B", "jc_krb_ticket_getEncoded", "i64")
	inst("javax/security/auth/kerberos/KerberosTicket", "toString", "()Ljava/lang/String;", "jc_krb_ticket_toString", "i64")
	stat("javax/security/auth/kerberos/KeyTab", "getInstance", "()Ljavax/security/auth/kerberos/KeyTab;", "jc_krb_keytab_getInstance", "i64")
	stat("javax/security/auth/kerberos/KeyTab", "getInstance", "(Ljava/io/File;)Ljavax/security/auth/kerberos/KeyTab;", "jc_krb_keytab_getInstance_file", "i64", "i64")
	inst("javax/security/auth/kerberos/KeyTab", "exists", "()Z", "jc_krb_keytab_exists", "i32")
	inst("javax/security/auth/kerberos/KeyTab", "getKeys", "(Ljavax/security/auth/kerberos/KerberosPrincipal;)[Ljavax/security/auth/kerberos/KerberosKey;", "jc_krb_keytab_getKeys", "i64", "i64")
	inst("javax/security/auth/kerberos/KeyTab", "getPrincipals", "()Ljava/util/Set;", "jc_krb_keytab_getPrincipals", "i64")
	inst("javax/security/auth/kerberos/KeyTab", "deleteEntry", "(Ljavax/security/auth/kerberos/KerberosPrincipal;)Z", "jc_krb_keytab_deleteEntry", "i32", "i64")
	inst("javax/security/auth/kerberos/KeyTab", "toString", "()Ljava/lang/String;", "jc_krb_keytab_toString", "i64")

	// GSS
	add("org/ietf/jgss/Oid", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_gss_oid_init_str", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("org/ietf/jgss/Oid", "<init>", "([B)V", &Intrinsic{Sym: "jc_gss_oid_init_der", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	inst("org/ietf/jgss/Oid", "toString", "()Ljava/lang/String;", "jc_gss_oid_toString", "i64")
	inst("org/ietf/jgss/Oid", "getDER", "()[B", "jc_gss_oid_getDER", "i64")
	inst("org/ietf/jgss/Oid", "equals", "(Ljava/lang/Object;)Z", "jc_gss_oid_equals", "i32", "i64")
	inst("org/ietf/jgss/Oid", "hashCode", "()I", "jc_gss_oid_hashCode", "i32")
	add("org/ietf/jgss/Oid", "<init>", "(Ljava/io/InputStream;)V", &Intrinsic{Sym: "jc_gss_oid_init_stream", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	inst("org/ietf/jgss/Oid", "containedIn", "([Lorg/ietf/jgss/Oid;)Z", "jc_gss_oid_containedIn", "i32", "i64")
	add("org/ietf/jgss/GSSException", "<init>", "(I)V", &Intrinsic{Sym: "jc_gss_exc_init1", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("org/ietf/jgss/GSSException", "<init>", "(IILjava/lang/String;)V", &Intrinsic{Sym: "jc_gss_exc_init", Ret: "void", Params: []string{"i64", "i32", "i32", "i64"}, Instance: true})
	inst("org/ietf/jgss/GSSException", "getMajor", "()I", "jc_gss_exc_getMajor", "i32")
	inst("org/ietf/jgss/GSSException", "getMinor", "()I", "jc_gss_exc_getMinor", "i32")
	inst("org/ietf/jgss/GSSException", "getMessage", "()Ljava/lang/String;", "jc_throwable_getMessage", "i64")
	inst("org/ietf/jgss/GSSException", "getMajorString", "()Ljava/lang/String;", "jc_gss_exc_getMajorString", "i64")
	inst("org/ietf/jgss/GSSException", "getMinorString", "()Ljava/lang/String;", "jc_gss_exc_getMinorString", "i64")
	add("org/ietf/jgss/MessageProp", "<init>", "(Z)V", &Intrinsic{Sym: "jc_gss_msgprop_init", Ret: "void", Params: []string{"i64", "i32", "i32"}, Extra: []string{"i32 0"}, Instance: true})
	add("org/ietf/jgss/MessageProp", "<init>", "(IZ)V", &Intrinsic{Sym: "jc_gss_msgprop_init", Ret: "void", Params: []string{"i64", "i32", "i32"}, Instance: true})
	inst("org/ietf/jgss/MessageProp", "getQOP", "()I", "jc_gss_msgprop_getQOP", "i32")
	inst("org/ietf/jgss/MessageProp", "getPrivacy", "()Z", "jc_gss_msgprop_getPrivacy", "i32")
	inst("org/ietf/jgss/MessageProp", "setQOP", "(I)V", "jc_gss_msgprop_setQOP", "void", "i32")
	inst("org/ietf/jgss/MessageProp", "setPrivacy", "(Z)V", "jc_gss_msgprop_setPrivacy", "void", "i32")
	inst("org/ietf/jgss/MessageProp", "isDuplicateToken", "()Z", "jc_gss_msgprop_isDuplicate", "i32")
	inst("org/ietf/jgss/MessageProp", "isOldToken", "()Z", "jc_gss_msgprop_isOld", "i32")
	inst("org/ietf/jgss/MessageProp", "isUnseqToken", "()Z", "jc_gss_msgprop_isUnseq", "i32")
	inst("org/ietf/jgss/MessageProp", "isGapToken", "()Z", "jc_gss_msgprop_isGap", "i32")
	inst("org/ietf/jgss/MessageProp", "getMinorStatus", "()I", "jc_gss_msgprop_getMinorStatus", "i32")
	inst("org/ietf/jgss/MessageProp", "getMinorString", "()Ljava/lang/String;", "jc_gss_msgprop_getMinorString", "i64")
	inst("org/ietf/jgss/MessageProp", "setSupplementaryStates", "(ZZZZILjava/lang/String;)V", "jc_gss_msgprop_setSupplementary", "void", "i32", "i32", "i32", "i32", "i32", "i64")
	add("org/ietf/jgss/ChannelBinding", "<init>", "(Ljava/net/InetAddress;Ljava/net/InetAddress;[B)V", &Intrinsic{Sym: "jc_gss_channelbinding_init", Ret: "void", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true})
	add("org/ietf/jgss/ChannelBinding", "<init>", "([B)V", &Intrinsic{Sym: "jc_gss_channelbinding_init_bytes", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	inst("org/ietf/jgss/ChannelBinding", "getInitiatorAddress", "()Ljava/net/InetAddress;", "jc_gss_cb_getInitiator", "i64")
	inst("org/ietf/jgss/ChannelBinding", "getAcceptorAddress", "()Ljava/net/InetAddress;", "jc_gss_cb_getAcceptor", "i64")
	inst("org/ietf/jgss/ChannelBinding", "getApplicationData", "()[B", "jc_gss_cb_getData", "i64")
	inst("org/ietf/jgss/ChannelBinding", "equals", "(Ljava/lang/Object;)Z", "jc_gss_cb_equals", "i32", "i64")
	inst("org/ietf/jgss/ChannelBinding", "hashCode", "()I", "jc_gss_cb_hashCode", "i32")
	stat("org/ietf/jgss/GSSManager", "getInstance", "()Lorg/ietf/jgss/GSSManager;", "jc_gss_manager_getInstance", "i64")
	inst("org/ietf/jgss/GSSManager", "createName", "(Ljava/lang/String;Lorg/ietf/jgss/Oid;)Lorg/ietf/jgss/GSSName;", "jc_gss_manager_createName", "i64", "i64", "i64")
	inst("org/ietf/jgss/GSSManager", "createName", "(Ljava/lang/String;Lorg/ietf/jgss/Oid;Lorg/ietf/jgss/Oid;)Lorg/ietf/jgss/GSSName;", "jc_gss_manager_createName3", "i64", "i64", "i64", "i64")
	inst("org/ietf/jgss/GSSManager", "createContext", "(Lorg/ietf/jgss/GSSName;Lorg/ietf/jgss/Oid;Lorg/ietf/jgss/GSSCredential;I)Lorg/ietf/jgss/GSSContext;", "jc_gss_manager_createContext", "i64", "i64", "i64", "i64", "i32")
	inst("org/ietf/jgss/GSSManager", "createCredential", "(I)Lorg/ietf/jgss/GSSCredential;", "jc_gss_manager_createCredential1", "i64", "i32")
	inst("org/ietf/jgss/GSSManager", "createCredential", "(Lorg/ietf/jgss/GSSName;ILorg/ietf/jgss/Oid;I)Lorg/ietf/jgss/GSSCredential;", "jc_gss_manager_createCredential", "i64", "i64", "i32", "i64", "i32")
	inst("org/ietf/jgss/GSSManager", "createCredential", "(Lorg/ietf/jgss/GSSName;I[Lorg/ietf/jgss/Oid;I)Lorg/ietf/jgss/GSSCredential;", "jc_gss_manager_createCredential_arr", "i64", "i64", "i32", "i64", "i32")
	inst("org/ietf/jgss/GSSManager", "getMechs", "()[Lorg/ietf/jgss/Oid;", "jc_gss_manager_getMechs", "i64")
	inst("org/ietf/jgss/GSSManager", "getMechsForName", "(Lorg/ietf/jgss/Oid;)[Lorg/ietf/jgss/Oid;", "jc_gss_manager_getMechsForName", "i64", "i64")
	inst("org/ietf/jgss/GSSManager", "getNamesForMech", "(Lorg/ietf/jgss/Oid;)[Lorg/ietf/jgss/Oid;", "jc_gss_manager_getNamesForMech", "i64", "i64")
	inst("org/ietf/jgss/GSSManager", "createName", "([BLorg/ietf/jgss/Oid;)Lorg/ietf/jgss/GSSName;", "jc_gss_manager_createName_bytes", "i64", "i64", "i64")
	inst("org/ietf/jgss/GSSManager", "createName", "([BLorg/ietf/jgss/Oid;Lorg/ietf/jgss/Oid;)Lorg/ietf/jgss/GSSName;", "jc_gss_manager_createName_bytes3", "i64", "i64", "i64", "i64")
	inst("org/ietf/jgss/GSSManager", "createContext", "(Lorg/ietf/jgss/GSSCredential;)Lorg/ietf/jgss/GSSContext;", "jc_gss_manager_createContext_accept", "i64", "i64")
	inst("org/ietf/jgss/GSSManager", "createContext", "([B)Lorg/ietf/jgss/GSSContext;", "jc_gss_manager_createContext_import", "i64", "i64")
	inst("org/ietf/jgss/GSSManager", "addProviderAtFront", "(Ljava/security/Provider;Lorg/ietf/jgss/Oid;)V", "jc_gss_manager_addProvider", "void", "i64", "i64")
	inst("org/ietf/jgss/GSSManager", "addProviderAtEnd", "(Ljava/security/Provider;Lorg/ietf/jgss/Oid;)V", "jc_gss_manager_addProvider", "void", "i64", "i64")
	inst("jc/GssNameImpl", "equals", "(Ljava/lang/Object;)Z", "jc_gss_name_equals", "i32", "i64")
	inst("jc/GssNameImpl", "equals", "(Lorg/ietf/jgss/GSSName;)Z", "jc_gss_name_equals", "i32", "i64")
	inst("jc/GssNameImpl", "hashCode", "()I", "jc_gss_name_hashCode", "i32")
	inst("jc/GssNameImpl", "toString", "()Ljava/lang/String;", "jc_gss_name_toString", "i64")
	inst("jc/GssNameImpl", "getStringNameType", "()Lorg/ietf/jgss/Oid;", "jc_gss_name_getStringNameType", "i64")
	inst("jc/GssNameImpl", "isAnonymous", "()Z", "jc_gss_name_isAnonymous", "i32")
	inst("jc/GssNameImpl", "isMN", "()Z", "jc_gss_name_isMN", "i32")
	inst("jc/GssNameImpl", "export", "()[B", "jc_gss_name_export", "i64")
	inst("jc/GssNameImpl", "canonicalize", "(Lorg/ietf/jgss/Oid;)Lorg/ietf/jgss/GSSName;", "jc_gss_name_canonicalize", "i64", "i64")
	inst("org/ietf/jgss/GSSException", "setMinor", "(ILjava/lang/String;)V", "jc_gss_exc_setMinor", "void", "i32", "i64")
	inst("org/ietf/jgss/GSSException", "toString", "()Ljava/lang/String;", "jc_gss_exc_toString", "i64")
	inst("jc/GssContextImpl", "initSecContext", "([BII)[B", "jc_gss_ctx_initSecContext", "i64", "i64", "i32", "i32")
	inst("jc/GssContextImpl", "acceptSecContext", "([BII)[B", "jc_gss_ctx_acceptSecContext", "i64", "i64", "i32", "i32")
	inst("jc/GssContextImpl", "isEstablished", "()Z", "jc_gss_ctx_isEstablished", "i32")
	inst("jc/GssContextImpl", "dispose", "()V", "jc_gss_ctx_dispose", "void")
	inst("jc/GssContextImpl", "getSrcName", "()Lorg/ietf/jgss/GSSName;", "jc_gss_ctx_getSrcName", "i64")
	inst("jc/GssContextImpl", "getTargName", "()Lorg/ietf/jgss/GSSName;", "jc_gss_ctx_getTargName", "i64")
	inst("jc/GssContextImpl", "getMech", "()Lorg/ietf/jgss/Oid;", "jc_gss_ctx_getMech", "i64")
	inst("jc/GssContextImpl", "getIntegState", "()Z", "jc_gss_ctx_getIntegState", "i32")
	inst("jc/GssContextImpl", "getWrapSizeLimit", "(III)I", "jc_gss_ctx_getWrapSizeLimit", "i32", "i32", "i32", "i32")
	inst("jc/GssContextImpl", "isInitiator", "()Z", "jc_gss_ctx_isInitiator", "i32")
	inst("jc/GssContextImpl", "isTransferable", "()Z", "jc_gss_ctx_isTransferable", "i32")
	inst("jc/GssContextImpl", "isProtReady", "()Z", "jc_gss_ctx_isProtReady", "i32")
	inst("jc/GssContextImpl", "getLifetime", "()I", "jc_gss_ctx_getLifetime", "i32")
	inst("jc/GssContextImpl", "requestLifetime", "(I)V", "jc_gss_ctx_request_lifetime", "void", "i32")
	inst("jc/GssContextImpl", "setChannelBinding", "(Lorg/ietf/jgss/ChannelBinding;)V", "jc_gss_ctx_setChannelBinding", "void", "i64")
	inst("jc/GssContextImpl", "getMIC", "([BIILorg/ietf/jgss/MessageProp;)[B", "jc_gss_ctx_getMIC", "i64", "i64", "i32", "i32", "i64")
	inst("jc/GssContextImpl", "verifyMIC", "([BII[BIILorg/ietf/jgss/MessageProp;)V", "jc_gss_ctx_verifyMIC", "void", "i64", "i32", "i32", "i64", "i32", "i32", "i64")
	inst("jc/GssContextImpl", "export", "()[B", "jc_gss_ctx_export", "i64")
	inst("jc/GssContextImpl", "getConfState", "()Z", "jc_gss_ctx_getConfState", "i32")
	inst("jc/GssContextImpl", "requestConf", "(Z)V", "jc_gss_ctx_request_conf", "void", "i32")
	inst("jc/GssContextImpl", "requestInteg", "(Z)V", "jc_gss_ctx_request_integ", "void", "i32")
	inst("jc/GssContextImpl", "requestMutualAuth", "(Z)V", "jc_gss_ctx_request_mutual", "void", "i32")
	inst("jc/GssContextImpl", "requestReplayDet", "(Z)V", "jc_gss_ctx_request_replay", "void", "i32")
	inst("jc/GssContextImpl", "requestSequenceDet", "(Z)V", "jc_gss_ctx_request_sequence", "void", "i32")
	inst("jc/GssContextImpl", "requestCredDeleg", "(Z)V", "jc_gss_ctx_request_deleg", "void", "i32")
	inst("jc/GssContextImpl", "requestAnonymity", "(Z)V", "jc_gss_ctx_request_anon", "void", "i32")
	inst("jc/GssContextImpl", "requestDelegPolicy", "(Z)V", "jc_gss_ctx_request_deleg_policy", "void", "i32")
	inst("jc/GssContextImpl", "getDelegPolicyState", "()Z", "jc_gss_ctx_getDelegPolicyState", "i32")
	inst("jc/GssContextImpl", "inquireSecContext", "(Lcom/sun/security/jgss/InquireType;)Ljava/lang/Object;", "jc_gss_ctx_inquireSecContext", "i64", "i64")
	inst("jc/GssContextImpl", "initSecContext", "(Ljava/io/InputStream;Ljava/io/OutputStream;)I", "jc_gss_ctx_initSecContext_stream", "i32", "i64", "i64")
	inst("jc/GssContextImpl", "acceptSecContext", "(Ljava/io/InputStream;Ljava/io/OutputStream;)V", "jc_gss_ctx_acceptSecContext_stream", "void", "i64", "i64")
	inst("jc/GssContextImpl", "wrap", "(Ljava/io/InputStream;Ljava/io/OutputStream;Lorg/ietf/jgss/MessageProp;)V", "jc_gss_ctx_wrap_stream", "void", "i64", "i64", "i64")
	inst("jc/GssContextImpl", "unwrap", "(Ljava/io/InputStream;Ljava/io/OutputStream;Lorg/ietf/jgss/MessageProp;)V", "jc_gss_ctx_unwrap_stream", "void", "i64", "i64", "i64")
	inst("jc/GssContextImpl", "getMIC", "(Ljava/io/InputStream;Ljava/io/OutputStream;Lorg/ietf/jgss/MessageProp;)V", "jc_gss_ctx_getMIC_stream", "void", "i64", "i64", "i64")
	inst("jc/GssContextImpl", "verifyMIC", "(Ljava/io/InputStream;Ljava/io/InputStream;Lorg/ietf/jgss/MessageProp;)V", "jc_gss_ctx_verifyMIC_stream", "void", "i64", "i64", "i64")
	inst("jc/GssContextImpl", "getCredDelegState", "()Z", "jc_gss_ctx_getCredDelegState", "i32")
	inst("jc/GssContextImpl", "getMutualAuthState", "()Z", "jc_gss_ctx_getMutualAuthState", "i32")
	inst("jc/GssContextImpl", "getReplayDetState", "()Z", "jc_gss_ctx_getReplayDetState", "i32")
	inst("jc/GssContextImpl", "getSequenceDetState", "()Z", "jc_gss_ctx_getSequenceDetState", "i32")
	inst("jc/GssContextImpl", "getAnonymityState", "()Z", "jc_gss_ctx_getAnonymityState", "i32")
	inst("jc/GssContextImpl", "getDelegCred", "()Lorg/ietf/jgss/GSSCredential;", "jc_gss_ctx_getDelegCred", "i64")
	inst("jc/GssContextImpl", "getInitiatorSubkey", "()Lorg/ietf/jgss/Oid;", "jc_gss_ctx_getNull", "i64")
	inst("jc/GssContextImpl", "getAcceptorSubkey", "()Lorg/ietf/jgss/Oid;", "jc_gss_ctx_getNull", "i64")
	inst("jc/GssContextImpl", "wrap", "([BIILorg/ietf/jgss/MessageProp;)[B", "jc_gss_ctx_wrap", "i64", "i64", "i32", "i32", "i64")
	inst("jc/GssContextImpl", "unwrap", "([BIILorg/ietf/jgss/MessageProp;)[B", "jc_gss_ctx_unwrap", "i64", "i64", "i32", "i32", "i64")
	inst("jc/GssCredentialImpl", "dispose", "()V", "jc_gss_cred_dispose", "void")
	inst("jc/GssCredentialImpl", "getName", "()Lorg/ietf/jgss/GSSName;", "jc_gss_cred_getName", "i64")
	inst("jc/GssCredentialImpl", "getName", "(Lorg/ietf/jgss/Oid;)Lorg/ietf/jgss/GSSName;", "jc_gss_cred_getName_mech", "i64", "i64")
	inst("jc/GssCredentialImpl", "getUsage", "()I", "jc_gss_cred_getUsage", "i32")
	inst("jc/GssCredentialImpl", "getUsage", "(Lorg/ietf/jgss/Oid;)I", "jc_gss_cred_getUsage_mech", "i32", "i64")
	inst("jc/GssCredentialImpl", "getMechs", "()[Lorg/ietf/jgss/Oid;", "jc_gss_cred_getMechs", "i64")
	inst("jc/GssCredentialImpl", "getMechanisms", "()Ljava/util/Enumeration;", "jc_gss_cred_getMechanisms", "i64")
	inst("jc/GssCredentialImpl", "getRemainingLifetime", "()I", "jc_gss_cred_getRemainingLifetime", "i32")
	inst("jc/GssCredentialImpl", "getRemainingInitLifetime", "(Lorg/ietf/jgss/Oid;)I", "jc_gss_cred_getRemainingInitLifetime", "i32", "i64")
	inst("jc/GssCredentialImpl", "getRemainingAcceptLifetime", "(Lorg/ietf/jgss/Oid;)I", "jc_gss_cred_getRemainingAcceptLifetime", "i32", "i64")
	inst("jc/GssCredentialImpl", "add", "(Lorg/ietf/jgss/GSSName;ILorg/ietf/jgss/Oid;II)V", "jc_gss_cred_add", "void", "i64", "i32", "i64", "i32", "i32")
	inst("jc/GssCredentialImpl", "equals", "(Ljava/lang/Object;)Z", "jc_gss_cred_equals", "i32", "i64")
	inst("jc/GssCredentialImpl", "hashCode", "()I", "jc_gss_cred_hashCode", "i32")
	inst("jc/GssCredentialImpl", "impersonate", "(Lorg/ietf/jgss/GSSName;)Lorg/ietf/jgss/GSSCredential;", "jc_gss_cred_impersonate", "i64", "i64")
	stat("com/sun/security/jgss/GSSUtil", "createSubject", "(Lorg/ietf/jgss/GSSName;Lorg/ietf/jgss/GSSCredential;)Ljavax/security/auth/Subject;", "jc_gss_util_createSubject", "i64", "i64", "i64")
	add("com/sun/security/jgss/AuthorizationDataEntry", "<init>", "(I[B)V", &Intrinsic{Sym: "jc_gss_authzdata_init", Ret: "void", Params: []string{"i64", "i32", "i64"}, Instance: true})
	inst("com/sun/security/jgss/AuthorizationDataEntry", "getType", "()I", "jc_gss_authzdata_getType", "i32")
	inst("com/sun/security/jgss/AuthorizationDataEntry", "getData", "()[B", "jc_gss_authzdata_getData", "i64")
	inst("com/sun/security/jgss/AuthorizationDataEntry", "toString", "()Ljava/lang/String;", "jc_gss_authzdata_toString", "i64")
	add("com/sun/security/jgss/InquireSecContextPermission", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_security_basicpermission_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Extra: []string{"i64 0"}, Instance: true})
	add("com/sun/security/jgss/InquireType", "values", "()[Lcom/sun/security/jgss/InquireType;", &Intrinsic{Sym: "jc_gss_inquire_values", Ret: "i64"})
	add("com/sun/security/jgss/InquireType", "valueOf", "(Ljava/lang/String;)Lcom/sun/security/jgss/InquireType;", &Intrinsic{Sym: "jc_gss_inquire_valueOf", Ret: "i64", Params: []string{"i64"}})
	for _, m := range [][2]string{{"name", "()Ljava/lang/String;"}, {"toString", "()Ljava/lang/String;"}} {
		inst("com/sun/security/jgss/InquireType", m[0], m[1], "jc_enum_name", "i64")
	}
	inst("com/sun/security/jgss/InquireType", "ordinal", "()I", "jc_enum_ordinal", "i32")
	inst("com/sun/security/jgss/InquireType", "compareTo", "(Ljava/lang/Enum;)I", "jc_enum_compareTo", "i32", "i64")

	// Static constants.
	loginFlags := []string{"REQUIRED", "REQUISITE", "SUFFICIENT", "OPTIONAL"}
	for i, nm := range loginFlags {
		staticKinds["javax/security/auth/login/AppConfigurationEntry$LoginModuleControlFlag."+nm] = "secenum_" + string(rune('0'+i))
	}
	// ConfirmationCallback / TextOutputCallback / GSS / Kerberos constants
	consts := map[string]map[string]string{
		"javax/security/auth/callback/TextOutputCallback": {"INFORMATION": "0", "WARNING": "1", "ERROR": "2"},
		"javax/security/auth/callback/ConfirmationCallback": {
			"YES_NO_OPTION": "0", "YES_NO_CANCEL_OPTION": "1", "OK_CANCEL_OPTION": "2",
			"YES": "0", "NO": "1", "CANCEL": "2", "OK": "3",
			"UNSPECIFIED_OPTION": "-1", "INFORMATION": "0", "WARNING": "1", "ERROR": "2",
		},
		"javax/security/auth/kerberos/KerberosPrincipal": {"KRB_NT_UNKNOWN": "0", "KRB_NT_PRINCIPAL": "1", "KRB_NT_SRV_INST": "2", "KRB_NT_SRV_HST": "3", "KRB_NT_SRV_XHST": "4", "KRB_NT_UID": "5", "KRB_NT_ENTERPRISE": "10"},
		"org/ietf/jgss/GSSException": {
			"BAD_BINDINGS": "1", "BAD_MECH": "2", "BAD_NAME": "3", "BAD_NAMETYPE": "4", "BAD_STATUS": "5",
			"BAD_MIC": "6", "CONTEXT_EXPIRED": "7", "CREDENTIALS_EXPIRED": "8", "DEFECTIVE_CREDENTIAL": "9",
			"DEFECTIVE_TOKEN": "10", "FAILURE": "11", "NO_CONTEXT": "12", "NO_CRED": "13", "BAD_QOP": "14",
			"UNAUTHORIZED": "15", "UNAVAILABLE": "16", "DUPLICATE_ELEMENT": "17", "NAME_NOT_MN": "18",
			"DUPLICATE_TOKEN": "19", "OLD_TOKEN": "20", "UNSEQ_TOKEN": "21", "GAP_TOKEN": "22",
		},
		"org/ietf/jgss/GSSCredential": {"DEFAULT_LIFETIME": "0", "INDEFINITE_LIFETIME": "2147483647", "INITIATE_AND_ACCEPT": "0", "INITIATE_ONLY": "1", "ACCEPT_ONLY": "2"},
		"org/ietf/jgss/GSSContext":    {"DEFAULT_LIFETIME": "0", "INDEFINITE_LIFETIME": "2147483647", "DEFAULT_QOP": "0"},
		"org/ietf/jgss/MessageProp":   {"DEFAULT_QOP": "0"},
	}
	for owner, kv := range consts {
		for name, val := range kv {
			staticKinds[owner+"."+name] = "lit_" + val
		}
	}
	saslStrs := map[string]string{
		"QOP": "auth", "STRENGTH": "strength", "SERVER_AUTH": "serverAuth",
		"BOUND_SERVER_NAME": "boundServerName", "MAX_BUFFER": "max_buffer",
		"RAW_SEND_SIZE": "rawSendSize", "REUSE": "reuse",
		"POLICY_NOPLAINTEXT": "noPlainText", "POLICY_NOACTIVE": "noActive",
		"POLICY_NODICTIONARY": "noDictionary", "POLICY_NOANONYMOUS": "noAnonymous",
		"POLICY_FORWARD_SECRECY": "forwardSecrecy", "POLICY_PASS_CREDENTIALS": "passCredentials",
		"CREDENTIALS": "credentials",
	}
	saslOrder := []string{"QOP", "STRENGTH", "SERVER_AUTH", "BOUND_SERVER_NAME", "MAX_BUFFER", "RAW_SEND_SIZE", "REUSE", "POLICY_NOPLAINTEXT", "POLICY_NOACTIVE", "POLICY_NODICTIONARY", "POLICY_NOANONYMOUS", "POLICY_FORWARD_SECRECY", "POLICY_PASS_CREDENTIALS", "CREDENTIALS"}
	for i, nm := range saslOrder {
		_ = saslStrs
		staticKinds["javax/security/sasl/Sasl."+nm] = fmt.Sprintf("secstr_%d", i)
	}
	staticKinds["org/ietf/jgss/GSSName.NT_USER_NAME"] = "gss_oid_0"
	staticKinds["org/ietf/jgss/GSSName.NT_HOSTBASED_SERVICE"] = "gss_oid_1"
	staticKinds["org/ietf/jgss/GSSName.NT_EXPORT_NAME"] = "gss_oid_2"
	staticKinds["org/ietf/jgss/GSSName.NT_MACHINE_UID_NAME"] = "gss_oid_3"
	staticKinds["org/ietf/jgss/GSSName.NT_STRING_UID_NAME"] = "gss_oid_4"
	staticKinds["org/ietf/jgss/GSSName.NT_ANONYMOUS"] = "gss_oid_5"
	for i, nm := range []string{"KRB5_GET_SESSION_KEY", "KRB5_GET_SESSION_KEY_EX", "KRB5_GET_TKT_FLAGS", "KRB5_GET_AUTHZ_DATA", "KRB5_GET_AUTHTIME", "KRB5_GET_KRB_CRED"} {
		staticKinds["com/sun/security/jgss/InquireType."+nm] = fmt.Sprintf("gssinq_%d", i)
	}
	// Mirror runtime GSS implementation methods onto their public interfaces so
	// invokeinterface calls reach the C implementation.
	aliases := map[string][]string{
		"jc/GssNameImpl":       {"org/ietf/jgss/GSSName"},
		"jc/GssContextImpl":    {"org/ietf/jgss/GSSContext", "com/sun/security/jgss/ExtendedGSSContext"},
		"jc/GssCredentialImpl": {"org/ietf/jgss/GSSCredential", "com/sun/security/jgss/ExtendedGSSCredential"},
	}
	var aliasAdds []struct {
		key string
		in  *Intrinsic
	}
	for key, in := range intrinsics {
		for from, targets := range aliases {
			if strings.HasPrefix(key, from+"|") {
				for _, to := range targets {
					copied := *in
					aliasAdds = append(aliasAdds, struct {
						key string
						in  *Intrinsic
					}{to + key[len(from):], &copied})
				}
			}
		}
	}
	for _, a := range aliasAdds {
		if _, exists := intrinsics[a.key]; !exists {
			intrinsics[a.key] = a.in
		}
	}
}

func securityRuntimeExtern(sym string) bool {
	for _, p := range []string{
		"jc_security_", "jc_sasl_", "jc_jaas_", "jc_login_", "jc_subject_",
		"jc_callback_", "jc_gss_", "jc_krb_", "jc_domain_", "jc_codesource_",
		"jc_codesigner_", "jc_permission", "jc_permcoll_", "jc_permissions_",
		"jc_policy_", "jc_access_", "jc_accesscontrolexception_", "jc_sm_",
		"jc_system_getSecurityManager", "jc_system_setSecurityManager",
		"jc_securitymanager_", "jc_security_sasl", "jc_ace_",
	} {
		if len(sym) >= len(p) && sym[:len(p)] == p {
			return true
		}
	}
	return false
}

func declareSecurityRuntime(m *llvm.Module) {
	seen := map[string]bool{}
	type externDecl struct {
		sym    string
		ret    string
		params []string
	}
	var decls []externDecl
	var keys []string
	for k := range intrinsics {
		keys = append(keys, k)
	}
	sort.Strings(keys)
	add := func(sym, ret string, params []string) {
		if sym == "" || seen[sym] || !securityRuntimeExtern(sym) {
			return
		}
		seen[sym] = true
		decls = append(decls, externDecl{sym, ret, params})
	}
	for _, k := range keys {
		in := intrinsics[k]
		if in == nil {
			continue
		}
		add(in.Sym, in.Ret, in.Params)
		add(in.VirtualSym, in.Ret, in.Params)
		add(in.Dispatch, in.Ret, in.Params)
	}
	for _, f := range []struct {
		name   string
		ret    string
		params []string
	}{
		{"jc_security_enum_const", "i64", []string{"i32"}},
		{"jc_security_enum_values", "i64", []string{"i32"}},
		{"jc_security_enum_valueOf", "i64", []string{"i64", "i32"}},
		{"jc_security_loginflag_str", "i64", []string{"i64"}},
		{"jc_security_str_const", "i64", []string{"i32"}},
		{"jc_throwable_noop", "void", []string{"i64"}},
		{"jc_gss_oid_const", "i64", []string{"i32"}},
		{"jc_gss_inquire_const", "i64", []string{"i32"}},
		{"jc_gss_inquire_values", "i64", nil},
		{"jc_gss_inquire_valueOf", "i64", []string{"i64"}},
	} {
		if _, ok := seen[f.name]; ok {
			continue
		}
		seen[f.name] = true
		decls = append(decls, externDecl{f.name, f.ret, f.params})
	}
	sort.Slice(decls, func(i, j int) bool { return decls[i].sym < decls[j].sym })
	for _, d := range decls {
		m.Extern(d.sym, d.ret, d.params, false)
	}
}
