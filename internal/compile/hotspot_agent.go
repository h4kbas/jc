package compile

// jdk.hotspot.agent (Serviceability Agent) compatible surface. HotSpotAgent,
// Tool and the bundled diagnostic tools bridge to the native diagnostics in
// runtime/jc_jdktools.c and runtime/jc_diag.c.

var hsAgentReq = []string{
	"java/lang/Object", "java/lang/String", "java/lang/Class", "java/lang/Runnable",
	"java/lang/Integer", "java/lang/Long", "java/lang/Boolean", "java/lang/Throwable",
	"java/lang/Exception", "java/lang/RuntimeException", "java/lang/IllegalArgumentException",
	"java/lang/NullPointerException", "java/util/Properties", "java/io/PrintStream",
	"sun/jvm/hotspot/HotSpotAgent", "sun/jvm/hotspot/tools/Tool",
	"sun/jvm/hotspot/tools/PMap", "sun/jvm/hotspot/tools/JStack",
	"sun/jvm/hotspot/tools/HeapDumper", "sun/jvm/hotspot/debugger/DebuggerException",
	"sun/jvm/hotspot/debugger/Debugger", "sun/jvm/hotspot/debugger/JVMDebugger",
	"sun/jvm/hotspot/debugger/Address", "sun/jvm/hotspot/types/TypeDataBase",
	"sun/jvm/hotspot/types/Type", "sun/jvm/hotspot/runtime/VM",
	"sun/jvm/hotspot/utilities/Observer",
}

