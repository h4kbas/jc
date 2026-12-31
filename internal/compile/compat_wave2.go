package compile

// Second compatibility wave driven by the re-run popular-JAR check matrix.

func init() {
	for name, def := range map[string]builtinDef{
		"java/util/Collections":     {Name: "java/util/Collections", Super: "java/lang/Object", Size: 8},
		"java/util/Arrays":          {Name: "java/util/Arrays", Super: "java/lang/Object", Size: 8},
		"java/util/Objects":         {Name: "java/util/Objects", Super: "java/lang/Object", Size: 8},
		"java/lang/StrictMath":      {Name: "java/lang/StrictMath", Super: "java/lang/Object", Size: 8},
		"java/nio/IntBuffer":        {Name: "java/nio/IntBuffer", Super: "java/nio/Buffer", Size: 16},
		"java/nio/LongBuffer":       {Name: "java/nio/LongBuffer", Super: "java/nio/Buffer", Size: 16},
		"java/nio/FloatBuffer":      {Name: "java/nio/FloatBuffer", Super: "java/nio/Buffer", Size: 16},
		"java/lang/Runtime$Version": {Name: "java/lang/Runtime$Version", Super: "java/lang/Object", Size: 16},
		"java/util/Dictionary": {Name: "java/util/Dictionary", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{{"get", "(Ljava/lang/Object;)Ljava/lang/Object;"},
				{"put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"keys", "()Ljava/util/Enumeration;"}, {"size", "()I"}}},
		"java/util/Hashtable":                        {Name: "java/util/Hashtable", Super: "java/util/Dictionary", Size: 56},
		"java/util/AbstractMap$SimpleEntry":          {Name: "java/util/AbstractMap$SimpleEntry", Super: "java/lang/Object", Size: 16},
		"java/util/AbstractMap$SimpleImmutableEntry": {Name: "java/util/AbstractMap$SimpleImmutableEntry", Super: "java/lang/Object", Size: 16},
	} {
		addCompatBuiltinDef(name, def)
	}
	builtinIfaces["java/util/AbstractMap$SimpleEntry"] = []string{"java/util/Map$Entry"}
	builtinIfaces["java/util/AbstractMap$SimpleImmutableEntry"] = []string{"java/util/Map$Entry"}
	builtinIfaces["java/nio/IntBuffer"] = []string{"java/lang/Comparable"}
	builtinIfaces["java/nio/LongBuffer"] = []string{"java/lang/Comparable"}
	builtinIfaces["java/nio/FloatBuffer"] = []string{"java/lang/Comparable"}

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		key := intKey(owner, name, desc)
		if _, exists := intrinsics[key]; !exists {
			intrinsics[key] = in
		}
	}

	// ---- strings and throwable/thread breadth -----------------------------
	add("java/lang/StringIndexOutOfBoundsException", "<init>", "(I)V",
		&Intrinsic{Sym: "jc_sioobe_init", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/lang/String", "intern", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_string_intern", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/lang/String", "<init>", "([BIII)V",
		&Intrinsic{Sym: "jc_str_init_bytes_hibyte", Ret: "void", Params: []string{"i64", "i64", "i32", "i32", "i32"}, Instance: true})
	add("java/lang/String", "<init>", "([BI)V",
		&Intrinsic{Sym: "jc_str_init_bytes_hibyte_all", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true})
	for _, owner := range []string{"java/lang/Throwable", "java/lang/Exception", "java/lang/RuntimeException", "java/io/IOException", "java/lang/Error"} {
		add(owner, "getLocalizedMessage", "()Ljava/lang/String;",
			&Intrinsic{Sym: "jc_throwable_getLocalizedMessage", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(owner, "setStackTrace", "([Ljava/lang/StackTraceElement;)V",
			&Intrinsic{Sym: "jc_throwable_setStackTrace", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	}
	add("java/lang/Thread", "getStackTrace", "()[Ljava/lang/StackTraceElement;",
		&Intrinsic{Sym: "jc_thread_getStackTrace", Ret: "i64", Instance: true})
	add("java/lang/Thread", "getAllStackTraces", "()Ljava/util/Map;",
		&Intrinsic{Sym: "jc_thread_getAllStackTraces", Ret: "i64"})
	add("java/lang/reflect/InvocationTargetException", "getTargetException", "()Ljava/lang/Throwable;",
		&Intrinsic{Sym: "jc_throwable_getCause", Ret: "i64", Params: []string{"i64"}, Instance: true})
	for _, owner := range []string{"java/lang/Class", "java/lang/reflect/Executable", "java/lang/reflect/Method", "java/lang/reflect/Constructor", "java/lang/reflect/Field"} {
		add(owner, "toGenericString", "()Ljava/lang/String;",
			&Intrinsic{Sym: "jc_reflect_toGenericString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	}

	// ---- byte/short/character/boolean boxed helpers ------------------------
	add("java/lang/Byte", "compare", "(BB)I", &Intrinsic{Sym: "jc_byte_compare", Ret: "i32", Params: []string{"i32", "i32"}})
	add("java/lang/Short", "compare", "(SS)I", &Intrinsic{Sym: "jc_short_compare", Ret: "i32", Params: []string{"i32", "i32"}})
	add("java/lang/Boolean", "compare", "(ZZ)I", &Intrinsic{Sym: "jc_boolean_compare", Ret: "i32", Params: []string{"i32", "i32"}})
	for _, owner := range []string{"java/lang/Byte", "java/lang/Short", "java/lang/Integer", "java/lang/Long", "java/lang/Character", "java/lang/Boolean"} {
		add(owner, "compareTo", "(L"+owner+";)I",
			&Intrinsic{Sym: "jc_boxed_compareTo_int", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	}
	add("java/lang/Float", "compareTo", "(Ljava/lang/Float;)I",
		&Intrinsic{Sym: "jc_floatbox_compareTo", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/lang/Double", "compareTo", "(Ljava/lang/Double;)I",
		&Intrinsic{Sym: "jc_doublebox_compareTo", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/lang/Byte", "decode", "(Ljava/lang/String;)Ljava/lang/Byte;",
		&Intrinsic{Sym: "jc_byte_decode", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/lang/NumberFormatException"}})
	add("java/lang/Short", "decode", "(Ljava/lang/String;)Ljava/lang/Short;",
		&Intrinsic{Sym: "jc_short_decode", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/lang/NumberFormatException"}})
	add("java/lang/Byte", "toUnsignedInt", "(B)I", &Intrinsic{Sym: "jc_byte_toUnsignedInt", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/Byte", "toUnsignedLong", "(B)J", &Intrinsic{Sym: "jc_byte_toUnsignedLong", Ret: "i64", Params: []string{"i32"}})
	add("java/lang/Short", "toUnsignedInt", "(S)I", &Intrinsic{Sym: "jc_short_toUnsignedInt", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/Short", "toUnsignedLong", "(S)J", &Intrinsic{Sym: "jc_short_toUnsignedLong", Ret: "i64", Params: []string{"i32"}})
	add("java/lang/Short", "reverseBytes", "(S)S", &Intrinsic{Sym: "jc_short_reverseBytes", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/Byte", "hashCode", "(B)I", &Intrinsic{Sym: "jc_byte_hashCode", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/Short", "hashCode", "(S)I", &Intrinsic{Sym: "jc_short_hashCode", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/Character", "hashCode", "(C)I", &Intrinsic{Sym: "jc_character_hashCode", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/Integer", "hashCode", "(I)I", &Intrinsic{Sym: "jc_integer_hashCode", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/Boolean", "hashCode", "(Z)I", &Intrinsic{Sym: "jc_boolean_hashCode", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/Float", "hashCode", "(F)I", &Intrinsic{Sym: "jc_float_hashCode", Ret: "i32", Params: []string{"i64"}})
	add("java/lang/Double", "hashCode", "(D)I", &Intrinsic{Sym: "jc_double_hashCode", Ret: "i32", Params: []string{"i64"}})
	add("java/lang/Boolean", "getBoolean", "(Ljava/lang/String;)Z",
		&Intrinsic{Sym: "jc_boolean_getBoolean", Ret: "i32", Params: []string{"i64"}})
	add("java/lang/Integer", "parseInt", "(Ljava/lang/CharSequence;III)I",
		&Intrinsic{Sym: "jc_int_parse_seq_range", Ret: "i32", Params: []string{"i64", "i32", "i32", "i32"}, Requires: []string{"java/lang/NumberFormatException"}})
	add("java/lang/Long", "toBinaryString", "(J)Ljava/lang/String;",
		&Intrinsic{Sym: "jc_long_toUnsignedStringRadix", Ret: "i64", Params: []string{"i64", "i32"}, Extra: []string{"i32 2"}})
	add("java/lang/AssertionError", "<init>", "(I)V",
		&Intrinsic{Sym: "jc_assertionerror_init_i", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/lang/AssertionError", "<init>", "(J)V",
		&Intrinsic{Sym: "jc_assertionerror_init_l", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/lang/AssertionError", "<init>", "(Z)V",
		&Intrinsic{Sym: "jc_assertionerror_init_z", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/lang/AssertionError", "<init>", "(C)V",
		&Intrinsic{Sym: "jc_assertionerror_init_c", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})

	// ---- Runtime.Version / ClassValue / Spliterator ------------------------
	add("java/lang/Runtime", "version", "()Ljava/lang/Runtime$Version;",
		&Intrinsic{Sym: "jc_runtime_version", Ret: "i64", Requires: []string{"java/lang/Runtime$Version"}})
	add("java/lang/Runtime$Version", "parse", "(Ljava/lang/String;)Ljava/lang/Runtime$Version;",
		&Intrinsic{Sym: "jc_runtime_version_parse", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/lang/Runtime$Version"}})
	add("java/lang/Runtime$Version", "feature", "()I",
		&Intrinsic{Sym: "jc_runtime_version_feature", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/lang/Runtime$Version", "toString", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_runtime_version_toString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/lang/Runtime$Version", "compareTo", "(Ljava/lang/Runtime$Version;)I",
		&Intrinsic{Sym: "jc_runtime_version_compareTo", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/lang/Runtime$Version", "compareToIgnoreOptional", "(Ljava/lang/Runtime$Version;)I",
		&Intrinsic{Sym: "jc_runtime_version_compareToIgnoreOptional", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})

	add("java/lang/ClassValue", "get", "(Ljava/lang/Class;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_classvalue_get", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/lang/ClassValue", "remove", "(Ljava/lang/Class;)V",
		&Intrinsic{Sym: "jc_classvalue_remove", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/Spliterators$AbstractSpliterator", "<init>", "(JI)V",
		&Intrinsic{Sym: "jc_spliter_abstract_init", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true})
	add("java/util/Spliterators$AbstractSpliterator", "estimateSize", "()J",
		&Intrinsic{Sym: "jc_spliter_abstract_estimate", Ret: "i64", Params: []string{"i64"}, Instance: true})

	// ---- arrays: range equals/compare/mismatch/copyOfRange(Class) ----------
	type arrKind struct{ desc, tag string }
	arrKinds := []arrKind{
		{"[B", "0"}, {"[C", "1"}, {"[S", "2"}, {"[I", "3"}, {"[J", "4"},
		{"[F", "6"}, {"[D", "7"}, {"[Z", "8"}, {"[Ljava/lang/Object;", "5"},
	}
	for _, k := range arrKinds {
		d := k.desc
		add("java/util/Arrays", "equals", "("+d+"II"+d+"II)Z",
			&Intrinsic{Sym: "jc_arrays_equals_range", Ret: "i32",
				Params: []string{"i64", "i32", "i32", "i64", "i32", "i32", "i32"}, Extra: []string{"i32 " + k.tag}})
		add("java/util/Arrays", "compare", "("+d+"II"+d+"II)I",
			&Intrinsic{Sym: "jc_arrays_compare_range", Ret: "i32",
				Params: []string{"i64", "i32", "i32", "i64", "i32", "i32", "i32", "i32"}, Extra: []string{"i32 " + k.tag, "i32 0"}})
		add("java/util/Arrays", "mismatch", "("+d+"II"+d+"II)I",
			&Intrinsic{Sym: "jc_arrays_mismatch_range", Ret: "i32",
				Params: []string{"i64", "i32", "i32", "i64", "i32", "i32", "i32"}, Extra: []string{"i32 " + k.tag}})
	}
	for _, k := range arrKinds[:5] {
		d := k.desc
		add("java/util/Arrays", "compareUnsigned", "("+d+"II"+d+"II)I",
			&Intrinsic{Sym: "jc_arrays_compare_range", Ret: "i32",
				Params: []string{"i64", "i32", "i32", "i64", "i32", "i32", "i32", "i32"}, Extra: []string{"i32 " + k.tag, "i32 1"}})
	}
	add("java/util/Arrays", "copyOfRange", "([Ljava/lang/Object;IILjava/lang/Class;)[Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_arrays_copy_of_range_class", Ret: "i64", Params: []string{"i64", "i32", "i32", "i64"}})

	// ---- collections/list/set/map breadth ----------------------------------
	cmpReq := []string{"java/util/Comparator", "java/util/List"}
	add("java/util/Collections", "binarySearch", "(Ljava/util/List;Ljava/lang/Object;)I",
		&Intrinsic{Sym: "jc_collections_binary_search_list", Ret: "i32", Params: []string{"i64", "i64", "i64"},
			Extra: []string{"i64 0"}, Requires: cmpReq})
	add("java/util/Collections", "binarySearch", "(Ljava/util/List;Ljava/lang/Object;Ljava/util/Comparator;)I",
		&Intrinsic{Sym: "jc_collections_binary_search_list", Ret: "i32", Params: []string{"i64", "i64", "i64"}, Requires: cmpReq})
	add("java/util/Collections", "disjoint", "(Ljava/util/Collection;Ljava/util/Collection;)Z",
		&Intrinsic{Sym: "jc_collections_disjoint", Ret: "i32", Params: []string{"i64", "i64"},
			Requires: []string{"java/util/Collection", "java/util/Iterator"}})
	add("java/util/Collections", "shuffle", "(Ljava/util/List;Ljava/util/Random;)V",
		&Intrinsic{Sym: "jc_collections_shuffle", Ret: "void", Params: []string{"i64", "i64"},
			Requires: []string{"java/util/List", "java/util/Random"}})
	add("java/util/Collections", "shuffle", "(Ljava/util/List;)V",
		&Intrinsic{Sym: "jc_collections_shuffle_plain", Ret: "void", Params: []string{"i64"},
			Requires: []string{"java/util/List"}})
	add("java/util/Collections", "emptySortedMap", "()Ljava/util/SortedMap;",
		&Intrinsic{Sym: "jc_collections_emptySortedMap", Ret: "i64", Requires: []string{"java/util/TreeMap", "java/util/SortedMap"}})

	for _, owner := range []string{"java/util/AbstractCollection", "java/util/AbstractList", "java/util/AbstractSet"} {
		add(owner, "removeAll", "(Ljava/util/Collection;)Z",
			&Intrinsic{Sym: "jc_coll_removeAll", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/util/Collection"}})
		add(owner, "retainAll", "(Ljava/util/Collection;)Z",
			&Intrinsic{Sym: "jc_coll_retainAll", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/util/Collection"}})
	}
	add("java/util/ArrayList", "trimToSize", "()V",
		&Intrinsic{Sym: "jc_noop_i64", Ret: "void", Params: []string{"i64"}, Instance: true})
	for _, owner := range []string{"java/util/List", "java/util/AbstractList", "java/util/ArrayList"} {
		add(owner, "subList", "(II)Ljava/util/List;",
			&Intrinsic{Sym: "jc_list_subList", Ret: "i64", Params: []string{"i64", "i32", "i32"}, Instance: true, Requires: []string{"java/util/List"}})
	}
	add("java/util/ArrayList", "listIterator", "()Ljava/util/ListIterator;",
		&Intrinsic{Sym: "jc_list_listIterator", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/ListIterator", "java/util/Iterator"}})
	add("java/util/ArrayList", "sort", "(Ljava/util/Comparator;)V",
		&Intrinsic{Sym: "jc_collections_sort_cmp", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/util/Comparator"}})
	for _, owner := range []string{"java/util/ArrayList", "java/util/ArrayDeque", "java/util/HashSet", "java/util/LinkedHashSet", "java/util/EnumSet", "java/util/AbstractCollection", "java/util/Collection"} {
		add(owner, "forEach", "(Ljava/util/function/Consumer;)V",
			&Intrinsic{Sym: "jc_collection_forEach_generic", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/util/function/Consumer"}})
	}
	for _, owner := range []string{"java/util/HashSet", "java/util/LinkedHashSet", "java/util/EnumSet"} {
		add(owner, "toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_set_toArray", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"[Ljava/lang/Object;"}})
		add(owner, "toArray", "()[Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_set_toArray", Ret: "i64", Params: []string{"i64", "i64"}, Extra: []string{"i64 0"}, Instance: true, Requires: []string{"[Ljava/lang/Object;"}})
	}
	add("java/util/AbstractMap", "keySet", "()Ljava/util/Set;",
		&Intrinsic{Sym: "jc_map_keySet", Ret: "i64", Params: []string{"i64"}, Instance: true,
			Requires: []string{"java/util/Set", "java/util/Iterator", "java/util/NoSuchElementException"}})
	add("java/util/Properties", "entrySet", "()Ljava/util/Set;",
		&Intrinsic{Sym: "jc_properties_entrySet", Ret: "i64", Params: []string{"i64"}, Instance: true,
			Requires: []string{"java/util/Set", "java/util/Iterator", "java/util/NoSuchElementException"}})
	add("java/util/Properties", "forEach", "(Ljava/util/function/BiConsumer;)V",
		&Intrinsic{Sym: "jc_properties_forEach", Ret: "void", Params: []string{"i64", "i64"}, Instance: true,
			Requires: []string{"java/util/function/BiConsumer"}})
	add("java/util/Properties", "propertyNames", "()Ljava/util/Enumeration;",
		&Intrinsic{Sym: "jc_properties_propertyNames", Ret: "i64", Params: []string{"i64"}, Instance: true,
			Requires: []string{"java/util/Enumeration", "java/util/Set", "jc/CollectionEnum"}})
	add("java/util/Dictionary", "<init>", "()V",
		&Intrinsic{Sym: "jc_noop", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/util/Hashtable", "<init>", "(Ljava/util/Map;)V",
		&Intrinsic{Sym: "jc_hashtable_init_map", Ret: "void", Params: []string{"i64", "i64"}, Instance: true,
			Requires: []string{"java/util/Map"}})
	add("java/util/Dictionary", "get", "(Ljava/lang/Object;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_dictionary_get", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/Dictionary", "put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_dictionary_put", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/util/Dictionary", "size", "()I",
		&Intrinsic{Sym: "jc_dictionary_size", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/Dictionary", "keys", "()Ljava/util/Enumeration;",
		&Intrinsic{Sym: "jc_dictionary_keys", Ret: "i64", Params: []string{"i64"}, Instance: true,
			Requires: []string{"java/util/Enumeration", "java/util/Set", "jc/CollectionEnum"}})

	// ---- simple map entries ------------------------------------------------
	add("java/util/AbstractMap$SimpleEntry", "<init>", "(Ljava/lang/Object;Ljava/lang/Object;)V",
		&Intrinsic{Sym: "jc_simpleentry_new", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/util/AbstractMap$SimpleEntry", "<init>", "(Ljava/util/Map$Entry;)V",
		&Intrinsic{Sym: "jc_simpleentry_new_entry", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/AbstractMap$SimpleImmutableEntry", "<init>", "(Ljava/lang/Object;Ljava/lang/Object;)V",
		&Intrinsic{Sym: "jc_simpleimmutableentry_new", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/util/AbstractMap$SimpleImmutableEntry", "<init>", "(Ljava/util/Map$Entry;)V",
		&Intrinsic{Sym: "jc_simpleimmutableentry_new_entry", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	for _, owner := range []string{"java/util/AbstractMap$SimpleEntry", "java/util/AbstractMap$SimpleImmutableEntry"} {
		add(owner, "getKey", "()Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_simpleentry_getKey", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(owner, "getValue", "()Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_simpleentry_getValue", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(owner, "equals", "(Ljava/lang/Object;)Z",
			&Intrinsic{Sym: "jc_simpleentry_equals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "hashCode", "()I",
			&Intrinsic{Sym: "jc_simpleentry_hashCode", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(owner, "toString", "()Ljava/lang/String;",
			&Intrinsic{Sym: "jc_simpleentry_toString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	}
	add("java/util/AbstractMap$SimpleEntry", "setValue", "(Ljava/lang/Object;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_simpleentry_setValue", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})

	// ---- time / math helpers ----------------------------------------------
	add("java/util/concurrent/TimeUnit", "values", "()[Ljava/util/concurrent/TimeUnit;",
		&Intrinsic{Sym: "jc_timeunit_values", Ret: "i64", Requires: []string{"java/util/concurrent/TimeUnit", "[Ljava/util/concurrent/TimeUnit;"}})
	add("java/time/Duration", "of", "(JLjava/time/temporal/TemporalUnit;)Ljava/time/Duration;",
		&Intrinsic{Sym: "jc_duration_of_unit", Ret: "i64", Params: []string{"i64", "i64"},
			Requires: []string{"java/time/Duration", "java/time/temporal/TemporalUnit", "java/time/temporal/ChronoUnit", "java/util/concurrent/TimeUnit"}})
	add("java/time/Duration", "ofNanos", "(J)Ljava/time/Duration;",
		&Intrinsic{Sym: "jc_duration_ofNanos", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/time/Duration"}})
	for _, owner := range []string{"java/lang/Math", "java/lang/StrictMath"} {
		add(owner, "min", "(II)I", &Intrinsic{Sym: "jc_math_min_i", Ret: "i32", Params: []string{"i32", "i32"}})
		add(owner, "max", "(II)I", &Intrinsic{Sym: "jc_math_max_i", Ret: "i32", Params: []string{"i32", "i32"}})
		add(owner, "min", "(JJ)J", &Intrinsic{Sym: "jc_math_min_l", Ret: "i64", Params: []string{"i64", "i64"}})
		add(owner, "max", "(JJ)J", &Intrinsic{Sym: "jc_math_max_l", Ret: "i64", Params: []string{"i64", "i64"}})
		add(owner, "getExponent", "(D)I", &Intrinsic{Sym: "jc_math_getExponent", Ret: "i32", Params: []string{"i64"}})
		add(owner, "nextUp", "(D)D", &Intrinsic{Sym: "jc_math_nextUp_d", Ret: "i64", Params: []string{"i64"}})
		add(owner, "nextDown", "(D)D", &Intrinsic{Sym: "jc_math_nextDown_d", Ret: "i64", Params: []string{"i64"}})
		add(owner, "nextUp", "(F)F", &Intrinsic{Sym: "jc_math_nextUp_f", Ret: "i64", Params: []string{"i64"}})
		add(owner, "nextDown", "(F)F", &Intrinsic{Sym: "jc_math_nextDown_f", Ret: "i64", Params: []string{"i64"}})
		add(owner, "scalb", "(DI)D", &Intrinsic{Sym: "jc_math_scalb", Ret: "i64", Params: []string{"i64", "i32"}})
		add(owner, "fma", "(FFF)F", &Intrinsic{Sym: "jc_math_fma_f", Ret: "i64", Params: []string{"i64", "i64", "i64"}})
		add(owner, "addExact", "(JJ)J", &Intrinsic{Sym: "jc_math_addExact_l", Ret: "i64", Params: []string{"i64", "i64"}, Requires: []string{"java/lang/ArithmeticException"}})
		add(owner, "multiplyExact", "(JI)J", &Intrinsic{Sym: "jc_math_multiplyExact_ji", Ret: "i64", Params: []string{"i64", "i32"}, Requires: []string{"java/lang/ArithmeticException"}})
	}
	add("java/lang/CharSequence", "compare", "(Ljava/lang/CharSequence;Ljava/lang/CharSequence;)I",
		&Intrinsic{Sym: "jc_charsequence_compare", Ret: "i32", Params: []string{"i64", "i64"}})

	// ---- ByteBuffer views / CharBuffer helpers -----------------------------
	add("java/nio/ByteBuffer", "duplicate", "()Ljava/nio/ByteBuffer;",
		&Intrinsic{Sym: "jc_bb_duplicate", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/nio/ByteBuffer", "slice", "()Ljava/nio/ByteBuffer;",
		&Intrinsic{Sym: "jc_bb_slice", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/nio/ByteBuffer", "asReadOnlyBuffer", "()Ljava/nio/ByteBuffer;",
		&Intrinsic{Sym: "jc_bb_asReadOnlyBuffer", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/nio/ByteBuffer", "order", "()Ljava/nio/ByteOrder;",
		&Intrinsic{Sym: "jc_bb_order_get", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/nio/ByteBuffer", "asIntBuffer", "()Ljava/nio/IntBuffer;",
		&Intrinsic{Sym: "jc_bb_asIntBuffer", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/nio/IntBuffer"}})
	add("java/nio/ByteBuffer", "asLongBuffer", "()Ljava/nio/LongBuffer;",
		&Intrinsic{Sym: "jc_bb_asLongBuffer", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/nio/LongBuffer"}})
	add("java/nio/ByteBuffer", "asFloatBuffer", "()Ljava/nio/FloatBuffer;",
		&Intrinsic{Sym: "jc_bb_asFloatBuffer", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/nio/FloatBuffer"}})
	add("java/nio/CharBuffer", "hasArray", "()Z",
		&Intrinsic{Sym: "jc_cb_hasArray", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/nio/CharBuffer", "compact", "()Ljava/nio/CharBuffer;",
		&Intrinsic{Sym: "jc_cb_compact", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/nio/CharBuffer", "duplicate", "()Ljava/nio/CharBuffer;",
		&Intrinsic{Sym: "jc_cb_duplicate", Ret: "i64", Params: []string{"i64"}, Instance: true})

	type tbSpec struct {
		owner, prim, arr, primDesc, get, getAt, put, putAt, alloc string
	}
	for _, t := range []tbSpec{
		{"java/nio/IntBuffer", "I", "[I", "i32", "jc_tbuf_get_int", "jc_tbuf_get_int_at", "jc_tbuf_put_int", "jc_tbuf_put_int_at", "jc_intbuffer_allocate"},
		{"java/nio/LongBuffer", "J", "[J", "i64", "jc_tbuf_get_long", "jc_tbuf_get_long_at", "jc_tbuf_put_long", "jc_tbuf_put_long_at", "jc_longbuffer_allocate"},
		{"java/nio/FloatBuffer", "F", "[F", "i64", "jc_tbuf_get_float", "jc_tbuf_get_float_at", "jc_tbuf_put_float", "jc_tbuf_put_float_at", "jc_floatbuffer_allocate"},
	} {
		o, ret := t.owner, "L"+t.owner+";"
		add(o, "allocate", "(I)"+ret, &Intrinsic{Sym: t.alloc, Ret: "i64", Params: []string{"i32"}, Requires: []string{"java/nio/" + t.owner[len("java/nio/"):]}})
		add(o, "capacity", "()I", &Intrinsic{Sym: "jc_tbuf_capacity", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(o, "position", "()I", &Intrinsic{Sym: "jc_tbuf_position", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(o, "limit", "()I", &Intrinsic{Sym: "jc_tbuf_limit", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(o, "remaining", "()I", &Intrinsic{Sym: "jc_tbuf_remaining", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(o, "hasRemaining", "()Z", &Intrinsic{Sym: "jc_tbuf_hasRemaining", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(o, "position", "(I)"+ret, &Intrinsic{Sym: "jc_tbuf_position_set", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true})
		add(o, "limit", "(I)"+ret, &Intrinsic{Sym: "jc_tbuf_limit_set", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true})
		add(o, "flip", "()"+ret, &Intrinsic{Sym: "jc_tbuf_flip", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(o, "clear", "()"+ret, &Intrinsic{Sym: "jc_tbuf_clear", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(o, "rewind", "()"+ret, &Intrinsic{Sym: "jc_tbuf_rewind", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(o, "duplicate", "()"+ret, &Intrinsic{Sym: "jc_tbuf_duplicate", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(o, "get", "()"+t.prim, &Intrinsic{Sym: t.get, Ret: t.primDesc, Params: []string{"i64"}, Instance: true})
		add(o, "get", "(I)"+t.prim, &Intrinsic{Sym: t.getAt, Ret: t.primDesc, Params: []string{"i64", "i32"}, Instance: true})
		add(o, "put", "("+t.prim+")"+ret, &Intrinsic{Sym: t.put, Ret: "i64", Params: []string{"i64", t.primDesc}, Instance: true})
		add(o, "put", "(I"+t.prim+")"+ret, &Intrinsic{Sym: t.putAt, Ret: "i64", Params: []string{"i64", "i32", t.primDesc}, Instance: true})
		add(o, "get", "("+t.arr+")"+ret, &Intrinsic{Sym: "jc_tbuf_get_array_all", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
		add(o, "get", "("+t.arr+"II)"+ret, &Intrinsic{Sym: "jc_tbuf_get_array", Ret: "i64", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
		add(o, "put", "("+t.arr+")"+ret, &Intrinsic{Sym: "jc_tbuf_put_array_all", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
		add(o, "put", "("+t.arr+"II)"+ret, &Intrinsic{Sym: "jc_tbuf_put_array", Ret: "i64", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	}
}

func init() {
	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		key := intKey(owner, name, desc)
		if _, exists := intrinsics[key]; !exists {
			intrinsics[key] = in
		}
	}
	// Default-method declarations on core collection interfaces so classes
	// inheriting them from the JDK resolve their slots.
	mapDef := builtinDefs["java/util/Map"]
	mapDef.Methods = append(mapDef.Methods, [2]string{"forEach", "(Ljava/util/function/BiConsumer;)V"},
		[2]string{"getOrDefault", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;"},
		[2]string{"putAll", "(Ljava/util/Map;)V"},
		[2]string{"putIfAbsent", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;"},
		[2]string{"replace", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;"},
		[2]string{"replace", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/lang/Object;)Z"},
		[2]string{"remove", "(Ljava/lang/Object;Ljava/lang/Object;)Z"},
		[2]string{"computeIfAbsent", "(Ljava/lang/Object;Ljava/util/function/Function;)Ljava/lang/Object;"},
		[2]string{"computeIfPresent", "(Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;"},
		[2]string{"compute", "(Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;"},
		[2]string{"merge", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;"},
		[2]string{"replaceAll", "(Ljava/util/function/BiFunction;)V"},
		[2]string{"keySet", "()Ljava/util/Set;"}, [2]string{"values", "()Ljava/util/Collection;"},
		[2]string{"entrySet", "()Ljava/util/Set;"})
	builtinDefs["java/util/Map"] = mapDef
	collDef := builtinDefs["java/util/Collection"]
	collDef.Methods = append(collDef.Methods, [2]string{"forEach", "(Ljava/util/function/Consumer;)V"},
		[2]string{"iterator", "()Ljava/util/Iterator;"}, [2]string{"addAll", "(Ljava/util/Collection;)Z"},
		[2]string{"containsAll", "(Ljava/util/Collection;)Z"}, [2]string{"removeAll", "(Ljava/util/Collection;)Z"},
		[2]string{"retainAll", "(Ljava/util/Collection;)Z"}, [2]string{"stream", "()Ljava/util/stream/Stream;"},
		[2]string{"spliterator", "()Ljava/util/Spliterator;"})
	builtinDefs["java/util/Collection"] = collDef
	listDef := builtinDefs["java/util/List"]
	listDef.Methods = append(listDef.Methods, [2]string{"forEach", "(Ljava/util/function/Consumer;)V"},
		[2]string{"listIterator", "()Ljava/util/ListIterator;"},
		[2]string{"listIterator", "(I)Ljava/util/ListIterator;"},
		[2]string{"subList", "(II)Ljava/util/List;"},
		[2]string{"sort", "(Ljava/util/Comparator;)V"},
		[2]string{"spliterator", "()Ljava/util/Spliterator;"})
	builtinDefs["java/util/List"] = listDef
	setDef := builtinDefs["java/util/Set"]
	setDef.Methods = append(setDef.Methods, [2]string{"forEach", "(Ljava/util/function/Consumer;)V"},
		[2]string{"addAll", "(Ljava/util/Collection;)Z"}, [2]string{"containsAll", "(Ljava/util/Collection;)Z"},
		[2]string{"removeAll", "(Ljava/util/Collection;)Z"}, [2]string{"retainAll", "(Ljava/util/Collection;)Z"})
	builtinDefs["java/util/Set"] = setDef
	absListDef := builtinDefs["java/util/AbstractList"]
	absListDef.Methods = append(absListDef.Methods, [2]string{"listIterator", "()Ljava/util/ListIterator;"},
		[2]string{"listIterator", "(I)Ljava/util/ListIterator;"}, [2]string{"subList", "(II)Ljava/util/List;"})
	builtinDefs["java/util/AbstractList"] = absListDef
	absMapDef := builtinDefs["java/util/AbstractMap"]
	absMapDef.Methods = append(absMapDef.Methods, [2]string{"keySet", "()Ljava/util/Set;"},
		[2]string{"values", "()Ljava/util/Collection;"}, [2]string{"entrySet", "()Ljava/util/Set;"},
		[2]string{"size", "()I"}, [2]string{"forEach", "(Ljava/util/function/BiConsumer;)V"})
	builtinDefs["java/util/AbstractMap"] = absMapDef

	// AbstractList listIterator(int) and collection bulk methods.
	for _, owner := range []string{"java/util/AbstractList", "java/util/List", "java/util/ArrayList"} {
		add(owner, "listIterator", "()Ljava/util/ListIterator;",
			&Intrinsic{Sym: "jc_list_listIterator", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/ListIterator", "java/util/Iterator"}})
		add(owner, "listIterator", "(I)Ljava/util/ListIterator;",
			&Intrinsic{Sym: "jc_list_listIterator_from", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true, Requires: []string{"java/util/ListIterator", "java/util/Iterator"}})
	}
	for _, owner := range []string{"java/util/AbstractCollection", "java/util/AbstractList", "java/util/AbstractSet", "java/util/Set", "java/util/Collection", "java/util/List", "java/util/ArrayList"} {
		add(owner, "addAll", "(Ljava/util/Collection;)Z",
			&Intrinsic{Sym: "jc_coll_addAll", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/util/Collection"}})
		add(owner, "containsAll", "(Ljava/util/Collection;)Z",
			&Intrinsic{Sym: "jc_coll_containsAll", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/util/Collection"}})
	}
	for _, owner := range []string{"java/util/AbstractMap", "java/util/Map"} {
		add(owner, "size", "()I", &Intrinsic{Sym: "jc_map_size", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(owner, "values", "()Ljava/util/Collection;",
			&Intrinsic{Sym: "jc_map_values", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(owner, "forEach", "(Ljava/util/function/BiConsumer;)V",
			&Intrinsic{Sym: "jc_map_forEach", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/util/function/BiConsumer"}})
	}

	// BigInteger instance min/max (Java 9+).
	for _, nm := range []struct{ name, sym string }{{"min", "jc_bigint_min_obj"}, {"max", "jc_bigint_max_obj"}} {
		add("java/math/BigInteger", nm.name, "(Ljava/math/BigInteger;)Ljava/math/BigInteger;",
			&Intrinsic{Sym: nm.sym, Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	}
	add("java/util/PriorityQueue", "<init>", "(ILjava/util/Comparator;)V",
		&Intrinsic{Sym: "jc_pq_init_cap_cmp", Ret: "void", Params: []string{"i64", "i32", "i64"}, Instance: true,
			Requires: []string{"java/util/PriorityQueue", "java/util/Comparator"}})
	add("java/math/BigDecimal", "<init>", "([CII)V",
		&Intrinsic{Sym: "jc_bigdec_init_chars", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	add("java/math/BigDecimal", "<init>", "(ILjava/math/MathContext;)V",
		&Intrinsic{Sym: "jc_bigdec_init_long_mc", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/math/BigDecimal", "<init>", "(JLjava/math/MathContext;)V",
		&Intrinsic{Sym: "jc_bigdec_init_long_mc", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/util/regex/PatternSyntaxException", "getDescription", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_patternsyntax_getDescription", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/Locale$Builder", "setExtension", "(CLjava/lang/String;)Ljava/util/Locale$Builder;",
		&Intrinsic{Sym: "jc_locale_builder_setExtension", Ret: "i64", Params: []string{"i64", "i32", "i64"}, Instance: true})
	add("java/io/File", "listRoots", "()[Ljava/io/File;",
		&Intrinsic{Sym: "jc_file_listRoots", Ret: "i64", Requires: []string{"[Ljava/io/File;"}})
	add("java/util/Arrays", "deepHashCode", "([Ljava/lang/Object;)I",
		&Intrinsic{Sym: "jc_arrays_deepHashCode", Ret: "i32", Params: []string{"i64"}})
	add("java/util/Arrays", "copyOf", "([Ljava/lang/Object;ILjava/lang/Class;)[Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_arrays_copyOf_class", Ret: "i64", Params: []string{"i64", "i32", "i64"}})
	add("java/util/Random", "nextBytes", "([B)V",
		&Intrinsic{Sym: "jc_random_nextBytes", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/concurrent/Executors", "newSingleThreadExecutor", "(Ljava/util/concurrent/ThreadFactory;)Ljava/util/concurrent/ExecutorService;",
		&Intrinsic{Sym: "jc_executors_new_single_factory", Ret: "i64", Params: []string{"i64"},
			Requires: []string{"java/util/concurrent/Executors", "java/util/concurrent/ExecutorService", "java/util/concurrent/ThreadFactory"}})
	add("java/time/Duration", "ofSeconds", "(JJ)Ljava/time/Duration;",
		&Intrinsic{Sym: "jc_duration_ofSecondsNanos", Ret: "i64", Params: []string{"i64", "i64"}, Requires: []string{"java/time/Duration"}})
	for _, owner := range []string{"java/lang/Math", "java/lang/StrictMath"} {
		add(owner, "nextAfter", "(DD)D", &Intrinsic{Sym: "jc_math_nextAfter_d", Ret: "i64", Params: []string{"i64", "i64"}})
		add(owner, "nextAfter", "(FD)F", &Intrinsic{Sym: "jc_math_nextAfter_f", Ret: "i64", Params: []string{"i64", "i64"}})
		add(owner, "ulp", "(F)F", &Intrinsic{Sym: "jc_math_ulp_f", Ret: "i64", Params: []string{"i64"}})
		add(owner, "signum", "(F)F", &Intrinsic{Sym: "jc_math_signum_f", Ret: "i64", Params: []string{"i64"}})
		add(owner, "copySign", "(FF)F", &Intrinsic{Sym: "jc_math_copySign_f", Ret: "i64", Params: []string{"i64", "i64"}})
		add(owner, "cosh", "(D)D", &Intrinsic{Sym: "jc_math_cosh_64", Ret: "i64", Params: []string{"i64"}})
		add(owner, "sinh", "(D)D", &Intrinsic{Sym: "jc_math_sinh_64", Ret: "i64", Params: []string{"i64"}})
		add(owner, "tanh", "(D)D", &Intrinsic{Sym: "jc_math_tanh_64", Ret: "i64", Params: []string{"i64"}})
	}
	tlr := "java/util/concurrent/ThreadLocalRandom"
	add(tlr, "nextInt", "(II)I", &Intrinsic{Sym: "jc_tlr_nextInt_range", Ret: "i32", Params: []string{"i64", "i32", "i32"}, Instance: true, Requires: []string{"java/lang/IllegalArgumentException"}})
	add(tlr, "nextLong", "(J)J", &Intrinsic{Sym: "jc_tlr_nextLong_bound", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/IllegalArgumentException"}})
	add(tlr, "nextLong", "(JJ)J", &Intrinsic{Sym: "jc_tlr_nextLong_range", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: []string{"java/lang/IllegalArgumentException"}})
	add(tlr, "nextDouble", "(D)D", &Intrinsic{Sym: "jc_tlr_nextDouble_bound", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/IllegalArgumentException"}})

	addCompatBuiltinDef("java/util/concurrent/ConcurrentLinkedDeque", builtinDef{Name: "java/util/concurrent/ConcurrentLinkedDeque", Super: "java/util/AbstractQueue", Size: 24})
	builtinIfaces["java/util/concurrent/ConcurrentLinkedDeque"] = []string{"java/util/Deque", "java/util/Queue", "java/util/Collection"}
	add("java/util/concurrent/ConcurrentLinkedDeque", "<init>", "()V",
		&Intrinsic{Sym: "jc_list_init", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/util/concurrent/ArrayBlockingQueue", "<init>", "(IZLjava/util/Collection;)V",
		&Intrinsic{Sym: "jc_bq_init_cap_coll", Ret: "void", Params: []string{"i64", "i32", "i32", "i64"}, Instance: true,
			Requires: []string{"java/util/concurrent/ArrayBlockingQueue", "java/util/Collection"}})
	add("java/util/concurrent/TimeUnit", "values", "()[Ljava/util/concurrent/TimeUnit;",
		&Intrinsic{Sym: "jc_timeunit_values", Ret: "i64", Requires: []string{"java/util/concurrent/TimeUnit", "[Ljava/util/concurrent/TimeUnit;"}})
	add("java/nio/CharBuffer", "asReadOnlyBuffer", "()Ljava/nio/CharBuffer;",
		&Intrinsic{Sym: "jc_cb_duplicate", Ret: "i64", Params: []string{"i64"}, Instance: true})
}

func init() {
	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		intrinsics[intKey(owner, name, desc)] = in
	}
	add("java/io/StringWriter", "<init>", "(I)V",
		&Intrinsic{Sym: "jc_stringwriter_init_cap", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/util/concurrent/ArrayBlockingQueue", "<init>", "(IZ)V",
		&Intrinsic{Sym: "jc_bq_init_cap_fair", Ret: "void", Params: []string{"i64", "i32", "i32"}, Instance: true,
			Requires: []string{"java/util/concurrent/ArrayBlockingQueue"}})
	add("java/util/AbstractMap", "putAll", "(Ljava/util/Map;)V",
		&Intrinsic{Sym: "jc_map_put_all", Ret: "void", Params: []string{"i64", "i64"}, Instance: true,
			Requires: []string{"java/util/Map"}})
	absMapDef := builtinDefs["java/util/AbstractMap"]
	absMapDef.Methods = append(absMapDef.Methods, [2]string{"putAll", "(Ljava/util/Map;)V"})
	builtinDefs["java/util/AbstractMap"] = absMapDef
	for _, owner := range []string{"java/util/TreeSet", "java/util/Set"} {
		add(owner, "toArray", "()[Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_set_toArray", Ret: "i64", Params: []string{"i64", "i64"}, Extra: []string{"i64 0"}, Instance: true,
				Requires: []string{"[Ljava/lang/Object;"}})
		add(owner, "toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_set_toArray", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true,
				Requires: []string{"[Ljava/lang/Object;"}})
	}
	df := builtinDefs["java/text/DateFormat"]
	df.Size = 32
	df.Fields = map[string]int{
		"calendarLjava/util/Calendar;":         16,
		"numberFormatLjava/text/NumberFormat;": 24,
	}
	builtinDefs["java/text/DateFormat"] = df
}

func init() {
	for name, def := range map[string]builtinDef{
		"jc/OutputStreamChannel":                            {Name: "jc/OutputStreamChannel", Super: "java/lang/Object", Size: 16},
		"java/lang/ClassCircularityError":                   {Name: "java/lang/ClassCircularityError", Super: "java/lang/LinkageError", Size: 24},
		"java/lang/ThreadDeath":                             {Name: "java/lang/ThreadDeath", Super: "java/lang/Error", Size: 24},
		"javax/xml/datatype/DatatypeFactory":                {Name: "javax/xml/datatype/DatatypeFactory", Super: "java/lang/Object", Size: 16},
		"javax/xml/datatype/DatatypeConfigurationException": {Name: "javax/xml/datatype/DatatypeConfigurationException", Super: "java/lang/Exception", Size: 40},
		"javax/xml/datatype/Duration":                       {Name: "javax/xml/datatype/Duration", Super: "java/lang/Object", Size: 16},
		"javax/xml/datatype/XMLGregorianCalendar":           {Name: "javax/xml/datatype/XMLGregorianCalendar", Super: "java/lang/Object", Size: 16},
	} {
		addCompatBuiltinDef(name, def)
	}
	builtinIfaces["jc/OutputStreamChannel"] = []string{"java/nio/channels/WritableByteChannel", "java/nio/channels/Channel", "java/io/Closeable", "java/lang/AutoCloseable"}
	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		intrinsics[intKey(owner, name, desc)] = in
	}
	add("java/nio/channels/Channels", "newChannel", "(Ljava/io/OutputStream;)Ljava/nio/channels/WritableByteChannel;",
		&Intrinsic{Sym: "jc_channels_newChannel_os", Ret: "i64", Params: []string{"i64"}, Requires: []string{"jc/OutputStreamChannel"}})
	add("jc/OutputStreamChannel", "write", "(Ljava/nio/ByteBuffer;)I",
		&Intrinsic{Sym: "jc_outchan_write", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("jc/OutputStreamChannel", "isOpen", "()Z",
		&Intrinsic{Sym: "jc_outchan_isOpen", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("jc/OutputStreamChannel", "close", "()V",
		&Intrinsic{Sym: "jc_outchan_close", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("javax/xml/datatype/DatatypeFactory", "newInstance", "()Ljavax/xml/datatype/DatatypeFactory;",
		&Intrinsic{Sym: "jc_datatype_newInstance", Ret: "i64", Requires: []string{"javax/xml/datatype/DatatypeFactory"}})
	add("javax/xml/datatype/DatatypeFactory", "newDuration", "(Ljava/lang/String;)Ljavax/xml/datatype/Duration;",
		&Intrinsic{Sym: "jc_datatype_newDuration", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"javax/xml/datatype/Duration"}})
	add("javax/xml/datatype/DatatypeFactory", "newXMLGregorianCalendar", "(Ljava/lang/String;)Ljavax/xml/datatype/XMLGregorianCalendar;",
		&Intrinsic{Sym: "jc_datatype_newXMLGregorianCalendar", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"javax/xml/datatype/XMLGregorianCalendar"}})
	add("javax/xml/datatype/DatatypeFactory", "newXMLGregorianCalendar", "(Ljava/util/GregorianCalendar;)Ljavax/xml/datatype/XMLGregorianCalendar;",
		&Intrinsic{Sym: "jc_datatype_newXMLGregorianCalendar", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"javax/xml/datatype/XMLGregorianCalendar", "java/util/GregorianCalendar"}})
	add("javax/xml/datatype/XMLGregorianCalendar", "toGregorianCalendar", "()Ljava/util/GregorianCalendar;",
		&Intrinsic{Sym: "jc_xmlgreg_toGregorianCalendar", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/GregorianCalendar"}})
}

func init() {
	addCompatBuiltinDef("java/lang/StackWalker", builtinDef{Name: "java/lang/StackWalker", Super: "java/lang/Object", Size: 16})
	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		intrinsics[intKey(owner, name, desc)] = in
	}
	add("java/lang/System", "getenv", "()Ljava/util/Map;",
		&Intrinsic{Sym: "jc_system_getenv_map", Ret: "i64", Requires: []string{"java/util/HashMap", "java/util/Map"}})
	add("java/lang/System", "setOut", "(Ljava/io/PrintStream;)V",
		&Intrinsic{Sym: "jc_system_setOut", Ret: "void", Params: []string{"i64"}})
	add("java/lang/System", "setErr", "(Ljava/io/PrintStream;)V",
		&Intrinsic{Sym: "jc_system_setErr", Ret: "void", Params: []string{"i64"}})
	add("java/util/Date", "toInstant", "()Ljava/time/Instant;",
		&Intrinsic{Sym: "jc_date_toInstant", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/time/Instant"}})
	add("java/time/format/DateTimeFormatter", "withZone", "(Ljava/time/ZoneId;)Ljava/time/format/DateTimeFormatter;",
		&Intrinsic{Sym: "jc_dtf_withZone", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/time/ZoneId"}})
	add("java/net/URLEncoder", "encode", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;",
		&Intrinsic{Sym: "jc_urlencoder_encode", Ret: "i64", Params: []string{"i64", "i64"}})
	add("java/net/URLDecoder", "decode", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;",
		&Intrinsic{Sym: "jc_urldecoder_decode", Ret: "i64", Params: []string{"i64", "i64"}})
	add("java/lang/StackWalker", "getInstance", "()Ljava/lang/StackWalker;",
		&Intrinsic{Sym: "jc_stackwalker_getInstance", Ret: "i64", Requires: []string{"java/lang/StackWalker"}})
	add("java/lang/StackWalker", "walk", "(Ljava/util/function/Function;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_stackwalker_walk", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true,
			Requires: []string{"java/lang/StackWalker", "java/util/function/Function", "jc/StackFrameImpl",
				"[Ljava/lang/Object;", "java/lang/StackTraceElement"}})
	add("java/io/InputStreamReader", "<init>", "(Ljava/io/InputStream;Ljava/nio/charset/CharsetDecoder;)V",
		&Intrinsic{Sym: "jc_reader_wrap_stream_decoder", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true,
			Requires: []string{"java/io/InputStream", "java/nio/charset/CharsetDecoder"}})
	add("java/io/ByteArrayOutputStream", "toString", "(Ljava/nio/charset/Charset;)Ljava/lang/String;",
		&Intrinsic{Sym: "jc_baos_to_string_cs", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true,
			Requires: []string{"java/nio/charset/Charset"}})
	add("java/text/BreakIterator", "setText", "(Ljava/text/CharacterIterator;)V",
		&Intrinsic{Sym: "jc_bi_setCharacterIterator", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/net/URLStreamHandler", "getDefaultPort", "()I",
		&Intrinsic{Sym: "jc_urlstreamhandler_getDefaultPort", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/net/URLStreamHandler", "toExternalForm", "(Ljava/net/URL;)Ljava/lang/String;",
		&Intrinsic{Sym: "jc_urlstreamhandler_toExternalForm", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/net/URLStreamHandler", "equals", "(Ljava/net/URL;Ljava/net/URL;)Z",
		&Intrinsic{Sym: "jc_urlstreamhandler_equals", Ret: "i32", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/net/URLStreamHandler", "hashCode", "(Ljava/net/URL;)I",
		&Intrinsic{Sym: "jc_urlstreamhandler_hashCode", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/net/URLStreamHandler", "hostsEqual", "(Ljava/net/URL;Ljava/net/URL;)Z",
		&Intrinsic{Sym: "jc_urlstreamhandler_hostsEqual", Ret: "i32", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/net/URLStreamHandler", "sameFile", "(Ljava/net/URL;Ljava/net/URL;)Z",
		&Intrinsic{Sym: "jc_urlstreamhandler_sameFile", Ret: "i32", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/net/URLStreamHandler", "getHostAddress", "(Ljava/net/URL;)Ljava/net/InetAddress;",
		&Intrinsic{Sym: "jc_urlstreamhandler_getHostAddress", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
}
