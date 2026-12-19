package compile

// com.sun.net.httpserver HTTP server surface (plain HTTP, filters, contexts,
// basic authentication and the HttpExchange request/response bridge). The
// implementation lives in runtime/jc_httpserver.c.

var httpServerReq = []string{
	"com/sun/net/httpserver/HttpServer", "com/sun/net/httpserver/HttpsServer",
	"com/sun/net/httpserver/HttpContext", "com/sun/net/httpserver/HttpExchange",
	"com/sun/net/httpserver/Headers", "com/sun/net/httpserver/HttpHandler",
	"com/sun/net/httpserver/Filter", "com/sun/net/httpserver/Filter$Chain",
	"com/sun/net/httpserver/Authenticator", "com/sun/net/httpserver/Authenticator$Result",
	"com/sun/net/httpserver/Authenticator$Success", "com/sun/net/httpserver/Authenticator$Failure",
	"com/sun/net/httpserver/Authenticator$Retry", "com/sun/net/httpserver/BasicAuthenticator",
	"com/sun/net/httpserver/HttpPrincipal", "com/sun/net/httpserver/HttpsConfigurator",
	"com/sun/net/httpserver/HttpsParameters",
	"java/net/InetSocketAddress", "java/net/InetAddress", "java/net/ServerSocket",
	"java/net/Socket", "java/net/URI", "java/net/BindException", "java/net/ConnectException",
	"java/net/SocketException", "java/net/SocketTimeoutException",
	"java/io/InputStream", "java/io/OutputStream", "java/io/IOException",
	"java/lang/AutoCloseable", "java/lang/Object", "java/lang/String", "java/lang/Class",
	"java/lang/Throwable", "java/lang/Exception", "java/lang/RuntimeException",
	"java/lang/IllegalArgumentException", "java/lang/IllegalStateException",
	"java/lang/NullPointerException", "java/lang/UnsupportedOperationException",
	"java/util/ArrayList", "java/util/LinkedHashMap", "java/util/LinkedHashSet",
	"java/util/HashMap", "java/util/Map", "java/util/List", "java/util/Set",
	"java/util/Collection", "java/util/Iterator", "java/util/concurrent/Executor",
	"java/security/Principal", "javax/net/ssl/SSLContext", "javax/net/ssl/SSLParameters",
	"[B", "[Lcom/sun/net/httpserver/Filter;",
}

