package compile

// Process API and ProcessBuilder support. The runtime implementation lives in
// runtime/jc_process.c.

func init() {
	for name, def := range map[string]builtinDef{
		"java/lang/Process":        {Name: "java/lang/Process", Super: "java/lang/Object", Size: 16},
		"java/lang/ProcessBuilder": {Name: "java/lang/ProcessBuilder", Super: "java/lang/Object", Size: 16},
		"java/lang/ProcessBuilder$Redirect": {
			Name: "java/lang/ProcessBuilder$Redirect", Super: "java/lang/Object", Size: 16,
		},
		"java/lang/ProcessBuilder$Redirect$Type": {
			Name: "java/lang/ProcessBuilder$Redirect$Type", Super: "java/lang/Enum", Size: 24,
		},
		"java/lang/ProcessHandle": {
			Name: "java/lang/ProcessHandle", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"pid", "()J"}, {"parent", "()Ljava/util/Optional;"},
				{"children", "()Ljava/util/stream/Stream;"}, {"descendants", "()Ljava/util/stream/Stream;"},
				{"info", "()Ljava/lang/ProcessHandle$Info;"},
				{"onExit", "()Ljava/util/concurrent/CompletableFuture;"},
				{"supportsNormalTermination", "()Z"}, {"destroy", "()Z"},
				{"destroyForcibly", "()Z"}, {"isAlive", "()Z"},
				{"hashCode", "()I"}, {"equals", "(Ljava/lang/Object;)Z"},
				{"compareTo", "(Ljava/lang/ProcessHandle;)I"},
			},
		},
		"java/lang/ProcessHandle$Info": {
			Name: "java/lang/ProcessHandle$Info", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"command", "()Ljava/util/Optional;"}, {"commandLine", "()Ljava/util/Optional;"},
				{"arguments", "()Ljava/util/Optional;"}, {"startInstant", "()Ljava/util/Optional;"},
				{"totalCpuDuration", "()Ljava/util/Optional;"}, {"user", "()Ljava/util/Optional;"},
			},
		},
		"java/lang/ProcessHandleImpl": {Name: "java/lang/ProcessHandleImpl", Super: "java/lang/Object", Size: 16},
		"java/lang/ProcessHandleImpl$Info": {
			Name: "java/lang/ProcessHandleImpl$Info", Super: "java/lang/Object", Size: 16,
		},
	} {
		builtinDefs[name] = def
	}
	builtinIfaces["java/lang/ProcessHandleImpl"] = []string{"java/lang/ProcessHandle"}
	builtinIfaces["java/lang/ProcessHandleImpl$Info"] = []string{"java/lang/ProcessHandle$Info"}
	builtinIfaces["java/lang/ProcessHandle"] = []string{"java/lang/Comparable"}

	staticKinds["java/lang/ProcessBuilder$Redirect.PIPE"] = "proc_redir_0"
	staticKinds["java/lang/ProcessBuilder$Redirect.INHERIT"] = "proc_redir_1"
	staticKinds["java/lang/ProcessBuilder$Redirect.DISCARD"] = "proc_redir_2"
	for i, name := range []string{"PIPE", "INHERIT", "READ", "WRITE", "APPEND"} {
		staticKinds["java/lang/ProcessBuilder$Redirect$Type."+name] = "proc_rtype_" + itoa(i)
	}

	// Classes the runtime returns directly; keep them emitted whenever the
	// process surface is reachable.
	procReq := []string{
		"java/lang/Object", "java/lang/String", "java/lang/Class", "java/lang/Throwable",
		"java/lang/Exception", "java/lang/RuntimeException", "java/lang/IllegalArgumentException",
		"java/lang/IllegalStateException", "java/lang/IllegalThreadStateException",
		"java/lang/NullPointerException", "java/lang/UnsupportedOperationException", "java/lang/InterruptedException",
		"java/lang/ClassCastException", "java/lang/IndexOutOfBoundsException",
		"java/io/IOException", "java/io/File", "java/io/InputStream", "java/io/OutputStream",
		"java/io/BufferedReader", "java/io/BufferedWriter", "java/io/InputStreamReader",
		"java/io/OutputStreamWriter", "java/nio/charset/Charset",
		"java/util/List", "java/util/ArrayList", "java/util/Map", "java/util/HashMap",
		"java/util/Set", "java/util/Iterator", "java/util/Optional",
		"java/util/stream/Stream", "java/util/concurrent/CompletableFuture",
		"java/util/concurrent/TimeUnit", "java/time/Instant", "java/time/Duration",
		"java/lang/Process", "java/lang/ProcessBuilder",
		"java/lang/ProcessBuilder$Redirect", "java/lang/ProcessBuilder$Redirect$Type",
		"java/lang/ProcessHandle", "java/lang/ProcessHandle$Info",
		"java/lang/ProcessHandleImpl", "java/lang/ProcessHandleImpl$Info",
		"[B", "[Ljava/lang/String;", "[Ljava/lang/ProcessBuilder$Redirect$Type;",
	}

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Requires == nil {
			in.Requires = procReq
		}
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		registerRuntimeDecl(in)
		intrinsics[intKey(owner, name, desc)] = in
	}
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true})
	}
	self := func(owner, name, desc, sym string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: "void",
			Params: append([]string{"i64"}, params...), Instance: true, Self: true})
	}
	stat := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params})
	}

	// ProcessBuilder.Redirect and its Type enum.
	stat("java/lang/ProcessBuilder$Redirect", "from", "(Ljava/io/File;)Ljava/lang/ProcessBuilder$Redirect;", "jc_process_redirect_from", "i64", "i64")
	stat("java/lang/ProcessBuilder$Redirect", "to", "(Ljava/io/File;)Ljava/lang/ProcessBuilder$Redirect;", "jc_process_redirect_to", "i64", "i64")
	stat("java/lang/ProcessBuilder$Redirect", "appendTo", "(Ljava/io/File;)Ljava/lang/ProcessBuilder$Redirect;", "jc_process_redirect_appendTo", "i64", "i64")
	inst("java/lang/ProcessBuilder$Redirect", "type", "()Ljava/lang/ProcessBuilder$Redirect$Type;", "jc_process_redirect_type", "i64")
	inst("java/lang/ProcessBuilder$Redirect", "file", "()Ljava/io/File;", "jc_process_redirect_file", "i64")
	inst("java/lang/ProcessBuilder$Redirect", "append", "()Z", "jc_process_redirect_append", "i32")
	inst("java/lang/ProcessBuilder$Redirect", "equals", "(Ljava/lang/Object;)Z", "jc_process_redirect_equals", "i32", "i64")
	inst("java/lang/ProcessBuilder$Redirect", "hashCode", "()I", "jc_process_redirect_hashCode", "i32")
	inst("java/lang/ProcessBuilder$Redirect", "toString", "()Ljava/lang/String;", "jc_process_redirect_toString", "i64")
	stat("java/lang/ProcessBuilder$Redirect$Type", "values", "()[Ljava/lang/ProcessBuilder$Redirect$Type;", "jc_process_rtype_values", "i64")
	stat("java/lang/ProcessBuilder$Redirect$Type", "valueOf", "(Ljava/lang/String;)Ljava/lang/ProcessBuilder$Redirect$Type;", "jc_process_rtype_valueOf", "i64", "i64")

	// ProcessBuilder.
	add("java/lang/ProcessBuilder", "<init>", "(Ljava/util/List;)V",
		&Intrinsic{Sym: "jc_process_pb_init_list", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/lang/ProcessBuilder", "<init>", "([Ljava/lang/String;)V",
		&Intrinsic{Sym: "jc_process_pb_init_array", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	self("java/lang/ProcessBuilder", "command", "(Ljava/util/List;)Ljava/lang/ProcessBuilder;", "jc_process_pb_set_command_list", "i64")
	self("java/lang/ProcessBuilder", "command", "([Ljava/lang/String;)Ljava/lang/ProcessBuilder;", "jc_process_pb_set_command_array", "i64")
	inst("java/lang/ProcessBuilder", "command", "()Ljava/util/List;", "jc_process_pb_command", "i64")
	inst("java/lang/ProcessBuilder", "environment", "()Ljava/util/Map;", "jc_process_pb_environment", "i64")
	self("java/lang/ProcessBuilder", "environment", "([Ljava/lang/String;)Ljava/lang/ProcessBuilder;", "jc_process_pb_set_environment_array", "i64")
	inst("java/lang/ProcessBuilder", "directory", "()Ljava/io/File;", "jc_process_pb_directory", "i64")
	self("java/lang/ProcessBuilder", "directory", "(Ljava/io/File;)Ljava/lang/ProcessBuilder;", "jc_process_pb_set_directory", "i64")
	self("java/lang/ProcessBuilder", "redirectInput", "(Ljava/lang/ProcessBuilder$Redirect;)Ljava/lang/ProcessBuilder;", "jc_process_pb_set_redirect_in", "i64")
	self("java/lang/ProcessBuilder", "redirectOutput", "(Ljava/lang/ProcessBuilder$Redirect;)Ljava/lang/ProcessBuilder;", "jc_process_pb_set_redirect_out", "i64")
	self("java/lang/ProcessBuilder", "redirectError", "(Ljava/lang/ProcessBuilder$Redirect;)Ljava/lang/ProcessBuilder;", "jc_process_pb_set_redirect_err", "i64")
	self("java/lang/ProcessBuilder", "redirectInput", "(Ljava/io/File;)Ljava/lang/ProcessBuilder;", "jc_process_pb_redirect_in_file", "i64")
	self("java/lang/ProcessBuilder", "redirectOutput", "(Ljava/io/File;)Ljava/lang/ProcessBuilder;", "jc_process_pb_redirect_out_file", "i64")
	self("java/lang/ProcessBuilder", "redirectError", "(Ljava/io/File;)Ljava/lang/ProcessBuilder;", "jc_process_pb_redirect_err_file", "i64")
	inst("java/lang/ProcessBuilder", "redirectInput", "()Ljava/lang/ProcessBuilder$Redirect;", "jc_process_pb_get_redirect_in", "i64")
	inst("java/lang/ProcessBuilder", "redirectOutput", "()Ljava/lang/ProcessBuilder$Redirect;", "jc_process_pb_get_redirect_out", "i64")
	inst("java/lang/ProcessBuilder", "redirectError", "()Ljava/lang/ProcessBuilder$Redirect;", "jc_process_pb_get_redirect_err", "i64")
	self("java/lang/ProcessBuilder", "inheritIO", "()Ljava/lang/ProcessBuilder;", "jc_process_pb_inheritIO")
	inst("java/lang/ProcessBuilder", "redirectErrorStream", "()Z", "jc_process_pb_redirect_error_stream", "i32")
	self("java/lang/ProcessBuilder", "redirectErrorStream", "(Z)Ljava/lang/ProcessBuilder;", "jc_process_pb_set_redirect_error_stream", "i32")
	inst("java/lang/ProcessBuilder", "start", "()Ljava/lang/Process;", "jc_process_pb_start", "i64")
	stat("java/lang/ProcessBuilder", "startPipeline", "(Ljava/util/List;)Ljava/util/List;", "jc_process_pb_startPipeline", "i64", "i64")

	// Process.
	add("java/lang/Process", "<init>", "()V",
		&Intrinsic{Sym: "jc_noop", Ret: "void", Params: []string{"i64"}, Instance: true})
	inst("java/lang/Process", "getOutputStream", "()Ljava/io/OutputStream;", "jc_process_getOutputStream", "i64")
	inst("java/lang/Process", "getInputStream", "()Ljava/io/InputStream;", "jc_process_getInputStream", "i64")
	inst("java/lang/Process", "getErrorStream", "()Ljava/io/InputStream;", "jc_process_getErrorStream", "i64")
	inst("java/lang/Process", "inputReader", "()Ljava/io/BufferedReader;", "jc_process_inputReader", "i64")
	inst("java/lang/Process", "inputReader", "(Ljava/nio/charset/Charset;)Ljava/io/BufferedReader;", "jc_process_inputReader_cs", "i64", "i64")
	inst("java/lang/Process", "errorReader", "()Ljava/io/BufferedReader;", "jc_process_errorReader", "i64")
	inst("java/lang/Process", "errorReader", "(Ljava/nio/charset/Charset;)Ljava/io/BufferedReader;", "jc_process_errorReader_cs", "i64", "i64")
	inst("java/lang/Process", "outputWriter", "()Ljava/io/BufferedWriter;", "jc_process_outputWriter", "i64")
	inst("java/lang/Process", "outputWriter", "(Ljava/nio/charset/Charset;)Ljava/io/BufferedWriter;", "jc_process_outputWriter_cs", "i64", "i64")
	inst("java/lang/Process", "waitFor", "()I", "jc_process_waitFor", "i32")
	inst("java/lang/Process", "waitFor", "(JLjava/util/concurrent/TimeUnit;)Z", "jc_process_waitFor_timeout", "i32", "i64", "i64")
	inst("java/lang/Process", "exitValue", "()I", "jc_process_exitValue", "i32")
	inst("java/lang/Process", "destroy", "()V", "jc_process_destroy", "void")
	self("java/lang/Process", "destroyForcibly", "()Ljava/lang/Process;", "jc_process_destroyForcibly")
	inst("java/lang/Process", "supportsNormalTermination", "()Z", "jc_process_supportsNormalTermination", "i32")
	inst("java/lang/Process", "isAlive", "()Z", "jc_process_isAlive", "i32")
	inst("java/lang/Process", "pid", "()J", "jc_process_pid", "i64")
	inst("java/lang/Process", "onExit", "()Ljava/util/concurrent/CompletableFuture;", "jc_process_onExit", "i64")
	inst("java/lang/Process", "toHandle", "()Ljava/lang/ProcessHandle;", "jc_process_toHandle", "i64")
	inst("java/lang/Process", "info", "()Ljava/lang/ProcessHandle$Info;", "jc_process_info", "i64")
	inst("java/lang/Process", "children", "()Ljava/util/stream/Stream;", "jc_process_children", "i64")
	inst("java/lang/Process", "descendants", "()Ljava/util/stream/Stream;", "jc_process_descendants", "i64")
	inst("java/lang/Process", "toString", "()Ljava/lang/String;", "jc_process_toString", "i64")

	// ProcessHandle.
	stat("java/lang/ProcessHandle", "of", "(J)Ljava/util/Optional;", "jc_process_handle_of", "i64", "i64")
	stat("java/lang/ProcessHandle", "current", "()Ljava/lang/ProcessHandle;", "jc_process_handle_current", "i64")
	stat("java/lang/ProcessHandle", "allProcesses", "()Ljava/util/stream/Stream;", "jc_process_handle_allProcesses", "i64")
	inst("java/lang/ProcessHandle", "pid", "()J", "jc_process_handle_pid", "i64")
	inst("java/lang/ProcessHandle", "parent", "()Ljava/util/Optional;", "jc_process_handle_parent", "i64")
	inst("java/lang/ProcessHandle", "children", "()Ljava/util/stream/Stream;", "jc_process_handle_children", "i64")
	inst("java/lang/ProcessHandle", "descendants", "()Ljava/util/stream/Stream;", "jc_process_handle_descendants", "i64")
	inst("java/lang/ProcessHandle", "info", "()Ljava/lang/ProcessHandle$Info;", "jc_process_handle_info", "i64")
	inst("java/lang/ProcessHandle", "onExit", "()Ljava/util/concurrent/CompletableFuture;", "jc_process_handle_onExit", "i64")
	inst("java/lang/ProcessHandle", "supportsNormalTermination", "()Z", "jc_process_handle_supportsNormalTermination", "i32")
	inst("java/lang/ProcessHandle", "destroy", "()Z", "jc_process_handle_destroy", "i32")
	inst("java/lang/ProcessHandle", "destroyForcibly", "()Z", "jc_process_handle_destroyForcibly", "i32")
	inst("java/lang/ProcessHandle", "isAlive", "()Z", "jc_process_handle_isAlive", "i32")
	inst("java/lang/ProcessHandle", "hashCode", "()I", "jc_process_handle_hashCode", "i32")
	inst("java/lang/ProcessHandle", "equals", "(Ljava/lang/Object;)Z", "jc_process_handle_equals", "i32", "i64")
	inst("java/lang/ProcessHandle", "compareTo", "(Ljava/lang/ProcessHandle;)I", "jc_process_handle_compareTo", "i32", "i64")
	inst("java/lang/ProcessHandle", "toString", "()Ljava/lang/String;", "jc_process_handle_toString", "i64")

	// ProcessHandle.Info.
	inst("java/lang/ProcessHandle$Info", "command", "()Ljava/util/Optional;", "jc_process_info_command", "i64")
	inst("java/lang/ProcessHandle$Info", "commandLine", "()Ljava/util/Optional;", "jc_process_info_commandLine", "i64")
	inst("java/lang/ProcessHandle$Info", "arguments", "()Ljava/util/Optional;", "jc_process_info_arguments", "i64")
	inst("java/lang/ProcessHandle$Info", "startInstant", "()Ljava/util/Optional;", "jc_process_info_startInstant", "i64")
	inst("java/lang/ProcessHandle$Info", "totalCpuDuration", "()Ljava/util/Optional;", "jc_process_info_totalCpuDuration", "i64")
	inst("java/lang/ProcessHandle$Info", "user", "()Ljava/util/Optional;", "jc_process_info_user", "i64")

	// Runtime.exec overloads.
	rt := "java/lang/Runtime"
	add(rt, "exec", "(Ljava/lang/String;)Ljava/lang/Process;",
		&Intrinsic{Sym: "jc_process_exec_str", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add(rt, "exec", "(Ljava/lang/String;[Ljava/lang/String;)Ljava/lang/Process;",
		&Intrinsic{Sym: "jc_process_exec_str_env", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add(rt, "exec", "(Ljava/lang/String;[Ljava/lang/String;Ljava/io/File;)Ljava/lang/Process;",
		&Intrinsic{Sym: "jc_process_exec_str_env_dir", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true})
	add(rt, "exec", "([Ljava/lang/String;)Ljava/lang/Process;",
		&Intrinsic{Sym: "jc_process_exec_arr", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add(rt, "exec", "([Ljava/lang/String;[Ljava/lang/String;)Ljava/lang/Process;",
		&Intrinsic{Sym: "jc_process_exec_arr_env", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add(rt, "exec", "([Ljava/lang/String;[Ljava/lang/String;Ljava/io/File;)Ljava/lang/Process;",
		&Intrinsic{Sym: "jc_process_exec_arr_env_dir", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true})

	addExtraRuntimeDecl("jc_process_redirect_const", "i64", "i32")
	addExtraRuntimeDecl("jc_process_rtype", "i64", "i32")
}
