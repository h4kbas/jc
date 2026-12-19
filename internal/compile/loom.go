package compile

// Java 21 Project Loom surface: virtual/platform thread builders, inheritable
// thread-locals, virtual-thread executors and StructuredTaskScope (preview in
// 21). The runtime lives in runtime/jc_thread.c and runtime/jc_conc.c.

func init() {
	for name, def := range map[string]builtinDef{
		"java/lang/Thread$Builder": {
			Name: "java/lang/Thread$Builder", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"name", "(Ljava/lang/String;)Ljava/lang/Thread$Builder;"},
				{"name", "(Ljava/lang/String;J)Ljava/lang/Thread$Builder;"},
				{"inheritInheritableThreadLocals", "(Z)Ljava/lang/Thread$Builder;"},
				{"uncaughtExceptionHandler", "(Ljava/lang/Thread$UncaughtExceptionHandler;)Ljava/lang/Thread$Builder;"},
				{"unstarted", "(Ljava/lang/Runnable;)Ljava/lang/Thread;"},
				{"start", "(Ljava/lang/Runnable;)Ljava/lang/Thread;"},
				{"factory", "()Ljava/util/concurrent/ThreadFactory;"},
			},
		},
		"java/lang/Thread$Builder$OfVirtual": {
			Name: "java/lang/Thread$Builder$OfVirtual", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"name", "(Ljava/lang/String;)Ljava/lang/Thread$Builder$OfVirtual;"},
				{"name", "(Ljava/lang/String;J)Ljava/lang/Thread$Builder$OfVirtual;"},
				{"inheritInheritableThreadLocals", "(Z)Ljava/lang/Thread$Builder$OfVirtual;"},
				{"uncaughtExceptionHandler", "(Ljava/lang/Thread$UncaughtExceptionHandler;)Ljava/lang/Thread$Builder$OfVirtual;"},
				{"unstarted", "(Ljava/lang/Runnable;)Ljava/lang/Thread;"},
				{"start", "(Ljava/lang/Runnable;)Ljava/lang/Thread;"},
				{"factory", "()Ljava/util/concurrent/ThreadFactory;"},
			},
		},
		"java/lang/Thread$Builder$OfPlatform": {
			Name: "java/lang/Thread$Builder$OfPlatform", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"name", "(Ljava/lang/String;)Ljava/lang/Thread$Builder$OfPlatform;"},
				{"name", "(Ljava/lang/String;J)Ljava/lang/Thread$Builder$OfPlatform;"},
				{"inheritInheritableThreadLocals", "(Z)Ljava/lang/Thread$Builder$OfPlatform;"},
				{"uncaughtExceptionHandler", "(Ljava/lang/Thread$UncaughtExceptionHandler;)Ljava/lang/Thread$Builder$OfPlatform;"},
				{"daemon", "()Ljava/lang/Thread$Builder$OfPlatform;"},
				{"daemon", "(Z)Ljava/lang/Thread$Builder$OfPlatform;"},
				{"group", "(Ljava/lang/ThreadGroup;)Ljava/lang/Thread$Builder$OfPlatform;"},
				{"priority", "(I)Ljava/lang/Thread$Builder$OfPlatform;"},
				{"stackSize", "(J)Ljava/lang/Thread$Builder$OfPlatform;"},
				{"unstarted", "(Ljava/lang/Runnable;)Ljava/lang/Thread;"},
				{"start", "(Ljava/lang/Runnable;)Ljava/lang/Thread;"},
				{"factory", "()Ljava/util/concurrent/ThreadFactory;"},
			},
		},
		"java/util/concurrent/ThreadFactory": {
			Name: "java/util/concurrent/ThreadFactory", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"newThread", "(Ljava/lang/Runnable;)Ljava/lang/Thread;"}},
		},
		"java/util/concurrent/StructuredTaskScope": {
			Name: "java/util/concurrent/StructuredTaskScope", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"fork", "(Ljava/util/concurrent/Callable;)Ljava/util/concurrent/StructuredTaskScope$Subtask;"},
				{"join", "()Ljava/util/concurrent/StructuredTaskScope;"},
				{"joinUntil", "(Ljava/time/Instant;)Ljava/util/concurrent/StructuredTaskScope;"},
				{"shutdown", "()V"}, {"isShutdown", "()Z"}, {"close", "()V"},
			},
		},
		"java/util/concurrent/StructuredTaskScope$ShutdownOnFailure": {
			Name: "java/util/concurrent/StructuredTaskScope$ShutdownOnFailure", Super: "java/util/concurrent/StructuredTaskScope", Size: 16,
			Methods: [][2]string{
				{"join", "()Ljava/util/concurrent/StructuredTaskScope$ShutdownOnFailure;"},
				{"joinUntil", "(Ljava/time/Instant;)Ljava/util/concurrent/StructuredTaskScope$ShutdownOnFailure;"},
				{"exception", "()Ljava/util/Optional;"},
				{"throwIfFailed", "()V"},
				{"throwIfFailed", "(Ljava/util/function/Function;)V"},
			},
		},
		"java/util/concurrent/StructuredTaskScope$ShutdownOnSuccess": {
			Name: "java/util/concurrent/StructuredTaskScope$ShutdownOnSuccess", Super: "java/util/concurrent/StructuredTaskScope", Size: 16,
			Methods: [][2]string{
				{"join", "()Ljava/util/concurrent/StructuredTaskScope$ShutdownOnSuccess;"},
				{"joinUntil", "(Ljava/time/Instant;)Ljava/util/concurrent/StructuredTaskScope$ShutdownOnSuccess;"},
				{"result", "()Ljava/lang/Object;"},
				{"result", "(Ljava/util/function/Function;)Ljava/lang/Object;"},
			},
		},
		"java/util/concurrent/StructuredTaskScope$Subtask": {
			Name: "java/util/concurrent/StructuredTaskScope$Subtask", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"task", "()Ljava/util/concurrent/Callable;"},
				{"state", "()Ljava/util/concurrent/StructuredTaskScope$Subtask$State;"},
				{"get", "()Ljava/lang/Object;"},
				{"exception", "()Ljava/lang/Throwable;"},
			},
		},
		"java/util/concurrent/StructuredTaskScope$Subtask$State": {
			Name: "java/util/concurrent/StructuredTaskScope$Subtask$State", Super: "java/lang/Enum", Size: 24,
		},
		"java/lang/ScopedValue": {
			Name: "java/lang/ScopedValue", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"newInstance", "()Ljava/lang/ScopedValue;"},
				{"get", "()Ljava/lang/Object;"},
				{"isBound", "()Z"},
				{"orElse", "(Ljava/lang/Object;)Ljava/lang/Object;"},
				{"orElseThrow", "(Ljava/util/function/Supplier;)Ljava/lang/Object;"},
				{"hashCode", "()I"},
				{"where", "(Ljava/lang/ScopedValue;Ljava/lang/Object;)Ljava/lang/ScopedValue$Carrier;"},
				{"callWhere", "(Ljava/lang/ScopedValue;Ljava/lang/Object;Ljava/util/concurrent/Callable;)Ljava/lang/Object;"},
				{"getWhere", "(Ljava/lang/ScopedValue;Ljava/lang/Object;Ljava/util/function/Supplier;)Ljava/lang/Object;"},
				{"runWhere", "(Ljava/lang/ScopedValue;Ljava/lang/Object;Ljava/lang/Runnable;)V"},
			},
		},
		"java/lang/ScopedValue$Carrier": {
			Name: "java/lang/ScopedValue$Carrier", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"where", "(Ljava/lang/ScopedValue;Ljava/lang/Object;)Ljava/lang/ScopedValue$Carrier;"},
				{"get", "(Ljava/lang/ScopedValue;)Ljava/lang/Object;"},
				{"get", "(Ljava/util/function/Supplier;)Ljava/lang/Object;"},
				{"call", "(Ljava/util/concurrent/Callable;)Ljava/lang/Object;"},
				{"run", "(Ljava/lang/Runnable;)V"},
			},
		},
		"jc/VirtualThreadBuilder":  {Name: "jc/VirtualThreadBuilder", Super: "java/lang/Object", Size: 16},
		"jc/PlatformThreadBuilder": {Name: "jc/PlatformThreadBuilder", Super: "java/lang/Object", Size: 16},
		"jc/Task":                  {Name: "jc/Task", Super: "java/lang/Object", Size: 16},
		"jc/Subtask":               {Name: "jc/Subtask", Super: "java/lang/Object", Size: 16},
	} {
		addCompatBuiltinDef(name, def)
	}
	builtinIfaces["java/lang/Thread$Builder$OfVirtual"] = []string{"java/lang/Thread$Builder"}
	builtinIfaces["java/lang/Thread$Builder$OfPlatform"] = []string{"java/lang/Thread$Builder"}
	builtinIfaces["jc/VirtualThreadBuilder"] = []string{
		"java/lang/Thread$Builder", "java/lang/Thread$Builder$OfVirtual",
		"java/util/concurrent/ThreadFactory",
	}
	builtinIfaces["jc/PlatformThreadBuilder"] = []string{
		"java/lang/Thread$Builder", "java/lang/Thread$Builder$OfPlatform",
		"java/util/concurrent/ThreadFactory",
	}
	builtinIfaces["java/util/concurrent/StructuredTaskScope"] = []string{"java/lang/AutoCloseable"}
	builtinIfaces["java/util/concurrent/StructuredTaskScope$Subtask"] = []string{"java/util/function/Supplier"}
	builtinIfaces["jc/Task"] = []string{"java/lang/Runnable", "java/util/concurrent/Callable"}
	builtinIfaces["jc/Subtask"] = []string{
		"java/util/concurrent/StructuredTaskScope$Subtask", "java/util/function/Supplier",
	}
	builtinReflectEnums["java/util/concurrent/StructuredTaskScope$Subtask$State"] = true
	staticKinds["java/util/concurrent/StructuredTaskScope$Subtask$State.UNAVAILABLE"] = "subtask_state_0"
	staticKinds["java/util/concurrent/StructuredTaskScope$Subtask$State.SUCCESS"] = "subtask_state_1"
	staticKinds["java/util/concurrent/StructuredTaskScope$Subtask$State.FAILED"] = "subtask_state_2"
}