func init() {
	for name, def := range map[string]builtinDef{
		"com/sun/net/httpserver/HttpServer": {
			Name: "com/sun/net/httpserver/HttpServer", Super: "java/lang/Object", Size: 16,
		},
		"com/sun/net/httpserver/HttpsServer": {
			Name: "com/sun/net/httpserver/HttpsServer", Super: "com/sun/net/httpserver/HttpServer", Size: 16,
		},
		"com/sun/net/httpserver/HttpContext": {
			Name: "com/sun/net/httpserver/HttpContext", Super: "java/lang/Object", Size: 16,
		},
		"com/sun/net/httpserver/HttpExchange": {
			Name: "com/sun/net/httpserver/HttpExchange", Super: "java/lang/Object", Size: 16,
		},
		"com/sun/net/httpserver/Headers": {
			Name: "com/sun/net/httpserver/Headers", Super: "java/lang/Object", Size: 16,
		},
		"com/sun/net/httpserver/HttpHandler": {
			Name: "com/sun/net/httpserver/HttpHandler", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"handle", "(Lcom/sun/net/httpserver/HttpExchange;)V"}},
		},
		"com/sun/net/httpserver/Filter": {
			Name: "com/sun/net/httpserver/Filter", Super: "java/lang/Object", Size: 8,
			Methods: [][2]string{
				{"doFilter", "(Lcom/sun/net/httpserver/HttpExchange;Lcom/sun/net/httpserver/Filter$Chain;)V"},
				{"description", "()Ljava/lang/String;"},
				{"init", "(Lcom/sun/net/httpserver/HttpContext;)V"},
				{"destroy", "()V"},
			},
		},
		"com/sun/net/httpserver/Filter$Chain": {
			Name: "com/sun/net/httpserver/Filter$Chain", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{{"doFilter", "(Lcom/sun/net/httpserver/HttpExchange;)V"}},
		},
		"com/sun/net/httpserver/Authenticator": {
			Name: "com/sun/net/httpserver/Authenticator", Super: "java/lang/Object", Size: 8,
			Methods: [][2]string{
				{"authenticate", "(Lcom/sun/net/httpserver/HttpExchange;)Lcom/sun/net/httpserver/Authenticator$Result;"},
			},
		},
		"com/sun/net/httpserver/Authenticator$Result": {
			Name: "com/sun/net/httpserver/Authenticator$Result", Super: "java/lang/Object", Size: 16,
		},
		"com/sun/net/httpserver/Authenticator$Success": {
			Name: "com/sun/net/httpserver/Authenticator$Success", Super: "com/sun/net/httpserver/Authenticator$Result", Size: 16,
		},
		"com/sun/net/httpserver/Authenticator$Failure": {
			Name: "com/sun/net/httpserver/Authenticator$Failure", Super: "com/sun/net/httpserver/Authenticator$Result", Size: 16,
		},
		"com/sun/net/httpserver/Authenticator$Retry": {
			Name: "com/sun/net/httpserver/Authenticator$Retry", Super: "com/sun/net/httpserver/Authenticator$Result", Size: 16,
		},
		"com/sun/net/httpserver/BasicAuthenticator": {
			Name: "com/sun/net/httpserver/BasicAuthenticator", Super: "com/sun/net/httpserver/Authenticator", Size: 16,
			Methods: [][2]string{
				{"checkCredentials", "(Ljava/lang/String;Ljava/lang/String;)Z"},
			},
		},
		"com/sun/net/httpserver/HttpPrincipal": {
			Name: "com/sun/net/httpserver/HttpPrincipal", Super: "java/lang/Object", Size: 16,
		},
		"com/sun/net/httpserver/HttpsConfigurator": {
			Name: "com/sun/net/httpserver/HttpsConfigurator", Super: "java/lang/Object", Size: 16,
		},
		"com/sun/net/httpserver/HttpsParameters": {
			Name: "com/sun/net/httpserver/HttpsParameters", Super: "java/lang/Object", Size: 16,
		},
	} {
		builtinDefs[name] = def
	}
	builtinIfaces["com/sun/net/httpserver/Headers"] = []string{"java/util/Map"}
	builtinIfaces["com/sun/net/httpserver/HttpExchange"] = []string{"java/lang/AutoCloseable"}
	builtinIfaces["com/sun/net/httpserver/HttpPrincipal"] = []string{"java/security/Principal"}

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if len(in.Requires) == 0 {
			in.Requires = httpServerReq
		}
		registerRuntimeDecl(in)
		intrinsics[intKey(owner, name, desc)] = in
	}
	stat := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params})
	}
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true})
	}

	hs := "com/sun/net/httpserver/HttpServer"
	stat(hs, "create", "()L"+"com/sun/net/httpserver/HttpServer;", "jc_hs_HttpServer_create0", "i64")
	stat(hs, "create", "(Ljava/net/InetSocketAddress;I)Lcom/sun/net/httpserver/HttpServer;",
		"jc_hs_HttpServer_create", "i64", "i64", "i32")
	stat(hs, "create", "(Ljava/net/InetSocketAddress;ILjava/lang/String;)Lcom/sun/net/httpserver/HttpServer;",
		"jc_hs_HttpServer_create_proto", "i64", "i64", "i32", "i64")
	inst(hs, "bind", "(Ljava/net/InetSocketAddress;I)V", "jc_hs_HttpServer_bind", "void", "i64", "i32")
	inst(hs, "getAddress", "()Ljava/net/InetSocketAddress;", "jc_hs_HttpServer_getAddress", "i64")
	inst(hs, "getProtocol", "()Ljava/lang/String;", "jc_hs_HttpServer_getProtocol", "i64")
	inst(hs, "createContext", "(Ljava/lang/String;)Lcom/sun/net/httpserver/HttpContext;",
		"jc_hs_HttpServer_createContext_path", "i64", "i64")
	inst(hs, "createContext", "(Ljava/lang/String;Lcom/sun/net/httpserver/HttpHandler;)Lcom/sun/net/httpserver/HttpContext;",
		"jc_hs_HttpServer_createContext_handler2", "i64", "i64", "i64")
	inst(hs, "createContext", "(Ljava/lang/String;Lcom/sun/net/httpserver/HttpHandler;[Lcom/sun/net/httpserver/Filter;)Lcom/sun/net/httpserver/HttpContext;",
		"jc_hs_HttpServer_createContext2", "i64", "i64", "i64", "i64")
	inst(hs, "removeContext", "(Ljava/lang/String;)V", "jc_hs_HttpServer_removeContext_path3", "void", "i64")
	inst(hs, "removeContext", "(Lcom/sun/net/httpserver/HttpContext;)V", "jc_hs_HttpServer_removeContext2", "void", "i64")
	inst(hs, "setExecutor", "(Ljava/util/concurrent/Executor;)V", "jc_hs_HttpServer_setExecutor", "void", "i64")
	inst(hs, "getExecutor", "()Ljava/util/concurrent/Executor;", "jc_hs_HttpServer_getExecutor", "i64")
	inst(hs, "start", "()V", "jc_hs_HttpServer_start", "void")
	inst(hs, "stop", "(I)V", "jc_hs_HttpServer_stop", "void", "i32")

	hss := "com/sun/net/httpserver/HttpsServer"
	stat(hss, "create", "()Lcom/sun/net/httpserver/HttpsServer;", "jc_hs_HttpsServer_create0", "i64")
	stat(hss, "create", "(Ljava/net/InetSocketAddress;I)Lcom/sun/net/httpserver/HttpsServer;",
		"jc_hs_HttpsServer_create", "i64", "i64", "i32")
	stat(hss, "create", "(Ljava/net/InetSocketAddress;ILjava/lang/String;)Lcom/sun/net/httpserver/HttpsServer;",
		"jc_hs_HttpsServer_create_proto", "i64", "i64", "i32", "i64")
	inst(hss, "setHttpsConfigurator", "(Lcom/sun/net/httpserver/HttpsConfigurator;)V",
		"jc_hs_HttpsServer_setHttpsConfigurator", "void", "i64")
	inst(hss, "getHttpsConfigurator", "()Lcom/sun/net/httpserver/HttpsConfigurator;",
		"jc_hs_HttpsServer_getHttpsConfigurator", "i64")

	ctx := "com/sun/net/httpserver/HttpContext"
	inst(ctx, "getPath", "()Ljava/lang/String;", "jc_hs_HttpContext_getPath", "i64")
	inst(ctx, "getHandler", "()Lcom/sun/net/httpserver/HttpHandler;", "jc_hs_HttpContext_getHandler", "i64")
	inst(ctx, "setHandler", "(Lcom/sun/net/httpserver/HttpHandler;)V", "jc_hs_HttpContext_setHandler", "void", "i64")
	inst(ctx, "getAttributes", "()Ljava/util/Map;", "jc_hs_HttpContext_getAttributes", "i64")
	inst(ctx, "getServer", "()Lcom/sun/net/httpserver/HttpServer;", "jc_hs_HttpContext_getServer", "i64")
	inst(ctx, "getFilters", "()Ljava/util/List;", "jc_hs_HttpContext_getFilters", "i64")
	inst(ctx, "setAuthenticator", "(Lcom/sun/net/httpserver/Authenticator;)Lcom/sun/net/httpserver/Authenticator;",
		"jc_hs_HttpContext_setAuthenticator", "i64", "i64")
	inst(ctx, "getAuthenticator", "()Lcom/sun/net/httpserver/Authenticator;",
		"jc_hs_HttpContext_getAuthenticator", "i64")

	ex := "com/sun/net/httpserver/HttpExchange"
	inst(ex, "getRequestHeaders", "()Lcom/sun/net/httpserver/Headers;", "jc_hs_exchange_getRequestHeaders", "i64")
	inst(ex, "getResponseHeaders", "()Lcom/sun/net/httpserver/Headers;", "jc_hs_exchange_getResponseHeaders", "i64")
	inst(ex, "getRequestURI", "()Ljava/net/URI;", "jc_hs_exchange_getRequestURI", "i64")
	inst(ex, "getRequestMethod", "()Ljava/lang/String;", "jc_hs_exchange_getRequestMethod", "i64")
	inst(ex, "getHttpContext", "()Lcom/sun/net/httpserver/HttpContext;", "jc_hs_exchange_getHttpContext", "i64")
	inst(ex, "getRequestBody", "()Ljava/io/InputStream;", "jc_hs_exchange_getRequestBody", "i64")
	inst(ex, "getResponseBody", "()Ljava/io/OutputStream;", "jc_hs_exchange_getResponseBody", "i64")
	inst(ex, "sendResponseHeaders", "(IJ)V", "jc_hs_exchange_sendResponseHeaders", "void", "i32", "i64")
	inst(ex, "close", "()V", "jc_hs_exchange_close", "void")
	inst(ex, "getRemoteAddress", "()Ljava/net/InetSocketAddress;", "jc_hs_exchange_getRemoteAddress", "i64")
	inst(ex, "getLocalAddress", "()Ljava/net/InetSocketAddress;", "jc_hs_exchange_getLocalAddress", "i64")
	inst(ex, "getProtocol", "()Ljava/lang/String;", "jc_hs_exchange_getProtocol", "i64")
	inst(ex, "setStreams", "(Ljava/io/InputStream;Ljava/io/OutputStream;)V", "jc_hs_exchange_setStreams", "void", "i64", "i64")
	inst(ex, "setAttribute", "(Ljava/lang/String;Ljava/lang/Object;)V", "jc_hs_exchange_setAttribute", "void", "i64", "i64")
	inst(ex, "getAttribute", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_hs_exchange_getAttribute", "i64", "i64")
	inst(ex, "getPrincipal", "()Lcom/sun/net/httpserver/HttpPrincipal;", "jc_hs_exchange_getPrincipal", "i64")

	hd := "com/sun/net/httpserver/Headers"
	inst(hd, "<init>", "()V", "jc_hs_headers_init", "void")
	inst(hd, "getFirst", "(Ljava/lang/String;)Ljava/lang/String;", "jc_hs_headers_getFirst", "i64", "i64")
	inst(hd, "add", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_hs_headers_add", "void", "i64", "i64")
	inst(hd, "set", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_hs_headers_set", "void", "i64", "i64")
	inst(hd, "get", "(Ljava/lang/Object;)Ljava/util/List;", "jc_hs_headers_get", "i64", "i64")
	inst(hd, "get", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_hs_headers_get", "i64", "i64")
	inst(hd, "put", "(Ljava/lang/String;Ljava/util/List;)Ljava/util/List;", "jc_hs_headers_put", "i64", "i64", "i64")
	inst(hd, "put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_hs_headers_put", "i64", "i64", "i64")
	inst(hd, "remove", "(Ljava/lang/Object;)Ljava/util/List;", "jc_hs_headers_remove", "i64", "i64")
	inst(hd, "remove", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_hs_headers_remove", "i64", "i64")
	inst(hd, "size", "()I", "jc_hs_headers_size", "i32")
	inst(hd, "isEmpty", "()Z", "jc_hs_headers_isEmpty", "i32")
	inst(hd, "containsKey", "(Ljava/lang/Object;)Z", "jc_hs_headers_containsKey", "i32", "i64")
	inst(hd, "containsValue", "(Ljava/lang/Object;)Z", "jc_hs_headers_containsValue", "i32", "i64")
	inst(hd, "keySet", "()Ljava/util/Set;", "jc_hs_headers_keySet", "i64")
	inst(hd, "values", "()Ljava/util/Collection;", "jc_hs_headers_values", "i64")
	inst(hd, "entrySet", "()Ljava/util/Set;", "jc_hs_headers_entrySet", "i64")
	inst(hd, "putAll", "(Ljava/util/Map;)V", "jc_hs_headers_putAll", "void", "i64")
	inst(hd, "clear", "()V", "jc_hs_headers_clear", "void")
	inst(hd, "equals", "(Ljava/lang/Object;)Z", "jc_hs_headers_equals", "i32", "i64")
	inst(hd, "hashCode", "()I", "jc_hs_headers_hashCode", "i32")
	inst(hd, "toString", "()Ljava/lang/String;", "jc_hs_headers_toString", "i64")

	flt := "com/sun/net/httpserver/Filter"
	inst(flt, "<init>", "()V", "jc_hs_auth_noop", "void")
	inst("com/sun/net/httpserver/Filter$Chain", "<init>", "()V", "jc_hs_auth_noop", "void")
	inst("com/sun/net/httpserver/Filter$Chain", "doFilter", "(Lcom/sun/net/httpserver/HttpExchange;)V",
		"jc_hs_chain_doFilter", "void", "i64")

	auth := "com/sun/net/httpserver/Authenticator"
	inst(auth, "<init>", "()V", "jc_hs_auth_noop", "void")
	res := "com/sun/net/httpserver/Authenticator$Result"
	inst(res, "<init>", "()V", "jc_hs_auth_noop", "void")
	inst("com/sun/net/httpserver/Authenticator$Success", "<init>", "(Lcom/sun/net/httpserver/HttpPrincipal;)V",
		"jc_hs_auth_success_init", "void", "i64")
	inst("com/sun/net/httpserver/Authenticator$Success", "getPrincipal", "()Lcom/sun/net/httpserver/HttpPrincipal;",
		"jc_hs_auth_success_getPrincipal", "i64")
	inst("com/sun/net/httpserver/Authenticator$Failure", "<init>", "(I)V",
		"jc_hs_auth_failure_init", "void", "i32")
	inst("com/sun/net/httpserver/Authenticator$Failure", "getResponseCode", "()I",
		"jc_hs_auth_failure_getResponseCode", "i32")
	inst("com/sun/net/httpserver/Authenticator$Retry", "<init>", "(ILcom/sun/net/httpserver/Headers;)V",
		"jc_hs_auth_retry_init", "void", "i32", "i64")
	inst("com/sun/net/httpserver/Authenticator$Retry", "getResponseCode", "()I",
		"jc_hs_auth_retry_getResponseCode", "i32")
	inst("com/sun/net/httpserver/Authenticator$Retry", "getResponseHeaders", "()Lcom/sun/net/httpserver/Headers;",
		"jc_hs_auth_retry_getResponseHeaders", "i64")

	ba := "com/sun/net/httpserver/BasicAuthenticator"
	inst(ba, "<init>", "(Ljava/lang/String;)V", "jc_hs_basic_init", "void", "i64")
	inst(ba, "getRealm", "()Ljava/lang/String;", "jc_hs_basic_getRealm", "i64")
	inst(ba, "authenticate", "(Lcom/sun/net/httpserver/HttpExchange;)Lcom/sun/net/httpserver/Authenticator$Result;",
		"jc_hs_basic_authenticate", "i64", "i64")

	pr := "com/sun/net/httpserver/HttpPrincipal"
	inst(pr, "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_hs_principal_init", "void", "i64", "i64")
	inst(pr, "getUsername", "()Ljava/lang/String;", "jc_hs_principal_getUsername", "i64")
	inst(pr, "getRealm", "()Ljava/lang/String;", "jc_hs_principal_getRealm", "i64")
	inst(pr, "getName", "()Ljava/lang/String;", "jc_hs_principal_getName", "i64")
	inst(pr, "equals", "(Ljava/lang/Object;)Z", "jc_hs_principal_equals", "i32", "i64")
	inst(pr, "hashCode", "()I", "jc_hs_principal_hashCode", "i32")
	inst(pr, "toString", "()Ljava/lang/String;", "jc_hs_principal_toString", "i64")

	hc := "com/sun/net/httpserver/HttpsConfigurator"
	inst(hc, "<init>", "(Ljavax/net/ssl/SSLContext;)V", "jc_hs_httpsconfig_init", "void", "i64")
	inst(hc, "getSSLContext", "()Ljavax/net/ssl/SSLContext;", "jc_hs_httpsconfig_getSSLContext", "i64")
	inst(hc, "configure", "(Lcom/sun/net/httpserver/HttpsParameters;)V", "jc_hs_httpsconfig_configure", "void", "i64")
	hp := "com/sun/net/httpserver/HttpsParameters"
	inst(hp, "<init>", "()V", "jc_hs_httpsparams_noop", "void")
	inst(hp, "getSSLParameters", "()Ljavax/net/ssl/SSLParameters;", "jc_hs_httpsparams_getObj", "i64")
	inst(hp, "setSSLParameters", "(Ljavax/net/ssl/SSLParameters;)V", "jc_hs_httpsparams_noop2", "void", "i64")
	inst(hp, "getNeedClientAuth", "()Z", "jc_hs_httpsparams_getBool", "i32")
	inst(hp, "setNeedClientAuth", "(Z)V", "jc_hs_httpsparams_setBool", "void", "i32")
	inst(hp, "getWantClientAuth", "()Z", "jc_hs_httpsparams_getBool", "i32")
	inst(hp, "setWantClientAuth", "(Z)V", "jc_hs_httpsparams_setBool", "void", "i32")
	inst(hp, "getCipherSuites", "()[Ljava/lang/String;", "jc_hs_httpsparams_getObj", "i64")
	inst(hp, "setCipherSuites", "([Ljava/lang/String;)V", "jc_hs_httpsparams_noop2", "void", "i64")
	inst(hp, "getProtocols", "()[Ljava/lang/String;", "jc_hs_httpsparams_getObj", "i64")
	inst(hp, "setProtocols", "([Ljava/lang/String;)V", "jc_hs_httpsparams_noop2", "void", "i64")
}
