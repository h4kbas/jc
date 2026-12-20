package compile

// java.scripting (javax.script) runtime surface. The native implementation
// lives in runtime/jc_scripting.c.

var scriptingReq = []string{
	"javax/script/ScriptEngineManager", "javax/script/ScriptEngineFactory",
	"javax/script/ScriptEngine", "javax/script/ScriptContext",
	"javax/script/SimpleScriptContext", "javax/script/Bindings",
	"javax/script/SimpleBindings", "javax/script/ScriptException",
	"javax/script/AbstractScriptEngine", "javax/script/CompiledScript",
	"javax/script/Compilable", "javax/script/Invocable",
	"java/lang/Object", "java/lang/Class", "java/lang/String", "java/lang/Integer",
	"java/lang/reflect/Method", "java/lang/reflect/Constructor", "java/lang/reflect/Field",
	"java/lang/Boolean", "java/lang/Throwable", "java/lang/Exception",
	"java/lang/RuntimeException", "java/lang/IllegalArgumentException",
	"java/lang/NullPointerException", "java/lang/UnsupportedOperationException",
	"java/lang/ClassCastException", "java/lang/Number",
	"java/util/List", "java/util/ArrayList", "java/util/Map", "java/util/HashMap",
	"java/util/LinkedHashMap", "java/util/Set", "java/util/Collection",
	"java/util/Iterator", "java/util/ServiceLoader", "java/io/Reader", "java/io/StringReader",
	"java/io/Writer", "java/io/StringWriter", "java/io/PrintWriter",
	"java/io/InputStreamReader", "java/io/InputStream", "[Ljava/lang/Object;",
	"[Ljava/lang/String;",
}