func addLoomIntrinsics(add func(owner, name, desc string, in *Intrinsic)) {
	thdReq := []string{"java/lang/Thread", "java/lang/ThreadGroup", "java/lang/ClassLoader"}
	builderReq := []string{
		"java/lang/Thread", "java/lang/Thread$Builder",
		"java/lang/Thread$Builder$OfVirtual", "java/lang/Thread$Builder$OfPlatform",
		"java/util/concurrent/ThreadFactory", "java/lang/Runnable",
		"jc/VirtualThreadBuilder", "jc/PlatformThreadBuilder",
		"java/lang/IllegalArgumentException", "java/lang/IllegalThreadStateException",
	}
	staticReq := append([]string{"java/lang/Thread$Builder$OfVirtual", "java/lang/Thread$Builder",
		"java/lang/Thread$Builder$OfPlatform", "java/util/concurrent/ThreadFactory",
		"jc/VirtualThreadBuilder", "jc/PlatformThreadBuilder", "java/lang/Runnable"}, thdReq...)
	add("java/lang/Thread", "ofVirtual", "()Ljava/lang/Thread$Builder$OfVirtual;",
		&Intrinsic{Sym: "jc_thread_ofVirtual", Ret: "i64", Requires: staticReq})
	add("java/lang/Thread", "ofPlatform", "()Ljava/lang/Thread$Builder$OfPlatform;",
		&Intrinsic{Sym: "jc_thread_ofPlatform", Ret: "i64", Requires: staticReq})
	add("java/lang/Thread", "startVirtualThread", "(Ljava/lang/Runnable;)Ljava/lang/Thread;",
		&Intrinsic{Sym: "jc_thread_startVirtualThread", Ret: "i64", Params: []string{"i64"}, Requires: staticReq})
	add("java/lang/Thread", "isVirtual", "()Z",
		&Intrinsic{Sym: "jc_thread_isVirtual", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: thdReq})

	for _, owner := range []string{
		"java/lang/Thread$Builder",
		"java/lang/Thread$Builder$OfVirtual",
		"java/lang/Thread$Builder$OfPlatform",
	} {
		ret := "Ljava/lang/Thread$Builder;"
		if owner == "java/lang/Thread$Builder$OfVirtual" {
			ret = "Ljava/lang/Thread$Builder$OfVirtual;"
		} else if owner == "java/lang/Thread$Builder$OfPlatform" {
			ret = "Ljava/lang/Thread$Builder$OfPlatform;"
		}
		add(owner, "name", "(Ljava/lang/String;)"+ret,
			&Intrinsic{Sym: "jc_builder_name", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: builderReq})
		add(owner, "name", "(Ljava/lang/String;J)"+ret,
			&Intrinsic{Sym: "jc_builder_name_seq", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: builderReq})
		add(owner, "inheritInheritableThreadLocals", "(Z)"+ret,
			&Intrinsic{Sym: "jc_builder_inherit", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true, Requires: builderReq})
		add(owner, "uncaughtExceptionHandler", "(Ljava/lang/Thread$UncaughtExceptionHandler;)"+ret,
			&Intrinsic{Sym: "jc_builder_uncaught", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: builderReq})
		add(owner, "unstarted", "(Ljava/lang/Runnable;)Ljava/lang/Thread;",
			&Intrinsic{Sym: "jc_builder_unstarted", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: builderReq})
		add(owner, "start", "(Ljava/lang/Runnable;)Ljava/lang/Thread;",
			&Intrinsic{Sym: "jc_builder_start", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: builderReq})
		add(owner, "factory", "()Ljava/util/concurrent/ThreadFactory;",
			&Intrinsic{Sym: "jc_builder_factory", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: builderReq})
	}
	const ofp = "Ljava/lang/Thread$Builder$OfPlatform;"
	add("java/lang/Thread$Builder$OfPlatform", "daemon", "()"+ofp,
		&Intrinsic{Sym: "jc_builder_daemon0", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: builderReq})
	add("java/lang/Thread$Builder$OfPlatform", "daemon", "(Z)"+ofp,
		&Intrinsic{Sym: "jc_builder_daemon", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true, Requires: builderReq})
	add("java/lang/Thread$Builder$OfPlatform", "group", "(Ljava/lang/ThreadGroup;)"+ofp,
		&Intrinsic{Sym: "jc_builder_group", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: builderReq})
	add("java/lang/Thread$Builder$OfPlatform", "priority", "(I)"+ofp,
		&Intrinsic{Sym: "jc_builder_priority", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true, Requires: builderReq})
	add("java/lang/Thread$Builder$OfPlatform", "stackSize", "(J)"+ofp,
		&Intrinsic{Sym: "jc_builder_stackSize", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: builderReq})

	add("java/util/concurrent/ThreadFactory", "newThread", "(Ljava/lang/Runnable;)Ljava/lang/Thread;",
		&Intrinsic{Sym: "jc_threadfactory_newThread", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: builderReq})

	tlsReq := append([]string{"java/lang/ThreadLocal", "java/lang/InheritableThreadLocal"}, thdReq...)
	add("java/lang/InheritableThreadLocal", "<init>", "()V",
		&Intrinsic{Sym: "jc_tls_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: tlsReq})
	add("java/lang/InheritableThreadLocal", "childValue", "(Ljava/lang/Object;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_tls_childValue", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: tlsReq})

	execReq := []string{
		"java/util/concurrent/Executor", "java/util/concurrent/ExecutorService",
		"java/util/concurrent/ThreadPoolExecutor", "java/util/concurrent/Executors",
		"java/util/concurrent/Future", "java/util/concurrent/FutureTask",
		"java/util/concurrent/TimeUnit", "java/util/concurrent/Callable",
		"java/util/concurrent/ThreadFactory", "java/lang/Runnable", "java/lang/Thread",
		"jc/Task", "jc/VirtualThreadBuilder", "jc/PlatformThreadBuilder",
		"java/util/concurrent/RejectedExecutionException",
	}
	add("java/util/concurrent/Executors", "newVirtualThreadPerTaskExecutor",
		"()Ljava/util/concurrent/ExecutorService;",
		&Intrinsic{Sym: "jc_exec_new_virtual", Ret: "i64", Requires: execReq})
	add("java/util/concurrent/Executors", "newThreadPerTaskExecutor",
		"(Ljava/util/concurrent/ThreadFactory;)Ljava/util/concurrent/ExecutorService;",
		&Intrinsic{Sym: "jc_exec_new_thread_per_task", Ret: "i64", Params: []string{"i64"}, Requires: execReq})
	add("java/util/concurrent/ExecutorService", "close", "()V",
		&Intrinsic{Sym: "jc_exec_close", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: execReq})

	scopeReq := []string{
		"java/util/concurrent/StructuredTaskScope",
		"java/util/concurrent/StructuredTaskScope$ShutdownOnFailure",
		"java/util/concurrent/StructuredTaskScope$ShutdownOnSuccess",
		"java/util/concurrent/StructuredTaskScope$Subtask",
		"java/util/concurrent/StructuredTaskScope$Subtask$State",
		"java/util/concurrent/ThreadFactory", "java/lang/Thread", "java/lang/Runnable",
		"java/util/concurrent/Callable", "java/util/function/Function",
		"java/util/concurrent/ExecutionException", "java/util/concurrent/TimeoutException",
		"java/util/NoSuchElementException", "java/lang/IllegalStateException",
		"java/lang/InterruptedException", "java/lang/AutoCloseable",
		"java/time/Instant", "java/util/Optional",
		"jc/Subtask", "jc/Task", "jc/VirtualThreadBuilder", "jc/PlatformThreadBuilder",
	}
	for _, owner := range []string{
		"java/util/concurrent/StructuredTaskScope",
		"java/util/concurrent/StructuredTaskScope$ShutdownOnFailure",
		"java/util/concurrent/StructuredTaskScope$ShutdownOnSuccess",
	} {
		add(owner, "<init>", "()V",
			&Intrinsic{Sym: "jc_scope_init", Ret: "void", Params: []string{"i64", "i64", "i64"},
				Extra: []string{"i64 0", "i64 0"}, Instance: true, Requires: scopeReq})
		add(owner, "<init>", "(Ljava/lang/String;Ljava/util/concurrent/ThreadFactory;)V",
			&Intrinsic{Sym: "jc_scope_init", Ret: "void", Params: []string{"i64", "i64", "i64"},
				Instance: true, Requires: scopeReq})
	}
	add("java/util/concurrent/StructuredTaskScope", "fork",
		"(Ljava/util/concurrent/Callable;)Ljava/util/concurrent/StructuredTaskScope$Subtask;",
		&Intrinsic{Sym: "jc_scope_fork", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: scopeReq})
	joins := []struct {
		owner   string
		retDesc string
	}{
		{"java/util/concurrent/StructuredTaskScope", "Ljava/util/concurrent/StructuredTaskScope;"},
		{"java/util/concurrent/StructuredTaskScope$ShutdownOnFailure", "Ljava/util/concurrent/StructuredTaskScope$ShutdownOnFailure;"},
		{"java/util/concurrent/StructuredTaskScope$ShutdownOnSuccess", "Ljava/util/concurrent/StructuredTaskScope$ShutdownOnSuccess;"},
	}
	for _, j := range joins {
		add(j.owner, "join", "()"+j.retDesc,
			&Intrinsic{Sym: "jc_scope_join", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: scopeReq})
		add(j.owner, "joinUntil", "(Ljava/time/Instant;)"+j.retDesc,
			&Intrinsic{Sym: "jc_scope_joinUntil", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: scopeReq})
	}
	scopeInst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: scopeReq})
	}
	scopeInst("java/util/concurrent/StructuredTaskScope", "shutdown", "()V", "jc_scope_shutdown", "void")
	scopeInst("java/util/concurrent/StructuredTaskScope", "isShutdown", "()Z", "jc_scope_isShutdown", "i32")
	scopeInst("java/util/concurrent/StructuredTaskScope", "close", "()V", "jc_scope_close", "void")
	scopeInst("java/util/concurrent/StructuredTaskScope", "ensureOwnerAndJoined", "()V", "jc_scope_ensureOwnerAndJoined", "void")
	scopeInst("java/util/concurrent/StructuredTaskScope", "toString", "()Ljava/lang/String;", "jc_scope_toString", "i64")

	fail := "java/util/concurrent/StructuredTaskScope$ShutdownOnFailure"
	scopeInst(fail, "exception", "()Ljava/util/Optional;", "jc_scope_exception", "i64")
	scopeInst(fail, "throwIfFailed", "()V", "jc_scope_throwIfFailed", "void")
	scopeInst(fail, "throwIfFailed", "(Ljava/util/function/Function;)V", "jc_scope_throwIfFailedFn", "void", "i64")
	succ := "java/util/concurrent/StructuredTaskScope$ShutdownOnSuccess"
	scopeInst(succ, "result", "()Ljava/lang/Object;", "jc_scope_result", "i64")
	scopeInst(succ, "result", "(Ljava/util/function/Function;)Ljava/lang/Object;", "jc_scope_resultFn", "i64", "i64")

	sub := "java/util/concurrent/StructuredTaskScope$Subtask"
	subInst := func(name, desc, sym, ret string) {
		add(sub, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: []string{"i64"}, Instance: true, Requires: scopeReq})
	}
	subInst("task", "()Ljava/util/concurrent/Callable;", "jc_subtask_task", "i64")
	subInst("state", "()Ljava/util/concurrent/StructuredTaskScope$Subtask$State;", "jc_subtask_state", "i64")
	subInst("get", "()Ljava/lang/Object;", "jc_subtask_get", "i64")
	subInst("exception", "()Ljava/lang/Throwable;", "jc_subtask_exception", "i64")

	st := "java/util/concurrent/StructuredTaskScope$Subtask$State"
	add(st, "values", "()[Ljava/util/concurrent/StructuredTaskScope$Subtask$State;",
		&Intrinsic{Sym: "jc_subtask_state_values", Ret: "i64",
			Requires: []string{"[Ljava/util/concurrent/StructuredTaskScope$Subtask$State;", st}})
	add(st, "valueOf", "(Ljava/lang/String;)Ljava/util/concurrent/StructuredTaskScope$Subtask$State;",
		&Intrinsic{Sym: "jc_subtask_state_valueOf", Ret: "i64", Params: []string{"i64"},
			Requires: []string{st, "java/lang/IllegalArgumentException"}})
	stateInst := func(name, desc, sym, ret string) {
		add(st, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: []string{"i64"}, Instance: true, Requires: []string{st}})
	}
	stateInst("name", "()Ljava/lang/String;", "jc_enum_name", "i64")
	stateInst("toString", "()Ljava/lang/String;", "jc_enum_name", "i64")
	stateInst("ordinal", "()I", "jc_enum_ordinal", "i32")
	stateInst("compareTo", "(Ljava/lang/Enum;)I", "jc_enum_compareTo", "i32")

	svReq := []string{
		"java/lang/ScopedValue", "java/lang/ScopedValue$Carrier",
		"java/util/concurrent/Callable", "java/util/function/Supplier",
		"java/lang/Runnable", "java/util/NoSuchElementException",
		"java/lang/NullPointerException",
	}
	sv := "java/lang/ScopedValue"
	svCarrier := "java/lang/ScopedValue$Carrier"
	add(sv, "newInstance", "()Ljava/lang/ScopedValue;",
		&Intrinsic{Sym: "jc_sv_newInstance", Ret: "i64", Requires: svReq})
	add(sv, "get", "()Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_sv_get", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: svReq})
	add(sv, "isBound", "()Z",
		&Intrinsic{Sym: "jc_sv_isBound", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: svReq})
	add(sv, "orElse", "(Ljava/lang/Object;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_sv_orElse", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: svReq})
	add(sv, "orElseThrow", "(Ljava/util/function/Supplier;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_sv_orElseThrow", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: svReq})
	add(sv, "hashCode", "()I",
		&Intrinsic{Sym: "jc_sv_hashCode", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: svReq})
	add(sv, "where", "(Ljava/lang/ScopedValue;Ljava/lang/Object;)Ljava/lang/ScopedValue$Carrier;",
		&Intrinsic{Sym: "jc_sv_where", Ret: "i64", Params: []string{"i64", "i64"}, Requires: svReq})
	add(sv, "callWhere", "(Ljava/lang/ScopedValue;Ljava/lang/Object;Ljava/util/concurrent/Callable;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_sv_callWhere", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Requires: svReq})
	add(sv, "getWhere", "(Ljava/lang/ScopedValue;Ljava/lang/Object;Ljava/util/function/Supplier;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_sv_getWhere", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Requires: svReq})
	add(sv, "runWhere", "(Ljava/lang/ScopedValue;Ljava/lang/Object;Ljava/lang/Runnable;)V",
		&Intrinsic{Sym: "jc_sv_runWhere", Ret: "void", Params: []string{"i64", "i64", "i64"}, Requires: svReq})
	add(svCarrier, "where", "(Ljava/lang/ScopedValue;Ljava/lang/Object;)Ljava/lang/ScopedValue$Carrier;",
		&Intrinsic{Sym: "jc_sv_carrier_where", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: svReq})
	add(svCarrier, "get", "(Ljava/lang/ScopedValue;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_sv_carrier_get", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: svReq})
	add(svCarrier, "get", "(Ljava/util/function/Supplier;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_sv_carrier_getSupplier", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: svReq})
	add(svCarrier, "call", "(Ljava/util/concurrent/Callable;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_sv_carrier_call", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: svReq})
	add(svCarrier, "run", "(Ljava/lang/Runnable;)V",
		&Intrinsic{Sym: "jc_sv_carrier_run", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: svReq})
}
