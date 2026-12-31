package compile

import "strings"

// Optional-dependency and Minecraft bootstrap compatibility surface.
//
// Minecraft bundles Log4j 2 but Netty also links its optional Log4j 1.2
// backend. The bridge below models the small org.apache.log4j API surface as
// no-op logging so the optional path links without a Log4j 1.2 jar.
//
// Netty's tcnative/zstd/brotli native backends are optional. Their API classes
// and methods are provided as tolerant stubs whose native loaders fail, which
// keeps Netty on its JDK fallback paths instead of treating a stub as a working
// native library. Callback interfaces are present so compiled Netty classes
// verify unchanged.

type mcMethod struct {
	owner, name, desc string
}

var mcTCNativeMethods = []mcMethod{
	{"io/netty/internal/tcnative/Buffer", "address", "(Ljava/nio/ByteBuffer;)J"},
	{"io/netty/internal/tcnative/CertificateVerifier", "<init>", "()V"},
	{"io/netty/internal/tcnative/Library", "initialize", "(Ljava/lang/String;Ljava/lang/String;)Z"},
	{"io/netty/internal/tcnative/SSL", "bioClearByteBuffer", "(J)V"},
	{"io/netty/internal/tcnative/SSL", "bioLengthByteBuffer", "(J)I"},
	{"io/netty/internal/tcnative/SSL", "bioLengthNonApplication", "(J)I"},
	{"io/netty/internal/tcnative/SSL", "bioNewByteBuffer", "(JI)J"},
	{"io/netty/internal/tcnative/SSL", "bioSetByteBuffer", "(JJIZ)V"},
	{"io/netty/internal/tcnative/SSL", "bioSetFd", "(JI)V"},
	{"io/netty/internal/tcnative/SSL", "bioWrite", "(JJI)I"},
	{"io/netty/internal/tcnative/SSL", "clearError", "()V"},
	{"io/netty/internal/tcnative/SSL", "clearOptions", "(JI)V"},
	{"io/netty/internal/tcnative/SSL", "doHandshake", "(J)I"},
	{"io/netty/internal/tcnative/SSL", "enableOcsp", "(J)V"},
	{"io/netty/internal/tcnative/SSL", "freeBIO", "(J)V"},
	{"io/netty/internal/tcnative/SSL", "freePrivateKey", "(J)V"},
	{"io/netty/internal/tcnative/SSL", "freeSSL", "(J)V"},
	{"io/netty/internal/tcnative/SSL", "freeX509Chain", "(J)V"},
	{"io/netty/internal/tcnative/SSL", "getAlpnSelected", "(J)Ljava/lang/String;"},
	{"io/netty/internal/tcnative/SSL", "getCipherForSSL", "(J)Ljava/lang/String;"},
	{"io/netty/internal/tcnative/SSL", "getCiphers", "(J)[Ljava/lang/String;"},
	{"io/netty/internal/tcnative/SSL", "getError", "(JI)I"},
	{"io/netty/internal/tcnative/SSL", "getErrorString", "(J)Ljava/lang/String;"},
	{"io/netty/internal/tcnative/SSL", "getHandshakeCount", "(J)I"},
	{"io/netty/internal/tcnative/SSL", "getLastErrorNumber", "()I"},
	{"io/netty/internal/tcnative/SSL", "getMaxWrapOverhead", "(J)I"},
	{"io/netty/internal/tcnative/SSL", "getMode", "(J)I"},
	{"io/netty/internal/tcnative/SSL", "getNextProtoNegotiated", "(J)Ljava/lang/String;"},
	{"io/netty/internal/tcnative/SSL", "getOptions", "(J)I"},
	{"io/netty/internal/tcnative/SSL", "getPeerCertChain", "(J)[[B"},
	{"io/netty/internal/tcnative/SSL", "getPeerCertificate", "(J)[B"},
	{"io/netty/internal/tcnative/SSL", "getSessionId", "(J)[B"},
	{"io/netty/internal/tcnative/SSL", "getShutdown", "(J)I"},
	{"io/netty/internal/tcnative/SSL", "getTask", "(J)Ljava/lang/Runnable;"},
	{"io/netty/internal/tcnative/SSL", "getTime", "(J)J"},
	{"io/netty/internal/tcnative/SSL", "getVersion", "(J)Ljava/lang/String;"},
	{"io/netty/internal/tcnative/SSL", "isInInit", "(J)I"},
	{"io/netty/internal/tcnative/SSL", "newMemBIO", "()J"},
	{"io/netty/internal/tcnative/SSL", "newSSL", "(JZ)J"},
	{"io/netty/internal/tcnative/SSL", "parsePrivateKey", "(JLjava/lang/String;)J"},
	{"io/netty/internal/tcnative/SSL", "parseX509Chain", "(J)J"},
	{"io/netty/internal/tcnative/SSL", "readFromSSL", "(JJI)I"},
	{"io/netty/internal/tcnative/SSL", "setCipherSuites", "(JLjava/lang/String;Z)Z"},
	{"io/netty/internal/tcnative/SSL", "setCurvesList", "(J[Ljava/lang/String;)Z"},
	{"io/netty/internal/tcnative/SSL", "setKeyMaterial", "(JJJ)V"},
	{"io/netty/internal/tcnative/SSL", "setMode", "(JI)I"},
	{"io/netty/internal/tcnative/SSL", "setOptions", "(JI)V"},
	{"io/netty/internal/tcnative/SSL", "setRenegotiateMode", "(JI)V"},
	{"io/netty/internal/tcnative/SSL", "setSession", "(JJ)Z"},
	{"io/netty/internal/tcnative/SSL", "setTlsExtHostName", "(JLjava/lang/String;)V"},
	{"io/netty/internal/tcnative/SSL", "setVerify", "(JII)V"},
	{"io/netty/internal/tcnative/SSL", "shutdownSSL", "(J)I"},
	{"io/netty/internal/tcnative/SSL", "sslPending", "(J)I"},
	{"io/netty/internal/tcnative/SSL", "version", "()I"},
	{"io/netty/internal/tcnative/SSL", "versionString", "()Ljava/lang/String;"},
	{"io/netty/internal/tcnative/SSLContext", "addCertificateCompressionAlgorithm", "(JILio/netty/internal/tcnative/CertificateCompressionAlgo;)I"},
	{"io/netty/internal/tcnative/SSLContext", "clearOptions", "(JI)V"},
	{"io/netty/internal/tcnative/SSLContext", "disableOcsp", "(J)V"},
	{"io/netty/internal/tcnative/SSLContext", "enableOcsp", "(JZ)V"},
	{"io/netty/internal/tcnative/SSLContext", "free", "(J)I"},
	{"io/netty/internal/tcnative/SSLContext", "getMode", "(J)I"},
	{"io/netty/internal/tcnative/SSLContext", "getOptions", "(J)I"},
	{"io/netty/internal/tcnative/SSLContext", "make", "(II)J"},
	{"io/netty/internal/tcnative/SSLContext", "setAlpnProtos", "(J[Ljava/lang/String;I)V"},
	{"io/netty/internal/tcnative/SSLContext", "setCACertificateBio", "(JJ)Z"},
	{"io/netty/internal/tcnative/SSLContext", "setCertVerifyCallback", "(JLio/netty/internal/tcnative/CertificateVerifier;)V"},
	{"io/netty/internal/tcnative/SSLContext", "setCertificateBio", "(JJJLjava/lang/String;)Z"},
	{"io/netty/internal/tcnative/SSLContext", "setCertificateCallback", "(JLio/netty/internal/tcnative/CertificateCallback;)V"},
	{"io/netty/internal/tcnative/SSLContext", "setCertificateChainBio", "(JJZ)Z"},
	{"io/netty/internal/tcnative/SSLContext", "setCipherSuite", "(JLjava/lang/String;Z)Z"},
	{"io/netty/internal/tcnative/SSLContext", "setCurvesList", "(J[Ljava/lang/String;)Z"},
	{"io/netty/internal/tcnative/SSLContext", "setMaxCertList", "(JI)V"},
	{"io/netty/internal/tcnative/SSLContext", "setMode", "(JI)I"},
	{"io/netty/internal/tcnative/SSLContext", "setNpnProtos", "(J[Ljava/lang/String;I)V"},
	{"io/netty/internal/tcnative/SSLContext", "setOptions", "(JI)V"},
	{"io/netty/internal/tcnative/SSLContext", "setPrivateKeyMethod", "(JLio/netty/internal/tcnative/AsyncSSLPrivateKeyMethod;)V"},
	{"io/netty/internal/tcnative/SSLContext", "setPrivateKeyMethod", "(JLio/netty/internal/tcnative/SSLPrivateKeyMethod;)V"},
	{"io/netty/internal/tcnative/SSLContext", "setSSLSessionCache", "(JLio/netty/internal/tcnative/SSLSessionCache;)V"},
	{"io/netty/internal/tcnative/SSLContext", "setSessionCacheMode", "(JJ)J"},
	{"io/netty/internal/tcnative/SSLContext", "setSessionCacheTimeout", "(JJ)J"},
	{"io/netty/internal/tcnative/SSLContext", "setSessionIdContext", "(J[B)Z"},
	{"io/netty/internal/tcnative/SSLContext", "setSessionTicketKeys", "(J[Lio/netty/internal/tcnative/SessionTicketKey;)V"},
	{"io/netty/internal/tcnative/SSLContext", "setSniHostnameMatcher", "(JLio/netty/internal/tcnative/SniHostNameMatcher;)V"},
	{"io/netty/internal/tcnative/SSLContext", "setTmpDHLength", "(JI)V"},
	{"io/netty/internal/tcnative/SSLContext", "setUseTasks", "(JZ)V"},
	{"io/netty/internal/tcnative/SSLContext", "setVerify", "(JII)V"},
	{"io/netty/internal/tcnative/SSLSession", "free", "(J)V"},
	{"io/netty/internal/tcnative/SSLSession", "shouldBeSingleUse", "(J)Z"},
}