func init() {
	for name, def := range map[string]builtinDef{
		"javax/script/ScriptEngine": {
			Name: "javax/script/ScriptEngine", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"eval", "(Ljava/lang/String;Ljavax/script/ScriptContext;)Ljava/lang/Object;"},
				{"eval", "(Ljava/io/Reader;Ljavax/script/ScriptContext;)Ljava/lang/Object;"},
				{"eval", "(Ljava/lang/String;)Ljava/lang/Object;"},
				{"eval", "(Ljava/io/Reader;)Ljava/lang/Object;"},
				{"eval", "(Ljava/lang/String;Ljavax/script/Bindings;)Ljava/lang/Object;"},
				{"eval", "(Ljava/io/Reader;Ljavax/script/Bindings;)Ljava/lang/Object;"},
				{"put", "(Ljava/lang/String;Ljava/lang/Object;)V"},
				{"get", "(Ljava/lang/String;)Ljava/lang/Object;"},
				{"getBindings", "(I)Ljavax/script/Bindings;"},
				{"setBindings", "(Ljavax/script/Bindings;I)V"},
				{"createBindings", "()Ljavax/script/Bindings;"},
				{"getContext", "()Ljavax/script/ScriptContext;"},
				{"setContext", "(Ljavax/script/ScriptContext;)V"},
				{"getFactory", "()Ljavax/script/ScriptEngineFactory;"},
			},
		},
		"javax/script/ScriptEngineFactory": {
			Name: "javax/script/ScriptEngineFactory", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getEngineName", "()Ljava/lang/String;"},
				{"getEngineVersion", "()Ljava/lang/String;"},
				{"getExtensions", "()Ljava/util/List;"},
				{"getMimeTypes", "()Ljava/util/List;"},
				{"getNames", "()Ljava/util/List;"},
				{"getLanguageName", "()Ljava/lang/String;"},
				{"getLanguageVersion", "()Ljava/lang/String;"},
				{"getParameter", "(Ljava/lang/String;)Ljava/lang/Object;"},
				{"getMethodCallSyntax", "(Ljava/lang/String;Ljava/lang/String;[Ljava/lang/String;)Ljava/lang/String;"},
				{"getOutputStatement", "(Ljava/lang/String;)Ljava/lang/String;"},
				{"getProgram", "([Ljava/lang/String;)Ljava/lang/String;"},
				{"getScriptEngine", "()Ljavax/script/ScriptEngine;"},
			},
		},
		"javax/script/ScriptEngineManager": {
			Name: "javax/script/ScriptEngineManager", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "()V"}, {"<init>", "(Ljava/lang/ClassLoader;)V"},
				{"setBindings", "(Ljavax/script/Bindings;)V"}, {"getBindings", "()Ljavax/script/Bindings;"},
				{"put", "(Ljava/lang/String;Ljava/lang/Object;)V"}, {"get", "(Ljava/lang/String;)Ljava/lang/Object;"},
				{"getEngineByName", "(Ljava/lang/String;)Ljavax/script/ScriptEngine;"},
				{"getEngineByExtension", "(Ljava/lang/String;)Ljavax/script/ScriptEngine;"},
				{"getEngineByMimeType", "(Ljava/lang/String;)Ljavax/script/ScriptEngine;"},
				{"getEngineFactories", "()Ljava/util/List;"},
				{"registerEngineName", "(Ljava/lang/String;Ljavax/script/ScriptEngineFactory;)V"},
				{"registerEngineMimeType", "(Ljava/lang/String;Ljavax/script/ScriptEngineFactory;)V"},
				{"registerEngineExtension", "(Ljava/lang/String;Ljavax/script/ScriptEngineFactory;)V"},
			},
		},
		"javax/script/ScriptContext": {
			Name: "javax/script/ScriptContext", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"setBindings", "(Ljavax/script/Bindings;I)V"},
				{"getBindings", "(I)Ljavax/script/Bindings;"},
				{"setAttribute", "(Ljava/lang/String;Ljava/lang/Object;I)V"},
				{"getAttribute", "(Ljava/lang/String;I)Ljava/lang/Object;"},
				{"removeAttribute", "(Ljava/lang/String;I)Ljava/lang/Object;"},
				{"getAttribute", "(Ljava/lang/String;)Ljava/lang/Object;"},
				{"getAttributesScope", "(Ljava/lang/String;)I"},
				{"getWriter", "()Ljava/io/Writer;"},
				{"getErrorWriter", "()Ljava/io/Writer;"},
				{"setWriter", "(Ljava/io/Writer;)V"},
				{"setErrorWriter", "(Ljava/io/Writer;)V"},
				{"getReader", "()Ljava/io/Reader;"},
				{"setReader", "(Ljava/io/Reader;)V"},
				{"getScopes", "()Ljava/util/List;"},
			},
		},
		"javax/script/SimpleScriptContext": {
			Name: "javax/script/SimpleScriptContext", Super: "java/lang/Object", Size: 48,
			Fields: map[string]int{
				"writerLjava/io/Writer;":             8,
				"errorWriterLjava/io/Writer;":        16,
				"readerLjava/io/Reader;":             24,
				"engineScopeLjavax/script/Bindings;": 32,
				"globalScopeLjavax/script/Bindings;": 40,
			},
			Methods: [][2]string{
				{"<init>", "()V"},
				{"setBindings", "(Ljavax/script/Bindings;I)V"},
				{"getBindings", "(I)Ljavax/script/Bindings;"},
				{"setAttribute", "(Ljava/lang/String;Ljava/lang/Object;I)V"},
				{"getAttribute", "(Ljava/lang/String;I)Ljava/lang/Object;"},
				{"removeAttribute", "(Ljava/lang/String;I)Ljava/lang/Object;"},
				{"getAttribute", "(Ljava/lang/String;)Ljava/lang/Object;"},
				{"getAttributesScope", "(Ljava/lang/String;)I"},
				{"getWriter", "()Ljava/io/Writer;"},
				{"getErrorWriter", "()Ljava/io/Writer;"},
				{"setWriter", "(Ljava/io/Writer;)V"},
				{"setErrorWriter", "(Ljava/io/Writer;)V"},
				{"getReader", "()Ljava/io/Reader;"},
				{"setReader", "(Ljava/io/Reader;)V"},
				{"getScopes", "()Ljava/util/List;"},
			},
		},
		"javax/script/Bindings": {
			Name: "javax/script/Bindings", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"put", "(Ljava/lang/String;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"putAll", "(Ljava/util/Map;)V"},
				{"containsKey", "(Ljava/lang/Object;)Z"},
				{"containsValue", "(Ljava/lang/Object;)Z"},
				{"entrySet", "()Ljava/util/Set;"},
				{"get", "(Ljava/lang/Object;)Ljava/lang/Object;"},
				{"isEmpty", "()Z"},
				{"keySet", "()Ljava/util/Set;"},
				{"remove", "(Ljava/lang/Object;)Ljava/lang/Object;"},
				{"size", "()I"},
				{"values", "()Ljava/util/Collection;"},
				{"clear", "()V"},
			},
		},
		"javax/script/SimpleBindings": {
			Name: "javax/script/SimpleBindings", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "()V"}, {"<init>", "(Ljava/util/Map;)V"},
				{"put", "(Ljava/lang/String;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"putAll", "(Ljava/util/Map;)V"}, {"clear", "()V"},
				{"containsKey", "(Ljava/lang/Object;)Z"}, {"containsValue", "(Ljava/lang/Object;)Z"},
				{"entrySet", "()Ljava/util/Set;"}, {"get", "(Ljava/lang/Object;)Ljava/lang/Object;"},
				{"isEmpty", "()Z"}, {"keySet", "()Ljava/util/Set;"},
				{"remove", "(Ljava/lang/Object;)Ljava/lang/Object;"}, {"size", "()I"},
				{"values", "()Ljava/util/Collection;"},
			},
		},
		"javax/script/ScriptException": {
			Name: "javax/script/ScriptException", Super: "java/lang/Exception", Size: 56,
			Fields: map[string]int{
				"fileNameLjava/lang/String;": 40,
			},
			Methods: [][2]string{
				{"<init>", "(Ljava/lang/String;)V"},
				{"<init>", "(Ljava/lang/Exception;)V"},
				{"<init>", "(Ljava/lang/String;Ljava/lang/String;I)V"},
				{"<init>", "(Ljava/lang/String;Ljava/lang/String;II)V"},
				{"getMessage", "()Ljava/lang/String;"},
				{"getLineNumber", "()I"}, {"getColumnNumber", "()I"},
				{"getFileName", "()Ljava/lang/String;"},
			},
		},
		"javax/script/AbstractScriptEngine": {
			Name: "javax/script/AbstractScriptEngine", Super: "java/lang/Object", Size: 16,
			Fields: map[string]int{
				"contextLjavax/script/ScriptContext;": 8,
			},
			Methods: [][2]string{
				{"<init>", "()V"}, {"<init>", "(Ljavax/script/Bindings;)V"},
				{"setContext", "(Ljavax/script/ScriptContext;)V"},
				{"getContext", "()Ljavax/script/ScriptContext;"},
				{"getBindings", "(I)Ljavax/script/Bindings;"},
				{"setBindings", "(Ljavax/script/Bindings;I)V"},
				{"put", "(Ljava/lang/String;Ljava/lang/Object;)V"},
				{"get", "(Ljava/lang/String;)Ljava/lang/Object;"},
				{"eval", "(Ljava/io/Reader;Ljavax/script/Bindings;)Ljava/lang/Object;"},
				{"eval", "(Ljava/lang/String;Ljavax/script/Bindings;)Ljava/lang/Object;"},
				{"eval", "(Ljava/io/Reader;)Ljava/lang/Object;"},
				{"eval", "(Ljava/lang/String;)Ljava/lang/Object;"},
				{"getScriptContext", "(Ljavax/script/Bindings;)Ljavax/script/ScriptContext;"},
				{"eval", "(Ljava/lang/String;Ljavax/script/ScriptContext;)Ljava/lang/Object;"},
				{"eval", "(Ljava/io/Reader;Ljavax/script/ScriptContext;)Ljava/lang/Object;"},
				{"createBindings", "()Ljavax/script/Bindings;"},
				{"getFactory", "()Ljavax/script/ScriptEngineFactory;"},
			},
		},
		"javax/script/CompiledScript": {
			Name: "javax/script/CompiledScript", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "()V"},
				{"eval", "(Ljavax/script/ScriptContext;)Ljava/lang/Object;"},
				{"eval", "(Ljavax/script/Bindings;)Ljava/lang/Object;"},
				{"eval", "()Ljava/lang/Object;"},
				{"getEngine", "()Ljavax/script/ScriptEngine;"},
			},
		},
		"javax/script/Compilable": {
			Name: "javax/script/Compilable", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"compile", "(Ljava/lang/String;)Ljavax/script/CompiledScript;"},
				{"compile", "(Ljava/io/Reader;)Ljavax/script/CompiledScript;"},
			},
		},
		"javax/script/Invocable": {
			Name: "javax/script/Invocable", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"invokeMethod", "(Ljava/lang/Object;Ljava/lang/String;[Ljava/lang/Object;)Ljava/lang/Object;"},
				{"invokeFunction", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/lang/Object;"},
				{"getInterface", "(Ljava/lang/Class;)Ljava/lang/Object;"},
				{"getInterface", "(Ljava/lang/Object;Ljava/lang/Class;)Ljava/lang/Object;"},
			},
		},
	} {
		builtinDefs[name] = def
	}
	builtinIfaces["javax/script/ScriptEngine"] = []string{}
	builtinIfaces["javax/script/ScriptEngineFactory"] = []string{}
	builtinIfaces["javax/script/ScriptContext"] = []string{}
	builtinIfaces["javax/script/Bindings"] = []string{"java/util/Map"}
	builtinIfaces["javax/script/SimpleBindings"] = []string{"javax/script/Bindings", "java/util/Map"}
	builtinIfaces["javax/script/SimpleScriptContext"] = []string{"javax/script/ScriptContext"}
	builtinIfaces["javax/script/AbstractScriptEngine"] = []string{"javax/script/ScriptEngine"}
	builtinIfaces["javax/script/Compilable"] = []string{}
	builtinIfaces["javax/script/Invocable"] = []string{}

	for i, s := range []string{
		"javax.script.argv", "javax.script.filename", "javax.script.engine",
		"javax.script.engine_version", "javax.script.name", "javax.script.language",
		"javax.script.language_version",
	} {
		_ = s
		_ = i
	}
	staticKinds["javax/script/ScriptEngine.ARGV"] = "script_str_0"
	staticKinds["javax/script/ScriptEngine.FILENAME"] = "script_str_1"
	staticKinds["javax/script/ScriptEngine.ENGINE"] = "script_str_2"
	staticKinds["javax/script/ScriptEngine.ENGINE_VERSION"] = "script_str_3"
	staticKinds["javax/script/ScriptEngine.NAME"] = "script_str_4"
	staticKinds["javax/script/ScriptEngine.LANGUAGE"] = "script_str_5"
	staticKinds["javax/script/ScriptEngine.LANGUAGE_VERSION"] = "script_str_6"
	staticKinds["javax/script/ScriptContext.ENGINE_SCOPE"] = "lit_100"
	staticKinds["javax/script/ScriptContext.GLOBAL_SCOPE"] = "lit_200"

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if len(in.Requires) == 0 {
			in.Requires = scriptingReq
		}
		registerRuntimeDecl(in)
		intrinsics[intKey(owner, name, desc)] = in
	}
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true})
	}

	// ScriptEngineManager.
	mgr := "javax/script/ScriptEngineManager"
	inst(mgr, "<init>", "()V", "jc_script_manager_init0", "void")
	inst(mgr, "<init>", "(Ljava/lang/ClassLoader;)V", "jc_script_manager_init", "void", "i64")
	add(mgr, "setBindings", "(Ljavax/script/Bindings;)V", &Intrinsic{Sym: "jc_script_manager_setBindings", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	inst(mgr, "getBindings", "()Ljavax/script/Bindings;", "jc_script_manager_getBindings", "i64")
	inst(mgr, "put", "(Ljava/lang/String;Ljava/lang/Object;)V", "jc_script_manager_put", "void", "i64", "i64")
	inst(mgr, "get", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_script_manager_get", "i64", "i64")
	inst(mgr, "getEngineByName", "(Ljava/lang/String;)Ljavax/script/ScriptEngine;", "jc_script_manager_getEngineByName", "i64", "i64")
	inst(mgr, "getEngineByExtension", "(Ljava/lang/String;)Ljavax/script/ScriptEngine;", "jc_script_manager_getEngineByExtension", "i64", "i64")
	inst(mgr, "getEngineByMimeType", "(Ljava/lang/String;)Ljavax/script/ScriptEngine;", "jc_script_manager_getEngineByMimeType", "i64", "i64")
	inst(mgr, "getEngineFactories", "()Ljava/util/List;", "jc_script_manager_getEngineFactories", "i64")
	inst(mgr, "registerEngineName", "(Ljava/lang/String;Ljavax/script/ScriptEngineFactory;)V", "jc_script_manager_registerEngineName", "void", "i64", "i64")
	inst(mgr, "registerEngineMimeType", "(Ljava/lang/String;Ljavax/script/ScriptEngineFactory;)V", "jc_script_manager_registerEngineMimeType", "void", "i64", "i64")
	inst(mgr, "registerEngineExtension", "(Ljava/lang/String;Ljavax/script/ScriptEngineFactory;)V", "jc_script_manager_registerEngineExtension", "void", "i64", "i64")

	// ScriptEngine interface: dispatch to provider overrides, with JDK default
	// behavior for AbstractScriptEngine-style implementations.
	se := "javax/script/ScriptEngine"
	inst(se, "eval", "(Ljava/lang/String;Ljavax/script/ScriptContext;)Ljava/lang/Object;", "jc_script_engine_eval_str_ctx", "i64", "i64", "i64")
	inst(se, "eval", "(Ljava/io/Reader;Ljavax/script/ScriptContext;)Ljava/lang/Object;", "jc_script_engine_eval_reader_ctx", "i64", "i64", "i64")
	inst(se, "eval", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_script_engine_eval_str", "i64", "i64")
	inst(se, "eval", "(Ljava/io/Reader;)Ljava/lang/Object;", "jc_script_engine_eval_reader", "i64", "i64")
	inst(se, "eval", "(Ljava/lang/String;Ljavax/script/Bindings;)Ljava/lang/Object;", "jc_script_engine_eval_str_bindings", "i64", "i64", "i64")
	inst(se, "eval", "(Ljava/io/Reader;Ljavax/script/Bindings;)Ljava/lang/Object;", "jc_script_engine_eval_reader_bindings", "i64", "i64", "i64")
	inst(se, "put", "(Ljava/lang/String;Ljava/lang/Object;)V", "jc_script_engine_put", "void", "i64", "i64")
	inst(se, "get", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_script_engine_get", "i64", "i64")
	inst(se, "getBindings", "(I)Ljavax/script/Bindings;", "jc_script_engine_getBindings", "i64", "i32")
	inst(se, "setBindings", "(Ljavax/script/Bindings;I)V", "jc_script_engine_setBindings", "void", "i64", "i32")
	inst(se, "createBindings", "()Ljavax/script/Bindings;", "jc_script_engine_createBindings", "i64")
	inst(se, "getContext", "()Ljavax/script/ScriptContext;", "jc_script_engine_getContext", "i64")
	inst(se, "setContext", "(Ljavax/script/ScriptContext;)V", "jc_script_engine_setContext", "void", "i64")
	inst(se, "getFactory", "()Ljavax/script/ScriptEngineFactory;", "jc_script_engine_getFactory", "i64")

	// AbstractScriptEngine shares the same dispatch helpers but has a concrete
	// default implementation for the convenience evaluators.
	ase := "javax/script/AbstractScriptEngine"
	inst(ase, "<init>", "()V", "jc_script_ase_init", "void")
	inst(ase, "<init>", "(Ljavax/script/Bindings;)V", "jc_script_ase_init_b", "void", "i64")
	inst(ase, "setContext", "(Ljavax/script/ScriptContext;)V", "jc_script_engine_setContext", "void", "i64")
	inst(ase, "getContext", "()Ljavax/script/ScriptContext;", "jc_script_engine_getContext", "i64")
	inst(ase, "getBindings", "(I)Ljavax/script/Bindings;", "jc_script_engine_getBindings", "i64", "i32")
	inst(ase, "setBindings", "(Ljavax/script/Bindings;I)V", "jc_script_engine_setBindings", "void", "i64", "i32")
	inst(ase, "put", "(Ljava/lang/String;Ljava/lang/Object;)V", "jc_script_engine_put", "void", "i64", "i64")
	inst(ase, "get", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_script_engine_get", "i64", "i64")
	inst(ase, "eval", "(Ljava/io/Reader;Ljavax/script/Bindings;)Ljava/lang/Object;", "jc_script_engine_eval_reader_bindings", "i64", "i64", "i64")
	inst(ase, "eval", "(Ljava/lang/String;Ljavax/script/Bindings;)Ljava/lang/Object;", "jc_script_engine_eval_str_bindings", "i64", "i64", "i64")
	inst(ase, "eval", "(Ljava/io/Reader;)Ljava/lang/Object;", "jc_script_engine_eval_reader", "i64", "i64")
	inst(ase, "eval", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_script_engine_eval_str", "i64", "i64")
	inst(ase, "eval", "(Ljava/lang/String;Ljavax/script/ScriptContext;)Ljava/lang/Object;", "jc_script_engine_eval_str_ctx", "i64", "i64", "i64")
	inst(ase, "eval", "(Ljava/io/Reader;Ljavax/script/ScriptContext;)Ljava/lang/Object;", "jc_script_engine_eval_reader_ctx", "i64", "i64", "i64")
	inst(ase, "getScriptContext", "(Ljavax/script/Bindings;)Ljavax/script/ScriptContext;", "jc_script_ase_getScriptContext", "i64", "i64")
	inst(ase, "createBindings", "()Ljavax/script/Bindings;", "jc_script_engine_createBindings", "i64")
	inst(ase, "getFactory", "()Ljavax/script/ScriptEngineFactory;", "jc_script_engine_getFactory", "i64")

	// ScriptContext / SimpleScriptContext.
	sc := "javax/script/ScriptContext"
	inst(sc, "setBindings", "(Ljavax/script/Bindings;I)V", "jc_script_ctx_setBindings", "void", "i64", "i32")
	inst(sc, "getBindings", "(I)Ljavax/script/Bindings;", "jc_script_ctx_getBindings", "i64", "i32")
	inst(sc, "setAttribute", "(Ljava/lang/String;Ljava/lang/Object;I)V", "jc_script_ctx_setAttribute", "void", "i64", "i64", "i32")
	inst(sc, "getAttribute", "(Ljava/lang/String;I)Ljava/lang/Object;", "jc_script_ctx_getAttribute_scope", "i64", "i64", "i32")
	inst(sc, "removeAttribute", "(Ljava/lang/String;I)Ljava/lang/Object;", "jc_script_ctx_removeAttribute", "i64", "i64", "i32")
	inst(sc, "getAttribute", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_script_ctx_getAttribute", "i64", "i64")
	inst(sc, "getAttributesScope", "(Ljava/lang/String;)I", "jc_script_ctx_getAttributesScope", "i32", "i64")
	inst(sc, "getWriter", "()Ljava/io/Writer;", "jc_script_ctx_getWriter", "i64")
	inst(sc, "getErrorWriter", "()Ljava/io/Writer;", "jc_script_ctx_getErrorWriter", "i64")
	inst(sc, "setWriter", "(Ljava/io/Writer;)V", "jc_script_ctx_setWriter", "void", "i64")
	inst(sc, "setErrorWriter", "(Ljava/io/Writer;)V", "jc_script_ctx_setErrorWriter", "void", "i64")
	inst(sc, "getReader", "()Ljava/io/Reader;", "jc_script_ctx_getReader", "i64")
	inst(sc, "setReader", "(Ljava/io/Reader;)V", "jc_script_ctx_setReader", "void", "i64")
	inst(sc, "getScopes", "()Ljava/util/List;", "jc_script_ctx_getScopes", "i64")

	ssc := "javax/script/SimpleScriptContext"
	inst(ssc, "<init>", "()V", "jc_script_ssc_init", "void")
	inst(ssc, "setBindings", "(Ljavax/script/Bindings;I)V", "jc_script_ctx_setBindings", "void", "i64", "i32")
	inst(ssc, "getBindings", "(I)Ljavax/script/Bindings;", "jc_script_ctx_getBindings", "i64", "i32")
	inst(ssc, "setAttribute", "(Ljava/lang/String;Ljava/lang/Object;I)V", "jc_script_ctx_setAttribute", "void", "i64", "i64", "i32")
	inst(ssc, "getAttribute", "(Ljava/lang/String;I)Ljava/lang/Object;", "jc_script_ctx_getAttribute_scope", "i64", "i64", "i32")
	inst(ssc, "removeAttribute", "(Ljava/lang/String;I)Ljava/lang/Object;", "jc_script_ctx_removeAttribute", "i64", "i64", "i32")
	inst(ssc, "getAttribute", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_script_ctx_getAttribute", "i64", "i64")
	inst(ssc, "getAttributesScope", "(Ljava/lang/String;)I", "jc_script_ctx_getAttributesScope", "i32", "i64")
	inst(ssc, "getWriter", "()Ljava/io/Writer;", "jc_script_ctx_getWriter", "i64")
	inst(ssc, "getErrorWriter", "()Ljava/io/Writer;", "jc_script_ctx_getErrorWriter", "i64")
	inst(ssc, "setWriter", "(Ljava/io/Writer;)V", "jc_script_ctx_setWriter", "void", "i64")
	inst(ssc, "setErrorWriter", "(Ljava/io/Writer;)V", "jc_script_ctx_setErrorWriter", "void", "i64")
	inst(ssc, "getReader", "()Ljava/io/Reader;", "jc_script_ctx_getReader", "i64")
	inst(ssc, "setReader", "(Ljava/io/Reader;)V", "jc_script_ctx_setReader", "void", "i64")
	inst(ssc, "getScopes", "()Ljava/util/List;", "jc_script_ctx_getScopes", "i64")

	// Bindings / SimpleBindings.
	bind := "javax/script/Bindings"
	inst(bind, "put", "(Ljava/lang/String;Ljava/lang/Object;)Ljava/lang/Object;", "jc_script_bindings_put", "i64", "i64", "i64")
	inst(bind, "put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_script_bindings_put_obj", "i64", "i64", "i64")
	inst(bind, "putAll", "(Ljava/util/Map;)V", "jc_script_bindings_putAll", "void", "i64")
	inst(bind, "clear", "()V", "jc_script_bindings_clear", "void")
	inst(bind, "containsKey", "(Ljava/lang/Object;)Z", "jc_script_bindings_containsKey", "i32", "i64")
	inst(bind, "containsValue", "(Ljava/lang/Object;)Z", "jc_script_bindings_containsValue", "i32", "i64")
	inst(bind, "entrySet", "()Ljava/util/Set;", "jc_script_bindings_entrySet", "i64")
	inst(bind, "get", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_script_bindings_get", "i64", "i64")
	inst(bind, "isEmpty", "()Z", "jc_script_bindings_isEmpty", "i32")
	inst(bind, "keySet", "()Ljava/util/Set;", "jc_script_bindings_keySet", "i64")
	inst(bind, "remove", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_script_bindings_remove", "i64", "i64")
	inst(bind, "size", "()I", "jc_script_bindings_size", "i32")
	inst(bind, "values", "()Ljava/util/Collection;", "jc_script_bindings_values", "i64")

	sb := "javax/script/SimpleBindings"
	inst(sb, "<init>", "()V", "jc_script_sb_init", "void")
	inst(sb, "<init>", "(Ljava/util/Map;)V", "jc_script_sb_init_map", "void", "i64")
	inst(sb, "put", "(Ljava/lang/String;Ljava/lang/Object;)Ljava/lang/Object;", "jc_script_bindings_put", "i64", "i64", "i64")
	inst(sb, "put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_script_bindings_put_obj", "i64", "i64", "i64")
	inst(sb, "putAll", "(Ljava/util/Map;)V", "jc_script_bindings_putAll", "void", "i64")
	inst(sb, "clear", "()V", "jc_script_bindings_clear", "void")
	inst(sb, "containsKey", "(Ljava/lang/Object;)Z", "jc_script_bindings_containsKey", "i32", "i64")
	inst(sb, "containsValue", "(Ljava/lang/Object;)Z", "jc_script_bindings_containsValue", "i32", "i64")
	inst(sb, "entrySet", "()Ljava/util/Set;", "jc_script_bindings_entrySet", "i64")
	inst(sb, "get", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_script_bindings_get", "i64", "i64")
	inst(sb, "isEmpty", "()Z", "jc_script_bindings_isEmpty", "i32")
	inst(sb, "keySet", "()Ljava/util/Set;", "jc_script_bindings_keySet", "i64")
	inst(sb, "remove", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_script_bindings_remove", "i64", "i64")
	inst(sb, "size", "()I", "jc_script_bindings_size", "i32")
	inst(sb, "values", "()Ljava/util/Collection;", "jc_script_bindings_values", "i64")

	// ScriptException.
	ex := "javax/script/ScriptException"
	inst(ex, "<init>", "(Ljava/lang/String;)V", "jc_script_exc_init", "void", "i64")
	add(ex, "<init>", "(Ljava/lang/Exception;)V", &Intrinsic{Sym: "jc_script_exc_init_cause", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	inst(ex, "<init>", "(Ljava/lang/String;Ljava/lang/String;I)V", "jc_script_exc_init_loc", "void", "i64", "i64", "i32")
	inst(ex, "<init>", "(Ljava/lang/String;Ljava/lang/String;II)V", "jc_script_exc_init_loc_col", "void", "i64", "i64", "i32", "i32")
	inst(ex, "getMessage", "()Ljava/lang/String;", "jc_script_exc_getMessage", "i64")
	inst(ex, "getLineNumber", "()I", "jc_script_exc_getLineNumber", "i32")
	inst(ex, "getColumnNumber", "()I", "jc_script_exc_getColumnNumber", "i32")
	inst(ex, "getFileName", "()Ljava/lang/String;", "jc_script_exc_getFileName", "i64")

	// CompiledScript defaults dispatch to the subclass.
	cs := "javax/script/CompiledScript"
	inst(cs, "<init>", "()V", "jc_script_noop", "void")
	inst(cs, "eval", "(Ljavax/script/ScriptContext;)Ljava/lang/Object;", "jc_script_compiled_eval_ctx", "i64", "i64")
	inst(cs, "eval", "(Ljavax/script/Bindings;)Ljava/lang/Object;", "jc_script_compiled_eval_bindings", "i64", "i64")
	inst(cs, "eval", "()Ljava/lang/Object;", "jc_script_compiled_eval", "i64")
	inst(cs, "getEngine", "()Ljavax/script/ScriptEngine;", "jc_script_compiled_getEngine", "i64")
	addExtraRuntimeDecl("jc_script_const_string", "i64", "i32")
	addExtraRuntimeDecl("jc_script_manager_factory_method", "i64", "i64", "i64", "i32")
	addExtraRuntimeDecl("jc_script_bindings_map", "i64", "i64")
}
