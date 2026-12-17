package compile

// JNA (com.sun.jna) compatibility surface. NativeLibrary/Function, Pointer,
// Memory and the common by-reference wrappers are backed by runtime/jc_jna.c,
// which resolves symbols with dlsym and calls them through the portable C ABI
// bridge. Native.load returns a dynamic proxy whose InvocationHandler calls
// the mapped native function by descriptor.

func init() {
	for name, def := range map[string]builtinDef{
		"com/sun/jna/Library":  {Name: "com/sun/jna/Library", Super: "java/lang/Object", IsIface: true},
		"com/sun/jna/Callback": {Name: "com/sun/jna/Callback", Super: "java/lang/Object", IsIface: true},

		"com/sun/jna/Pointer": {Name: "com/sun/jna/Pointer", Super: "java/lang/Object", Size: 16,
			Fields: map[string]int{"peerJ": 8}},
		"com/sun/jna/Function": {Name: "com/sun/jna/Function", Super: "com/sun/jna/Pointer", Size: 24,
			Fields: map[string]int{"nameLjava/lang/String;": 16}},
		"com/sun/jna/Memory": {Name: "com/sun/jna/Memory", Super: "com/sun/jna/Pointer", Size: 24,
			Fields: map[string]int{"sizeJ": 16}},

		"com/sun/jna/NativeLibrary": {Name: "com/sun/jna/NativeLibrary", Super: "java/lang/Object", Size: 24,
			Fields: map[string]int{"handleJ": 8, "nameLjava/lang/String;": 16}},
		"com/sun/jna/JnaHandler": {Name: "com/sun/jna/JnaHandler", Super: "java/lang/Object", Size: 24,
			Fields: map[string]int{"handleJ": 8, "nameLjava/lang/String;": 16}},

		"com/sun/jna/Native": {Name: "com/sun/jna/Native", Super: "java/lang/Object", Size: 8},

		"com/sun/jna/ptr/PointerType": {Name: "com/sun/jna/ptr/PointerType", Super: "java/lang/Object", Size: 16,
			Fields: map[string]int{"pointerLcom/sun/jna/Pointer;": 8}},
		"com/sun/jna/NativeLong": {Name: "com/sun/jna/NativeLong", Super: "java/lang/Number", Size: 16,
			Fields: map[string]int{"valueJ": 8}},

		"com/sun/jna/ptr/ByReference":           {Name: "com/sun/jna/ptr/ByReference", Super: "com/sun/jna/ptr/PointerType", Size: 16},
		"com/sun/jna/ptr/PointerByReference":    {Name: "com/sun/jna/ptr/PointerByReference", Super: "com/sun/jna/ptr/ByReference", Size: 16},
		"com/sun/jna/ptr/ByteByReference":       {Name: "com/sun/jna/ptr/ByteByReference", Super: "com/sun/jna/ptr/ByReference", Size: 16},
		"com/sun/jna/ptr/ShortByReference":      {Name: "com/sun/jna/ptr/ShortByReference", Super: "com/sun/jna/ptr/ByReference", Size: 16},
		"com/sun/jna/ptr/IntByReference":        {Name: "com/sun/jna/ptr/IntByReference", Super: "com/sun/jna/ptr/ByReference", Size: 16},
		"com/sun/jna/ptr/LongByReference":       {Name: "com/sun/jna/ptr/LongByReference", Super: "com/sun/jna/ptr/ByReference", Size: 16},
		"com/sun/jna/ptr/FloatByReference":      {Name: "com/sun/jna/ptr/FloatByReference", Super: "com/sun/jna/ptr/ByReference", Size: 16},
		"com/sun/jna/ptr/DoubleByReference":     {Name: "com/sun/jna/ptr/DoubleByReference", Super: "com/sun/jna/ptr/ByReference", Size: 16},
		"com/sun/jna/ptr/NativeLongByReference": {Name: "com/sun/jna/ptr/NativeLongByReference", Super: "com/sun/jna/ptr/ByReference", Size: 16},
	} {
		builtinDefs[name] = def
	}
	builtinIfaces["com/sun/jna/JnaHandler"] = []string{"java/lang/reflect/InvocationHandler"}

	staticKinds["com/sun/jna/Pointer.NULL"] = "lit_0"
	staticKinds["com/sun/jna/Native.POINTER_SIZE"] = "lit_8"
	staticKinds["com/sun/jna/Native.LONG_SIZE"] = "lit_8"
	staticKinds["com/sun/jna/Native.WCHAR_SIZE"] = "lit_4"
	staticKinds["com/sun/jna/Native.SIZE_T_SIZE"] = "lit_8"
	staticKinds["com/sun/jna/Native.BOOL_SIZE"] = "lit_4"
	staticKinds["com/sun/jna/NativeLong.SIZE"] = "lit_8"
	staticKinds["com/sun/jna/Function.MAX_NARGS"] = "lit_64"
	staticKinds["com/sun/jna/Function.C_CONVENTION"] = "lit_0"
	staticKinds["com/sun/jna/Function.ALT_CONVENTION"] = "lit_1"
	staticKinds["com/sun/jna/Function.THROW_LAST_ERROR"] = "lit_2"
	staticKinds["com/sun/jna/Function.USE_VARARGS"] = "lit_4"
	staticKinds["com/sun/jna/Structure.ALIGN_DEFAULT"] = "lit_0"
	staticKinds["com/sun/jna/Structure.ALIGN_NONE"] = "lit_1"
	staticKinds["com/sun/jna/Structure.ALIGN_GNUC"] = "lit_2"
	staticKinds["com/sun/jna/Structure.ALIGN_MSVC"] = "lit_3"

	m := intrinsics
	jnaRuntimeReq := []string{
		"java/lang/UnsatisfiedLinkError",
		"java/lang/IllegalArgumentException",
		"java/lang/IndexOutOfBoundsException",
	}
	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		req := make([]string, 0, len(in.Requires)+len(jnaRuntimeReq))
		req = append(req, in.Requires...)
		for _, r := range jnaRuntimeReq {
			seen := false
			for _, existing := range req {
				if existing == r {
					seen = true
					break
				}
			}
			if !seen {
				req = append(req, r)
			}
		}
		in.Requires = req
		m[intKey(owner, name, desc)] = in
	}
	stat := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params})
	}
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true})
	}
	instx := func(owner, name, desc, sym, ret string, params, extra []string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Extra: extra})
	}

	// Native.load/loadLibrary: dynamic proxy backed by a JnaHandler.
	jnaLoadReq := []string{
		"com/sun/jna/JnaHandler", "com/sun/jna/Library",
		"java/lang/reflect/Proxy", "java/lang/reflect/InvocationHandler",
		"java/lang/reflect/Method", "java/lang/Class", "java/lang/String",
	}
	load := func(name, desc, sym, ret string, params ...string) {
		add("com/sun/jna/Native", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: params, Requires: jnaLoadReq})
	}
	load("load", "(Ljava/lang/String;Ljava/lang/Class;)Lcom/sun/jna/Library;", "jc_jna_native_load2", "i64", "i64", "i64")
	load("load", "(Ljava/lang/Class;)Lcom/sun/jna/Library;", "jc_jna_native_load1", "i64", "i64")
	load("load", "(Ljava/lang/String;Ljava/lang/Class;Ljava/util/Map;)Lcom/sun/jna/Library;", "jc_jna_native_load3", "i64", "i64", "i64", "i64")
	load("load", "(Ljava/lang/Class;Ljava/util/Map;)Lcom/sun/jna/Library;", "jc_jna_native_load2_map", "i64", "i64", "i64")
	load("loadLibrary", "(Ljava/lang/String;Ljava/lang/Class;)Ljava/lang/Object;", "jc_jna_native_load2", "i64", "i64", "i64")
	load("loadLibrary", "(Ljava/lang/Class;)Ljava/lang/Object;", "jc_jna_native_load1", "i64", "i64")
	load("loadLibrary", "(Ljava/lang/String;Ljava/lang/Class;Ljava/util/Map;)Ljava/lang/Object;", "jc_jna_native_load3", "i64", "i64", "i64", "i64")
	load("loadLibrary", "(Ljava/lang/Class;Ljava/util/Map;)Ljava/lang/Object;", "jc_jna_native_load2_map", "i64", "i64", "i64")
	stat("com/sun/jna/Native", "getLastError", "()I", "jc_jna_native_getLastError", "i32")
	stat("com/sun/jna/Native", "setLastError", "(I)V", "jc_jna_native_setLastError", "void", "i32")
	stat("com/sun/jna/Native", "getNativeSize", "(Ljava/lang/Class;)I", "jc_jna_native_getNativeSize", "i32", "i64")
	stat("com/sun/jna/Native", "isSupportedNativeType", "(Ljava/lang/Class;)Z", "jc_jna_native_isSupportedNativeType", "i32", "i64")

	// NativeLibrary.
	stat("com/sun/jna/NativeLibrary", "getInstance", "(Ljava/lang/String;)Lcom/sun/jna/NativeLibrary;", "jc_jna_library_get_instance", "i64", "i64")
	stat("com/sun/jna/NativeLibrary", "getInstance", "(Ljava/lang/String;Ljava/lang/ClassLoader;)Lcom/sun/jna/NativeLibrary;", "jc_jna_library_get_instance", "i64", "i64")
	stat("com/sun/jna/NativeLibrary", "getInstance", "(Ljava/lang/String;Ljava/util/Map;)Lcom/sun/jna/NativeLibrary;", "jc_jna_library_get_instance", "i64", "i64")
	stat("com/sun/jna/NativeLibrary", "getProcess", "()Lcom/sun/jna/NativeLibrary;", "jc_jna_library_get_process", "i64")
	stat("com/sun/jna/NativeLibrary", "getProcess", "(Ljava/util/Map;)Lcom/sun/jna/NativeLibrary;", "jc_jna_library_get_process", "i64")
	inst("com/sun/jna/NativeLibrary", "getFunction", "(Ljava/lang/String;)Lcom/sun/jna/Function;", "jc_jna_library_get_function", "i64", "i64")
	inst("com/sun/jna/NativeLibrary", "getFunction", "(Ljava/lang/String;I)Lcom/sun/jna/Function;", "jc_jna_library_get_function", "i64", "i64")
	inst("com/sun/jna/NativeLibrary", "getFunction", "(Ljava/lang/String;ILjava/lang/String;)Lcom/sun/jna/Function;", "jc_jna_library_get_function_enc", "i64", "i64", "i32", "i64")
	inst("com/sun/jna/NativeLibrary", "getGlobalVariableAddress", "(Ljava/lang/String;)Lcom/sun/jna/Pointer;", "jc_jna_library_get_global", "i64", "i64")
	inst("com/sun/jna/NativeLibrary", "getName", "()Ljava/lang/String;", "jc_jna_library_getName", "i64")
	inst("com/sun/jna/NativeLibrary", "toString", "()Ljava/lang/String;", "jc_jna_library_getName", "i64")
	inst("com/sun/jna/NativeLibrary", "close", "()V", "jc_jna_noop", "void")
	inst("com/sun/jna/NativeLibrary", "dispose", "()V", "jc_jna_noop", "void")

	// Function.
	stat("com/sun/jna/Function", "getFunction", "(Ljava/lang/String;Ljava/lang/String;)Lcom/sun/jna/Function;", "jc_jna_function_get2", "i64", "i64", "i64")
	stat("com/sun/jna/Function", "getFunction", "(Ljava/lang/String;Ljava/lang/String;I)Lcom/sun/jna/Function;", "jc_jna_function_get3", "i64", "i64", "i64", "i32")
	stat("com/sun/jna/Function", "getFunction", "(Ljava/lang/String;Ljava/lang/String;ILjava/lang/String;)Lcom/sun/jna/Function;", "jc_jna_function_get4", "i64", "i64", "i64", "i32", "i64")
	inst("com/sun/jna/Function", "getName", "()Ljava/lang/String;", "jc_jna_function_getName", "i64")
	inst("com/sun/jna/Function", "invokeInt", "([Ljava/lang/Object;)I", "jc_jna_function_invoke_int", "i32", "i64")
	inst("com/sun/jna/Function", "invokeLong", "([Ljava/lang/Object;)J", "jc_jna_function_invoke_long", "i64", "i64")
	inst("com/sun/jna/Function", "invokeFloat", "([Ljava/lang/Object;)F", "jc_jna_function_invoke_float", "i64", "i64")
	inst("com/sun/jna/Function", "invokeDouble", "([Ljava/lang/Object;)D", "jc_jna_function_invoke_double", "i64", "i64")
	inst("com/sun/jna/Function", "invokePointer", "([Ljava/lang/Object;)Lcom/sun/jna/Pointer;", "jc_jna_function_invoke_pointer", "i64", "i64")
	inst("com/sun/jna/Function", "invokeString", "([Ljava/lang/Object;Z)Ljava/lang/String;", "jc_jna_function_invoke_string", "i64", "i64", "i32")
	inst("com/sun/jna/Function", "invokeObject", "([Ljava/lang/Object;)Ljava/lang/Object;", "jc_jna_function_invoke_pointer", "i64", "i64")
	inst("com/sun/jna/Function", "invokeVoid", "([Ljava/lang/Object;)V", "jc_jna_function_invoke_void", "void", "i64")
	inst("com/sun/jna/Function", "invoke", "([Ljava/lang/Object;)V", "jc_jna_function_invoke_void", "void", "i64")
	inst("com/sun/jna/Function", "invoke", "(Ljava/lang/Class;[Ljava/lang/Object;)Ljava/lang/Object;", "jc_jna_function_invoke_class", "i64", "i64", "i64")
	inst("com/sun/jna/Function", "invoke", "(Ljava/lang/Class;[Ljava/lang/Object;Ljava/util/Map;)Ljava/lang/Object;", "jc_jna_function_invoke_class3", "i64", "i64", "i64", "i64")
	inst("com/sun/jna/Function", "toString", "()Ljava/lang/String;", "jc_jna_function_toString", "i64")

	// Pointer.
	inst("com/sun/jna/Pointer", "<init>", "(J)V", "jc_jna_pointer_init", "void", "i64")
	stat("com/sun/jna/Pointer", "createConstant", "(J)Lcom/sun/jna/Pointer;", "jc_jna_pointer_create", "i64", "i64")
	stat("com/sun/jna/Pointer", "createConstant", "(I)Lcom/sun/jna/Pointer;", "jc_jna_pointer_create_i", "i64", "i32")
	stat("com/sun/jna/Pointer", "nativeValue", "(Lcom/sun/jna/Pointer;)J", "jc_jna_pointer_nativeValue", "i64", "i64")
	inst("com/sun/jna/Pointer", "share", "(J)Lcom/sun/jna/Pointer;", "jc_jna_pointer_share", "i64", "i64")
	inst("com/sun/jna/Pointer", "share", "(JJ)Lcom/sun/jna/Pointer;", "jc_jna_pointer_share_len", "i64", "i64", "i64")
	inst("com/sun/jna/Pointer", "equals", "(Ljava/lang/Object;)Z", "jc_jna_pointer_equals", "i32", "i64")
	inst("com/sun/jna/Pointer", "hashCode", "()I", "jc_jna_pointer_hashCode", "i32")
	inst("com/sun/jna/Pointer", "toString", "()Ljava/lang/String;", "jc_jna_pointer_toString", "i64")
	inst("com/sun/jna/Pointer", "clear", "(J)V", "jc_jna_pointer_clear", "void", "i64")
	inst("com/sun/jna/Pointer", "setMemory", "(JJB)V", "jc_jna_pointer_setMemory", "void", "i64", "i64", "i32")
	inst("com/sun/jna/Pointer", "getByte", "(J)B", "jc_jna_pointer_getByte", "i32", "i64")
	inst("com/sun/jna/Pointer", "getShort", "(J)S", "jc_jna_pointer_getShort", "i32", "i64")
	inst("com/sun/jna/Pointer", "getChar", "(J)C", "jc_jna_pointer_getChar", "i32", "i64")
	inst("com/sun/jna/Pointer", "getInt", "(J)I", "jc_jna_pointer_getInt", "i32", "i64")
	inst("com/sun/jna/Pointer", "getLong", "(J)J", "jc_jna_pointer_getLong", "i64", "i64")
	inst("com/sun/jna/Pointer", "getFloat", "(J)F", "jc_jna_pointer_getFloat", "i64", "i64")
	inst("com/sun/jna/Pointer", "getDouble", "(J)D", "jc_jna_pointer_getDouble", "i64", "i64")
	inst("com/sun/jna/Pointer", "getPointer", "(J)Lcom/sun/jna/Pointer;", "jc_jna_pointer_getPointer", "i64", "i64")
	inst("com/sun/jna/Pointer", "getString", "(J)Ljava/lang/String;", "jc_jna_pointer_getString", "i64", "i64")
	inst("com/sun/jna/Pointer", "getString", "(JLjava/lang/String;)Ljava/lang/String;", "jc_jna_pointer_getString_enc", "i64", "i64", "i64")
	inst("com/sun/jna/Pointer", "setByte", "(JB)V", "jc_jna_pointer_setByte", "void", "i64", "i32")
	inst("com/sun/jna/Pointer", "setShort", "(JS)V", "jc_jna_pointer_setShort", "void", "i64", "i32")
	inst("com/sun/jna/Pointer", "setChar", "(JC)V", "jc_jna_pointer_setChar", "void", "i64", "i32")
	inst("com/sun/jna/Pointer", "setInt", "(JI)V", "jc_jna_pointer_setInt", "void", "i64", "i32")
	inst("com/sun/jna/Pointer", "setLong", "(JJ)V", "jc_jna_pointer_setLong", "void", "i64", "i64")
	inst("com/sun/jna/Pointer", "setFloat", "(JF)V", "jc_jna_pointer_setFloat", "void", "i64", "i64")
	inst("com/sun/jna/Pointer", "setDouble", "(JD)V", "jc_jna_pointer_setDouble", "void", "i64", "i64")
	inst("com/sun/jna/Pointer", "setPointer", "(JLcom/sun/jna/Pointer;)V", "jc_jna_pointer_setPointer", "void", "i64", "i64")
	inst("com/sun/jna/Pointer", "setString", "(JLjava/lang/String;)V", "jc_jna_pointer_setString", "void", "i64", "i64")
	inst("com/sun/jna/Pointer", "setString", "(JLjava/lang/String;Ljava/lang/String;)V", "jc_jna_pointer_setString_enc", "void", "i64", "i64", "i64")
	readWriteReq := []string{"com/sun/jna/Pointer"}
	_ = readWriteReq
	for _, ty := range []struct{ desc, name string }{
		{"B", "byte"}, {"S", "short"}, {"C", "char"}, {"I", "int"},
		{"J", "long"}, {"F", "float"}, {"D", "double"},
	} {
		inst("com/sun/jna/Pointer", "read", "(J["+ty.desc+"II)V", "jc_jna_pointer_read_arr", "void", "i64", "i64", "i32", "i32")
		inst("com/sun/jna/Pointer", "write", "(J["+ty.desc+"II)V", "jc_jna_pointer_write_arr", "void", "i64", "i64", "i32", "i32")
	}
	inst("com/sun/jna/Pointer", "read", "(J[Lcom/sun/jna/Pointer;II)V", "jc_jna_pointer_read_arr", "void", "i64", "i64", "i32", "i32")
	inst("com/sun/jna/Pointer", "write", "(J[Lcom/sun/jna/Pointer;II)V", "jc_jna_pointer_write_arr", "void", "i64", "i64", "i32", "i32")
	inst("com/sun/jna/Pointer", "getByteArray", "(JI)[B", "jc_jna_pointer_get_array", "i64", "i64", "i32")
	inst("com/sun/jna/Pointer", "getCharArray", "(JI)[C", "jc_jna_pointer_get_array_c", "i64", "i64", "i32")
	inst("com/sun/jna/Pointer", "getShortArray", "(JI)[S", "jc_jna_pointer_get_array_s", "i64", "i64", "i32")
	inst("com/sun/jna/Pointer", "getIntArray", "(JI)[I", "jc_jna_pointer_get_array_i", "i64", "i64", "i32")
	inst("com/sun/jna/Pointer", "getLongArray", "(JI)[J", "jc_jna_pointer_get_array_l", "i64", "i64", "i32")
	inst("com/sun/jna/Pointer", "getFloatArray", "(JI)[F", "jc_jna_pointer_get_array_f", "i64", "i64", "i32")
	inst("com/sun/jna/Pointer", "getDoubleArray", "(JI)[D", "jc_jna_pointer_get_array_d", "i64", "i64", "i32")

	// Memory.
	inst("com/sun/jna/Memory", "<init>", "(J)V", "jc_jna_memory_init", "void", "i64")
	inst("com/sun/jna/Memory", "<init>", "(JZ)V", "jc_jna_memory_init_flag", "void", "i64", "i32")
	inst("com/sun/jna/Memory", "close", "()V", "jc_jna_memory_close", "void")
	inst("com/sun/jna/Memory", "dispose", "()V", "jc_jna_memory_close", "void")
	inst("com/sun/jna/Memory", "clear", "()V", "jc_jna_memory_clear", "void")
	inst("com/sun/jna/Memory", "size", "()J", "jc_jna_memory_size", "i64")
	inst("com/sun/jna/Memory", "valid", "()Z", "jc_jna_memory_valid", "i32")
	inst("com/sun/jna/Memory", "toString", "()Ljava/lang/String;", "jc_jna_pointer_toString", "i64")

	// PointerType / ByReference wrappers.
	inst("com/sun/jna/ptr/PointerType", "getPointer", "()Lcom/sun/jna/Pointer;", "jc_jna_pointertype_get", "i64")
	inst("com/sun/jna/ptr/ByReference", "<init>", "(I)V", "jc_jna_byref_init", "void", "i32")

	instx("com/sun/jna/ptr/PointerByReference", "<init>", "()V", "jc_jna_pointerbyref_init", "void", []string{"i64"}, []string{"i64 0"})
	inst("com/sun/jna/ptr/PointerByReference", "<init>", "(Lcom/sun/jna/Pointer;)V", "jc_jna_pointerbyref_init", "void", "i64")
	inst("com/sun/jna/ptr/PointerByReference", "getValue", "()Lcom/sun/jna/Pointer;", "jc_jna_pointerbyref_get", "i64")
	inst("com/sun/jna/ptr/PointerByReference", "setValue", "(Lcom/sun/jna/Pointer;)V", "jc_jna_pointerbyref_set", "void", "i64")

	instx("com/sun/jna/ptr/IntByReference", "<init>", "()V", "jc_jna_intbyref_init", "void", []string{"i32"}, []string{"i32 0"})
	inst("com/sun/jna/ptr/IntByReference", "<init>", "(I)V", "jc_jna_intbyref_init", "void", "i32")
	inst("com/sun/jna/ptr/IntByReference", "getValue", "()I", "jc_jna_intbyref_get", "i32")
	inst("com/sun/jna/ptr/IntByReference", "setValue", "(I)V", "jc_jna_intbyref_set", "void", "i32")

	instx("com/sun/jna/ptr/LongByReference", "<init>", "()V", "jc_jna_longbyref_init", "void", []string{"i64"}, []string{"i64 0"})
	inst("com/sun/jna/ptr/LongByReference", "<init>", "(J)V", "jc_jna_longbyref_init", "void", "i64")
	inst("com/sun/jna/ptr/LongByReference", "getValue", "()J", "jc_jna_longbyref_get", "i64")
	inst("com/sun/jna/ptr/LongByReference", "setValue", "(J)V", "jc_jna_longbyref_set", "void", "i64")

	instx("com/sun/jna/ptr/ByteByReference", "<init>", "()V", "jc_jna_bytebyref_init", "void", []string{"i32"}, []string{"i32 0"})
	inst("com/sun/jna/ptr/ByteByReference", "<init>", "(B)V", "jc_jna_bytebyref_init", "void", "i32")
	inst("com/sun/jna/ptr/ByteByReference", "getValue", "()B", "jc_jna_bytebyref_get", "i32")
	inst("com/sun/jna/ptr/ByteByReference", "setValue", "(B)V", "jc_jna_bytebyref_set", "void", "i32")

	instx("com/sun/jna/ptr/ShortByReference", "<init>", "()V", "jc_jna_shortbyref_init", "void", []string{"i32"}, []string{"i32 0"})
	inst("com/sun/jna/ptr/ShortByReference", "<init>", "(S)V", "jc_jna_shortbyref_init", "void", "i32")
	inst("com/sun/jna/ptr/ShortByReference", "getValue", "()S", "jc_jna_shortbyref_get", "i32")
	inst("com/sun/jna/ptr/ShortByReference", "setValue", "(S)V", "jc_jna_shortbyref_set", "void", "i32")

	instx("com/sun/jna/ptr/FloatByReference", "<init>", "()V", "jc_jna_floatbyref_init", "void", []string{"i64"}, []string{"i64 0"})
	inst("com/sun/jna/ptr/FloatByReference", "<init>", "(F)V", "jc_jna_floatbyref_init", "void", "i64")
	inst("com/sun/jna/ptr/FloatByReference", "getValue", "()F", "jc_jna_floatbyref_get", "i64")
	inst("com/sun/jna/ptr/FloatByReference", "setValue", "(F)V", "jc_jna_floatbyref_set", "void", "i64")

	instx("com/sun/jna/ptr/DoubleByReference", "<init>", "()V", "jc_jna_doublebyref_init", "void", []string{"i64"}, []string{"i64 0"})
	inst("com/sun/jna/ptr/DoubleByReference", "<init>", "(D)V", "jc_jna_doublebyref_init", "void", "i64")
	inst("com/sun/jna/ptr/DoubleByReference", "getValue", "()D", "jc_jna_doublebyref_get", "i64")
	inst("com/sun/jna/ptr/DoubleByReference", "setValue", "(D)V", "jc_jna_doublebyref_set", "void", "i64")

	instx("com/sun/jna/ptr/NativeLongByReference", "<init>", "()V", "jc_jna_nlbyref_init", "void", []string{"i64"}, []string{"i64 0"})
	inst("com/sun/jna/ptr/NativeLongByReference", "<init>", "(Lcom/sun/jna/NativeLong;)V", "jc_jna_nlbyref_init", "void", "i64")
	inst("com/sun/jna/ptr/NativeLongByReference", "getValue", "()Lcom/sun/jna/NativeLong;", "jc_jna_nlbyref_get", "i64")
	inst("com/sun/jna/ptr/NativeLongByReference", "setValue", "(Lcom/sun/jna/NativeLong;)V", "jc_jna_nlbyref_set", "void", "i64")

	// NativeLong.
	instx("com/sun/jna/NativeLong", "<init>", "()V", "jc_jna_nativelong_init", "void", []string{"i64"}, []string{"i64 0"})
	inst("com/sun/jna/NativeLong", "<init>", "(J)V", "jc_jna_nativelong_init", "void", "i64")
	inst("com/sun/jna/NativeLong", "<init>", "(JZ)V", "jc_jna_nativelong_init_flag", "void", "i64", "i32")
	inst("com/sun/jna/NativeLong", "longValue", "()J", "jc_jna_nativelong_long", "i64")
	inst("com/sun/jna/NativeLong", "intValue", "()I", "jc_jna_nativelong_int", "i32")
	inst("com/sun/jna/NativeLong", "toString", "()Ljava/lang/String;", "jc_jna_nativelong_toString", "i64")
	inst("com/sun/jna/NativeLong", "equals", "(Ljava/lang/Object;)Z", "jc_jna_nativelong_equals", "i32", "i64")
	inst("com/sun/jna/NativeLong", "hashCode", "()I", "jc_jna_nativelong_int", "i32")
}
