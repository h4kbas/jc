package compile

// java.lang.instrument: Instrumentation, ClassFileTransformer and
// ClassDefinition backed by runtime/jc_instrument.c. Agents attach via
// -javaagent and can transform runtime-defined bytecode.

// AgentConfig describes one -javaagent startup agent selected at build time.
type AgentConfig struct {
	Class                      string
	Options                    string
	HasOptions                 bool
	PremainSym                 string
	PremainUsesInstrumentation bool
}

var instrumentReq = []string{
	"java/lang/Object", "java/lang/String", "java/lang/Class", "java/lang/ClassLoader",
	"java/lang/Module", "java/lang/Throwable", "java/lang/Exception",
	"java/lang/RuntimeException", "java/lang/IllegalArgumentException",
	"java/lang/IllegalStateException", "java/lang/UnsupportedOperationException",
	"java/lang/ClassFormatError", "java/lang/NoClassDefFoundError",
	"java/lang/instrument/Instrumentation", "java/lang/instrument/ClassFileTransformer",
	"java/lang/instrument/ClassDefinition",
	"java/lang/instrument/IllegalClassFormatException",
	"java/lang/instrument/UnmodifiableClassException",
	"java/lang/instrument/UnmodifiableModuleException",
	"sun/instrument/InstrumentationImpl",
	"java/util/Set", "java/util/Map", "java/util/List", "java/util/jar/JarFile",
	"java/net/URL", "[Ljava/net/URL;", "[Ljava/lang/Class;",
	"[Ljava/lang/instrument/ClassDefinition;", "[B",
	"java/security/ProtectionDomain",
}