func init() {
	for name, def := range map[string]builtinDef{
		"sun/jvm/hotspot/debugger/Debugger": {
			Name: "sun/jvm/hotspot/debugger/Debugger", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"attach", "(I)V"}, {"attach", "(Ljava/lang/String;Ljava/lang/String;)V"},
				{"detach", "()Z"}, {"getOS", "()Ljava/lang/String;"},
				{"getCPU", "()Ljava/lang/String;"}, {"getAddressValue", "(Lsun/jvm/hotspot/debugger/Address;)J"},
			},
		},
		"sun/jvm/hotspot/debugger/JVMDebugger": {
			Name: "sun/jvm/hotspot/debugger/JVMDebugger", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"configureJavaPrimitiveTypeSizes", "(JJJJJJJJ)V"},
				{"putHeapConst", "(JJJIJI)V"},
				{"newAddress", "(J)Lsun/jvm/hotspot/debugger/Address;"},
			},
		},
		"sun/jvm/hotspot/debugger/Address": {
			Name: "sun/jvm/hotspot/debugger/Address", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"asLongValue", "()J"}, {"addOffsetTo", "(J)Lsun/jvm/hotspot/debugger/Address;"}},
		},
		"sun/jvm/hotspot/types/Type": {
			Name: "sun/jvm/hotspot/types/Type", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getName", "()Ljava/lang/String;"}, {"getSize", "()J"}},
		},
		"sun/jvm/hotspot/types/TypeDataBase": {
			Name: "sun/jvm/hotspot/types/TypeDataBase", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"lookupType", "(Ljava/lang/String;)Lsun/jvm/hotspot/types/Type;"},
				{"lookupType", "(Ljava/lang/String;Z)Lsun/jvm/hotspot/types/Type;"},
				{"lookupIntConstant", "(Ljava/lang/String;)Ljava/lang/Integer;"},
				{"lookupLongConstant", "(Ljava/lang/String;)Ljava/lang/Long;"},
				{"getAddressSize", "()J"}, {"getOopSize", "()J"},
			},
		},
		"sun/jvm/hotspot/utilities/Observer": {
			Name: "sun/jvm/hotspot/utilities/Observer", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"update", "(Ljava/lang/Object;)V"}},
		},
		"sun/jvm/hotspot/debugger/DebuggerException": {
			Name: "sun/jvm/hotspot/debugger/DebuggerException", Super: "java/lang/RuntimeException", Size: 48,
			Methods: [][2]string{{"<init>", "()V"}, {"<init>", "(Ljava/lang/String;)V"},
				{"<init>", "(Ljava/lang/String;Ljava/lang/Throwable;)V"}, {"<init>", "(Ljava/lang/Throwable;)V"}},
		},
		"sun/jvm/hotspot/HotSpotAgent": {
			Name: "sun/jvm/hotspot/HotSpotAgent", Super: "java/lang/Object", Size: 24,
			Methods: [][2]string{
				{"<init>", "()V"},
				{"getDebugger", "()Lsun/jvm/hotspot/debugger/JVMDebugger;"},
				{"getTypeDataBase", "()Lsun/jvm/hotspot/types/TypeDataBase;"},
				{"attach", "(I)V"},
				{"attach", "(Ljava/lang/String;Ljava/lang/String;)V"},
				{"attach", "(Lsun/jvm/hotspot/debugger/JVMDebugger;)V"},
				{"attach", "(Ljava/lang/String;)V"},
				{"detach", "()Z"},
				{"startServer", "(ILjava/lang/String;Ljava/lang/String;I)V"},
				{"startServer", "(ILjava/lang/String;Ljava/lang/String;)V"},
				{"startServer", "(I)V"},
				{"startServer", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;I)V"},
				{"startServer", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V"},
				{"startServer", "(Ljava/lang/String;Ljava/lang/String;)V"},
				{"shutdownServer", "()Z"},
				{"getStartupMode", "()I"},
			},
		},
		"sun/jvm/hotspot/tools/Tool": {
			Name: "sun/jvm/hotspot/tools/Tool", Super: "java/lang/Object", Size: 32,
			Methods: [][2]string{
				{"<init>", "()V"},
				{"<init>", "(Lsun/jvm/hotspot/debugger/JVMDebugger;)V"},
				{"<init>", "(Lsun/jvm/hotspot/HotSpotAgent;)V"},
				{"getName", "()Ljava/lang/String;"},
				{"needsJavaPrefix", "()Z"},
				{"setAgent", "(Lsun/jvm/hotspot/HotSpotAgent;)V"},
				{"setDebugeeType", "(I)V"},
				{"getAgent", "()Lsun/jvm/hotspot/HotSpotAgent;"},
				{"getDebugeeType", "()I"},
				{"printUsage", "()V"}, {"printFlagsUsage", "()V"}, {"usage", "()V"},
				{"execute", "([Ljava/lang/String;)V"},
				{"stop", "()V"}, {"start", "()V"},
			},
		},
		"sun/jvm/hotspot/tools/PMap": {
			Name: "sun/jvm/hotspot/tools/PMap", Super: "sun/jvm/hotspot/tools/Tool", Size: 32,
			Methods: [][2]string{
				{"<init>", "()V"},
				{"<init>", "(Lsun/jvm/hotspot/debugger/JVMDebugger;)V"},
				{"<init>", "(Lsun/jvm/hotspot/HotSpotAgent;)V"},
				{"getName", "()Ljava/lang/String;"}, {"run", "()V"},
				{"run", "(Ljava/io/PrintStream;)V"},
				{"run", "(Ljava/io/PrintStream;Lsun/jvm/hotspot/debugger/Debugger;)V"},
				{"main", "([Ljava/lang/String;)V"},
			},
		},
		"sun/jvm/hotspot/tools/JStack": {
			Name: "sun/jvm/hotspot/tools/JStack", Super: "sun/jvm/hotspot/tools/Tool", Size: 32,
			Methods: [][2]string{
				{"<init>", "(ZZ)V"}, {"<init>", "()V"},
				{"<init>", "(Lsun/jvm/hotspot/debugger/JVMDebugger;)V"},
				{"needsJavaPrefix", "()Z"}, {"getName", "()Ljava/lang/String;"},
				{"printFlagsUsage", "()V"}, {"run", "()V"},
				{"runWithArgs", "([Ljava/lang/String;)V"},
				{"main", "([Ljava/lang/String;)V"},
			},
		},
		"sun/jvm/hotspot/tools/HeapDumper": {
			Name: "sun/jvm/hotspot/tools/HeapDumper", Super: "sun/jvm/hotspot/tools/Tool", Size: 40,
			Methods: [][2]string{
				{"<init>", "()V"}, {"<init>", "(Ljava/lang/String;)V"},
				{"<init>", "(Ljava/lang/String;Lsun/jvm/hotspot/debugger/JVMDebugger;)V"},
				{"getName", "()Ljava/lang/String;"}, {"printFlagsUsage", "()V"},
				{"run", "()V"}, {"main", "([Ljava/lang/String;)V"},
				{"runWithArgs", "([Ljava/lang/String;)V"},
			},
		},
		"sun/jvm/hotspot/runtime/VM": {
			Name: "sun/jvm/hotspot/runtime/VM", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"initialize", "(Lsun/jvm/hotspot/types/TypeDataBase;Z)V"},
				{"initialize", "(Lsun/jvm/hotspot/types/TypeDataBase;Lsun/jvm/hotspot/debugger/JVMDebugger;)V"},
				{"shutdown", "()V"}, {"getVM", "()Lsun/jvm/hotspot/runtime/VM;"},
				{"getOS", "()Ljava/lang/String;"}, {"getCPU", "()Ljava/lang/String;"},
				{"getAddressSize", "()J"}, {"getOopSize", "()J"}, {"isLP64", "()Z"},
				{"getVMRelease", "()Ljava/lang/String;"},
				{"getSystemProperty", "(Ljava/lang/String;)Ljava/lang/String;"},
				{"getSystemProperties", "()Ljava/util/Properties;"},
				{"getCommandLineBooleanFlag", "(Ljava/lang/String;)Z"},
				{"isCompressedOopsEnabled", "()Z"},
				{"isCompressedKlassPointersEnabled", "()Z"},
				{"isBigEndian", "()Z"}, {"isCore", "()Z"},
				{"registerVMInitializedObserver", "(Lsun/jvm/hotspot/utilities/Observer;)V"},
				{"registerVMResumedObserver", "(Lsun/jvm/hotspot/utilities/Observer;)V"},
				{"registerVMSuspendedObserver", "(Lsun/jvm/hotspot/utilities/Observer;)V"},
			},
		},
	} {
		builtinDefs[name] = def
	}
	builtinIfaces["sun/jvm/hotspot/debugger/JVMDebugger"] = []string{"sun/jvm/hotspot/debugger/Debugger"}

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if len(in.Requires) == 0 {
			in.Requires = hsAgentReq
		}
		registerRuntimeDecl(in)
		intrinsics[intKey(owner, name, desc)] = in
	}
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: append([]string{"i64"}, params...), Instance: true})
	}
	stat := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params})
	}

	ex := "sun/jvm/hotspot/debugger/DebuggerException"
	inst(ex, "<init>", "()V", "jc_tools_ex_init0", "void")
	inst(ex, "<init>", "(Ljava/lang/String;)V", "jc_tools_ex_init", "void", "i64")
	inst(ex, "<init>", "(Ljava/lang/String;Ljava/lang/Throwable;)V", "jc_tools_ex_init_cause", "void", "i64", "i64")
	inst(ex, "<init>", "(Ljava/lang/Throwable;)V", "jc_tools_ex_init_cause_only", "void", "i64")

	ag := "sun/jvm/hotspot/HotSpotAgent"
	inst(ag, "<init>", "()V", "jc_hsa_agent_init", "void")
	inst(ag, "getDebugger", "()Lsun/jvm/hotspot/debugger/JVMDebugger;", "jc_hsa_agent_getDebugger", "i64")
	inst(ag, "getTypeDataBase", "()Lsun/jvm/hotspot/types/TypeDataBase;", "jc_hsa_agent_getTypeDataBase", "i64")
	inst(ag, "attach", "(I)V", "jc_hsa_agent_attach_pid", "void", "i32")
	inst(ag, "attach", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_hsa_agent_attach_core", "void", "i64", "i64")
	inst(ag, "attach", "(Lsun/jvm/hotspot/debugger/JVMDebugger;)V", "jc_hsa_agent_attach_debugger", "void", "i64")
	inst(ag, "attach", "(Ljava/lang/String;)V", "jc_hsa_agent_attach_str", "void", "i64")
	inst(ag, "detach", "()Z", "jc_hsa_agent_detach", "i32")
	inst(ag, "startServer", "(ILjava/lang/String;Ljava/lang/String;I)V", "jc_hsa_agent_startServer4", "void", "i32", "i64", "i64", "i32")
	inst(ag, "startServer", "(ILjava/lang/String;Ljava/lang/String;)V", "jc_hsa_agent_startServer3", "void", "i32", "i64", "i64")
	inst(ag, "startServer", "(I)V", "jc_hsa_agent_startServer1", "void", "i32")
	inst(ag, "startServer", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;I)V", "jc_hsa_agent_startServer_str", "void", "i64", "i64", "i64", "i64", "i32")
	inst(ag, "startServer", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", "jc_hsa_agent_startServer_str4", "void", "i64", "i64", "i64", "i64")
	inst(ag, "startServer", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_hsa_agent_startServer_str2", "void", "i64", "i64")
	inst(ag, "shutdownServer", "()Z", "jc_hsa_agent_shutdownServer", "i32")
	inst(ag, "getStartupMode", "()I", "jc_hsa_agent_getStartupMode", "i32")

	tool := "sun/jvm/hotspot/tools/Tool"
	inst(tool, "<init>", "()V", "jc_hsa_tool_init", "void")
	inst(tool, "<init>", "(Lsun/jvm/hotspot/debugger/JVMDebugger;)V", "jc_hsa_tool_init_debugger", "void", "i64")
	inst(tool, "<init>", "(Lsun/jvm/hotspot/HotSpotAgent;)V", "jc_hsa_tool_init_agent", "void", "i64")
	inst(tool, "getName", "()Ljava/lang/String;", "jc_hsa_tool_getName", "i64")
	inst(tool, "needsJavaPrefix", "()Z", "jc_hsa_tool_needsJavaPrefix", "i32")
	inst(tool, "setAgent", "(Lsun/jvm/hotspot/HotSpotAgent;)V", "jc_hsa_tool_setAgent", "void", "i64")
	inst(tool, "setDebugeeType", "(I)V", "jc_hsa_tool_setDebugeeType", "void", "i32")
	inst(tool, "getAgent", "()Lsun/jvm/hotspot/HotSpotAgent;", "jc_hsa_tool_getAgent", "i64")
	inst(tool, "getDebugeeType", "()I", "jc_hsa_tool_getDebugeeType", "i32")
	for _, m := range []string{"printUsage", "printFlagsUsage", "usage"} {
		inst(tool, m, "()V", "jc_tools_noop1", "void")
	}
	inst(tool, "execute", "([Ljava/lang/String;)V", "jc_hsa_tool_execute", "void", "i64")
	inst(tool, "stop", "()V", "jc_hsa_tool_stop", "void")
	inst(tool, "start", "()V", "jc_hsa_tool_start", "void")

	pm := "sun/jvm/hotspot/tools/PMap"
	inst(pm, "<init>", "()V", "jc_hsa_tool_init", "void")
	inst(pm, "<init>", "(Lsun/jvm/hotspot/debugger/JVMDebugger;)V", "jc_hsa_tool_init_debugger", "void", "i64")
	inst(pm, "<init>", "(Lsun/jvm/hotspot/HotSpotAgent;)V", "jc_hsa_tool_init_agent", "void", "i64")
	inst(pm, "getName", "()Ljava/lang/String;", "jc_hsa_tool_getName", "i64")
	inst(pm, "run", "()V", "jc_hsa_pmap_run", "void")
	inst(pm, "run", "(Ljava/io/PrintStream;)V", "jc_hsa_pmap_run_stream", "void", "i64")
	inst(pm, "run", "(Ljava/io/PrintStream;Lsun/jvm/hotspot/debugger/Debugger;)V", "jc_hsa_pmap_run_stream", "void", "i64")
	stat(pm, "main", "([Ljava/lang/String;)V", "jc_hsa_pmap_main", "void", "i64")

	js := "sun/jvm/hotspot/tools/JStack"
	inst(js, "<init>", "(ZZ)V", "jc_hsa_tool_init", "void", "i32", "i32")
	inst(js, "<init>", "()V", "jc_hsa_tool_init", "void")
	inst(js, "<init>", "(Lsun/jvm/hotspot/debugger/JVMDebugger;)V", "jc_hsa_tool_init_debugger", "void", "i64")
	inst(js, "needsJavaPrefix", "()Z", "jc_hsa_tool_needsJavaPrefix", "i32")
	inst(js, "getName", "()Ljava/lang/String;", "jc_hsa_tool_getName", "i64")
	inst(js, "printFlagsUsage", "()V", "jc_tools_noop1", "void")
	inst(js, "run", "()V", "jc_hsa_jstack_run", "void")
	inst(js, "runWithArgs", "([Ljava/lang/String;)V", "jc_hsa_jstack_run_args", "void", "i64")
	stat(js, "main", "([Ljava/lang/String;)V", "jc_hsa_jstack_main", "void", "i64")

	hd := "sun/jvm/hotspot/tools/HeapDumper"
	inst(hd, "<init>", "()V", "jc_hsa_heaper_init0", "void")
	inst(hd, "<init>", "(Ljava/lang/String;)V", "jc_hsa_heaper_init", "void", "i64")
	inst(hd, "<init>", "(Ljava/lang/String;Lsun/jvm/hotspot/debugger/JVMDebugger;)V", "jc_hsa_heaper_init_debugger", "void", "i64", "i64")
	inst(hd, "getName", "()Ljava/lang/String;", "jc_hsa_tool_getName", "i64")
	inst(hd, "printFlagsUsage", "()V", "jc_tools_noop1", "void")
	inst(hd, "run", "()V", "jc_hsa_heaper_run", "void")
	stat(hd, "main", "([Ljava/lang/String;)V", "jc_hsa_heaper_main", "void", "i64")
	inst(hd, "runWithArgs", "([Ljava/lang/String;)V", "jc_hsa_heaper_run_args", "void", "i64")

	vm := "sun/jvm/hotspot/runtime/VM"
	stat(vm, "initialize", "(Lsun/jvm/hotspot/types/TypeDataBase;Z)V", "jc_tools_noop2", "void", "i64", "i32")
	stat(vm, "initialize", "(Lsun/jvm/hotspot/types/TypeDataBase;Lsun/jvm/hotspot/debugger/JVMDebugger;)V", "jc_tools_noop2", "void", "i64", "i64")
	stat(vm, "shutdown", "()V", "jc_hsa_vm_shutdown", "void")
	stat(vm, "getVM", "()Lsun/jvm/hotspot/runtime/VM;", "jc_hsa_vm_get", "i64")
	inst(vm, "getOS", "()Ljava/lang/String;", "jc_hsa_vm_os", "i64")
	inst(vm, "getCPU", "()Ljava/lang/String;", "jc_hsa_vm_cpu", "i64")
	inst(vm, "getAddressSize", "()J", "jc_hsa_vm_addrSize", "i64")
	inst(vm, "getOopSize", "()J", "jc_hsa_vm_oopSize", "i64")
	inst(vm, "isLP64", "()Z", "jc_hsa_vm_isLP64", "i32")
	inst(vm, "getVMRelease", "()Ljava/lang/String;", "jc_hsa_vm_release", "i64")
	inst(vm, "getSystemProperty", "(Ljava/lang/String;)Ljava/lang/String;", "jc_hsa_vm_sysProp", "i64", "i64")
	inst(vm, "getSystemProperties", "()Ljava/util/Properties;", "jc_hsa_vm_sysProps", "i64")
	inst(vm, "getCommandLineBooleanFlag", "(Ljava/lang/String;)Z", "jc_hsa_vm_boolFlag", "i32", "i64")
	inst(vm, "isCompressedOopsEnabled", "()Z", "jc_tools_false1", "i32")
	inst(vm, "isCompressedKlassPointersEnabled", "()Z", "jc_tools_false1", "i32")
	inst(vm, "isBigEndian", "()Z", "jc_tools_false1", "i32")
	inst(vm, "isCore", "()Z", "jc_tools_false1", "i32")
	for _, m := range []string{"registerVMInitializedObserver", "registerVMResumedObserver", "registerVMSuspendedObserver"} {
		inst(vm, m, "(Lsun/jvm/hotspot/utilities/Observer;)V", "jc_tools_noop2", "void", "i64")
	}
	addExtraRuntimeDecl("jc_tools_noop1", "void", "i64")
	addExtraRuntimeDecl("jc_tools_noop2", "void", "i64", "i64")
	addExtraRuntimeDecl("jc_tools_false1", "i32", "i64")
}