var mcTCNativeFields = []string{
	"io/netty/internal/tcnative/SSL.SSL_CERT_COMPRESSION_DIRECTION_BOTH",
	"io/netty/internal/tcnative/SSL.SSL_CERT_COMPRESSION_DIRECTION_COMPRESS",
	"io/netty/internal/tcnative/SSL.SSL_CERT_COMPRESSION_DIRECTION_DECOMPRESS",
	"io/netty/internal/tcnative/SSL.SSL_ERROR_SSL",
	"io/netty/internal/tcnative/SSL.SSL_ERROR_SYSCALL",
	"io/netty/internal/tcnative/SSL.SSL_ERROR_WANT_CERTIFICATE_VERIFY",
	"io/netty/internal/tcnative/SSL.SSL_ERROR_WANT_PRIVATE_KEY_OPERATION",
	"io/netty/internal/tcnative/SSL.SSL_ERROR_WANT_READ",
	"io/netty/internal/tcnative/SSL.SSL_ERROR_WANT_WRITE",
	"io/netty/internal/tcnative/SSL.SSL_ERROR_WANT_X509_LOOKUP",
	"io/netty/internal/tcnative/SSL.SSL_ERROR_ZERO_RETURN",
	"io/netty/internal/tcnative/SSL.SSL_MAX_ENCRYPTED_LENGTH",
	"io/netty/internal/tcnative/SSL.SSL_MAX_PLAINTEXT_LENGTH",
	"io/netty/internal/tcnative/SSL.SSL_MAX_RECORD_LENGTH",
	"io/netty/internal/tcnative/SSL.SSL_MODE_ACCEPT_MOVING_WRITE_BUFFER",
	"io/netty/internal/tcnative/SSL.SSL_MODE_ENABLE_PARTIAL_WRITE",
	"io/netty/internal/tcnative/SSL.SSL_OP_CIPHER_SERVER_PREFERENCE",
	"io/netty/internal/tcnative/SSL.SSL_OP_NO_COMPRESSION",
	"io/netty/internal/tcnative/SSL.SSL_OP_NO_SSLv2",
	"io/netty/internal/tcnative/SSL.SSL_OP_NO_SSLv3",
	"io/netty/internal/tcnative/SSL.SSL_OP_NO_TICKET",
	"io/netty/internal/tcnative/SSL.SSL_OP_NO_TLSv1",
	"io/netty/internal/tcnative/SSL.SSL_OP_NO_TLSv1_1",
	"io/netty/internal/tcnative/SSL.SSL_OP_NO_TLSv1_2",
	"io/netty/internal/tcnative/SSL.SSL_OP_NO_TLSv1_3",
	"io/netty/internal/tcnative/SSL.SSL_RECEIVED_SHUTDOWN",
	"io/netty/internal/tcnative/SSL.SSL_RENEGOTIATE_ONCE",
	"io/netty/internal/tcnative/SSL.SSL_SENT_SHUTDOWN",
	"io/netty/internal/tcnative/SSL.SSL_SESS_CACHE_CLIENT",
	"io/netty/internal/tcnative/SSL.SSL_SESS_CACHE_NO_INTERNAL_LOOKUP",
	"io/netty/internal/tcnative/SSL.SSL_SESS_CACHE_NO_INTERNAL_STORE",
	"io/netty/internal/tcnative/SSL.SSL_SESS_CACHE_OFF",
	"io/netty/internal/tcnative/SSL.SSL_SESS_CACHE_SERVER",
	"io/netty/internal/tcnative/SSLPrivateKeyMethod.SSL_SIGN_ECDSA_SECP256R1_SHA256",
	"io/netty/internal/tcnative/SSLPrivateKeyMethod.SSL_SIGN_ECDSA_SECP384R1_SHA384",
	"io/netty/internal/tcnative/SSLPrivateKeyMethod.SSL_SIGN_ECDSA_SECP521R1_SHA512",
	"io/netty/internal/tcnative/SSLPrivateKeyMethod.SSL_SIGN_ECDSA_SHA1",
	"io/netty/internal/tcnative/SSLPrivateKeyMethod.SSL_SIGN_ED25519",
	"io/netty/internal/tcnative/SSLPrivateKeyMethod.SSL_SIGN_RSA_PKCS1_MD5_SHA1",
	"io/netty/internal/tcnative/SSLPrivateKeyMethod.SSL_SIGN_RSA_PKCS1_SHA1",
	"io/netty/internal/tcnative/SSLPrivateKeyMethod.SSL_SIGN_RSA_PKCS1_SHA256",
	"io/netty/internal/tcnative/SSLPrivateKeyMethod.SSL_SIGN_RSA_PKCS1_SHA384",
	"io/netty/internal/tcnative/SSLPrivateKeyMethod.SSL_SIGN_RSA_PKCS1_SHA512",
	"io/netty/internal/tcnative/SSLPrivateKeyMethod.SSL_SIGN_RSA_PSS_RSAE_SHA256",
	"io/netty/internal/tcnative/SSLPrivateKeyMethod.SSL_SIGN_RSA_PSS_RSAE_SHA384",
	"io/netty/internal/tcnative/SSLPrivateKeyMethod.SSL_SIGN_RSA_PSS_RSAE_SHA512",
}

