package compile

import (
	"fmt"

	"github.com/h4kbas/jc/internal/classfile"
	"github.com/h4kbas/jc/internal/llvm"
)

// Function.identity() returns a synthetic Function implementation whose apply
// method returns its argument unchanged.
func (w *World) usesFunctionIdentity() bool {
	for _, name := range w.Order {
		ci := w.Classes[name]
		if ci == nil || ci.CF == nil {
			continue
		}
		for i := 1; i < len(ci.CF.Pool); i++ {
			tag := ci.CF.Pool.Tag(uint16(i))
			if tag != classfile.TagMethodref && tag != classfile.TagInterfaceMethodref {
				continue
			}
			owner, mname, _ := ci.CF.Pool.Member(uint16(i))
			if owner == "java/util/function/Function" && mname == "identity" {
				return true
			}
		}
	}
	return false
}

func (w *World) buildFunctionIdentity() {
	iface := w.mustClass("java/util/function/Function")
	if iface == nil {
		return
	}
	obj := w.mustClass("java/lang/Object")
	sig, err := classfile.ParseMethodSig("(Ljava/lang/Object;)Ljava/lang/Object;")
	if err != nil {
		return
	}
	cc := &ClassInfo{
		Name: "jc/FunctionIdentity", Synthetic: true, Sup: obj,
		Ifaces: []*ClassInfo{iface}, Fields: map[string]int{},
		Statics: map[string]*StaticField{}, Methods: map[string]*MethodInfo{},
		Slots: map[string]int{}, Size: objectHeaderSize,
	}
	mi := &MethodInfo{Owner: cc, Name: "apply", Desc: "(Ljava/lang/Object;)Ljava/lang/Object;",
		Sig: sig, Sym: "FID_0"}
	cc.Methods["apply(Ljava/lang/Object;)Ljava/lang/Object;"] = mi
	w.Classes[cc.Name] = cc
	w.Order = append(w.Order, cc.Name)
}

func (w *World) EmitFunctionIdentityBodies(m *llvm.Module) error {
	ci := w.Classes["jc/FunctionIdentity"]
	if ci == nil {
		return nil
	}
	mi := ci.Methods["apply(Ljava/lang/Object;)Ljava/lang/Object;"]
	if mi == nil {
		return nil
	}
	fn := m.Function(mi.Sym, "i64", []llvm.Arg{{Type: "i64"}, {Type: "i64"}})
	fn.Cur().Ret("i64", "%a1")
	return nil
}

