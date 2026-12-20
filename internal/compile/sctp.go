package compile

import "fmt"

// jdk.sctp (com.sun.nio.sctp) SCTP channel/server/multi-channel surface,
// message info, notifications and socket options. The host implementation
// lives in runtime/jc_sctp.c and uses the platform SCTP stack (Linux SCTP
// sockets) when available.

var sctpReq = []string{
	"com/sun/nio/sctp/SctpChannel", "com/sun/nio/sctp/SctpServerChannel",
	"com/sun/nio/sctp/SctpMultiChannel", "com/sun/nio/sctp/Association",
	"com/sun/nio/sctp/MessageInfo", "com/sun/nio/sctp/SctpSocketOption",
	"com/sun/nio/sctp/SctpStdSocketOption", "com/sun/nio/sctp/SctpStandardSocketOptions",
	"com/sun/nio/sctp/SctpStandardSocketOptions$InitMaxStreams",
	"com/sun/nio/sctp/Notification", "com/sun/nio/sctp/NotificationHandler",
	"com/sun/nio/sctp/AbstractNotificationHandler", "com/sun/nio/sctp/HandlerResult",
	"com/sun/nio/sctp/AssociationChangeNotification",
	"com/sun/nio/sctp/AssociationChangeNotification$AssocChangeEvent",
	"com/sun/nio/sctp/PeerAddressChangeNotification",
	"com/sun/nio/sctp/PeerAddressChangeNotification$AddressChangeEvent",
	"com/sun/nio/sctp/ShutdownNotification", "com/sun/nio/sctp/SendFailedNotification",
	"com/sun/nio/sctp/IllegalReceiveException", "com/sun/nio/sctp/IllegalUnbindException",
	"com/sun/nio/sctp/InvalidStreamException",
	"java/nio/channels/spi/AbstractSelectableChannel",
	"java/nio/channels/spi/SelectorProvider",
	"java/nio/channels/SelectableChannel", "java/nio/channels/SelectionKey",
	"java/nio/channels/Channel", "java/nio/channels/NetworkChannel",
	"java/nio/ByteBuffer", "java/net/SocketAddress", "java/net/InetSocketAddress",
	"java/net/InetAddress", "java/net/SocketOption",
	"java/util/Set", "java/util/HashSet", "java/util/Collection", "java/util/Iterator",
	"java/lang/Object", "java/lang/String", "java/lang/Class", "java/lang/Enum",
	"java/lang/Boolean", "java/lang/Integer",
	"java/lang/Throwable", "java/lang/Exception", "java/lang/RuntimeException",
	"java/lang/IllegalArgumentException", "java/lang/IllegalStateException",
	"java/lang/NullPointerException", "java/lang/UnsupportedOperationException",
	"java/lang/IndexOutOfBoundsException", "java/io/IOException",
	"java/io/Closeable", "java/lang/AutoCloseable", "java/nio/ByteBuffer",
	"[B", "[Ljava/lang/Object;",
}