func mcStubIntrinsic(desc string) *Intrinsic {
	i := strings.IndexByte(desc, ')')
	if i < 0 || i+1 >= len(desc) {
		return &Intrinsic{Sym: "jc_noop", Ret: "void", DropArgs: true}
	}
	ret := desc[i+1:]
	switch ret[0] {
	case 'V':
		return &Intrinsic{Sym: "jc_noop", Ret: "void", DropArgs: true}
	case 'I', 'Z', 'B', 'C', 'S':
		return &Intrinsic{Sym: "jc_false", Ret: "i32", DropArgs: true}
	case 'L':
		if ret == "Ljava/lang/String;" {
			return &Intrinsic{Sym: "jc_mc_empty_string", Ret: "i64", DropArgs: true}
		}
		return &Intrinsic{Sym: "jc_null_obj", Ret: "i64", DropArgs: true}
	default:
		return &Intrinsic{Sym: "jc_null_obj", Ret: "i64", DropArgs: true}
	}
}

func init() {
	// Constant-bootstrap helper used by lowering for org.apache.log4j.Level.*
	// values; it is not a Java method intrinsic, so declare it explicitly.
	addExtraRuntimeDecl("jc_mc_log4j_level_const", "i64", "i32")

	defs := map[string]builtinDef{
		// Log4j 1.2 optional backend used by Netty's logging factory.
		"org/apache/log4j/Priority": {Name: "org/apache/log4j/Priority", Super: "java/lang/Object", Size: 16},
		"org/apache/log4j/Level": {Name: "org/apache/log4j/Level", Super: "org/apache/log4j/Priority", Size: 24,
			Fields: map[string]int{"nameLjava/lang/String;": 8, "levelI": 16}},
		"org/apache/log4j/Logger": {Name: "org/apache/log4j/Logger", Super: "java/lang/Object", Size: 16,
			Fields: map[string]int{"nameLjava/lang/String;": 8}},

		// netty-tcnative optional OpenSSL surface.
		"io/netty/internal/tcnative/SSL":        {Name: "io/netty/internal/tcnative/SSL", Super: "java/lang/Object", Size: 8},
		"io/netty/internal/tcnative/SSLContext": {Name: "io/netty/internal/tcnative/SSLContext", Super: "java/lang/Object", Size: 8},
		"io/netty/internal/tcnative/SSLSession": {Name: "io/netty/internal/tcnative/SSLSession", Super: "java/lang/Object", Size: 8},
		"io/netty/internal/tcnative/Buffer":     {Name: "io/netty/internal/tcnative/Buffer", Super: "java/lang/Object", Size: 8},
		"io/netty/internal/tcnative/Library":    {Name: "io/netty/internal/tcnative/Library", Super: "java/lang/Object", Size: 8},
		"io/netty/internal/tcnative/SessionTicketKey": {Name: "io/netty/internal/tcnative/SessionTicketKey", Super: "java/lang/Object", Size: 32,
			Fields: map[string]int{"name[B": 8, "hmacKey[B": 16, "aesKey[B": 24}},
		"io/netty/internal/tcnative/CertificateVerifier":        {Name: "io/netty/internal/tcnative/CertificateVerifier", Super: "java/lang/Object", Size: 8},
		"io/netty/internal/tcnative/CertificateCallback":        {Name: "io/netty/internal/tcnative/CertificateCallback", Super: "java/lang/Object", IsIface: true, Size: 8},
		"io/netty/internal/tcnative/CertificateCompressionAlgo": {Name: "io/netty/internal/tcnative/CertificateCompressionAlgo", Super: "java/lang/Object", IsIface: true, Size: 8},
		"io/netty/internal/tcnative/SSLPrivateKeyMethod":        {Name: "io/netty/internal/tcnative/SSLPrivateKeyMethod", Super: "java/lang/Object", IsIface: true, Size: 8},
		"io/netty/internal/tcnative/AsyncSSLPrivateKeyMethod":   {Name: "io/netty/internal/tcnative/AsyncSSLPrivateKeyMethod", Super: "java/lang/Object", IsIface: true, Size: 8},
		"io/netty/internal/tcnative/ResultCallback":             {Name: "io/netty/internal/tcnative/ResultCallback", Super: "java/lang/Object", IsIface: true, Size: 8},
		"io/netty/internal/tcnative/SSLSessionCache":            {Name: "io/netty/internal/tcnative/SSLSessionCache", Super: "java/lang/Object", IsIface: true, Size: 8},
		"io/netty/internal/tcnative/SniHostNameMatcher":         {Name: "io/netty/internal/tcnative/SniHostNameMatcher", Super: "java/lang/Object", IsIface: true, Size: 8},
		"io/netty/internal/tcnative/AsyncTask":                  {Name: "io/netty/internal/tcnative/AsyncTask", Super: "java/lang/Object", IsIface: true, Size: 8},

		// Optional zstd-jni / brotli4j compression backends.
		"com/github/luben/zstd/Zstd":                              {Name: "com/github/luben/zstd/Zstd", Super: "java/lang/Object", Size: 8},
		"com/github/luben/zstd/util/Native":                       {Name: "com/github/luben/zstd/util/Native", Super: "java/lang/Object", Size: 8},
		"com/aayushatharva/brotli4j/Brotli4jLoader":               {Name: "com/aayushatharva/brotli4j/Brotli4jLoader", Super: "java/lang/Object", Size: 8},
		"com/aayushatharva/brotli4j/encoder/BrotliEncoderChannel": {Name: "com/aayushatharva/brotli4j/encoder/BrotliEncoderChannel", Super: "java/lang/Object", Size: 16},
		"com/aayushatharva/brotli4j/encoder/Encoder":              {Name: "com/aayushatharva/brotli4j/encoder/Encoder", Super: "java/lang/Object", Size: 8},
		"com/aayushatharva/brotli4j/encoder/Encoder$Mode":         {Name: "com/aayushatharva/brotli4j/encoder/Encoder$Mode", Super: "java/lang/Enum", Size: 24},
		"com/aayushatharva/brotli4j/encoder/Encoder$Parameters":   {Name: "com/aayushatharva/brotli4j/encoder/Encoder$Parameters", Super: "java/lang/Object", Size: 16},

		// JDK surface needed by bundled lz4/netty compression paths.
		"java/util/zip/Checksum": {Name: "java/util/zip/Checksum", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"update", "(I)V"}, {"update", "([B)V"}, {"update", "([BII)V"},
				{"update", "(Ljava/nio/ByteBuffer;)V"},
				{"getValue", "()J"}, {"reset", "()V"},
			}},
	}
	for name, def := range defs {
		if _, exists := builtinDefs[name]; !exists {
			builtinDefs[name] = def
		}
	}

	// FilterOutputStream.out backs codecs such as LZ4BlockOutputStream. The
	// runtime stores the wrapped stream at offset 16 (matching the H2
	// FilterInputStream.in layout).
	if d, ok := builtinDefs["java/io/FilterOutputStream"]; ok {
		if d.Fields == nil {
			d.Fields = map[string]int{}
		}
		d.Fields["outLjava/io/OutputStream;"] = 16
		d.Size = 24
		builtinDefs["java/io/FilterOutputStream"] = d
	}

	for _, f := range mcTCNativeFields {
		staticKinds[f] = "lit_0"
	}
	staticKinds["org/apache/log4j/Level.TRACE"] = "log4j_level_0"
	staticKinds["org/apache/log4j/Level.DEBUG"] = "log4j_level_1"
	staticKinds["org/apache/log4j/Level.INFO"] = "log4j_level_2"
	staticKinds["org/apache/log4j/Level.WARN"] = "log4j_level_3"
	staticKinds["org/apache/log4j/Level.ERROR"] = "log4j_level_4"
	staticKinds["org/apache/log4j/Level.FATAL"] = "log4j_level_5"
	staticKinds["org/apache/log4j/Level.ALL"] = "log4j_level_6"
	staticKinds["org/apache/log4j/Level.OFF"] = "log4j_level_7"
	staticKinds["com/aayushatharva/brotli4j/encoder/Encoder$Mode.TEXT"] = "null_obj"
	staticKinds["com/aayushatharva/brotli4j/encoder/Encoder$Mode.GENERIC"] = "null_obj"
	staticKinds["com/aayushatharva/brotli4j/encoder/Encoder$Mode.FONT"] = "null_obj"
	staticKinds["com/sun/jna/Native.MAX_ALIGNMENT"] = "lit_8"
	staticKinds["com/sun/jna/platform/unix/X11$XID.SIZE"] = "lit_8"

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		intrinsics[intKey(owner, name, desc)] = in
	}

	// Log4j 1.2 no-op bridge.
	add("org/apache/log4j/Logger", "<init>", "(Ljava/lang/String;)V",
		&Intrinsic{Sym: "jc_mc_log4j_logger_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("org/apache/log4j/Logger", "getLogger", "(Ljava/lang/String;)Lorg/apache/log4j/Logger;",
		&Intrinsic{Sym: "jc_mc_log4j_logger_getLogger", Ret: "i64", Params: []string{"i64"}})
	add("org/apache/log4j/Logger", "getName", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_mc_log4j_logger_getName", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("org/apache/log4j/Logger", "isTraceEnabled", "()Z",
		&Intrinsic{Sym: "jc_false", Ret: "i32", DropArgs: true})
	add("org/apache/log4j/Logger", "isDebugEnabled", "()Z",
		&Intrinsic{Sym: "jc_false", Ret: "i32", DropArgs: true})
	add("org/apache/log4j/Logger", "isInfoEnabled", "()Z",
		&Intrinsic{Sym: "jc_false", Ret: "i32", DropArgs: true})
	add("org/apache/log4j/Logger", "isWarnEnabled", "()Z",
		&Intrinsic{Sym: "jc_false", Ret: "i32", DropArgs: true})
	add("org/apache/log4j/Logger", "isErrorEnabled", "()Z",
		&Intrinsic{Sym: "jc_false", Ret: "i32", DropArgs: true})
	add("org/apache/log4j/Logger", "isEnabledFor", "(Lorg/apache/log4j/Priority;)Z",
		&Intrinsic{Sym: "jc_mc_log4j_logger_isEnabledFor", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("org/apache/log4j/Logger", "log", "(Ljava/lang/String;Lorg/apache/log4j/Priority;Ljava/lang/Object;Ljava/lang/Throwable;)V",
		&Intrinsic{Sym: "jc_mc_log4j_logger_log", Ret: "void", Params: []string{"i64", "i64", "i64", "i64", "i64"}, Instance: true})
	add("org/apache/log4j/Level", "toString", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_mc_log4j_level_name", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("org/apache/log4j/Level", "getName", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_mc_log4j_level_name", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("org/apache/log4j/Level", "toInt", "()I",
		&Intrinsic{Sym: "jc_mc_log4j_level_int", Ret: "i32", Params: []string{"i64"}, Instance: true})

	// Tcnative methods and callback contracts as tolerant no-ops. Native
	// library initialization throws so Netty reports OpenSSL unavailable.
	for _, m := range mcTCNativeMethods {
		add(m.owner, m.name, m.desc, mcStubIntrinsic(m.desc))
	}
	add("io/netty/internal/tcnative/Library", "initialize", "(Ljava/lang/String;Ljava/lang/String;)Z",
		&Intrinsic{Sym: "jc_mc_tcnative_library_initialize", Ret: "i32", DropArgs: true})
	add("io/netty/internal/tcnative/SessionTicketKey", "<init>", "([B[B[B)V",
		&Intrinsic{Sym: "jc_mc_sessionticketkey_init", Ret: "void", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true})
	add("io/netty/internal/tcnative/SessionTicketKey", "getName", "()[B",
		&Intrinsic{Sym: "jc_mc_sessionticketkey_name", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("io/netty/internal/tcnative/SessionTicketKey", "getHmacKey", "()[B",
		&Intrinsic{Sym: "jc_mc_sessionticketkey_hmac", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("io/netty/internal/tcnative/SessionTicketKey", "getAesKey", "()[B",
		&Intrinsic{Sym: "jc_mc_sessionticketkey_aes", Ret: "i64", Params: []string{"i64"}, Instance: true})
	// Callback signatures (not invoked on the fallback path, kept for iface metadata).
	for _, m := range []mcMethod{
		{"io/netty/internal/tcnative/CertificateCallback", "handle", "(J[B[[B)V"},
		{"io/netty/internal/tcnative/CertificateVerifier", "verify", "(J[[BLjava/lang/String;)I"},
		{"io/netty/internal/tcnative/SSLPrivateKeyMethod", "sign", "(JI[B)[B"},
		{"io/netty/internal/tcnative/SSLPrivateKeyMethod", "decrypt", "(J[B)[B"},
		{"io/netty/internal/tcnative/AsyncSSLPrivateKeyMethod", "sign", "(JI[BLio/netty/internal/tcnative/ResultCallback;)V"},
		{"io/netty/internal/tcnative/AsyncSSLPrivateKeyMethod", "decrypt", "(J[BLio/netty/internal/tcnative/ResultCallback;)V"},
		{"io/netty/internal/tcnative/CertificateCompressionAlgo", "compress", "(J[B)[B"},
		{"io/netty/internal/tcnative/CertificateCompressionAlgo", "decompress", "(JI[B)[B"},
		{"io/netty/internal/tcnative/CertificateCompressionAlgo", "algorithmId", "()I"},
		{"io/netty/internal/tcnative/SSLSessionCache", "sessionCreated", "(JJ)Z"},
		{"io/netty/internal/tcnative/SSLSessionCache", "getSession", "(J[B)J"},
		{"io/netty/internal/tcnative/SniHostNameMatcher", "match", "(JLjava/lang/String;)Z"},
		{"io/netty/internal/tcnative/AsyncTask", "runAsync", "(Ljava/lang/Runnable;)V"},
	} {
		add(m.owner, m.name, m.desc, mcStubIntrinsic(m.desc))
	}

	// Optional compression stubs; native loaders fail so Netty keeps its
	// built-in JDK compression fallback.
	for _, m := range []mcMethod{
		{"com/github/luben/zstd/Zstd", "compress", "(Ljava/nio/ByteBuffer;Ljava/nio/ByteBuffer;I)I"},
		{"com/github/luben/zstd/Zstd", "compressBound", "(J)J"},
		{"com/github/luben/zstd/Zstd", "defaultCompressionLevel", "()I"},
		{"com/github/luben/zstd/Zstd", "maxCompressionLevel", "()I"},
		{"com/github/luben/zstd/Zstd", "minCompressionLevel", "()I"},
		{"com/github/luben/zstd/util/Native", "load", "()V"},
		{"com/aayushatharva/brotli4j/Brotli4jLoader", "isAvailable", "()Z"},
		{"com/aayushatharva/brotli4j/Brotli4jLoader", "ensureAvailability", "()V"},
		{"com/aayushatharva/brotli4j/Brotli4jLoader", "getUnavailabilityCause", "()Ljava/lang/Throwable;"},
		{"com/aayushatharva/brotli4j/encoder/BrotliEncoderChannel", "<init>", "(Ljava/nio/channels/WritableByteChannel;Lcom/aayushatharva/brotli4j/encoder/Encoder$Parameters;)V"},
		{"com/aayushatharva/brotli4j/encoder/BrotliEncoderChannel", "close", "()V"},
		{"com/aayushatharva/brotli4j/encoder/BrotliEncoderChannel", "flush", "()V"},
		{"com/aayushatharva/brotli4j/encoder/BrotliEncoderChannel", "write", "(Ljava/nio/ByteBuffer;)I"},
		{"com/aayushatharva/brotli4j/encoder/Encoder$Parameters", "<init>", "()V"},
	} {
		add(m.owner, m.name, m.desc, mcStubIntrinsic(m.desc))
	}
	add("com/github/luben/zstd/Zstd", "compressBound", "(J)J",
		&Intrinsic{Sym: "jc_mc_zstd_compressBound", Ret: "i64", Params: []string{"i64"}})
	add("com/github/luben/zstd/Zstd", "defaultCompressionLevel", "()I",
		&Intrinsic{Sym: "jc_mc_zstd_default", Ret: "i32", DropArgs: true})
	add("com/github/luben/zstd/Zstd", "maxCompressionLevel", "()I",
		&Intrinsic{Sym: "jc_mc_zstd_max", Ret: "i32", DropArgs: true})
	add("com/github/luben/zstd/Zstd", "minCompressionLevel", "()I",
		&Intrinsic{Sym: "jc_mc_zstd_min", Ret: "i32", DropArgs: true})
	add("com/github/luben/zstd/util/Native", "load", "()V",
		&Intrinsic{Sym: "jc_mc_unsatisfied_void", Ret: "void", DropArgs: true})
	add("com/aayushatharva/brotli4j/Brotli4jLoader", "isAvailable", "()Z",
		&Intrinsic{Sym: "jc_false", Ret: "i32", DropArgs: true})
	add("com/aayushatharva/brotli4j/Brotli4jLoader", "ensureAvailability", "()V",
		&Intrinsic{Sym: "jc_mc_unsatisfied_void", Ret: "void", DropArgs: true})
	add("com/aayushatharva/brotli4j/Brotli4jLoader", "getUnavailabilityCause", "()Ljava/lang/Throwable;",
		&Intrinsic{Sym: "jc_mc_brotli_unavail", Ret: "i64", DropArgs: true})
	add("com/aayushatharva/brotli4j/encoder/Encoder$Parameters", "setQuality", "(I)Lcom/aayushatharva/brotli4j/encoder/Encoder$Parameters;",
		&Intrinsic{Sym: "jc_mc_self_i32", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true})
	add("com/aayushatharva/brotli4j/encoder/Encoder$Parameters", "setMode", "(Lcom/aayushatharva/brotli4j/encoder/Encoder$Mode;)Lcom/aayushatharva/brotli4j/encoder/Encoder$Parameters;",
		&Intrinsic{Sym: "jc_mc_self_obj", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})

	// Files.writeString.
	for _, m := range []mcMethod{
		{"java/nio/file/Files", "writeString", "(Ljava/nio/file/Path;Ljava/lang/CharSequence;[Ljava/nio/file/OpenOption;)Ljava/nio/file/Path;"},
	} {
		add(m.owner, m.name, m.desc, &Intrinsic{Sym: "jc_mc_files_writeString", Ret: "i64", Params: []string{"i64", "i64", "i64"}})
	}
	add("java/nio/file/Files", "writeString", "(Ljava/nio/file/Path;Ljava/lang/CharSequence;Ljava/nio/charset/Charset;[Ljava/nio/file/OpenOption;)Ljava/nio/file/Path;",
		&Intrinsic{Sym: "jc_mc_files_writeString_cs", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64"}})

	// java.util.zip.Checksum implementations used by lz4/netty.
	for _, owner := range []string{"java/util/zip/Checksum", "java/util/zip/CRC32", "java/util/zip/Adler32"} {
		add(owner, "reset", "()V",
			&Intrinsic{Sym: "jc_mc_checksum_reset", Ret: "void", Params: []string{"i64"}, Instance: true})
	}
	for _, owner := range []string{"java/util/zip/Checksum", "java/util/zip/CRC32", "java/util/zip/Adler32"} {
		add(owner, "update", "(Ljava/nio/ByteBuffer;)V",
			&Intrinsic{Sym: "jc_mc_checksum_update_bb", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	}

	// JNA wide-string/native-string helpers used by OSHI network/platform
	// optional paths. Implemented in runtime/jc_jna.c.
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true})
	}
	stat := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params})
	}
	inst("com/sun/jna/Pointer", "getWideString", "(J)Ljava/lang/String;", "jc_jna_pointer_getWideString", "i64", "i64")
	inst("com/sun/jna/Pointer", "setWideString", "(JLjava/lang/String;)V", "jc_jna_pointer_setWideString", "void", "i64", "i64")
	inst("com/sun/jna/Pointer", "getNativeLong", "(J)Lcom/sun/jna/NativeLong;", "jc_jna_pointer_getNativeLong", "i64", "i64")
	inst("com/sun/jna/Pointer", "getStringArray", "(JI)[Ljava/lang/String;", "jc_jna_pointer_getStringArray", "i64", "i64", "i32")
	stat("com/sun/jna/Native", "toString", "([B)Ljava/lang/String;", "jc_jna_native_toString_bytes", "i64", "i64")
	stat("com/sun/jna/Native", "toString", "([BLjava/lang/String;)Ljava/lang/String;", "jc_jna_native_toString_bytes_str", "i64", "i64", "i64")
	stat("com/sun/jna/Native", "toString", "([BLjava/nio/charset/Charset;)Ljava/lang/String;", "jc_jna_native_toString_bytes_cs", "i64", "i64", "i64")
	stat("com/sun/jna/Native", "toString", "([C)Ljava/lang/String;", "jc_jna_native_toString_chars", "i64", "i64")
	stat("com/sun/jna/Native", "getDefaultStringEncoding", "()Ljava/lang/String;", "jc_jna_native_getDefaultStringEncoding", "i64")
	stat("com/sun/jna/Native", "getStringEncoding", "(Ljava/lang/Class;)Ljava/lang/String;", "jc_jna_native_getStringEncoding", "i64", "i64")
	stat("com/sun/jna/Native", "getBytes", "(Ljava/lang/String;)[B", "jc_jna_native_getBytes_utf8", "i64", "i64")
	stat("com/sun/jna/Native", "getBytes", "(Ljava/lang/String;Ljava/lang/String;)[B", "jc_jna_native_getBytes_enc", "i64", "i64", "i64")
	stat("com/sun/jna/Native", "getBytes", "(Ljava/lang/String;Ljava/nio/charset/Charset;)[B", "jc_jna_native_getBytes_cs", "i64", "i64", "i64")
	add("com/sun/jna/Native", "getComponentID", "(Ljava/awt/Component;)J",
		&Intrinsic{Sym: "jc_null_obj", Ret: "i64", DropArgs: true})
	add("com/sun/jna/Native", "getComponentPointer", "(Ljava/awt/Component;)Lcom/sun/jna/Pointer;",
		&Intrinsic{Sym: "jc_null_obj", Ret: "i64", DropArgs: true})
	add("com/sun/jna/Native", "getNativeSize", "(Ljava/lang/Class;Ljava/lang/Object;)I",
		&Intrinsic{Sym: "jc_false", Ret: "i32", DropArgs: true})
	add("com/sun/jna/Native", "getStructureAlignment", "(Ljava/lang/Class;)I",
		&Intrinsic{Sym: "jc_false", Ret: "i32", DropArgs: true})
	add("com/sun/jna/Native", "getTypeMapper", "(Ljava/lang/Class;)Lcom/sun/jna/TypeMapper;",
		&Intrinsic{Sym: "jc_null_obj", Ret: "i64", DropArgs: true})
	add("com/sun/jna/Function", "getFunction", "(Lcom/sun/jna/Pointer;)Lcom/sun/jna/Function;",
		&Intrinsic{Sym: "jc_null_obj", Ret: "i64", DropArgs: true})
	add("com/sun/jna/Function", "valueOf", "(Z)Ljava/lang/Boolean;",
		&Intrinsic{Sym: "jc_jna_function_valueOf", Ret: "i64", Params: []string{"i32"}})
	add("com/sun/jna/Function", "concatenateVarArgs", "([Ljava/lang/Object;)[Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_self", Ret: "i64", Params: []string{"i64"}})
	add("com/sun/jna/Function", "isVarArgs", "(Ljava/lang/reflect/Method;)Z",
		&Intrinsic{Sym: "jc_false", Ret: "i32", DropArgs: true})
	add("com/sun/jna/NativeLibrary", "getFunction", "(Ljava/lang/String;Ljava/lang/reflect/Method;)Lcom/sun/jna/Function;",
		&Intrinsic{Sym: "jc_null_obj", Ret: "i64", DropArgs: true})
}
