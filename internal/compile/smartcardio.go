package compile

import "fmt"

// java.smartcardio (javax.smartcardio) smart-card API. Card terminals, cards,
// APDU channels and the APDU/ATR value types are backed by runtime/jc_smartcardio.c,
// which uses the host PC/SC service when available and the JDK-compatible
// "None" provider otherwise.

var smartcardioReq = []string{
	"javax/smartcardio/TerminalFactory", "javax/smartcardio/CardTerminals",
	"javax/smartcardio/CardTerminals$State", "javax/smartcardio/CardTerminal",
	"javax/smartcardio/Card", "javax/smartcardio/CardChannel",
	"javax/smartcardio/ATR", "javax/smartcardio/CommandAPDU",
	"javax/smartcardio/ResponseAPDU", "javax/smartcardio/CardException",
	"javax/smartcardio/CardNotPresentException", "javax/smartcardio/CardPermission",
	"java/lang/Object", "java/lang/String", "java/lang/Class", "java/lang/Enum",
	"java/lang/Throwable", "java/lang/Exception", "java/lang/RuntimeException",
	"java/lang/IllegalArgumentException", "java/lang/IllegalStateException",
	"java/lang/NullPointerException", "java/lang/UnsupportedOperationException",
	"java/security/NoSuchAlgorithmException", "java/security/NoSuchProviderException",
	"java/security/Provider", "java/security/Permission", "java/io/Serializable",
	"java/util/ArrayList", "java/util/List", "[B",
}