func init() {
	for name, def := range map[string]builtinDef{
		"java/nio/channels/spi/AbstractSelectableChannel": {
			Name: "java/nio/channels/spi/AbstractSelectableChannel", Super: "java/nio/channels/SelectableChannel", Size: 16,
		},
		"java/nio/channels/spi/SelectorProvider": {
			Name: "java/nio/channels/spi/SelectorProvider", Super: "java/lang/Object", Size: 8,
		},
		"com/sun/nio/sctp/Association": {
			Name: "com/sun/nio/sctp/Association", Super: "java/lang/Object", Size: 32,
			Fields: map[string]int{"associationIDI": 8, "maxInStreamsI": 16, "maxOutStreamsI": 24},
		},
		"com/sun/nio/sctp/SctpChannel": {
			Name: "com/sun/nio/sctp/SctpChannel", Super: "java/nio/channels/spi/AbstractSelectableChannel", Size: 16,
		},
		"com/sun/nio/sctp/SctpServerChannel": {
			Name: "com/sun/nio/sctp/SctpServerChannel", Super: "java/nio/channels/spi/AbstractSelectableChannel", Size: 16,
		},
		"com/sun/nio/sctp/SctpMultiChannel": {
			Name: "com/sun/nio/sctp/SctpMultiChannel", Super: "java/nio/channels/spi/AbstractSelectableChannel", Size: 16,
		},
		"com/sun/nio/sctp/SctpSocketOption": {
			Name: "com/sun/nio/sctp/SctpSocketOption", Super: "java/net/SocketOption", IsIface: true, Size: 8,
			Methods: [][2]string{{"name", "()Ljava/lang/String;"}, {"type", "()Ljava/lang/Class;"}},
		},
		"com/sun/nio/sctp/SctpStdSocketOption": {
			Name: "com/sun/nio/sctp/SctpStdSocketOption", Super: "java/net/StdSocketOption", Size: 32,
		},
		"com/sun/nio/sctp/SctpStandardSocketOptions": {
			Name: "com/sun/nio/sctp/SctpStandardSocketOptions", Super: "java/lang/Object", Size: 8,
		},
		"com/sun/nio/sctp/SctpStandardSocketOptions$InitMaxStreams": {
			Name: "com/sun/nio/sctp/SctpStandardSocketOptions$InitMaxStreams", Super: "java/lang/Object", Size: 24,
			Fields: map[string]int{"maxInStreamsI": 8, "maxOutStreamsI": 16},
		},
		"com/sun/nio/sctp/MessageInfo": {
			Name: "com/sun/nio/sctp/MessageInfo", Super: "java/lang/Object", Size: 16,
		},
		"com/sun/nio/sctp/Notification": {
			Name: "com/sun/nio/sctp/Notification", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"association", "()Lcom/sun/nio/sctp/Association;"}},
		},
		"com/sun/nio/sctp/NotificationHandler": {
			Name: "com/sun/nio/sctp/NotificationHandler", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"handleNotification", "(Lcom/sun/nio/sctp/Notification;Ljava/lang/Object;)Lcom/sun/nio/sctp/HandlerResult;"}},
		},
		"com/sun/nio/sctp/AbstractNotificationHandler": {
			Name: "com/sun/nio/sctp/AbstractNotificationHandler", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"handleNotification", "(Lcom/sun/nio/sctp/Notification;Ljava/lang/Object;)Lcom/sun/nio/sctp/HandlerResult;"},
				{"handleNotification", "(Lcom/sun/nio/sctp/AssociationChangeNotification;Ljava/lang/Object;)Lcom/sun/nio/sctp/HandlerResult;"},
				{"handleNotification", "(Lcom/sun/nio/sctp/PeerAddressChangeNotification;Ljava/lang/Object;)Lcom/sun/nio/sctp/HandlerResult;"},
				{"handleNotification", "(Lcom/sun/nio/sctp/SendFailedNotification;Ljava/lang/Object;)Lcom/sun/nio/sctp/HandlerResult;"},
				{"handleNotification", "(Lcom/sun/nio/sctp/ShutdownNotification;Ljava/lang/Object;)Lcom/sun/nio/sctp/HandlerResult;"},
			},
		},
		"com/sun/nio/sctp/HandlerResult": {
			Name: "com/sun/nio/sctp/HandlerResult", Super: "java/lang/Enum", Size: 24,
		},
		"com/sun/nio/sctp/AssociationChangeNotification": {
			Name: "com/sun/nio/sctp/AssociationChangeNotification", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"association", "()Lcom/sun/nio/sctp/Association;"},
				{"event", "()Lcom/sun/nio/sctp/AssociationChangeNotification$AssocChangeEvent;"},
			},
		},
		"com/sun/nio/sctp/AssociationChangeNotification$AssocChangeEvent": {
			Name: "com/sun/nio/sctp/AssociationChangeNotification$AssocChangeEvent", Super: "java/lang/Enum", Size: 24,
		},
		"com/sun/nio/sctp/PeerAddressChangeNotification": {
			Name: "com/sun/nio/sctp/PeerAddressChangeNotification", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"association", "()Lcom/sun/nio/sctp/Association;"},
				{"address", "()Ljava/net/SocketAddress;"},
				{"event", "()Lcom/sun/nio/sctp/PeerAddressChangeNotification$AddressChangeEvent;"},
			},
		},
		"com/sun/nio/sctp/PeerAddressChangeNotification$AddressChangeEvent": {
			Name: "com/sun/nio/sctp/PeerAddressChangeNotification$AddressChangeEvent", Super: "java/lang/Enum", Size: 24,
		},
		"com/sun/nio/sctp/ShutdownNotification": {
			Name: "com/sun/nio/sctp/ShutdownNotification", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{{"association", "()Lcom/sun/nio/sctp/Association;"}},
		},
		"com/sun/nio/sctp/SendFailedNotification": {
			Name: "com/sun/nio/sctp/SendFailedNotification", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"association", "()Lcom/sun/nio/sctp/Association;"},
				{"address", "()Ljava/net/SocketAddress;"},
				{"buffer", "()Ljava/nio/ByteBuffer;"},
				{"errorCode", "()I"},
				{"streamNumber", "()I"},
			},
		},
		"com/sun/nio/sctp/IllegalReceiveException": {
			Name: "com/sun/nio/sctp/IllegalReceiveException", Super: "java/lang/IllegalStateException", Size: 24,
		},
		"com/sun/nio/sctp/IllegalUnbindException": {
			Name: "com/sun/nio/sctp/IllegalUnbindException", Super: "java/lang/IllegalStateException", Size: 24,
		},
		"com/sun/nio/sctp/InvalidStreamException": {
			Name: "com/sun/nio/sctp/InvalidStreamException", Super: "java/lang/IllegalArgumentException", Size: 24,
		},
	} {
		builtinDefs[name] = def
	}
	builtinIfaces["com/sun/nio/sctp/SctpSocketOption"] = []string{"java/net/SocketOption"}
	builtinIfaces["com/sun/nio/sctp/SctpStdSocketOption"] = []string{"com/sun/nio/sctp/SctpSocketOption", "java/net/SocketOption"}
	builtinIfaces["com/sun/nio/sctp/AssociationChangeNotification"] = []string{"com/sun/nio/sctp/Notification"}
	builtinIfaces["com/sun/nio/sctp/PeerAddressChangeNotification"] = []string{"com/sun/nio/sctp/Notification"}
	builtinIfaces["com/sun/nio/sctp/ShutdownNotification"] = []string{"com/sun/nio/sctp/Notification"}
	builtinIfaces["com/sun/nio/sctp/SendFailedNotification"] = []string{"com/sun/nio/sctp/Notification"}
	builtinIfaces["com/sun/nio/sctp/AbstractNotificationHandler"] = []string{"com/sun/nio/sctp/NotificationHandler"}

	enumFields := map[string]struct {
		group int
		names []string
	}{
		"com/sun/nio/sctp/HandlerResult": {0, []string{"CONTINUE", "RETURN"}},
		"com/sun/nio/sctp/AssociationChangeNotification$AssocChangeEvent": {1,
			[]string{"COMM_UP", "COMM_LOST", "RESTART", "SHUTDOWN", "CANT_START"}},
		"com/sun/nio/sctp/PeerAddressChangeNotification$AddressChangeEvent": {2,
			[]string{"ADDR_AVAILABLE", "ADDR_UNREACHABLE", "ADDR_REMOVED", "ADDR_ADDED", "ADDR_MADE_PRIMARY", "ADDR_CONFIRMED"}},
	}
	for cls, ef := range enumFields {
		for i, name := range ef.names {
			staticKinds[cls+"."+name] = fmt.Sprintf("sctp_enum_%d_%d", ef.group, i)
		}
	}
	for i, name := range []string{
		"SCTP_DISABLE_FRAGMENTS", "SCTP_EXPLICIT_COMPLETE", "SCTP_FRAGMENT_INTERLEAVE",
		"SCTP_INIT_MAXSTREAMS", "SCTP_NODELAY", "SCTP_PRIMARY_ADDR",
		"SCTP_SET_PEER_PRIMARY_ADDR", "SO_SNDBUF", "SO_RCVBUF", "SO_LINGER",
	} {
		staticKinds["com/sun/nio/sctp/SctpStandardSocketOptions."+name] = fmt.Sprintf("sctp_opt_%d", i)
	}
	addExtraRuntimeDecl("jc_sctp_option", "i64", "i32")
	addExtraRuntimeDecl("jc_sctp_enum", "i64", "i32", "i32")
	addExtraRuntimeDecl("jc_sctp_enum_values", "i64", "i32")
	addExtraRuntimeDecl("jc_sctp_enum_valueOf", "i64", "i64", "i32")

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if len(in.Requires) == 0 {
			in.Requires = sctpReq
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

	asso := "com/sun/nio/sctp/Association"
	inst(asso, "<init>", "(III)V", "jc_sctp_assoc_init", "void", "i32", "i32", "i32")
	inst(asso, "associationID", "()I", "jc_sctp_assoc_associationID", "i32")
	inst(asso, "maxInboundStreams", "()I", "jc_sctp_assoc_maxInboundStreams", "i32")
	inst(asso, "maxOutboundStreams", "()I", "jc_sctp_assoc_maxOutboundStreams", "i32")

	mi := "com/sun/nio/sctp/MessageInfo"
	inst(mi, "<init>", "()V", "jc_sctp_noop", "void")
	stat(mi, "createOutgoing", "(Ljava/net/SocketAddress;I)Lcom/sun/nio/sctp/MessageInfo;",
		"jc_sctp_msginfo_createOutgoing", "i64", "i64", "i32")
	stat(mi, "createOutgoing", "(Lcom/sun/nio/sctp/Association;Ljava/net/SocketAddress;I)Lcom/sun/nio/sctp/MessageInfo;",
		"jc_sctp_msginfo_createOutgoing_assoc", "i64", "i64", "i64", "i32")
	inst(mi, "address", "()Ljava/net/SocketAddress;", "jc_sctp_msginfo_address", "i64")
	inst(mi, "association", "()Lcom/sun/nio/sctp/Association;", "jc_sctp_msginfo_association", "i64")
	inst(mi, "bytes", "()I", "jc_sctp_msginfo_bytes", "i32")
	inst(mi, "isComplete", "()Z", "jc_sctp_msginfo_isComplete", "i32")
	inst(mi, "complete", "(Z)Lcom/sun/nio/sctp/MessageInfo;", "jc_sctp_msginfo_complete", "i64", "i32")
	inst(mi, "isUnordered", "()Z", "jc_sctp_msginfo_isUnordered", "i32")
	inst(mi, "unordered", "(Z)Lcom/sun/nio/sctp/MessageInfo;", "jc_sctp_msginfo_unordered", "i64", "i32")
	inst(mi, "payloadProtocolID", "()I", "jc_sctp_msginfo_payloadProtocolID", "i32")
	inst(mi, "payloadProtocolID", "(I)Lcom/sun/nio/sctp/MessageInfo;", "jc_sctp_msginfo_setPayloadProtocolID", "i64", "i32")
	inst(mi, "streamNumber", "()I", "jc_sctp_msginfo_streamNumber", "i32")
	inst(mi, "streamNumber", "(I)Lcom/sun/nio/sctp/MessageInfo;", "jc_sctp_msginfo_setStreamNumber", "i64", "i32")
	inst(mi, "timeToLive", "()J", "jc_sctp_msginfo_timeToLive", "i64")
	inst(mi, "timeToLive", "(J)Lcom/sun/nio/sctp/MessageInfo;", "jc_sctp_msginfo_setTimeToLive", "i64", "i64")

	ims := "com/sun/nio/sctp/SctpStandardSocketOptions$InitMaxStreams"
	stat(ims, "create", "(II)Lcom/sun/nio/sctp/SctpStandardSocketOptions$InitMaxStreams;",
		"jc_sctp_ims_create", "i64", "i32", "i32")
	inst(ims, "maxInStreams", "()I", "jc_sctp_ims_maxInStreams", "i32")
	inst(ims, "maxOutStreams", "()I", "jc_sctp_ims_maxOutStreams", "i32")
	inst(ims, "toString", "()Ljava/lang/String;", "jc_sctp_ims_toString", "i64")
	inst(ims, "equals", "(Ljava/lang/Object;)Z", "jc_sctp_ims_equals", "i32", "i64")
	inst(ims, "hashCode", "()I", "jc_sctp_ims_hashCode", "i32")

	opt := "com/sun/nio/sctp/SctpSocketOption"
	inst(opt, "name", "()Ljava/lang/String;", "jc_sctp_opt_name", "i64")
	inst(opt, "type", "()Ljava/lang/Class;", "jc_sctp_opt_type", "i64")
	so := "com/sun/nio/sctp/SctpStdSocketOption"
	inst(so, "name", "()Ljava/lang/String;", "jc_sctp_opt_name", "i64")
	inst(so, "type", "()Ljava/lang/Class;", "jc_sctp_opt_type", "i64")

	sc := "com/sun/nio/sctp/SctpChannel"
	inst(sc, "<init>", "(Ljava/nio/channels/spi/SelectorProvider;)V", "jc_sctp_noop", "void", "i64")
	stat(sc, "open", "()Lcom/sun/nio/sctp/SctpChannel;", "jc_sctp_channel_open", "i64")
	stat(sc, "open", "(Ljava/net/SocketAddress;II)Lcom/sun/nio/sctp/SctpChannel;",
		"jc_sctp_channel_open_addr", "i64", "i64", "i32", "i32")
	inst(sc, "association", "()Lcom/sun/nio/sctp/Association;", "jc_sctp_channel_association", "i64")
	inst(sc, "bind", "(Ljava/net/SocketAddress;)Lcom/sun/nio/sctp/SctpChannel;", "jc_sctp_channel_bind", "i64", "i64")
	inst(sc, "bindAddress", "(Ljava/net/InetAddress;)Lcom/sun/nio/sctp/SctpChannel;", "jc_sctp_channel_bindAddress", "i64", "i64")
	inst(sc, "unbindAddress", "(Ljava/net/InetAddress;)Lcom/sun/nio/sctp/SctpChannel;", "jc_sctp_channel_unbindAddress", "i64", "i64")
	inst(sc, "connect", "(Ljava/net/SocketAddress;)Z", "jc_sctp_channel_connect", "i32", "i64")
	inst(sc, "connect", "(Ljava/net/SocketAddress;II)Z", "jc_sctp_channel_connect_timeout", "i32", "i64", "i32", "i32")
	inst(sc, "isConnectionPending", "()Z", "jc_sctp_channel_isConnectionPending", "i32")
	inst(sc, "finishConnect", "()Z", "jc_sctp_channel_finishConnect", "i32")
	inst(sc, "getAllLocalAddresses", "()Ljava/util/Set;", "jc_sctp_channel_getAllLocalAddresses", "i64")
	inst(sc, "getRemoteAddresses", "()Ljava/util/Set;", "jc_sctp_channel_getRemoteAddresses", "i64")
	inst(sc, "shutdown", "()Lcom/sun/nio/sctp/SctpChannel;", "jc_sctp_channel_shutdown", "i64")
	inst(sc, "getOption", "(Lcom/sun/nio/sctp/SctpSocketOption;)Ljava/lang/Object;", "jc_sctp_channel_getOption", "i64", "i64")
	inst(sc, "setOption", "(Lcom/sun/nio/sctp/SctpSocketOption;Ljava/lang/Object;)Lcom/sun/nio/sctp/SctpChannel;",
		"jc_sctp_channel_setOption", "i64", "i64", "i64")
	inst(sc, "supportedOptions", "()Ljava/util/Set;", "jc_sctp_channel_supportedOptions", "i64")
	inst(sc, "validOps", "()I", "jc_sctp_channel_validOps", "i32")
	inst(sc, "receive", "(Ljava/nio/ByteBuffer;Ljava/lang/Object;Lcom/sun/nio/sctp/NotificationHandler;)Lcom/sun/nio/sctp/MessageInfo;",
		"jc_sctp_channel_receive", "i64", "i64", "i64", "i64")
	inst(sc, "send", "(Ljava/nio/ByteBuffer;Lcom/sun/nio/sctp/MessageInfo;)I", "jc_sctp_channel_send", "i32", "i64", "i64")
	inst(sc, "isOpen", "()Z", "jc_sctp_channel_isOpen", "i32")
	inst(sc, "close", "()V", "jc_sctp_channel_close", "void")
	inst(sc, "isBlocking", "()Z", "jc_sctp_channel_isBlocking", "i32")
	inst(sc, "configureBlocking", "(Z)Ljava/nio/channels/SelectableChannel;", "jc_sctp_channel_configureBlocking", "i64", "i32")

	ss := "com/sun/nio/sctp/SctpServerChannel"
	inst(ss, "<init>", "(Ljava/nio/channels/spi/SelectorProvider;)V", "jc_sctp_noop", "void", "i64")
	stat(ss, "open", "()Lcom/sun/nio/sctp/SctpServerChannel;", "jc_sctp_server_open", "i64")
	inst(ss, "accept", "()Lcom/sun/nio/sctp/SctpChannel;", "jc_sctp_server_accept", "i64")
	inst(ss, "bind", "(Ljava/net/SocketAddress;)Lcom/sun/nio/sctp/SctpServerChannel;", "jc_sctp_server_bind", "i64", "i64")
	inst(ss, "bind", "(Ljava/net/SocketAddress;I)Lcom/sun/nio/sctp/SctpServerChannel;", "jc_sctp_server_bind_backlog", "i64", "i64", "i32")
	inst(ss, "bindAddress", "(Ljava/net/InetAddress;)Lcom/sun/nio/sctp/SctpServerChannel;", "jc_sctp_server_bindAddress", "i64", "i64")
	inst(ss, "unbindAddress", "(Ljava/net/InetAddress;)Lcom/sun/nio/sctp/SctpServerChannel;", "jc_sctp_server_unbindAddress", "i64", "i64")
	inst(ss, "getAllLocalAddresses", "()Ljava/util/Set;", "jc_sctp_server_getAllLocalAddresses", "i64")
	inst(ss, "getOption", "(Lcom/sun/nio/sctp/SctpSocketOption;)Ljava/lang/Object;", "jc_sctp_server_getOption", "i64", "i64")
	inst(ss, "setOption", "(Lcom/sun/nio/sctp/SctpSocketOption;Ljava/lang/Object;)Lcom/sun/nio/sctp/SctpServerChannel;",
		"jc_sctp_server_setOption", "i64", "i64", "i64")
	inst(ss, "supportedOptions", "()Ljava/util/Set;", "jc_sctp_server_supportedOptions", "i64")
	inst(ss, "validOps", "()I", "jc_sctp_server_validOps", "i32")
	inst(ss, "isOpen", "()Z", "jc_sctp_server_isOpen", "i32")
	inst(ss, "close", "()V", "jc_sctp_server_close", "void")
	inst(ss, "isBlocking", "()Z", "jc_sctp_server_isBlocking", "i32")
	inst(ss, "configureBlocking", "(Z)Ljava/nio/channels/SelectableChannel;", "jc_sctp_server_configureBlocking", "i64", "i32")

	sm := "com/sun/nio/sctp/SctpMultiChannel"
	inst(sm, "<init>", "(Ljava/nio/channels/spi/SelectorProvider;)V", "jc_sctp_noop", "void", "i64")
	stat(sm, "open", "()Lcom/sun/nio/sctp/SctpMultiChannel;", "jc_sctp_multi_open", "i64")
	inst(sm, "associations", "()Ljava/util/Set;", "jc_sctp_multi_associations", "i64")
	inst(sm, "bind", "(Ljava/net/SocketAddress;I)Lcom/sun/nio/sctp/SctpMultiChannel;", "jc_sctp_multi_bind", "i64", "i64", "i32")
	inst(sm, "bind", "(Ljava/net/SocketAddress;)Lcom/sun/nio/sctp/SctpMultiChannel;", "jc_sctp_multi_bind0", "i64", "i64")
	inst(sm, "bindAddress", "(Ljava/net/InetAddress;)Lcom/sun/nio/sctp/SctpMultiChannel;", "jc_sctp_multi_bindAddress", "i64", "i64")
	inst(sm, "unbindAddress", "(Ljava/net/InetAddress;)Lcom/sun/nio/sctp/SctpMultiChannel;", "jc_sctp_multi_unbindAddress", "i64", "i64")
	inst(sm, "getAllLocalAddresses", "()Ljava/util/Set;", "jc_sctp_multi_getAllLocalAddresses", "i64")
	inst(sm, "getRemoteAddresses", "(Lcom/sun/nio/sctp/Association;)Ljava/util/Set;", "jc_sctp_multi_getRemoteAddresses", "i64", "i64")
	inst(sm, "shutdown", "(Lcom/sun/nio/sctp/Association;)Lcom/sun/nio/sctp/SctpMultiChannel;", "jc_sctp_multi_shutdown", "i64", "i64")
	inst(sm, "getOption", "(Lcom/sun/nio/sctp/SctpSocketOption;Lcom/sun/nio/sctp/Association;)Ljava/lang/Object;",
		"jc_sctp_multi_getOption", "i64", "i64", "i64")
	inst(sm, "setOption", "(Lcom/sun/nio/sctp/SctpSocketOption;Ljava/lang/Object;Lcom/sun/nio/sctp/Association;)Lcom/sun/nio/sctp/SctpMultiChannel;",
		"jc_sctp_multi_setOption", "i64", "i64", "i64", "i64")
	inst(sm, "supportedOptions", "()Ljava/util/Set;", "jc_sctp_multi_supportedOptions", "i64")
	inst(sm, "validOps", "()I", "jc_sctp_multi_validOps", "i32")
	inst(sm, "receive", "(Ljava/nio/ByteBuffer;Ljava/lang/Object;Lcom/sun/nio/sctp/NotificationHandler;)Lcom/sun/nio/sctp/MessageInfo;",
		"jc_sctp_multi_receive", "i64", "i64", "i64", "i64")
	inst(sm, "send", "(Ljava/nio/ByteBuffer;Lcom/sun/nio/sctp/MessageInfo;)I", "jc_sctp_multi_send", "i32", "i64", "i64")
	inst(sm, "branch", "(Lcom/sun/nio/sctp/Association;)Lcom/sun/nio/sctp/SctpChannel;", "jc_sctp_multi_branch", "i64", "i64")
	inst(sm, "isOpen", "()Z", "jc_sctp_multi_isOpen", "i32")
	inst(sm, "close", "()V", "jc_sctp_multi_close", "void")
	inst(sm, "isBlocking", "()Z", "jc_sctp_multi_isBlocking", "i32")
	inst(sm, "configureBlocking", "(Z)Ljava/nio/channels/SelectableChannel;", "jc_sctp_multi_configureBlocking", "i64", "i32")

	notif := "com/sun/nio/sctp/Notification"
	inst(notif, "association", "()Lcom/sun/nio/sctp/Association;", "jc_sctp_notif_association", "i64")
	acn := "com/sun/nio/sctp/AssociationChangeNotification"
	inst(acn, "<init>", "()V", "jc_sctp_noop", "void")
	inst(acn, "association", "()Lcom/sun/nio/sctp/Association;", "jc_sctp_notif_association", "i64")
	inst(acn, "event", "()Lcom/sun/nio/sctp/AssociationChangeNotification$AssocChangeEvent;", "jc_sctp_notif_event", "i64")
	pcn := "com/sun/nio/sctp/PeerAddressChangeNotification"
	inst(pcn, "<init>", "()V", "jc_sctp_noop", "void")
	inst(pcn, "association", "()Lcom/sun/nio/sctp/Association;", "jc_sctp_notif_association", "i64")
	inst(pcn, "address", "()Ljava/net/SocketAddress;", "jc_sctp_notif_address", "i64")
	inst(pcn, "event", "()Lcom/sun/nio/sctp/PeerAddressChangeNotification$AddressChangeEvent;", "jc_sctp_notif_event", "i64")
	sn := "com/sun/nio/sctp/ShutdownNotification"
	inst(sn, "<init>", "()V", "jc_sctp_noop", "void")
	inst(sn, "association", "()Lcom/sun/nio/sctp/Association;", "jc_sctp_notif_association", "i64")
	sfn := "com/sun/nio/sctp/SendFailedNotification"
	inst(sfn, "<init>", "()V", "jc_sctp_noop", "void")
	inst(sfn, "association", "()Lcom/sun/nio/sctp/Association;", "jc_sctp_notif_association", "i64")
	inst(sfn, "address", "()Ljava/net/SocketAddress;", "jc_sctp_notif_address", "i64")
	inst(sfn, "buffer", "()Ljava/nio/ByteBuffer;", "jc_sctp_notif_buffer", "i64")
	inst(sfn, "errorCode", "()I", "jc_sctp_notif_errorCode", "i32")
	inst(sfn, "streamNumber", "()I", "jc_sctp_notif_streamNumber", "i32")

	h := "com/sun/nio/sctp/NotificationHandler"
	inst(h, "handleNotification", "(Lcom/sun/nio/sctp/Notification;Ljava/lang/Object;)Lcom/sun/nio/sctp/HandlerResult;",
		"jc_sctp_handler_continue", "i64", "i64")
	ah := "com/sun/nio/sctp/AbstractNotificationHandler"
	inst(ah, "<init>", "()V", "jc_sctp_noop", "void")
	for _, d := range []string{
		"(Lcom/sun/nio/sctp/Notification;Ljava/lang/Object;)Lcom/sun/nio/sctp/HandlerResult;",
		"(Lcom/sun/nio/sctp/AssociationChangeNotification;Ljava/lang/Object;)Lcom/sun/nio/sctp/HandlerResult;",
		"(Lcom/sun/nio/sctp/PeerAddressChangeNotification;Ljava/lang/Object;)Lcom/sun/nio/sctp/HandlerResult;",
		"(Lcom/sun/nio/sctp/SendFailedNotification;Ljava/lang/Object;)Lcom/sun/nio/sctp/HandlerResult;",
		"(Lcom/sun/nio/sctp/ShutdownNotification;Ljava/lang/Object;)Lcom/sun/nio/sctp/HandlerResult;",
	} {
		inst(ah, "handleNotification", d, "jc_sctp_handler_continue", "i64", "i64")
	}
	hr := "com/sun/nio/sctp/HandlerResult"
	stat(hr, "values", "()[Lcom/sun/nio/sctp/HandlerResult;", "jc_sctp_handlerresult_values", "i64")
	stat(hr, "valueOf", "(Ljava/lang/String;)Lcom/sun/nio/sctp/HandlerResult;", "jc_sctp_handlerresult_valueOf", "i64", "i64")
	for _, en := range []string{
		"com/sun/nio/sctp/HandlerResult",
		"com/sun/nio/sctp/AssociationChangeNotification$AssocChangeEvent",
		"com/sun/nio/sctp/PeerAddressChangeNotification$AddressChangeEvent",
	} {
		inst(en, "name", "()Ljava/lang/String;", "jc_enum_name", "i64")
		inst(en, "toString", "()Ljava/lang/String;", "jc_enum_name", "i64")
		inst(en, "ordinal", "()I", "jc_enum_ordinal", "i32")
		inst(en, "compareTo", "(Ljava/lang/Enum;)I", "jc_enum_compareTo", "i32", "i64")
	}
	stat("com/sun/nio/sctp/AssociationChangeNotification$AssocChangeEvent", "values",
		"()[Lcom/sun/nio/sctp/AssociationChangeNotification$AssocChangeEvent;", "jc_sctp_assocchange_values", "i64")
	stat("com/sun/nio/sctp/AssociationChangeNotification$AssocChangeEvent", "valueOf",
		"(Ljava/lang/String;)Lcom/sun/nio/sctp/AssociationChangeNotification$AssocChangeEvent;",
		"jc_sctp_assocchange_valueOf", "i64", "i64")
	stat("com/sun/nio/sctp/PeerAddressChangeNotification$AddressChangeEvent", "values",
		"()[Lcom/sun/nio/sctp/PeerAddressChangeNotification$AddressChangeEvent;", "jc_sctp_addrchange_values", "i64")
	stat("com/sun/nio/sctp/PeerAddressChangeNotification$AddressChangeEvent", "valueOf",
		"(Ljava/lang/String;)Lcom/sun/nio/sctp/PeerAddressChangeNotification$AddressChangeEvent;",
		"jc_sctp_addrchange_valueOf", "i64", "i64")

	for _, ex := range []string{
		"com/sun/nio/sctp/IllegalReceiveException",
		"com/sun/nio/sctp/IllegalUnbindException",
		"com/sun/nio/sctp/InvalidStreamException",
	} {
		inst(ex, "<init>", "()V", "jc_sctp_exc_init0", "void")
		inst(ex, "<init>", "(Ljava/lang/String;)V", "jc_sctp_exc_init_msg", "void", "i64")
	}
}
