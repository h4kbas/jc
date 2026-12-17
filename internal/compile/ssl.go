package compile

import "github.com/h4kbas/jc/internal/llvm"

// JSSE/TLS bindings over the vendored BearSSL implementation (runtime/jc_ssl.c).
var sslReq []string

func init() {
	classes := map[string]builtinDef{
		"javax/net/ssl/SSLException":                               {Name: "javax/net/ssl/SSLException", Super: "java/io/IOException", Size: 24},
		"javax/net/ssl/SSLHandshakeException":                      {Name: "javax/net/ssl/SSLHandshakeException", Super: "javax/net/ssl/SSLException", Size: 24},
		"javax/net/ssl/SSLPeerUnverifiedException":                 {Name: "javax/net/ssl/SSLPeerUnverifiedException", Super: "javax/net/ssl/SSLException", Size: 24},
		"javax/net/ssl/SSLProtocolException":                       {Name: "javax/net/ssl/SSLProtocolException", Super: "javax/net/ssl/SSLException", Size: 24},
		"javax/net/ssl/SSLKeyException":                            {Name: "javax/net/ssl/SSLKeyException", Super: "javax/net/ssl/SSLException", Size: 24},
		"javax/net/SocketFactory":                                  {Name: "javax/net/SocketFactory", Super: "java/lang/Object", Size: 16},
		"javax/net/ServerSocketFactory":                            {Name: "javax/net/ServerSocketFactory", Super: "java/lang/Object", Size: 16},
		"javax/net/ssl/SSLSocketFactory":                           {Name: "javax/net/ssl/SSLSocketFactory", Super: "javax/net/SocketFactory", Size: 16},
		"javax/net/ssl/SSLServerSocketFactory":                     {Name: "javax/net/ssl/SSLServerSocketFactory", Super: "javax/net/ServerSocketFactory", Size: 16},
		"javax/net/ssl/SSLContext":                                 {Name: "javax/net/ssl/SSLContext", Super: "java/lang/Object", Size: 16},
		"javax/net/ssl/SSLParameters":                              {Name: "javax/net/ssl/SSLParameters", Super: "java/lang/Object", Size: 16},
		"javax/net/ssl/SSLSession":                                 {Name: "javax/net/ssl/SSLSession", Super: "java/lang/Object", Size: 16},
		"javax/net/ssl/SSLSessionContext":                          {Name: "javax/net/ssl/SSLSessionContext", Super: "java/lang/Object", Size: 16},
		"javax/net/ssl/SSLEngine":                                  {Name: "javax/net/ssl/SSLEngine", Super: "java/lang/Object", Size: 16},
		"javax/net/ssl/SSLEngineResult":                            {Name: "javax/net/ssl/SSLEngineResult", Super: "java/lang/Object", Size: 16},
		"javax/net/ssl/SSLEngineResult$HandshakeStatus":            {Name: "javax/net/ssl/SSLEngineResult$HandshakeStatus", Super: "java/lang/Enum", Size: 24},
		"javax/net/ssl/SSLEngineResult$Status":                     {Name: "javax/net/ssl/SSLEngineResult$Status", Super: "java/lang/Enum", Size: 24},
		"javax/net/ssl/SSLSocket":                                  {Name: "javax/net/ssl/SSLSocket", Super: "java/net/Socket", Size: 24},
		"javax/net/ssl/SSLServerSocket":                            {Name: "javax/net/ssl/SSLServerSocket", Super: "java/net/ServerSocket", Size: 24},
		"javax/net/ssl/TrustManagerFactory":                        {Name: "javax/net/ssl/TrustManagerFactory", Super: "java/lang/Object", Size: 16},
		"javax/net/ssl/KeyManagerFactory":                          {Name: "javax/net/ssl/KeyManagerFactory", Super: "java/lang/Object", Size: 16},
		"javax/net/ssl/HttpsURLConnection":                         {Name: "javax/net/ssl/HttpsURLConnection", Super: "java/net/HttpURLConnection", Size: 16},
		"javax/net/ssl/HttpsURLConnection$DefaultHostnameVerifier": {Name: "javax/net/ssl/HttpsURLConnection$DefaultHostnameVerifier", Super: "java/lang/Object", Size: 16},
		"javax/net/ssl/SNIServerName":                              {Name: "javax/net/ssl/SNIServerName", Super: "java/lang/Object", Size: 16},
		"javax/net/ssl/SNIHostName":                                {Name: "javax/net/ssl/SNIHostName", Super: "javax/net/ssl/SNIServerName", Size: 16},
		"javax/net/ssl/StandardConstants":                          {Name: "javax/net/ssl/StandardConstants", Super: "java/lang/Object", Size: 8},
		"jc/KeyManagerImpl":                                        {Name: "jc/KeyManagerImpl", Super: "java/lang/Object", Size: 16},
		"javax/net/ssl/TrustManager":                               {Name: "javax/net/ssl/TrustManager", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/net/ssl/X509TrustManager": {Name: "javax/net/ssl/X509TrustManager", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"checkClientTrusted", "([Ljava/security/cert/X509Certificate;Ljava/lang/String;)V"},
				{"checkServerTrusted", "([Ljava/security/cert/X509Certificate;Ljava/lang/String;)V"},
				{"getAcceptedIssuers", "()[Ljava/security/cert/X509Certificate;"},
			}},
		"javax/net/ssl/X509ExtendedTrustManager": {Name: "javax/net/ssl/X509ExtendedTrustManager", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/net/ssl/KeyManager":               {Name: "javax/net/ssl/KeyManager", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/net/ssl/X509KeyManager":           {Name: "javax/net/ssl/X509KeyManager", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/net/ssl/HostnameVerifier": {Name: "javax/net/ssl/HostnameVerifier", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"verify", "(Ljava/lang/String;Ljavax/net/ssl/SSLSession;)Z"}}},
	}
	for name, def := range classes {
		builtinDefs[name] = def
	}
	ifaces := map[string][]string{
		"javax/net/ssl/X509TrustManager":                           {"javax/net/ssl/TrustManager"},
		"javax/net/ssl/X509ExtendedTrustManager":                   {"javax/net/ssl/X509TrustManager"},
		"javax/net/ssl/X509KeyManager":                             {"javax/net/ssl/KeyManager"},
		"jc/KeyManagerImpl":                                        {"javax/net/ssl/KeyManager", "javax/net/ssl/X509KeyManager"},
		"javax/net/ssl/HttpsURLConnection$DefaultHostnameVerifier": {"javax/net/ssl/HostnameVerifier"},
		"javax/net/ssl/SNIHostName":                                {"javax/net/ssl/SNIServerName"},
	}
	for k, v := range ifaces {
		builtinIfaces[k] = v
	}
	builtinEnumNames["javax/net/ssl/SSLEngineResult$HandshakeStatus"] = []string{
		"NEED_TASK", "NEED_UNWRAP", "NEED_WRAP", "FINISHED", "NOT_HANDSHAKING"}
	builtinEnumNames["javax/net/ssl/SSLEngineResult$Status"] = []string{
		"BUFFER_UNDERFLOW", "BUFFER_OVERFLOW", "CLOSED", "OK"}
	for i, n := range builtinEnumNames["javax/net/ssl/SSLEngineResult$HandshakeStatus"] {
		staticKinds["javax/net/ssl/SSLEngineResult$HandshakeStatus."+n] = "ssl_enum_0_" + sslItoa(i)
	}
	for i, n := range builtinEnumNames["javax/net/ssl/SSLEngineResult$Status"] {
		staticKinds["javax/net/ssl/SSLEngineResult$Status."+n] = "ssl_enum_1_" + sslItoa(i)
	}
	staticKinds["javax/net/ssl/StandardConstants.SNI_HOST_NAME"] = "lit_0"

	sslReq = []string{
		"javax/net/ssl/SSLContext", "javax/net/ssl/SSLSocketFactory", "javax/net/ssl/SSLServerSocketFactory",
		"javax/net/ssl/SSLSocket", "javax/net/ssl/SSLServerSocket", "javax/net/ssl/SSLEngine",
		"javax/net/ssl/SSLParameters", "javax/net/ssl/SSLSession", "javax/net/ssl/SSLSessionContext",
		"javax/net/ssl/SSLEngineResult", "javax/net/ssl/SSLEngineResult$HandshakeStatus",
		"javax/net/ssl/SSLEngineResult$Status", "javax/net/ssl/TrustManagerFactory",
		"javax/net/ssl/KeyManagerFactory", "javax/net/ssl/TrustManager", "javax/net/ssl/X509TrustManager",
		"javax/net/ssl/X509ExtendedTrustManager", "javax/net/ssl/KeyManager", "javax/net/ssl/X509KeyManager",
		"javax/net/ssl/HostnameVerifier", "javax/net/ssl/HttpsURLConnection",
		"javax/net/ssl/HttpsURLConnection$DefaultHostnameVerifier", "javax/net/ssl/SNIServerName",
		"javax/net/ssl/SNIHostName", "javax/net/ssl/StandardConstants",
		"jc/KeyManagerImpl",
		"javax/net/ssl/SSLException", "javax/net/ssl/SSLHandshakeException",
		"javax/net/ssl/SSLPeerUnverifiedException", "javax/net/ssl/SSLProtocolException",
		"javax/net/ssl/SSLKeyException", "java/security/cert/X509Certificate",
		"java/security/cert/Certificate", "javax/security/auth/x500/X500Principal",
		"[Ljava/security/cert/X509Certificate;", "[Ljava/security/cert/Certificate;",
		"[Ljava/security/Principal;", "java/util/ArrayList", "java/util/List",
		"java/util/Collection", "java/util/HashMap", "java/util/Map", "java/util/Enumeration",
		"jc/EntryEnum", "java/nio/ByteBuffer", "java/lang/String", "java/lang/Enum",
		"java/lang/Runnable", "java/lang/IllegalArgumentException", "java/lang/IllegalStateException",
		"java/net/Socket", "java/net/ServerSocket", "java/net/InetAddress",
		"java/net/InetSocketAddress", "java/io/IOException", "javax/net/SocketFactory",
		"javax/net/ServerSocketFactory", "java/nio/charset/Charset", "java/nio/charset/StandardCharsets",
	}
	req := append(append([]string{}, sslReq...), cryptoReq...)
	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if in.Requires == nil {
			in.Requires = req
		}
		intrinsics[intKey(owner, name, desc)] = in
	}
	static := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params})
	}
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: append([]string{"i64"}, params...), Instance: true})
	}

	// SSLContext
	static("javax/net/ssl/SSLContext", "getInstance", "(Ljava/lang/String;)Ljavax/net/ssl/SSLContext;", "jc_sslcontext_getInstance", "i64", "i64")
	static("javax/net/ssl/SSLContext", "getInstance", "(Ljava/lang/String;Ljava/lang/String;)Ljavax/net/ssl/SSLContext;", "jc_sslcontext_getInstance_provider", "i64", "i64", "i64")
	static("javax/net/ssl/SSLContext", "getInstance", "(Ljava/lang/String;Ljava/security/Provider;)Ljavax/net/ssl/SSLContext;", "jc_sslcontext_getInstance_provider", "i64", "i64", "i64")
	static("javax/net/ssl/SSLContext", "getDefault", "()Ljavax/net/ssl/SSLContext;", "jc_sslcontext_getDefault", "i64")
	inst("javax/net/ssl/SSLContext", "init", "([Ljavax/net/ssl/KeyManager;[Ljavax/net/ssl/TrustManager;Ljava/security/SecureRandom;)V", "jc_sslcontext_init", "void", "i64", "i64", "i64")
	inst("javax/net/ssl/SSLContext", "getSocketFactory", "()Ljavax/net/ssl/SSLSocketFactory;", "jc_sslcontext_getSocketFactory", "i64")
	inst("javax/net/ssl/SSLContext", "getServerSocketFactory", "()Ljavax/net/ssl/SSLServerSocketFactory;", "jc_sslcontext_getServerSocketFactory", "i64")
	inst("javax/net/ssl/SSLContext", "createSSLEngine", "()Ljavax/net/ssl/SSLEngine;", "jc_sslcontext_createSSLEngine", "i64")
	inst("javax/net/ssl/SSLContext", "createSSLEngine", "(Ljava/lang/String;I)Ljavax/net/ssl/SSLEngine;", "jc_sslcontext_createSSLEngine_host", "i64", "i64", "i32")
	inst("javax/net/ssl/SSLContext", "getProtocol", "()Ljava/lang/String;", "jc_sslcontext_getProtocol", "i64")
	inst("javax/net/ssl/SSLContext", "getProvider", "()Ljava/security/Provider;", "jc_sslcontext_getProvider", "i64")
	inst("javax/net/ssl/SSLContext", "getSupportedSSLParameters", "()Ljavax/net/ssl/SSLParameters;", "jc_sslcontext_getSupportedSSLParameters", "i64")
	inst("javax/net/ssl/SSLContext", "getDefaultSSLParameters", "()Ljavax/net/ssl/SSLParameters;", "jc_sslcontext_getDefaultSSLParameters", "i64")

	// TrustManagerFactory / KeyManagerFactory
	static("javax/net/ssl/TrustManagerFactory", "getInstance", "(Ljava/lang/String;)Ljavax/net/ssl/TrustManagerFactory;", "jc_tmf_getInstance", "i64", "i64")
	static("javax/net/ssl/TrustManagerFactory", "getInstance", "(Ljava/lang/String;Ljava/lang/String;)Ljavax/net/ssl/TrustManagerFactory;", "jc_tmf_getInstance_provider", "i64", "i64", "i64")
	static("javax/net/ssl/TrustManagerFactory", "getInstance", "(Ljava/lang/String;Ljava/security/Provider;)Ljavax/net/ssl/TrustManagerFactory;", "jc_tmf_getInstance_provider", "i64", "i64", "i64")
	static("javax/net/ssl/TrustManagerFactory", "getDefaultAlgorithm", "()Ljava/lang/String;", "jc_tmf_getDefaultAlgorithm", "i64")
	inst("javax/net/ssl/TrustManagerFactory", "init", "(Ljava/security/KeyStore;)V", "jc_tmf_init_ks", "void", "i64")
	inst("javax/net/ssl/TrustManagerFactory", "init", "(Ljavax/net/ssl/ManagerFactoryParameters;)V", "jc_tmf_init_params", "void", "i64")
	inst("javax/net/ssl/TrustManagerFactory", "getTrustManagers", "()[Ljavax/net/ssl/TrustManager;", "jc_tmf_getTrustManagers", "i64")
	inst("javax/net/ssl/TrustManagerFactory", "getAlgorithm", "()Ljava/lang/String;", "jc_tmf_getAlgorithm", "i64")
	inst("javax/net/ssl/TrustManagerFactory", "getProvider", "()Ljava/security/Provider;", "jc_tmf_getProvider", "i64")
	static("javax/net/ssl/KeyManagerFactory", "getInstance", "(Ljava/lang/String;)Ljavax/net/ssl/KeyManagerFactory;", "jc_kmf_getInstance", "i64", "i64")
	static("javax/net/ssl/KeyManagerFactory", "getInstance", "(Ljava/lang/String;Ljava/lang/String;)Ljavax/net/ssl/KeyManagerFactory;", "jc_kmf_getInstance_provider", "i64", "i64", "i64")
	static("javax/net/ssl/KeyManagerFactory", "getInstance", "(Ljava/lang/String;Ljava/security/Provider;)Ljavax/net/ssl/KeyManagerFactory;", "jc_kmf_getInstance_provider", "i64", "i64", "i64")
	static("javax/net/ssl/KeyManagerFactory", "getDefaultAlgorithm", "()Ljava/lang/String;", "jc_kmf_defaultAlgorithm", "i64")
	inst("javax/net/ssl/KeyManagerFactory", "init", "(Ljava/security/KeyStore;[C)V", "jc_kmf_init", "void", "i64", "i64")
	inst("javax/net/ssl/KeyManagerFactory", "getKeyManagers", "()[Ljavax/net/ssl/KeyManager;", "jc_kmf_getKeyManagers", "i64")
	inst("javax/net/ssl/KeyManagerFactory", "getAlgorithm", "()Ljava/lang/String;", "jc_kmf_getAlgorithm", "i64")
	inst("javax/net/ssl/KeyManagerFactory", "getProvider", "()Ljava/security/Provider;", "jc_kmf_getProvider", "i64")
	inst("jc/KeyManagerImpl", "getCertificateChain", "(Ljava/lang/String;)[Ljava/security/cert/X509Certificate;", "jc_keymgr_getCertificateChain", "i64", "i64")
	inst("jc/KeyManagerImpl", "getPrivateKey", "(Ljava/lang/String;)Ljava/security/PrivateKey;", "jc_keymgr_getPrivateKey", "i64", "i64")
	inst("jc/KeyManagerImpl", "getServerAliases", "(Ljava/lang/String;[Ljava/security/Principal;)[Ljava/lang/String;", "jc_keymgr_getServerAliases", "i64", "i64", "i64")
	inst("jc/KeyManagerImpl", "getClientAliases", "(Ljava/lang/String;[Ljava/security/Principal;)[Ljava/lang/String;", "jc_keymgr_getClientAliases", "i64", "i64", "i64")
	inst("jc/KeyManagerImpl", "chooseServerAlias", "(Ljava/lang/String;[Ljava/security/Principal;Ljava/net/Socket;)Ljava/lang/String;", "jc_keymgr_chooseServerAlias", "i64", "i64", "i64", "i64")
	inst("jc/KeyManagerImpl", "chooseClientAlias", "([Ljava/lang/String;[Ljava/security/Principal;Ljava/net/Socket;)Ljava/lang/String;", "jc_keymgr_chooseClientAlias", "i64", "i64", "i64", "i64")

	// SSLParameters
	add("javax/net/ssl/SSLParameters", "<init>", "()V", &Intrinsic{Sym: "jc_noop", Ret: "void", Params: []string{"i64"}, Instance: true})
	inst("javax/net/ssl/SSLParameters", "<init>", "([Ljava/lang/String;)V", "jc_sslparams_init_ciphers", "void", "i64")
	inst("javax/net/ssl/SSLParameters", "<init>", "([Ljava/lang/String;[Ljava/lang/String;)V", "jc_sslparams_init_ciphers_protocols", "void", "i64", "i64")
	inst("javax/net/ssl/SSLParameters", "getProtocols", "()[Ljava/lang/String;", "jc_sslparams_getProtocols", "i64")
	inst("javax/net/ssl/SSLParameters", "setProtocols", "([Ljava/lang/String;)V", "jc_sslparams_setProtocols", "void", "i64")
	inst("javax/net/ssl/SSLParameters", "getCipherSuites", "()[Ljava/lang/String;", "jc_sslparams_getCipherSuites", "i64")
	inst("javax/net/ssl/SSLParameters", "setCipherSuites", "([Ljava/lang/String;)V", "jc_sslparams_setCipherSuites", "void", "i64")
	inst("javax/net/ssl/SSLParameters", "setNeedClientAuth", "(Z)V", "jc_sslparams_setNeedClientAuth", "void", "i32")
	inst("javax/net/ssl/SSLParameters", "getNeedClientAuth", "()Z", "jc_sslparams_getNeedClientAuth", "i32")
	inst("javax/net/ssl/SSLParameters", "setWantClientAuth", "(Z)V", "jc_sslparams_setWantClientAuth", "void", "i32")
	inst("javax/net/ssl/SSLParameters", "getWantClientAuth", "()Z", "jc_sslparams_getWantClientAuth", "i32")
	inst("javax/net/ssl/SSLParameters", "setUseCipherSuitesOrder", "(Z)V", "jc_sslparams_setUseCipherSuitesOrder", "void", "i32")
	inst("javax/net/ssl/SSLParameters", "getUseCipherSuitesOrder", "()Z", "jc_sslparams_getUseCipherSuitesOrder", "i32")
	inst("javax/net/ssl/SSLParameters", "getEndpointIdentificationAlgorithm", "()Ljava/lang/String;", "jc_sslparams_getEndpointIdentificationAlgorithm", "i64")
	inst("javax/net/ssl/SSLParameters", "setEndpointIdentificationAlgorithm", "(Ljava/lang/String;)V", "jc_sslparams_setEndpointIdentificationAlgorithm", "void", "i64")
	inst("javax/net/ssl/SSLParameters", "setServerNames", "(Ljava/util/List;)V", "jc_sslparams_setServerNames", "void", "i64")
	inst("javax/net/ssl/SSLParameters", "getServerNames", "()Ljava/util/List;", "jc_sslparams_getServerNames", "i64")
	inst("javax/net/ssl/SSLParameters", "setAlgorithmConstraints", "(Ljavax/net/ssl/AlgorithmConstraints;)V", "jc_sslparams_setAlgorithmConstraints", "void", "i64")
	inst("javax/net/ssl/SSLParameters", "getAlgorithmConstraints", "()Ljavax/net/ssl/AlgorithmConstraints;", "jc_sslparams_getAlgorithmConstraints", "i64")
	inst("javax/net/ssl/SSLParameters", "setSNIMatchers", "(Ljava/util/Collection;)V", "jc_sslparams_setSNIMatchers", "void", "i64")
	inst("javax/net/ssl/SSLParameters", "getSNIMatchers", "()Ljava/util/Collection;", "jc_sslparams_getSNIMatchers", "i64")

	// SSLSession / context
	inst("javax/net/ssl/SSLSession", "getId", "()[B", "jc_sslsession_getId", "i64")
	inst("javax/net/ssl/SSLSession", "getProtocol", "()Ljava/lang/String;", "jc_sslsession_getProtocol", "i64")
	inst("javax/net/ssl/SSLSession", "getCipherSuite", "()Ljava/lang/String;", "jc_sslsession_getCipherSuite", "i64")
	inst("javax/net/ssl/SSLSession", "getPeerCertificates", "()[Ljava/security/cert/Certificate;", "jc_sslsession_getPeerCertificates", "i64")
	inst("javax/net/ssl/SSLSession", "getPeerCertificateChain", "()[Ljavax/security/cert/X509Certificate;", "jc_sslsession_getPeerCertificateChain", "i64")
	inst("javax/net/ssl/SSLSession", "getLocalCertificates", "()[Ljava/security/cert/Certificate;", "jc_sslsession_getLocalCertificates", "i64")
	inst("javax/net/ssl/SSLSession", "getPeerPrincipal", "()Ljava/security/Principal;", "jc_sslsession_getPeerPrincipal", "i64")
	inst("javax/net/ssl/SSLSession", "getLocalPrincipal", "()Ljava/security/Principal;", "jc_sslsession_getLocalPrincipal", "i64")
	inst("javax/net/ssl/SSLSession", "getPeerHost", "()Ljava/lang/String;", "jc_sslsession_getPeerHost", "i64")
	inst("javax/net/ssl/SSLSession", "getPeerPort", "()I", "jc_sslsession_getPeerPort", "i32")
	inst("javax/net/ssl/SSLSession", "getCreationTime", "()J", "jc_sslsession_getCreationTime", "i64")
	inst("javax/net/ssl/SSLSession", "getLastAccessedTime", "()J", "jc_sslsession_getLastAccessedTime", "i64")
	inst("javax/net/ssl/SSLSession", "getApplicationBufferSize", "()I", "jc_sslsession_getApplicationBufferSize", "i32")
	inst("javax/net/ssl/SSLSession", "getPacketBufferSize", "()I", "jc_sslsession_getPacketBufferSize", "i32")
	inst("javax/net/ssl/SSLSession", "invalidate", "()V", "jc_sslsession_invalidate", "void")
	inst("javax/net/ssl/SSLSession", "isValid", "()Z", "jc_sslsession_isValid", "i32")
	inst("javax/net/ssl/SSLSession", "getSessionContext", "()Ljavax/net/ssl/SSLSessionContext;", "jc_sslsession_getSessionContext", "i64")
	inst("javax/net/ssl/SSLSession", "getValue", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_sslsession_getValue", "i64", "i64")
	inst("javax/net/ssl/SSLSession", "putValue", "(Ljava/lang/String;Ljava/lang/Object;)V", "jc_sslsession_putValue", "void", "i64", "i64")
	inst("javax/net/ssl/SSLSession", "removeValue", "(Ljava/lang/String;)V", "jc_sslsession_removeValue", "void", "i64")
	inst("javax/net/ssl/SSLSession", "getValueNames", "()[Ljava/lang/String;", "jc_sslsession_getValueNames", "i64")
	inst("javax/net/ssl/SSLSessionContext", "getSessionCacheSize", "()I", "jc_sslsessioncontext_getSessionCacheSize", "i32")
	inst("javax/net/ssl/SSLSessionContext", "setSessionCacheSize", "(I)V", "jc_sslsessioncontext_setSessionCacheSize", "void", "i32")
	inst("javax/net/ssl/SSLSessionContext", "getSessionTimeout", "()I", "jc_sslsessioncontext_getSessionTimeout", "i32")
	inst("javax/net/ssl/SSLSessionContext", "setSessionTimeout", "(I)V", "jc_sslsessioncontext_setSessionTimeout", "void", "i32")
	inst("javax/net/ssl/SSLSessionContext", "getSession", "([B)Ljavax/net/ssl/SSLSession;", "jc_sslsessioncontext_getSession", "i64", "i64")
	inst("javax/net/ssl/SSLSessionContext", "getIds", "()Ljava/util/Enumeration;", "jc_sslsessioncontext_getIds", "i64")

	// SSLSocket / SSLServerSocket
	inst("javax/net/ssl/SSLSocket", "startHandshake", "()V", "jc_sslsocket_startHandshake", "void")
	inst("javax/net/ssl/SSLSocket", "getSession", "()Ljavax/net/ssl/SSLSession;", "jc_sslsocket_getSession", "i64")
	inst("javax/net/ssl/SSLSocket", "getHandshakeSession", "()Ljavax/net/ssl/SSLSession;", "jc_sslsocket_getHandshakeSession", "i64")
	inst("javax/net/ssl/SSLSocket", "getSupportedCipherSuites", "()[Ljava/lang/String;", "jc_sslsocket_getSupportedCipherSuites", "i64")
	inst("javax/net/ssl/SSLSocket", "getEnabledCipherSuites", "()[Ljava/lang/String;", "jc_sslsocket_getEnabledCipherSuites", "i64")
	inst("javax/net/ssl/SSLSocket", "setEnabledCipherSuites", "([Ljava/lang/String;)V", "jc_sslsocket_setEnabledCipherSuites", "void", "i64")
	inst("javax/net/ssl/SSLSocket", "getSupportedProtocols", "()[Ljava/lang/String;", "jc_sslsocket_getSupportedProtocols", "i64")
	inst("javax/net/ssl/SSLSocket", "getEnabledProtocols", "()[Ljava/lang/String;", "jc_sslsocket_getEnabledProtocols", "i64")
	inst("javax/net/ssl/SSLSocket", "setEnabledProtocols", "([Ljava/lang/String;)V", "jc_sslsocket_setEnabledProtocols", "void", "i64")
	inst("javax/net/ssl/SSLSocket", "setUseClientMode", "(Z)V", "jc_sslsocket_setUseClientMode", "void", "i32")
	inst("javax/net/ssl/SSLSocket", "getUseClientMode", "()Z", "jc_sslsocket_getUseClientMode", "i32")
	inst("javax/net/ssl/SSLSocket", "setNeedClientAuth", "(Z)V", "jc_sslsocket_setNeedClientAuth", "void", "i32")
	inst("javax/net/ssl/SSLSocket", "setWantClientAuth", "(Z)V", "jc_sslsocket_setWantClientAuth", "void", "i32")
	inst("javax/net/ssl/SSLSocket", "getNeedClientAuth", "()Z", "jc_sslsocket_getNeedClientAuth", "i32")
	inst("javax/net/ssl/SSLSocket", "getWantClientAuth", "()Z", "jc_sslsocket_getWantClientAuth", "i32")
	inst("javax/net/ssl/SSLSocket", "setEnableSessionCreation", "(Z)V", "jc_sslsocket_setEnableSessionCreation", "void", "i32")
	inst("javax/net/ssl/SSLSocket", "getEnableSessionCreation", "()Z", "jc_sslsocket_getEnableSessionCreation", "i32")
	inst("javax/net/ssl/SSLSocket", "getSSLParameters", "()Ljavax/net/ssl/SSLParameters;", "jc_sslsocket_getSSLParameters", "i64")
	inst("javax/net/ssl/SSLSocket", "setSSLParameters", "(Ljavax/net/ssl/SSLParameters;)V", "jc_sslsocket_setSSLParameters", "void", "i64")
	inst("javax/net/ssl/SSLSocket", "addHandshakeCompletedListener", "(Ljavax/net/ssl/HandshakeCompletedListener;)V", "jc_sslsocket_addHandshakeCompletedListener", "void", "i64")
	inst("javax/net/ssl/SSLSocket", "removeHandshakeCompletedListener", "(Ljavax/net/ssl/HandshakeCompletedListener;)V", "jc_sslsocket_removeHandshakeCompletedListener", "void", "i64")
	inst("javax/net/ssl/SSLSocket", "getInputStream", "()Ljava/io/InputStream;", "jc_ssl_socket_getInputStream", "i64")
	inst("javax/net/ssl/SSLSocket", "getOutputStream", "()Ljava/io/OutputStream;", "jc_ssl_socket_getOutputStream", "i64")
	inst("javax/net/ssl/SSLSocket", "close", "()V", "jc_ssl_socket_close", "void")

	inst("javax/net/ssl/SSLServerSocket", "accept", "()Ljava/net/Socket;", "jc_ssl_serversocket_accept", "i64")
	inst("javax/net/ssl/SSLServerSocket", "getSupportedCipherSuites", "()[Ljava/lang/String;", "jc_sslss_getSupportedCipherSuites", "i64")
	inst("javax/net/ssl/SSLServerSocket", "getEnabledCipherSuites", "()[Ljava/lang/String;", "jc_sslss_getEnabledCipherSuites", "i64")
	inst("javax/net/ssl/SSLServerSocket", "setEnabledCipherSuites", "([Ljava/lang/String;)V", "jc_sslss_setEnabledCipherSuites", "void", "i64")
	inst("javax/net/ssl/SSLServerSocket", "getSupportedProtocols", "()[Ljava/lang/String;", "jc_sslss_getSupportedProtocols", "i64")
	inst("javax/net/ssl/SSLServerSocket", "getEnabledProtocols", "()[Ljava/lang/String;", "jc_sslss_getEnabledProtocols", "i64")
	inst("javax/net/ssl/SSLServerSocket", "setEnabledProtocols", "([Ljava/lang/String;)V", "jc_sslss_setEnabledProtocols", "void", "i64")
	inst("javax/net/ssl/SSLServerSocket", "setNeedClientAuth", "(Z)V", "jc_sslss_setNeedClientAuth", "void", "i32")
	inst("javax/net/ssl/SSLServerSocket", "setWantClientAuth", "(Z)V", "jc_sslss_setWantClientAuth", "void", "i32")
	inst("javax/net/ssl/SSLServerSocket", "getNeedClientAuth", "()Z", "jc_sslss_getNeedClientAuth", "i32")
	inst("javax/net/ssl/SSLServerSocket", "getWantClientAuth", "()Z", "jc_sslss_getWantClientAuth", "i32")
	inst("javax/net/ssl/SSLServerSocket", "setUseClientMode", "(Z)V", "jc_sslss_setUseClientMode", "void", "i32")
	inst("javax/net/ssl/SSLServerSocket", "getUseClientMode", "()Z", "jc_sslss_getUseClientMode", "i32")
	inst("javax/net/ssl/SSLServerSocket", "setEnableSessionCreation", "(Z)V", "jc_sslss_setEnableSessionCreation", "void", "i32")
	inst("javax/net/ssl/SSLServerSocket", "getEnableSessionCreation", "()Z", "jc_sslss_getEnableSessionCreation", "i32")
	inst("javax/net/ssl/SSLServerSocket", "getSSLParameters", "()Ljavax/net/ssl/SSLParameters;", "jc_sslss_getSSLParameters", "i64")
	inst("javax/net/ssl/SSLServerSocket", "setSSLParameters", "(Ljavax/net/ssl/SSLParameters;)V", "jc_sslss_setSSLParameters", "void", "i64")

	// Socket factories
	static("javax/net/ssl/SSLSocketFactory", "getDefault", "()Ljavax/net/SocketFactory;", "jc_sslsf_getDefault", "i64")
	inst("javax/net/ssl/SSLSocketFactory", "getSupportedCipherSuites", "()[Ljava/lang/String;", "jc_sslsf_getSupportedCipherSuites", "i64")
	inst("javax/net/ssl/SSLSocketFactory", "getDefaultCipherSuites", "()[Ljava/lang/String;", "jc_sslsf_getDefaultCipherSuites", "i64")
	inst("javax/net/ssl/SSLSocketFactory", "createSocket", "(Ljava/lang/String;I)Ljava/net/Socket;", "jc_sslsf_createSocket_host", "i64", "i64", "i32")
	inst("javax/net/ssl/SSLSocketFactory", "createSocket", "(Ljava/lang/String;ILjava/net/InetAddress;I)Ljava/net/Socket;", "jc_sslsf_createSocket_host_local", "i64", "i64", "i32", "i64", "i32")
	inst("javax/net/ssl/SSLSocketFactory", "createSocket", "(Ljava/net/InetAddress;I)Ljava/net/Socket;", "jc_sslsf_createSocket_inet", "i64", "i64", "i32")
	inst("javax/net/ssl/SSLSocketFactory", "createSocket", "(Ljava/net/InetAddress;ILjava/net/InetAddress;I)Ljava/net/Socket;", "jc_sslsf_createSocket_inet_local", "i64", "i64", "i32", "i64", "i32")
	inst("javax/net/ssl/SSLSocketFactory", "createSocket", "(Ljava/net/Socket;Ljava/lang/String;IZ)Ljava/net/Socket;", "jc_sslsf_createSocket_wrap", "i64", "i64", "i32", "i64", "i32")
	static("javax/net/ssl/SSLServerSocketFactory", "getDefault", "()Ljavax/net/ServerSocketFactory;", "jc_sslssf_getDefault", "i64")
	inst("javax/net/ssl/SSLServerSocketFactory", "getSupportedCipherSuites", "()[Ljava/lang/String;", "jc_sslssf_getSupportedCipherSuites", "i64")
	inst("javax/net/ssl/SSLServerSocketFactory", "getDefaultCipherSuites", "()[Ljava/lang/String;", "jc_sslssf_getDefaultCipherSuites", "i64")
	inst("javax/net/ssl/SSLServerSocketFactory", "createServerSocket", "()Ljava/net/ServerSocket;", "jc_sslssf_createServerSocket0", "i64")
	inst("javax/net/ssl/SSLServerSocketFactory", "createServerSocket", "(I)Ljava/net/ServerSocket;", "jc_sslssf_createServerSocket_port", "i64", "i32")
	inst("javax/net/ssl/SSLServerSocketFactory", "createServerSocket", "(II)Ljava/net/ServerSocket;", "jc_sslssf_createServerSocket_port_backlog", "i64", "i32", "i32")
	inst("javax/net/ssl/SSLServerSocketFactory", "createServerSocket", "(IILjava/net/InetAddress;)Ljava/net/ServerSocket;", "jc_sslssf_createServerSocket_port_backlog_addr", "i64", "i32", "i32", "i64")

	// SSLEngine
	inst("javax/net/ssl/SSLEngine", "wrap", "(Ljava/nio/ByteBuffer;Ljava/nio/ByteBuffer;)Ljavax/net/ssl/SSLEngineResult;", "jc_sslengine_wrap", "i64", "i64", "i64")
	inst("javax/net/ssl/SSLEngine", "unwrap", "(Ljava/nio/ByteBuffer;Ljava/nio/ByteBuffer;)Ljavax/net/ssl/SSLEngineResult;", "jc_sslengine_unwrap", "i64", "i64", "i64")
	inst("javax/net/ssl/SSLEngine", "beginHandshake", "()V", "jc_sslengine_beginHandshake", "void")
	inst("javax/net/ssl/SSLEngine", "getHandshakeStatus", "()Ljavax/net/ssl/SSLEngineResult$HandshakeStatus;", "jc_sslengine_result_hs_enum", "i64")
	inst("javax/net/ssl/SSLEngine", "getDelegatedTask", "()Ljava/lang/Runnable;", "jc_sslengine_getDelegatedTask", "i64")
	inst("javax/net/ssl/SSLEngine", "closeOutbound", "()V", "jc_sslengine_closeOutbound", "void")
	inst("javax/net/ssl/SSLEngine", "closeInbound", "()V", "jc_sslengine_closeInbound", "void")
	inst("javax/net/ssl/SSLEngine", "isInboundDone", "()Z", "jc_sslengine_isInboundDone", "i32")
	inst("javax/net/ssl/SSLEngine", "isOutboundDone", "()Z", "jc_sslengine_isOutboundDone", "i32")
	inst("javax/net/ssl/SSLEngine", "setUseClientMode", "(Z)V", "jc_sslengine_setUseClientMode", "void", "i32")
	inst("javax/net/ssl/SSLEngine", "getUseClientMode", "()Z", "jc_sslengine_getUseClientMode", "i32")
	inst("javax/net/ssl/SSLEngine", "setNeedClientAuth", "(Z)V", "jc_sslengine_setNeedClientAuth", "void", "i32")
	inst("javax/net/ssl/SSLEngine", "setWantClientAuth", "(Z)V", "jc_sslengine_setWantClientAuth", "void", "i32")
	inst("javax/net/ssl/SSLEngine", "getNeedClientAuth", "()Z", "jc_sslengine_getNeedClientAuth", "i32")
	inst("javax/net/ssl/SSLEngine", "getWantClientAuth", "()Z", "jc_sslengine_getWantClientAuth", "i32")
	inst("javax/net/ssl/SSLEngine", "setEnableSessionCreation", "(Z)V", "jc_sslengine_setEnableSessionCreation", "void", "i32")
	inst("javax/net/ssl/SSLEngine", "getEnableSessionCreation", "()Z", "jc_sslengine_getEnableSessionCreation", "i32")
	inst("javax/net/ssl/SSLEngine", "getSupportedCipherSuites", "()[Ljava/lang/String;", "jc_sslengine_getSupportedCipherSuites", "i64")
	inst("javax/net/ssl/SSLEngine", "getEnabledCipherSuites", "()[Ljava/lang/String;", "jc_sslengine_getEnabledCipherSuites", "i64")
	inst("javax/net/ssl/SSLEngine", "setEnabledCipherSuites", "([Ljava/lang/String;)V", "jc_sslengine_setEnabledCipherSuites", "void", "i64")
	inst("javax/net/ssl/SSLEngine", "getSupportedProtocols", "()[Ljava/lang/String;", "jc_sslengine_getSupportedProtocols", "i64")
	inst("javax/net/ssl/SSLEngine", "getEnabledProtocols", "()[Ljava/lang/String;", "jc_sslengine_getEnabledProtocols", "i64")
	inst("javax/net/ssl/SSLEngine", "setEnabledProtocols", "([Ljava/lang/String;)V", "jc_sslengine_setEnabledProtocols", "void", "i64")
	inst("javax/net/ssl/SSLEngine", "getSSLParameters", "()Ljavax/net/ssl/SSLParameters;", "jc_sslengine_getSSLParameters", "i64")
	inst("javax/net/ssl/SSLEngine", "setSSLParameters", "(Ljavax/net/ssl/SSLParameters;)V", "jc_sslengine_setSSLParameters", "void", "i64")
	inst("javax/net/ssl/SSLEngine", "getPacketBufferSize", "()I", "jc_sslengine_getPacketBufferSize", "i32")
	inst("javax/net/ssl/SSLEngine", "getApplicationBufferSize", "()I", "jc_sslengine_getApplicationBufferSize", "i32")
	inst("javax/net/ssl/SSLEngine", "getSession", "()Ljavax/net/ssl/SSLSession;", "jc_sslengine_getSession", "i64")
	inst("javax/net/ssl/SSLEngine", "getHandshakeSession", "()Ljavax/net/ssl/SSLSession;", "jc_sslengine_getHandshakeSession", "i64")

	// SSLEngineResult
	inst("javax/net/ssl/SSLEngineResult", "getStatus", "()Ljavax/net/ssl/SSLEngineResult$Status;", "jc_sslengine_result_getStatus", "i64")
	inst("javax/net/ssl/SSLEngineResult", "getHandshakeStatus", "()Ljavax/net/ssl/SSLEngineResult$HandshakeStatus;", "jc_sslengine_result_getHandshakeStatus", "i64")
	inst("javax/net/ssl/SSLEngineResult", "bytesConsumed", "()I", "jc_sslengine_result_bytesConsumed", "i32")
	inst("javax/net/ssl/SSLEngineResult", "bytesProduced", "()I", "jc_sslengine_result_bytesProduced", "i32")
	inst("javax/net/ssl/SSLEngineResult", "toString", "()Ljava/lang/String;", "jc_sslengine_result_toString", "i64")
	for _, owner := range []string{"javax/net/ssl/SSLEngineResult$HandshakeStatus", "javax/net/ssl/SSLEngineResult$Status"} {
		if owner == "javax/net/ssl/SSLEngineResult$HandshakeStatus" {
			add(owner, "values", "()[Ljavax/net/ssl/SSLEngineResult$HandshakeStatus;", &Intrinsic{Sym: "jc_ssl_enum_values_hs", Ret: "i64"})
			add(owner, "valueOf", "(Ljava/lang/String;)Ljavax/net/ssl/SSLEngineResult$HandshakeStatus;", &Intrinsic{Sym: "jc_ssl_enum_valueOf_hs", Ret: "i64", Params: []string{"i64"}})
		} else {
			add(owner, "values", "()[Ljavax/net/ssl/SSLEngineResult$Status;", &Intrinsic{Sym: "jc_ssl_enum_values_st", Ret: "i64"})
			add(owner, "valueOf", "(Ljava/lang/String;)Ljavax/net/ssl/SSLEngineResult$Status;", &Intrinsic{Sym: "jc_ssl_enum_valueOf_st", Ret: "i64", Params: []string{"i64"}})
		}
		inst(owner, "name", "()Ljava/lang/String;", "jc_enum_name", "i64")
		inst(owner, "toString", "()Ljava/lang/String;", "jc_enum_name", "i64")
		inst(owner, "ordinal", "()I", "jc_enum_ordinal", "i32")
	}

	// HttpsURLConnection
	static("javax/net/ssl/HttpsURLConnection", "getDefaultSSLSocketFactory", "()Ljavax/net/ssl/SSLSocketFactory;", "jc_https_getDefaultSSLSocketFactory", "i64")
	static("javax/net/ssl/HttpsURLConnection", "setDefaultSSLSocketFactory", "(Ljavax/net/ssl/SSLSocketFactory;)V", "jc_https_setDefaultSSLSocketFactory", "void", "i64")
	static("javax/net/ssl/HttpsURLConnection", "getDefaultHostnameVerifier", "()Ljavax/net/ssl/HostnameVerifier;", "jc_https_getDefaultHostnameVerifier", "i64")
	static("javax/net/ssl/HttpsURLConnection", "setDefaultHostnameVerifier", "(Ljavax/net/ssl/HostnameVerifier;)V", "jc_https_setDefaultHostnameVerifier", "void", "i64")
	inst("javax/net/ssl/HttpsURLConnection", "getSSLSocketFactory", "()Ljavax/net/ssl/SSLSocketFactory;", "jc_https_getSSLSocketFactory", "i64")
	inst("javax/net/ssl/HttpsURLConnection", "setSSLSocketFactory", "(Ljavax/net/ssl/SSLSocketFactory;)V", "jc_https_setSSLSocketFactory", "void", "i64")
	inst("javax/net/ssl/HttpsURLConnection", "getHostnameVerifier", "()Ljavax/net/ssl/HostnameVerifier;", "jc_https_getHostnameVerifier", "i64")
	inst("javax/net/ssl/HttpsURLConnection", "setHostnameVerifier", "(Ljavax/net/ssl/HostnameVerifier;)V", "jc_https_setHostnameVerifier", "void", "i64")
	inst("javax/net/ssl/HttpsURLConnection", "getCipherSuite", "()Ljava/lang/String;", "jc_https_getCipherSuite", "i64")
	inst("javax/net/ssl/HttpsURLConnection", "getServerCertificates", "()[Ljava/security/cert/Certificate;", "jc_https_getServerCertificates", "i64")
	inst("javax/net/ssl/HttpsURLConnection", "getLocalCertificates", "()[Ljava/security/cert/Certificate;", "jc_https_getLocalCertificates", "i64")
	inst("javax/net/ssl/HttpsURLConnection", "getServerPrincipals", "()[Ljava/security/Principal;", "jc_https_getServerPrincipals", "i64")
	inst("javax/net/ssl/HttpsURLConnection", "getLocalPrincipal", "()Ljava/security/Principal;", "jc_https_getLocalPrincipal", "i64")
	inst("javax/net/ssl/HttpsURLConnection$DefaultHostnameVerifier", "verify", "(Ljava/lang/String;Ljavax/net/ssl/SSLSession;)Z", "jc_hostnameverifier_verify", "i32", "i64", "i64")

	// SNI
	inst("javax/net/ssl/SNIHostName", "<init>", "(Ljava/lang/String;)V", "jc_snihostname_init", "void", "i64")
	inst("javax/net/ssl/SNIHostName", "getAsciiName", "()Ljava/lang/String;", "jc_snihostname_getAsciiName", "i64")
	inst("javax/net/ssl/SNIServerName", "getType", "()I", "jc_sniname_getType", "i32")
	inst("javax/net/ssl/SNIHostName", "toString", "()Ljava/lang/String;", "jc_sniname_toString", "i64")
}

