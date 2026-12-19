package compile

// Attach API (com.sun.tools.attach) and local diagnostics. The native attach
// listener, client and diagnostic commands live in runtime/jc_attach.c and
// runtime/jc_diag.c.

var attachReq = []string{
	"java/lang/Object", "java/lang/String", "java/lang/Class", "java/lang/Thread",
	"java/lang/Throwable", "java/lang/Exception", "java/lang/RuntimeException",
	"java/lang/NullPointerException", "java/lang/IllegalArgumentException",
	"java/lang/IllegalStateException", "java/lang/OutOfMemoryError",
	"java/io/IOException",
	"java/util/List", "java/util/ArrayList", "java/util/Map", "java/util/HashMap",
	"java/util/Hashtable", "java/util/Properties", "java/util/Set", "java/util/Collection",
	"java/lang/instrument/Instrumentation", "java/lang/instrument/ClassFileTransformer",
	"java/lang/instrument/ClassDefinition", "sun/instrument/InstrumentationImpl",
	"com/sun/tools/attach/VirtualMachine",
	"com/sun/tools/attach/VirtualMachineDescriptor",
	"com/sun/tools/attach/spi/AttachProvider",
	"com/sun/tools/attach/AgentInitializationException",
	"com/sun/tools/attach/AgentLoadException",
	"com/sun/tools/attach/AttachNotSupportedException",
}

