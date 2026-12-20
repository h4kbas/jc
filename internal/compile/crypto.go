package compile

import "github.com/h4kbas/jc/internal/llvm"

// JCA/JCE crypto runtime bindings over the vendored BearSSL library.
var cryptoReq []string

func init() {
	classes := map[string]builtinDef{
		"java/security/GeneralSecurityException":             {Name: "java/security/GeneralSecurityException", Super: "java/lang/Exception", Size: 24},
		"java/security/NoSuchAlgorithmException":             {Name: "java/security/NoSuchAlgorithmException", Super: "java/security/GeneralSecurityException", Size: 24},
		"java/security/NoSuchProviderException":              {Name: "java/security/NoSuchProviderException", Super: "java/security/GeneralSecurityException", Size: 24},
		"java/security/KeyException":                         {Name: "java/security/KeyException", Super: "java/security/GeneralSecurityException", Size: 24},
		"java/security/InvalidKeyException":                  {Name: "java/security/InvalidKeyException", Super: "java/security/KeyException", Size: 24},
		"java/security/SignatureException":                   {Name: "java/security/SignatureException", Super: "java/security/GeneralSecurityException", Size: 24},
		"java/security/InvalidAlgorithmParameterException":   {Name: "java/security/InvalidAlgorithmParameterException", Super: "java/security/GeneralSecurityException", Size: 24},
		"java/security/ProviderException":                    {Name: "java/security/ProviderException", Super: "java/lang/RuntimeException", Size: 24},
		"java/security/KeyStoreException":                    {Name: "java/security/KeyStoreException", Super: "java/security/GeneralSecurityException", Size: 24},
		"java/security/UnrecoverableEntryException":          {Name: "java/security/UnrecoverableEntryException", Super: "java/security/KeyException", Size: 24},
		"java/security/UnrecoverableKeyException":            {Name: "java/security/UnrecoverableKeyException", Super: "java/security/UnrecoverableEntryException", Size: 24},
		"java/security/InvalidKeySpecException":              {Name: "java/security/InvalidKeySpecException", Super: "java/security/GeneralSecurityException", Size: 24},
		"java/security/InvalidParameterSpecException":        {Name: "java/security/InvalidParameterSpecException", Super: "java/security/GeneralSecurityException", Size: 24},
		"java/security/spec/InvalidKeySpecException":         {Name: "java/security/spec/InvalidKeySpecException", Super: "java/security/GeneralSecurityException", Size: 24},
		"java/security/spec/InvalidParameterSpecException":   {Name: "java/security/spec/InvalidParameterSpecException", Super: "java/security/GeneralSecurityException", Size: 24},
		"java/security/AlgorithmParametersException":         {Name: "java/security/AlgorithmParametersException", Super: "java/security/GeneralSecurityException", Size: 24},
		"java/security/DigestException":                      {Name: "java/security/DigestException", Super: "java/security/GeneralSecurityException", Size: 24},
		"java/security/InvalidParameterException":            {Name: "java/security/InvalidParameterException", Super: "java/lang/IllegalArgumentException", Size: 24},
		"javax/crypto/BadPaddingException":                   {Name: "javax/crypto/BadPaddingException", Super: "java/security/GeneralSecurityException", Size: 24},
		"javax/crypto/IllegalBlockSizeException":             {Name: "javax/crypto/IllegalBlockSizeException", Super: "java/security/GeneralSecurityException", Size: 24},
		"javax/crypto/ShortBufferException":                  {Name: "javax/crypto/ShortBufferException", Super: "java/security/GeneralSecurityException", Size: 24},
		"javax/crypto/NoSuchPaddingException":                {Name: "javax/crypto/NoSuchPaddingException", Super: "java/security/GeneralSecurityException", Size: 24},
		"javax/crypto/AEADBadTagException":                   {Name: "javax/crypto/AEADBadTagException", Super: "javax/crypto/BadPaddingException", Size: 24},
		"java/security/cert/CertificateException":            {Name: "java/security/cert/CertificateException", Super: "java/security/GeneralSecurityException", Size: 24},
		"java/security/cert/CertificateExpiredException":     {Name: "java/security/cert/CertificateExpiredException", Super: "java/security/cert/CertificateException", Size: 24},
		"java/security/cert/CertificateNotYetValidException": {Name: "java/security/cert/CertificateNotYetValidException", Super: "java/security/cert/CertificateException", Size: 24},
		"java/security/cert/CertificateEncodingException":    {Name: "java/security/cert/CertificateEncodingException", Super: "java/security/cert/CertificateException", Size: 24},
		"java/security/MessageDigest":                        {Name: "java/security/MessageDigest", Super: "java/lang/Object", Size: 16},
		"java/security/Signature":                            {Name: "java/security/Signature", Super: "java/lang/Object", Size: 16},
		"java/security/SecureRandom":                         {Name: "java/security/SecureRandom", Super: "java/util/Random", Size: 16},
		"java/security/KeyPair":                              {Name: "java/security/KeyPair", Super: "java/lang/Object", Size: 24},
		"java/security/KeyPairGenerator":                     {Name: "java/security/KeyPairGenerator", Super: "java/lang/Object", Size: 16},
		"java/security/KeyFactory":                           {Name: "java/security/KeyFactory", Super: "java/lang/Object", Size: 16},
		"java/security/KeyStore":                             {Name: "java/security/KeyStore", Super: "java/lang/Object", Size: 16},
		"java/security/AlgorithmParameters":                  {Name: "java/security/AlgorithmParameters", Super: "java/lang/Object", Size: 16},
		"java/security/Security":                             {Name: "java/security/Security", Super: "java/lang/Object", Size: 8},
		"java/security/Provider":                             {Name: "java/security/Provider", Super: "java/lang/Object", Size: 16},
		"java/security/Provider$Service":                     {Name: "java/security/Provider$Service", Super: "java/lang/Object", Size: 32},
		"java/security/cert/Certificate":                     {Name: "java/security/cert/Certificate", Super: "java/lang/Object", Size: 16},
		"java/security/cert/X509Certificate":                 {Name: "java/security/cert/X509Certificate", Super: "java/security/cert/Certificate", Size: 16},
		"java/security/cert/CertificateFactory":              {Name: "java/security/cert/CertificateFactory", Super: "java/lang/Object", Size: 16},
		"javax/security/auth/x500/X500Principal":             {Name: "javax/security/auth/x500/X500Principal", Super: "java/lang/Object", Size: 16},
		"jc/RsaPublicKey":                                    {Name: "jc/RsaPublicKey", Super: "java/lang/Object", Size: 16},
		"jc/RsaPrivateKey":                                   {Name: "jc/RsaPrivateKey", Super: "java/lang/Object", Size: 16},
		"jc/EcPublicKey":                                     {Name: "jc/EcPublicKey", Super: "java/lang/Object", Size: 16},
		"jc/EcPrivateKey":                                    {Name: "jc/EcPrivateKey", Super: "java/lang/Object", Size: 16},
		"javax/crypto/Cipher":                                {Name: "javax/crypto/Cipher", Super: "java/lang/Object", Size: 16},
		"javax/crypto/Mac":                                   {Name: "javax/crypto/Mac", Super: "java/lang/Object", Size: 16},
		"javax/crypto/KeyGenerator":                          {Name: "javax/crypto/KeyGenerator", Super: "java/lang/Object", Size: 16},
		"javax/crypto/spec/SecretKeySpec":                    {Name: "javax/crypto/spec/SecretKeySpec", Super: "java/lang/Object", Size: 16},
		"javax/crypto/spec/IvParameterSpec":                  {Name: "javax/crypto/spec/IvParameterSpec", Super: "java/lang/Object", Size: 24},
		"javax/crypto/spec/GCMParameterSpec":                 {Name: "javax/crypto/spec/GCMParameterSpec", Super: "java/lang/Object", Size: 32},
		"java/security/spec/EncodedKeySpec":                  {Name: "java/security/spec/EncodedKeySpec", Super: "java/lang/Object", Size: 16},
		"java/security/spec/X509EncodedKeySpec":              {Name: "java/security/spec/X509EncodedKeySpec", Super: "java/security/spec/EncodedKeySpec", Size: 16},
		"java/security/spec/PKCS8EncodedKeySpec":             {Name: "java/security/spec/PKCS8EncodedKeySpec", Super: "java/security/spec/EncodedKeySpec", Size: 16},
		"java/security/spec/ECGenParameterSpec":              {Name: "java/security/spec/ECGenParameterSpec", Super: "java/lang/Object", Size: 16},
		"java/security/spec/PSSParameterSpec":                {Name: "java/security/spec/PSSParameterSpec", Super: "java/lang/Object", Size: 32},
		"java/security/spec/RSAPublicKeySpec":                {Name: "java/security/spec/RSAPublicKeySpec", Super: "java/lang/Object", Size: 32},
		"java/security/spec/RSAPrivateKeySpec":               {Name: "java/security/spec/RSAPrivateKeySpec", Super: "java/lang/Object", Size: 32},
		"java/security/spec/ECPoint":                         {Name: "java/security/spec/ECPoint", Super: "java/lang/Object", Size: 24},
		"java/security/spec/ECParameterSpec":                 {Name: "java/security/spec/ECParameterSpec", Super: "java/lang/Object", Size: 16},
		"java/security/spec/EllipticCurve":                   {Name: "java/security/spec/EllipticCurve", Super: "java/lang/Object", Size: 16},
		"java/security/Key":                                  {Name: "java/security/Key", Super: "java/lang/Object", Size: 8, IsIface: true},
		"java/security/PublicKey":                            {Name: "java/security/PublicKey", Super: "java/lang/Object", Size: 8, IsIface: true},
		"java/security/PrivateKey":                           {Name: "java/security/PrivateKey", Super: "java/lang/Object", Size: 8, IsIface: true},
		"java/security/Principal":                            {Name: "java/security/Principal", Super: "java/lang/Object", Size: 8, IsIface: true},
		"java/security/interfaces/RSAKey":                    {Name: "java/security/interfaces/RSAKey", Super: "java/lang/Object", Size: 8, IsIface: true},
		"java/security/interfaces/RSAPublicKey":              {Name: "java/security/interfaces/RSAPublicKey", Super: "java/lang/Object", Size: 8, IsIface: true},
		"java/security/interfaces/RSAPrivateKey":             {Name: "java/security/interfaces/RSAPrivateKey", Super: "java/lang/Object", Size: 8, IsIface: true},
		"java/security/interfaces/RSAPrivateCrtKey":          {Name: "java/security/interfaces/RSAPrivateCrtKey", Super: "java/lang/Object", Size: 8, IsIface: true},
		"java/security/interfaces/ECKey":                     {Name: "java/security/interfaces/ECKey", Super: "java/lang/Object", Size: 8, IsIface: true},
		"java/security/interfaces/ECPublicKey":               {Name: "java/security/interfaces/ECPublicKey", Super: "java/lang/Object", Size: 8, IsIface: true},
		"java/security/interfaces/ECPrivateKey":              {Name: "java/security/interfaces/ECPrivateKey", Super: "java/lang/Object", Size: 8, IsIface: true},
		"javax/crypto/SecretKey":                             {Name: "javax/crypto/SecretKey", Super: "java/lang/Object", Size: 8, IsIface: true},
		"java/security/spec/KeySpec":                         {Name: "java/security/spec/KeySpec", Super: "java/lang/Object", Size: 8, IsIface: true},
		"java/security/spec/AlgorithmParameterSpec":          {Name: "java/security/spec/AlgorithmParameterSpec", Super: "java/lang/Object", Size: 8, IsIface: true},
		"java/security/KeyStore$LoadStoreParameter":          {Name: "java/security/KeyStore$LoadStoreParameter", Super: "java/lang/Object", Size: 8, IsIface: true},
		"java/security/KeyStore$ProtectionParameter":         {Name: "java/security/KeyStore$ProtectionParameter", Super: "java/lang/Object", Size: 8, IsIface: true},
		"java/security/KeyStore$PasswordProtection":          {Name: "java/security/KeyStore$PasswordProtection", Super: "java/lang/Object", Size: 16},
		"java/security/cert/CertificateFactory$X509Factory":  {Name: "java/security/cert/CertificateFactory$X509Factory", Super: "java/lang/Object", Size: 8},
		"java/security/cert/X509Extension":                   {Name: "java/security/cert/X509Extension", Super: "java/lang/Object", Size: 8, IsIface: true},
		"javax/net/ssl/TrustManager":                         {Name: "javax/net/ssl/TrustManager", Super: "java/lang/Object", Size: 8, IsIface: true},
		"javax/net/ssl/X509TrustManager": {Name: "javax/net/ssl/X509TrustManager", Super: "java/lang/Object", Size: 8, IsIface: true,
			Methods: [][2]string{{"checkClientTrusted", "([Ljava/security/cert/X509Certificate;Ljava/lang/String;)V"},
				{"checkServerTrusted", "([Ljava/security/cert/X509Certificate;Ljava/lang/String;)V"},
				{"getAcceptedIssuers", "()[Ljava/security/cert/X509Certificate;"}}},
		"javax/net/ssl/ManagerFactoryParameters": {Name: "javax/net/ssl/ManagerFactoryParameters", Super: "java/lang/Object", Size: 8, IsIface: true},
		"javax/net/ssl/TrustManagerFactory":      {Name: "javax/net/ssl/TrustManagerFactory", Super: "java/lang/Object", Size: 16},
		"jc/PkixTrustManager":                    {Name: "jc/PkixTrustManager", Super: "java/lang/Object", Size: 16},
	}
	for name, def := range classes {
		builtinDefs[name] = def
	}
	ifaces := map[string][]string{
		"javax/crypto/spec/SecretKeySpec":           {"javax/crypto/SecretKey", "java/security/Key", "java/security/spec/KeySpec", "java/io/Serializable"},
		"jc/RsaPublicKey":                           {"java/security/interfaces/RSAPublicKey", "java/security/interfaces/RSAKey", "java/security/PublicKey", "java/security/Key", "java/io/Serializable"},
		"jc/RsaPrivateKey":                          {"java/security/interfaces/RSAPrivateCrtKey", "java/security/interfaces/RSAPrivateKey", "java/security/interfaces/RSAKey", "java/security/PrivateKey", "java/security/Key", "java/io/Serializable"},
		"jc/EcPublicKey":                            {"java/security/interfaces/ECPublicKey", "java/security/interfaces/ECKey", "java/security/PublicKey", "java/security/Key", "java/io/Serializable"},
		"jc/EcPrivateKey":                           {"java/security/interfaces/ECPrivateKey", "java/security/interfaces/ECKey", "java/security/PrivateKey", "java/security/Key", "java/io/Serializable"},
		"java/security/Key":                         {"java/io/Serializable"},
		"java/security/PublicKey":                   {"java/security/Key"},
		"java/security/PrivateKey":                  {"java/security/Key"},
		"javax/crypto/SecretKey":                    {"java/security/Key"},
		"java/security/cert/X509Certificate":        {"java/security/cert/Certificate"},
		"javax/security/auth/x500/X500Principal":    {"java/security/Principal"},
		"java/security/spec/X509EncodedKeySpec":     {"java/security/spec/KeySpec"},
		"java/security/spec/PKCS8EncodedKeySpec":    {"java/security/spec/KeySpec"},
		"javax/crypto/spec/IvParameterSpec":         {"java/security/spec/AlgorithmParameterSpec"},
		"javax/crypto/spec/GCMParameterSpec":        {"java/security/spec/AlgorithmParameterSpec"},
		"java/security/spec/ECGenParameterSpec":     {"java/security/spec/AlgorithmParameterSpec"},
		"java/security/spec/PSSParameterSpec":       {"java/security/spec/AlgorithmParameterSpec"},
		"java/security/KeyStore$PasswordProtection": {"java/security/KeyStore$ProtectionParameter", "java/io/Serializable"},
		"java/security/SecureRandom":                {"java/io/Serializable"},
		"jc/PkixTrustManager":                       {"javax/net/ssl/X509TrustManager", "javax/net/ssl/TrustManager"},
		"javax/net/ssl/X509TrustManager":            {"javax/net/ssl/TrustManager"},
	}
	for k, v := range ifaces {
		builtinIfaces[k] = v
	}
	for i, nm := range []string{"SHA1", "SHA224", "SHA256", "SHA384", "SHA512"} {
		staticKinds["java/security/spec/MGF1ParameterSpec."+nm] = []string{"mgf_sha1", "mgf_sha224", "mgf_sha256", "mgf_sha384", "mgf_sha512"}[i]
	}
	cryptoReq = []string{
		"java/security/GeneralSecurityException", "java/security/NoSuchAlgorithmException",
		"java/security/NoSuchProviderException", "java/security/KeyException",
		"java/security/InvalidKeyException", "java/security/SignatureException",
		"java/security/InvalidAlgorithmParameterException", "java/security/ProviderException",
		"java/security/KeyStoreException", "java/security/UnrecoverableEntryException",
		"java/security/UnrecoverableKeyException", "java/security/InvalidKeySpecException",
		"java/security/InvalidParameterSpecException", "java/security/spec/InvalidKeySpecException",
		"java/security/spec/InvalidParameterSpecException", "java/security/AlgorithmParametersException",
		"java/security/DigestException", "java/security/InvalidParameterException",
		"javax/crypto/BadPaddingException", "javax/crypto/IllegalBlockSizeException",
		"javax/crypto/ShortBufferException", "javax/crypto/NoSuchPaddingException",
		"javax/crypto/AEADBadTagException",
		"java/security/cert/CertificateException", "java/security/cert/CertificateExpiredException",
		"java/security/cert/CertificateNotYetValidException", "java/security/cert/CertificateEncodingException",
		"java/security/MessageDigest", "java/security/Signature", "java/security/SecureRandom",
		"java/security/KeyPair", "java/security/KeyPairGenerator", "java/security/KeyFactory",
		"java/security/KeyStore", "java/security/AlgorithmParameters", "java/security/Security",
		"java/security/Provider", "java/security/Provider$Service",
		"java/security/AuthProvider", "sun/security/pkcs11/SunPKCS11",
		"java/security/cert/Certificate", "java/security/cert/X509Certificate", "java/security/cert/X509Extension",
		"java/security/cert/CertificateFactory", "javax/security/auth/x500/X500Principal",
		"jc/RsaPublicKey", "jc/RsaPrivateKey", "jc/EcPublicKey", "jc/EcPrivateKey",
		"javax/crypto/Cipher", "javax/crypto/Mac", "javax/crypto/KeyGenerator",
		"javax/crypto/spec/SecretKeySpec", "javax/crypto/spec/IvParameterSpec", "javax/crypto/spec/GCMParameterSpec",
		"java/security/spec/EncodedKeySpec", "java/security/spec/X509EncodedKeySpec", "java/security/spec/PKCS8EncodedKeySpec",
		"java/security/spec/ECGenParameterSpec", "java/security/spec/PSSParameterSpec", "java/security/spec/MGF1ParameterSpec",
		"java/security/spec/RSAPublicKeySpec", "java/security/spec/RSAPrivateKeySpec",
		"java/security/spec/ECPoint", "java/security/spec/ECParameterSpec", "java/security/spec/EllipticCurve",
		"java/security/Key", "java/security/PublicKey", "java/security/PrivateKey", "java/security/Principal",
		"java/security/interfaces/RSAKey", "java/security/interfaces/RSAPublicKey",
		"java/security/interfaces/RSAPrivateKey", "java/security/interfaces/RSAPrivateCrtKey",
		"java/security/interfaces/ECKey", "java/security/interfaces/ECPublicKey", "java/security/interfaces/ECPrivateKey",
		"javax/crypto/SecretKey", "java/security/spec/KeySpec", "java/security/spec/AlgorithmParameterSpec",
		"java/security/KeyStore$LoadStoreParameter", "java/security/KeyStore$ProtectionParameter",
		"java/security/KeyStore$PasswordProtection", "java/security/cert/CertificateFactory$X509Factory",
		"java/lang/Exception", "java/lang/RuntimeException", "java/lang/IllegalArgumentException",
		"java/lang/IllegalStateException", "java/lang/NullPointerException",
		"java/io/Serializable", "java/io/InputStream", "java/io/OutputStream", "java/io/IOException",
		"java/util/Date", "java/math/BigInteger", "java/util/ArrayList", "java/util/List",
		"java/util/Collection", "java/util/HashSet", "java/util/Set", "java/util/Enumeration",
		"jc/EntryEnum", "java/lang/Integer", "java/lang/Class",
		"java/security/cert/X509Certificate",
		"javax/net/ssl/TrustManager", "javax/net/ssl/X509TrustManager",
		"javax/net/ssl/ManagerFactoryParameters", "javax/net/ssl/TrustManagerFactory",
		"jc/PkixTrustManager",
		"[B", "[C", "[Z", "[Ljava/security/cert/Certificate;", "[Ljava/security/Provider;",
		"[Ljava/security/cert/X509Certificate;", "[Ljavax/net/ssl/TrustManager;",
		"[Ljavax/net/ssl/X509TrustManager;",
	}
	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if in.Requires == nil {
			in.Requires = cryptoReq
		}
		intrinsics[intKey(owner, name, desc)] = in
	}
	static := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params})
	}
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: append([]string{"i64"}, params...), Instance: true})
	}
	with := func(owner, name, desc, sym, ret string, params []string, extra ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: append([]string{"i64"}, params...), Instance: true, Extra: extra})
	}

	// MessageDigest
	static("java/security/MessageDigest", "getInstance", "(Ljava/lang/String;)Ljava/security/MessageDigest;", "jc_md_getInstance", "i64", "i64")
	static("java/security/MessageDigest", "getInstance", "(Ljava/lang/String;Ljava/lang/String;)Ljava/security/MessageDigest;", "jc_md_getInstance_provider", "i64", "i64", "i64")
	static("java/security/MessageDigest", "getInstance", "(Ljava/lang/String;Ljava/security/Provider;)Ljava/security/MessageDigest;", "jc_md_getInstance_provider", "i64", "i64", "i64")
	static("java/security/MessageDigest", "isEqual", "([B[B)Z", "jc_md_isEqual", "i32", "i64", "i64")
	inst("java/security/MessageDigest", "update", "(B)V", "jc_md_update_byte", "void", "i32")
	with("java/security/MessageDigest", "update", "([B)V", "jc_md_update_range", "void", []string{"i64", "i32", "i32"}, "i32 0", "i32 -1")
	with("java/security/MessageDigest", "update", "([BII)V", "jc_md_update_range", "void", []string{"i64", "i32", "i32"})
	inst("java/security/MessageDigest", "digest", "()[B", "jc_md_digest", "i64")
	inst("java/security/MessageDigest", "digest", "([B)[B", "jc_md_digest_input", "i64", "i64")
	inst("java/security/MessageDigest", "digest", "([BII)I", "jc_md_digest_into", "i32", "i64", "i32", "i32")
	inst("java/security/MessageDigest", "reset", "()V", "jc_md_reset", "void")
	inst("java/security/MessageDigest", "update", "(Ljava/nio/ByteBuffer;)V", "jc_md_update_bb", "void", "i64")
	inst("java/security/MessageDigest", "getAlgorithm", "()Ljava/lang/String;", "jc_md_getAlgorithm", "i64")
	inst("java/security/MessageDigest", "getDigestLength", "()I", "jc_md_getDigestLength", "i32")
	inst("java/security/MessageDigest", "getProvider", "()Ljava/security/Provider;", "jc_md_getProvider", "i64")
	inst("java/security/MessageDigest", "clone", "()Ljava/lang/Object;", "jc_md_clone", "i64")

	// SecureRandom
	inst("java/security/SecureRandom", "<init>", "()V", "jc_securerandom_init", "void")
	inst("java/security/SecureRandom", "<init>", "([B)V", "jc_securerandom_init_seed", "void", "i64")
	inst("java/security/SecureRandom", "<init>", "([BLjava/lang/String;)V", "jc_securerandom_init_seed_alg", "void", "i64", "i64")
	static("java/security/SecureRandom", "getInstance", "(Ljava/lang/String;)Ljava/security/SecureRandom;", "jc_securerandom_getInstance", "i64", "i64")
	static("java/security/SecureRandom", "getInstance", "(Ljava/lang/String;Ljava/lang/String;)Ljava/security/SecureRandom;", "jc_securerandom_getInstance_provider", "i64", "i64", "i64")
	static("java/security/SecureRandom", "getInstance", "(Ljava/lang/String;Ljava/security/Provider;)Ljava/security/SecureRandom;", "jc_securerandom_getInstance_provider", "i64", "i64", "i64")
	static("java/security/SecureRandom", "getInstanceStrong", "()Ljava/security/SecureRandom;", "jc_securerandom_getInstanceStrong", "i64")
	static("java/security/SecureRandom", "getSeed", "(I)[B", "jc_securerandom_getSeed_static", "i64", "i32")
	inst("java/security/SecureRandom", "setSeed", "([B)V", "jc_securerandom_setSeed", "void", "i64")
	inst("java/security/SecureRandom", "setSeed", "(J)V", "jc_securerandom_setSeed", "void", "i64")
	inst("java/security/SecureRandom", "nextBytes", "([B)V", "jc_securerandom_nextBytes", "void", "i64")
	inst("java/security/SecureRandom", "generateSeed", "(I)[B", "jc_securerandom_generateSeed", "i64", "i32")
	inst("java/security/SecureRandom", "nextInt", "()I", "jc_securerandom_nextInt", "i32")
	inst("java/security/SecureRandom", "nextInt", "(I)I", "jc_securerandom_nextIntBound", "i32", "i32")
	inst("java/security/SecureRandom", "nextLong", "()J", "jc_securerandom_nextLong", "i64")
	inst("java/security/SecureRandom", "nextBoolean", "()Z", "jc_securerandom_nextBoolean", "i32")
	inst("java/security/SecureRandom", "nextDouble", "()D", "jc_securerandom_nextDouble", "i64")
	inst("java/security/SecureRandom", "nextFloat", "()F", "jc_securerandom_nextFloat", "i64")
	inst("java/security/SecureRandom", "getAlgorithm", "()Ljava/lang/String;", "jc_cstr_native_random", "i64")
	inst("java/security/SecureRandom", "getProvider", "()Ljava/security/Provider;", "jc_securerandom_getProvider", "i64")

	// Mac
	static("javax/crypto/Mac", "getInstance", "(Ljava/lang/String;)Ljavax/crypto/Mac;", "jc_mac_getInstance", "i64", "i64")
	static("javax/crypto/Mac", "getInstance", "(Ljava/lang/String;Ljava/lang/String;)Ljavax/crypto/Mac;", "jc_mac_getInstance_provider", "i64", "i64", "i64")
	static("javax/crypto/Mac", "getInstance", "(Ljava/lang/String;Ljava/security/Provider;)Ljavax/crypto/Mac;", "jc_mac_getInstance_provider", "i64", "i64", "i64")
	inst("javax/crypto/Mac", "init", "(Ljava/security/Key;)V", "jc_mac_init", "void", "i64")
	inst("javax/crypto/Mac", "init", "(Ljava/security/Key;Ljava/security/spec/AlgorithmParameterSpec;)V", "jc_mac_init_spec", "void", "i64", "i64")
	inst("javax/crypto/Mac", "update", "(B)V", "jc_mac_update_byte", "void", "i32")
	with("javax/crypto/Mac", "update", "([B)V", "jc_mac_update_range", "void", []string{"i64", "i32", "i32"}, "i32 0", "i32 -1")
	with("javax/crypto/Mac", "update", "([BII)V", "jc_mac_update_range", "void", []string{"i64", "i32", "i32"})
	inst("javax/crypto/Mac", "doFinal", "()[B", "jc_mac_doFinal", "i64")
	inst("javax/crypto/Mac", "doFinal", "([B)[B", "jc_mac_doFinal_input", "i64", "i64")
	inst("javax/crypto/Mac", "doFinal", "([BI)V", "jc_mac_doFinal_to", "void", "i64", "i32")
	inst("javax/crypto/Mac", "reset", "()V", "jc_mac_reset", "void")
	inst("javax/crypto/Mac", "update", "(Ljava/nio/ByteBuffer;)V", "jc_mac_update_bb", "void", "i64")
	inst("javax/crypto/Mac", "getMacLength", "()I", "jc_mac_getMacLength", "i32")
	inst("javax/crypto/Mac", "getAlgorithm", "()Ljava/lang/String;", "jc_mac_getAlgorithm", "i64")
	inst("javax/crypto/Mac", "getProvider", "()Ljava/security/Provider;", "jc_mac_getProvider", "i64")

	// Cipher
	static("javax/crypto/Cipher", "getInstance", "(Ljava/lang/String;)Ljavax/crypto/Cipher;", "jc_cipher_getInstance", "i64", "i64")
	static("javax/crypto/Cipher", "getInstance", "(Ljava/lang/String;Ljava/lang/String;)Ljavax/crypto/Cipher;", "jc_cipher_getInstance_provider", "i64", "i64", "i64")
	static("javax/crypto/Cipher", "getInstance", "(Ljava/lang/String;Ljava/security/Provider;)Ljavax/crypto/Cipher;", "jc_cipher_getInstance_provider", "i64", "i64", "i64")
	inst("javax/crypto/Cipher", "init", "(ILjava/security/Key;)V", "jc_cipher_init_key", "void", "i32", "i64")
	inst("javax/crypto/Cipher", "init", "(ILjava/security/Key;Ljava/security/SecureRandom;)V", "jc_cipher_init_key_rand", "void", "i32", "i64", "i64")
	inst("javax/crypto/Cipher", "init", "(ILjava/security/Key;Ljava/security/spec/AlgorithmParameterSpec;)V", "jc_cipher_init_spec", "void", "i32", "i64", "i64")
	inst("javax/crypto/Cipher", "init", "(ILjava/security/Key;Ljava/security/spec/AlgorithmParameterSpec;Ljava/security/SecureRandom;)V", "jc_cipher_init_spec_rand", "void", "i32", "i64", "i64", "i64")
	inst("javax/crypto/Cipher", "init", "(ILjava/security/Key;Ljava/security/AlgorithmParameters;)V", "jc_cipher_init_params", "void", "i32", "i64", "i64")
	inst("javax/crypto/Cipher", "init", "(ILjava/security/Key;Ljava/security/AlgorithmParameters;Ljava/security/SecureRandom;)V", "jc_cipher_init_params_rand", "void", "i32", "i64", "i64", "i64")
	inst("javax/crypto/Cipher", "init", "(ILjava/security/Key;Ljava/security/cert/Certificate;)V", "jc_cipher_init_cert", "void", "i32", "i64")
	inst("javax/crypto/Cipher", "init", "(ILjava/security/Key;Ljava/security/cert/Certificate;Ljava/security/SecureRandom;)V", "jc_cipher_init_cert_rand", "void", "i32", "i64", "i64")
	with("javax/crypto/Cipher", "update", "([B)[B", "jc_cipher_update", "i64", []string{"i64", "i32", "i32"}, "i32 0", "i32 -1")
	with("javax/crypto/Cipher", "update", "([BII)[B", "jc_cipher_update", "i64", []string{"i64", "i32", "i32"})
	inst("javax/crypto/Cipher", "update", "(Ljava/nio/ByteBuffer;Ljava/nio/ByteBuffer;)I", "jc_cipher_update_bb", "i32", "i64", "i64")
	with("javax/crypto/Cipher", "update", "([BII[B)I", "jc_cipher_update_into", "i32", []string{"i64", "i32", "i32", "i64", "i32"}, "i32 0")
	inst("javax/crypto/Cipher", "update", "([BII[BI)I", "jc_cipher_update_into", "i32", "i64", "i32", "i32", "i64", "i32")
	inst("javax/crypto/Cipher", "doFinal", "()[B", "jc_cipher_doFinal0", "i64")
	with("javax/crypto/Cipher", "doFinal", "([B)[B", "jc_cipher_doFinal", "i64", []string{"i64", "i32", "i32"}, "i32 0", "i32 -1")
	with("javax/crypto/Cipher", "doFinal", "([BII)[B", "jc_cipher_doFinal", "i64", []string{"i64", "i32", "i32"})
	with("javax/crypto/Cipher", "doFinal", "([BII[B)I", "jc_cipher_doFinal_into", "i32", []string{"i64", "i32", "i32", "i64", "i32"}, "i32 0")
	inst("javax/crypto/Cipher", "doFinal", "([BII[BI)I", "jc_cipher_doFinal_into", "i32", "i64", "i32", "i32", "i64", "i32")
	inst("javax/crypto/Cipher", "getBlockSize", "()I", "jc_cipher_getBlockSize", "i32")
	inst("javax/crypto/Cipher", "getOutputSize", "(I)I", "jc_cipher_getOutputSize", "i32", "i32")
	inst("javax/crypto/Cipher", "getIV", "()[B", "jc_cipher_getIV", "i64")
	inst("javax/crypto/Cipher", "getAlgorithm", "()Ljava/lang/String;", "jc_cipher_getAlgorithm", "i64")
	inst("javax/crypto/Cipher", "getProvider", "()Ljava/security/Provider;", "jc_cipher_getProvider", "i64")
	inst("javax/crypto/Cipher", "getParameters", "()Ljava/security/AlgorithmParameters;", "jc_cipher_getParameters", "i64")
	inst("javax/crypto/Cipher", "updateAAD", "([B)V", "jc_cipher_update_aad_arr", "void", "i64")
	inst("javax/crypto/Cipher", "updateAAD", "([BII)V", "jc_cipher_update_aad", "void", "i64", "i32", "i32")

	// KeyGenerator
	static("javax/crypto/KeyGenerator", "getInstance", "(Ljava/lang/String;)Ljavax/crypto/KeyGenerator;", "jc_keygenerator_getInstance", "i64", "i64")
	static("javax/crypto/KeyGenerator", "getInstance", "(Ljava/lang/String;Ljava/lang/String;)Ljavax/crypto/KeyGenerator;", "jc_keygenerator_getInstance_provider", "i64", "i64", "i64")
	static("javax/crypto/KeyGenerator", "getInstance", "(Ljava/lang/String;Ljava/security/Provider;)Ljavax/crypto/KeyGenerator;", "jc_keygenerator_getInstance_provider", "i64", "i64", "i64")
	inst("javax/crypto/KeyGenerator", "init", "(I)V", "jc_keygenerator_init", "void", "i32")
	inst("javax/crypto/KeyGenerator", "init", "(ILjava/security/SecureRandom;)V", "jc_keygenerator_init_rand", "void", "i32", "i64")
	add("javax/crypto/KeyGenerator", "init", "(Ljava/security/spec/AlgorithmParameterSpec;)V", &Intrinsic{Sym: "jc_noop", Ret: "void", DropArgs: true})
	add("javax/crypto/KeyGenerator", "init", "(Ljava/security/spec/AlgorithmParameterSpec;Ljava/security/SecureRandom;)V", &Intrinsic{Sym: "jc_noop", Ret: "void", DropArgs: true})
	inst("javax/crypto/KeyGenerator", "generateKey", "()Ljavax/crypto/SecretKey;", "jc_keygenerator_generateKey", "i64")
	inst("javax/crypto/KeyGenerator", "getAlgorithm", "()Ljava/lang/String;", "jc_keygenerator_getAlgorithm", "i64")
	inst("javax/crypto/KeyGenerator", "getProvider", "()Ljava/security/Provider;", "jc_keygenerator_getProvider", "i64")

	// Keys
	keyOwners := []string{
		"java/security/Key", "java/security/PublicKey", "java/security/PrivateKey", "javax/crypto/SecretKey",
		"javax/crypto/spec/SecretKeySpec", "jc/RsaPublicKey", "jc/RsaPrivateKey", "jc/EcPublicKey", "jc/EcPrivateKey",
		"java/security/interfaces/RSAKey", "java/security/interfaces/RSAPublicKey", "java/security/interfaces/RSAPrivateKey",
		"java/security/interfaces/RSAPrivateCrtKey", "java/security/interfaces/ECKey",
		"java/security/interfaces/ECPublicKey", "java/security/interfaces/ECPrivateKey",
	}
	for _, owner := range keyOwners {
		inst(owner, "getAlgorithm", "()Ljava/lang/String;", "jc_key_getAlgorithm", "i64")
		inst(owner, "getEncoded", "()[B", "jc_key_getEncoded", "i64")
		inst(owner, "getFormat", "()Ljava/lang/String;", "jc_key_getFormat2", "i64")
		inst(owner, "equals", "(Ljava/lang/Object;)Z", "jc_key_equals", "i32", "i64")
		inst(owner, "hashCode", "()I", "jc_key_hashCode", "i32")
		inst(owner, "toString", "()Ljava/lang/String;", "jc_key_toString", "i64")
	}
	for _, owner := range []string{"java/security/interfaces/RSAKey", "java/security/interfaces/RSAPublicKey", "jc/RsaPublicKey", "java/security/interfaces/RSAPrivateKey", "jc/RsaPrivateKey"} {
		inst(owner, "getModulus", "()Ljava/math/BigInteger;", "jc_rsa_getModulus", "i64")
		inst(owner, "getPublicExponent", "()Ljava/math/BigInteger;", "jc_rsa_getPublicExponent", "i64")
		inst(owner, "getParams", "()Ljava/security/spec/AlgorithmParameterSpec;", "jc_rsa_getParams", "i64")
	}
	for _, owner := range []string{"java/security/interfaces/RSAPrivateKey", "jc/RsaPrivateKey", "java/security/interfaces/RSAPrivateCrtKey"} {
		inst(owner, "getPrivateExponent", "()Ljava/math/BigInteger;", "jc_rsa_getPrivateExponent", "i64")
	}
	for _, owner := range []string{"java/security/interfaces/RSAPrivateCrtKey", "jc/RsaPrivateKey"} {
		inst(owner, "getPrimeP", "()Ljava/math/BigInteger;", "jc_rsa_getPrimeP", "i64")
		inst(owner, "getPrimeQ", "()Ljava/math/BigInteger;", "jc_rsa_getPrimeQ", "i64")
		inst(owner, "getPrimeExponentP", "()Ljava/math/BigInteger;", "jc_rsa_getPrimeExponentP", "i64")
		inst(owner, "getPrimeExponentQ", "()Ljava/math/BigInteger;", "jc_rsa_getPrimeExponentQ", "i64")
		inst(owner, "getCrtCoefficient", "()Ljava/math/BigInteger;", "jc_rsa_getCrtCoefficient", "i64")
	}
	for _, owner := range []string{"java/security/interfaces/ECKey", "java/security/interfaces/ECPublicKey", "jc/EcPublicKey", "java/security/interfaces/ECPrivateKey", "jc/EcPrivateKey"} {
		inst(owner, "getParams", "()Ljava/security/spec/ECParameterSpec;", "jc_ec_getParams", "i64")
	}
	for _, owner := range []string{"java/security/interfaces/ECPublicKey", "jc/EcPublicKey"} {
		inst(owner, "getW", "()Ljava/security/spec/ECPoint;", "jc_ec_getW", "i64")
	}
	for _, owner := range []string{"java/security/interfaces/ECPrivateKey", "jc/EcPrivateKey"} {
		inst(owner, "getS", "()Ljava/math/BigInteger;", "jc_ec_getS", "i64")
	}

	// KeyPair / generators / factories
	inst("java/security/KeyPair", "getPublic", "()Ljava/security/PublicKey;", "jc_keypair_getPublic", "i64")
	inst("java/security/KeyPair", "getPrivate", "()Ljava/security/PrivateKey;", "jc_keypair_getPrivate", "i64")
	static("java/security/KeyPairGenerator", "getInstance", "(Ljava/lang/String;)Ljava/security/KeyPairGenerator;", "jc_kpg_getInstance", "i64", "i64")
	static("java/security/KeyPairGenerator", "getInstance", "(Ljava/lang/String;Ljava/lang/String;)Ljava/security/KeyPairGenerator;", "jc_kpg_getInstance_provider", "i64", "i64", "i64")
	static("java/security/KeyPairGenerator", "getInstance", "(Ljava/lang/String;Ljava/security/Provider;)Ljava/security/KeyPairGenerator;", "jc_kpg_getInstance_provider", "i64", "i64", "i64")
	inst("java/security/KeyPairGenerator", "initialize", "(I)V", "jc_kpg_initialize", "void", "i32")
	inst("java/security/KeyPairGenerator", "initialize", "(ILjava/security/SecureRandom;)V", "jc_kpg_initialize_rand", "void", "i32", "i64")
	inst("java/security/KeyPairGenerator", "initialize", "(Ljava/security/spec/AlgorithmParameterSpec;)V", "jc_kpg_initialize_spec", "void", "i64")
	inst("java/security/KeyPairGenerator", "initialize", "(Ljava/security/spec/AlgorithmParameterSpec;Ljava/security/SecureRandom;)V", "jc_kpg_initialize_spec_rand", "void", "i64", "i64")
	inst("java/security/KeyPairGenerator", "generateKeyPair", "()Ljava/security/KeyPair;", "jc_kpg_generateKeyPair", "i64")
	inst("java/security/KeyPairGenerator", "getAlgorithm", "()Ljava/lang/String;", "jc_kpg_getAlgorithm", "i64")
	inst("java/security/KeyPairGenerator", "getProvider", "()Ljava/security/Provider;", "jc_kpg_getProvider_impl", "i64")
	static("java/security/KeyFactory", "getInstance", "(Ljava/lang/String;)Ljava/security/KeyFactory;", "jc_kf_getInstance", "i64", "i64")
	static("java/security/KeyFactory", "getInstance", "(Ljava/lang/String;Ljava/lang/String;)Ljava/security/KeyFactory;", "jc_kf_getInstance_provider", "i64", "i64", "i64")
	static("java/security/KeyFactory", "getInstance", "(Ljava/lang/String;Ljava/security/Provider;)Ljava/security/KeyFactory;", "jc_kf_getInstance_provider", "i64", "i64", "i64")
	inst("java/security/KeyFactory", "generatePublic", "(Ljava/security/spec/KeySpec;)Ljava/security/PublicKey;", "jc_kf_generatePublic", "i64", "i64")
	inst("java/security/KeyFactory", "generatePrivate", "(Ljava/security/spec/KeySpec;)Ljava/security/PrivateKey;", "jc_kf_generatePrivate", "i64", "i64")
	inst("java/security/KeyFactory", "getKeySpec", "(Ljava/security/Key;Ljava/lang/Class;)Ljava/security/spec/KeySpec;", "jc_kf_getKeySpec", "i64", "i64", "i64")
	inst("java/security/KeyFactory", "translateKey", "(Ljava/security/Key;)Ljava/security/Key;", "jc_kf_translateKey", "i64", "i64")
	inst("java/security/KeyFactory", "getAlgorithm", "()Ljava/lang/String;", "jc_kf_getAlgorithm", "i64")
	inst("java/security/KeyFactory", "getProvider", "()Ljava/security/Provider;", "jc_kf_getProvider_impl", "i64")

	// Signature
	static("java/security/Signature", "getInstance", "(Ljava/lang/String;)Ljava/security/Signature;", "jc_sig_getInstance", "i64", "i64")
	static("java/security/Signature", "getInstance", "(Ljava/lang/String;Ljava/lang/String;)Ljava/security/Signature;", "jc_sig_getInstance_provider", "i64", "i64", "i64")
	static("java/security/Signature", "getInstance", "(Ljava/lang/String;Ljava/security/Provider;)Ljava/security/Signature;", "jc_sig_getInstance_provider", "i64", "i64", "i64")
	inst("java/security/Signature", "initSign", "(Ljava/security/PrivateKey;)V", "jc_sig_initSign", "void", "i64")
	inst("java/security/Signature", "initSign", "(Ljava/security/PrivateKey;Ljava/security/SecureRandom;)V", "jc_sig_initSign_rand", "void", "i64", "i64")
	inst("java/security/Signature", "initVerify", "(Ljava/security/PublicKey;)V", "jc_sig_initVerify", "void", "i64")
	inst("java/security/Signature", "initVerify", "(Ljava/security/cert/Certificate;)V", "jc_sig_initVerify_cert", "void", "i64")
	inst("java/security/Signature", "update", "(B)V", "jc_sig_update_byte", "void", "i32")
	with("java/security/Signature", "update", "([B)V", "jc_sig_update_range", "void", []string{"i64", "i32", "i32"}, "i32 0", "i32 -1")
	with("java/security/Signature", "update", "([BII)V", "jc_sig_update_range", "void", []string{"i64", "i32", "i32"})
	inst("java/security/Signature", "update", "(Ljava/nio/ByteBuffer;)V", "jc_sig_update_bb", "void", "i64")
	inst("java/security/Signature", "sign", "()[B", "jc_sig_sign", "i64")
	inst("java/security/Signature", "sign", "([BII)I", "jc_sig_sign_into", "i32", "i64", "i32", "i32")
	with("java/security/Signature", "verify", "([B)Z", "jc_sig_verify", "i32", []string{"i64", "i32", "i32"}, "i32 0", "i32 -1")
	with("java/security/Signature", "verify", "([BII)Z", "jc_sig_verify", "i32", []string{"i64", "i32", "i32"})
	inst("java/security/Signature", "reset", "()V", "jc_sig_reset", "void")
	inst("java/security/Signature", "getAlgorithm", "()Ljava/lang/String;", "jc_sig_getAlgorithm", "i64")
	inst("java/security/Signature", "getProvider", "()Ljava/security/Provider;", "jc_sig_getProvider_impl", "i64")
	inst("java/security/Signature", "setParameter", "(Ljava/security/spec/AlgorithmParameterSpec;)V", "jc_sig_setParameter", "void", "i64")

	// specs / params
	inst("javax/crypto/spec/SecretKeySpec", "<init>", "([BLjava/lang/String;)V", "jc_secretkeyspec_init_simple", "void", "i64", "i64")
	inst("javax/crypto/spec/SecretKeySpec", "<init>", "([BIILjava/lang/String;)V", "jc_secretkeyspec_init", "void", "i64", "i32", "i32", "i64")
	inst("javax/crypto/spec/IvParameterSpec", "<init>", "([B)V", "jc_paramspec_init_iv_simple", "void", "i64")
	inst("javax/crypto/spec/IvParameterSpec", "<init>", "([BII)V", "jc_paramspec_init_iv", "void", "i64", "i32", "i32")
	inst("javax/crypto/spec/IvParameterSpec", "getIV", "()[B", "jc_paramspec_getIV", "i64")
	inst("javax/crypto/spec/GCMParameterSpec", "<init>", "(I[B)V", "jc_gcmspec_init_simple", "void", "i32", "i64")
	inst("javax/crypto/spec/GCMParameterSpec", "<init>", "(I[BII)V", "jc_gcmspec_init", "void", "i32", "i64", "i32", "i32")
	inst("javax/crypto/spec/GCMParameterSpec", "getTLen", "()I", "jc_gcmspec_getTLen", "i32")
	inst("javax/crypto/spec/GCMParameterSpec", "getIV", "()[B", "jc_paramspec_getIV", "i64")
	for _, owner := range []string{"java/security/spec/EncodedKeySpec", "java/security/spec/X509EncodedKeySpec", "java/security/spec/PKCS8EncodedKeySpec"} {
		inst(owner, "<init>", "([B)V", "jc_encodedspec_init", "void", "i64")
		inst(owner, "getEncoded", "()[B", "jc_encodedspec_getEncoded", "i64")
	}
	inst("java/security/spec/X509EncodedKeySpec", "getFormat", "()Ljava/lang/String;", "jc_cstr_x509", "i64")
	inst("java/security/spec/PKCS8EncodedKeySpec", "getFormat", "()Ljava/lang/String;", "jc_cstr_pkcs8", "i64")
	inst("java/security/spec/ECGenParameterSpec", "<init>", "(Ljava/lang/String;)V", "jc_ecgenspec_init", "void", "i64")
	inst("java/security/spec/ECGenParameterSpec", "getName", "()Ljava/lang/String;", "jc_ecgenspec_getName", "i64")
	inst("java/security/spec/PSSParameterSpec", "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/security/spec/AlgorithmParameterSpec;II)V", "jc_pssspec_init_full", "void", "i64", "i64", "i64", "i32", "i32")
	inst("java/security/spec/PSSParameterSpec", "getSaltLength", "()I", "jc_pssspec_getSaltLength", "i32")
	inst("java/security/spec/PSSParameterSpec", "getDigestAlgorithm", "()Ljava/lang/String;", "jc_pssspec_getDigestAlgorithm", "i64")
	inst("java/security/spec/PSSParameterSpec", "getMGFParameters", "()Ljava/security/spec/AlgorithmParameterSpec;", "jc_pssspec_getMGFParameters", "i64")
	inst("java/security/spec/MGF1ParameterSpec", "<init>", "(Ljava/lang/String;)V", "jc_ecgenspec_init", "void", "i64")
	inst("java/security/spec/MGF1ParameterSpec", "getDigestAlgorithm", "()Ljava/lang/String;", "jc_ecgenspec_getName", "i64")
	inst("java/security/spec/RSAPublicKeySpec", "<init>", "(Ljava/math/BigInteger;Ljava/math/BigInteger;)V", "jc_rsakeyspec_init", "void", "i64", "i64")
	inst("java/security/spec/RSAPublicKeySpec", "getModulus", "()Ljava/math/BigInteger;", "jc_rsakeyspec_getModulus", "i64")
	inst("java/security/spec/RSAPublicKeySpec", "getPublicExponent", "()Ljava/math/BigInteger;", "jc_rsakeyspec_getPublicExponent", "i64")
	inst("java/security/spec/RSAPrivateKeySpec", "<init>", "(Ljava/math/BigInteger;Ljava/math/BigInteger;)V", "jc_rsakeyspec_init_priv", "void", "i64", "i64")
	inst("java/security/spec/RSAPrivateKeySpec", "getModulus", "()Ljava/math/BigInteger;", "jc_rsakeyspec_getModulus", "i64")
	inst("java/security/spec/RSAPrivateKeySpec", "getPrivateExponent", "()Ljava/math/BigInteger;", "jc_rsakeyspec_getPrivateExponent", "i64")
	inst("java/security/spec/ECPoint", "getAffineX", "()Ljava/math/BigInteger;", "jc_ecpoint_getAffineX", "i64")
	inst("java/security/spec/ECPoint", "getAffineY", "()Ljava/math/BigInteger;", "jc_ecpoint_getAffineY", "i64")
	inst("java/security/spec/ECParameterSpec", "getCurve", "()Ljava/security/spec/EllipticCurve;", "jc_ecparams_getCurve", "i64")
	static("java/security/AlgorithmParameters", "getInstance", "(Ljava/lang/String;)Ljava/security/AlgorithmParameters;", "jc_algparams_getInstance", "i64", "i64")
	static("java/security/AlgorithmParameters", "getInstance", "(Ljava/lang/String;Ljava/lang/String;)Ljava/security/AlgorithmParameters;", "jc_algparams_getInstance_provider", "i64", "i64", "i64")
	static("java/security/AlgorithmParameters", "getInstance", "(Ljava/lang/String;Ljava/security/Provider;)Ljava/security/AlgorithmParameters;", "jc_algparams_getInstance_provider", "i64", "i64", "i64")
	inst("java/security/AlgorithmParameters", "init", "(Ljava/security/spec/AlgorithmParameterSpec;)V", "jc_algparams_init_spec", "void", "i64")
	inst("java/security/AlgorithmParameters", "getParameterSpec", "(Ljava/lang/Class;)Ljava/security/spec/AlgorithmParameterSpec;", "jc_algparams_getParameterSpec", "i64", "i64")
	inst("java/security/AlgorithmParameters", "getEncoded", "()[B", "jc_algparams_getEncoded", "i64")
	inst("java/security/AlgorithmParameters", "getAlgorithm", "()Ljava/lang/String;", "jc_algparams_getAlgorithm", "i64")
	inst("java/security/AlgorithmParameters", "getProvider", "()Ljava/security/Provider;", "jc_algparams_getProvider", "i64")

	// Certificate / X509
	for _, owner := range []string{"java/security/cert/Certificate", "java/security/cert/X509Certificate"} {
		inst(owner, "getType", "()Ljava/lang/String;", "jc_x509_getType", "i64")
		inst(owner, "getEncoded", "()[B", "jc_x509_getEncoded", "i64")
		inst(owner, "verify", "(Ljava/security/PublicKey;)V", "jc_x509_verify", "void", "i64")
		inst(owner, "verify", "(Ljava/security/PublicKey;Ljava/lang/String;)V", "jc_x509_verify_provider", "void", "i64", "i64")
		inst(owner, "verify", "(Ljava/security/PublicKey;Ljava/security/Provider;)V", "jc_x509_verify_provider", "void", "i64", "i64")
		inst(owner, "equals", "(Ljava/lang/Object;)Z", "jc_x509_equals", "i32", "i64")
		inst(owner, "hashCode", "()I", "jc_x509_hashCode", "i32")
		inst(owner, "toString", "()Ljava/lang/String;", "jc_x509_toString", "i64")
	}
	x509 := []struct{ name, desc, sym, ret string }{
		{"getVersion", "()I", "jc_x509_getVersion", "i32"},
		{"getSerialNumber", "()Ljava/math/BigInteger;", "jc_x509_getSerialNumber", "i64"},
		{"getIssuerDN", "()Ljava/security/Principal;", "jc_x509_getIssuerDN", "i64"},
		{"getSubjectDN", "()Ljava/security/Principal;", "jc_x509_getSubjectDN", "i64"},
		{"getIssuerX500Principal", "()Ljavax/security/auth/x500/X500Principal;", "jc_x509_getIssuerX500", "i64"},
		{"getSubjectX500Principal", "()Ljavax/security/auth/x500/X500Principal;", "jc_x509_getSubjectX500", "i64"},
		{"getNotBefore", "()Ljava/util/Date;", "jc_x509_getNotBefore", "i64"},
		{"getNotAfter", "()Ljava/util/Date;", "jc_x509_getNotAfter", "i64"},
		{"checkValidity", "()V", "jc_x509_checkValidity", "void"},
		{"checkValidity", "(Ljava/util/Date;)V", "jc_x509_checkValidity_date", "void"},
		{"getTBSCertificate", "()[B", "jc_x509_getTBSCertificate", "i64"},
		{"getSignature", "()[B", "jc_x509_getSignature", "i64"},
		{"getSigAlgName", "()Ljava/lang/String;", "jc_x509_getSigAlgName", "i64"},
		{"getSigAlgOID", "()Ljava/lang/String;", "jc_x509_getSigAlgOID", "i64"},
		{"getPublicKey", "()Ljava/security/PublicKey;", "jc_x509_getPublicKey", "i64"},
		{"getBasicConstraints", "()I", "jc_x509_getBasicConstraints", "i32"},
		{"getKeyUsage", "()[Z", "jc_x509_getKeyUsage", "i64"},
		{"getExtensionValue", "(Ljava/lang/String;)[B", "jc_x509_getExtensionValue", "i64"},
		{"getSubjectAlternativeNames", "()Ljava/util/Collection;", "jc_x509_getSubjectAlternativeNames", "i64"},
		{"hasUnsupportedCriticalExtension", "()Z", "jc_x509_hasUnsupportedCriticalExtension", "i32"},
	}
	for _, m := range x509 {
		params := []string{}
		if m.desc == "(Ljava/util/Date;)V" || m.desc == "(Ljava/lang/String;)[B" {
			params = append(params, "i64")
		}
		inst("java/security/cert/X509Certificate", m.name, m.desc, m.sym, m.ret, params...)
	}
	static("java/security/cert/CertificateFactory", "getInstance", "(Ljava/lang/String;)Ljava/security/cert/CertificateFactory;", "jc_cf_getInstance", "i64", "i64")
	static("java/security/cert/CertificateFactory", "getInstance", "(Ljava/lang/String;Ljava/lang/String;)Ljava/security/cert/CertificateFactory;", "jc_cf_getInstance_provider", "i64", "i64", "i64")
	static("java/security/cert/CertificateFactory", "getInstance", "(Ljava/lang/String;Ljava/security/Provider;)Ljava/security/cert/CertificateFactory;", "jc_cf_getInstance_provider", "i64", "i64", "i64")
	inst("java/security/cert/CertificateFactory", "generateCertificate", "(Ljava/io/InputStream;)Ljava/security/cert/Certificate;", "jc_cf_generateCertificate", "i64", "i64")
	inst("java/security/cert/CertificateFactory", "generateCertificates", "(Ljava/io/InputStream;)Ljava/util/Collection;", "jc_cf_generateCertificates", "i64", "i64")
	inst("java/security/cert/CertificateFactory", "getType", "()Ljava/lang/String;", "jc_cf_getType", "i64")
	inst("java/security/cert/CertificateFactory", "getProvider", "()Ljava/security/Provider;", "jc_cf_getProvider", "i64")

	// X500Principal
	inst("javax/security/auth/x500/X500Principal", "<init>", "(Ljava/lang/String;)V", "jc_x500_init_str", "void", "i64")
	inst("javax/security/auth/x500/X500Principal", "<init>", "([B)V", "jc_x500_init_der", "void", "i64")
	inst("javax/security/auth/x500/X500Principal", "getName", "()Ljava/lang/String;", "jc_x500_getName", "i64")
	inst("javax/security/auth/x500/X500Principal", "getName", "(Ljava/lang/String;)Ljava/lang/String;", "jc_x500_getName_fmt", "i64", "i64")
	inst("javax/security/auth/x500/X500Principal", "getEncoded", "()[B", "jc_x500_getEncoded", "i64")
	inst("javax/security/auth/x500/X500Principal", "equals", "(Ljava/lang/Object;)Z", "jc_x500_equals", "i32", "i64")
	inst("javax/security/auth/x500/X500Principal", "hashCode", "()I", "jc_x500_hashCode", "i32")
	inst("javax/security/auth/x500/X500Principal", "toString", "()Ljava/lang/String;", "jc_x500_toString", "i64")
	inst("java/security/Principal", "getName", "()Ljava/lang/String;", "jc_x500_principal_getName", "i64")

	// KeyStore
	static("java/security/KeyStore", "getDefaultType", "()Ljava/lang/String;", "jc_keystore_getDefaultType", "i64")
	static("java/security/KeyStore", "getInstance", "(Ljava/lang/String;)Ljava/security/KeyStore;", "jc_keystore_getInstance", "i64", "i64")
	static("java/security/KeyStore", "getInstance", "(Ljava/lang/String;Ljava/lang/String;)Ljava/security/KeyStore;", "jc_keystore_getInstance_provider", "i64", "i64", "i64")
	static("java/security/KeyStore", "getInstance", "(Ljava/lang/String;Ljava/security/Provider;)Ljava/security/KeyStore;", "jc_keystore_getInstance_provider", "i64", "i64", "i64")
	inst("java/security/KeyStore", "load", "(Ljava/io/InputStream;[C)V", "jc_keystore_load", "void", "i64", "i64")
	with("java/security/KeyStore", "load", "(Ljava/io/InputStream;)V", "jc_keystore_load", "void", []string{"i64", "i64"}, "i64 0")
	inst("java/security/KeyStore", "store", "(Ljava/io/OutputStream;[C)V", "jc_keystore_store", "void", "i64", "i64")
	inst("java/security/KeyStore", "size", "()I", "jc_keystore_size", "i32")
	inst("java/security/KeyStore", "containsAlias", "(Ljava/lang/String;)Z", "jc_keystore_containsAlias", "i32", "i64")
	inst("java/security/KeyStore", "isKeyEntry", "(Ljava/lang/String;)Z", "jc_keystore_isKeyEntry", "i32", "i64")
	inst("java/security/KeyStore", "isCertificateEntry", "(Ljava/lang/String;)Z", "jc_keystore_isCertificateEntry", "i32", "i64")
	inst("java/security/KeyStore", "aliases", "()Ljava/util/Enumeration;", "jc_keystore_aliases", "i64")
	inst("java/security/KeyStore", "getKey", "(Ljava/lang/String;[C)Ljava/security/Key;", "jc_keystore_getKey", "i64", "i64", "i64")
	inst("java/security/KeyStore", "getCertificate", "(Ljava/lang/String;)Ljava/security/cert/Certificate;", "jc_keystore_getCertificate", "i64", "i64")
	inst("java/security/KeyStore", "getCertificateChain", "(Ljava/lang/String;)[Ljava/security/cert/Certificate;", "jc_keystore_getCertificateChain", "i64", "i64")
	inst("java/security/KeyStore", "getCreationDate", "(Ljava/lang/String;)Ljava/util/Date;", "jc_keystore_getCreationDate", "i64", "i64")
	inst("java/security/KeyStore", "getCertificateAlias", "(Ljava/security/cert/Certificate;)Ljava/lang/String;", "jc_keystore_getCertificateAlias", "i64", "i64")
	inst("java/security/KeyStore", "setKeyEntry", "(Ljava/lang/String;Ljava/security/Key;[C[Ljava/security/cert/Certificate;)V", "jc_keystore_setKeyEntry", "void", "i64", "i64", "i64", "i64")
	inst("java/security/KeyStore", "setCertificateEntry", "(Ljava/lang/String;Ljava/security/cert/Certificate;)V", "jc_keystore_setCertificateEntry", "void", "i64", "i64")
	inst("java/security/KeyStore", "deleteEntry", "(Ljava/lang/String;)V", "jc_keystore_deleteEntry", "void", "i64")
	inst("java/security/KeyStore", "clear", "()V", "jc_keystore_clear", "void")
	inst("java/security/KeyStore", "getType", "()Ljava/lang/String;", "jc_keystore_getType", "i64")
	inst("java/security/KeyStore", "getProvider", "()Ljava/security/Provider;", "jc_keystore_getProvider", "i64")

	// Security / Provider
	static("java/security/Security", "getProviders", "()[Ljava/security/Provider;", "jc_security_getProviders", "i64")
	static("java/security/Security", "getProviders", "(Ljava/lang/String;)[Ljava/security/Provider;", "jc_security_getProviders_filter", "i64", "i64")
	static("java/security/Security", "getProvider", "(Ljava/lang/String;)Ljava/security/Provider;", "jc_security_getProvider", "i64", "i64")
	static("java/security/Security", "getAlgorithms", "(Ljava/lang/String;)Ljava/util/Set;", "jc_security_getAlgorithms", "i64", "i64")
	static("java/security/Security", "getProperty", "(Ljava/lang/String;)Ljava/lang/String;", "jc_security_getProperty", "i64", "i64")
	static("java/security/Security", "setProperty", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_security_setProperty", "void", "i64", "i64")
	static("java/security/Security", "addProvider", "(Ljava/security/Provider;)I", "jc_security_addProvider", "i32", "i64")
	static("java/security/Security", "insertProviderAt", "(Ljava/security/Provider;I)I", "jc_security_insertProviderAt", "i32", "i64", "i32")
	static("java/security/Security", "removeProvider", "(Ljava/lang/String;)V", "jc_security_removeProvider", "void", "i64")
	add("java/security/Provider", "<init>", "(Ljava/lang/String;DLjava/lang/String;)V", &Intrinsic{Sym: "jc_provider_init_obj", Ret: "void", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true, Requires: cryptoReq})
	add("java/security/Provider", "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", &Intrinsic{Sym: "jc_provider_init_obj_str", Ret: "void", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true, Requires: cryptoReq})
	inst("java/security/Provider", "getName", "()Ljava/lang/String;", "jc_provider_getName", "i64")
	inst("java/security/Provider", "getInfo", "()Ljava/lang/String;", "jc_provider_getInfo", "i64")
	inst("java/security/Provider", "getVersion", "()D", "jc_provider_getVersionD", "i64")
	inst("java/security/Provider", "getVersionStr", "()Ljava/lang/String;", "jc_provider_getVersionStr", "i64")
	inst("java/security/Provider", "toString", "()Ljava/lang/String;", "jc_provider_toString", "i64")
	inst("java/security/Provider", "equals", "(Ljava/lang/Object;)Z", "jc_provider_equals", "i32", "i64")
	inst("java/security/Provider", "hashCode", "()I", "jc_provider_hashCode", "i32")
	inst("java/security/Provider", "getService", "(Ljava/lang/String;Ljava/lang/String;)Ljava/security/Provider$Service;", "jc_provider_getService", "i64", "i64", "i64")
	inst("java/security/Provider", "getProperty", "(Ljava/lang/String;)Ljava/lang/String;", "jc_provider_getProperty", "i64", "i64")
	inst("java/security/Provider", "put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_provider_put", "i64", "i64", "i64")
	inst("java/security/Provider", "get", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_provider_getPropObj", "i64", "i64")
	inst("java/security/Provider", "remove", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_provider_removeProp", "i64", "i64")
	inst("java/security/Provider", "clear", "()V", "jc_provider_clear", "void")
	inst("java/security/Provider", "isRegistered", "()Z", "jc_provider_isRegistered", "i32")
	inst("java/security/Provider", "getServices", "()Ljava/util/Set;", "jc_provider_getServices", "i64")
	inst("java/security/Provider$Service", "getType", "()Ljava/lang/String;", "jc_provider_service_getType", "i64")
	inst("java/security/Provider$Service", "getAlgorithm", "()Ljava/lang/String;", "jc_provider_service_getAlgorithm", "i64")
	inst("java/security/Provider$Service", "getProvider", "()Ljava/security/Provider;", "jc_provider_service_getProvider", "i64")
	inst("java/security/Provider$Service", "getClassName", "()Ljava/lang/String;", "jc_provider_service_getClassName", "i64")
	inst("java/security/Provider$Service", "newInstance", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_provider_service_newInstance", "i64", "i64")
	inst("java/security/Provider$Service", "supportsParameter", "(Ljava/lang/Object;)Z", "jc_provider_service_supportsParameter", "i32", "i64")
	inst("java/security/Provider$Service", "toString", "()Ljava/lang/String;", "jc_provider_service_toString", "i64")

	// JSSE TrustManagerFactory / default cacerts truststore
	static("javax/net/ssl/TrustManagerFactory", "getDefaultAlgorithm", "()Ljava/lang/String;", "jc_tmf_getDefaultAlgorithm", "i64")
	static("javax/net/ssl/TrustManagerFactory", "getInstance", "(Ljava/lang/String;)Ljavax/net/ssl/TrustManagerFactory;", "jc_tmf_getInstance", "i64", "i64")
	static("javax/net/ssl/TrustManagerFactory", "getInstance", "(Ljava/lang/String;Ljava/lang/String;)Ljavax/net/ssl/TrustManagerFactory;", "jc_tmf_getInstance_provider", "i64", "i64", "i64")
	static("javax/net/ssl/TrustManagerFactory", "getInstance", "(Ljava/lang/String;Ljava/security/Provider;)Ljavax/net/ssl/TrustManagerFactory;", "jc_tmf_getInstance_provider", "i64", "i64", "i64")
	inst("javax/net/ssl/TrustManagerFactory", "getAlgorithm", "()Ljava/lang/String;", "jc_tmf_getAlgorithm", "i64")
	inst("javax/net/ssl/TrustManagerFactory", "getProvider", "()Ljava/security/Provider;", "jc_tmf_getProvider", "i64")
	inst("javax/net/ssl/TrustManagerFactory", "init", "(Ljava/security/KeyStore;)V", "jc_tmf_init_ks", "void", "i64")
	inst("javax/net/ssl/TrustManagerFactory", "init", "(Ljavax/net/ssl/ManagerFactoryParameters;)V", "jc_tmf_init_params", "void", "i64")
	inst("javax/net/ssl/TrustManagerFactory", "getTrustManagers", "()[Ljavax/net/ssl/TrustManager;", "jc_tmf_getTrustManagers", "i64")
	inst("javax/net/ssl/X509TrustManager", "getAcceptedIssuers", "()[Ljava/security/cert/X509Certificate;", "jc_tm_getAcceptedIssuers", "i64")
	inst("javax/net/ssl/X509TrustManager", "checkServerTrusted", "([Ljava/security/cert/X509Certificate;Ljava/lang/String;)V", "jc_tm_checkServerTrusted", "void", "i64", "i64")
	inst("javax/net/ssl/X509TrustManager", "checkClientTrusted", "([Ljava/security/cert/X509Certificate;Ljava/lang/String;)V", "jc_tm_checkClientTrusted", "void", "i64", "i64")
}

func declareCryptoRuntime(m *llvm.Module) {
	type fn struct {
		name   string
		ret    string
		params []string
	}
	list := []fn{
		{"jc_md_getInstance", "i64", []string{"i64"}}, {"jc_md_getInstance_provider", "i64", []string{"i64", "i64"}},
		{"jc_md_update_byte", "void", []string{"i64", "i32"}}, {"jc_md_update_range", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_md_digest", "i64", []string{"i64"}}, {"jc_md_digest_input", "i64", []string{"i64", "i64"}},
		{"jc_md_digest_into_arr", "i64", []string{"i64", "i64"}}, {"jc_md_digest_into", "i32", []string{"i64", "i64", "i32", "i32"}},
		{"jc_md_reset", "void", []string{"i64"}}, {"jc_md_getAlgorithm", "i64", []string{"i64"}},
		{"jc_md_getDigestLength", "i32", []string{"i64"}}, {"jc_md_isEqual", "i32", []string{"i64", "i64"}},
		{"jc_md_clone", "i64", []string{"i64"}}, {"jc_md_getProvider", "i64", []string{"i64"}},
		{"jc_md_update_bb", "void", []string{"i64", "i64"}},
		{"jc_securerandom_getInstance", "i64", []string{"i64"}}, {"jc_securerandom_getInstance_provider", "i64", []string{"i64", "i64"}},
		{"jc_securerandom_getInstanceStrong", "i64", nil}, {"jc_securerandom_getSeed_static", "i64", []string{"i32"}},
		{"jc_securerandom_init", "void", []string{"i64"}}, {"jc_securerandom_init_seed", "void", []string{"i64", "i64"}},
		{"jc_securerandom_init_seed_alg", "void", []string{"i64", "i64", "i64"}}, {"jc_securerandom_setSeed", "void", []string{"i64", "i64"}},
		{"jc_securerandom_nextBytes", "void", []string{"i64", "i64"}}, {"jc_securerandom_generateSeed", "i64", []string{"i64", "i32"}},
		{"jc_securerandom_nextInt", "i32", []string{"i64"}}, {"jc_securerandom_nextIntBound", "i32", []string{"i64", "i32"}},
		{"jc_securerandom_nextLong", "i64", []string{"i64"}}, {"jc_securerandom_nextBoolean", "i32", []string{"i64"}},
		{"jc_securerandom_nextDouble", "i64", []string{"i64"}}, {"jc_securerandom_nextFloat", "i64", []string{"i64"}},
		{"jc_securerandom_getProvider", "i64", []string{"i64"}}, {"jc_cstr_native_random", "i64", []string{"i64"}},
		{"jc_mac_getInstance", "i64", []string{"i64"}}, {"jc_mac_getInstance_provider", "i64", []string{"i64", "i64"}},
		{"jc_mac_init", "void", []string{"i64", "i64"}}, {"jc_mac_init_spec", "void", []string{"i64", "i64", "i64"}},
		{"jc_mac_update_byte", "void", []string{"i64", "i32"}}, {"jc_mac_update_range", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_mac_doFinal", "i64", []string{"i64"}}, {"jc_mac_doFinal_input", "i64", []string{"i64", "i64"}},
		{"jc_mac_doFinal_arr", "i64", []string{"i64", "i64"}}, {"jc_mac_doFinal_into", "i32", []string{"i64", "i64", "i32", "i32"}},
		{"jc_mac_doFinal_to", "void", []string{"i64", "i64", "i32"}}, {"jc_mac_reset", "void", []string{"i64"}},
		{"jc_mac_getMacLength", "i32", []string{"i64"}}, {"jc_mac_getAlgorithm", "i64", []string{"i64"}},
		{"jc_mac_getProvider", "i64", []string{"i64"}},
		{"jc_mac_update_bb", "void", []string{"i64", "i64"}},
		{"jc_cipher_getInstance", "i64", []string{"i64"}}, {"jc_cipher_getInstance_provider", "i64", []string{"i64", "i64"}},
		{"jc_cipher_init_key", "void", []string{"i64", "i32", "i64"}}, {"jc_cipher_init_key_rand", "void", []string{"i64", "i32", "i64", "i64"}},
		{"jc_cipher_init_spec", "void", []string{"i64", "i32", "i64", "i64"}}, {"jc_cipher_init_spec_rand", "void", []string{"i64", "i32", "i64", "i64", "i64"}},
		{"jc_cipher_init_params", "void", []string{"i64", "i32", "i64", "i64"}}, {"jc_cipher_init_params_rand", "void", []string{"i64", "i32", "i64", "i64", "i64"}},
		{"jc_cipher_init_cert", "void", []string{"i64", "i32", "i64"}}, {"jc_cipher_init_cert_rand", "void", []string{"i64", "i32", "i64", "i64"}},
		{"jc_cipher_update", "i64", []string{"i64", "i64", "i32", "i32"}}, {"jc_cipher_update_bb", "i32", []string{"i64", "i64", "i64"}},
		{"jc_cipher_update_into", "i32", []string{"i64", "i64", "i32", "i32", "i64", "i32"}},
		{"jc_cipher_doFinal", "i64", []string{"i64", "i64", "i32", "i32"}}, {"jc_cipher_doFinal0", "i64", []string{"i64"}},
		{"jc_cipher_doFinal_into", "i32", []string{"i64", "i64", "i32", "i32", "i64", "i32"}},
		{"jc_cipher_getBlockSize", "i32", []string{"i64"}}, {"jc_cipher_getOutputSize", "i32", []string{"i64", "i32"}},
		{"jc_cipher_getIV", "i64", []string{"i64"}}, {"jc_cipher_getAlgorithm", "i64", []string{"i64"}},
		{"jc_cipher_getProvider", "i64", []string{"i64"}}, {"jc_cipher_getParameters", "i64", []string{"i64"}},
		{"jc_cipher_update_aad_arr", "void", []string{"i64", "i64"}}, {"jc_cipher_update_aad", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_keygenerator_getInstance", "i64", []string{"i64"}}, {"jc_keygenerator_getInstance_provider", "i64", []string{"i64", "i64"}},
		{"jc_keygenerator_init", "void", []string{"i64", "i32"}}, {"jc_keygenerator_init_rand", "void", []string{"i64", "i32", "i64"}},
		{"jc_keygenerator_generateKey", "i64", []string{"i64"}}, {"jc_keygenerator_getAlgorithm", "i64", []string{"i64"}},
		{"jc_keygenerator_getProvider", "i64", []string{"i64"}},
		{"jc_key_getAlgorithm", "i64", []string{"i64"}}, {"jc_key_getFormat2", "i64", []string{"i64"}},
		{"jc_key_getEncoded", "i64", []string{"i64"}}, {"jc_key_equals", "i32", []string{"i64", "i64"}},
		{"jc_key_hashCode", "i32", []string{"i64"}}, {"jc_key_toString", "i64", []string{"i64"}},
		{"jc_rsa_getModulus", "i64", []string{"i64"}}, {"jc_rsa_getPublicExponent", "i64", []string{"i64"}},
		{"jc_rsa_getPrivateExponent", "i64", []string{"i64"}}, {"jc_rsa_getPrimeP", "i64", []string{"i64"}},
		{"jc_rsa_getPrimeQ", "i64", []string{"i64"}}, {"jc_rsa_getPrimeExponentP", "i64", []string{"i64"}},
		{"jc_rsa_getPrimeExponentQ", "i64", []string{"i64"}}, {"jc_rsa_getCrtCoefficient", "i64", []string{"i64"}},
		{"jc_rsa_getParams", "i64", []string{"i64"}}, {"jc_ec_getS", "i64", []string{"i64"}},
		{"jc_ec_getW", "i64", []string{"i64"}}, {"jc_ec_getParams", "i64", []string{"i64"}},
		{"jc_keypair_getPublic", "i64", []string{"i64"}}, {"jc_keypair_getPrivate", "i64", []string{"i64"}},
		{"jc_kpg_getInstance", "i64", []string{"i64"}}, {"jc_kpg_getInstance_provider", "i64", []string{"i64", "i64"}},
		{"jc_kpg_initialize", "void", []string{"i64", "i32"}}, {"jc_kpg_initialize_rand", "void", []string{"i64", "i32", "i64"}},
		{"jc_kpg_initialize_spec", "void", []string{"i64", "i64"}}, {"jc_kpg_initialize_spec_rand", "void", []string{"i64", "i64", "i64"}},
		{"jc_kpg_generateKeyPair", "i64", []string{"i64"}}, {"jc_kpg_getAlgorithm", "i64", []string{"i64"}},
		{"jc_kpg_getProvider_impl", "i64", []string{"i64"}},
		{"jc_kf_getInstance", "i64", []string{"i64"}}, {"jc_kf_getInstance_provider", "i64", []string{"i64", "i64"}},
		{"jc_kf_generatePublic", "i64", []string{"i64", "i64"}}, {"jc_kf_generatePrivate", "i64", []string{"i64", "i64"}},
		{"jc_kf_getKeySpec", "i64", []string{"i64", "i64", "i64"}}, {"jc_kf_translateKey", "i64", []string{"i64", "i64"}},
		{"jc_kf_getAlgorithm", "i64", []string{"i64"}}, {"jc_kf_getProvider_impl", "i64", []string{"i64"}},
		{"jc_sig_getInstance", "i64", []string{"i64"}}, {"jc_sig_getInstance_provider", "i64", []string{"i64", "i64"}},
		{"jc_sig_initSign", "void", []string{"i64", "i64"}}, {"jc_sig_initSign_rand", "void", []string{"i64", "i64", "i64"}},
		{"jc_sig_initVerify", "void", []string{"i64", "i64"}}, {"jc_sig_initVerify_cert", "void", []string{"i64", "i64"}},
		{"jc_sig_update_byte", "void", []string{"i64", "i32"}}, {"jc_sig_update_range", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_sig_sign", "i64", []string{"i64"}}, {"jc_sig_sign_into", "i32", []string{"i64", "i64", "i32", "i32"}},
		{"jc_sig_verify", "i32", []string{"i64", "i64", "i32", "i32"}}, {"jc_sig_verify_arr", "i32", []string{"i64", "i64"}},
		{"jc_sig_reset", "void", []string{"i64"}}, {"jc_sig_getAlgorithm", "i64", []string{"i64"}},
		{"jc_sig_getProvider_impl", "i64", []string{"i64"}}, {"jc_sig_setParameter", "void", []string{"i64", "i64"}},
		{"jc_sig_update_bb", "void", []string{"i64", "i64"}},
		{"jc_secretkeyspec_init_simple", "void", []string{"i64", "i64", "i64"}}, {"jc_secretkeyspec_init", "void", []string{"i64", "i64", "i32", "i32", "i64"}},
		{"jc_paramspec_init_iv_simple", "void", []string{"i64", "i64"}}, {"jc_paramspec_init_iv", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_paramspec_getIV", "i64", []string{"i64"}},
		{"jc_gcmspec_init_simple", "void", []string{"i64", "i32", "i64"}}, {"jc_gcmspec_init", "void", []string{"i64", "i32", "i64", "i32", "i32"}},
		{"jc_gcmspec_getTLen", "i32", []string{"i64"}},
		{"jc_encodedspec_init", "void", []string{"i64", "i64"}}, {"jc_encodedspec_getEncoded", "i64", []string{"i64"}},
		{"jc_cstr_x509", "i64", []string{"i64"}}, {"jc_cstr_pkcs8", "i64", []string{"i64"}},
		{"jc_ecgenspec_init", "void", []string{"i64", "i64"}}, {"jc_ecgenspec_getName", "i64", []string{"i64"}},
		{"jc_pssspec_init_full", "void", []string{"i64", "i64", "i64", "i64", "i32", "i32"}},
		{"jc_pssspec_getSaltLength", "i32", []string{"i64"}}, {"jc_pssspec_getDigestAlgorithm", "i64", []string{"i64"}},
		{"jc_pssspec_getMGFParameters", "i64", []string{"i64"}},
		{"jc_mgf1spec_const", "i64", []string{"i32"}},
		{"jc_rsakeyspec_init", "void", []string{"i64", "i64", "i64"}}, {"jc_rsakeyspec_init_priv", "void", []string{"i64", "i64", "i64"}},
		{"jc_rsakeyspec_getModulus", "i64", []string{"i64"}}, {"jc_rsakeyspec_getPublicExponent", "i64", []string{"i64"}},
		{"jc_rsakeyspec_getPrivateExponent", "i64", []string{"i64"}},
		{"jc_ecpoint_getAffineX", "i64", []string{"i64"}}, {"jc_ecpoint_getAffineY", "i64", []string{"i64"}},
		{"jc_ecparams_getCurve", "i64", []string{"i64"}},
		{"jc_algparams_getInstance", "i64", []string{"i64"}}, {"jc_algparams_getInstance_provider", "i64", []string{"i64", "i64"}},
		{"jc_algparams_init_spec", "void", []string{"i64", "i64"}}, {"jc_algparams_getParameterSpec", "i64", []string{"i64", "i64"}},
		{"jc_algparams_getEncoded", "i64", []string{"i64"}}, {"jc_algparams_getAlgorithm", "i64", []string{"i64"}},
		{"jc_algparams_getProvider", "i64", []string{"i64"}},
		{"jc_x500_init_str", "void", []string{"i64", "i64"}}, {"jc_x500_init_der", "void", []string{"i64", "i64"}},
		{"jc_x500_getName", "i64", []string{"i64"}}, {"jc_x500_getName_fmt", "i64", []string{"i64", "i64"}},
		{"jc_x500_getEncoded", "i64", []string{"i64"}}, {"jc_x500_equals", "i32", []string{"i64", "i64"}},
		{"jc_x500_hashCode", "i32", []string{"i64"}}, {"jc_x500_toString", "i64", []string{"i64"}},
		{"jc_x500_principal_getName", "i64", []string{"i64"}},
		{"jc_x509_getType", "i64", []string{"i64"}}, {"jc_x509_getEncoded", "i64", []string{"i64"}},
		{"jc_x509_verify", "void", []string{"i64", "i64"}}, {"jc_x509_verify_provider", "void", []string{"i64", "i64", "i64"}},
		{"jc_x509_equals", "i32", []string{"i64", "i64"}}, {"jc_x509_hashCode", "i32", []string{"i64"}},
		{"jc_x509_toString", "i64", []string{"i64"}}, {"jc_x509_getVersion", "i32", []string{"i64"}},
		{"jc_x509_getSerialNumber", "i64", []string{"i64"}}, {"jc_x509_getIssuerDN", "i64", []string{"i64"}},
		{"jc_x509_getSubjectDN", "i64", []string{"i64"}}, {"jc_x509_getIssuerX500", "i64", []string{"i64"}},
		{"jc_x509_getSubjectX500", "i64", []string{"i64"}}, {"jc_x509_getNotBefore", "i64", []string{"i64"}},
		{"jc_x509_getNotAfter", "i64", []string{"i64"}}, {"jc_x509_checkValidity", "void", []string{"i64"}},
		{"jc_x509_checkValidity_date", "void", []string{"i64", "i64"}}, {"jc_x509_getTBSCertificate", "i64", []string{"i64"}},
		{"jc_x509_getSignature", "i64", []string{"i64"}}, {"jc_x509_getSigAlgName", "i64", []string{"i64"}},
		{"jc_x509_getSigAlgOID", "i64", []string{"i64"}}, {"jc_x509_getPublicKey", "i64", []string{"i64"}},
		{"jc_x509_getBasicConstraints", "i32", []string{"i64"}}, {"jc_x509_getKeyUsage", "i64", []string{"i64"}},
		{"jc_x509_getExtensionValue", "i64", []string{"i64", "i64"}}, {"jc_x509_getSubjectAlternativeNames", "i64", []string{"i64"}},
		{"jc_x509_hasUnsupportedCriticalExtension", "i32", []string{"i64"}},
		{"jc_cf_getInstance", "i64", []string{"i64"}}, {"jc_cf_getInstance_provider", "i64", []string{"i64", "i64"}},
		{"jc_cf_generateCertificate", "i64", []string{"i64", "i64"}}, {"jc_cf_generateCertificates", "i64", []string{"i64", "i64"}},
		{"jc_cf_getType", "i64", []string{"i64"}}, {"jc_cf_getProvider", "i64", []string{"i64"}},
		{"jc_keystore_getDefaultType", "i64", nil}, {"jc_keystore_getInstance", "i64", []string{"i64"}},
		{"jc_keystore_getInstance_provider", "i64", []string{"i64", "i64"}}, {"jc_keystore_getType", "i64", []string{"i64"}},
		{"jc_keystore_load", "void", []string{"i64", "i64", "i64"}}, {"jc_keystore_store", "void", []string{"i64", "i64", "i64"}},
		{"jc_keystore_size", "i32", []string{"i64"}}, {"jc_keystore_containsAlias", "i32", []string{"i64", "i64"}},
		{"jc_keystore_isKeyEntry", "i32", []string{"i64", "i64"}}, {"jc_keystore_isCertificateEntry", "i32", []string{"i64", "i64"}},
		{"jc_keystore_aliases", "i64", []string{"i64"}}, {"jc_keystore_getKey", "i64", []string{"i64", "i64", "i64"}},
		{"jc_keystore_getCertificate", "i64", []string{"i64", "i64"}}, {"jc_keystore_getCertificateChain", "i64", []string{"i64", "i64"}},
		{"jc_keystore_getCreationDate", "i64", []string{"i64", "i64"}}, {"jc_keystore_getCertificateAlias", "i64", []string{"i64", "i64"}},
		{"jc_keystore_setKeyEntry", "void", []string{"i64", "i64", "i64", "i64", "i64"}},
		{"jc_keystore_setCertificateEntry", "void", []string{"i64", "i64", "i64"}},
		{"jc_keystore_deleteEntry", "void", []string{"i64", "i64"}}, {"jc_keystore_clear", "void", []string{"i64"}},
		{"jc_keystore_getProvider", "i64", []string{"i64"}},
		{"jc_security_getProviders", "i64", nil}, {"jc_security_getProviders_filter", "i64", []string{"i64"}},
		{"jc_security_getProvider", "i64", []string{"i64"}}, {"jc_security_getAlgorithms", "i64", []string{"i64"}},
		{"jc_security_getProperty", "i64", []string{"i64"}},
		{"jc_security_setProperty", "void", []string{"i64", "i64"}},
		{"jc_security_addProvider", "i32", []string{"i64"}},
		{"jc_security_insertProviderAt", "i32", []string{"i64", "i32"}},
		{"jc_security_removeProvider", "void", []string{"i64"}},
		{"jc_security_validate_provider", "i64", []string{"i64", "i64", "i64", "i64"}},
		{"jc_provider_init_obj", "void", []string{"i64", "i64", "i64", "i64"}},
		{"jc_provider_init_obj_str", "void", []string{"i64", "i64", "i64", "i64"}},
		{"jc_provider_put", "i64", []string{"i64", "i64", "i64"}},
		{"jc_provider_getPropObj", "i64", []string{"i64", "i64"}},
		{"jc_provider_removeProp", "i64", []string{"i64", "i64"}},
		{"jc_provider_clear", "void", []string{"i64"}},
		{"jc_tmf_getDefaultAlgorithm", "i64", nil},
		{"jc_tmf_getInstance", "i64", []string{"i64"}},
		{"jc_tmf_getInstance_provider", "i64", []string{"i64", "i64"}},
		{"jc_tmf_getAlgorithm", "i64", []string{"i64"}},
		{"jc_tmf_getProvider", "i64", []string{"i64"}},
		{"jc_tmf_init_ks", "void", []string{"i64", "i64"}},
		{"jc_tmf_init_params", "void", []string{"i64", "i64"}},
		{"jc_tmf_getTrustManagers", "i64", []string{"i64"}},
		{"jc_tm_getAcceptedIssuers", "i64", []string{"i64"}},
		{"jc_tm_checkServerTrusted", "void", []string{"i64", "i64", "i64"}},
		{"jc_tm_checkClientTrusted", "void", []string{"i64", "i64", "i64"}},
		{"jc_provider_getName", "i64", []string{"i64"}}, {"jc_provider_getInfo", "i64", []string{"i64"}},
		{"jc_provider_getVersionD", "i64", []string{"i64"}}, {"jc_provider_getVersionStr", "i64", []string{"i64"}},
		{"jc_provider_toString", "i64", []string{"i64"}}, {"jc_provider_equals", "i32", []string{"i64", "i64"}},
		{"jc_provider_hashCode", "i32", []string{"i64"}}, {"jc_provider_getService", "i64", []string{"i64", "i64", "i64"}},
		{"jc_provider_getProperty", "i64", []string{"i64", "i64"}}, {"jc_provider_isRegistered", "i32", []string{"i64"}},
		{"jc_provider_getServices", "i64", []string{"i64"}},
		{"jc_provider_service_getType", "i64", []string{"i64"}}, {"jc_provider_service_getAlgorithm", "i64", []string{"i64"}},
		{"jc_provider_service_getProvider", "i64", []string{"i64"}}, {"jc_provider_service_getClassName", "i64", []string{"i64"}},
		{"jc_provider_service_newInstance", "i64", []string{"i64", "i64"}},
		{"jc_provider_service_supportsParameter", "i32", []string{"i64", "i64"}},
		{"jc_provider_service_toString", "i64", []string{"i64"}},
	}
	for _, f := range list {
		m.Extern(f.name, f.ret, f.params, false)
	}
}