func init() {
	for name, def := range map[string]builtinDef{
		"javax/smartcardio/TerminalFactory": {
			Name: "javax/smartcardio/TerminalFactory", Super: "java/lang/Object", Size: 16,
		},
		"javax/smartcardio/CardTerminals": {
			Name: "javax/smartcardio/CardTerminals", Super: "java/lang/Object", Size: 16,
		},
		"javax/smartcardio/CardTerminals$State": {
			Name: "javax/smartcardio/CardTerminals$State", Super: "java/lang/Enum", Size: 24,
		},
		"javax/smartcardio/CardTerminal": {
			Name: "javax/smartcardio/CardTerminal", Super: "java/lang/Object", Size: 16,
		},
		"javax/smartcardio/Card": {
			Name: "javax/smartcardio/Card", Super: "java/lang/Object", Size: 16,
		},
		"javax/smartcardio/CardChannel": {
			Name: "javax/smartcardio/CardChannel", Super: "java/lang/Object", Size: 16,
		},
		"javax/smartcardio/ATR": {
			Name: "javax/smartcardio/ATR", Super: "java/lang/Object", Size: 16,
		},
		"javax/smartcardio/CommandAPDU": {
			Name: "javax/smartcardio/CommandAPDU", Super: "java/lang/Object", Size: 16,
		},
		"javax/smartcardio/ResponseAPDU": {
			Name: "javax/smartcardio/ResponseAPDU", Super: "java/lang/Object", Size: 16,
		},
		"javax/smartcardio/CardException": {
			Name: "javax/smartcardio/CardException", Super: "java/lang/Exception", Size: 48,
		},
		"javax/smartcardio/CardNotPresentException": {
			Name: "javax/smartcardio/CardNotPresentException", Super: "javax/smartcardio/CardException", Size: 48,
		},
		"javax/smartcardio/CardPermission": {
			Name: "javax/smartcardio/CardPermission", Super: "java/security/Permission", Size: 16,
		},
	} {
		builtinDefs[name] = def
	}
	builtinIfaces["javax/smartcardio/ATR"] = []string{"java/io/Serializable"}
	builtinIfaces["javax/smartcardio/CommandAPDU"] = []string{"java/io/Serializable"}
	builtinIfaces["javax/smartcardio/ResponseAPDU"] = []string{"java/io/Serializable"}
	builtinIfaces["javax/smartcardio/CardPermission"] = []string{"java/io/Serializable", "java/security/Guard"}

	for i, n := range []string{"ALL", "CARD_PRESENT", "CARD_ABSENT", "CARD_INSERTION", "CARD_REMOVAL"} {
		staticKinds["javax/smartcardio/CardTerminals$State."+n] = fmt.Sprintf("sc_state_%d", i)
	}
	addExtraRuntimeDecl("jc_sc_state", "i64", "i32")

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if len(in.Requires) == 0 {
			in.Requires = smartcardioReq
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

	tf := "javax/smartcardio/TerminalFactory"
	stat(tf, "getDefaultType", "()Ljava/lang/String;", "jc_sc_defaultType", "i64")
	stat(tf, "getDefault", "()Ljavax/smartcardio/TerminalFactory;", "jc_sc_defaultFactory", "i64")
	stat(tf, "getInstance", "(Ljava/lang/String;Ljava/lang/Object;)Ljavax/smartcardio/TerminalFactory;",
		"jc_sc_getInstance", "i64", "i64", "i64")
	stat(tf, "getInstance", "(Ljava/lang/String;Ljava/lang/Object;Ljava/lang/String;)Ljavax/smartcardio/TerminalFactory;",
		"jc_sc_getInstance_providerName", "i64", "i64", "i64", "i64")
	stat(tf, "getInstance", "(Ljava/lang/String;Ljava/lang/Object;Ljava/security/Provider;)Ljavax/smartcardio/TerminalFactory;",
		"jc_sc_getInstance_provider", "i64", "i64", "i64", "i64")
	inst(tf, "getProvider", "()Ljava/security/Provider;", "jc_sc_factory_getProvider", "i64")
	inst(tf, "getType", "()Ljava/lang/String;", "jc_sc_factory_getType", "i64")
	inst(tf, "terminals", "()Ljavax/smartcardio/CardTerminals;", "jc_sc_factory_terminals", "i64")
	inst(tf, "toString", "()Ljava/lang/String;", "jc_sc_factory_toString", "i64")

	ts := "javax/smartcardio/CardTerminals"
	inst(ts, "<init>", "()V", "jc_sc_noop", "void")
	inst(ts, "list", "()Ljava/util/List;", "jc_sc_terminals_list", "i64")
	inst(ts, "list", "(Ljavax/smartcardio/CardTerminals$State;)Ljava/util/List;", "jc_sc_terminals_list_state", "i64", "i64")
	inst(ts, "getTerminal", "(Ljava/lang/String;)Ljavax/smartcardio/CardTerminal;", "jc_sc_terminals_getTerminal", "i64", "i64")
	inst(ts, "waitForChange", "()V", "jc_sc_terminals_wait", "void")
	inst(ts, "waitForChange", "(J)Z", "jc_sc_terminals_wait_timeout", "i32", "i64")

	st := "javax/smartcardio/CardTerminals$State"
	stat(st, "values", "()[Ljavax/smartcardio/CardTerminals$State;", "jc_sc_state_values", "i64")
	stat(st, "valueOf", "(Ljava/lang/String;)Ljavax/smartcardio/CardTerminals$State;", "jc_sc_state_valueOf", "i64", "i64")
	inst(st, "name", "()Ljava/lang/String;", "jc_enum_name", "i64")
	inst(st, "toString", "()Ljava/lang/String;", "jc_enum_name", "i64")
	inst(st, "ordinal", "()I", "jc_enum_ordinal", "i32")
	inst(st, "compareTo", "(Ljava/lang/Enum;)I", "jc_enum_compareTo", "i32", "i64")

	term := "javax/smartcardio/CardTerminal"
	inst(term, "<init>", "()V", "jc_sc_noop", "void")
	inst(term, "getName", "()Ljava/lang/String;", "jc_sc_terminal_getName", "i64")
	inst(term, "connect", "(Ljava/lang/String;)Ljavax/smartcardio/Card;", "jc_sc_terminal_connect", "i64", "i64")
	inst(term, "isCardPresent", "()Z", "jc_sc_terminal_isCardPresent", "i32")
	inst(term, "waitForCardPresent", "(J)Z", "jc_sc_terminal_waitPresent", "i32", "i64")
	inst(term, "waitForCardAbsent", "(J)Z", "jc_sc_terminal_waitAbsent", "i32", "i64")

	card := "javax/smartcardio/Card"
	inst(card, "<init>", "()V", "jc_sc_noop", "void")
	inst(card, "getATR", "()Ljavax/smartcardio/ATR;", "jc_sc_card_getATR", "i64")
	inst(card, "getProtocol", "()Ljava/lang/String;", "jc_sc_card_getProtocol", "i64")
	inst(card, "getBasicChannel", "()Ljavax/smartcardio/CardChannel;", "jc_sc_card_getBasicChannel", "i64")
	inst(card, "openLogicalChannel", "()Ljavax/smartcardio/CardChannel;", "jc_sc_card_openLogicalChannel", "i64")
	inst(card, "beginExclusive", "()V", "jc_sc_card_beginExclusive", "void")
	inst(card, "endExclusive", "()V", "jc_sc_card_endExclusive", "void")
	inst(card, "transmitControlCommand", "(I[B)[B", "jc_sc_card_transmitControlCommand", "i64", "i32", "i64")
	inst(card, "disconnect", "(Z)V", "jc_sc_card_disconnect", "void", "i32")

	chanOwner := "javax/smartcardio/CardChannel"
	inst(chanOwner, "<init>", "()V", "jc_sc_noop", "void")
	inst(chanOwner, "getCard", "()Ljavax/smartcardio/Card;", "jc_sc_channel_getCard", "i64")
	inst(chanOwner, "getChannelNumber", "()I", "jc_sc_channel_getChannelNumber", "i32")
	inst(chanOwner, "transmit", "(Ljavax/smartcardio/CommandAPDU;)Ljavax/smartcardio/ResponseAPDU;",
		"jc_sc_channel_transmit", "i64", "i64")
	inst(chanOwner, "transmit", "(Ljava/nio/ByteBuffer;Ljava/nio/ByteBuffer;)I",
		"jc_sc_channel_transmit_buffers", "i32", "i64", "i64")
	inst(chanOwner, "close", "()V", "jc_sc_channel_close", "void")

	atr := "javax/smartcardio/ATR"
	inst(atr, "<init>", "([B)V", "jc_sc_atr_init", "void", "i64")
	inst(atr, "getBytes", "()[B", "jc_sc_atr_getBytes", "i64")
	inst(atr, "getHistoricalBytes", "()[B", "jc_sc_atr_getHistoricalBytes", "i64")
	inst(atr, "toString", "()Ljava/lang/String;", "jc_sc_atr_toString", "i64")
	inst(atr, "equals", "(Ljava/lang/Object;)Z", "jc_sc_atr_equals", "i32", "i64")
	inst(atr, "hashCode", "()I", "jc_sc_atr_hashCode", "i32")

	cmd := "javax/smartcardio/CommandAPDU"
	inst(cmd, "<init>", "([B)V", "jc_sc_cmd_init_bytes", "void", "i64")
	inst(cmd, "<init>", "([BII)V", "jc_sc_cmd_init_bytes_range", "void", "i64", "i32", "i32")
	inst(cmd, "<init>", "(Ljava/nio/ByteBuffer;)V", "jc_sc_cmd_init_buffer", "void", "i64")
	inst(cmd, "<init>", "(IIII)V", "jc_sc_cmd_init_int0", "void", "i32", "i32", "i32", "i32")
	inst(cmd, "<init>", "(IIIII)V", "jc_sc_cmd_init_int_ne", "void", "i32", "i32", "i32", "i32", "i32")
	inst(cmd, "<init>", "(IIII[B)V", "jc_sc_cmd_init_int_data", "void", "i32", "i32", "i32", "i32", "i64")
	inst(cmd, "<init>", "(IIII[BII)V", "jc_sc_cmd_init_int_data_range", "void",
		"i32", "i32", "i32", "i32", "i64", "i32", "i32")
	inst(cmd, "<init>", "(IIII[BI)V", "jc_sc_cmd_init_int_data_ne", "void",
		"i32", "i32", "i32", "i32", "i64", "i32")
	inst(cmd, "<init>", "(IIII[BIII)V", "jc_sc_cmd_init_full", "void",
		"i32", "i32", "i32", "i32", "i64", "i32", "i32", "i32")
	inst(cmd, "getCLA", "()I", "jc_sc_cmd_getCLA", "i32")
	inst(cmd, "getINS", "()I", "jc_sc_cmd_getINS", "i32")
	inst(cmd, "getP1", "()I", "jc_sc_cmd_getP1", "i32")
	inst(cmd, "getP2", "()I", "jc_sc_cmd_getP2", "i32")
	inst(cmd, "getNc", "()I", "jc_sc_cmd_getNc", "i32")
	inst(cmd, "getNe", "()I", "jc_sc_cmd_getNe", "i32")
	inst(cmd, "getData", "()[B", "jc_sc_cmd_getData", "i64")
	inst(cmd, "getBytes", "()[B", "jc_sc_cmd_getBytes", "i64")
	inst(cmd, "toString", "()Ljava/lang/String;", "jc_sc_cmd_toString", "i64")
	inst(cmd, "equals", "(Ljava/lang/Object;)Z", "jc_sc_cmd_equals", "i32", "i64")
	inst(cmd, "hashCode", "()I", "jc_sc_cmd_hashCode", "i32")

	rsp := "javax/smartcardio/ResponseAPDU"
	inst(rsp, "<init>", "([B)V", "jc_sc_rsp_init", "void", "i64")
	inst(rsp, "getNr", "()I", "jc_sc_rsp_getNr", "i32")
	inst(rsp, "getData", "()[B", "jc_sc_rsp_getData", "i64")
	inst(rsp, "getSW1", "()I", "jc_sc_rsp_getSW1", "i32")
	inst(rsp, "getSW2", "()I", "jc_sc_rsp_getSW2", "i32")
	inst(rsp, "getSW", "()I", "jc_sc_rsp_getSW", "i32")
	inst(rsp, "getBytes", "()[B", "jc_sc_rsp_getBytes", "i64")
	inst(rsp, "toString", "()Ljava/lang/String;", "jc_sc_rsp_toString", "i64")
	inst(rsp, "equals", "(Ljava/lang/Object;)Z", "jc_sc_rsp_equals", "i32", "i64")
	inst(rsp, "hashCode", "()I", "jc_sc_rsp_hashCode", "i32")

	ce := "javax/smartcardio/CardException"
	inst(ce, "<init>", "(Ljava/lang/String;)V", "jc_sc_exc_init_msg", "void", "i64")
	inst(ce, "<init>", "(Ljava/lang/Throwable;)V", "jc_sc_exc_init_cause", "void", "i64")
	inst(ce, "<init>", "(Ljava/lang/String;Ljava/lang/Throwable;)V", "jc_sc_exc_init_msg_cause", "void", "i64", "i64")
	cnp := "javax/smartcardio/CardNotPresentException"
	inst(cnp, "<init>", "(Ljava/lang/String;)V", "jc_sc_exc_init_msg", "void", "i64")
	inst(cnp, "<init>", "(Ljava/lang/Throwable;)V", "jc_sc_exc_init_cause", "void", "i64")
	inst(cnp, "<init>", "(Ljava/lang/String;Ljava/lang/Throwable;)V", "jc_sc_exc_init_msg_cause", "void", "i64", "i64")

	perm := "javax/smartcardio/CardPermission"
	inst(perm, "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_sc_perm_init", "void", "i64", "i64")
	inst(perm, "getActions", "()Ljava/lang/String;", "jc_sc_perm_getActions", "i64")
	inst(perm, "implies", "(Ljava/security/Permission;)Z", "jc_sc_perm_implies", "i32", "i64")
	inst(perm, "equals", "(Ljava/lang/Object;)Z", "jc_sc_perm_equals", "i32", "i64")
	inst(perm, "hashCode", "()I", "jc_sc_perm_hashCode", "i32")
	inst(perm, "toString", "()Ljava/lang/String;", "jc_sc_perm_toString", "i64")
}
