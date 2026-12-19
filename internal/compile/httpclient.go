package compile

import "fmt"

// java.net.http HttpClient, HttpRequest/HttpResponse and WebSocket runtime
// bindings. The C implementation lives in runtime/jc_httpclient.c.

func init() {
	for name, def := range map[string]builtinDef{
		"java/net/http/HttpClient":                      {Name: "java/net/http/HttpClient", Super: "java/lang/Object", Size: 16},
		"java/net/http/HttpClient$Builder":              {Name: "java/net/http/HttpClient$Builder", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/net/http/HttpClient$Redirect":             {Name: "java/net/http/HttpClient$Redirect", Super: "java/lang/Enum", Size: 24},
		"java/net/http/HttpClient$Version":              {Name: "java/net/http/HttpClient$Version", Super: "java/lang/Enum", Size: 24},
		"java/net/http/HttpRequest":                     {Name: "java/net/http/HttpRequest", Super: "java/lang/Object", Size: 16},
		"java/net/http/HttpRequest$Builder":             {Name: "java/net/http/HttpRequest$Builder", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/net/http/HttpRequest$BodyPublisher":       {Name: "java/net/http/HttpRequest$BodyPublisher", Super: "java/lang/Object", IsIface: true, Size: 8, Methods: [][2]string{{"contentLength", "()J"}, {"subscribe", "(Ljava/util/concurrent/Flow$Subscriber;)V"}}},
		"java/net/http/HttpRequest$BodyPublishers":      {Name: "java/net/http/HttpRequest$BodyPublishers", Super: "java/lang/Object", Size: 8},
		"java/net/http/HttpResponse":                    {Name: "java/net/http/HttpResponse", Super: "java/lang/Object", IsIface: true, Size: 8, Methods: [][2]string{{"statusCode", "()I"}, {"request", "()Ljava/net/http/HttpRequest;"}, {"previousResponse", "()Ljava/util/Optional;"}, {"headers", "()Ljava/net/http/HttpHeaders;"}, {"body", "()Ljava/lang/Object;"}, {"sslSession", "()Ljava/util/Optional;"}, {"uri", "()Ljava/net/URI;"}, {"version", "()Ljava/net/http/HttpClient$Version;"}}},
		"java/net/http/HttpResponse$BodyHandler":        {Name: "java/net/http/HttpResponse$BodyHandler", Super: "java/lang/Object", IsIface: true, Size: 8, Methods: [][2]string{{"apply", "(Ljava/net/http/HttpResponse$ResponseInfo;)Ljava/net/http/HttpResponse$BodySubscriber;"}}},
		"java/net/http/HttpResponse$BodySubscriber":     {Name: "java/net/http/HttpResponse$BodySubscriber", Super: "java/lang/Object", IsIface: true, Size: 8, Methods: [][2]string{{"getBody", "()Ljava/util/concurrent/CompletionStage;"}, {"onSubscribe", "(Ljava/util/concurrent/Flow$Subscription;)V"}, {"onNext", "(Ljava/lang/Object;)V"}, {"onNext", "(Ljava/util/List;)V"}, {"onError", "(Ljava/lang/Throwable;)V"}, {"onComplete", "()V"}}},
		"java/net/http/HttpResponse$ResponseInfo":       {Name: "java/net/http/HttpResponse$ResponseInfo", Super: "java/lang/Object", IsIface: true, Size: 8, Methods: [][2]string{{"statusCode", "()I"}, {"headers", "()Ljava/net/http/HttpHeaders;"}, {"version", "()Ljava/net/http/HttpClient$Version;"}}},
		"java/net/http/HttpResponse$BodyHandlers":       {Name: "java/net/http/HttpResponse$BodyHandlers", Super: "java/lang/Object", Size: 8},
		"java/net/http/HttpResponse$BodySubscribers":    {Name: "java/net/http/HttpResponse$BodySubscribers", Super: "java/lang/Object", Size: 8},
		"java/net/http/HttpResponse$PushPromiseHandler": {Name: "java/net/http/HttpResponse$PushPromiseHandler", Super: "java/lang/Object", IsIface: true, Size: 8, Methods: [][2]string{{"applyPushPromise", "(Ljava/net/http/HttpRequest;Ljava/net/http/HttpRequest;Ljava/util/function/Function;)V"}}},
		"java/net/http/HttpHeaders":                     {Name: "java/net/http/HttpHeaders", Super: "java/lang/Object", Size: 16},
		"java/net/http/WebSocket":                       {Name: "java/net/http/WebSocket", Super: "java/lang/Object", IsIface: true, Size: 8, Methods: [][2]string{{"sendText", "(Ljava/lang/CharSequence;Z)Ljava/util/concurrent/CompletableFuture;"}, {"sendBinary", "(Ljava/nio/ByteBuffer;Z)Ljava/util/concurrent/CompletableFuture;"}, {"sendPing", "(Ljava/nio/ByteBuffer;)Ljava/util/concurrent/CompletableFuture;"}, {"sendPong", "(Ljava/nio/ByteBuffer;)Ljava/util/concurrent/CompletableFuture;"}, {"sendClose", "(ILjava/lang/String;)Ljava/util/concurrent/CompletableFuture;"}, {"request", "(J)V"}, {"getSubprotocol", "()Ljava/lang/String;"}, {"isOutputClosed", "()Z"}, {"isInputClosed", "()Z"}, {"abort", "()V"}}},
		"java/net/http/WebSocket$Builder":               {Name: "java/net/http/WebSocket$Builder", Super: "java/lang/Object", IsIface: true, Size: 8, Methods: [][2]string{{"header", "(Ljava/lang/String;Ljava/lang/String;)Ljava/net/http/WebSocket$Builder;"}, {"connectTimeout", "(Ljava/time/Duration;)Ljava/net/http/WebSocket$Builder;"}, {"subprotocols", "(Ljava/lang/String;[Ljava/lang/String;)Ljava/net/http/WebSocket$Builder;"}, {"buildAsync", "(Ljava/net/URI;Ljava/net/http/WebSocket$Listener;)Ljava/util/concurrent/CompletableFuture;"}}},
		"java/net/http/WebSocket$Listener":              {Name: "java/net/http/WebSocket$Listener", Super: "java/lang/Object", IsIface: true, Size: 8, Methods: [][2]string{{"onOpen", "(Ljava/net/http/WebSocket;)V"}, {"onText", "(Ljava/net/http/WebSocket;Ljava/lang/CharSequence;Z)Ljava/util/concurrent/CompletionStage;"}, {"onBinary", "(Ljava/net/http/WebSocket;Ljava/nio/ByteBuffer;Z)Ljava/util/concurrent/CompletionStage;"}, {"onPing", "(Ljava/net/http/WebSocket;Ljava/nio/ByteBuffer;)Ljava/util/concurrent/CompletionStage;"}, {"onPong", "(Ljava/net/http/WebSocket;Ljava/nio/ByteBuffer;)Ljava/util/concurrent/CompletionStage;"}, {"onClose", "(Ljava/net/http/WebSocket;ILjava/lang/String;)Ljava/util/concurrent/CompletionStage;"}, {"onError", "(Ljava/net/http/WebSocket;Ljava/lang/Throwable;)V"}}},
		"java/net/http/HttpTimeoutException":            {Name: "java/net/http/HttpTimeoutException", Super: "java/io/IOException", Size: 24},
		"java/net/http/HttpConnectTimeoutException":     {Name: "java/net/http/HttpConnectTimeoutException", Super: "java/net/http/HttpTimeoutException", Size: 24},
		"java/net/http/WebSocketHandshakeException":     {Name: "java/net/http/WebSocketHandshakeException", Super: "java/io/IOException", Size: 32},
		"java/util/concurrent/Flow":                     {Name: "java/util/concurrent/Flow", Super: "java/lang/Object", Size: 8},
		"java/util/concurrent/Flow$Publisher":           {Name: "java/util/concurrent/Flow$Publisher", Super: "java/lang/Object", IsIface: true, Size: 8, Methods: [][2]string{{"subscribe", "(Ljava/util/concurrent/Flow$Subscriber;)V"}}},
		"java/util/concurrent/Flow$Subscriber":          {Name: "java/util/concurrent/Flow$Subscriber", Super: "java/lang/Object", IsIface: true, Size: 8, Methods: [][2]string{{"onSubscribe", "(Ljava/util/concurrent/Flow$Subscription;)V"}, {"onNext", "(Ljava/lang/Object;)V"}, {"onError", "(Ljava/lang/Throwable;)V"}, {"onComplete", "()V"}}},
		"java/util/concurrent/Flow$Subscription":        {Name: "java/util/concurrent/Flow$Subscription", Super: "java/lang/Object", IsIface: true, Size: 8, Methods: [][2]string{{"request", "(J)V"}, {"cancel", "()V"}}},
		"java/util/concurrent/Flow$Processor":           {Name: "java/util/concurrent/Flow$Processor", Super: "java/lang/Object", IsIface: true, Size: 8},

		"jc/HttpClientBuilder":     {Name: "jc/HttpClientBuilder", Super: "java/lang/Object", Size: 16},
		"jc/HttpRequestBuilder":    {Name: "jc/HttpRequestBuilder", Super: "java/lang/Object", Size: 16},
		"jc/HttpBodyPublisher":     {Name: "jc/HttpBodyPublisher", Super: "java/lang/Object", Size: 16},
		"jc/HttpBodyHandler":       {Name: "jc/HttpBodyHandler", Super: "java/lang/Object", Size: 16},
		"jc/HttpBodySubscriber":    {Name: "jc/HttpBodySubscriber", Super: "java/lang/Object", Size: 16},
		"jc/HttpResponseImpl":      {Name: "jc/HttpResponseImpl", Super: "java/lang/Object", Size: 16},
		"jc/HttpResponseInfoImpl":  {Name: "jc/HttpResponseInfoImpl", Super: "java/lang/Object", Size: 16},
		"jc/HttpSubscription":      {Name: "jc/HttpSubscription", Super: "java/lang/Object", Size: 16},
		"jc/HttpCollectSubscriber": {Name: "jc/HttpCollectSubscriber", Super: "java/lang/Object", Size: 16},
		"jc/NoProxySelector":       {Name: "jc/NoProxySelector", Super: "java/net/ProxySelector", Size: 16},
		"jc/WebSocketBuilderImpl":  {Name: "jc/WebSocketBuilderImpl", Super: "java/lang/Object", Size: 16},
		"jc/WebSocketImpl":         {Name: "jc/WebSocketImpl", Super: "java/lang/Object", Size: 16},
	} {
		builtinDefs[name] = def
	}

	builtinIfaces["java/net/http/HttpRequest$BodyPublisher"] = []string{"java/util/concurrent/Flow$Publisher"}
	builtinIfaces["java/net/http/HttpResponse$BodySubscriber"] = []string{"java/util/concurrent/Flow$Subscriber"}
	builtinIfaces["jc/HttpClientBuilder"] = []string{"java/net/http/HttpClient$Builder"}
	builtinIfaces["jc/HttpRequestBuilder"] = []string{"java/net/http/HttpRequest$Builder"}
	builtinIfaces["jc/HttpBodyPublisher"] = []string{"java/net/http/HttpRequest$BodyPublisher", "java/util/concurrent/Flow$Publisher"}
	builtinIfaces["jc/HttpBodyHandler"] = []string{"java/net/http/HttpResponse$BodyHandler"}
	builtinIfaces["jc/HttpBodySubscriber"] = []string{"java/net/http/HttpResponse$BodySubscriber", "java/util/concurrent/Flow$Subscriber"}
	builtinIfaces["jc/HttpResponseImpl"] = []string{"java/net/http/HttpResponse"}
	builtinIfaces["jc/HttpResponseInfoImpl"] = []string{"java/net/http/HttpResponse$ResponseInfo"}
	builtinIfaces["jc/HttpSubscription"] = []string{"java/util/concurrent/Flow$Subscription"}
	builtinIfaces["jc/HttpCollectSubscriber"] = []string{"java/util/concurrent/Flow$Subscriber"}
	builtinIfaces["jc/NoProxySelector"] = []string{}
	builtinIfaces["jc/WebSocketBuilderImpl"] = []string{"java/net/http/WebSocket$Builder"}
	builtinIfaces["jc/WebSocketImpl"] = []string{"java/net/http/WebSocket"}

	builtinEnumNames["java/net/http/HttpClient$Redirect"] = []string{"NEVER", "ALWAYS", "NORMAL"}
	builtinEnumNames["java/net/http/HttpClient$Version"] = []string{"HTTP_1_1", "HTTP_2"}
	for i, n := range builtinEnumNames["java/net/http/HttpClient$Redirect"] {
		staticKinds["java/net/http/HttpClient$Redirect."+n] = fmt.Sprintf("hc_enum_0_%d", i)
	}
	for i, n := range builtinEnumNames["java/net/http/HttpClient$Version"] {
		staticKinds["java/net/http/HttpClient$Version."+n] = fmt.Sprintf("hc_enum_1_%d", i)
	}
	staticKinds["java/net/http/HttpClient$Builder.NO_PROXY"] = "hc_no_proxy"
	staticKinds["java/net/http/WebSocket.NORMAL_CLOSURE"] = "lit_1000"

	req := []string{
		"java/net/http/HttpClient", "java/net/http/HttpClient$Builder",
		"java/net/http/HttpClient$Redirect", "java/net/http/HttpClient$Version",
		"java/net/http/HttpRequest", "java/net/http/HttpRequest$Builder",
		"java/net/http/HttpRequest$BodyPublisher", "java/net/http/HttpRequest$BodyPublishers",
		"java/net/http/HttpResponse", "java/net/http/HttpResponse$BodyHandler",
		"java/net/http/HttpResponse$BodySubscriber", "java/net/http/HttpResponse$ResponseInfo",
		"java/net/http/HttpResponse$BodyHandlers", "java/net/http/HttpResponse$BodySubscribers",
		"java/net/http/HttpResponse$PushPromiseHandler", "java/net/http/HttpHeaders",
		"java/net/http/WebSocket", "java/net/http/WebSocket$Builder",
		"java/net/http/WebSocket$Listener", "java/net/http/HttpTimeoutException",
		"java/net/http/HttpConnectTimeoutException", "java/net/http/WebSocketHandshakeException",
		"java/util/concurrent/Flow", "java/util/concurrent/Flow$Publisher",
		"java/util/concurrent/Flow$Subscriber", "java/util/concurrent/Flow$Subscription",
		"java/net/URI", "java/net/URL", "java/net/Proxy", "java/net/Proxy$Type",
		"java/net/ProxySelector", "java/net/CookieHandler", "java/net/Authenticator",
		"javax/net/ssl/SSLContext", "javax/net/ssl/SSLParameters",
		"java/time/Duration", "java/util/Optional", "java/util/OptionalLong",
		"java/util/concurrent/CompletableFuture", "java/util/concurrent/CompletionStage",
		"java/util/List", "java/util/ArrayList", "java/util/Map", "java/util/HashMap",
		"java/util/function/Supplier", "java/util/function/Consumer", "java/util/function/Function",
		"java/io/InputStream", "java/nio/ByteBuffer", "java/nio/charset/Charset",
		"java/nio/file/Path", "java/lang/Throwable", "java/io/IOException",
		"java/lang/IllegalArgumentException", "java/lang/IllegalStateException",
		"java/util/stream/Stream", "java/util/concurrent/Executor", "[B", "[Ljava/lang/String;",
		"[Ljava/net/http/HttpClient$Redirect;", "[Ljava/net/http/HttpClient$Version;",
		"jc/HttpClientBuilder", "jc/HttpRequestBuilder", "jc/HttpBodyPublisher",
		"jc/HttpBodyHandler", "jc/HttpBodySubscriber", "jc/HttpResponseImpl",
		"jc/HttpResponseInfoImpl", "jc/HttpSubscription", "jc/HttpCollectSubscriber",
		"jc/NoProxySelector", "jc/WebSocketBuilderImpl", "jc/WebSocketImpl",
		"jc/ProxySelectorImpl", "jc/ProxySelectorHook",
		"java/net/ProxySelector", "java/net/Proxy", "java/net/Proxy$Type",
		"java/net/InetSocketAddress", "java/net/InetAddress", "java/net/SocketAddress",
		"java/net/CookieManager", "jc/CookieStoreImpl", "jc/CookiePolicyImpl",
		"jc/CookieHandlerHook", "java/net/Authenticator$RequestorType",
		"jc/AuthenticatorHook", "java/net/PasswordAuthentication",
		"java/io/FileNotFoundException", "java/lang/NullPointerException",
		"java/net/ConnectException", "java/net/BindException", "java/net/SocketException",
		"java/net/SocketTimeoutException", "java/net/UnknownHostException",
		"java/net/ProtocolException", "java/net/MalformedURLException",
		"java/lang/ClassCastException", "java/util/ArrayList", "java/util/List",
	}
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

	// HttpClient.
	static("java/net/http/HttpClient", "newHttpClient", "()Ljava/net/http/HttpClient;", "jc_hc_newHttpClient", "i64")
	static("java/net/http/HttpClient", "newBuilder", "()Ljava/net/http/HttpClient$Builder;", "jc_hc_newBuilder", "i64")
	inst("java/net/http/HttpClient", "cookieHandler", "()Ljava/util/Optional;", "jc_hc_client_cookieHandler", "i64")
	inst("java/net/http/HttpClient", "connectTimeout", "()Ljava/util/Optional;", "jc_hc_client_connectTimeout", "i64")
	inst("java/net/http/HttpClient", "followRedirects", "()Ljava/net/http/HttpClient$Redirect;", "jc_hc_client_followRedirects", "i64")
	inst("java/net/http/HttpClient", "proxy", "()Ljava/util/Optional;", "jc_hc_client_proxy", "i64")
	inst("java/net/http/HttpClient", "sslContext", "()Ljavax/net/ssl/SSLContext;", "jc_hc_client_sslContext", "i64")
	inst("java/net/http/HttpClient", "sslParameters", "()Ljavax/net/ssl/SSLParameters;", "jc_hc_client_sslParameters", "i64")
	inst("java/net/http/HttpClient", "authenticator", "()Ljava/util/Optional;", "jc_hc_client_authenticator", "i64")
	inst("java/net/http/HttpClient", "version", "()Ljava/net/http/HttpClient$Version;", "jc_hc_client_version", "i64")
	inst("java/net/http/HttpClient", "executor", "()Ljava/util/Optional;", "jc_hc_client_executor", "i64")
	add("java/net/http/HttpClient", "send", "(Ljava/net/http/HttpRequest;Ljava/net/http/HttpResponse$BodyHandler;)Ljava/net/http/HttpResponse;", &Intrinsic{Sym: "jc_hc_client_send", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64"}, Extra: []string{"i64 0"}, Instance: true})
	inst("java/net/http/HttpClient", "send", "(Ljava/net/http/HttpRequest;Ljava/net/http/HttpResponse$BodyHandler;Ljava/net/http/HttpResponse$PushPromiseHandler;)Ljava/net/http/HttpResponse;", "jc_hc_client_send", "i64", "i64", "i64", "i64")
	add("java/net/http/HttpClient", "sendAsync", "(Ljava/net/http/HttpRequest;Ljava/net/http/HttpResponse$BodyHandler;)Ljava/util/concurrent/CompletableFuture;", &Intrinsic{Sym: "jc_hc_client_sendAsync", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64"}, Extra: []string{"i64 0"}, Instance: true})
	inst("java/net/http/HttpClient", "sendAsync", "(Ljava/net/http/HttpRequest;Ljava/net/http/HttpResponse$BodyHandler;Ljava/net/http/HttpResponse$PushPromiseHandler;)Ljava/util/concurrent/CompletableFuture;", "jc_hc_client_sendAsync", "i64", "i64", "i64", "i64")
	inst("java/net/http/HttpClient", "newWebSocketBuilder", "()Ljava/net/http/WebSocket$Builder;", "jc_hc_client_newWebSocketBuilder", "i64")
	inst("java/net/http/HttpClient", "shutdown", "()V", "jc_hc_client_close", "void")
	inst("java/net/http/HttpClient", "shutdownNow", "()V", "jc_hc_client_close", "void")
	inst("java/net/http/HttpClient", "close", "()V", "jc_hc_client_close", "void")
	inst("java/net/http/HttpClient", "awaitTermination", "(Ljava/time/Duration;)Z", "jc_hc_client_awaitTermination", "i32", "i64")
	inst("java/net/http/HttpClient", "isTerminated", "()Z", "jc_hc_client_isTerminated", "i32")

	// HttpClient.Builder.
	inst("java/net/http/HttpClient$Builder", "cookieHandler", "(Ljava/net/CookieHandler;)Ljava/net/http/HttpClient$Builder;", "jc_hc_builder_cookieHandler", "i64", "i64")
	inst("java/net/http/HttpClient$Builder", "connectTimeout", "(Ljava/time/Duration;)Ljava/net/http/HttpClient$Builder;", "jc_hc_builder_connectTimeout", "i64", "i64")
	inst("java/net/http/HttpClient$Builder", "sslContext", "(Ljavax/net/ssl/SSLContext;)Ljava/net/http/HttpClient$Builder;", "jc_hc_builder_sslContext", "i64", "i64")
	inst("java/net/http/HttpClient$Builder", "sslParameters", "(Ljavax/net/ssl/SSLParameters;)Ljava/net/http/HttpClient$Builder;", "jc_hc_builder_sslParameters", "i64", "i64")
	inst("java/net/http/HttpClient$Builder", "executor", "(Ljava/util/concurrent/Executor;)Ljava/net/http/HttpClient$Builder;", "jc_hc_builder_executor", "i64", "i64")
	inst("java/net/http/HttpClient$Builder", "followRedirects", "(Ljava/net/http/HttpClient$Redirect;)Ljava/net/http/HttpClient$Builder;", "jc_hc_builder_followRedirects", "i64", "i64")
	inst("java/net/http/HttpClient$Builder", "version", "(Ljava/net/http/HttpClient$Version;)Ljava/net/http/HttpClient$Builder;", "jc_hc_builder_version", "i64", "i64")
	inst("java/net/http/HttpClient$Builder", "priority", "(I)Ljava/net/http/HttpClient$Builder;", "jc_hc_builder_priority", "i64", "i32")
	inst("java/net/http/HttpClient$Builder", "proxy", "(Ljava/net/ProxySelector;)Ljava/net/http/HttpClient$Builder;", "jc_hc_builder_proxy", "i64", "i64")
	inst("java/net/http/HttpClient$Builder", "authenticator", "(Ljava/net/Authenticator;)Ljava/net/http/HttpClient$Builder;", "jc_hc_builder_authenticator", "i64", "i64")
	inst("java/net/http/HttpClient$Builder", "localAddress", "(Ljava/net/InetAddress;)Ljava/net/http/HttpClient$Builder;", "jc_hc_builder_localAddress", "i64", "i64")
	inst("java/net/http/HttpClient$Builder", "build", "()Ljava/net/http/HttpClient;", "jc_hc_builder_build", "i64")

	// Enum helpers.
	for _, e := range []struct {
		owner string
		group int
		arr   string
	}{
		{"java/net/http/HttpClient$Redirect", 0, "[Ljava/net/http/HttpClient$Redirect;"},
		{"java/net/http/HttpClient$Version", 1, "[Ljava/net/http/HttpClient$Version;"},
	} {
		add(e.owner, "values", "()"+e.arr, &Intrinsic{Sym: "jc_hc_enum_values", Ret: "i64", Params: []string{"i32"}, Extra: []string{fmt.Sprintf("i32 %d", e.group)}})
		add(e.owner, "valueOf", "(Ljava/lang/String;)L"+e.owner+";", &Intrinsic{Sym: "jc_hc_enum_valueOf", Ret: "i64", Params: []string{"i64", "i32"}, Extra: []string{fmt.Sprintf("i32 %d", e.group)}})
	}

	// HttpRequest.
	static("java/net/http/HttpRequest", "newBuilder", "()Ljava/net/http/HttpRequest$Builder;", "jc_hc_req_newBuilder", "i64")
	static("java/net/http/HttpRequest", "newBuilder", "(Ljava/net/URI;)Ljava/net/http/HttpRequest$Builder;", "jc_hc_req_newBuilder_uri", "i64", "i64")
	static("java/net/http/HttpRequest", "newBuilder", "(Ljava/net/http/HttpRequest;Ljava/util/function/BiPredicate;)Ljava/net/http/HttpRequest$Builder;", "jc_hc_req_newBuilder_copy", "i64", "i64", "i64")
	inst("java/net/http/HttpRequest", "bodyPublisher", "()Ljava/util/Optional;", "jc_hc_req_bodyPublisher", "i64")
	inst("java/net/http/HttpRequest", "method", "()Ljava/lang/String;", "jc_hc_req_method", "i64")
	inst("java/net/http/HttpRequest", "timeout", "()Ljava/util/Optional;", "jc_hc_req_timeout", "i64")
	inst("java/net/http/HttpRequest", "expectContinue", "()Z", "jc_hc_req_expectContinue", "i32")
	inst("java/net/http/HttpRequest", "uri", "()Ljava/net/URI;", "jc_hc_req_uri", "i64")
	inst("java/net/http/HttpRequest", "version", "()Ljava/util/Optional;", "jc_hc_req_version", "i64")
	inst("java/net/http/HttpRequest", "headers", "()Ljava/net/http/HttpHeaders;", "jc_hc_req_headers", "i64")
	inst("java/net/http/HttpRequest", "toString", "()Ljava/lang/String;", "jc_hc_req_toString", "i64")

	// HttpRequest.Builder.
	inst("java/net/http/HttpRequest$Builder", "uri", "(Ljava/net/URI;)Ljava/net/http/HttpRequest$Builder;", "jc_hc_reqb_uri", "i64", "i64")
	inst("java/net/http/HttpRequest$Builder", "expectContinue", "(Z)Ljava/net/http/HttpRequest$Builder;", "jc_hc_reqb_expectContinue", "i64", "i32")
	inst("java/net/http/HttpRequest$Builder", "version", "(Ljava/net/http/HttpClient$Version;)Ljava/net/http/HttpRequest$Builder;", "jc_hc_reqb_version", "i64", "i64")
	inst("java/net/http/HttpRequest$Builder", "header", "(Ljava/lang/String;Ljava/lang/String;)Ljava/net/http/HttpRequest$Builder;", "jc_hc_reqb_header", "i64", "i64", "i64")
	inst("java/net/http/HttpRequest$Builder", "headers", "([Ljava/lang/String;)Ljava/net/http/HttpRequest$Builder;", "jc_hc_reqb_headers", "i64", "i64")
	inst("java/net/http/HttpRequest$Builder", "timeout", "(Ljava/time/Duration;)Ljava/net/http/HttpRequest$Builder;", "jc_hc_reqb_timeout", "i64", "i64")
	inst("java/net/http/HttpRequest$Builder", "setHeader", "(Ljava/lang/String;Ljava/lang/String;)Ljava/net/http/HttpRequest$Builder;", "jc_hc_reqb_setHeader", "i64", "i64", "i64")
	for _, m := range []string{"GET", "DELETE", "HEAD", "OPTIONS"} {
		inst("java/net/http/HttpRequest$Builder", m, "()Ljava/net/http/HttpRequest$Builder;", "jc_hc_reqb_"+m, "i64")
	}
	inst("java/net/http/HttpRequest$Builder", "POST", "(Ljava/net/http/HttpRequest$BodyPublisher;)Ljava/net/http/HttpRequest$Builder;", "jc_hc_reqb_POST", "i64", "i64")
	inst("java/net/http/HttpRequest$Builder", "PUT", "(Ljava/net/http/HttpRequest$BodyPublisher;)Ljava/net/http/HttpRequest$Builder;", "jc_hc_reqb_PUT", "i64", "i64")
	inst("java/net/http/HttpRequest$Builder", "method", "(Ljava/lang/String;Ljava/net/http/HttpRequest$BodyPublisher;)Ljava/net/http/HttpRequest$Builder;", "jc_hc_reqb_method", "i64", "i64", "i64")
	inst("java/net/http/HttpRequest$Builder", "build", "()Ljava/net/http/HttpRequest;", "jc_hc_reqb_build", "i64")
	inst("java/net/http/HttpRequest$Builder", "copy", "()Ljava/net/http/HttpRequest$Builder;", "jc_hc_reqb_copy", "i64")

	// BodyPublishers.
	static("java/net/http/HttpRequest$BodyPublishers", "noBody", "()Ljava/net/http/HttpRequest$BodyPublisher;", "jc_hc_bp_noBody", "i64")
	static("java/net/http/HttpRequest$BodyPublishers", "ofString", "(Ljava/lang/String;)Ljava/net/http/HttpRequest$BodyPublisher;", "jc_hc_bp_ofString", "i64", "i64")
	static("java/net/http/HttpRequest$BodyPublishers", "ofString", "(Ljava/lang/String;Ljava/nio/charset/Charset;)Ljava/net/http/HttpRequest$BodyPublisher;", "jc_hc_bp_ofString_cs", "i64", "i64", "i64")
	static("java/net/http/HttpRequest$BodyPublishers", "ofByteArray", "([B)Ljava/net/http/HttpRequest$BodyPublisher;", "jc_hc_bp_ofByteArray", "i64", "i64")
	static("java/net/http/HttpRequest$BodyPublishers", "ofByteArray", "([BII)Ljava/net/http/HttpRequest$BodyPublisher;", "jc_hc_bp_ofByteArray_range", "i64", "i64", "i32", "i32")
	static("java/net/http/HttpRequest$BodyPublishers", "ofFile", "(Ljava/nio/file/Path;)Ljava/net/http/HttpRequest$BodyPublisher;", "jc_hc_bp_ofFile", "i64", "i64")
	static("java/net/http/HttpRequest$BodyPublishers", "ofInputStream", "(Ljava/util/function/Supplier;)Ljava/net/http/HttpRequest$BodyPublisher;", "jc_hc_bp_ofInputStream", "i64", "i64")
	static("java/net/http/HttpRequest$BodyPublishers", "ofByteArrays", "(Ljava/lang/Iterable;)Ljava/net/http/HttpRequest$BodyPublisher;", "jc_hc_bp_ofByteArrays", "i64", "i64")
	static("java/net/http/HttpRequest$BodyPublishers", "fromPublisher", "(Ljava/util/concurrent/Flow$Publisher;)Ljava/net/http/HttpRequest$BodyPublisher;", "jc_hc_bp_fromPublisher", "i64", "i64")
	static("java/net/http/HttpRequest$BodyPublishers", "fromPublisher", "(Ljava/util/concurrent/Flow$Publisher;J)Ljava/net/http/HttpRequest$BodyPublisher;", "jc_hc_bp_fromPublisher_len", "i64", "i64", "i64")
	static("java/net/http/HttpRequest$BodyPublishers", "concat", "([Ljava/net/http/HttpRequest$BodyPublisher;)Ljava/net/http/HttpRequest$BodyPublisher;", "jc_hc_bp_concat", "i64", "i64")
	inst("java/net/http/HttpRequest$BodyPublisher", "contentLength", "()J", "jc_hc_bp_contentLength", "i64")
	inst("java/net/http/HttpRequest$BodyPublisher", "subscribe", "(Ljava/util/concurrent/Flow$Subscriber;)V", "jc_hc_bp_subscribe", "void", "i64")

	// HttpResponse.
	inst("java/net/http/HttpResponse", "statusCode", "()I", "jc_hc_resp_statusCode", "i32")
	inst("java/net/http/HttpResponse", "request", "()Ljava/net/http/HttpRequest;", "jc_hc_resp_request", "i64")
	inst("java/net/http/HttpResponse", "previousResponse", "()Ljava/util/Optional;", "jc_hc_resp_previousResponse", "i64")
	inst("java/net/http/HttpResponse", "headers", "()Ljava/net/http/HttpHeaders;", "jc_hc_resp_headers", "i64")
	inst("java/net/http/HttpResponse", "body", "()Ljava/lang/Object;", "jc_hc_resp_body", "i64")
	inst("java/net/http/HttpResponse", "sslSession", "()Ljava/util/Optional;", "jc_hc_resp_sslSession", "i64")
	inst("java/net/http/HttpResponse", "uri", "()Ljava/net/URI;", "jc_hc_resp_uri", "i64")
	inst("java/net/http/HttpResponse", "version", "()Ljava/net/http/HttpClient$Version;", "jc_hc_resp_version", "i64")
	inst("java/net/http/HttpResponse", "toString", "()Ljava/lang/String;", "jc_hc_resp_toString", "i64")

	// BodyHandlers.
	static("java/net/http/HttpResponse$BodyHandlers", "discarding", "()Ljava/net/http/HttpResponse$BodyHandler;", "jc_hc_bh_discarding", "i64")
	static("java/net/http/HttpResponse$BodyHandlers", "replacing", "(Ljava/lang/Object;)Ljava/net/http/HttpResponse$BodyHandler;", "jc_hc_bh_replacing", "i64", "i64")
	static("java/net/http/HttpResponse$BodyHandlers", "ofString", "()Ljava/net/http/HttpResponse$BodyHandler;", "jc_hc_bh_ofString", "i64")
	static("java/net/http/HttpResponse$BodyHandlers", "ofString", "(Ljava/nio/charset/Charset;)Ljava/net/http/HttpResponse$BodyHandler;", "jc_hc_bh_ofString_cs", "i64", "i64")
	static("java/net/http/HttpResponse$BodyHandlers", "ofByteArray", "()Ljava/net/http/HttpResponse$BodyHandler;", "jc_hc_bh_ofByteArray", "i64")
	static("java/net/http/HttpResponse$BodyHandlers", "ofFile", "(Ljava/nio/file/Path;)Ljava/net/http/HttpResponse$BodyHandler;", "jc_hc_bh_ofFile", "i64", "i64")
	static("java/net/http/HttpResponse$BodyHandlers", "ofFile", "(Ljava/nio/file/Path;[Ljava/nio/file/OpenOption;)Ljava/net/http/HttpResponse$BodyHandler;", "jc_hc_bh_ofFile_opts", "i64", "i64", "i64")
	static("java/net/http/HttpResponse$BodyHandlers", "ofFileDownload", "(Ljava/nio/file/Path;[Ljava/nio/file/OpenOption;)Ljava/net/http/HttpResponse$BodyHandler;", "jc_hc_bh_ofFile_opts", "i64", "i64", "i64")
	static("java/net/http/HttpResponse$BodyHandlers", "ofInputStream", "()Ljava/net/http/HttpResponse$BodyHandler;", "jc_hc_bh_ofInputStream", "i64")
	static("java/net/http/HttpResponse$BodyHandlers", "ofLines", "()Ljava/net/http/HttpResponse$BodyHandler;", "jc_hc_bh_ofLines", "i64")
	static("java/net/http/HttpResponse$BodyHandlers", "ofByteArrayConsumer", "(Ljava/util/function/Consumer;)Ljava/net/http/HttpResponse$BodyHandler;", "jc_hc_bh_ofByteArrayConsumer", "i64", "i64")
	static("java/net/http/HttpResponse$BodyHandlers", "ofPublisher", "()Ljava/net/http/HttpResponse$BodyHandler;", "jc_hc_bh_ofPublisher", "i64")
	static("java/net/http/HttpResponse$BodyHandlers", "buffering", "(Ljava/net/http/HttpResponse$BodyHandler;I)Ljava/net/http/HttpResponse$BodyHandler;", "jc_hc_bh_buffering", "i64", "i64", "i32")
	static("java/net/http/HttpResponse$BodyHandlers", "fromSubscriber", "(Ljava/util/concurrent/Flow$Subscriber;)Ljava/net/http/HttpResponse$BodyHandler;", "jc_hc_bh_fromSubscriber", "i64", "i64")
	static("java/net/http/HttpResponse$BodyHandlers", "fromSubscriber", "(Ljava/util/concurrent/Flow$Subscriber;Ljava/util/function/Function;)Ljava/net/http/HttpResponse$BodyHandler;", "jc_hc_bh_fromSubscriber_fn", "i64", "i64", "i64")
	static("java/net/http/HttpResponse$BodyHandlers", "fromLineSubscriber", "(Ljava/util/concurrent/Flow$Subscriber;)Ljava/net/http/HttpResponse$BodyHandler;", "jc_hc_bh_fromSubscriber", "i64", "i64")
	static("java/net/http/HttpResponse$BodyHandlers", "fromLineSubscriber", "(Ljava/util/concurrent/Flow$Subscriber;Ljava/util/function/Function;Ljava/lang/String;)Ljava/net/http/HttpResponse$BodyHandler;", "jc_hc_bh_fromLineSubscriber_fn", "i64", "i64", "i64", "i64")

	inst("java/net/http/HttpResponse$BodyHandler", "apply", "(Ljava/net/http/HttpResponse$ResponseInfo;)Ljava/net/http/HttpResponse$BodySubscriber;", "jc_hc_bh_apply", "i64", "i64")

	// BodySubscribers.
	staticBS := func(name, desc, sym, ret string, params ...string) {
		static("java/net/http/HttpResponse$BodySubscribers", name, desc, sym, ret, params...)
	}
	staticBS("discarding", "()Ljava/net/http/HttpResponse$BodySubscriber;", "jc_hc_bs_discarding", "i64")
	staticBS("replacing", "(Ljava/lang/Object;)Ljava/net/http/HttpResponse$BodySubscriber;", "jc_hc_bs_replacing", "i64", "i64")
	staticBS("ofString", "(Ljava/nio/charset/Charset;)Ljava/net/http/HttpResponse$BodySubscriber;", "jc_hc_bs_ofString_cs", "i64", "i64")
	staticBS("ofByteArray", "()Ljava/net/http/HttpResponse$BodySubscriber;", "jc_hc_bs_ofByteArray", "i64")
	staticBS("ofFile", "(Ljava/nio/file/Path;)Ljava/net/http/HttpResponse$BodySubscriber;", "jc_hc_bs_ofFile", "i64", "i64")
	staticBS("ofFile", "(Ljava/nio/file/Path;[Ljava/nio/file/OpenOption;)Ljava/net/http/HttpResponse$BodySubscriber;", "jc_hc_bs_ofFile_opts", "i64", "i64", "i64")
	staticBS("ofInputStream", "()Ljava/net/http/HttpResponse$BodySubscriber;", "jc_hc_bs_ofInputStream", "i64")
	staticBS("ofLines", "(Ljava/nio/charset/Charset;)Ljava/net/http/HttpResponse$BodySubscriber;", "jc_hc_bs_ofLines", "i64", "i64")
	staticBS("ofPublisher", "()Ljava/net/http/HttpResponse$BodySubscriber;", "jc_hc_bs_ofPublisher", "i64")
	staticBS("ofByteArrayConsumer", "(Ljava/util/function/Consumer;)Ljava/net/http/HttpResponse$BodySubscriber;", "jc_hc_bs_ofByteArrayConsumer", "i64", "i64")
	staticBS("buffering", "(Ljava/net/http/HttpResponse$BodySubscriber;I)Ljava/net/http/HttpResponse$BodySubscriber;", "jc_hc_bs_buffering", "i64", "i64", "i32")
	staticBS("mapping", "(Ljava/net/http/HttpResponse$BodySubscriber;Ljava/util/function/Function;)Ljava/net/http/HttpResponse$BodySubscriber;", "jc_hc_bs_mapping", "i64", "i64", "i64")
	staticBS("fromSubscriber", "(Ljava/util/concurrent/Flow$Subscriber;)Ljava/net/http/HttpResponse$BodySubscriber;", "jc_hc_bs_fromSubscriber", "i64", "i64")
	staticBS("fromSubscriber", "(Ljava/util/concurrent/Flow$Subscriber;Ljava/util/function/Function;)Ljava/net/http/HttpResponse$BodySubscriber;", "jc_hc_bs_fromSubscriber_fn", "i64", "i64", "i64")
	staticBS("fromLineSubscriber", "(Ljava/util/concurrent/Flow$Subscriber;)Ljava/net/http/HttpResponse$BodySubscriber;", "jc_hc_bs_fromSubscriber", "i64", "i64")
	staticBS("fromLineSubscriber", "(Ljava/util/concurrent/Flow$Subscriber;Ljava/util/function/Function;Ljava/nio/charset/Charset;Ljava/lang/String;)Ljava/net/http/HttpResponse$BodySubscriber;", "jc_hc_bs_fromLineSubscriber_fn", "i64", "i64", "i64", "i64", "i64")

	inst("java/net/http/HttpResponse$BodySubscriber", "getBody", "()Ljava/util/concurrent/CompletionStage;", "jc_hc_bs_getBody", "i64")
	inst("java/net/http/HttpResponse$BodySubscriber", "onSubscribe", "(Ljava/util/concurrent/Flow$Subscription;)V", "jc_hc_bs_onSubscribe", "void", "i64")
	inst("java/net/http/HttpResponse$BodySubscriber", "onNext", "(Ljava/lang/Object;)V", "jc_hc_bs_onNext", "void", "i64")
	inst("java/net/http/HttpResponse$BodySubscriber", "onNext", "(Ljava/util/List;)V", "jc_hc_bs_onNext", "void", "i64")
	inst("java/net/http/HttpResponse$BodySubscriber", "onError", "(Ljava/lang/Throwable;)V", "jc_hc_bs_onError", "void", "i64")
	inst("java/net/http/HttpResponse$BodySubscriber", "onComplete", "()V", "jc_hc_bs_onComplete", "void")

	inst("java/net/http/HttpResponse$ResponseInfo", "statusCode", "()I", "jc_hc_info_statusCode", "i32")
	inst("java/net/http/HttpResponse$ResponseInfo", "headers", "()Ljava/net/http/HttpHeaders;", "jc_hc_info_headers", "i64")
	inst("java/net/http/HttpResponse$ResponseInfo", "version", "()Ljava/net/http/HttpClient$Version;", "jc_hc_info_version", "i64")

	inst("java/net/http/HttpHeaders", "firstValue", "(Ljava/lang/String;)Ljava/util/Optional;", "jc_hc_hdrs_firstValue", "i64", "i64")
	inst("java/net/http/HttpHeaders", "firstValueAsLong", "(Ljava/lang/String;)Ljava/util/OptionalLong;", "jc_hc_hdrs_firstValueAsLong", "i64", "i64")
	inst("java/net/http/HttpHeaders", "allValues", "(Ljava/lang/String;)Ljava/util/List;", "jc_hc_hdrs_allValues", "i64", "i64")
	inst("java/net/http/HttpHeaders", "map", "()Ljava/util/Map;", "jc_hc_hdrs_map", "i64")
	inst("java/net/http/HttpHeaders", "toString", "()Ljava/lang/String;", "jc_hc_hdrs_toString", "i64")
	inst("java/net/http/HttpHeaders", "equals", "(Ljava/lang/Object;)Z", "jc_hc_hdrs_equals", "i32", "i64")
	inst("java/net/http/HttpHeaders", "hashCode", "()I", "jc_hc_hdrs_hashCode", "i32")
	static("java/net/http/HttpHeaders", "of", "(Ljava/util/Map;Ljava/util/function/BiPredicate;)Ljava/net/http/HttpHeaders;", "jc_hc_hdrs_of", "i64", "i64", "i64")

	inst("java/util/concurrent/Flow$Publisher", "subscribe", "(Ljava/util/concurrent/Flow$Subscriber;)V", "jc_hc_flow_subscribe", "void", "i64")
	inst("java/util/concurrent/Flow$Subscriber", "onSubscribe", "(Ljava/util/concurrent/Flow$Subscription;)V", "jc_hc_flow_onSubscribe", "void", "i64")
	inst("java/util/concurrent/Flow$Subscriber", "onNext", "(Ljava/lang/Object;)V", "jc_hc_flow_onNext", "void", "i64")
	inst("java/util/concurrent/Flow$Subscriber", "onError", "(Ljava/lang/Throwable;)V", "jc_hc_flow_onError", "void", "i64")
	inst("java/util/concurrent/Flow$Subscriber", "onComplete", "()V", "jc_hc_flow_onComplete", "void")
	inst("java/util/concurrent/Flow$Subscription", "request", "(J)V", "jc_hc_flow_request", "void", "i64")
	inst("java/util/concurrent/Flow$Subscription", "cancel", "()V", "jc_hc_flow_cancel", "void")

	// WebSocket.
	inst("java/net/http/WebSocket", "sendText", "(Ljava/lang/CharSequence;Z)Ljava/util/concurrent/CompletableFuture;", "jc_hc_ws_sendText", "i64", "i64", "i32")
	inst("java/net/http/WebSocket", "sendBinary", "(Ljava/nio/ByteBuffer;Z)Ljava/util/concurrent/CompletableFuture;", "jc_hc_ws_sendBinary", "i64", "i64", "i32")
	inst("java/net/http/WebSocket", "sendPing", "(Ljava/nio/ByteBuffer;)Ljava/util/concurrent/CompletableFuture;", "jc_hc_ws_sendPing", "i64", "i64")
	inst("java/net/http/WebSocket", "sendPong", "(Ljava/nio/ByteBuffer;)Ljava/util/concurrent/CompletableFuture;", "jc_hc_ws_sendPong", "i64", "i64")
	inst("java/net/http/WebSocket", "sendClose", "(ILjava/lang/String;)Ljava/util/concurrent/CompletableFuture;", "jc_hc_ws_sendClose", "i64", "i32", "i64")
	inst("java/net/http/WebSocket", "request", "(J)V", "jc_hc_ws_request", "void", "i64")
	inst("java/net/http/WebSocket", "getSubprotocol", "()Ljava/lang/String;", "jc_hc_ws_getSubprotocol", "i64")
	inst("java/net/http/WebSocket", "isOutputClosed", "()Z", "jc_hc_ws_isOutputClosed", "i32")
	inst("java/net/http/WebSocket", "isInputClosed", "()Z", "jc_hc_ws_isInputClosed", "i32")
	inst("java/net/http/WebSocket", "abort", "()V", "jc_hc_ws_abort", "void")

	inst("java/net/http/WebSocket$Builder", "header", "(Ljava/lang/String;Ljava/lang/String;)Ljava/net/http/WebSocket$Builder;", "jc_hc_wsb_header", "i64", "i64", "i64")
	inst("java/net/http/WebSocket$Builder", "connectTimeout", "(Ljava/time/Duration;)Ljava/net/http/WebSocket$Builder;", "jc_hc_wsb_connectTimeout", "i64", "i64")
	inst("java/net/http/WebSocket$Builder", "subprotocols", "(Ljava/lang/String;[Ljava/lang/String;)Ljava/net/http/WebSocket$Builder;", "jc_hc_wsb_subprotocols", "i64", "i64", "i64")
	inst("java/net/http/WebSocket$Builder", "buildAsync", "(Ljava/net/URI;Ljava/net/http/WebSocket$Listener;)Ljava/util/concurrent/CompletableFuture;", "jc_hc_wsb_buildAsync", "i64", "i64", "i64")
}