func sslItoa(i int) string {
	if i == 0 {
		return "0"
	}
	neg := i < 0
	if neg {
		i = -i
	}
	var b [20]byte
	p := len(b)
	for i > 0 {
		p--
		b[p] = byte('0' + i%10)
		i /= 10
	}
	if neg {
		p--
		b[p] = '-'
	}
	return string(b[p:])
}

func declareSSLRuntime(m *llvm.Module) {
	type fn struct {
		name   string
		ret    string
		params []string
	}
	list := []fn{
		{"jc_ssl_default_algorithm", "i64", nil},
		{"jc_tmf_getDefaultAlgorithm", "i64", nil},
		{"jc_kmf_defaultAlgorithm", "i64", nil},
		{"jc_sslengine_result_hs_enum", "i64", []string{"i64"}},
		{"jc_sslcontext_getInstance", "i64", []string{"i64"}},
		{"jc_sslcontext_getInstance_provider", "i64", []string{"i64", "i64"}},
		{"jc_sslcontext_getDefault", "i64", nil},
		{"jc_sslcontext_init", "void", []string{"i64", "i64", "i64", "i64"}},
		{"jc_sslcontext_getSocketFactory", "i64", []string{"i64"}},
		{"jc_sslcontext_getServerSocketFactory", "i64", []string{"i64"}},
		{"jc_sslcontext_createSSLEngine", "i64", []string{"i64"}},
		{"jc_sslcontext_createSSLEngine_host", "i64", []string{"i64", "i64", "i32"}},
		{"jc_sslcontext_getProtocol", "i64", []string{"i64"}},
		{"jc_sslcontext_getProvider", "i64", []string{"i64"}},
		{"jc_sslcontext_getSupportedSSLParameters", "i64", []string{"i64"}},
		{"jc_sslcontext_getDefaultSSLParameters", "i64", []string{"i64"}},
		{"jc_tmf_getInstance", "i64", []string{"i64"}},
		{"jc_tmf_getInstance_provider", "i64", []string{"i64", "i64"}},
		{"jc_tmf_init_ks", "void", []string{"i64", "i64"}},
		{"jc_tmf_init_params", "void", []string{"i64", "i64"}},
		{"jc_tmf_getTrustManagers", "i64", []string{"i64"}},
		{"jc_tmf_getAlgorithm", "i64", []string{"i64"}},
		{"jc_tmf_getProvider", "i64", []string{"i64"}},
		{"jc_kmf_getInstance", "i64", []string{"i64"}},
		{"jc_kmf_getInstance_provider", "i64", []string{"i64", "i64"}},
		{"jc_kmf_init", "void", []string{"i64", "i64", "i64"}},
		{"jc_kmf_getKeyManagers", "i64", []string{"i64"}},
		{"jc_kmf_getAlgorithm", "i64", []string{"i64"}},
		{"jc_kmf_getProvider", "i64", []string{"i64"}},
		{"jc_keymgr_getCertificateChain", "i64", []string{"i64", "i64"}},
		{"jc_keymgr_getPrivateKey", "i64", []string{"i64", "i64"}},
		{"jc_keymgr_getServerAliases", "i64", []string{"i64", "i64", "i64"}},
		{"jc_keymgr_getClientAliases", "i64", []string{"i64", "i64", "i64"}},
		{"jc_keymgr_chooseServerAlias", "i64", []string{"i64", "i64", "i64", "i64"}},
		{"jc_keymgr_chooseClientAlias", "i64", []string{"i64", "i64", "i64", "i64"}},
		{"jc_sslparams_getProtocols", "i64", []string{"i64"}},
		{"jc_sslparams_init_ciphers", "void", []string{"i64", "i64"}},
		{"jc_sslparams_init_ciphers_protocols", "void", []string{"i64", "i64", "i64"}},
		{"jc_sslparams_setProtocols", "void", []string{"i64", "i64"}},
		{"jc_sslparams_getCipherSuites", "i64", []string{"i64"}},
		{"jc_sslparams_setCipherSuites", "void", []string{"i64", "i64"}},
		{"jc_sslparams_setNeedClientAuth", "void", []string{"i64", "i32"}},
		{"jc_sslparams_getNeedClientAuth", "i32", []string{"i64"}},
		{"jc_sslparams_setWantClientAuth", "void", []string{"i64", "i32"}},
		{"jc_sslparams_getWantClientAuth", "i32", []string{"i64"}},
		{"jc_sslparams_setUseCipherSuitesOrder", "void", []string{"i64", "i32"}},
		{"jc_sslparams_getUseCipherSuitesOrder", "i32", []string{"i64"}},
		{"jc_sslparams_getEndpointIdentificationAlgorithm", "i64", []string{"i64"}},
		{"jc_sslparams_setEndpointIdentificationAlgorithm", "void", []string{"i64", "i64"}},
		{"jc_sslparams_setServerNames", "void", []string{"i64", "i64"}},
		{"jc_sslparams_getServerNames", "i64", []string{"i64"}},
		{"jc_sslparams_setAlgorithmConstraints", "void", []string{"i64", "i64"}},
		{"jc_sslparams_getAlgorithmConstraints", "i64", []string{"i64"}},
		{"jc_sslparams_setSNIMatchers", "void", []string{"i64", "i64"}},
		{"jc_sslparams_getSNIMatchers", "i64", []string{"i64"}},
		{"jc_sslsession_getId", "i64", []string{"i64"}},
		{"jc_sslsession_getProtocol", "i64", []string{"i64"}},
		{"jc_sslsession_getCipherSuite", "i64", []string{"i64"}},
		{"jc_sslsession_getPeerCertificates", "i64", []string{"i64"}},
		{"jc_sslsession_getPeerCertificateChain", "i64", []string{"i64"}},
		{"jc_sslsession_getLocalCertificates", "i64", []string{"i64"}},
		{"jc_sslsession_getPeerPrincipal", "i64", []string{"i64"}},
		{"jc_sslsession_getLocalPrincipal", "i64", []string{"i64"}},
		{"jc_sslsession_getPeerHost", "i64", []string{"i64"}},
		{"jc_sslsession_getPeerPort", "i32", []string{"i64"}},
		{"jc_sslsession_getCreationTime", "i64", []string{"i64"}},
		{"jc_sslsession_getLastAccessedTime", "i64", []string{"i64"}},
		{"jc_sslsession_getApplicationBufferSize", "i32", []string{"i64"}},
		{"jc_sslsession_getPacketBufferSize", "i32", []string{"i64"}},
		{"jc_sslsession_invalidate", "void", []string{"i64"}},
		{"jc_sslsession_isValid", "i32", []string{"i64"}},
		{"jc_sslsession_getSessionContext", "i64", []string{"i64"}},
		{"jc_sslsession_getValue", "i64", []string{"i64", "i64"}},
		{"jc_sslsession_putValue", "void", []string{"i64", "i64", "i64"}},
		{"jc_sslsession_removeValue", "void", []string{"i64", "i64"}},
		{"jc_sslsession_getValueNames", "i64", []string{"i64"}},
		{"jc_sslsessioncontext_getSessionCacheSize", "i32", []string{"i64"}},
		{"jc_sslsessioncontext_setSessionCacheSize", "void", []string{"i64", "i32"}},
		{"jc_sslsessioncontext_getSessionTimeout", "i32", []string{"i64"}},
		{"jc_sslsessioncontext_setSessionTimeout", "void", []string{"i64", "i32"}},
		{"jc_sslsessioncontext_getSession", "i64", []string{"i64", "i64"}},
		{"jc_sslsessioncontext_getIds", "i64", []string{"i64"}},
		{"jc_ssl_socket_getInputStream", "i64", []string{"i64"}},
		{"jc_ssl_socket_getOutputStream", "i64", []string{"i64"}},
		{"jc_ssl_socket_close", "void", []string{"i64"}},
		{"jc_sslsocket_startHandshake", "void", []string{"i64"}},
		{"jc_sslsocket_getSession", "i64", []string{"i64"}},
		{"jc_sslsocket_getHandshakeSession", "i64", []string{"i64"}},
		{"jc_sslsocket_getSupportedCipherSuites", "i64", []string{"i64"}},
		{"jc_sslsocket_getSupportedProtocols", "i64", []string{"i64"}},
		{"jc_sslsocket_getEnabledCipherSuites", "i64", []string{"i64"}},
		{"jc_sslsocket_setEnabledCipherSuites", "void", []string{"i64", "i64"}},
		{"jc_sslsocket_getEnabledProtocols", "i64", []string{"i64"}},
		{"jc_sslsocket_setEnabledProtocols", "void", []string{"i64", "i64"}},
		{"jc_sslsocket_setUseClientMode", "void", []string{"i64", "i32"}},
		{"jc_sslsocket_getUseClientMode", "i32", []string{"i64"}},
		{"jc_sslsocket_setNeedClientAuth", "void", []string{"i64", "i32"}},
		{"jc_sslsocket_setWantClientAuth", "void", []string{"i64", "i32"}},
		{"jc_sslsocket_getNeedClientAuth", "i32", []string{"i64"}},
		{"jc_sslsocket_getWantClientAuth", "i32", []string{"i64"}},
		{"jc_sslsocket_setEnableSessionCreation", "void", []string{"i64", "i32"}},
		{"jc_sslsocket_getEnableSessionCreation", "i32", []string{"i64"}},
		{"jc_sslsocket_getSSLParameters", "i64", []string{"i64"}},
		{"jc_sslsocket_setSSLParameters", "void", []string{"i64", "i64"}},
		{"jc_sslsocket_addHandshakeCompletedListener", "void", []string{"i64", "i64"}},
		{"jc_sslsocket_removeHandshakeCompletedListener", "void", []string{"i64", "i64"}},
		{"jc_sslsf_getDefault", "i64", nil},
		{"jc_sslssf_getDefault", "i64", nil},
		{"jc_sslsf_getSupportedCipherSuites", "i64", []string{"i64"}},
		{"jc_sslsf_getDefaultCipherSuites", "i64", []string{"i64"}},
		{"jc_sslssf_getSupportedCipherSuites", "i64", []string{"i64"}},
		{"jc_sslssf_getDefaultCipherSuites", "i64", []string{"i64"}},
		{"jc_sslsf_createSocket_host", "i64", []string{"i64", "i64", "i32"}},
		{"jc_sslsf_createSocket_host_local", "i64", []string{"i64", "i64", "i32", "i64", "i32"}},
		{"jc_sslsf_createSocket_inet", "i64", []string{"i64", "i64", "i32"}},
		{"jc_sslsf_createSocket_inet_local", "i64", []string{"i64", "i64", "i32", "i64", "i32"}},
		{"jc_sslsf_createSocket_wrap", "i64", []string{"i64", "i64", "i32", "i64", "i32"}},
		{"jc_sslssf_createServerSocket0", "i64", []string{"i64"}},
		{"jc_sslssf_createServerSocket_port", "i64", []string{"i64", "i32"}},
		{"jc_sslssf_createServerSocket_port_backlog", "i64", []string{"i64", "i32", "i32"}},
		{"jc_sslssf_createServerSocket_port_backlog_addr", "i64", []string{"i64", "i32", "i32", "i64"}},
		{"jc_ssl_serversocket_accept", "i64", []string{"i64"}},
		{"jc_sslss_getSupportedCipherSuites", "i64", []string{"i64"}},
		{"jc_sslss_getEnabledCipherSuites", "i64", []string{"i64"}},
		{"jc_sslss_setEnabledCipherSuites", "void", []string{"i64", "i64"}},
		{"jc_sslss_getSupportedProtocols", "i64", []string{"i64"}},
		{"jc_sslss_getEnabledProtocols", "i64", []string{"i64"}},
		{"jc_sslss_setEnabledProtocols", "void", []string{"i64", "i64"}},
		{"jc_sslss_setNeedClientAuth", "void", []string{"i64", "i32"}},
		{"jc_sslss_setWantClientAuth", "void", []string{"i64", "i32"}},
		{"jc_sslss_getNeedClientAuth", "i32", []string{"i64"}},
		{"jc_sslss_getWantClientAuth", "i32", []string{"i64"}},
		{"jc_sslss_setUseClientMode", "void", []string{"i64", "i32"}},
		{"jc_sslss_getUseClientMode", "i32", []string{"i64"}},
		{"jc_sslss_setEnableSessionCreation", "void", []string{"i64", "i32"}},
		{"jc_sslss_getEnableSessionCreation", "i32", []string{"i64"}},
		{"jc_sslss_getSSLParameters", "i64", []string{"i64"}},
		{"jc_sslss_setSSLParameters", "void", []string{"i64", "i64"}},
		{"jc_sslengine_wrap", "i64", []string{"i64", "i64", "i64"}},
		{"jc_sslengine_unwrap", "i64", []string{"i64", "i64", "i64"}},
		{"jc_sslengine_beginHandshake", "void", []string{"i64"}},
		{"jc_sslengine_getHandshakeStatus", "i32", []string{"i64"}},
		{"jc_sslengine_getDelegatedTask", "i64", []string{"i64"}},
		{"jc_sslengine_closeOutbound", "void", []string{"i64"}},
		{"jc_sslengine_closeInbound", "void", []string{"i64"}},
		{"jc_sslengine_isInboundDone", "i32", []string{"i64"}},
		{"jc_sslengine_isOutboundDone", "i32", []string{"i64"}},
		{"jc_sslengine_setUseClientMode", "void", []string{"i64", "i32"}},
		{"jc_sslengine_getUseClientMode", "i32", []string{"i64"}},
		{"jc_sslengine_setNeedClientAuth", "void", []string{"i64", "i32"}},
		{"jc_sslengine_setWantClientAuth", "void", []string{"i64", "i32"}},
		{"jc_sslengine_getNeedClientAuth", "i32", []string{"i64"}},
		{"jc_sslengine_getWantClientAuth", "i32", []string{"i64"}},
		{"jc_sslengine_setEnableSessionCreation", "void", []string{"i64", "i32"}},
		{"jc_sslengine_getEnableSessionCreation", "i32", []string{"i64"}},
		{"jc_sslengine_getSupportedCipherSuites", "i64", []string{"i64"}},
		{"jc_sslengine_getEnabledCipherSuites", "i64", []string{"i64"}},
		{"jc_sslengine_setEnabledCipherSuites", "void", []string{"i64", "i64"}},
		{"jc_sslengine_getSupportedProtocols", "i64", []string{"i64"}},
		{"jc_sslengine_getEnabledProtocols", "i64", []string{"i64"}},
		{"jc_sslengine_setEnabledProtocols", "void", []string{"i64", "i64"}},
		{"jc_sslengine_getSSLParameters", "i64", []string{"i64"}},
		{"jc_sslengine_setSSLParameters", "void", []string{"i64", "i64"}},
		{"jc_sslengine_getPacketBufferSize", "i32", []string{"i64"}},
		{"jc_sslengine_getApplicationBufferSize", "i32", []string{"i64"}},
		{"jc_sslengine_getSession", "i64", []string{"i64"}},
		{"jc_sslengine_getHandshakeSession", "i64", []string{"i64"}},
		{"jc_sslengine_result_getStatus", "i64", []string{"i64"}},
		{"jc_sslengine_result_getHandshakeStatus", "i64", []string{"i64"}},
		{"jc_sslengine_result_bytesConsumed", "i32", []string{"i64"}},
		{"jc_sslengine_result_bytesProduced", "i32", []string{"i64"}},
		{"jc_sslengine_result_toString", "i64", []string{"i64"}},
		{"jc_ssl_enum_const", "i64", []string{"i32", "i32"}},
		{"jc_ssl_enum_valueOf", "i64", []string{"i32", "i64"}},
		{"jc_ssl_enum_values", "i64", []string{"i32"}},
		{"jc_ssl_enum_valueOf_hs", "i64", []string{"i64"}},
		{"jc_ssl_enum_valueOf_st", "i64", []string{"i64"}},
		{"jc_ssl_enum_values_hs", "i64", nil},
		{"jc_ssl_enum_values_st", "i64", nil},
		{"jc_https_getDefaultSSLSocketFactory", "i64", nil},
		{"jc_https_setDefaultSSLSocketFactory", "void", []string{"i64"}},
		{"jc_https_getDefaultHostnameVerifier", "i64", nil},
		{"jc_https_setDefaultHostnameVerifier", "void", []string{"i64"}},
		{"jc_https_getSSLSocketFactory", "i64", []string{"i64"}},
		{"jc_https_setSSLSocketFactory", "void", []string{"i64", "i64"}},
		{"jc_https_getHostnameVerifier", "i64", []string{"i64"}},
		{"jc_https_setHostnameVerifier", "void", []string{"i64", "i64"}},
		{"jc_https_getCipherSuite", "i64", []string{"i64"}},
		{"jc_https_getServerCertificates", "i64", []string{"i64"}},
		{"jc_https_getLocalCertificates", "i64", []string{"i64"}},
		{"jc_https_getServerPrincipals", "i64", []string{"i64"}},
		{"jc_https_getLocalPrincipal", "i64", []string{"i64"}},
		{"jc_hostnameverifier_verify", "i32", []string{"i64", "i64", "i64"}},
		{"jc_snihostname_init", "i64", []string{"i64", "i64"}},
		{"jc_snihostname_getAsciiName", "i64", []string{"i64"}},
		{"jc_sniname_getType", "i32", []string{"i64"}},
		{"jc_sniname_toString", "i64", []string{"i64"}},
	}
	seen := map[string]bool{}
	for _, f := range list {
		if seen[f.name] {
			continue
		}
		seen[f.name] = true
		m.Extern(f.name, f.ret, f.params, false)
	}
}