func init() {
	for name, def := range map[string]builtinDef{
		"java/io/CharArrayReader":         {Name: "java/io/CharArrayReader", Super: "java/io/Reader", Size: 16},
		"java/io/UncheckedIOException":    {Name: "java/io/UncheckedIOException", Super: "java/lang/RuntimeException", Size: 24},
		"java/io/CharConversionException": {Name: "java/io/CharConversionException", Super: "java/io/IOException", Size: 24},
		"java/io/DataInput": {Name: "java/io/DataInput", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{
				{"readBoolean", "()Z"}, {"readByte", "()B"}, {"readUnsignedByte", "()I"},
				{"readShort", "()S"}, {"readUnsignedShort", "()I"}, {"readChar", "()C"},
				{"readInt", "()I"}, {"readLong", "()J"}, {"readFloat", "()F"},
				{"readDouble", "()D"}, {"readFully", "([B)V"}, {"readFully", "([BII)V"},
				{"skipBytes", "(I)I"}, {"readLine", "()Ljava/lang/String;"},
				{"readUTF", "()Ljava/lang/String;"}}},
		"java/io/DataOutput": {Name: "java/io/DataOutput", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{
				{"write", "(I)V"}, {"write", "([B)V"}, {"write", "([BII)V"},
				{"writeBoolean", "(Z)V"}, {"writeByte", "(I)V"}, {"writeShort", "(I)V"},
				{"writeChar", "(I)V"}, {"writeInt", "(I)V"}, {"writeLong", "(J)V"},
				{"writeFloat", "(F)V"}, {"writeDouble", "(D)V"}, {"writeBytes", "(Ljava/lang/String;)V"},
				{"writeChars", "(Ljava/lang/String;)V"}, {"writeUTF", "(Ljava/lang/String;)V"}}},
		"java/util/AbstractCollection":  {Name: "java/util/AbstractCollection", Super: "java/lang/Object", Size: 8},
		"java/util/AbstractList":        {Name: "java/util/AbstractList", Super: "java/util/AbstractCollection", Size: 8},
		"java/util/AbstractSet":         {Name: "java/util/AbstractSet", Super: "java/util/AbstractCollection", Size: 8},
		"java/util/EmptyStackException": {Name: "java/util/EmptyStackException", Super: "java/lang/RuntimeException", Size: 24},
		"java/util/Stack":               {Name: "java/util/Stack", Super: "java/lang/Object", Size: 24},
		"java/util/StringJoiner":        {Name: "java/util/StringJoiner", Super: "java/lang/Object", Size: 16},
		"java/util/UUID":                {Name: "java/util/UUID", Super: "java/lang/Object", Size: 24},
		"java/util/StringTokenizer":     {Name: "java/util/StringTokenizer", Super: "java/lang/Object", Size: 16},
		"java/text/ParsePosition": {Name: "java/text/ParsePosition", Super: "java/lang/Object", Size: 24,
			Fields: map[string]int{"indexI": 8, "errorIndexI": 16}},
		"java/text/ParseException": {Name: "java/text/ParseException", Super: "java/lang/Exception", Size: 48,
			Fields: map[string]int{"errorOffsetI": 40}},
		"java/util/logging/Level":          {Name: "java/util/logging/Level", Super: "java/lang/Object", Size: 16},
		"java/util/logging/Logger":         {Name: "java/util/logging/Logger", Super: "java/lang/Object", Size: 16},
		"java/time/temporal/ChronoField":   {Name: "java/time/temporal/ChronoField", Super: "java/lang/Enum", Size: 24},
		"java/time/temporal/ChronoUnit":    {Name: "java/time/temporal/ChronoUnit", Super: "java/lang/Enum", Size: 24},
		"java/time/temporal/TemporalField": {Name: "java/time/temporal/TemporalField", Super: "java/lang/Object", IsIface: true},
		"java/time/temporal/TemporalUnit":  {Name: "java/time/temporal/TemporalUnit", Super: "java/lang/Object", IsIface: true},
	} {
		builtinDefs[name] = def
	}
	builtinIfaces["java/util/Stack"] = []string{"java/util/List", "java/util/Collection", "java/lang/Iterable"}
	builtinIfaces["java/time/temporal/ChronoField"] = []string{"java/time/temporal/TemporalField"}
	builtinIfaces["java/time/temporal/ChronoUnit"] = []string{"java/time/temporal/TemporalUnit"}

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		intrinsics[intKey(owner, name, desc)] = in
	}

	// Arrays equals/hashCode/fill/copyOfRange/binarySearch/deepToString.
	type arrKind struct {
		name, desc, valType string
		kind                int
	}
	arrKinds := []arrKind{
		{"byte", "[B", "i32", JCKindByte},
		{"char", "[C", "i32", JCKindChar},
		{"short", "[S", "i32", JCKindShort},
		{"int", "[I", "i32", JCKindInt},
		{"long", "[J", "i64", JCKindLong},
		{"object", "[Ljava/lang/Object;", "i64", JCKindRef},
		{"float", "[F", "i64", JCKindFloat},
		{"double", "[D", "i64", JCKindDouble},
		{"boolean", "[Z", "i32", JCKindBoolean},
	}
	for _, k := range arrKinds {
		add("java/util/Arrays", "equals", "("+k.desc+k.desc+")Z",
			&Intrinsic{Sym: "jc_arrays_equals", Ret: "i32", Params: []string{"i64", "i64", "i32"}, Extra: []string{fmt.Sprintf("i32 %d", k.kind)}})
		add("java/util/Arrays", "hashCode", "("+k.desc+")I",
			&Intrinsic{Sym: "jc_arrays_hashCode", Ret: "i32", Params: []string{"i64", "i32"}, Extra: []string{fmt.Sprintf("i32 %d", k.kind)}})
		add("java/util/Arrays", "copyOfRange", "("+k.desc+"II)"+k.desc,
			&Intrinsic{Sym: "jc_arrays_copy_of_range", Ret: "i64", Params: []string{"i64", "i32", "i32"}})
	}
	fillDefs := []struct {
		desc, valType string
		kind          int
	}{
		{"([BIIB)V", "i32", JCKindByte}, {"([CIIC)V", "i32", JCKindChar},
		{"([SIIS)V", "i32", JCKindShort}, {"([IIII)V", "i32", JCKindInt},
		{"([JIIJ)V", "i64", JCKindLong}, {"([Ljava/lang/Object;IILjava/lang/Object;)V", "i64", JCKindRef},
		{"([FIIF)V", "i64", JCKindFloat}, {"([DIID)V", "i64", JCKindDouble},
		{"([ZIIZ)V", "i32", JCKindBoolean},
	}
	for _, f := range fillDefs {
		add("java/util/Arrays", "fill", f.desc,
			&Intrinsic{Sym: "jc_arrays_fill_range", Ret: "void",
				Params: []string{"i64", "i32", "i32", f.valType, "i32"}, Extra: []string{fmt.Sprintf("i32 %d", f.kind)}})
	}
	add("java/util/Arrays", "deepEquals", "([Ljava/lang/Object;[Ljava/lang/Object;)Z",
		&Intrinsic{Sym: "jc_arrays_deep_equals", Ret: "i32", Params: []string{"i64", "i64"}})
	add("java/util/Arrays", "deepToString", "([Ljava/lang/Object;)Ljava/lang/String;",
		&Intrinsic{Sym: "jc_arrays_deep_to_string", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/lang/StringBuilder"}})

	// Arrays.binarySearch overloads.
	bsReq := []string{"java/util/Comparator"}
	add("java/util/Arrays", "binarySearch", "([Ljava/lang/Object;Ljava/lang/Object;)I",
		&Intrinsic{Sym: "jc_arrays_binary_search_all", Ret: "i32", Params: []string{"i64", "i64", "i64", "i32"}, Extra: []string{"i64 0", fmt.Sprintf("i32 %d", JCKindRef)}})
	add("java/util/Arrays", "binarySearch", "([Ljava/lang/Object;IILjava/lang/Object;)I",
		&Intrinsic{Sym: "jc_arrays_binary_search", Ret: "i32", Params: []string{"i64", "i32", "i32", "i64", "i64", "i32"}, Extra: []string{"i64 0", fmt.Sprintf("i32 %d", JCKindRef)}})
	add("java/util/Arrays", "binarySearch", "([Ljava/lang/Object;Ljava/lang/Object;Ljava/util/Comparator;)I",
		&Intrinsic{Sym: "jc_arrays_binary_search_all", Ret: "i32", Params: []string{"i64", "i64", "i64", "i32"}, Extra: []string{fmt.Sprintf("i32 %d", JCKindRef)}, Requires: bsReq})
	add("java/util/Arrays", "binarySearch", "([Ljava/lang/Object;IILjava/lang/Object;Ljava/util/Comparator;)I",
		&Intrinsic{Sym: "jc_arrays_binary_search", Ret: "i32", Params: []string{"i64", "i32", "i32", "i64", "i64", "i32"}, Extra: []string{fmt.Sprintf("i32 %d", JCKindRef)}, Requires: bsReq})
	for _, k := range []arrKind{
		{"byte", "[B", "i32", JCKindByte}, {"char", "[C", "i32", JCKindChar},
		{"short", "[S", "i32", JCKindShort}, {"int", "[I", "i32", JCKindInt},
		{"long", "[J", "i64", JCKindLong}, {"float", "[F", "i64", JCKindFloat},
		{"double", "[D", "i64", JCKindDouble},
	} {
		prim := map[string]string{"[B": "B", "[C": "C", "[S": "S", "[I": "I", "[J": "J", "[F": "F", "[D": "D"}[k.desc]
		add("java/util/Arrays", "binarySearch", "("+k.desc+prim+")I",
			&Intrinsic{Sym: "jc_arrays_binary_search_all", Ret: "i32", Params: []string{"i64", "i64", "i64", "i32"},
				Extra: []string{"i64 0", fmt.Sprintf("i32 %d", k.kind)}})
		add("java/util/Arrays", "binarySearch", "("+k.desc+"II"+prim+")I",
			&Intrinsic{Sym: "jc_arrays_binary_search", Ret: "i32", Params: []string{"i64", "i32", "i32", "i64", "i64", "i32"},
				Extra: []string{"i64 0", fmt.Sprintf("i32 %d", k.kind)}})
	}

	// Collections helpers and abstract collection constructors.
	add("java/util/Collections", "addAll", "(Ljava/util/Collection;[Ljava/lang/Object;)Z",
		&Intrinsic{Sym: "jc_collections_addAll", Ret: "i32", Params: []string{"i64", "i64"}, Requires: []string{"java/util/Collection"}})
	add("java/util/Collections", "singleton", "(Ljava/lang/Object;)Ljava/util/Set;",
		&Intrinsic{Sym: "jc_collections_singleton_set", Ret: "i64", Params: []string{"i64"},
			Requires: []string{"java/util/HashMap", "java/util/HashSet", "java/util/Set", "java/util/Collections$UnmodifiableSet", "java/util/Collections$UnmodifiableCollection"}})
	add("java/util/Collections", "singletonMap", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/util/Map;",
		&Intrinsic{Sym: "jc_collections_singleton_map", Ret: "i64", Params: []string{"i64", "i64"},
			Requires: []string{"java/util/HashMap", "java/util/Map", "java/util/Collections$UnmodifiableMap", "java/util/Collections$UnmodifiableSet", "java/util/Collections$UnmodifiableCollection"}})
	add("java/util/Collections", "emptyIterator", "()Ljava/util/Iterator;",
		&Intrinsic{Sym: "jc_collections_empty_iterator", Ret: "i64",
			Requires: []string{"java/util/ArrayList", "java/util/Iterator", "java/util/NoSuchElementException"}})
	for _, owner := range []string{"java/util/AbstractCollection", "java/util/AbstractList", "java/util/AbstractSet"} {
		add(owner, "<init>", "()V", &Intrinsic{Sym: "", Ret: "void", Params: []string{"i64"}, Instance: true})
	}
	add("java/util/ArrayList", "toArray", "()[Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_list_to_array", Ret: "i64", Params: []string{"i64", "i64"}, Extra: []string{"i64 0"}, Instance: true})

	// String helpers.
	add("java/lang/String", "getChars", "(II[CI)V",
		&Intrinsic{Sym: "jc_str_getChars", Ret: "void", Params: []string{"i64", "i32", "i32", "i64", "i32"}, Instance: true})
	add("java/lang/String", "codePointCount", "(II)I",
		&Intrinsic{Sym: "jc_str_codePointCount", Ret: "i32", Params: []string{"i64", "i32", "i32"}, Instance: true})
	add("java/lang/String", "lastIndexOf", "(II)I",
		&Intrinsic{Sym: "jc_str_lastIndexOf_char_from", Ret: "i32", Params: []string{"i64", "i32", "i32"}, Instance: true})
	add("java/lang/String", "lastIndexOf", "(Ljava/lang/String;I)I",
		&Intrinsic{Sym: "jc_str_lastIndexOf_str_from", Ret: "i32", Params: []string{"i64", "i64", "i32"}, Instance: true})
	add("java/lang/String", "regionMatches", "(ZILjava/lang/String;II)Z",
		&Intrinsic{Sym: "jc_str_regionMatches", Ret: "i32", Params: []string{"i64", "i32", "i32", "i64", "i32", "i32"}, Instance: true})
	add("java/lang/String", "regionMatches", "(ILjava/lang/String;II)Z",
		&Intrinsic{Sym: "jc_str_regionMatches_plain", Ret: "i32", Params: []string{"i64", "i32", "i64", "i32", "i32"}, Instance: true})
	add("java/lang/String", "compareToIgnoreCase", "(Ljava/lang/String;)I",
		&Intrinsic{Sym: "jc_str_compareToIgnoreCase", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})

	// Complete StringBuilder / StringBuffer surface.
	type ownerRet struct{ owner, ret string }
	sbs := []ownerRet{{"java/lang/StringBuilder", "Ljava/lang/StringBuilder;"}, {"java/lang/StringBuffer", "Ljava/lang/StringBuffer;"}}
	for _, o := range sbs {
		owner, ret := o.owner, o.ret
		sbAdd := func(name, desc, sym, r string, self bool, params ...string) {
			add(owner, name, desc, &Intrinsic{Sym: sym, Ret: r, Params: params, Instance: true, Self: self})
		}
		add(owner, "<init>", "()V", &Intrinsic{Sym: "jc_sb_init", Ret: "void", Params: []string{"i64"}, Instance: true})
		add(owner, "<init>", "(I)V", &Intrinsic{Sym: "jc_sb_init_cap", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
		add(owner, "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_sb_init_str", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "<init>", "(Ljava/lang/CharSequence;)V", &Intrinsic{Sym: "jc_sb_init_seq", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
		sbAdd("append", "(Ljava/lang/String;)"+ret, "jc_sb_append_str", "void", true, "i64", "i64")
		sbAdd("append", "(C)"+ret, "jc_sb_append_char", "void", true, "i64", "i32")
		sbAdd("append", "(I)"+ret, "jc_sb_append_int", "void", true, "i64", "i32")
		sbAdd("append", "(J)"+ret, "jc_sb_append_long", "void", true, "i64", "i64")
		sbAdd("append", "(Z)"+ret, "jc_sb_append_bool", "void", true, "i64", "i32")
		sbAdd("append", "(F)"+ret, "jc_sb_append_float", "void", true, "i64", "i64")
		sbAdd("append", "(D)"+ret, "jc_sb_append_double", "void", true, "i64", "i64")
		sbAdd("append", "(Ljava/lang/Object;)"+ret, "jc_sb_append_obj", "void", true, "i64", "i64")
		sbAdd("append", "([C)"+ret, "jc_sb_append_chars", "void", true, "i64", "i64")
		sbAdd("append", "([CII)"+ret, "jc_sb_append_chars_range", "void", true, "i64", "i64", "i32", "i32")
		sbAdd("append", "(Ljava/lang/StringBuffer;)"+ret, "jc_sb_append_seq", "void", true, "i64", "i64")
		sbAdd("append", "(Ljava/lang/CharSequence;)"+ret, "jc_sb_append_seq", "void", true, "i64", "i64")
		sbAdd("append", "(Ljava/lang/CharSequence;II)"+ret, "jc_sb_append_seq_range", "void", true, "i64", "i64", "i32", "i32")
		sbAdd("appendCodePoint", "(I)"+ret, "jc_sb_append_code_point", "void", true, "i64", "i32")
		sbAdd("reverse", "()"+ret, "jc_sb_reverse", "void", true, "i64")
		sbAdd("insert", "(ILjava/lang/String;)"+ret, "jc_sb_insert_str", "void", true, "i64", "i32", "i64")
		sbAdd("insert", "(IC)"+ret, "jc_sb_insert_char", "void", true, "i64", "i32", "i32")
		sbAdd("insert", "(ILjava/lang/Object;)"+ret, "jc_sb_insert_obj", "void", true, "i64", "i32", "i64")
		sbAdd("insert", "(I[C)"+ret, "jc_sb_insert_chars", "void", true, "i64", "i32", "i64", "i32", "i32")
		intr := intrinsics[intKey(owner, "insert", "(I[C)"+ret)]
		intr.Extra = []string{"i32 0", "i32 -1"}
		sbAdd("insert", "(I[CII)"+ret, "jc_sb_insert_chars", "void", true, "i64", "i32", "i64", "i32", "i32")
		sbAdd("insert", "(ILjava/lang/CharSequence;)"+ret, "jc_sb_insert_seq", "void", true, "i64", "i32", "i64")
		sbAdd("insert", "(ILjava/lang/CharSequence;II)"+ret, "jc_sb_insert_seq_range", "void", true, "i64", "i32", "i64", "i32", "i32")
		sbAdd("insert", "(II)"+ret, "jc_sb_insert_int", "void", true, "i64", "i32", "i32")
		sbAdd("insert", "(IZ)"+ret, "jc_sb_insert_bool", "void", true, "i64", "i32", "i32")
		sbAdd("insert", "(IJ)"+ret, "jc_sb_insert_long", "void", true, "i64", "i32", "i64")
		sbAdd("insert", "(IF)"+ret, "jc_sb_insert_float", "void", true, "i64", "i32", "i64")
		sbAdd("insert", "(ID)"+ret, "jc_sb_insert_double", "void", true, "i64", "i32", "i64")
		sbAdd("delete", "(II)"+ret, "jc_sb_delete_range", "void", true, "i64", "i32", "i32")
		sbAdd("deleteCharAt", "(I)"+ret, "jc_sb_delete_char_at", "void", true, "i64", "i32")
		sbAdd("replace", "(IILjava/lang/String;)"+ret, "jc_sb_replace_range", "void", true, "i64", "i32", "i32", "i64")
		sbAdd("setCharAt", "(IC)V", "jc_sb_set_char_at", "void", false, "i64", "i32", "i32")
		sbAdd("charAt", "(I)C", "jc_sb_char_at", "i32", false, "i64", "i32")
		sbAdd("setLength", "(I)V", "jc_sb_set_length", "void", false, "i64", "i32")
		sbAdd("length", "()I", "jc_sb_length", "i32", false, "i64")
		sbAdd("capacity", "()I", "jc_sb_capacity", "i32", false, "i64")
		sbAdd("ensureCapacity", "(I)V", "jc_sb_ensure_capacity", "void", false, "i64", "i32")
		sbAdd("trimToSize", "()V", "jc_noop", "void", false, "i64")
		sbAdd("getChars", "(II[CI)V", "jc_sb_get_chars", "void", false, "i64", "i32", "i32", "i64", "i32")
		sbAdd("substring", "(I)Ljava/lang/String;", "jc_sb_substring_from", "i64", false, "i64", "i32")
		sbAdd("substring", "(II)Ljava/lang/String;", "jc_sb_substring", "i64", false, "i64", "i32", "i32")
		sbAdd("subSequence", "(II)Ljava/lang/CharSequence;", "jc_sb_substring", "i64", false, "i64", "i32", "i32")
		sbAdd("codePointAt", "(I)I", "jc_sb_code_point_at", "i32", false, "i64", "i32")
		sbAdd("codePointBefore", "(I)I", "jc_sb_code_point_before", "i32", false, "i64", "i32")
		sbAdd("codePointCount", "(II)I", "jc_sb_code_point_count", "i32", false, "i64", "i32", "i32")
		sbAdd("offsetByCodePoints", "(II)I", "jc_sb_offset_by_code_points", "i32", false, "i64", "i32", "i32")
		sbAdd("indexOf", "(Ljava/lang/String;)I", "jc_sb_index_of_str", "i32", false, "i64", "i64")
		sbAdd("indexOf", "(Ljava/lang/String;I)I", "jc_sb_index_of_str_from", "i32", false, "i64", "i64", "i32")
		sbAdd("indexOf", "(I)I", "jc_sb_index_of_char", "i32", false, "i64", "i32", "i32")
		intr = intrinsics[intKey(owner, "indexOf", "(I)I")]
		intr.Extra = []string{"i32 0"}
		sbAdd("indexOf", "(II)I", "jc_sb_index_of_char", "i32", false, "i64", "i32", "i32")
		sbAdd("lastIndexOf", "(Ljava/lang/String;)I", "jc_sb_last_index_of_str", "i32", false, "i64", "i64")
		sbAdd("lastIndexOf", "(Ljava/lang/String;I)I", "jc_sb_last_index_of_str_from", "i32", false, "i64", "i64", "i32")
		sbAdd("lastIndexOf", "(I)I", "jc_sb_last_index_of_char", "i32", false, "i64", "i32", "i32")
		intr = intrinsics[intKey(owner, "lastIndexOf", "(I)I")]
		intr.Extra = []string{"i32 2147483647"}
		sbAdd("lastIndexOf", "(II)I", "jc_sb_last_index_of_char", "i32", false, "i64", "i32", "i32")
		sbAdd("toString", "()Ljava/lang/String;", "jc_sb_to_string", "i64", false, "i64")
		sbAdd("compareTo", "(Ljava/lang/StringBuffer;)I", "jc_sb_compareTo", "i32", false, "i64", "i64")
		sbAdd("compareTo", "(Ljava/lang/StringBuilder;)I", "jc_sb_compareTo", "i32", false, "i64", "i64")
		sbAdd("compareTo", "(Ljava/lang/Object;)I", "jc_sb_compareTo", "i32", false, "i64", "i64")
		sbAdd("chars", "()Ljava/util/stream/IntStream;", "jc_sb_chars", "i64", false, "i64")
		sbAdd("codePoints", "()Ljava/util/stream/IntStream;", "jc_sb_code_points", "i64", false, "i64")
		_ = ret
	}

	// Enum/Class/System.
	add("java/lang/Enum", "valueOf", "(Ljava/lang/Class;Ljava/lang/String;)Ljava/lang/Enum;",
		&Intrinsic{Sym: "jc_enum_valueOf", Ret: "i64", Params: []string{"i64", "i64"}, Requires: []string{"java/lang/IllegalArgumentException"}})
	add("java/lang/Class", "cast", "(Ljava/lang/Object;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_class_cast", Ret: "i64", Params: []string{"ptr", "i64"}, Instance: true, Requires: []string{"java/lang/ClassCastException"}})
	add("java/lang/Class", "getCanonicalName", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_class_getCanonicalName", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/lang/System", "identityHashCode", "(Ljava/lang/Object;)I",
		&Intrinsic{Sym: "jc_system_identityHashCode", Ret: "i32", Params: []string{"i64"}})
	add("java/lang/System", "lineSeparator", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_system_lineSeparator", Ret: "i64"})

	// Objects / Optional / Function.identity.
	add("java/util/Objects", "hashCode", "(Ljava/lang/Object;)I",
		&Intrinsic{Sym: "jc_objects_hashCode", Ret: "i32", Params: []string{"i64"}})
	add("java/util/Objects", "checkIndex", "(II)I",
		&Intrinsic{Sym: "jc_objects_checkIndex", Ret: "i32", Params: []string{"i32", "i32"}, Requires: []string{"java/lang/IndexOutOfBoundsException"}})
	add("java/util/Objects", "checkFromToIndex", "(III)I",
		&Intrinsic{Sym: "jc_objects_checkFromToIndex", Ret: "i32", Params: []string{"i32", "i32", "i32"}, Requires: []string{"java/lang/IndexOutOfBoundsException"}})
	add("java/util/Objects", "checkFromIndexSize", "(III)I",
		&Intrinsic{Sym: "jc_objects_checkFromIndexSize", Ret: "i32", Params: []string{"i32", "i32", "i32"}, Requires: []string{"java/lang/IndexOutOfBoundsException"}})
	optReq2 := []string{"java/util/NoSuchElementException", "java/util/function/Consumer",
		"java/util/function/Supplier", "java/util/function/Function", "java/util/function/Predicate"}
	add("java/util/Optional", "map", "(Ljava/util/function/Function;)Ljava/util/Optional;",
		&Intrinsic{Sym: "jc_optional_map", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: optReq2})
	add("java/util/Optional", "filter", "(Ljava/util/function/Predicate;)Ljava/util/Optional;",
		&Intrinsic{Sym: "jc_optional_filter", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: optReq2})
	add("java/util/function/Function", "identity", "()Ljava/util/function/Function;",
		&Intrinsic{Sym: "jc_function_identity", Ret: "i64", Requires: []string{"java/util/function/Function"}})

	// StringJoiner.
	add("java/util/StringJoiner", "<init>", "(Ljava/lang/CharSequence;)V",
		&Intrinsic{Sym: "jc_sj_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/StringJoiner", "<init>", "(Ljava/lang/CharSequence;Ljava/lang/CharSequence;Ljava/lang/CharSequence;)V",
		&Intrinsic{Sym: "jc_sj_init3", Ret: "void", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true})
	add("java/util/StringJoiner", "add", "(Ljava/lang/CharSequence;)Ljava/util/StringJoiner;",
		&Intrinsic{Sym: "jc_sj_add", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Self: true})
	add("java/util/StringJoiner", "merge", "(Ljava/util/StringJoiner;)Ljava/util/StringJoiner;",
		&Intrinsic{Sym: "jc_sj_merge", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Self: true})
	add("java/util/StringJoiner", "setEmptyValue", "(Ljava/lang/CharSequence;)Ljava/util/StringJoiner;",
		&Intrinsic{Sym: "jc_sj_setEmptyValue", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Self: true})
	add("java/util/StringJoiner", "toString", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_sj_toString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/StringJoiner", "length", "()I",
		&Intrinsic{Sym: "jc_sj_length", Ret: "i32", Params: []string{"i64"}, Instance: true})

	// UUID.
	add("java/util/UUID", "<init>", "(JJ)V",
		&Intrinsic{Sym: "jc_uuid_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/util/UUID", "randomUUID", "()Ljava/util/UUID;",
		&Intrinsic{Sym: "jc_uuid_random", Ret: "i64"})
	add("java/util/UUID", "fromString", "(Ljava/lang/String;)Ljava/util/UUID;",
		&Intrinsic{Sym: "jc_uuid_fromString", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/lang/IllegalArgumentException"}})
	add("java/util/UUID", "getMostSignificantBits", "()J",
		&Intrinsic{Sym: "jc_uuid_getMost", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/UUID", "getLeastSignificantBits", "()J",
		&Intrinsic{Sym: "jc_uuid_getLeast", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/UUID", "toString", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_uuid_toString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/UUID", "equals", "(Ljava/lang/Object;)Z",
		&Intrinsic{Sym: "jc_uuid_equals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/UUID", "hashCode", "()I",
		&Intrinsic{Sym: "jc_uuid_hashCode", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/UUID", "compareTo", "(Ljava/util/UUID;)I",
		&Intrinsic{Sym: "jc_uuid_compareTo", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/UUID", "version", "()I",
		&Intrinsic{Sym: "jc_uuid_version", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/UUID", "variant", "()I",
		&Intrinsic{Sym: "jc_uuid_variant", Ret: "i32", Params: []string{"i64"}, Instance: true})

	// StringTokenizer.
	add("java/util/StringTokenizer", "<init>", "(Ljava/lang/String;)V",
		&Intrinsic{Sym: "jc_stringtokenizer_init", Ret: "void", Params: []string{"i64", "i64", "i64", "i32"}, Extra: []string{"i64 0", "i32 0"}, Instance: true})
	add("java/util/StringTokenizer", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V",
		&Intrinsic{Sym: "jc_stringtokenizer_init", Ret: "void", Params: []string{"i64", "i64", "i64", "i32"}, Extra: []string{"i32 0"}, Instance: true})
	add("java/util/StringTokenizer", "<init>", "(Ljava/lang/String;Ljava/lang/String;Z)V",
		&Intrinsic{Sym: "jc_stringtokenizer_init", Ret: "void", Params: []string{"i64", "i64", "i64", "i32"}, Instance: true})
	add("java/util/StringTokenizer", "hasMoreTokens", "()Z",
		&Intrinsic{Sym: "jc_stringtokenizer_hasMoreTokens", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/StringTokenizer", "nextToken", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_stringtokenizer_nextToken", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/NoSuchElementException"}})
	add("java/util/StringTokenizer", "nextToken", "(Ljava/lang/String;)Ljava/lang/String;",
		&Intrinsic{Sym: "jc_stringtokenizer_nextTokenDelim", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/util/NoSuchElementException"}})
	add("java/util/StringTokenizer", "hasMoreElements", "()Z",
		&Intrinsic{Sym: "jc_stringtokenizer_hasMoreTokens", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/StringTokenizer", "nextElement", "()Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_stringtokenizer_nextToken", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/NoSuchElementException"}})
	add("java/util/StringTokenizer", "countTokens", "()I",
		&Intrinsic{Sym: "jc_stringtokenizer_countTokens", Ret: "i32", Params: []string{"i64"}, Instance: true})

	// Stack.
	add("java/util/Stack", "<init>", "()V", &Intrinsic{Sym: "jc_list_init", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/util/Stack", "push", "(Ljava/lang/Object;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_stack_push", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/Stack", "pop", "()Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_stack_pop", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/EmptyStackException"}})
	add("java/util/Stack", "peek", "()Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_stack_peek", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/EmptyStackException"}})
	add("java/util/Stack", "empty", "()Z",
		&Intrinsic{Sym: "jc_stack_empty", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/Stack", "search", "(Ljava/lang/Object;)I",
		&Intrinsic{Sym: "jc_stack_search", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	for _, m := range []struct {
		name, desc, sym, ret string
		params               []string
	}{
		{"size", "()I", "jc_list_size", "i32", []string{"i64"}},
		{"isEmpty", "()Z", "jc_list_isEmpty", "i32", []string{"i64"}},
		{"add", "(Ljava/lang/Object;)Z", "jc_list_add", "i32", []string{"i64", "i64"}},
		{"addElement", "(Ljava/lang/Object;)V", "jc_list_add", "void", []string{"i64", "i64"}},
		{"get", "(I)Ljava/lang/Object;", "jc_list_get", "i64", []string{"i64", "i32"}},
		{"set", "(ILjava/lang/Object;)Ljava/lang/Object;", "jc_list_set", "i64", []string{"i64", "i32", "i64"}},
		{"remove", "(I)Ljava/lang/Object;", "jc_list_remove_at", "i64", []string{"i64", "i32"}},
		{"contains", "(Ljava/lang/Object;)Z", "jc_list_contains", "i32", []string{"i64", "i64"}},
		{"indexOf", "(Ljava/lang/Object;)I", "jc_list_index_of", "i32", []string{"i64", "i64"}},
		{"clear", "()V", "jc_list_clear", "void", []string{"i64"}},
		{"iterator", "()Ljava/util/Iterator;", "jc_list_iterator", "i64", []string{"i64"}},
		{"toString", "()Ljava/lang/String;", "jc_list_to_string", "i64", []string{"i64"}},
		{"toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;", "jc_list_to_array", "i64", []string{"i64", "i64"}},
	} {
		add("java/util/Stack", m.name, m.desc, &Intrinsic{Sym: m.sym, Ret: m.ret, Params: m.params, Instance: true})
	}
	add("java/util/Stack", "toArray", "()[Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_list_to_array", Ret: "i64", Params: []string{"i64", "i64"}, Extra: []string{"i64 0"}, Instance: true})

	// java.io additions.
	add("java/io/UncheckedIOException", "<init>", "(Ljava/io/IOException;)V",
		&Intrinsic{Sym: "jc_throwable_init_cause_only", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/UncheckedIOException", "<init>", "(Ljava/lang/String;Ljava/io/IOException;)V",
		&Intrinsic{Sym: "jc_throwable_init_cause", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/io/UncheckedIOException", "getCause", "()Ljava/io/IOException;",
		&Intrinsic{Sym: "jc_throwable_getCause", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/io/CharArrayReader", "<init>", "([C)V",
		&Intrinsic{Sym: "jc_chararray_reader_init", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Extra: []string{"i32 0", "i32 -1"}, Instance: true})
	add("java/io/CharArrayReader", "<init>", "([CII)V",
		&Intrinsic{Sym: "jc_chararray_reader_init", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	add("java/io/DataInputStream", "readFully", "([BII)V",
		&Intrinsic{Sym: "jc_dis_readFully_range", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	add("java/io/DataInputStream", "readLine", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_dis_readLine", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/io/DataOutputStream", "writeBytes", "(Ljava/lang/String;)V",
		&Intrinsic{Sym: "jc_dos_writeBytes", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/DataOutputStream", "writeChars", "(Ljava/lang/String;)V",
		&Intrinsic{Sym: "jc_dos_writeChars", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})

	// java.text basics.
	dfReq2 := []string{"java/util/Date", "java/text/ParseException", "java/text/ParsePosition",
		"java/text/DateFormatSymbols", "java/text/NumberFormat", "java/util/Calendar",
		"java/util/TimeZone", "java/lang/IllegalArgumentException"}
	add("java/text/ParseException", "<init>", "(Ljava/lang/String;I)V",
		&Intrinsic{Sym: "jc_parse_exception_init", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true})
	add("java/text/ParseException", "getErrorOffset", "()I",
		&Intrinsic{Sym: "jc_parse_exception_getErrorOffset", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/text/ParsePosition", "<init>", "(I)V",
		&Intrinsic{Sym: "jc_parse_position_init", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/text/ParsePosition", "getIndex", "()I",
		&Intrinsic{Sym: "jc_parse_position_getIndex", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/text/ParsePosition", "setIndex", "(I)V",
		&Intrinsic{Sym: "jc_parse_position_setIndex", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/text/ParsePosition", "getErrorIndex", "()I",
		&Intrinsic{Sym: "jc_parse_position_getErrorIndex", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/text/ParsePosition", "setErrorIndex", "(I)V",
		&Intrinsic{Sym: "jc_parse_position_setErrorIndex", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/text/ParsePosition", "toString", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_parse_position_toString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/text/SimpleDateFormat", "<init>", "()V",
		&Intrinsic{Sym: "jc_sdf_init_default", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: dfReq2})
	add("java/text/SimpleDateFormat", "toPattern", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_sdf_toPattern", Ret: "i64", Params: []string{"i64"}, Instance: true})
	for _, owner := range []string{"java/text/DateFormat", "java/text/SimpleDateFormat"} {
		add(owner, "parse", "(Ljava/lang/String;)Ljava/util/Date;",
			&Intrinsic{Sym: "jc_sdf_parse", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: dfReq2})
		add(owner, "parse", "(Ljava/lang/String;Ljava/text/ParsePosition;)Ljava/util/Date;",
			&Intrinsic{Sym: "jc_sdf_parse_pos", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: dfReq2})
		add(owner, "setLenient", "(Z)V",
			&Intrinsic{Sym: "jc_sdf_setLenient", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
		add(owner, "isLenient", "()Z",
			&Intrinsic{Sym: "jc_sdf_isLenient", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(owner, "setTimeZone", "(Ljava/util/TimeZone;)V",
			&Intrinsic{Sym: "jc_sdf_setTimeZone", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "getTimeZone", "()Ljava/util/TimeZone;",
			&Intrinsic{Sym: "jc_sdf_getTimeZone", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(owner, "setCalendar", "(Ljava/util/Calendar;)V",
			&Intrinsic{Sym: "jc_sdf_setCalendar", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "getCalendar", "()Ljava/util/Calendar;",
			&Intrinsic{Sym: "jc_sdf_getCalendar", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(owner, "setNumberFormat", "(Ljava/text/NumberFormat;)V",
			&Intrinsic{Sym: "jc_sdf_setNumberFormat", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "getNumberFormat", "()Ljava/text/NumberFormat;",
			&Intrinsic{Sym: "jc_sdf_getNumberFormat", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(owner, "setDateFormatSymbols", "(Ljava/text/DateFormatSymbols;)V",
			&Intrinsic{Sym: "jc_sdf_setDateFormatSymbols", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "getDateFormatSymbols", "()Ljava/text/DateFormatSymbols;",
			&Intrinsic{Sym: "jc_sdf_getDateFormatSymbols", Ret: "i64", Params: []string{"i64"}, Instance: true})
	}

	// java.util.logging Level/Logger.
	lvlReq := []string{"java/util/logging/Level", "java/lang/IllegalArgumentException"}
	add("java/util/logging/Level", "<init>", "(Ljava/lang/String;I)V",
		&Intrinsic{Sym: "jc_level_init", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true})
	add("java/util/logging/Level", "<init>", "(Ljava/lang/String;ILjava/lang/String;)V",
		&Intrinsic{Sym: "jc_level_init3", Ret: "void", Params: []string{"i64", "i64", "i32", "i64"}, Instance: true})
	add("java/util/logging/Level", "getName", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_level_getName", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/logging/Level", "getLocalizedName", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_level_getLocalizedName", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/logging/Level", "getResourceBundleName", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_level_getResourceBundleName", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/logging/Level", "intValue", "()I",
		&Intrinsic{Sym: "jc_level_intValue", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/logging/Level", "toString", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_level_toString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/logging/Level", "equals", "(Ljava/lang/Object;)Z",
		&Intrinsic{Sym: "jc_level_equals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/logging/Level", "hashCode", "()I",
		&Intrinsic{Sym: "jc_level_hashCode", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/logging/Level", "compareTo", "(Ljava/util/logging/Level;)I",
		&Intrinsic{Sym: "jc_level_compareTo", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/logging/Level", "parse", "(Ljava/lang/String;)Ljava/util/logging/Level;",
		&Intrinsic{Sym: "jc_level_parse", Ret: "i64", Params: []string{"i64"}, Requires: lvlReq})
	for i, nm := range []string{"OFF", "SEVERE", "WARNING", "INFO", "CONFIG", "FINE", "FINER", "FINEST", "ALL"} {
		staticKinds["java/util/logging/Level."+nm] = fmt.Sprintf("level_%d", i)
	}
	logReq := append(append([]string{}, lvlReq...), "java/lang/Throwable")
	add("java/util/logging/Logger", "getLogger", "(Ljava/lang/String;)Ljava/util/logging/Logger;",
		&Intrinsic{Sym: "jc_logger_getLogger", Ret: "i64", Params: []string{"i64"}, Requires: logReq})
	add("java/util/logging/Logger", "getLogger", "(Ljava/lang/String;Ljava/lang/String;)Ljava/util/logging/Logger;",
		&Intrinsic{Sym: "jc_logger_getLogger2", Ret: "i64", Params: []string{"i64", "i64"}, Requires: logReq})
	add("java/util/logging/Logger", "getAnonymousLogger", "()Ljava/util/logging/Logger;",
		&Intrinsic{Sym: "jc_logger_anonymous", Ret: "i64", Params: []string{"i64"}, Extra: []string{"i64 0"}, Requires: logReq})
	add("java/util/logging/Logger", "getAnonymousLogger", "(Ljava/lang/String;)Ljava/util/logging/Logger;",
		&Intrinsic{Sym: "jc_logger_anonymous", Ret: "i64", Params: []string{"i64"}, Requires: logReq})
	add("java/util/logging/Logger", "getGlobal", "()Ljava/util/logging/Logger;",
		&Intrinsic{Sym: "jc_logger_global", Ret: "i64", Requires: logReq})
	for _, m := range []struct {
		name, desc, sym, ret string
		params               []string
	}{
		{"getName", "()Ljava/lang/String;", "jc_logger_getName", "i64", []string{"i64"}},
		{"getLevel", "()Ljava/util/logging/Level;", "jc_logger_getLevel", "i64", []string{"i64"}},
		{"setLevel", "(Ljava/util/logging/Level;)V", "jc_logger_setLevel", "void", []string{"i64", "i64"}},
		{"getParent", "()Ljava/util/logging/Logger;", "jc_logger_getParent", "i64", []string{"i64"}},
		{"setParent", "(Ljava/util/logging/Logger;)V", "jc_logger_setParent", "void", []string{"i64", "i64"}},
		{"getUseParentHandlers", "()Z", "jc_logger_getUseParentHandlers", "i32", []string{"i64"}},
		{"setUseParentHandlers", "(Z)V", "jc_logger_setUseParentHandlers", "void", []string{"i64", "i32"}},
		{"isLoggable", "(Ljava/util/logging/Level;)Z", "jc_logger_isLoggable", "i32", []string{"i64", "i64"}},
		{"log", "(Ljava/util/logging/Level;Ljava/lang/String;)V", "jc_logger_log", "void", []string{"i64", "i64", "i64"}},
		{"log", "(Ljava/util/logging/Level;Ljava/lang/String;Ljava/lang/Object;)V", "jc_logger_log_arg", "void", []string{"i64", "i64", "i64", "i64"}},
		{"log", "(Ljava/util/logging/Level;Ljava/lang/String;[Ljava/lang/Object;)V", "jc_logger_log_args", "void", []string{"i64", "i64", "i64", "i64"}},
		{"log", "(Ljava/util/logging/Level;Ljava/lang/String;Ljava/lang/Throwable;)V", "jc_logger_log_throw", "void", []string{"i64", "i64", "i64", "i64"}},
		{"toString", "()Ljava/lang/String;", "jc_logger_toString", "i64", []string{"i64"}},
	} {
		in := &Intrinsic{Sym: m.sym, Ret: m.ret, Params: m.params, Instance: true, Requires: logReq}
		if m.name == "toString" {
			in.Requires = nil
		}
		add("java/util/logging/Logger", m.name, m.desc, in)
	}
	for i, nm := range []string{"severe", "warning", "info", "config", "fine", "finer", "finest"} {
		idx := i + 1
		if nm == "config" {
			idx = 4
		} else if nm == "fine" {
			idx = 5
		} else if nm == "finer" {
			idx = 6
		} else if nm == "finest" {
			idx = 7
		}
		add("java/util/logging/Logger", nm, "(Ljava/lang/String;)V",
			&Intrinsic{Sym: "jc_logger_log_simple", Ret: "void", Params: []string{"i64", "i64", "i32"}, Extra: []string{fmt.Sprintf("i32 %d", idx)}, Instance: true, Requires: logReq})
	}

	// java.time.temporal ChronoField / ChronoUnit constants and enum surface.
	cfNames := []string{
		"NANO_OF_SECOND", "NANO_OF_DAY", "MICRO_OF_SECOND", "MICRO_OF_DAY",
		"MILLI_OF_SECOND", "MILLI_OF_DAY", "SECOND_OF_MINUTE", "SECOND_OF_DAY",
		"MINUTE_OF_HOUR", "MINUTE_OF_DAY", "HOUR_OF_AMPM", "CLOCK_HOUR_OF_AMPM",
		"HOUR_OF_DAY", "CLOCK_HOUR_OF_DAY", "AMPM_OF_DAY", "DAY_OF_WEEK",
		"ALIGNED_DAY_OF_WEEK_IN_MONTH", "ALIGNED_DAY_OF_WEEK_IN_YEAR", "DAY_OF_MONTH",
		"DAY_OF_YEAR", "EPOCH_DAY", "ALIGNED_WEEK_OF_MONTH", "ALIGNED_WEEK_OF_YEAR",
		"MONTH_OF_YEAR", "PROLEPTIC_MONTH", "YEAR_OF_ERA", "YEAR", "ERA",
		"INSTANT_SECONDS", "OFFSET_SECONDS",
	}
	for i, nm := range cfNames {
		staticKinds["java/time/temporal/ChronoField."+nm] = fmt.Sprintf("cf_%d", i)
	}
	cuNames := []string{
		"NANOS", "MICROS", "MILLIS", "SECONDS", "MINUTES", "HOURS", "HALF_DAYS",
		"DAYS", "WEEKS", "MONTHS", "YEARS", "DECADES", "CENTURIES", "MILLENNIA",
		"ERAS", "FOREVER",
	}
	for i, nm := range cuNames {
		staticKinds["java/time/temporal/ChronoUnit."+nm] = fmt.Sprintf("cu_%d", i)
	}
	cfReq := []string{"java/time/temporal/ChronoField", "java/time/temporal/ChronoUnit",
		"java/time/temporal/TemporalUnit", "java/lang/IllegalArgumentException",
		"[Ljava/time/temporal/ChronoField;", "[Ljava/time/temporal/ChronoUnit;"}
	add("java/time/temporal/ChronoField", "values", "()[Ljava/time/temporal/ChronoField;",
		&Intrinsic{Sym: "jc_chronofield_values", Ret: "i64", Requires: cfReq})
	add("java/time/temporal/ChronoField", "valueOf", "(Ljava/lang/String;)Ljava/time/temporal/ChronoField;",
		&Intrinsic{Sym: "jc_chronofield_valueOf", Ret: "i64", Params: []string{"i64"}, Requires: cfReq})
	add("java/time/temporal/ChronoUnit", "values", "()[Ljava/time/temporal/ChronoUnit;",
		&Intrinsic{Sym: "jc_chronounit_values", Ret: "i64", Requires: cfReq})
	add("java/time/temporal/ChronoUnit", "valueOf", "(Ljava/lang/String;)Ljava/time/temporal/ChronoUnit;",
		&Intrinsic{Sym: "jc_chronounit_valueOf", Ret: "i64", Params: []string{"i64"}, Requires: cfReq})
	add("java/time/temporal/ChronoField", "getBaseUnit", "()Ljava/time/temporal/TemporalUnit;",
		&Intrinsic{Sym: "jc_chronofield_baseUnit", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: cfReq})
	add("java/time/temporal/ChronoField", "getRangeUnit", "()Ljava/time/temporal/TemporalUnit;",
		&Intrinsic{Sym: "jc_chronofield_rangeUnit", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: cfReq})
	add("java/time/temporal/ChronoField", "isDateBased", "()Z",
		&Intrinsic{Sym: "jc_chronofield_isDateBased", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/time/temporal/ChronoField", "isTimeBased", "()Z",
		&Intrinsic{Sym: "jc_chronofield_isTimeBased", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/time/temporal/ChronoField", "checkValidValue", "(J)J",
		&Intrinsic{Sym: "jc_chronofield_checkValidValue", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/time/temporal/ChronoField", "checkValidIntValue", "(J)I",
		&Intrinsic{Sym: "jc_chronofield_checkValidIntValue", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/time/temporal/ChronoUnit", "toString", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_chronounit_toString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/time/temporal/ChronoUnit", "isDateBased", "()Z",
		&Intrinsic{Sym: "jc_chronounit_isDateBased", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/time/temporal/ChronoUnit", "isTimeBased", "()Z",
		&Intrinsic{Sym: "jc_chronounit_isTimeBased", Ret: "i32", Params: []string{"i64"}, Instance: true})
	staticKinds["java/time/LocalDate.MIN"] = "ld_min"
	staticKinds["java/time/LocalDate.MAX"] = "ld_max"
	staticKinds["java/time/Instant.MIN"] = "inst_min"
	staticKinds["java/time/Instant.MAX"] = "inst_max"
	staticKinds["java/time/ZoneId.SHORT_IDS"] = "zone_short_ids"
}

// Local aliases matching runtime element kind values.
const (
	JCKindByte    = 0
	JCKindChar    = 1
	JCKindShort   = 2
	JCKindInt     = 3
	JCKindLong    = 4
	JCKindRef     = 5
	JCKindFloat   = 6
	JCKindDouble  = 7
	JCKindBoolean = 8
)
