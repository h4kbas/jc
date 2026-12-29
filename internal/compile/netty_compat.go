package compile

// Netty / servlet server compatibility surface: selector providers, byte-array
// channel I/O, executor base classes and small concurrent/net helpers used by
// real Netty and servlet containers.

func ensureBuiltinMethod(owner, name, desc string) {
	def, ok := builtinDefs[owner]
	if !ok {
		return
	}
	for _, m := range def.Methods {
		if m[0] == name && m[1] == desc {
			return
		}
	}
	def.Methods = append(def.Methods, [2]string{name, desc})
	builtinDefs[owner] = def
}

func init() {
	for name, def := range map[string]builtinDef{
		"java/nio/channels/spi/SelectorProvider": {Name: "java/nio/channels/spi/SelectorProvider", Super: "java/lang/Object", Size: 16},
		"java/nio/channels/spi/AbstractSelector": {Name: "java/nio/channels/spi/AbstractSelector", Super: "java/nio/channels/Selector", Size: 16},
		"java/nio/channels/GatheringByteChannel": {Name: "java/nio/channels/GatheringByteChannel", Super: "java/nio/channels/WritableByteChannel", IsIface: true,
			Methods: [][2]string{{"write", "([Ljava/nio/ByteBuffer;)J"}, {"write", "([Ljava/nio/ByteBuffer;II)J"}}},
		"java/nio/channels/ScatteringByteChannel": {Name: "java/nio/channels/ScatteringByteChannel", Super: "java/nio/channels/ReadableByteChannel", IsIface: true,
			Methods: [][2]string{{"read", "([Ljava/nio/ByteBuffer;)J"}, {"read", "([Ljava/nio/ByteBuffer;II)J"}}},
		"java/nio/channels/MembershipKey": {Name: "java/nio/channels/MembershipKey", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{{"networkInterface", "()Ljava/net/NetworkInterface;"}, {"sourceAddress", "()Ljava/net/InetAddress;"},
				{"block", "(Ljava/net/InetAddress;)Ljava/nio/channels/MembershipKey;"}, {"drop", "()V"}}},
		"java/nio/channels/DatagramChannel": {Name: "java/nio/channels/DatagramChannel", Super: "java/nio/channels/SelectableChannel", Size: 16,
			Methods: [][2]string{
				{"socket", "()Ljava/net/DatagramSocket;"}, {"isConnected", "()Z"}, {"isOpen", "()Z"}, {"close", "()V"},
				{"bind", "(Ljava/net/SocketAddress;)Ljava/nio/channels/DatagramChannel;"},
				{"connect", "(Ljava/net/SocketAddress;)Ljava/nio/channels/DatagramChannel;"},
				{"disconnect", "()Ljava/nio/channels/DatagramChannel;"},
				{"receive", "(Ljava/nio/ByteBuffer;)Ljava/net/SocketAddress;"},
				{"send", "(Ljava/nio/ByteBuffer;Ljava/net/SocketAddress;)I"},
				{"write", "(Ljava/nio/ByteBuffer;)I"}, {"read", "(Ljava/nio/ByteBuffer;)I"},
				{"join", "(Ljava/net/InetAddress;Ljava/net/NetworkInterface;)Ljava/nio/channels/MembershipKey;"},
				{"join", "(Ljava/net/InetAddress;Ljava/net/NetworkInterface;Ljava/net/InetAddress;)Ljava/nio/channels/MembershipKey;"},
				{"getLocalAddress", "()Ljava/net/SocketAddress;"}, {"getRemoteAddress", "()Ljava/net/SocketAddress;"},
				{"configureBlocking", "(Z)Ljava/nio/channels/SelectableChannel;"}, {"isBlocking", "()Z"},
				{"register", "(Ljava/nio/channels/Selector;I)Ljava/nio/channels/SelectionKey;"},
				{"register", "(Ljava/nio/channels/Selector;ILjava/lang/Object;)Ljava/nio/channels/SelectionKey;"},
				{"validOps", "()I"}, {"isRegistered", "()Z"}, {"keyFor", "(Ljava/nio/channels/Selector;)Ljava/nio/channels/SelectionKey;"},
			}},
		"java/net/NoRouteToHostException": {Name: "java/net/NoRouteToHostException", Super: "java/net/SocketException", Size: 24,
			Methods: [][2]string{{"<init>", "()V"}, {"<init>", "(Ljava/lang/String;)V"}}},
		"java/net/PortUnreachableException": {Name: "java/net/PortUnreachableException", Super: "java/net/SocketException", Size: 24,
			Methods: [][2]string{{"<init>", "(Ljava/lang/String;)V"}}},
		"java/util/concurrent/AbstractExecutorService": {Name: "java/util/concurrent/AbstractExecutorService", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "()V"},
				{"submit", "(Ljava/lang/Runnable;)Ljava/util/concurrent/Future;"},
				{"submit", "(Ljava/lang/Runnable;Ljava/lang/Object;)Ljava/util/concurrent/Future;"},
				{"submit", "(Ljava/util/concurrent/Callable;)Ljava/util/concurrent/Future;"},
				{"invokeAny", "(Ljava/util/Collection;)Ljava/lang/Object;"},
				{"invokeAny", "(Ljava/util/Collection;JLjava/util/concurrent/TimeUnit;)Ljava/lang/Object;"},
				{"invokeAll", "(Ljava/util/Collection;)Ljava/util/List;"},
				{"invokeAll", "(Ljava/util/Collection;JLjava/util/concurrent/TimeUnit;)Ljava/util/List;"},
			}},
		"java/util/concurrent/RunnableScheduledFuture": {Name: "java/util/concurrent/RunnableScheduledFuture", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"run", "()V"}, {"isPeriodic", "()Z"},
				{"getDelay", "(Ljava/util/concurrent/TimeUnit;)J"}, {"cancel", "(Z)Z"},
				{"isCancelled", "()Z"}, {"isDone", "()Z"}, {"get", "()Ljava/lang/Object;"},
				{"get", "(JLjava/util/concurrent/TimeUnit;)Ljava/lang/Object;"}}},
		"java/util/concurrent/locks/LockSupport": {Name: "java/util/concurrent/locks/LockSupport", Super: "java/lang/Object", Size: 8,
			Methods: [][2]string{{"park", "()V"}, {"parkNanos", "(J)V"}, {"parkUntil", "(J)V"}, {"unpark", "(Ljava/lang/Thread;)V"}}},
		"jc/DefaultThreadFactory": {Name: "jc/DefaultThreadFactory", Super: "java/lang/Object", Size: 8,
			Methods: [][2]string{{"newThread", "(Ljava/lang/Runnable;)Ljava/lang/Thread;"}}},
		"jc/RunnableCallable": {Name: "jc/RunnableCallable", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{{"call", "()Ljava/lang/Object;"}}},
		"javax/security/cert/X509Certificate": {Name: "javax/security/cert/X509Certificate", Super: "java/security/cert/X509Certificate", Size: 24},
	} {
		addCompatBuiltinDef(name, def)
	}
	builtinIfaces["java/nio/channels/GatheringByteChannel"] = []string{"java/nio/channels/WritableByteChannel", "java/nio/channels/Channel"}
	builtinIfaces["java/nio/channels/ScatteringByteChannel"] = []string{"java/nio/channels/ReadableByteChannel", "java/nio/channels/Channel"}
	builtinIfaces["java/nio/channels/DatagramChannel"] = []string{"java/nio/channels/SelectableChannel", "java/nio/channels/ByteChannel",
		"java/nio/channels/GatheringByteChannel", "java/nio/channels/ScatteringByteChannel", "java/nio/channels/Channel"}
	builtinIfaces["java/util/concurrent/RunnableScheduledFuture"] = []string{"java/util/concurrent/RunnableFuture",
		"java/util/concurrent/ScheduledFuture", "java/util/concurrent/Future", "java/lang/Runnable"}
	builtinIfaces["jc/DefaultThreadFactory"] = []string{"java/util/concurrent/ThreadFactory"}
	builtinIfaces["jc/RunnableCallable"] = []string{"java/util/concurrent/Callable"}
	builtinIfaces["jc/EntryEnum"] = []string{"java/util/Enumeration"}
	builtinIfaces["java/util/concurrent/ExecutorService"] = []string{"java/util/concurrent/Executor"}
	builtinIfaces["java/util/concurrent/AbstractExecutorService"] = []string{"java/util/concurrent/ExecutorService", "java/util/concurrent/Executor"}

	// Fill in interface method metadata for JDK concurrent interfaces whose
	// builtin definitions are layout-only; Netty's closed-world interface maps
	// need inherited methods such as Future.isDone.
	for _, m := range [][2]string{
		{"get", "()Ljava/lang/Object;"},
		{"get", "(JLjava/util/concurrent/TimeUnit;)Ljava/lang/Object;"},
		{"isDone", "()Z"}, {"isCancelled", "()Z"}, {"cancel", "(Z)Z"},
	} {
		ensureBuiltinMethod("java/util/concurrent/Future", m[0], m[1])
	}
	for _, m := range [][2]string{
		{"execute", "(Ljava/lang/Runnable;)V"},
		{"submit", "(Ljava/lang/Runnable;)Ljava/util/concurrent/Future;"},
		{"submit", "(Ljava/lang/Runnable;Ljava/lang/Object;)Ljava/util/concurrent/Future;"},
		{"submit", "(Ljava/util/concurrent/Callable;)Ljava/util/concurrent/Future;"},
		{"shutdown", "()V"}, {"shutdownNow", "()Ljava/util/List;"}, {"isShutdown", "()Z"},
		{"isTerminated", "()Z"}, {"awaitTermination", "(JLjava/util/concurrent/TimeUnit;)Z"},
		{"invokeAll", "(Ljava/util/Collection;)Ljava/util/List;"},
		{"invokeAll", "(Ljava/util/Collection;JLjava/util/concurrent/TimeUnit;)Ljava/util/List;"},
		{"invokeAny", "(Ljava/util/Collection;)Ljava/lang/Object;"},
		{"invokeAny", "(Ljava/util/Collection;JLjava/util/concurrent/TimeUnit;)Ljava/lang/Object;"},
	} {
		ensureBuiltinMethod("java/util/concurrent/ExecutorService", m[0], m[1])
	}
	// Callable.call must dispatch through the receiver's itable rather than the
	// legacy no-op stub intrinsic.
	delete(intrinsics, intKey("java/util/concurrent/Callable", "call", "()Ljava/lang/Object;"))
	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		intrinsics[intKey(owner, name, desc)] = in
	}

	// SelectorProvider / Selector.
	ensureBuiltinMethod("java/nio/channels/Selector", "provider", "()Ljava/nio/channels/spi/SelectorProvider;")
	for _, m := range [][2]string{
		{"provider", "()Ljava/nio/channels/spi/SelectorProvider;"},
		{"openSelector", "()Ljava/nio/channels/spi/AbstractSelector;"},
		{"openServerSocketChannel", "()Ljava/nio/channels/ServerSocketChannel;"},
		{"openSocketChannel", "()Ljava/nio/channels/SocketChannel;"},
		{"openDatagramChannel", "()Ljava/nio/channels/DatagramChannel;"},
		{"openDatagramChannel", "(Ljava/net/ProtocolFamily;)Ljava/nio/channels/DatagramChannel;"},
	} {
		ensureBuiltinMethod("java/nio/channels/spi/SelectorProvider", m[0], m[1])
	}
	spReq := []string{"java/nio/channels/spi/SelectorProvider", "java/nio/channels/spi/AbstractSelector", "java/nio/channels/Selector"}
	add("java/nio/channels/spi/SelectorProvider", "provider", "()Ljava/nio/channels/spi/SelectorProvider;",
		&Intrinsic{Sym: "jc_selectorprovider_provider", Ret: "i64", Requires: spReq})
	add("java/nio/channels/spi/SelectorProvider", "openSelector", "()Ljava/nio/channels/spi/AbstractSelector;",
		&Intrinsic{Sym: "jc_selectorprovider_openSelector", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: spReq})
	add("java/nio/channels/spi/SelectorProvider", "openServerSocketChannel", "()Ljava/nio/channels/ServerSocketChannel;",
		&Intrinsic{Sym: "jc_selectorprovider_openServerSocketChannel", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: spReq})
	add("java/nio/channels/spi/SelectorProvider", "openSocketChannel", "()Ljava/nio/channels/SocketChannel;",
		&Intrinsic{Sym: "jc_selectorprovider_openSocketChannel", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: spReq})
	add("java/nio/channels/spi/SelectorProvider", "openDatagramChannel", "()Ljava/nio/channels/DatagramChannel;",
		&Intrinsic{Sym: "jc_selectorprovider_openDatagramChannel", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: spReq})
	add("java/nio/channels/spi/SelectorProvider", "openDatagramChannel", "(Ljava/net/ProtocolFamily;)Ljava/nio/channels/DatagramChannel;",
		&Intrinsic{Sym: "jc_selectorprovider_openDatagramChannel_family", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: spReq})
	add("java/nio/channels/Selector", "provider", "()Ljava/nio/channels/spi/SelectorProvider;",
		&Intrinsic{Sym: "jc_selector_provider", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: spReq})

	// DatagramChannel stubs (TCP/HTTP servers do not instantiate these, but
	// Netty loads the classes into the closed-world graph).
	dgReq := append(append([]string{}, spReq...), "java/nio/channels/DatagramChannel", "java/nio/channels/MembershipKey",
		"java/net/DatagramSocket", "java/net/NetworkInterface", "java/net/InetAddress", "java/net/ProtocolFamily")
	dg := func(name, desc, sym, ret string, params ...string) {
		add("java/nio/channels/DatagramChannel", name, desc,
			&Intrinsic{Sym: sym, Ret: ret, Params: append([]string{"i64"}, params...), Instance: true, Requires: dgReq})
	}
	dg("socket", "()Ljava/net/DatagramSocket;", "jc_dgramchannel_socket", "i64")
	dg("isConnected", "()Z", "jc_dgramchannel_isConnected", "i32")
	dg("isOpen", "()Z", "jc_dgramchannel_isOpen", "i32")
	dg("close", "()V", "jc_dgramchannel_close", "void")
	dg("bind", "(Ljava/net/SocketAddress;)Ljava/nio/channels/DatagramChannel;", "jc_dgramchannel_bind", "i64", "i64")
	dg("connect", "(Ljava/net/SocketAddress;)Ljava/nio/channels/DatagramChannel;", "jc_dgramchannel_connect", "i64", "i64")
	dg("disconnect", "()Ljava/nio/channels/DatagramChannel;", "jc_dgramchannel_disconnect", "i64")
	dg("receive", "(Ljava/nio/ByteBuffer;)Ljava/net/SocketAddress;", "jc_dgramchannel_receive", "i64", "i64")
	dg("send", "(Ljava/nio/ByteBuffer;Ljava/net/SocketAddress;)I", "jc_dgramchannel_send", "i32", "i64", "i64")
	dg("write", "(Ljava/nio/ByteBuffer;)I", "jc_dgramchannel_write", "i32", "i64")
	dg("read", "(Ljava/nio/ByteBuffer;)I", "jc_dgramchannel_read", "i32", "i64")
	dg("join", "(Ljava/net/InetAddress;Ljava/net/NetworkInterface;)Ljava/nio/channels/MembershipKey;", "jc_dgramchannel_join", "i64", "i64", "i64")
	dg("join", "(Ljava/net/InetAddress;Ljava/net/NetworkInterface;Ljava/net/InetAddress;)Ljava/nio/channels/MembershipKey;", "jc_dgramchannel_join3", "i64", "i64", "i64", "i64")
	dg("getLocalAddress", "()Ljava/net/SocketAddress;", "jc_dgramchannel_local", "i64")
	dg("getRemoteAddress", "()Ljava/net/SocketAddress;", "jc_dgramchannel_remote", "i64")
	dg("configureBlocking", "(Z)Ljava/nio/channels/SelectableChannel;", "jc_dgramchannel_configureBlocking", "i64", "i32")
	dg("isBlocking", "()Z", "jc_dgramchannel_isBlocking", "i32")
	dg("validOps", "()I", "jc_dgramchannel_validOps", "i32")
	dg("isRegistered", "()Z", "jc_dgramchannel_false", "i32")
	dg("keyFor", "(Ljava/nio/channels/Selector;)Ljava/nio/channels/SelectionKey;", "jc_dgramchannel_null", "i64", "i64")
	dg("register", "(Ljava/nio/channels/Selector;I)Ljava/nio/channels/SelectionKey;", "jc_dgramchannel_null", "i64", "i64", "i32")
	dg("register", "(Ljava/nio/channels/Selector;ILjava/lang/Object;)Ljava/nio/channels/SelectionKey;", "jc_dgramchannel_null", "i64", "i64", "i32", "i64")
	add("java/nio/channels/MembershipKey", "networkInterface", "()Ljava/net/NetworkInterface;",
		&Intrinsic{Sym: "jc_membershipkey_null", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: dgReq})
	add("java/nio/channels/MembershipKey", "sourceAddress", "()Ljava/net/InetAddress;",
		&Intrinsic{Sym: "jc_membershipkey_null", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: dgReq})
	add("java/nio/channels/MembershipKey", "block", "(Ljava/net/InetAddress;)Ljava/nio/channels/MembershipKey;",
		&Intrinsic{Sym: "jc_membershipkey_self", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: dgReq})
	add("java/nio/channels/MembershipKey", "drop", "()V",
		&Intrinsic{Sym: "jc_noop_i64", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: dgReq})

	// SocketChannel / ServerSocketChannel array I/O and remaining methods.
	for _, m := range [][2]string{
		{"write", "([Ljava/nio/ByteBuffer;II)J"}, {"write", "([Ljava/nio/ByteBuffer;)J"},
	} {
		ensureBuiltinMethod("java/nio/channels/SocketChannel", m[0], m[1])
		ensureBuiltinMethod("java/nio/channels/GatheringByteChannel", m[0], m[1])
	}
	for _, m := range [][2]string{
		{"read", "([Ljava/nio/ByteBuffer;II)J"}, {"read", "([Ljava/nio/ByteBuffer;)J"},
	} {
		ensureBuiltinMethod("java/nio/channels/SocketChannel", m[0], m[1])
		ensureBuiltinMethod("java/nio/channels/ScatteringByteChannel", m[0], m[1])
	}
	chanReq := []string{"java/nio/channels/SocketChannel", "java/nio/ByteBuffer", "[Ljava/nio/ByteBuffer;"}
	add("java/nio/channels/SocketChannel", "write", "([Ljava/nio/ByteBuffer;II)J",
		&Intrinsic{Sym: "jc_chan_write_array", Ret: "i64", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Requires: chanReq})
	add("java/nio/channels/SocketChannel", "write", "([Ljava/nio/ByteBuffer;)J",
		&Intrinsic{Sym: "jc_chan_write_array_all", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: chanReq})
	add("java/nio/channels/GatheringByteChannel", "write", "([Ljava/nio/ByteBuffer;II)J",
		&Intrinsic{Sym: "jc_chan_write_array", Ret: "i64", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Requires: chanReq})
	add("java/nio/channels/GatheringByteChannel", "write", "([Ljava/nio/ByteBuffer;)J",
		&Intrinsic{Sym: "jc_chan_write_array_all", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: chanReq})
	add("java/nio/channels/SocketChannel", "read", "([Ljava/nio/ByteBuffer;II)J",
		&Intrinsic{Sym: "jc_chan_read_array", Ret: "i64", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Requires: chanReq})
	add("java/nio/channels/SocketChannel", "read", "([Ljava/nio/ByteBuffer;)J",
		&Intrinsic{Sym: "jc_chan_read_array_all", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: chanReq})
	add("java/nio/channels/ScatteringByteChannel", "read", "([Ljava/nio/ByteBuffer;II)J",
		&Intrinsic{Sym: "jc_chan_read_array", Ret: "i64", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Requires: chanReq})
	add("java/nio/channels/ScatteringByteChannel", "read", "([Ljava/nio/ByteBuffer;)J",
		&Intrinsic{Sym: "jc_chan_read_array_all", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: chanReq})

	// CharBuffer.slice and FileChannel.transferTo.
	ensureBuiltinMethod("java/nio/CharBuffer", "slice", "()Ljava/nio/CharBuffer;")
	add("java/nio/CharBuffer", "slice", "()Ljava/nio/CharBuffer;",
		&Intrinsic{Sym: "jc_cb_duplicate", Ret: "i64", Params: []string{"i64"}, Instance: true,
			Requires: []string{"java/nio/CharBuffer"}})
	ensureBuiltinMethod("java/nio/channels/FileChannel", "transferTo", "(JJLjava/nio/channels/WritableByteChannel;)J")
	add("java/nio/channels/FileChannel", "transferTo", "(JJLjava/nio/channels/WritableByteChannel;)J",
		&Intrinsic{Sym: "jc_filechannel_transferTo", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true})

	// Executors / AbstractExecutorService / ThreadFactory helpers.
	aeReq := []string{"java/util/concurrent/AbstractExecutorService", "java/util/concurrent/Executor",
		"java/util/concurrent/ExecutorService", "java/util/concurrent/Future", "java/util/concurrent/Callable",
		"java/lang/Runnable", "java/util/List", "java/util/Collection"}
	add("java/util/concurrent/AbstractExecutorService", "<init>", "()V",
		&Intrinsic{Sym: "jc_noop", Ret: "void", Instance: true, Requires: aeReq})
	add("java/util/concurrent/AbstractExecutorService", "submit", "(Ljava/lang/Runnable;)Ljava/util/concurrent/Future;",
		&Intrinsic{Sym: "jc_exec_submit_runnable", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: aeReq})
	add("java/util/concurrent/AbstractExecutorService", "submit", "(Ljava/lang/Runnable;Ljava/lang/Object;)Ljava/util/concurrent/Future;",
		&Intrinsic{Sym: "jc_exec_submit_runnable_result", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: aeReq})
	add("java/util/concurrent/AbstractExecutorService", "submit", "(Ljava/util/concurrent/Callable;)Ljava/util/concurrent/Future;",
		&Intrinsic{Sym: "jc_exec_submit", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: aeReq})
	add("java/util/concurrent/AbstractExecutorService", "invokeAny", "(Ljava/util/Collection;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_abstract_executor_invokeAny", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: aeReq})
	add("java/util/concurrent/AbstractExecutorService", "invokeAny", "(Ljava/util/Collection;JLjava/util/concurrent/TimeUnit;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_abstract_executor_invokeAny_timed", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true, Requires: aeReq})
	add("java/util/concurrent/AbstractExecutorService", "invokeAll", "(Ljava/util/Collection;)Ljava/util/List;",
		&Intrinsic{Sym: "jc_abstract_executor_invokeAll", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: aeReq})
	add("java/util/concurrent/AbstractExecutorService", "invokeAll", "(Ljava/util/Collection;JLjava/util/concurrent/TimeUnit;)Ljava/util/List;",
		&Intrinsic{Sym: "jc_abstract_executor_invokeAll_timed", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true, Requires: aeReq})

	execReq := []string{"java/util/concurrent/Executors", "java/util/concurrent/ThreadFactory",
		"java/lang/Thread", "java/lang/Runnable", "java/util/concurrent/Callable", "jc/RunnableCallable",
		"jc/DefaultThreadFactory"}
	add("java/util/concurrent/Executors", "defaultThreadFactory", "()Ljava/util/concurrent/ThreadFactory;",
		&Intrinsic{Sym: "jc_executors_defaultThreadFactory", Ret: "i64", Requires: execReq})
	add("java/util/concurrent/Executors", "callable", "(Ljava/lang/Runnable;Ljava/lang/Object;)Ljava/util/concurrent/Callable;",
		&Intrinsic{Sym: "jc_executors_callable_result", Ret: "i64", Params: []string{"i64", "i64"}, Requires: execReq})
	add("jc/DefaultThreadFactory", "newThread", "(Ljava/lang/Runnable;)Ljava/lang/Thread;",
		&Intrinsic{Sym: "jc_defaultThreadFactory_newThread", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: execReq})
	add("jc/RunnableCallable", "call", "()Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_runnable_callable_call", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: execReq})

	// ConcurrentHashMap(Map), atomic decrement/lazySet, LockSupport, misc.
	concReq := []string{"java/util/concurrent/ConcurrentHashMap", "java/util/Map", "java/util/AbstractMap"}
	ensureBuiltinMethod("java/util/concurrent/ConcurrentHashMap", "<init>", "(Ljava/util/Map;)V")
	ensureBuiltinMethod("java/util/concurrent/atomic/AtomicInteger", "getAndDecrement", "()I")
	ensureBuiltinMethod("java/util/concurrent/atomic/AtomicBoolean", "lazySet", "(Z)V")
	add("java/util/concurrent/ConcurrentHashMap", "<init>", "(Ljava/util/Map;)V",
		&Intrinsic{Sym: "jc_map_init_copy_flags", Ret: "void", Params: []string{"i64", "i64", "i32"}, Extra: []string{"i32 0"}, Instance: true, Requires: concReq})
	add("java/util/concurrent/atomic/AtomicInteger", "getAndDecrement", "()I",
		&Intrinsic{Sym: "jc_atomic_getAndAdd", Ret: "i32", Params: []string{"i64", "i64"}, Extra: []string{"i64 -1"}, Instance: true,
			Requires: []string{"java/util/concurrent/atomic/AtomicInteger"}})
	add("java/util/concurrent/atomic/AtomicBoolean", "lazySet", "(Z)V",
		&Intrinsic{Sym: "jc_atomic_set", Ret: "void", Params: []string{"i64", "i32"}, Instance: true,
			Requires: []string{"java/util/concurrent/atomic/AtomicBoolean"}})

	lockReq := []string{"java/util/concurrent/locks/LockSupport", "java/lang/Thread"}
	for _, m := range [][2]string{{"park", "()V"}, {"parkNanos", "(J)V"}, {"parkUntil", "(J)V"}, {"unpark", "(Ljava/lang/Thread;)V"}} {
		params := []string(nil)
		switch m[1] {
		case "(J)V":
			params = []string{"i64"}
		case "(Ljava/lang/Thread;)V":
			params = []string{"i64"}
		}
		add("java/util/concurrent/locks/LockSupport", m[0], m[1],
			&Intrinsic{Sym: "jc_locksupport_" + m[0], Ret: "void", Params: params, Requires: lockReq})
	}

	ensureBuiltinMethod("java/lang/Integer", "getInteger", "(Ljava/lang/String;I)Ljava/lang/Integer;")
	ensureBuiltinMethod("java/lang/RuntimeException", "<init>", "(Ljava/lang/String;Ljava/lang/Throwable;ZZ)V")
	ensureBuiltinMethod("java/io/DataInputStream", "readUTF", "(Ljava/io/DataInput;)Ljava/lang/String;")
	ensureBuiltinMethod("java/util/ArrayList", "addAll", "(ILjava/util/Collection;)Z")
	ensureBuiltinMethod("java/util/Collections", "rotate", "(Ljava/util/List;I)V")
	add("java/lang/Integer", "getInteger", "(Ljava/lang/String;I)Ljava/lang/Integer;",
		&Intrinsic{Sym: "jc_integer_getInteger", Ret: "i64", Params: []string{"i64", "i32"},
			Requires: []string{"java/lang/Integer"}})
	add("java/lang/RuntimeException", "<init>", "(Ljava/lang/String;Ljava/lang/Throwable;ZZ)V",
		&Intrinsic{Sym: "jc_runtimeexception_init4", Ret: "void", Params: []string{"i64", "i64", "i64", "i32", "i32"}, Instance: true})
	add("java/net/NoRouteToHostException", "<init>", "()V",
		&Intrinsic{Sym: "jc_noop_null_exc", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/net/NoRouteToHostException", "<init>", "(Ljava/lang/String;)V",
		&Intrinsic{Sym: "jc_throwable_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/net/PortUnreachableException", "<init>", "(Ljava/lang/String;)V",
		&Intrinsic{Sym: "jc_throwable_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/DataInputStream", "readUTF", "(Ljava/io/DataInput;)Ljava/lang/String;",
		&Intrinsic{Sym: "jc_data_input_readUTF", Ret: "i64", Params: []string{"i64"},
			Requires: []string{"java/io/DataInput", "java/io/DataInputStream"}})
	add("java/util/ArrayList", "addAll", "(ILjava/util/Collection;)Z",
		&Intrinsic{Sym: "jc_list_addAll_at", Ret: "i32", Params: []string{"i64", "i32", "i64"}, Instance: true,
			Requires: []string{"java/util/ArrayList", "java/util/Collection"}})
	add("java/util/Collections", "rotate", "(Ljava/util/List;I)V",
		&Intrinsic{Sym: "jc_collections_rotate", Ret: "void", Params: []string{"i64", "i32"},
			Requires: []string{"java/util/Collections", "java/util/List"}})
	// Datagram remnants and ScheduledThreadPoolExecutor 3-arg constructor.
	for _, m := range [][2]string{{"bind", "(Ljava/net/SocketAddress;)V"}} {
		ensureBuiltinMethod("java/net/DatagramSocket", m[0], m[1])
		ensureBuiltinMethod("java/net/MulticastSocket", m[0], m[1])
	}
	ensureBuiltinMethod("java/net/DatagramPacket", "setData", "([BII)V")
	ensureBuiltinMethod("java/net/DatagramPacket", "setSocketAddress", "(Ljava/net/SocketAddress;)V")
	ensureBuiltinMethod("java/net/DatagramPacket", "getSocketAddress", "()Ljava/net/SocketAddress;")
	ensureBuiltinMethod("java/util/concurrent/ScheduledThreadPoolExecutor", "<init>", "(ILjava/util/concurrent/ThreadFactory;Ljava/util/concurrent/RejectedExecutionHandler;)V")
	dgramReq := []string{"java/net/DatagramSocket", "java/net/MulticastSocket", "java/net/DatagramPacket",
		"java/net/SocketAddress"}
	add("java/net/DatagramSocket", "bind", "(Ljava/net/SocketAddress;)V",
		&Intrinsic{Sym: "jc_dgram_bind_sockaddr", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: dgramReq})
	add("java/net/MulticastSocket", "bind", "(Ljava/net/SocketAddress;)V",
		&Intrinsic{Sym: "jc_dgram_bind_sockaddr", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: dgramReq})
	add("java/net/DatagramPacket", "setData", "([BII)V",
		&Intrinsic{Sym: "jc_packet_setData_range", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Requires: dgramReq})
	add("java/net/DatagramPacket", "setSocketAddress", "(Ljava/net/SocketAddress;)V",
		&Intrinsic{Sym: "jc_packet_setSocketAddress", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: dgramReq})
	add("java/net/DatagramPacket", "getSocketAddress", "()Ljava/net/SocketAddress;",
		&Intrinsic{Sym: "jc_packet_getSocketAddress", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: dgramReq})
	add("java/util/concurrent/ScheduledThreadPoolExecutor", "<init>", "(ILjava/util/concurrent/ThreadFactory;Ljava/util/concurrent/RejectedExecutionHandler;)V",
		&Intrinsic{Sym: "jc_sched_init_tf_handler", Ret: "void", Params: []string{"i64", "i32", "i64", "i64"}, Instance: true,
			Requires: []string{"java/util/concurrent/ScheduledThreadPoolExecutor", "java/util/concurrent/ThreadFactory", "java/util/concurrent/RejectedExecutionHandler"}})
}
