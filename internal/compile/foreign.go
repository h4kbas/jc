package compile

import "strconv"

// Foreign Function & Memory API (java.lang.foreign) compatibility surface.
// Runtime state lives in runtime/jc_ffm.c; native calls use jc_abi_call and
// upcalls use per-closure executable trampolines on the host ABI.

func init() {
	ffmClasses := []string{
		"java/lang/foreign/Arena",
		"java/lang/foreign/SegmentAllocator",
		"java/lang/foreign/MemorySegment",
		"java/lang/foreign/MemorySegment$Scope",
		"java/lang/foreign/Linker",
		"java/lang/foreign/Linker$Option",
		"java/lang/foreign/SymbolLookup",
		"java/lang/foreign/FunctionDescriptor",
		"java/lang/foreign/MemoryLayout",
		"java/lang/foreign/MemoryLayout$PathElement",
		"java/lang/foreign/ValueLayout",
		"java/lang/foreign/AddressLayout",
		"java/lang/foreign/ValueLayout$OfByte",
		"java/lang/foreign/ValueLayout$OfBoolean",
		"java/lang/foreign/ValueLayout$OfChar",
		"java/lang/foreign/ValueLayout$OfShort",
		"java/lang/foreign/ValueLayout$OfInt",
		"java/lang/foreign/ValueLayout$OfLong",
		"java/lang/foreign/ValueLayout$OfFloat",
		"java/lang/foreign/ValueLayout$OfDouble",
		"java/lang/foreign/SequenceLayout",
		"java/lang/foreign/GroupLayout",
		"java/lang/foreign/StructLayout",
		"java/lang/foreign/UnionLayout",
		"java/lang/foreign/PaddingLayout",
	}
	for _, name := range ffmClasses {
		builtinDefs[name] = builtinDef{Name: name, Super: "java/lang/Object", IsIface: true, Size: 16}
	}
	builtinIfaces["java/lang/foreign/Arena"] = []string{"java/lang/foreign/SegmentAllocator", "java/lang/AutoCloseable"}
	builtinIfaces["java/lang/foreign/ValueLayout"] = []string{"java/lang/foreign/MemoryLayout"}
	builtinIfaces["java/lang/foreign/AddressLayout"] = []string{"java/lang/foreign/ValueLayout", "java/lang/foreign/MemoryLayout"}
	for _, name := range []string{
		"java/lang/foreign/ValueLayout$OfByte",
		"java/lang/foreign/ValueLayout$OfBoolean",
		"java/lang/foreign/ValueLayout$OfChar",
		"java/lang/foreign/ValueLayout$OfShort",
		"java/lang/foreign/ValueLayout$OfInt",
		"java/lang/foreign/ValueLayout$OfLong",
		"java/lang/foreign/ValueLayout$OfFloat",
		"java/lang/foreign/ValueLayout$OfDouble",
	} {
		builtinIfaces[name] = []string{"java/lang/foreign/ValueLayout", "java/lang/foreign/MemoryLayout"}
	}
	builtinIfaces["java/lang/foreign/SequenceLayout"] = []string{"java/lang/foreign/MemoryLayout"}
	builtinIfaces["java/lang/foreign/GroupLayout"] = []string{"java/lang/foreign/MemoryLayout"}
	builtinIfaces["java/lang/foreign/StructLayout"] = []string{"java/lang/foreign/GroupLayout", "java/lang/foreign/MemoryLayout"}
	builtinIfaces["java/lang/foreign/UnionLayout"] = []string{"java/lang/foreign/GroupLayout", "java/lang/foreign/MemoryLayout"}
	builtinIfaces["java/lang/foreign/PaddingLayout"] = []string{"java/lang/foreign/MemoryLayout"}

	layoutFields := []string{
		"ADDRESS", "JAVA_BYTE", "JAVA_BOOLEAN", "JAVA_CHAR", "JAVA_SHORT",
		"JAVA_INT", "JAVA_LONG", "JAVA_FLOAT", "JAVA_DOUBLE",
		"ADDRESS_UNALIGNED", "JAVA_CHAR_UNALIGNED", "JAVA_SHORT_UNALIGNED",
		"JAVA_INT_UNALIGNED", "JAVA_LONG_UNALIGNED", "JAVA_FLOAT_UNALIGNED",
		"JAVA_DOUBLE_UNALIGNED",
	}
	for i, n := range layoutFields {
		staticKinds["java/lang/foreign/ValueLayout."+n] = "ffm_layout_" + strconv.Itoa(i)
	}
	staticKinds["java/lang/foreign/MemorySegment.NULL"] = "ffm_null"

	m := intrinsics
	// Common classes needed by FFM runtime helpers when casting/creating values.
	ffmReq := []string{
		"java/lang/foreign/Arena", "java/lang/foreign/SegmentAllocator",
		"java/lang/foreign/MemorySegment", "java/lang/foreign/MemorySegment$Scope",
		"java/lang/foreign/Linker", "java/lang/foreign/Linker$Option",
		"java/lang/foreign/SymbolLookup", "java/lang/foreign/FunctionDescriptor",
		"java/lang/foreign/MemoryLayout", "java/lang/foreign/MemoryLayout$PathElement",
		"java/lang/foreign/ValueLayout", "java/lang/foreign/AddressLayout",
		"java/lang/foreign/ValueLayout$OfByte", "java/lang/foreign/ValueLayout$OfBoolean",
		"java/lang/foreign/ValueLayout$OfChar", "java/lang/foreign/ValueLayout$OfShort",
		"java/lang/foreign/ValueLayout$OfInt", "java/lang/foreign/ValueLayout$OfLong",
		"java/lang/foreign/ValueLayout$OfFloat", "java/lang/foreign/ValueLayout$OfDouble",
		"java/lang/foreign/SequenceLayout", "java/lang/foreign/GroupLayout",
		"java/lang/foreign/StructLayout", "java/lang/foreign/UnionLayout",
		"java/lang/foreign/PaddingLayout",
		"java/lang/Object", "java/lang/String", "java/lang/Class", "java/lang/Thread",
		"java/lang/IllegalArgumentException", "java/lang/IllegalStateException",
		"java/lang/IndexOutOfBoundsException", "java/lang/UnsupportedOperationException",
		"java/lang/NullPointerException", "java/lang/ClassCastException",
		"java/lang/UnsatisfiedLinkError", "java/lang/OutOfMemoryError",
		"java/lang/invoke/MethodHandle", "java/lang/invoke/MethodType", "java/lang/invoke/VarHandle",
		"java/nio/ByteOrder", "java/nio/ByteBuffer", "java/nio/Buffer",
		"java/util/Optional", "java/util/List", "java/util/ArrayList",
	}
	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		req := append([]string(nil), in.Requires...)
		seen := map[string]bool{}
		for _, r := range req {
			seen[r] = true
		}
		for _, r := range ffmReq {
			if !seen[r] {
				seen[r] = true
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
	inst("java/util/Optional", "orElseThrow", "()Ljava/lang/Object;", "jc_optional_get", "i64")
	inst("java/util/Optional", "orElseThrow", "(Ljava/util/function/Supplier;)Ljava/lang/Object;", "jc_ffm_optional_orElseThrow", "i64", "i64")

	// Layout constants (16 ids matching layoutFields).
	addExtraRuntimeDecl("jc_ffm_layout_const", "i64", "i32")
	addExtraRuntimeDecl("jc_ffm_null_segment", "i64")

	// ---- Linker ----
	stat("java/lang/foreign/Linker", "nativeLinker", "()Ljava/lang/foreign/Linker;", "jc_ffm_linker_native", "i64")
	inst("java/lang/foreign/Linker", "defaultLookup", "()Ljava/lang/foreign/SymbolLookup;", "jc_ffm_linker_default_lookup", "i64")
	inst("java/lang/foreign/Linker", "downcallHandle", "(Ljava/lang/foreign/MemorySegment;Ljava/lang/foreign/FunctionDescriptor;[Ljava/lang/foreign/Linker$Option;)Ljava/lang/invoke/MethodHandle;", "jc_ffm_linker_downcall_symbol", "i64", "i64", "i64", "i64")
	inst("java/lang/foreign/Linker", "downcallHandle", "(Ljava/lang/foreign/FunctionDescriptor;[Ljava/lang/foreign/Linker$Option;)Ljava/lang/invoke/MethodHandle;", "jc_ffm_linker_downcall_nosym", "i64", "i64", "i64")
	inst("java/lang/foreign/Linker", "upcallStub", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/foreign/FunctionDescriptor;Ljava/lang/foreign/Arena;[Ljava/lang/foreign/Linker$Option;)Ljava/lang/foreign/MemorySegment;", "jc_ffm_linker_upcall", "i64", "i64", "i64", "i64", "i64")
	stat("java/lang/foreign/Linker$Option", "firstVariadicArg", "(I)Ljava/lang/foreign/Linker$Option;", "jc_ffm_option_first_variadic", "i64", "i32")
	stat("java/lang/foreign/Linker$Option", "captureCallState", "([Ljava/lang/String;)Ljava/lang/foreign/Linker$Option;", "jc_ffm_option_capture", "i64", "i64")
	stat("java/lang/foreign/Linker$Option", "captureStateLayout", "()Ljava/lang/foreign/StructLayout;", "jc_ffm_option_capture_layout", "i64")
	stat("java/lang/foreign/Linker$Option", "isTrivial", "()Ljava/lang/foreign/Linker$Option;", "jc_ffm_option_trivial", "i64")

	// ---- SymbolLookup ----
	stat("java/lang/foreign/SymbolLookup", "loaderLookup", "()Ljava/lang/foreign/SymbolLookup;", "jc_ffm_lookup_loader", "i64")
	stat("java/lang/foreign/SymbolLookup", "libraryLookup", "(Ljava/lang/String;Ljava/lang/foreign/Arena;)Ljava/lang/foreign/SymbolLookup;", "jc_ffm_lookup_library_str", "i64", "i64", "i64")
	stat("java/lang/foreign/SymbolLookup", "libraryLookup", "(Ljava/nio/file/Path;Ljava/lang/foreign/Arena;)Ljava/lang/foreign/SymbolLookup;", "jc_ffm_lookup_library_path", "i64", "i64", "i64")
	inst("java/lang/foreign/SymbolLookup", "find", "(Ljava/lang/String;)Ljava/util/Optional;", "jc_ffm_lookup_find", "i64", "i64")
	inst("java/lang/foreign/SymbolLookup", "or", "(Ljava/lang/foreign/SymbolLookup;)Ljava/lang/foreign/SymbolLookup;", "jc_ffm_lookup_or", "i64", "i64")

	// ---- FunctionDescriptor ----
	stat("java/lang/foreign/FunctionDescriptor", "of", "(Ljava/lang/foreign/MemoryLayout;[Ljava/lang/foreign/MemoryLayout;)Ljava/lang/foreign/FunctionDescriptor;", "jc_ffm_fd_of", "i64", "i64", "i64")
	stat("java/lang/foreign/FunctionDescriptor", "ofVoid", "([Ljava/lang/foreign/MemoryLayout;)Ljava/lang/foreign/FunctionDescriptor;", "jc_ffm_fd_of_void", "i64", "i64")
	inst("java/lang/foreign/FunctionDescriptor", "returnLayout", "()Ljava/util/Optional;", "jc_ffm_fd_return", "i64")
	inst("java/lang/foreign/FunctionDescriptor", "argumentLayouts", "()Ljava/util/List;", "jc_ffm_fd_args", "i64")
	inst("java/lang/foreign/FunctionDescriptor", "appendArgumentLayouts", "([Ljava/lang/foreign/MemoryLayout;)Ljava/lang/foreign/FunctionDescriptor;", "jc_ffm_fd_append", "i64", "i64")
	inst("java/lang/foreign/FunctionDescriptor", "insertArgumentLayouts", "(I[Ljava/lang/foreign/MemoryLayout;)Ljava/lang/foreign/FunctionDescriptor;", "jc_ffm_fd_insert", "i64", "i32", "i64")
	inst("java/lang/foreign/FunctionDescriptor", "changeReturnLayout", "(Ljava/lang/foreign/MemoryLayout;)Ljava/lang/foreign/FunctionDescriptor;", "jc_ffm_fd_change_ret", "i64", "i64")
	inst("java/lang/foreign/FunctionDescriptor", "dropReturnLayout", "()Ljava/lang/foreign/FunctionDescriptor;", "jc_ffm_fd_drop_ret", "i64")
	inst("java/lang/foreign/FunctionDescriptor", "toMethodType", "()Ljava/lang/invoke/MethodType;", "jc_ffm_fd_to_mt", "i64")

	// ---- MemoryLayout ----
	stat("java/lang/foreign/MemoryLayout", "paddingLayout", "(J)Ljava/lang/foreign/PaddingLayout;", "jc_ffm_padding_layout", "i64", "i64")
	stat("java/lang/foreign/MemoryLayout", "sequenceLayout", "(JLjava/lang/foreign/MemoryLayout;)Ljava/lang/foreign/SequenceLayout;", "jc_ffm_sequence_layout", "i64", "i64", "i64")
	stat("java/lang/foreign/MemoryLayout", "sequenceLayout", "(Ljava/lang/foreign/MemoryLayout;)Ljava/lang/foreign/SequenceLayout;", "jc_ffm_sequence_layout_unbounded", "i64", "i64")
	stat("java/lang/foreign/MemoryLayout", "structLayout", "([Ljava/lang/foreign/MemoryLayout;)Ljava/lang/foreign/StructLayout;", "jc_ffm_struct_layout", "i64", "i64")
	stat("java/lang/foreign/MemoryLayout", "unionLayout", "([Ljava/lang/foreign/MemoryLayout;)Ljava/lang/foreign/UnionLayout;", "jc_ffm_union_layout", "i64", "i64")
	inst("java/lang/foreign/MemoryLayout", "byteSize", "()J", "jc_ffm_layout_size", "i64")
	inst("java/lang/foreign/MemoryLayout", "name", "()Ljava/util/Optional;", "jc_ffm_layout_name", "i64")
	inst("java/lang/foreign/MemoryLayout", "withName", "(Ljava/lang/String;)Ljava/lang/foreign/MemoryLayout;", "jc_ffm_layout_with_name", "i64", "i64")
	inst("java/lang/foreign/MemoryLayout", "withoutName", "()Ljava/lang/foreign/MemoryLayout;", "jc_ffm_layout_without_name", "i64")
	inst("java/lang/foreign/MemoryLayout", "byteAlignment", "()J", "jc_ffm_layout_align", "i64")
	inst("java/lang/foreign/MemoryLayout", "withByteAlignment", "(J)Ljava/lang/foreign/MemoryLayout;", "jc_ffm_layout_with_align", "i64", "i64")
	inst("java/lang/foreign/MemoryLayout", "byteOffset", "([Ljava/lang/foreign/MemoryLayout$PathElement;)J", "jc_ffm_layout_byte_offset", "i64", "i64")
	inst("java/lang/foreign/MemoryLayout", "select", "([Ljava/lang/foreign/MemoryLayout$PathElement;)Ljava/lang/foreign/MemoryLayout;", "jc_ffm_layout_select", "i64", "i64")
	inst("java/lang/foreign/MemoryLayout", "varHandle", "([Ljava/lang/foreign/MemoryLayout$PathElement;)Ljava/lang/invoke/VarHandle;", "jc_ffm_layout_varhandle", "i64", "i64")

	// PathElement factories.
	pe := "java/lang/foreign/MemoryLayout$PathElement"
	stat(pe, "groupElement", "(Ljava/lang/String;)Ljava/lang/foreign/MemoryLayout$PathElement;", "jc_ffm_path_group_name", "i64", "i64")
	stat(pe, "groupElement", "(J)Ljava/lang/foreign/MemoryLayout$PathElement;", "jc_ffm_path_group_index", "i64", "i64")
	stat(pe, "sequenceElement", "()Ljava/lang/foreign/MemoryLayout$PathElement;", "jc_ffm_path_sequence_any", "i64")
	stat(pe, "sequenceElement", "(J)Ljava/lang/foreign/MemoryLayout$PathElement;", "jc_ffm_path_sequence_index", "i64", "i64")
	stat(pe, "sequenceElement", "(JJ)Ljava/lang/foreign/MemoryLayout$PathElement;", "jc_ffm_path_sequence_range", "i64", "i64", "i64")
	stat(pe, "dereferenceElement", "()Ljava/lang/foreign/MemoryLayout$PathElement;", "jc_ffm_path_deref", "i64")

	// ValueLayout + covariant subtype methods.
	vl := "java/lang/foreign/ValueLayout"
	inst(vl, "order", "()Ljava/nio/ByteOrder;", "jc_ffm_layout_order", "i64")
	inst(vl, "withOrder", "(Ljava/nio/ByteOrder;)Ljava/lang/foreign/ValueLayout;", "jc_ffm_layout_with_order", "i64", "i64")
	inst(vl, "carrier", "()Ljava/lang/Class;", "jc_ffm_layout_carrier", "i64")
	inst(vl, "withName", "(Ljava/lang/String;)Ljava/lang/foreign/ValueLayout;", "jc_ffm_layout_with_name", "i64", "i64")
	inst(vl, "withoutName", "()Ljava/lang/foreign/ValueLayout;", "jc_ffm_layout_without_name", "i64")
	inst(vl, "withByteAlignment", "(J)Ljava/lang/foreign/ValueLayout;", "jc_ffm_layout_with_align", "i64", "i64")
	inst(vl, "arrayElementVarHandle", "([I)Ljava/lang/invoke/VarHandle;", "jc_ffm_layout_array_vh", "i64", "i64")
	al := "java/lang/foreign/AddressLayout"
	inst(al, "order", "()Ljava/nio/ByteOrder;", "jc_ffm_layout_order", "i64")
	inst(al, "withOrder", "(Ljava/nio/ByteOrder;)Ljava/lang/foreign/AddressLayout;", "jc_ffm_layout_with_order", "i64", "i64")
	inst(al, "withName", "(Ljava/lang/String;)Ljava/lang/foreign/AddressLayout;", "jc_ffm_layout_with_name", "i64", "i64")
	inst(al, "withoutName", "()Ljava/lang/foreign/AddressLayout;", "jc_ffm_layout_without_name", "i64")
	inst(al, "withByteAlignment", "(J)Ljava/lang/foreign/AddressLayout;", "jc_ffm_layout_with_align", "i64", "i64")
	inst(al, "withTargetLayout", "(Ljava/lang/foreign/MemoryLayout;)Ljava/lang/foreign/AddressLayout;", "jc_ffm_address_with_target", "i64", "i64")
	inst(al, "withoutTargetLayout", "()Ljava/lang/foreign/AddressLayout;", "jc_ffm_address_without_target", "i64")
	inst(al, "targetLayout", "()Ljava/util/Optional;", "jc_ffm_address_target", "i64")
	ofTypes := map[string]string{
		"OfByte": "B", "OfBoolean": "Z", "OfChar": "C", "OfShort": "S",
		"OfInt": "I", "OfLong": "J", "OfFloat": "F", "OfDouble": "D",
	}
	for tn := range ofTypes {
		own := "java/lang/foreign/ValueLayout$" + tn
		inst(own, "order", "()Ljava/nio/ByteOrder;", "jc_ffm_layout_order", "i64")
		inst(own, "withOrder", "(Ljava/nio/ByteOrder;)Ljava/lang/foreign/ValueLayout$"+tn+";", "jc_ffm_layout_with_order", "i64", "i64")
		inst(own, "withName", "(Ljava/lang/String;)Ljava/lang/foreign/ValueLayout$"+tn+";", "jc_ffm_layout_with_name", "i64", "i64")
		inst(own, "withoutName", "()Ljava/lang/foreign/ValueLayout$"+tn+";", "jc_ffm_layout_without_name", "i64")
		inst(own, "withByteAlignment", "(J)Ljava/lang/foreign/ValueLayout$"+tn+";", "jc_ffm_layout_with_align", "i64", "i64")
	}

	// SequenceLayout / GroupLayout / PaddingLayout methods.
	sl := "java/lang/foreign/SequenceLayout"
	inst(sl, "elementLayout", "()Ljava/lang/foreign/MemoryLayout;", "jc_ffm_sequence_element", "i64")
	inst(sl, "elementCount", "()J", "jc_ffm_sequence_count", "i64")
	inst(sl, "withElementCount", "(J)Ljava/lang/foreign/SequenceLayout;", "jc_ffm_sequence_with_count", "i64", "i64")
	inst(sl, "reshape", "([J)Ljava/lang/foreign/SequenceLayout;", "jc_ffm_sequence_reshape", "i64", "i64")
	inst(sl, "flatten", "()Ljava/lang/foreign/SequenceLayout;", "jc_ffm_sequence_flatten", "i64")
	inst(sl, "withName", "(Ljava/lang/String;)Ljava/lang/foreign/SequenceLayout;", "jc_ffm_layout_with_name", "i64", "i64")
	inst(sl, "withoutName", "()Ljava/lang/foreign/MemoryLayout;", "jc_ffm_layout_without_name", "i64")
	inst(sl, "withByteAlignment", "(J)Ljava/lang/foreign/SequenceLayout;", "jc_ffm_layout_with_align", "i64", "i64")
	gl := "java/lang/foreign/GroupLayout"
	inst(gl, "memberLayouts", "()Ljava/util/List;", "jc_ffm_group_members", "i64")
	inst(gl, "withName", "(Ljava/lang/String;)Ljava/lang/foreign/GroupLayout;", "jc_ffm_layout_with_name", "i64", "i64")
	inst(gl, "withoutName", "()Ljava/lang/foreign/GroupLayout;", "jc_ffm_layout_without_name", "i64")
	inst(gl, "withByteAlignment", "(J)Ljava/lang/foreign/GroupLayout;", "jc_ffm_layout_with_align", "i64", "i64")
	for _, own := range []string{"java/lang/foreign/StructLayout", "java/lang/foreign/UnionLayout"} {
		inst(own, "memberLayouts", "()Ljava/util/List;", "jc_ffm_group_members", "i64")
		inst(own, "withName", "(Ljava/lang/String;)Ljava/lang/foreign/"+own[len("java/lang/foreign/"):]+";", "jc_ffm_layout_with_name", "i64", "i64")
		inst(own, "withoutName", "()Ljava/lang/foreign/"+own[len("java/lang/foreign/"):]+";", "jc_ffm_layout_without_name", "i64")
		inst(own, "withByteAlignment", "(J)Ljava/lang/foreign/"+own[len("java/lang/foreign/"):]+";", "jc_ffm_layout_with_align", "i64", "i64")
	}
	pl := "java/lang/foreign/PaddingLayout"
	inst(pl, "withName", "(Ljava/lang/String;)Ljava/lang/foreign/PaddingLayout;", "jc_ffm_layout_with_name", "i64", "i64")
	inst(pl, "withoutName", "()Ljava/lang/foreign/PaddingLayout;", "jc_ffm_layout_without_name", "i64")
	inst(pl, "withByteAlignment", "(J)Ljava/lang/foreign/PaddingLayout;", "jc_ffm_layout_with_align", "i64", "i64")

	// ---- SegmentAllocator / Arena ----
	sa := "java/lang/foreign/SegmentAllocator"
	ar := "java/lang/foreign/Arena"
	stat(sa, "slicingAllocator", "(Ljava/lang/foreign/MemorySegment;)Ljava/lang/foreign/SegmentAllocator;", "jc_ffm_allocator_slicing", "i64", "i64")
	stat(sa, "prefixAllocator", "(Ljava/lang/foreign/MemorySegment;)Ljava/lang/foreign/SegmentAllocator;", "jc_ffm_allocator_prefix", "i64", "i64")
	stat(ar, "ofAuto", "()Ljava/lang/foreign/Arena;", "jc_ffm_arena_auto", "i64")
	stat(ar, "ofGlobal", "()Ljava/lang/foreign/Arena;", "jc_ffm_arena_global", "i64")
	stat(ar, "global", "()Ljava/lang/foreign/Arena;", "jc_ffm_arena_global", "i64")
	stat(ar, "ofConfined", "()Ljava/lang/foreign/Arena;", "jc_ffm_arena_confined", "i64")
	stat(ar, "ofShared", "()Ljava/lang/foreign/Arena;", "jc_ffm_arena_shared", "i64")
	inst(ar, "scope", "()Ljava/lang/foreign/MemorySegment$Scope;", "jc_ffm_arena_scope", "i64")
	inst(ar, "close", "()V", "jc_ffm_arena_close", "void")
	for _, own := range []string{sa, ar} {
		inst(own, "allocate", "(JJ)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate", "i64", "i64", "i64")
		inst(own, "allocate", "(J)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_default", "i64", "i64")
		inst(own, "allocate", "(Ljava/lang/foreign/MemoryLayout;)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_layout", "i64", "i64")
		inst(own, "allocateArray", "(Ljava/lang/foreign/MemoryLayout;J)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_array_layout", "i64", "i64", "i64")
		inst(own, "allocateUtf8String", "(Ljava/lang/String;)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_utf8", "i64", "i64")
		inst(own, "allocateFrom", "(Ljava/lang/String;)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_utf8", "i64", "i64")
		inst(own, "allocate", "(Ljava/lang/foreign/ValueLayout$OfByte;B)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_val", "i64", "i64", "i64")
		inst(own, "allocate", "(Ljava/lang/foreign/ValueLayout$OfBoolean;Z)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_val", "i64", "i64", "i64")
		inst(own, "allocate", "(Ljava/lang/foreign/ValueLayout$OfChar;C)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_val", "i64", "i64", "i64")
		inst(own, "allocate", "(Ljava/lang/foreign/ValueLayout$OfShort;S)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_val", "i64", "i64", "i64")
		inst(own, "allocate", "(Ljava/lang/foreign/ValueLayout$OfInt;I)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_val", "i64", "i64", "i64")
		inst(own, "allocate", "(Ljava/lang/foreign/ValueLayout$OfLong;J)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_val", "i64", "i64", "i64")
		inst(own, "allocate", "(Ljava/lang/foreign/ValueLayout$OfFloat;F)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_val", "i64", "i64", "i64")
		inst(own, "allocate", "(Ljava/lang/foreign/ValueLayout$OfDouble;D)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_val", "i64", "i64", "i64")
		inst(own, "allocate", "(Ljava/lang/foreign/AddressLayout;Ljava/lang/foreign/MemorySegment;)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_addr", "i64", "i64", "i64")
		inst(own, "allocateArray", "(Ljava/lang/foreign/ValueLayout$OfByte;[B)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_arr", "i64", "i64", "i64")
		inst(own, "allocateArray", "(Ljava/lang/foreign/ValueLayout$OfBoolean;[Z)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_arr", "i64", "i64", "i64")
		inst(own, "allocateArray", "(Ljava/lang/foreign/ValueLayout$OfChar;[C)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_arr", "i64", "i64", "i64")
		inst(own, "allocateArray", "(Ljava/lang/foreign/ValueLayout$OfShort;[S)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_arr", "i64", "i64", "i64")
		inst(own, "allocateArray", "(Ljava/lang/foreign/ValueLayout$OfInt;[I)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_arr", "i64", "i64", "i64")
		inst(own, "allocateArray", "(Ljava/lang/foreign/ValueLayout$OfLong;[J)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_arr", "i64", "i64", "i64")
		inst(own, "allocateArray", "(Ljava/lang/foreign/ValueLayout$OfFloat;[F)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_arr", "i64", "i64", "i64")
		inst(own, "allocateArray", "(Ljava/lang/foreign/ValueLayout$OfDouble;[D)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_arr", "i64", "i64", "i64")
		inst(own, "allocateFrom", "(Ljava/lang/foreign/ValueLayout$OfByte;[B)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_arr", "i64", "i64", "i64")
		inst(own, "allocateFrom", "(Ljava/lang/foreign/ValueLayout$OfChar;[C)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_arr", "i64", "i64", "i64")
		inst(own, "allocateFrom", "(Ljava/lang/foreign/ValueLayout$OfShort;[S)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_arr", "i64", "i64", "i64")
		inst(own, "allocateFrom", "(Ljava/lang/foreign/ValueLayout$OfInt;[I)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_arr", "i64", "i64", "i64")
		inst(own, "allocateFrom", "(Ljava/lang/foreign/ValueLayout$OfFloat;[F)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_arr", "i64", "i64", "i64")
		inst(own, "allocateFrom", "(Ljava/lang/foreign/ValueLayout$OfLong;[J)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_arr", "i64", "i64", "i64")
		inst(own, "allocateFrom", "(Ljava/lang/foreign/ValueLayout$OfDouble;[D)Ljava/lang/foreign/MemorySegment;", "jc_ffm_allocate_arr", "i64", "i64", "i64")
	}

	// ---- MemorySegment ----
	ms := "java/lang/foreign/MemorySegment"
	inst(ms, "address", "()J", "jc_ffm_seg_address", "i64")
	inst(ms, "heapBase", "()Ljava/util/Optional;", "jc_ffm_seg_heapbase", "i64")
	inst(ms, "scope", "()Ljava/lang/foreign/MemorySegment$Scope;", "jc_ffm_seg_scope", "i64")
	inst(ms, "isAccessibleBy", "(Ljava/lang/Thread;)Z", "jc_ffm_seg_accessible", "i32", "i64")
	inst(ms, "byteSize", "()J", "jc_ffm_seg_size", "i64")
	inst(ms, "asSlice", "(J)Ljava/lang/foreign/MemorySegment;", "jc_ffm_seg_slice_from", "i64", "i64")
	inst(ms, "asSlice", "(JJ)Ljava/lang/foreign/MemorySegment;", "jc_ffm_seg_slice", "i64", "i64", "i64")
	inst(ms, "asSlice", "(JJJ)Ljava/lang/foreign/MemorySegment;", "jc_ffm_seg_slice_align", "i64", "i64", "i64", "i64")
	inst(ms, "asSlice", "(JLjava/lang/foreign/MemoryLayout;)Ljava/lang/foreign/MemorySegment;", "jc_ffm_seg_slice_layout", "i64", "i64", "i64")
	inst(ms, "reinterpret", "(J)Ljava/lang/foreign/MemorySegment;", "jc_ffm_seg_reinterpret", "i64", "i64")
	inst(ms, "reinterpret", "(Ljava/lang/foreign/Arena;Ljava/util/function/Consumer;)Ljava/lang/foreign/MemorySegment;", "jc_ffm_seg_reinterpret_arena", "i64", "i64", "i64")
	inst(ms, "reinterpret", "(JLjava/lang/foreign/Arena;Ljava/util/function/Consumer;)Ljava/lang/foreign/MemorySegment;", "jc_ffm_seg_reinterpret_arena_size", "i64", "i64", "i64", "i64")
	inst(ms, "isReadOnly", "()Z", "jc_ffm_seg_readonly", "i32")
	inst(ms, "asReadOnly", "()Ljava/lang/foreign/MemorySegment;", "jc_ffm_seg_as_readonly", "i64")
	inst(ms, "isNative", "()Z", "jc_ffm_seg_native", "i32")
	inst(ms, "isMapped", "()Z", "jc_ffm_seg_mapped", "i32")
	inst(ms, "asOverlappingSlice", "(Ljava/lang/foreign/MemorySegment;)Ljava/util/Optional;", "jc_ffm_seg_overlap", "i64", "i64")
	inst(ms, "segmentOffset", "(Ljava/lang/foreign/MemorySegment;)J", "jc_ffm_seg_offset", "i64", "i64")
	inst(ms, "fill", "(B)Ljava/lang/foreign/MemorySegment;", "jc_ffm_seg_fill", "i64", "i64")
	inst(ms, "copyFrom", "(Ljava/lang/foreign/MemorySegment;)Ljava/lang/foreign/MemorySegment;", "jc_ffm_seg_copy_from", "i64", "i64")
	inst(ms, "mismatch", "(Ljava/lang/foreign/MemorySegment;)J", "jc_ffm_seg_mismatch", "i64", "i64")
	inst(ms, "isLoaded", "()Z", "jc_ffm_true", "i32")
	inst(ms, "load", "()V", "jc_ffm_noop", "void")
	inst(ms, "unload", "()V", "jc_ffm_noop", "void")
	inst(ms, "force", "()V", "jc_ffm_noop", "void")
	inst(ms, "asByteBuffer", "()Ljava/nio/ByteBuffer;", "jc_ffm_seg_as_bytebuffer", "i64")
	inst(ms, "getUtf8String", "(J)Ljava/lang/String;", "jc_ffm_seg_get_utf8", "i64", "i64")
	inst(ms, "getString", "(J)Ljava/lang/String;", "jc_ffm_seg_get_utf8", "i64", "i64")
	inst(ms, "setUtf8String", "(JLjava/lang/String;)V", "jc_ffm_seg_set_utf8", "void", "i64", "i64")
	inst(ms, "setString", "(JLjava/lang/String;)V", "jc_ffm_seg_set_utf8", "void", "i64", "i64")
	inst(ms, "toArray", "(Ljava/lang/foreign/ValueLayout$OfByte;)[B", "jc_ffm_seg_to_array", "i64", "i64")
	inst(ms, "toArray", "(Ljava/lang/foreign/ValueLayout$OfShort;)[S", "jc_ffm_seg_to_array", "i64", "i64")
	inst(ms, "toArray", "(Ljava/lang/foreign/ValueLayout$OfChar;)[C", "jc_ffm_seg_to_array", "i64", "i64")
	inst(ms, "toArray", "(Ljava/lang/foreign/ValueLayout$OfInt;)[I", "jc_ffm_seg_to_array", "i64", "i64")
	inst(ms, "toArray", "(Ljava/lang/foreign/ValueLayout$OfFloat;)[F", "jc_ffm_seg_to_array", "i64", "i64")
	inst(ms, "toArray", "(Ljava/lang/foreign/ValueLayout$OfLong;)[J", "jc_ffm_seg_to_array", "i64", "i64")
	inst(ms, "toArray", "(Ljava/lang/foreign/ValueLayout$OfDouble;)[D", "jc_ffm_seg_to_array", "i64", "i64")
	stat(ms, "ofAddress", "(J)Ljava/lang/foreign/MemorySegment;", "jc_ffm_seg_of_address", "i64", "i64")
	stat(ms, "ofArray", "([B)Ljava/lang/foreign/MemorySegment;", "jc_ffm_seg_of_array", "i64", "i64")
	stat(ms, "ofArray", "([C)Ljava/lang/foreign/MemorySegment;", "jc_ffm_seg_of_array", "i64", "i64")
	stat(ms, "ofArray", "([S)Ljava/lang/foreign/MemorySegment;", "jc_ffm_seg_of_array", "i64", "i64")
	stat(ms, "ofArray", "([I)Ljava/lang/foreign/MemorySegment;", "jc_ffm_seg_of_array", "i64", "i64")
	stat(ms, "ofArray", "([F)Ljava/lang/foreign/MemorySegment;", "jc_ffm_seg_of_array", "i64", "i64")
	stat(ms, "ofArray", "([J)Ljava/lang/foreign/MemorySegment;", "jc_ffm_seg_of_array", "i64", "i64")
	stat(ms, "ofArray", "([D)Ljava/lang/foreign/MemorySegment;", "jc_ffm_seg_of_array", "i64", "i64")
	stat(ms, "ofBuffer", "(Ljava/nio/Buffer;)Ljava/lang/foreign/MemorySegment;", "jc_ffm_seg_of_buffer", "i64", "i64")
	stat(ms, "copy", "(Ljava/lang/foreign/MemorySegment;JLjava/lang/foreign/MemorySegment;JJ)V", "jc_ffm_seg_copy", "void", "i64", "i64", "i64", "i64", "i64")
	stat(ms, "copy", "(Ljava/lang/foreign/MemorySegment;Ljava/lang/foreign/ValueLayout;JLjava/lang/foreign/MemorySegment;Ljava/lang/foreign/ValueLayout;JJ)V", "jc_ffm_seg_copy_layout", "void", "i64", "i64", "i64", "i64", "i64", "i64", "i64")
	stat(ms, "copy", "(Ljava/lang/foreign/MemorySegment;Ljava/lang/foreign/ValueLayout;JLjava/lang/Object;II)V", "jc_ffm_seg_copy_to_array", "void", "i64", "i64", "i64", "i64", "i32", "i32")
	stat(ms, "copy", "(Ljava/lang/Object;ILjava/lang/foreign/MemorySegment;Ljava/lang/foreign/ValueLayout;JI)V", "jc_ffm_seg_copy_from_array", "void", "i64", "i32", "i64", "i64", "i64", "i32")
	stat(ms, "mismatch", "(Ljava/lang/foreign/MemorySegment;Ljava/lang/foreign/MemorySegment;)J", "jc_ffm_seg_mismatch_static", "i64", "i64", "i64")
	stat(ms, "mismatch", "(Ljava/lang/foreign/MemorySegment;JJLjava/lang/foreign/MemorySegment;JJ)J", "jc_ffm_seg_mismatch_range", "i64", "i64", "i64", "i64", "i64", "i64", "i64")
	inst(ms, "equals", "(Ljava/lang/Object;)Z", "jc_ffm_seg_equals", "i32", "i64")
	inst(ms, "hashCode", "()I", "jc_ffm_seg_hash", "i32")
	inst(ms, "toString", "()Ljava/lang/String;", "jc_ffm_seg_to_string", "i64")

	// get/set and getAtIndex/setAtIndex for all value layouts.
	access := []struct {
		owner string
		prim  string
	}{
		{"OfByte", "B"}, {"OfBoolean", "Z"}, {"OfChar", "C"}, {"OfShort", "S"},
		{"OfInt", "I"}, {"OfLong", "J"}, {"OfFloat", "F"}, {"OfDouble", "D"},
	}
	for _, a := range access {
		own := "java/lang/foreign/ValueLayout$" + a.owner
		inst(ms, "get", "(L"+own+";J)"+a.prim, "jc_ffm_seg_get_"+a.owner, "i64", "i64", "i64")
		inst(ms, "set", "(L"+own+";J"+a.prim+")V", "jc_ffm_seg_set_"+a.owner, "void", "i64", "i64", "i64")
		inst(ms, "getAtIndex", "(L"+own+";J)"+a.prim, "jc_ffm_seg_get_at_"+a.owner, "i64", "i64", "i64")
		inst(ms, "setAtIndex", "(L"+own+";J"+a.prim+")V", "jc_ffm_seg_set_at_"+a.owner, "void", "i64", "i64", "i64")
	}
	inst(ms, "get", "(Ljava/lang/foreign/AddressLayout;J)Ljava/lang/foreign/MemorySegment;", "jc_ffm_seg_get_address", "i64", "i64", "i64")
	inst(ms, "set", "(Ljava/lang/foreign/AddressLayout;JLjava/lang/foreign/MemorySegment;)V", "jc_ffm_seg_set_address", "void", "i64", "i64", "i64", "i64")
	inst(ms, "getAtIndex", "(Ljava/lang/foreign/AddressLayout;J)Ljava/lang/foreign/MemorySegment;", "jc_ffm_seg_get_at_address", "i64", "i64", "i64")
	inst(ms, "setAtIndex", "(Ljava/lang/foreign/AddressLayout;JLjava/lang/foreign/MemorySegment;)V", "jc_ffm_seg_set_at_address", "void", "i64", "i64", "i64", "i64")

	// equals/hashCode/toString and inherited layout methods on every subtype
	// so javac's InterfaceMethodref owners resolve to intrinsics.
	layoutOwners := []string{
		"java/lang/foreign/MemoryLayout", "java/lang/foreign/ValueLayout",
		"java/lang/foreign/AddressLayout", "java/lang/foreign/ValueLayout$OfByte",
		"java/lang/foreign/ValueLayout$OfBoolean", "java/lang/foreign/ValueLayout$OfChar",
		"java/lang/foreign/ValueLayout$OfShort", "java/lang/foreign/ValueLayout$OfInt",
		"java/lang/foreign/ValueLayout$OfLong", "java/lang/foreign/ValueLayout$OfFloat",
		"java/lang/foreign/ValueLayout$OfDouble", "java/lang/foreign/SequenceLayout",
		"java/lang/foreign/GroupLayout", "java/lang/foreign/StructLayout",
		"java/lang/foreign/UnionLayout", "java/lang/foreign/PaddingLayout",
	}
	for _, own := range layoutOwners {
		inst(own, "byteSize", "()J", "jc_ffm_layout_size", "i64")
		inst(own, "byteAlignment", "()J", "jc_ffm_layout_align", "i64")
		inst(own, "name", "()Ljava/util/Optional;", "jc_ffm_layout_name", "i64")
		inst(own, "equals", "(Ljava/lang/Object;)Z", "jc_ffm_layout_equals", "i32", "i64")
		inst(own, "hashCode", "()I", "jc_ffm_layout_hash", "i32")
		inst(own, "toString", "()Ljava/lang/String;", "jc_ffm_layout_to_string", "i64")
		if own != "java/lang/foreign/MemoryLayout" {
			inst(own, "withName", "(Ljava/lang/String;)Ljava/lang/foreign/MemoryLayout;", "jc_ffm_layout_with_name", "i64", "i64")
			inst(own, "withoutName", "()Ljava/lang/foreign/MemoryLayout;", "jc_ffm_layout_without_name", "i64")
			inst(own, "withByteAlignment", "(J)Ljava/lang/foreign/MemoryLayout;", "jc_ffm_layout_with_align", "i64", "i64")
			inst(own, "byteOffset", "([Ljava/lang/foreign/MemoryLayout$PathElement;)J", "jc_ffm_layout_byte_offset", "i64", "i64")
			inst(own, "select", "([Ljava/lang/foreign/MemoryLayout$PathElement;)Ljava/lang/foreign/MemoryLayout;", "jc_ffm_layout_select", "i64", "i64")
		}
	}
	for _, tn := range []string{"OfByte", "OfBoolean", "OfChar", "OfShort", "OfInt", "OfLong", "OfFloat", "OfDouble"} {
		own := "java/lang/foreign/ValueLayout$" + tn
		inst(own, "carrier", "()Ljava/lang/Class;", "jc_ffm_layout_carrier", "i64")
		inst(own, "arrayElementVarHandle", "([I)Ljava/lang/invoke/VarHandle;", "jc_ffm_layout_array_vh", "i64", "i64")
	}
	for _, own := range []string{"java/lang/foreign/GroupLayout", "java/lang/foreign/StructLayout", "java/lang/foreign/UnionLayout"} {
		inst(own, "memberLayouts", "()Ljava/util/List;", "jc_ffm_group_members", "i64")
	}
	inst("java/lang/foreign/SequenceLayout", "elementLayout", "()Ljava/lang/foreign/MemoryLayout;", "jc_ffm_sequence_element", "i64")
	inst("java/lang/foreign/SequenceLayout", "elementCount", "()J", "jc_ffm_sequence_count", "i64")

	// Scope methods.
	sc := "java/lang/foreign/MemorySegment$Scope"
	inst(sc, "isAlive", "()Z", "jc_ffm_scope_alive", "i32")
	inst(sc, "equals", "(Ljava/lang/Object;)Z", "jc_ffm_scope_equals", "i32", "i64")
	inst(sc, "hashCode", "()I", "jc_ffm_scope_hash", "i32")
	inst(sc, "toString", "()Ljava/lang/String;", "jc_ffm_scope_to_string", "i64")
}
