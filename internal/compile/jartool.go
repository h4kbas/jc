package compile

// jdk.jartool (JarSigner) and KeyStore entry support. Native signing lives in
// runtime/jc_jartool.c and delegates to the host JDK jarsigner tool.

var jartoolReq = []string{
	"java/lang/Object", "java/lang/String", "java/lang/Class", "java/lang/Throwable",
	"java/lang/Exception", "java/lang/IllegalArgumentException", "java/lang/IllegalStateException",
	"java/lang/NullPointerException", "java/io/IOException", "java/io/OutputStream",
	"java/io/InputStream", "java/io/ByteArrayOutputStream", "java/net/URI",
	"java/security/PrivateKey", "java/security/KeyStore", "java/security/KeyStore$PrivateKeyEntry",
	"java/security/cert/Certificate", "java/security/cert/X509Certificate", "java/security/cert/CertPath",
	"java/util/List", "java/util/ArrayList", "java/util/Map", "java/util/HashMap",
	"java/util/zip/ZipFile", "java/util/function/BiConsumer", "java/lang/Throwable",
	"jdk/security/jarsigner/JarSigner", "jdk/security/jarsigner/JarSigner$Builder",
	"java/security/KeyStore$Entry", "java/security/KeyStore$PrivateKeyEntry",
	"java/security/KeyStore$PasswordProtection", "java/security/KeyStore$ProtectionParameter",
	"java/security/cert/CertPath",
	"[Ljava/security/cert/Certificate;", "[Ljava/security/cert/X509Certificate;",
}

