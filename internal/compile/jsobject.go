package compile

// jdk.jsobject (netscape.javascript.JSObject/JSException) bridge surface.
// Native dispatch lives in runtime/jc_jsobject.c.

var jsobjectReq = []string{
	"netscape/javascript/JSObject", "netscape/javascript/JSException",
	"java/lang/Object", "java/lang/String", "java/lang/Throwable", "java/lang/Exception",
	"java/lang/RuntimeException", "java/lang/NullPointerException",
	"java/lang/IllegalArgumentException", "java/lang/UnsupportedOperationException",
	"[Ljava/lang/Object;",
}

func init() {
	for name, def := range map[string]builtinDef{
		"netscape/javascript/JSObject": {
			Name: "netscape/javascript/JSObject", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "()V"},
				{"call", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/lang/Object;"},
				{"eval", "(Ljava/lang/String;)Ljava/lang/Object;"},
				{"getMember", "(Ljava/lang/String;)Ljava/lang/Object;"},
				{"setMember", "(Ljava/lang/String;Ljava/lang/Object;)V"},
				{"removeMember", "(Ljava/lang/String;)V"},
				{"getSlot", "(I)Ljava/lang/Object;"},
				{"setSlot", "(ILjava/lang/Object;)V"},
			},
		},
		"netscape/javascript/JSException": {
			Name: "netscape/javascript/JSException", Super: "java/lang/RuntimeException", Size: 24,
			Methods: [][2]string{
				{"<init>", "()V"}, {"<init>", "(Ljava/lang/String;)V"},
				{"<init>", "(Ljava/lang/Throwable;)V"},
			},
		},
	} {
		builtinDefs[name] = def
	}
	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if len(in.Requires) == 0 {
			in.Requires = jsobjectReq
		}
		registerRuntimeDecl(in)
		intrinsics[intKey(owner, name, desc)] = in
	}
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true})
	}
	obj := "netscape/javascript/JSObject"
	inst(obj, "<init>", "()V", "jc_jsobject_noop", "void")
	inst(obj, "call", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/lang/Object;", "jc_jsobject_call", "i64", "i64", "i64")
	inst(obj, "eval", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_jsobject_eval", "i64", "i64")
	inst(obj, "getMember", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_jsobject_getMember", "i64", "i64")
	inst(obj, "setMember", "(Ljava/lang/String;Ljava/lang/Object;)V", "jc_jsobject_setMember", "void", "i64", "i64")
	inst(obj, "removeMember", "(Ljava/lang/String;)V", "jc_jsobject_removeMember", "void", "i64")
	inst(obj, "getSlot", "(I)Ljava/lang/Object;", "jc_jsobject_getSlot", "i64", "i32")
	inst(obj, "setSlot", "(ILjava/lang/Object;)V", "jc_jsobject_setSlot", "void", "i32", "i64")

	ex := "netscape/javascript/JSException"
	inst(ex, "<init>", "()V", "jc_jsobject_exc_init0", "void")
	inst(ex, "<init>", "(Ljava/lang/String;)V", "jc_jsobject_exc_init", "void", "i64")
	inst(ex, "<init>", "(Ljava/lang/Throwable;)V", "jc_jsobject_exc_init_cause", "void", "i64")
}