func init() {
	for name, def := range map[string]builtinDef{
		"java/lang/instrument/Instrumentation": {
			Name: "java/lang/instrument/Instrumentation", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{
				{"addTransformer", "(Ljava/lang/instrument/ClassFileTransformer;Z)V"},
				{"addTransformer", "(Ljava/lang/instrument/ClassFileTransformer;)V"},
				{"removeTransformer", "(Ljava/lang/instrument/ClassFileTransformer;)Z"},
				{"isRetransformClassesSupported", "()Z"},
				{"retransformClasses", "([Ljava/lang/Class;)V"},
				{"isRedefineClassesSupported", "()Z"},
				{"redefineClasses", "([Ljava/lang/instrument/ClassDefinition;)V"},
				{"isModifiableClass", "(Ljava/lang/Class;)Z"},
				{"getAllLoadedClasses", "()[Ljava/lang/Class;"},
				{"getInitiatedClasses", "(Ljava/lang/ClassLoader;)[Ljava/lang/Class;"},
				{"getObjectSize", "(Ljava/lang/Object;)J"},
				{"appendToBootstrapClassLoaderSearch", "(Ljava/util/jar/JarFile;)V"},
				{"appendToSystemClassLoaderSearch", "(Ljava/util/jar/JarFile;)V"},
				{"isNativeMethodPrefixSupported", "()Z"},
				{"setNativeMethodPrefix", "(Ljava/lang/instrument/ClassFileTransformer;Ljava/lang/String;)V"},
				{"redefineModule", "(Ljava/lang/Module;Ljava/util/Set;Ljava/util/Map;Ljava/util/Map;Ljava/util/Set;Ljava/util/Map;)V"},
				{"isModifiableModule", "(Ljava/lang/Module;)Z"},
			},
		},
		"java/lang/instrument/ClassFileTransformer": {
			Name: "java/lang/instrument/ClassFileTransformer", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{
				{"transform", "(Ljava/lang/ClassLoader;Ljava/lang/String;Ljava/lang/Class;Ljava/security/ProtectionDomain;[B)[B"},
				{"transform", "(Ljava/lang/Module;Ljava/lang/ClassLoader;Ljava/lang/String;Ljava/lang/Class;Ljava/security/ProtectionDomain;[B)[B"},
			},
		},
		"java/lang/instrument/ClassDefinition": {
			Name: "java/lang/instrument/ClassDefinition", Super: "java/lang/Object", Size: 24,
		},
		"java/lang/instrument/IllegalClassFormatException": {
			Name: "java/lang/instrument/IllegalClassFormatException", Super: "java/lang/Exception", Size: 24,
		},
		"java/lang/instrument/UnmodifiableClassException": {
			Name: "java/lang/instrument/UnmodifiableClassException", Super: "java/lang/Exception", Size: 24,
		},
		"java/lang/instrument/UnmodifiableModuleException": {
			Name: "java/lang/instrument/UnmodifiableModuleException", Super: "java/lang/RuntimeException", Size: 24,
		},
		"sun/instrument/InstrumentationImpl": {
			Name: "sun/instrument/InstrumentationImpl", Super: "java/lang/Object", Size: 8,
		},
	} {
		builtinDefs[name] = def
	}
	builtinIfaces["sun/instrument/InstrumentationImpl"] = []string{"java/lang/instrument/Instrumentation"}

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if len(in.Requires) == 0 {
			in.Requires = instrumentReq
		}
		registerRuntimeDecl(in)
		intrinsics[intKey(owner, name, desc)] = in
	}
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		p := append([]string{"i64"}, params...)
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: p, Instance: true})
	}
	// Instrumentation methods resolve directly on the interface and its
	// runtime implementation.
	instrOwners := []string{"java/lang/instrument/Instrumentation", "sun/instrument/InstrumentationImpl"}
	for _, owner := range instrOwners {
		inst(owner, "addTransformer", "(Ljava/lang/instrument/ClassFileTransformer;Z)V", "jc_instrument_add_transformer", "void", "i64", "i32")
		inst(owner, "addTransformer", "(Ljava/lang/instrument/ClassFileTransformer;)V", "jc_instrument_add_transformer1", "void", "i64")
		inst(owner, "removeTransformer", "(Ljava/lang/instrument/ClassFileTransformer;)Z", "jc_instrument_remove_transformer", "i32", "i64")
		inst(owner, "isRetransformClassesSupported", "()Z", "jc_instrument_is_retransform_supported", "i32")
		inst(owner, "retransformClasses", "([Ljava/lang/Class;)V", "jc_instrument_retransform_classes", "void", "i64")
		inst(owner, "isRedefineClassesSupported", "()Z", "jc_instrument_is_redefine_supported", "i32")
		inst(owner, "redefineClasses", "([Ljava/lang/instrument/ClassDefinition;)V", "jc_instrument_redefine_classes", "void", "i64")
		inst(owner, "isModifiableClass", "(Ljava/lang/Class;)Z", "jc_instrument_is_modifiable_class", "i32", "i64")
		inst(owner, "getAllLoadedClasses", "()[Ljava/lang/Class;", "jc_instrument_get_all_loaded_classes", "i64")
		inst(owner, "getInitiatedClasses", "(Ljava/lang/ClassLoader;)[Ljava/lang/Class;", "jc_instrument_get_initiated_classes", "i64", "i64")
		inst(owner, "getObjectSize", "(Ljava/lang/Object;)J", "jc_instrument_get_object_size", "i64", "i64")
		inst(owner, "appendToBootstrapClassLoaderSearch", "(Ljava/util/jar/JarFile;)V", "jc_instrument_append_bootstrap_search", "void", "i64")
		inst(owner, "appendToSystemClassLoaderSearch", "(Ljava/util/jar/JarFile;)V", "jc_instrument_append_system_search", "void", "i64")
		inst(owner, "isNativeMethodPrefixSupported", "()Z", "jc_instrument_is_native_prefix_supported", "i32")
		inst(owner, "setNativeMethodPrefix", "(Ljava/lang/instrument/ClassFileTransformer;Ljava/lang/String;)V", "jc_instrument_set_native_prefix", "void", "i64", "i64")
		inst(owner, "redefineModule", "(Ljava/lang/Module;Ljava/util/Set;Ljava/util/Map;Ljava/util/Map;Ljava/util/Set;Ljava/util/Map;)V", "jc_instrument_redefine_module", "void", "i64", "i64", "i64", "i64", "i64", "i64")
		inst(owner, "isModifiableModule", "(Ljava/lang/Module;)Z", "jc_instrument_is_modifiable_module", "i32", "i64")
	}
	inst("sun/instrument/InstrumentationImpl", "<init>", "()V", "", "void")

	// ClassDefinition
	cd := "java/lang/instrument/ClassDefinition"
	inst(cd, "<init>", "(Ljava/lang/Class;[B)V", "jc_instrument_cdef_init", "void", "i64", "i64")
	inst(cd, "getDefinitionClass", "()Ljava/lang/Class;", "jc_instrument_cdef_class", "i64")
	inst(cd, "getDefinitionClassFile", "()[B", "jc_instrument_cdef_bytes", "i64")

	// Instrument exceptions.
	for _, ex := range []string{
		"java/lang/instrument/IllegalClassFormatException",
		"java/lang/instrument/UnmodifiableClassException",
		"java/lang/instrument/UnmodifiableModuleException",
	} {
		add(ex, "<init>", "()V", &Intrinsic{Sym: "jc_throwable_init", Ret: "void",
			Params: []string{"i64"}, Instance: true, Extra: []string{"i64 0"}, Requires: instrumentReq})
		inst(ex, "<init>", "(Ljava/lang/String;)V", "jc_throwable_init", "void", "i64")
	}

	addExtraRuntimeDecl("jc_instrument_create", "i64")
}