func init() {
	for name, def := range map[string]builtinDef{
		"jdk/security/jarsigner/JarSigner": {
			Name: "jdk/security/jarsigner/JarSigner", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"sign", "(Ljava/util/zip/ZipFile;Ljava/io/OutputStream;)V"},
				{"getDigestAlgorithm", "()Ljava/lang/String;"},
				{"getSignatureAlgorithm", "()Ljava/lang/String;"},
				{"getTsa", "()Ljava/net/URI;"},
				{"getSignerName", "()Ljava/lang/String;"},
				{"getProperty", "(Ljava/lang/String;)Ljava/lang/String;"},
			},
		},
		"jdk/security/jarsigner/JarSigner$Builder": {
			Name: "jdk/security/jarsigner/JarSigner$Builder", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "(Ljava/security/KeyStore$PrivateKeyEntry;)V"},
				{"<init>", "(Ljava/security/PrivateKey;Ljava/security/cert/CertPath;)V"},
				{"digestAlgorithm", "(Ljava/lang/String;)Ljdk/security/jarsigner/JarSigner$Builder;"},
				{"digestAlgorithm", "(Ljava/lang/String;Ljava/security/Provider;)Ljdk/security/jarsigner/JarSigner$Builder;"},
				{"signatureAlgorithm", "(Ljava/lang/String;)Ljdk/security/jarsigner/JarSigner$Builder;"},
				{"signatureAlgorithm", "(Ljava/lang/String;Ljava/security/Provider;)Ljdk/security/jarsigner/JarSigner$Builder;"},
				{"tsa", "(Ljava/net/URI;)Ljdk/security/jarsigner/JarSigner$Builder;"},
				{"signerName", "(Ljava/lang/String;)Ljdk/security/jarsigner/JarSigner$Builder;"},
				{"eventHandler", "(Ljava/util/function/BiConsumer;)Ljdk/security/jarsigner/JarSigner$Builder;"},
				{"setProperty", "(Ljava/lang/String;Ljava/lang/String;)Ljdk/security/jarsigner/JarSigner$Builder;"},
				{"getDefaultDigestAlgorithm", "()Ljava/lang/String;"},
				{"getDefaultSignatureAlgorithm", "(Ljava/security/PrivateKey;)Ljava/lang/String;"},
				{"build", "()Ljdk/security/jarsigner/JarSigner;"},
			},
		},
		"java/security/KeyStore$Entry": {
			Name: "java/security/KeyStore$Entry", Super: "java/lang/Object", IsIface: true, Size: 8,
		},
		"java/security/KeyStore$PrivateKeyEntry": {
			Name: "java/security/KeyStore$PrivateKeyEntry", Super: "java/lang/Object", Size: 24,
			Methods: [][2]string{
				{"getPrivateKey", "()Ljava/security/PrivateKey;"},
				{"getCertificateChain", "()[Ljava/security/cert/Certificate;"},
				{"getCertificate", "()Ljava/security/cert/Certificate;"},
			},
		},
		"java/security/KeyStore$PasswordProtection": {
			Name: "java/security/KeyStore$PasswordProtection", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{{"<init>", "([C)V"}, {"getPassword", "()[C"}},
		},
		"java/security/cert/CertPath": {
			Name: "java/security/cert/CertPath", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{{"getCertificates", "()Ljava/util/List;"}, {"getType", "()Ljava/lang/String;"}},
		},
	} {
		builtinDefs[name] = def
	}
	builtinIfaces["java/security/KeyStore$PrivateKeyEntry"] = []string{"java/security/KeyStore$Entry"}
	builtinIfaces["java/security/KeyStore$PasswordProtection"] = []string{"java/security/KeyStore$ProtectionParameter", "java/io/Serializable"}

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if len(in.Requires) == 0 {
			in.Requires = jartoolReq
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

	js := "jdk/security/jarsigner/JarSigner"
	inst(js, "sign", "(Ljava/util/zip/ZipFile;Ljava/io/OutputStream;)V", "jc_jarsigner_sign", "void", "i64", "i64")
	inst(js, "getDigestAlgorithm", "()Ljava/lang/String;", "jc_jarsigner_getDigest", "i64")
	inst(js, "getSignatureAlgorithm", "()Ljava/lang/String;", "jc_jarsigner_getSigAlg", "i64")
	inst(js, "getTsa", "()Ljava/net/URI;", "jc_jarsigner_getTsa", "i64")
	inst(js, "getSignerName", "()Ljava/lang/String;", "jc_jarsigner_getSignerName", "i64")
	inst(js, "getProperty", "(Ljava/lang/String;)Ljava/lang/String;", "jc_jarsigner_getProperty", "i64", "i64")

	jb := "jdk/security/jarsigner/JarSigner$Builder"
	inst(jb, "<init>", "(Ljava/security/KeyStore$PrivateKeyEntry;)V", "jc_jarsigner_builder_init_entry", "void", "i64")
	inst(jb, "<init>", "(Ljava/security/PrivateKey;Ljava/security/cert/CertPath;)V", "jc_jarsigner_builder_init_path", "void", "i64", "i64")
	inst(jb, "digestAlgorithm", "(Ljava/lang/String;)Ljdk/security/jarsigner/JarSigner$Builder;", "jc_jarsigner_builder_digest", "i64", "i64")
	inst(jb, "digestAlgorithm", "(Ljava/lang/String;Ljava/security/Provider;)Ljdk/security/jarsigner/JarSigner$Builder;", "jc_jarsigner_builder_digest", "i64", "i64")
	inst(jb, "signatureAlgorithm", "(Ljava/lang/String;)Ljdk/security/jarsigner/JarSigner$Builder;", "jc_jarsigner_builder_sigalg", "i64", "i64")
	inst(jb, "signatureAlgorithm", "(Ljava/lang/String;Ljava/security/Provider;)Ljdk/security/jarsigner/JarSigner$Builder;", "jc_jarsigner_builder_sigalg", "i64", "i64")
	inst(jb, "tsa", "(Ljava/net/URI;)Ljdk/security/jarsigner/JarSigner$Builder;", "jc_jarsigner_builder_tsa", "i64", "i64")
	inst(jb, "signerName", "(Ljava/lang/String;)Ljdk/security/jarsigner/JarSigner$Builder;", "jc_jarsigner_builder_signerName", "i64", "i64")
	inst(jb, "eventHandler", "(Ljava/util/function/BiConsumer;)Ljdk/security/jarsigner/JarSigner$Builder;", "jc_jarsigner_builder_handler", "i64", "i64")
	inst(jb, "setProperty", "(Ljava/lang/String;Ljava/lang/String;)Ljdk/security/jarsigner/JarSigner$Builder;", "jc_jarsigner_builder_property", "i64", "i64", "i64")
	stat(jb, "getDefaultDigestAlgorithm", "()Ljava/lang/String;", "jc_jarsigner_default_digest", "i64")
	stat(jb, "getDefaultSignatureAlgorithm", "(Ljava/security/PrivateKey;)Ljava/lang/String;", "jc_jarsigner_default_sigalg", "i64", "i64")
	inst(jb, "build", "()Ljdk/security/jarsigner/JarSigner;", "jc_jarsigner_build", "i64")

	// KeyStore entry/protection accessors
	inst("java/security/KeyStore", "getEntry", "(Ljava/lang/String;Ljava/security/KeyStore$ProtectionParameter;)Ljava/security/KeyStore$Entry;", "jc_keystore_getEntry", "i64", "i64", "i64")
	inst("java/security/KeyStore", "getEntry", "(Ljava/lang/String;)Ljava/security/KeyStore$Entry;", "jc_keystore_getEntry1", "i64", "i64")
	inst("java/security/KeyStore$PrivateKeyEntry", "getPrivateKey", "()Ljava/security/PrivateKey;", "jc_ks_pke_getPrivateKey", "i64")
	inst("java/security/KeyStore$PrivateKeyEntry", "getCertificateChain", "()[Ljava/security/cert/Certificate;", "jc_ks_pke_getCertificateChain", "i64")
	inst("java/security/KeyStore$PrivateKeyEntry", "getCertificate", "()Ljava/security/cert/Certificate;", "jc_ks_pke_getCertificate", "i64")
	inst("java/security/KeyStore$PasswordProtection", "<init>", "([C)V", "jc_ks_pp_init", "void", "i64")
	inst("java/security/KeyStore$PasswordProtection", "getPassword", "()[C", "jc_ks_pp_getPassword", "i64")
	inst("java/security/cert/CertPath", "getCertificates", "()Ljava/util/List;", "jc_certpath_getCertificates", "i64")

	addExtraRuntimeDecl("jc_ks_pke_getPrivateKey", "i64", "i64")
	addExtraRuntimeDecl("jc_ks_pke_getCertificateChain", "i64", "i64")
	addExtraRuntimeDecl("jc_ks_pke_getCertificate", "i64", "i64")
	addExtraRuntimeDecl("jc_ks_pp_init", "void", "i64", "i64")
	addExtraRuntimeDecl("jc_ks_pp_getPassword", "i64", "i64")
	addExtraRuntimeDecl("jc_certpath_getCertificates", "i64", "i64")
	addExtraRuntimeDecl("jc_jarsigner_build", "i64", "i64")
}