func init() {
	for name, def := range map[string]builtinDef{
		"com/sun/tools/attach/VirtualMachine": {
			Name: "com/sun/tools/attach/VirtualMachine", Super: "java/lang/Object", Size: 40,
			Methods: [][2]string{
				{"list", "()Ljava/util/List;"},
				{"attach", "(Ljava/lang/String;)Lcom/sun/tools/attach/VirtualMachine;"},
				{"attach", "(Lcom/sun/tools/attach/VirtualMachineDescriptor;)Lcom/sun/tools/attach/VirtualMachine;"},
				{"providers", "()Ljava/util/List;"},
				{"provider", "()Lcom/sun/tools/attach/spi/AttachProvider;"},
				{"id", "()Ljava/lang/String;"},
				{"displayName", "()Ljava/lang/String;"},
				{"detach", "()V"},
				{"loadAgent", "(Ljava/lang/String;)V"},
				{"loadAgent", "(Ljava/lang/String;Ljava/lang/String;)V"},
				{"loadAgentLibrary", "(Ljava/lang/String;)V"},
				{"loadAgentLibrary", "(Ljava/lang/String;Ljava/lang/String;)V"},
				{"loadAgentPath", "(Ljava/lang/String;)V"},
				{"loadAgentPath", "(Ljava/lang/String;Ljava/lang/String;)V"},
				{"getSystemProperties", "()Ljava/util/Properties;"},
				{"getAgentProperties", "()Ljava/util/Properties;"},
				{"startLocalManagementAgent", "()Ljava/lang/String;"},
				{"startManagementAgent", "(Ljava/util/Properties;)V"},
				{"toString", "()Ljava/lang/String;"},
				{"equals", "(Ljava/lang/Object;)Z"},
				{"hashCode", "()I"},
			},
		},
		"com/sun/tools/attach/VirtualMachineDescriptor": {
			Name: "com/sun/tools/attach/VirtualMachineDescriptor", Super: "java/lang/Object", Size: 32,
			Methods: [][2]string{
				{"<init>", "(Lcom/sun/tools/attach/spi/AttachProvider;Ljava/lang/String;)V"},
				{"<init>", "(Lcom/sun/tools/attach/spi/AttachProvider;Ljava/lang/String;Ljava/lang/String;)V"},
				{"provider", "()Lcom/sun/tools/attach/spi/AttachProvider;"},
				{"id", "()Ljava/lang/String;"},
				{"displayName", "()Ljava/lang/String;"},
				{"toString", "()Ljava/lang/String;"},
				{"equals", "(Ljava/lang/Object;)Z"},
				{"hashCode", "()I"},
			},
		},
		"com/sun/tools/attach/spi/AttachProvider": {
			Name: "com/sun/tools/attach/spi/AttachProvider", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "()V"},
				{"name", "()Ljava/lang/String;"},
				{"type", "()Ljava/lang/String;"},
				{"attachVirtualMachine", "(Ljava/lang/String;)Lcom/sun/tools/attach/VirtualMachine;"},
				{"attachVirtualMachine", "(Lcom/sun/tools/attach/VirtualMachineDescriptor;)Lcom/sun/tools/attach/VirtualMachine;"},
				{"listVirtualMachines", "()Ljava/util/List;"},
				{"providers", "()Ljava/util/List;"},
			},
		},
		"com/sun/tools/attach/AttachNotSupportedException": {
			Name: "com/sun/tools/attach/AttachNotSupportedException", Super: "java/lang/Exception", Size: 48,
			Methods: [][2]string{{"<init>", "()V"}, {"<init>", "(Ljava/lang/String;)V"}},
		},
		"com/sun/tools/attach/AgentLoadException": {
			Name: "com/sun/tools/attach/AgentLoadException", Super: "java/lang/Exception", Size: 48,
			Methods: [][2]string{{"<init>", "()V"}, {"<init>", "(Ljava/lang/String;)V"}},
		},
		"com/sun/tools/attach/AgentInitializationException": {
			Name: "com/sun/tools/attach/AgentInitializationException", Super: "java/lang/Exception", Size: 56,
			Fields: map[string]int{"returnValueI": 40},
			Methods: [][2]string{
				{"<init>", "()V"},
				{"<init>", "(Ljava/lang/String;)V"},
				{"<init>", "(Ljava/lang/String;I)V"},
				{"returnValue", "()I"},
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
			in.Requires = attachReq
		}
		registerRuntimeDecl(in)
		intrinsics[intKey(owner, name, desc)] = in
	}
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true})
	}
	instE := func(owner, name, desc, sym, ret string, extra []string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Extra: extra, Instance: true})
	}
	stat := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params})
	}

	vm := "com/sun/tools/attach/VirtualMachine"
	desc := "com/sun/tools/attach/VirtualMachineDescriptor"
	prov := "com/sun/tools/attach/spi/AttachProvider"

	stat(vm, "attach", "(Ljava/lang/String;)Lcom/sun/tools/attach/VirtualMachine;", "jc_attach_attach", "i64", "i64")
	stat(vm, "attach", "(Lcom/sun/tools/attach/VirtualMachineDescriptor;)Lcom/sun/tools/attach/VirtualMachine;", "jc_attach_attach_desc", "i64", "i64")
	stat(vm, "list", "()Ljava/util/List;", "jc_attach_list", "i64")
	stat(vm, "providers", "()Ljava/util/List;", "jc_attach_providers", "i64")
	inst(vm, "provider", "()Lcom/sun/tools/attach/spi/AttachProvider;", "jc_attach_vm_provider", "i64")
	inst(vm, "id", "()Ljava/lang/String;", "jc_attach_vm_id", "i64")
	inst(vm, "displayName", "()Ljava/lang/String;", "jc_attach_vm_displayName", "i64")
	inst(vm, "detach", "()V", "jc_attach_vm_detach", "void")
	inst(vm, "loadAgent", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_attach_vm_loadAgent", "void", "i64", "i64")
	inst(vm, "loadAgent", "(Ljava/lang/String;)V", "jc_attach_vm_loadAgent", "void", "i64", "i64 0")
	inst(vm, "loadAgentLibrary", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_attach_vm_loadAgentLibrary", "void", "i64", "i64")
	inst(vm, "loadAgentLibrary", "(Ljava/lang/String;)V", "jc_attach_vm_loadAgentLibrary", "void", "i64", "i64 0")
	inst(vm, "loadAgentPath", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_attach_vm_loadAgentPath", "void", "i64", "i64")
	inst(vm, "loadAgentPath", "(Ljava/lang/String;)V", "jc_attach_vm_loadAgentPath", "void", "i64", "i64 0")
	inst(vm, "getSystemProperties", "()Ljava/util/Properties;", "jc_attach_vm_getSystemProperties", "i64")
	inst(vm, "getAgentProperties", "()Ljava/util/Properties;", "jc_attach_vm_getAgentProperties", "i64")
	inst(vm, "startLocalManagementAgent", "()Ljava/lang/String;", "jc_attach_vm_startLocalManagementAgent", "i64")
	inst(vm, "startManagementAgent", "(Ljava/util/Properties;)V", "jc_attach_vm_startManagementAgent", "void", "i64")
	inst(vm, "equals", "(Ljava/lang/Object;)Z", "jc_attach_vm_equals", "i32", "i64")
	inst(vm, "hashCode", "()I", "jc_attach_vm_hashCode", "i32")
	inst(vm, "toString", "()Ljava/lang/String;", "jc_attach_vm_toString", "i64")

	inst(desc, "<init>", "(Lcom/sun/tools/attach/spi/AttachProvider;Ljava/lang/String;)V", "jc_attach_desc_init2", "void", "i64", "i64")
	inst(desc, "<init>", "(Lcom/sun/tools/attach/spi/AttachProvider;Ljava/lang/String;Ljava/lang/String;)V", "jc_attach_desc_init", "void", "i64", "i64", "i64")
	inst(desc, "provider", "()Lcom/sun/tools/attach/spi/AttachProvider;", "jc_attach_desc_provider", "i64")
	inst(desc, "id", "()Ljava/lang/String;", "jc_attach_desc_id", "i64")
	inst(desc, "displayName", "()Ljava/lang/String;", "jc_attach_desc_displayName", "i64")
	inst(desc, "equals", "(Ljava/lang/Object;)Z", "jc_attach_desc_equals", "i32", "i64")
	inst(desc, "hashCode", "()I", "jc_attach_desc_hashCode", "i32")
	inst(desc, "toString", "()Ljava/lang/String;", "jc_attach_desc_toString", "i64")

	inst(prov, "<init>", "()V", "", "void")
	inst(prov, "name", "()Ljava/lang/String;", "jc_attach_provider_name", "i64")
	inst(prov, "type", "()Ljava/lang/String;", "jc_attach_provider_type", "i64")
	inst(prov, "attachVirtualMachine", "(Ljava/lang/String;)Lcom/sun/tools/attach/VirtualMachine;", "jc_attach_provider_attach", "i64", "i64")
	inst(prov, "attachVirtualMachine", "(Lcom/sun/tools/attach/VirtualMachineDescriptor;)Lcom/sun/tools/attach/VirtualMachine;", "jc_attach_attach_desc", "i64", "i64")
	inst(prov, "listVirtualMachines", "()Ljava/util/List;", "jc_attach_provider_list", "i64")
	stat(prov, "providers", "()Ljava/util/List;", "jc_attach_providers", "i64")

	exCtor := func(cls string) {
		instE(cls, "<init>", "()V", "jc_attach_ex_init", "void", []string{"i64 0"})
		inst(cls, "<init>", "(Ljava/lang/String;)V", "jc_attach_ex_init", "void", "i64")
	}
	exCtor("com/sun/tools/attach/AttachNotSupportedException")
	exCtor("com/sun/tools/attach/AgentLoadException")
	ex := "com/sun/tools/attach/AgentInitializationException"
	instE(ex, "<init>", "()V", "jc_attach_agentinit_init", "void", []string{"i64 0", "i32 0"})
	instE(ex, "<init>", "(Ljava/lang/String;)V", "jc_attach_agentinit_init", "void", []string{"i32 0"}, "i64")
	inst(ex, "<init>", "(Ljava/lang/String;I)V", "jc_attach_agentinit_init", "void", "i64", "i32")
	inst(ex, "returnValue", "()I", "jc_attach_agentinit_returnValue", "i32")

	addExtraRuntimeDecl("jc_attach_init", "void", "i32", "ptr", "ptr")
	addExtraRuntimeDecl("jc_attach_cleanup", "void")
}
