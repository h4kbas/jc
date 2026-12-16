package compile

import "fmt"

// Compatibility additions driven by the popular-JAR check report
// (docs/check-report.md). They cover P0 interface metadata and P1 core
// language, collections and platform surface.

func init() {
	// Core interfaces used in signatures and checked casts. The runtime
	// itable resolver only needs method names/descriptors; builtinIfaces
	// below records the interface inheritance graph.
	for name, def := range map[string]builtinDef{
		"java/util/SortedMap": {Name: "java/util/SortedMap", Super: "java/util/Map", IsIface: true, Size: 8,
			Methods: [][2]string{{"comparator", "()Ljava/util/Comparator;"}, {"subMap", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/util/SortedMap;"},
				{"headMap", "(Ljava/lang/Object;)Ljava/util/SortedMap;"}, {"tailMap", "(Ljava/lang/Object;)Ljava/util/SortedMap;"},
				{"firstKey", "()Ljava/lang/Object;"}, {"lastKey", "()Ljava/lang/Object;"}, {"keySet", "()Ljava/util/Set;"},
				{"values", "()Ljava/util/Collection;"}, {"entrySet", "()Ljava/util/Set;"}, {"size", "()I"}, {"isEmpty", "()Z"},
				{"containsKey", "(Ljava/lang/Object;)Z"}, {"containsValue", "(Ljava/lang/Object;)Z"}, {"get", "(Ljava/lang/Object;)Ljava/lang/Object;"},
				{"put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;"}, {"remove", "(Ljava/lang/Object;)Ljava/lang/Object;"},
				{"putAll", "(Ljava/util/Map;)V"}, {"clear", "()V"}}},
		"java/util/NavigableMap": {Name: "java/util/NavigableMap", Super: "java/util/SortedMap", IsIface: true, Size: 8,
			Methods: [][2]string{{"lowerEntry", "(Ljava/lang/Object;)Ljava/util/Map$Entry;"}, {"lowerKey", "(Ljava/lang/Object;)Ljava/lang/Object;"},
				{"floorEntry", "(Ljava/lang/Object;)Ljava/util/Map$Entry;"}, {"floorKey", "(Ljava/lang/Object;)Ljava/lang/Object;"},
				{"ceilingEntry", "(Ljava/lang/Object;)Ljava/util/Map$Entry;"}, {"ceilingKey", "(Ljava/lang/Object;)Ljava/lang/Object;"},
				{"higherEntry", "(Ljava/lang/Object;)Ljava/util/Map$Entry;"}, {"higherKey", "(Ljava/lang/Object;)Ljava/lang/Object;"},
				{"firstEntry", "()Ljava/util/Map$Entry;"}, {"lastEntry", "()Ljava/util/Map$Entry;"},
				{"pollFirstEntry", "()Ljava/util/Map$Entry;"}, {"pollLastEntry", "()Ljava/util/Map$Entry;"},
				{"descendingMap", "()Ljava/util/NavigableMap;"}, {"navigableKeySet", "()Ljava/util/NavigableSet;"},
				{"descendingKeySet", "()Ljava/util/NavigableSet;"},
				{"subMap", "(Ljava/lang/Object;ZLjava/lang/Object;Z)Ljava/util/NavigableMap;"},
				{"headMap", "(Ljava/lang/Object;Z)Ljava/util/NavigableMap;"},
				{"tailMap", "(Ljava/lang/Object;Z)Ljava/util/NavigableMap;"}}},
		"java/util/SortedSet": {Name: "java/util/SortedSet", Super: "java/util/Set", IsIface: true, Size: 8,
			Methods: [][2]string{{"comparator", "()Ljava/util/Comparator;"}, {"subSet", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/util/SortedSet;"},
				{"headSet", "(Ljava/lang/Object;)Ljava/util/SortedSet;"}, {"tailSet", "(Ljava/lang/Object;)Ljava/util/SortedSet;"},
				{"first", "()Ljava/lang/Object;"}, {"last", "()Ljava/lang/Object;"}, {"size", "()I"}, {"isEmpty", "()Z"},
				{"contains", "(Ljava/lang/Object;)Z"}, {"add", "(Ljava/lang/Object;)Z"}, {"remove", "(Ljava/lang/Object;)Z"},
				{"clear", "()V"}, {"iterator", "()Ljava/util/Iterator;"}}},
		"java/util/NavigableSet": {Name: "java/util/NavigableSet", Super: "java/util/SortedSet", IsIface: true, Size: 8,
			Methods: [][2]string{{"lower", "(Ljava/lang/Object;)Ljava/lang/Object;"}, {"floor", "(Ljava/lang/Object;)Ljava/lang/Object;"},
				{"ceiling", "(Ljava/lang/Object;)Ljava/lang/Object;"}, {"higher", "(Ljava/lang/Object;)Ljava/lang/Object;"},
				{"pollFirst", "()Ljava/lang/Object;"}, {"pollLast", "()Ljava/lang/Object;"},
				{"descendingSet", "()Ljava/util/NavigableSet;"}, {"descendingIterator", "()Ljava/util/Iterator;"},
				{"subSet", "(Ljava/lang/Object;ZLjava/lang/Object;Z)Ljava/util/NavigableSet;"},
				{"headSet", "(Ljava/lang/Object;Z)Ljava/util/NavigableSet;"},
				{"tailSet", "(Ljava/lang/Object;Z)Ljava/util/NavigableSet;"}}},
		"java/util/ListIterator": {Name: "java/util/ListIterator", Super: "java/util/Iterator", IsIface: true, Size: 8,
			Methods: [][2]string{{"hasNext", "()Z"}, {"next", "()Ljava/lang/Object;"}, {"hasPrevious", "()Z"},
				{"previous", "()Ljava/lang/Object;"}, {"nextIndex", "()I"}, {"previousIndex", "()I"},
				{"remove", "()V"}, {"set", "(Ljava/lang/Object;)V"}, {"add", "(Ljava/lang/Object;)V"}}},
		"java/util/RandomAccess": {Name: "java/util/RandomAccess", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/lang/reflect/Member": {Name: "java/lang/reflect/Member", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getDeclaringClass", "()Ljava/lang/Class;"}, {"getModifiers", "()I"},
				{"isSynthetic", "()Z"}, {"getName", "()Ljava/lang/String;"}}},
		"java/io/DataInput": {Name: "java/io/DataInput", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"readBoolean", "()Z"}, {"readByte", "()B"}, {"readChar", "()C"}, {"readShort", "()S"},
				{"readInt", "()I"}, {"readLong", "()J"}, {"readFloat", "()F"}, {"readDouble", "()D"},
				{"readLine", "()Ljava/lang/String;"}, {"readUTF", "()Ljava/lang/String;"},
				{"readFully", "([B)V"}, {"readFully", "([BII)V"}, {"skipBytes", "(I)I"}}},
		"java/io/DataOutput": {Name: "java/io/DataOutput", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"write", "(I)V"}, {"write", "([B)V"}, {"write", "([BII)V"},
				{"writeBoolean", "(Z)V"}, {"writeByte", "(I)V"}, {"writeShort", "(I)V"}, {"writeChar", "(I)V"},
				{"writeInt", "(I)V"}, {"writeLong", "(J)V"}, {"writeFloat", "(F)V"}, {"writeDouble", "(D)V"},
				{"writeBytes", "(Ljava/lang/String;)V"}, {"writeChars", "(Ljava/lang/String;)V"}, {"writeUTF", "(Ljava/lang/String;)V"}}},
		"java/io/Flushable": {Name: "java/io/Flushable", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"flush", "()V"}}},
		"java/util/concurrent/ConcurrentMap": {Name: "java/util/concurrent/ConcurrentMap", Super: "java/util/Map", IsIface: true, Size: 8,
			Methods: [][2]string{{"putIfAbsent", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"remove", "(Ljava/lang/Object;Ljava/lang/Object;)Z"},
				{"replace", "(Ljava/lang/Object;Ljava/lang/Object;)Z"},
				{"replace", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;"}}},
		"java/lang/Appendable": {Name: "java/lang/Appendable", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"append", "(Ljava/lang/CharSequence;)Ljava/lang/Appendable;"},
				{"append", "(Ljava/lang/CharSequence;II)Ljava/lang/Appendable;"},
				{"append", "(C)Ljava/lang/Appendable;"}}},
		"java/lang/Readable": {Name: "java/lang/Readable", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"read", "(Ljava/nio/CharBuffer;)I"}}},
		"java/util/function/UnaryOperator": {Name: "java/util/function/UnaryOperator", Super: "java/util/function/Function", IsIface: true, Size: 8,
			Methods: [][2]string{{"apply", "(Ljava/lang/Object;)Ljava/lang/Object;"}}},
		"java/security/PrivilegedAction": {Name: "java/security/PrivilegedAction", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"run", "()Ljava/lang/Object;"}}},
		"java/security/PrivilegedExceptionAction": {Name: "java/security/PrivilegedExceptionAction", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"run", "()Ljava/lang/Object;"}}},

		// Abstract collection bases used by library and user subclasses.
		"java/util/AbstractCollection":     {Name: "java/util/AbstractCollection", Super: "java/lang/Object", Size: 16},
		"java/util/AbstractList":           {Name: "java/util/AbstractList", Super: "java/util/AbstractCollection", Size: 16},
		"java/util/AbstractSet":            {Name: "java/util/AbstractSet", Super: "java/util/AbstractCollection", Size: 16},
		"java/util/AbstractQueue":          {Name: "java/util/AbstractQueue", Super: "java/util/AbstractCollection", Size: 16},
		"java/util/AbstractSequentialList": {Name: "java/util/AbstractSequentialList", Super: "java/util/AbstractList", Size: 16},

		// Small utility classes referenced across artifacts.
		"java/util/StringJoiner":                    {Name: "java/util/StringJoiner", Super: "java/lang/Object", Size: 32},
		"java/util/UUID":                            {Name: "java/util/UUID", Super: "java/lang/Object", Size: 32},
		"java/util/StringTokenizer":                 {Name: "java/util/StringTokenizer", Super: "java/lang/Object", Size: 32},
		"java/util/Stack":                           {Name: "java/util/Stack", Super: "java/util/ArrayList", Size: 24},
		"java/io/UncheckedIOException":              {Name: "java/io/UncheckedIOException", Super: "java/lang/RuntimeException", Size: 40},
		"java/io/CharConversionException":           {Name: "java/io/CharConversionException", Super: "java/io/IOException", Size: 40},
		"java/nio/file/FileSystemNotFoundException": {Name: "java/nio/file/FileSystemNotFoundException", Super: "java/lang/RuntimeException", Size: 40},
		"java/security/PrivilegedActionException":   {Name: "java/security/PrivilegedActionException", Super: "java/lang/Exception", Size: 40},
		"java/security/AccessControlContext":        {Name: "java/security/AccessControlContext", Super: "java/lang/Object", Size: 8},
		"java/text/ParsePosition":                   {Name: "java/text/ParsePosition", Super: "java/lang/Object", Size: 24},
		"java/text/ParseException":                  {Name: "java/text/ParseException", Super: "java/lang/Exception", Size: 48},

		// java.time temporal enums and constants.
		"java/time/temporal/ChronoField": {Name: "java/time/temporal/ChronoField", Super: "java/lang/Enum", Size: 24},
		"java/time/temporal/ChronoUnit":  {Name: "java/time/temporal/ChronoUnit", Super: "java/lang/Enum", Size: 24},

		// Logging basics.
		"java/util/logging/Level":           {Name: "java/util/logging/Level", Super: "java/lang/Object", Size: 24},
		"java/util/logging/Logger":          {Name: "java/util/logging/Logger", Super: "java/lang/Object", Size: 24},
		"java/util/logging/LogManager":      {Name: "java/util/logging/LogManager", Super: "java/lang/Object", Size: 16},
		"java/util/logging/LogRecord":       {Name: "java/util/logging/LogRecord", Super: "java/lang/Object", Size: 32},
		"java/util/logging/Handler":         {Name: "java/util/logging/Handler", Super: "java/lang/Object", Size: 24},
		"java/util/logging/ConsoleHandler":  {Name: "java/util/logging/ConsoleHandler", Super: "java/util/logging/Handler", Size: 24},
		"java/util/logging/FileHandler":     {Name: "java/util/logging/FileHandler", Super: "java/util/logging/Handler", Size: 24},
		"java/util/logging/Formatter":       {Name: "java/util/logging/Formatter", Super: "java/lang/Object", Size: 8},
		"java/util/logging/SimpleFormatter": {Name: "java/util/logging/SimpleFormatter", Super: "java/util/logging/Formatter", Size: 8},
	} {
		builtinDefs[name] = def
	}

	// Interface inheritance for runtime-defined classes.
	extends := map[string][]string{
		"java/util/SortedMap":                        {"java/util/Map"},
		"java/util/NavigableMap":                     {"java/util/SortedMap"},
		"java/util/SortedSet":                        {"java/util/Set"},
		"java/util/NavigableSet":                     {"java/util/SortedSet"},
		"java/util/ListIterator":                     {"java/util/Iterator"},
		"java/lang/reflect/Member":                   {"java/lang/reflect/AnnotatedElement"},
		"java/io/Flushable":                          {},
		"java/util/concurrent/ConcurrentMap":         {"java/util/Map"},
		"java/util/function/UnaryOperator":           {"java/util/function/Function"},
		"java/util/AbstractCollection":               {"java/util/Collection"},
		"java/util/AbstractList":                     {"java/util/List"},
		"java/util/AbstractSet":                      {"java/util/Set"},
		"java/util/AbstractQueue":                    {"java/util/Queue"},
		"java/util/AbstractSequentialList":           {"java/util/List"},
		"java/io/DataInputStream":                    {"java/io/DataInput"},
		"java/io/DataOutputStream":                   {"java/io/DataOutput"},
		"java/io/Reader":                             {"java/lang/Readable"},
		"java/io/Writer":                             {"java/lang/Appendable"},
		"java/io/StringWriter":                       {"java/lang/Appendable"},
		"java/io/FilterWriter":                       {"java/lang/Appendable"},
		"java/io/BufferedWriter":                     {"java/lang/Appendable"},
		"java/io/OutputStreamWriter":                 {"java/lang/Appendable"},
		"java/io/FileWriter":                         {"java/lang/Appendable"},
		"java/io/PrintWriter":                        {"java/lang/Appendable"},
		"java/io/PrintStream":                        {"java/lang/Appendable"},
		"java/lang/StringBuilder":                    {"java/lang/Appendable", "java/lang/CharSequence"},
		"java/lang/StringBuffer":                     {"java/lang/Appendable", "java/lang/CharSequence"},
		"java/lang/String":                           {"java/lang/CharSequence"},
		"java/util/ArrayList":                        {"java/util/List", "java/util/RandomAccess"},
		"java/util/LinkedList":                       {"java/util/List", "java/util/Deque"},
		"java/util/TreeMap":                          {"java/util/NavigableMap"},
		"java/util/TreeSet":                          {"java/util/NavigableSet"},
		"java/util/concurrent/ConcurrentHashMap":     {"java/util/concurrent/ConcurrentMap"},
		"java/util/concurrent/ConcurrentSkipListMap": {"java/util/concurrent/ConcurrentNavigableMap", "java/util/concurrent/ConcurrentMap", "java/util/NavigableMap"},
		"java/util/concurrent/ConcurrentSkipListSet": {"java/util/NavigableSet"},
	}
	for name, ifaces := range extends {
		if len(ifaces) == 0 {
			continue
		}
		cur := builtinIfaces[name]
		for _, in := range ifaces {
			dup := false
			for _, have := range cur {
				if have == in {
					dup = true
					break
				}
			}
			if !dup {
				cur = append(cur, in)
			}
		}
		builtinIfaces[name] = cur
	}
}

// addCompatIntrinsics registers the compatibility method surface. It runs at
// the end of buildIntrinsics so it can also mirror StringBuilder methods on
// StringBuffer.
func addCompatIntrinsics(m map[string]*Intrinsic, add func(owner, name, desc string, in *Intrinsic)) {
	// ---- Enum / Class / System / AccessController -------------------------
	add("java/lang/Enum", "valueOf", "(Ljava/lang/Class;Ljava/lang/String;)Ljava/lang/Enum;",
		&Intrinsic{Sym: "jc_enum_valueOf", Ret: "i64", Params: []string{"i64", "i64"}, Requires: []string{"java/lang/IllegalArgumentException"}})
	add("java/lang/Class", "getEnumConstants", "()[Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_class_getEnumConstants", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"[Ljava/lang/Object;"}})
	add("java/lang/Class", "cast", "(Ljava/lang/Object;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_class_cast", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/ClassCastException"}})
	add("java/lang/Class", "getCanonicalName", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_class_getCanonicalName", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/lang/ClassLoader", "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;",
		&Intrinsic{Sym: "jc_reflect_classloader_loadClass", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/ClassNotFoundException"}})
	add("java/lang/ClassLoader", "loadClass", "(Ljava/lang/String;Z)Ljava/lang/Class;",
		&Intrinsic{Sym: "jc_reflect_classloader_loadClass2", Ret: "i64", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: []string{"java/lang/ClassNotFoundException"}})
	add("java/lang/System", "identityHashCode", "(Ljava/lang/Object;)I",
		&Intrinsic{Sym: "jc_system_identityHashCode", Ret: "i32", Params: []string{"i64"}})
	add("java/lang/System", "lineSeparator", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_system_lineSeparator", Ret: "i64"})
	add("java/lang/System", "getSecurityManager", "()Ljava/lang/SecurityManager;",
		&Intrinsic{Sym: "jc_null_obj", Ret: "i64"})
	add("java/lang/System", "setSecurityManager", "(Ljava/lang/SecurityManager;)V",
		&Intrinsic{Sym: "jc_system_setSecurityManager", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/security/AccessController", "doPrivileged", "(Ljava/security/PrivilegedAction;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_access_doPrivileged", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/security/PrivilegedAction"}})
	add("java/security/AccessController", "doPrivileged", "(Ljava/security/PrivilegedAction;Ljava/security/AccessControlContext;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_access_doPrivileged2", Ret: "i64", Params: []string{"i64", "i64"}, Requires: []string{"java/security/PrivilegedAction", "java/security/AccessControlContext"}})
	add("java/security/AccessController", "doPrivileged", "(Ljava/security/PrivilegedExceptionAction;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_access_doPrivileged", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/security/PrivilegedExceptionAction"}})
	add("java/security/AccessController", "doPrivileged", "(Ljava/security/PrivilegedExceptionAction;Ljava/security/AccessControlContext;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_access_doPrivileged2", Ret: "i64", Params: []string{"i64", "i64"}, Requires: []string{"java/security/PrivilegedExceptionAction", "java/security/AccessControlContext"}})
	add("java/security/PrivilegedActionException", "getException", "()Ljava/lang/Exception;",
		&Intrinsic{Sym: "jc_throwable_getCause", Ret: "i64", Params: []string{"i64"}, Instance: true})

	// ---- String / StringBuilder / StringBuffer ----------------------------
	const (
		str = "java/lang/String"
		sb  = "java/lang/StringBuilder"
		sbu = "java/lang/StringBuffer"
	)
	add(str, "getChars", "(II[CI)V", &Intrinsic{Sym: "jc_str_getChars", Ret: "void", Params: []string{"i64", "i32", "i32", "i64", "i32"}, Instance: true})
	add(str, "codePointCount", "(II)I", &Intrinsic{Sym: "jc_str_codePointCount", Ret: "i32", Params: []string{"i64", "i32", "i32"}, Instance: true})
	add(str, "regionMatches", "(ZILjava/lang/String;II)Z", &Intrinsic{Sym: "jc_str_regionMatches", Ret: "i32", Params: []string{"i64", "i32", "i32", "i64", "i32", "i32"}, Instance: true})
	add(str, "regionMatches", "(ILjava/lang/String;II)Z", &Intrinsic{Sym: "jc_str_regionMatches", Ret: "i32", Params: []string{"i64", "i32", "i32", "i64", "i32", "i32"}, Instance: true, Extra: []string{"i32 0"}})
	// Fix argument order for the 4-arg form by using a dedicated wrapper.
	m[intKey(str, "regionMatches", "(ILjava/lang/String;II)Z")] = &Intrinsic{Sym: "jc_str_regionMatches_noignore", Ret: "i32", Params: []string{"i64", "i32", "i64", "i32", "i32"}, Instance: true, Recv: true}
	add(str, "lastIndexOf", "(II)I", &Intrinsic{Sym: "jc_string_lastIndexOf_char_from", Ret: "i32", Params: []string{"i64", "i32", "i32"}, Instance: true})
	add(str, "lastIndexOf", "(Ljava/lang/String;I)I", &Intrinsic{Sym: "jc_string_lastIndexOf_str_from", Ret: "i32", Params: []string{"i64", "i64", "i32"}, Instance: true})
	add(str, "compareToIgnoreCase", "(Ljava/lang/String;)I", &Intrinsic{Sym: "jc_str_compareToIgnoreCase", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add(str, "copyValueOf", "([C)Ljava/lang/String;", &Intrinsic{Sym: "jc_string_from_chars", Ret: "i64", Params: []string{"i64"}})
	add(str, "copyValueOf", "([CII)Ljava/lang/String;", &Intrinsic{Sym: "jc_string_from_chars_range", Ret: "i64", Params: []string{"i64", "i32", "i32"}})
	add(str, "valueOf", "(Ljava/lang/CharSequence;)Ljava/lang/String;", &Intrinsic{Sym: "jc_obj_toString", Ret: "i64", Params: []string{"i64"}})

	add(sb, "append", "(Ljava/lang/CharSequence;II)Ljava/lang/StringBuilder;",
		&Intrinsic{Sym: "jc_sb_append_seq_range", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Self: true})
	add(sb, "appendCodePoint", "(I)Ljava/lang/StringBuilder;",
		&Intrinsic{Sym: "jc_sb_append_codepoint", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Self: true})
	add(sb, "getChars", "(II[CI)V",
		&Intrinsic{Sym: "jc_sb_get_chars", Ret: "void", Params: []string{"i64", "i32", "i32", "i64", "i32"}, Instance: true})
	add(sb, "subSequence", "(II)Ljava/lang/CharSequence;",
		&Intrinsic{Sym: "jc_sb_substring", Ret: "i64", Params: []string{"i64", "i32", "i32"}, Instance: true})
	add(sb, "lastIndexOf", "(Ljava/lang/String;I)I",
		&Intrinsic{Sym: "jc_sb_last_index_of_str_from", Ret: "i32", Params: []string{"i64", "i64", "i32"}, Instance: true})
	add(sb, "codePointCount", "(II)I",
		&Intrinsic{Sym: "jc_sb_code_point_count", Ret: "i32", Params: []string{"i64", "i32", "i32"}, Instance: true})
	add(sb, "insert", "(I[C)Ljava/lang/StringBuilder;",
		&Intrinsic{Sym: "jc_sb_insert_chars", Ret: "void", Params: []string{"i64", "i32", "i64"}, Instance: true, Self: true})
	add(sb, "insert", "(I[CII)Ljava/lang/StringBuilder;",
		&Intrinsic{Sym: "jc_sb_insert_chars_range", Ret: "void", Params: []string{"i64", "i32", "i64", "i32", "i32"}, Instance: true, Self: true})
	add(sb, "insert", "(IZ)Ljava/lang/StringBuilder;",
		&Intrinsic{Sym: "jc_sb_insert_bool", Ret: "void", Params: []string{"i64", "i32", "i32"}, Instance: true, Self: true})
	add(sb, "insert", "(IF)Ljava/lang/StringBuilder;",
		&Intrinsic{Sym: "jc_sb_insert_float", Ret: "void", Params: []string{"i64", "i32", "i64"}, Instance: true, Self: true})
	add(sb, "insert", "(ID)Ljava/lang/StringBuilder;",
		&Intrinsic{Sym: "jc_sb_insert_double", Ret: "void", Params: []string{"i64", "i32", "i64"}, Instance: true, Self: true})
	add(sb, "insert", "(ILjava/lang/CharSequence;)Ljava/lang/StringBuilder;",
		&Intrinsic{Sym: "jc_sb_insert_obj", Ret: "void", Params: []string{"i64", "i32", "i64"}, Instance: true, Self: true})
	add(sb, "insert", "(ILjava/lang/CharSequence;II)Ljava/lang/StringBuilder;",
		&Intrinsic{Sym: "jc_sb_insert_seq_range", Ret: "void", Params: []string{"i64", "i32", "i64", "i32", "i32"}, Instance: true, Self: true})

	// Mirror every StringBuilder method on StringBuffer with covariant returns.
	for key, in := range m {
		if len(key) <= len(sb) || key[:len(sb)] != sb || key[len(sb)] != '|' {
			continue
		}
		if len(key)-len(sb)-1 < 2 {
			continue
		}
		name := ""
		desc := ""
		rest := key[len(sb)+1:]
		for i := 0; i < len(rest); i++ {
			if rest[i] == '|' {
				name = rest[:i]
				desc = rest[i+1:]
				break
			}
		}
		if name == "" || desc == "" {
			continue
		}
		nd := desc
		if len(nd) > 0 {
			// Replace only the return descriptor if it is StringBuilder.
			for i := strings_lastIndexByte(nd, ')'); i >= 0; i-- {
				if nd[i+1:] == "Ljava/lang/StringBuilder;" {
					nd = nd[:i+1] + "Ljava/lang/StringBuffer;"
				}
				break
			}
		}
		add(sbu, name, nd, in)
	}

	// ---- Character / boxed helpers ----------------------------------------
	add("java/lang/Character", "isHighSurrogate", "(C)Z", &Intrinsic{Sym: "jc_char_isHighSurrogate", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/Character", "isLowSurrogate", "(C)Z", &Intrinsic{Sym: "jc_char_isLowSurrogate", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/Character", "isSurrogate", "(C)Z", &Intrinsic{Sym: "jc_char_isSurrogate", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/Character", "isSurrogatePair", "(CC)Z", &Intrinsic{Sym: "jc_char_isSurrogatePair", Ret: "i32", Params: []string{"i32", "i32"}})
	add("java/lang/Character", "toCodePoint", "(CC)I", &Intrinsic{Sym: "jc_char_toCodePoint", Ret: "i32", Params: []string{"i32", "i32"}})
	add("java/lang/Character", "charCount", "(I)I", &Intrinsic{Sym: "jc_char_charCount", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/Character", "toChars", "(I)[C", &Intrinsic{Sym: "jc_char_toChars", Ret: "i64", Params: []string{"i32"}, Requires: []string{"[C"}})
	add("java/lang/Character", "digit", "(CI)I", &Intrinsic{Sym: "jc_char_digit", Ret: "i32", Params: []string{"i32", "i32"}})
	add("java/lang/Character", "forDigit", "(II)C", &Intrinsic{Sym: "jc_char_forDigit", Ret: "i32", Params: []string{"i32", "i32"}})
	add("java/lang/Character", "getNumericValue", "(C)I", &Intrinsic{Sym: "jc_char_getNumericValue", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/Character", "isISOControl", "(C)Z", &Intrinsic{Sym: "jc_char_isISOControl", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/Character", "isDefined", "(C)Z", &Intrinsic{Sym: "jc_char_isDefined", Ret: "i32", Params: []string{"i32"}})

	add("java/lang/Byte", "parseByte", "(Ljava/lang/String;)B", &Intrinsic{Sym: "jc_byte_parseByte", Ret: "i32", Params: []string{"i64"}, Requires: []string{"java/lang/NumberFormatException"}})
	add("java/lang/Byte", "parseByte", "(Ljava/lang/String;I)B", &Intrinsic{Sym: "jc_byte_parseByte_radix", Ret: "i32", Params: []string{"i64", "i32"}, Requires: []string{"java/lang/NumberFormatException"}})
	add("java/lang/Short", "parseShort", "(Ljava/lang/String;)S", &Intrinsic{Sym: "jc_short_parseShort", Ret: "i32", Params: []string{"i64"}, Requires: []string{"java/lang/NumberFormatException"}})
	add("java/lang/Short", "parseShort", "(Ljava/lang/String;I)S", &Intrinsic{Sym: "jc_short_parseShort_radix", Ret: "i32", Params: []string{"i64", "i32"}, Requires: []string{"java/lang/NumberFormatException"}})
	add("java/lang/Short", "toString", "(S)Ljava/lang/String;", &Intrinsic{Sym: "jc_int_to_string", Ret: "i64", Params: []string{"i32"}})
	add("java/lang/Byte", "toString", "(B)Ljava/lang/String;", &Intrinsic{Sym: "jc_int_to_string", Ret: "i64", Params: []string{"i32"}})
	add("java/lang/Integer", "numberOfLeadingZeros", "(I)I", &Intrinsic{Sym: "jc_int_numberOfLeadingZeros", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/Integer", "numberOfTrailingZeros", "(I)I", &Intrinsic{Sym: "jc_int_numberOfTrailingZeros", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/Integer", "bitCount", "(I)I", &Intrinsic{Sym: "jc_int_bitCount", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/Integer", "highestOneBit", "(I)I", &Intrinsic{Sym: "jc_int_highestOneBit", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/Integer", "lowestOneBit", "(I)I", &Intrinsic{Sym: "jc_int_lowestOneBit", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/Integer", "rotateLeft", "(II)I", &Intrinsic{Sym: "jc_int_rotateLeft", Ret: "i32", Params: []string{"i32", "i32"}})
	add("java/lang/Integer", "rotateRight", "(II)I", &Intrinsic{Sym: "jc_int_rotateRight", Ret: "i32", Params: []string{"i32", "i32"}})
	add("java/lang/Integer", "reverse", "(I)I", &Intrinsic{Sym: "jc_int_reverse", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/Integer", "reverseBytes", "(I)I", &Intrinsic{Sym: "jc_int_reverseBytes", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/Integer", "signum", "(I)I", &Intrinsic{Sym: "jc_int_signum", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/Integer", "compareUnsigned", "(II)I", &Intrinsic{Sym: "jc_int_compareUnsigned", Ret: "i32", Params: []string{"i32", "i32"}})
	add("java/lang/Integer", "divideUnsigned", "(II)I", &Intrinsic{Sym: "jc_int_divideUnsigned", Ret: "i32", Params: []string{"i32", "i32"}})
	add("java/lang/Integer", "remainderUnsigned", "(II)I", &Intrinsic{Sym: "jc_int_remainderUnsigned", Ret: "i32", Params: []string{"i32", "i32"}})
	add("java/lang/Integer", "toUnsignedLong", "(I)J", &Intrinsic{Sym: "jc_int_toUnsignedLong", Ret: "i64", Params: []string{"i32"}})
	add("java/lang/Integer", "toString", "(II)Ljava/lang/String;", &Intrinsic{Sym: "jc_int_toStringRadix", Ret: "i64", Params: []string{"i32", "i32"}})
	add("java/lang/Integer", "toUnsignedString", "(I)Ljava/lang/String;", &Intrinsic{Sym: "jc_int_toUnsignedString", Ret: "i64", Params: []string{"i32"}})
	add("java/lang/Integer", "toUnsignedString", "(II)Ljava/lang/String;", &Intrinsic{Sym: "jc_int_toUnsignedStringRadix", Ret: "i64", Params: []string{"i32", "i32"}})
	add("java/lang/Integer", "decode", "(Ljava/lang/String;)Ljava/lang/Integer;", &Intrinsic{Sym: "jc_int_decode", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/lang/NumberFormatException"}})
	add("java/lang/Integer", "parseUnsignedInt", "(Ljava/lang/String;)I", &Intrinsic{Sym: "jc_int_parseUnsigned", Ret: "i32", Params: []string{"i64"}, Requires: []string{"java/lang/NumberFormatException"}})
	add("java/lang/Integer", "parseUnsignedInt", "(Ljava/lang/String;I)I", &Intrinsic{Sym: "jc_int_parseUnsigned_radix", Ret: "i32", Params: []string{"i64", "i32"}, Requires: []string{"java/lang/NumberFormatException"}})

	add("java/lang/Long", "numberOfLeadingZeros", "(J)I", &Intrinsic{Sym: "jc_long_numberOfLeadingZeros", Ret: "i32", Params: []string{"i64"}})
	add("java/lang/Long", "numberOfTrailingZeros", "(J)I", &Intrinsic{Sym: "jc_long_numberOfTrailingZeros", Ret: "i32", Params: []string{"i64"}})
	add("java/lang/Long", "bitCount", "(J)I", &Intrinsic{Sym: "jc_long_bitCount", Ret: "i32", Params: []string{"i64"}})
	add("java/lang/Long", "highestOneBit", "(J)J", &Intrinsic{Sym: "jc_long_highestOneBit", Ret: "i64", Params: []string{"i64"}})
	add("java/lang/Long", "lowestOneBit", "(J)J", &Intrinsic{Sym: "jc_long_lowestOneBit", Ret: "i64", Params: []string{"i64"}})
	add("java/lang/Long", "rotateLeft", "(JI)J", &Intrinsic{Sym: "jc_long_rotateLeft", Ret: "i64", Params: []string{"i64", "i32"}})
	add("java/lang/Long", "rotateRight", "(JI)J", &Intrinsic{Sym: "jc_long_rotateRight", Ret: "i64", Params: []string{"i64", "i32"}})
	add("java/lang/Long", "reverse", "(J)J", &Intrinsic{Sym: "jc_long_reverse", Ret: "i64", Params: []string{"i64"}})
	add("java/lang/Long", "reverseBytes", "(J)J", &Intrinsic{Sym: "jc_long_reverseBytes", Ret: "i64", Params: []string{"i64"}})
	add("java/lang/Long", "signum", "(J)I", &Intrinsic{Sym: "jc_long_signum", Ret: "i32", Params: []string{"i64"}})
	add("java/lang/Long", "compareUnsigned", "(JJ)I", &Intrinsic{Sym: "jc_long_compareUnsigned", Ret: "i32", Params: []string{"i64", "i64"}})
	add("java/lang/Long", "divideUnsigned", "(JJ)J", &Intrinsic{Sym: "jc_long_divideUnsigned", Ret: "i64", Params: []string{"i64", "i64"}})
	add("java/lang/Long", "remainderUnsigned", "(JJ)J", &Intrinsic{Sym: "jc_long_remainderUnsigned", Ret: "i64", Params: []string{"i64", "i64"}})
	add("java/lang/Long", "toString", "(JI)Ljava/lang/String;", &Intrinsic{Sym: "jc_long_toStringRadix", Ret: "i64", Params: []string{"i64", "i32"}})
	add("java/lang/Long", "toUnsignedString", "(J)Ljava/lang/String;", &Intrinsic{Sym: "jc_long_toUnsignedString", Ret: "i64", Params: []string{"i64"}})
	add("java/lang/Long", "toUnsignedString", "(JI)Ljava/lang/String;", &Intrinsic{Sym: "jc_long_toUnsignedStringRadix", Ret: "i64", Params: []string{"i64", "i32"}})
	add("java/lang/Long", "decode", "(Ljava/lang/String;)Ljava/lang/Long;", &Intrinsic{Sym: "jc_long_decode", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/lang/NumberFormatException"}})
	add("java/lang/Long", "parseUnsignedLong", "(Ljava/lang/String;)J", &Intrinsic{Sym: "jc_long_parseUnsigned", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/lang/NumberFormatException"}})
	add("java/lang/Long", "parseUnsignedLong", "(Ljava/lang/String;I)J", &Intrinsic{Sym: "jc_long_parseUnsigned_radix", Ret: "i64", Params: []string{"i64", "i32"}, Requires: []string{"java/lang/NumberFormatException"}})

	// ---- Arrays / Collections / Objects / Optional ------------------------
	kinds := []struct{ sig, tag string }{
		{"[B", "0"}, {"[C", "1"}, {"[S", "2"}, {"[I", "3"}, {"[J", "4"},
		{"[Ljava/lang/Object;", "5"}, {"[F", "6"}, {"[D", "7"}, {"[Z", "8"},
	}
	for _, k := range kinds {
		add("java/util/Arrays", "equals", "("+k.sig+k.sig+")Z",
			&Intrinsic{Sym: "jc_arrays_equals", Ret: "i32", Params: []string{"i64", "i64", "i32"}, Extra: []string{"i32 " + k.tag}})
		add("java/util/Arrays", "hashCode", "("+k.sig+")I",
			&Intrinsic{Sym: "jc_arrays_hash", Ret: "i32", Params: []string{"i64", "i32"}, Extra: []string{"i32 " + k.tag}})
	}
	// The descriptor generator above is awkward for primitives; register the
	// fill range overloads explicitly instead.
	fillRanges := []struct{ desc, valTy, tag string }{
		{"([BIIB)V", "i32", "0"}, {"([CIIC)V", "i32", "1"}, {"([SIIS)V", "i32", "2"},
		{"([III I)V", "i32", "3"}, {"([JIIJ)V", "i64", "4"}, {"([Ljava/lang/Object;IILjava/lang/Object;)V", "i64", "5"},
		{"([FIIF)V", "i64", "6"}, {"([DIID)V", "i64", "7"}, {"([ZIIZ)V", "i32", "8"},
	}
	for _, f := range fillRanges {
		desc := stringsReplaceAll(f.desc, " ")
		add("java/util/Arrays", "fill", desc,
			&Intrinsic{Sym: "jc_arrays_fill_range", Ret: "void", Params: []string{"i64", "i32", "i32", f.valTy, "i32"}, Extra: []string{"i32 " + f.tag}})
	}
	sortRanges := []struct{ desc, tag string }{
		{"([BII)V", "0"}, {"([CII)V", "1"}, {"([SII)V", "2"}, {"([III)V", "3"},
		{"([JII)V", "4"}, {"([Ljava/lang/Object;II)V", "5"}, {"([FII)V", "6"}, {"([DII)V", "7"},
	}
	for _, s := range sortRanges {
		in := &Intrinsic{Sym: "jc_arrays_sort_range", Ret: "void", Params: []string{"i64", "i32", "i32", "i32"}, Extra: []string{"i32 " + s.tag}}
		if s.tag == "5" {
			in.StaticClass = "java/lang/Comparable"
		}
		add("java/util/Arrays", "sort", s.desc, in)
	}
	add("java/util/Arrays", "sort", "([Ljava/lang/Object;IILjava/util/Comparator;)V",
		&Intrinsic{Sym: "jc_arrays_sort_range_cmp", Ret: "void", Params: []string{"i64", "i32", "i32", "i64"}, Requires: []string{"java/util/Comparator"}})
	binKinds := []struct{ sig, keyTy, tag string }{
		{"[B", "i32", "0"}, {"[C", "i32", "1"}, {"[S", "i32", "2"}, {"[I", "i32", "3"},
		{"[J", "i64", "4"}, {"[Ljava/lang/Object;", "i64", "5"}, {"[F", "i64", "6"}, {"[D", "i64", "7"},
	}
	for _, k := range binKinds {
		in := &Intrinsic{Sym: "jc_arrays_binarySearch", Ret: "i32", Params: []string{"i64", k.keyTy, "i32"}, Extra: []string{"i32 " + k.tag}}
		if k.tag == "5" {
			in.StaticClass = "java/lang/Comparable"
		}
		add("java/util/Arrays", "binarySearch", "("+k.sig+k.keyTy[0:1]+")I", in)
	}
	// Adjust descriptors for primitive binarySearch overloads.
	for _, k := range binKinds {
		if k.tag == "5" {
			continue
		}
		var desc string
		switch k.tag {
		case "0":
			desc = "([BB)I"
		case "1":
			desc = "([CC)I"
		case "2":
			desc = "([SS)I"
		case "3":
			desc = "([II)I"
		case "4":
			desc = "([JJ)I"
		case "6":
			desc = "([FF)I"
		case "7":
			desc = "([DD)I"
		}
		add("java/util/Arrays", "binarySearch", desc,
			&Intrinsic{Sym: "jc_arrays_binarySearch", Ret: "i32", Params: []string{"i64", k.keyTy, "i32"}, Extra: []string{"i32 " + k.tag}})
	}
	add("java/util/Arrays", "deepToString", "([Ljava/lang/Object;)Ljava/lang/String;",
		&Intrinsic{Sym: "jc_arrays_deepToString", Ret: "i64", Params: []string{"i64"}, Requires: []string{"[Ljava/lang/Object;"}})
	add("java/util/Arrays", "deepEquals", "([Ljava/lang/Object;[Ljava/lang/Object;)Z",
		&Intrinsic{Sym: "jc_arrays_deepEquals", Ret: "i32", Params: []string{"i64", "i64"}, Requires: []string{"[Ljava/lang/Object;"}})

	for _, owner := range []string{"java/util/ArrayList", "java/util/LinkedList", "java/util/ArrayDeque",
		"java/util/Stack", "java/util/AbstractCollection", "java/util/AbstractList"} {
		add(owner, "toArray", "()[Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_coll_to_array", Ret: "i64", Params: []string{"i64", "i64"}, Extra: []string{"i64 0"}, Instance: true, Requires: []string{"[Ljava/lang/Object;"}})
	}
	add("java/util/Collections", "addAll", "(Ljava/util/Collection;[Ljava/lang/Object;)Z",
		&Intrinsic{Sym: "jc_collections_addAll", Ret: "i32", Params: []string{"i64", "i64"}, Requires: []string{"[Ljava/lang/Object;"}})
	add("java/util/Collections", "singleton", "(Ljava/lang/Object;)Ljava/util/Set;",
		&Intrinsic{Sym: "jc_collections_singleton", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/util/HashSet"}})
	add("java/util/Collections", "singletonMap", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/util/Map;",
		&Intrinsic{Sym: "jc_collections_singletonMap", Ret: "i64", Params: []string{"i64", "i64"}, Requires: []string{"java/util/HashMap"}})
	add("java/util/Collections", "emptyIterator", "()Ljava/util/Iterator;",
		&Intrinsic{Sym: "jc_collections_emptyIterator", Ret: "i64", Requires: []string{"java/util/ArrayList", "java/util/Iterator"}})
	add("java/util/Collections", "nCopies", "(ILjava/lang/Object;)Ljava/util/List;",
		&Intrinsic{Sym: "jc_collections_nCopies", Ret: "i64", Params: []string{"i32", "i64"}, Requires: []string{"java/util/ArrayList"}})
	add("java/util/Collections", "fill", "(Ljava/util/List;Ljava/lang/Object;)V",
		&Intrinsic{Sym: "jc_collections_fill", Ret: "void", Params: []string{"i64", "i64"}, Requires: []string{"java/util/List"}})
	add("java/util/Collections", "copy", "(Ljava/util/List;Ljava/util/List;)V",
		&Intrinsic{Sym: "jc_collections_copy", Ret: "void", Params: []string{"i64", "i64"}, Requires: []string{"java/util/List"}})
	add("java/util/Collections", "unmodifiableCollection", "(Ljava/util/Collection;)Ljava/util/Collection;",
		&Intrinsic{Sym: "jc_collections_unmodifiable_collection", Ret: "i64", Params: []string{"i64", "i32"}, Extra: []string{"i32 0"}, Requires: []string{"java/util/Collections$UnmodifiableCollection"}})
	add("java/util/Collections", "synchronizedCollection", "(Ljava/util/Collection;)Ljava/util/Collection;",
		&Intrinsic{Sym: "jc_collections_synchronized_collection", Ret: "i64", Params: []string{"i64", "i32"}, Extra: []string{"i32 0"}, Requires: []string{"java/util/Collections$SynchronizedCollection"}})

	add("java/util/Objects", "hashCode", "(Ljava/lang/Object;)I",
		&Intrinsic{Sym: "jc_obj_hashCode", Ret: "i32", Params: []string{"i64"}})
	add("java/util/Objects", "checkIndex", "(II)I",
		&Intrinsic{Sym: "jc_objects_checkIndex", Ret: "i32", Params: []string{"i32", "i32"}, Requires: []string{"java/lang/IndexOutOfBoundsException"}})
	add("java/util/Objects", "checkFromIndexSize", "(III)I",
		&Intrinsic{Sym: "jc_objects_checkFromIndexSize", Ret: "i32", Params: []string{"i32", "i32", "i32"}, Requires: []string{"java/lang/IndexOutOfBoundsException"}})
	add("java/util/Objects", "requireNonNull", "(Ljava/lang/Object;Ljava/util/function/Supplier;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_objects_requireNonNull_supplier", Ret: "i64", Params: []string{"i64", "i64"}, Requires: []string{"java/util/function/Supplier"}})
	add("java/util/Objects", "toString", "(Ljava/lang/Object;)Ljava/lang/String;",
		&Intrinsic{Sym: "jc_objects_toString", Ret: "i64", Params: []string{"i64"}})
	add("java/util/Objects", "toString", "(Ljava/lang/Object;Ljava/lang/String;)Ljava/lang/String;",
		&Intrinsic{Sym: "jc_objects_toString_null", Ret: "i64", Params: []string{"i64", "i64"}})

	optReq := []string{"java/util/Optional", "java/util/NoSuchElementException",
		"java/util/function/Function", "java/util/function/Predicate", "java/util/function/Supplier", "java/util/function/Consumer", "java/lang/Runnable"}
	om := func(name, desc, sym, ret string, params ...string) {
		add("java/util/Optional", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: optReq})
	}
	om("map", "(Ljava/util/function/Function;)Ljava/util/Optional;", "jc_optional_map", "i64", "i64")
	om("flatMap", "(Ljava/util/function/Function;)Ljava/util/Optional;", "jc_optional_flatMap", "i64", "i64")
	om("filter", "(Ljava/util/function/Predicate;)Ljava/util/Optional;", "jc_optional_filter", "i64", "i64")
	om("or", "(Ljava/util/function/Supplier;)Ljava/util/Optional;", "jc_optional_or", "i64", "i64")
	om("ifPresentOrElse", "(Ljava/util/function/Consumer;Ljava/lang/Runnable;)V", "jc_optional_ifPresentOrElse", "void", "i64", "i64")
	add("java/util/function/Function", "identity", "()Ljava/util/function/Function;",
		&Intrinsic{Sym: "jc_function_identity", Ret: "i64", Requires: []string{"jc/FunctionIdentity", "java/util/function/Function"}})

	// ---- java.io additions -------------------------------------------------
	add("java/io/UncheckedIOException", "<init>", "(Ljava/lang/String;Ljava/io/IOException;)V",
		&Intrinsic{Sym: "jc_uncheckedio_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/io/UncheckedIOException", "<init>", "(Ljava/io/IOException;)V",
		&Intrinsic{Sym: "jc_throwable_init_cause_only", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/UncheckedIOException", "getCause", "()Ljava/io/IOException;",
		&Intrinsic{Sym: "jc_throwable_getCause", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/io/CharConversionException", "<init>", "(Ljava/lang/String;)V",
		&Intrinsic{Sym: "jc_throwable_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})

	// ---- java.text basics --------------------------------------------------
	add("java/text/ParseException", "<init>", "(Ljava/lang/String;I)V",
		&Intrinsic{Sym: "jc_parseexception_init", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true})
	add("java/text/ParseException", "getErrorOffset", "()I",
		&Intrinsic{Sym: "jc_parseexception_getErrorOffset", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/text/ParsePosition", "<init>", "(I)V",
		&Intrinsic{Sym: "jc_parseposition_init", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/text/ParsePosition", "<init>", "()V",
		&Intrinsic{Sym: "jc_parseposition_init", Ret: "void", Params: []string{"i64", "i32"}, Extra: []string{"i32 0"}, Instance: true})
	add("java/text/ParsePosition", "getIndex", "()I",
		&Intrinsic{Sym: "jc_parseposition_getIndex", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/text/ParsePosition", "setIndex", "(I)V",
		&Intrinsic{Sym: "jc_parseposition_setIndex", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/text/ParsePosition", "getErrorIndex", "()I",
		&Intrinsic{Sym: "jc_parseposition_getErrorIndex", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/text/ParsePosition", "setErrorIndex", "(I)V",
		&Intrinsic{Sym: "jc_parseposition_setErrorIndex", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/text/SimpleDateFormat", "toPattern", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_sdf_toPattern", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/text/DateFormat", "setLenient", "(Z)V",
		&Intrinsic{Sym: "jc_sdf_setLenient", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/text/DateFormat", "isLenient", "()Z",
		&Intrinsic{Sym: "jc_sdf_isLenient", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/text/DateFormat", "toPattern", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_sdf_toPattern", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/text/DateFormat", "parse", "(Ljava/lang/String;)Ljava/util/Date;",
		&Intrinsic{Sym: "jc_sdf_parse", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/text/ParseException"}})

	// ---- java.util.logging basics -----------------------------------------
	for i, lvl := range []string{"OFF", "SEVERE", "WARNING", "INFO", "CONFIG", "FINE", "FINER", "FINEST", "ALL"} {
		staticKinds["java/util/logging/Level."+lvl] = fmt.Sprintf("log_level_%d", i)
	}
	for i, field := range []string{"NANO_OF_SECOND", "NANO_OF_DAY", "MICRO_OF_SECOND", "MICRO_OF_DAY",
		"MILLI_OF_SECOND", "MILLI_OF_DAY", "SECOND_OF_MINUTE", "SECOND_OF_DAY", "MINUTE_OF_HOUR",
		"MINUTE_OF_DAY", "HOUR_OF_AMPM", "CLOCK_HOUR_OF_AMPM", "HOUR_OF_DAY", "CLOCK_HOUR_OF_DAY",
		"AMPM_OF_DAY", "DAY_OF_WEEK", "ALIGNED_DAY_OF_WEEK_IN_MONTH", "ALIGNED_DAY_OF_WEEK_IN_YEAR",
		"DAY_OF_MONTH", "DAY_OF_YEAR", "EPOCH_DAY", "ALIGNED_WEEK_OF_MONTH", "ALIGNED_WEEK_OF_YEAR",
		"MONTH_OF_YEAR", "PROLEPTIC_MONTH", "YEAR_OF_ERA", "YEAR", "ERA", "INSTANT_SECONDS", "OFFSET_SECONDS"} {
		staticKinds["java/time/temporal/ChronoField."+field] = fmt.Sprintf("chronofield_%d", i)
	}
	for i, unit := range []string{"NANOS", "MICROS", "MILLIS", "SECONDS", "MINUTES", "HOURS", "HALF_DAYS",
		"DAYS", "WEEKS", "MONTHS", "YEARS", "DECADES", "CENTURIES", "MILLENNIA", "ERAS", "FOREVER"} {
		staticKinds["java/time/temporal/ChronoUnit."+unit] = fmt.Sprintf("chronounit_%d", i)
	}
	staticKinds["java/time/LocalDate.MIN"] = "localdate_min"
	staticKinds["java/time/LocalDate.MAX"] = "localdate_max"
	staticKinds["java/time/LocalTime.MIN"] = "localtime_min"
	staticKinds["java/time/LocalTime.MAX"] = "localtime_max"
	staticKinds["java/time/Instant.MIN"] = "instant_min"
	staticKinds["java/time/Instant.MAX"] = "instant_max"
	staticKinds["java/time/ZoneOffset.UTC"] = "zone_utc"
	staticKinds["java/time/ZoneId.SHORT_IDS"] = "zone_short_ids"
	add("java/util/logging/Level", "getName", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_log_level_getName", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/logging/Level", "toString", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_log_level_getName", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/logging/Level", "intValue", "()I",
		&Intrinsic{Sym: "jc_log_level_intValue", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/logging/Level", "parse", "(Ljava/lang/String;)Ljava/util/logging/Level;",
		&Intrinsic{Sym: "jc_log_level_parse", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/lang/IllegalArgumentException"}})
	add("java/util/logging/Logger", "getLogger", "(Ljava/lang/String;)Ljava/util/logging/Logger;",
		&Intrinsic{Sym: "jc_logger_getLogger", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/util/logging/Logger"}})
	add("java/util/logging/Logger", "getLogger", "(Ljava/lang/String;Ljava/lang/String;)Ljava/util/logging/Logger;",
		&Intrinsic{Sym: "jc_logger_getLogger2", Ret: "i64", Params: []string{"i64", "i64"}, Requires: []string{"java/util/logging/Logger"}})
	add("java/util/logging/Logger", "getName", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_logger_getName", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/logging/Logger", "log", "(Ljava/util/logging/Level;Ljava/lang/String;)V",
		&Intrinsic{Sym: "jc_logger_log", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/util/logging/Logger", "info", "(Ljava/lang/String;)V",
		&Intrinsic{Sym: "jc_logger_log_plain", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/logging/Logger", "warning", "(Ljava/lang/String;)V",
		&Intrinsic{Sym: "jc_logger_log_plain", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/logging/Logger", "severe", "(Ljava/lang/String;)V",
		&Intrinsic{Sym: "jc_logger_log_plain", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/logging/Logger", "fine", "(Ljava/lang/String;)V",
		&Intrinsic{Sym: "jc_logger_log_plain", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/logging/Logger", "isLoggable", "(Ljava/util/logging/Level;)Z",
		&Intrinsic{Sym: "jc_logger_isLoggable", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/logging/Logger", "setLevel", "(Ljava/util/logging/Level;)V",
		&Intrinsic{Sym: "jc_logger_setLevel", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/logging/Logger", "getLevel", "()Ljava/util/logging/Level;",
		&Intrinsic{Sym: "jc_log_level_info", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/logging/LogManager", "getLogManager", "()Ljava/util/logging/LogManager;",
		&Intrinsic{Sym: "jc_logmanager_get", Ret: "i64", Requires: []string{"java/util/logging/LogManager"}})
	add("java/util/logging/Logger", "addHandler", "(Ljava/util/logging/Handler;)V",
		&Intrinsic{Sym: "jc_logger_addHandler", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/logging/Logger", "removeHandler", "(Ljava/util/logging/Handler;)V",
		&Intrinsic{Sym: "jc_logger_removeHandler", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/logging/Handler", "setLevel", "(Ljava/util/logging/Level;)V",
		&Intrinsic{Sym: "jc_handler_setLevel", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/logging/Handler", "setFormatter", "(Ljava/util/logging/Formatter;)V",
		&Intrinsic{Sym: "jc_handler_setFormatter", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})

	// ---- abstract collection base constructors/helpers --------------------
	for _, owner := range []string{"java/util/AbstractCollection", "java/util/AbstractList", "java/util/AbstractSet", "java/util/AbstractQueue", "java/util/AbstractSequentialList"} {
		add(owner, "<init>", "()V", &Intrinsic{Sym: "jc_noop", Ret: "void", Instance: true})
		add(owner, "toString", "()Ljava/lang/String;",
			&Intrinsic{Sym: "jc_coll_to_string", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(owner, "isEmpty", "()Z",
			&Intrinsic{Sym: "jc_coll_isEmpty", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(owner, "size", "()I",
			&Intrinsic{Sym: "jc_coll_size", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(owner, "contains", "(Ljava/lang/Object;)Z",
			&Intrinsic{Sym: "jc_coll_contains", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "add", "(Ljava/lang/Object;)Z",
			&Intrinsic{Sym: "jc_coll_add", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "remove", "(Ljava/lang/Object;)Z",
			&Intrinsic{Sym: "jc_coll_remove_obj", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "clear", "()V",
			&Intrinsic{Sym: "jc_coll_clear", Ret: "void", Params: []string{"i64"}, Instance: true})
		add(owner, "iterator", "()Ljava/util/Iterator;",
			&Intrinsic{Sym: "jc_coll_iterator", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/Iterator"}})
		add(owner, "toArray", "()[Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_coll_to_array", Ret: "i64", Params: []string{"i64", "i64"}, Extra: []string{"i64 0"}, Instance: true, Requires: []string{"[Ljava/lang/Object;"}})
		add(owner, "toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_coll_to_array", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"[Ljava/lang/Object;"}})
	}
	add("java/util/AbstractList", "get", "(I)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_list_get", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true})
	add("java/util/AbstractList", "add", "(Ljava/lang/Object;)Z",
		&Intrinsic{Sym: "jc_list_add", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/AbstractList", "add", "(ILjava/lang/Object;)V",
		&Intrinsic{Sym: "jc_list_add_at", Ret: "void", Params: []string{"i64", "i32", "i64"}, Instance: true})
	add("java/util/AbstractList", "get", "(I)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_list_get", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true})
	add("java/util/AbstractList", "set", "(ILjava/lang/Object;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_list_set", Ret: "i64", Params: []string{"i64", "i32", "i64"}, Instance: true})
	add("java/util/AbstractList", "remove", "(I)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_list_remove_at", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true})

	// ---- StringJoiner / UUID / StringTokenizer / Stack --------------------
	add("java/util/LinkedHashSet", "<init>", "(I)V", &Intrinsic{Sym: "jc_hashset_init_cap", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/util/LinkedHashSet", "<init>", "(IF)V", &Intrinsic{Sym: "jc_hashset_init_cap_f", Ret: "void", Params: []string{"i64", "i32", "i64"}, Instance: true})

	add("java/util/StringJoiner", "<init>", "(Ljava/lang/CharSequence;)V",
		&Intrinsic{Sym: "jc_stringjoiner_init", Ret: "void", Params: []string{"i64", "i64", "i64", "i64"}, Extra: []string{"i64 0", "i64 0"}, Instance: true})
	add("java/util/StringJoiner", "<init>", "(Ljava/lang/CharSequence;Ljava/lang/CharSequence;Ljava/lang/CharSequence;)V",
		&Intrinsic{Sym: "jc_stringjoiner_init", Ret: "void", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true})
	add("java/util/StringJoiner", "add", "(Ljava/lang/CharSequence;)Ljava/util/StringJoiner;",
		&Intrinsic{Sym: "jc_stringjoiner_add", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Self: true})
	add("java/util/StringJoiner", "toString", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_stringjoiner_toString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/StringJoiner", "length", "()I",
		&Intrinsic{Sym: "jc_stringjoiner_length", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/StringJoiner", "setEmptyValue", "(Ljava/lang/CharSequence;)Ljava/util/StringJoiner;",
		&Intrinsic{Sym: "jc_stringjoiner_setEmptyValue", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Self: true})
	add("java/util/StringJoiner", "merge", "(Ljava/util/StringJoiner;)Ljava/util/StringJoiner;",
		&Intrinsic{Sym: "jc_stringjoiner_merge", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Self: true})

	add("java/util/UUID", "randomUUID", "()Ljava/util/UUID;",
		&Intrinsic{Sym: "jc_uuid_randomUUID", Ret: "i64", Requires: []string{"java/util/UUID"}})
	add("java/util/UUID", "fromString", "(Ljava/lang/String;)Ljava/util/UUID;",
		&Intrinsic{Sym: "jc_uuid_fromString", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/util/UUID", "java/lang/IllegalArgumentException"}})
	add("java/util/UUID", "toString", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_uuid_toString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/UUID", "getMostSignificantBits", "()J",
		&Intrinsic{Sym: "jc_uuid_msb", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/UUID", "getLeastSignificantBits", "()J",
		&Intrinsic{Sym: "jc_uuid_lsb", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/UUID", "equals", "(Ljava/lang/Object;)Z",
		&Intrinsic{Sym: "jc_uuid_equals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/UUID", "hashCode", "()I",
		&Intrinsic{Sym: "jc_uuid_hashCode", Ret: "i32", Params: []string{"i64"}, Instance: true})

	add("java/util/StringTokenizer", "<init>", "(Ljava/lang/String;)V",
		&Intrinsic{Sym: "jc_stringtokenizer_init", Ret: "void", Params: []string{"i64", "i64", "i64", "i32"}, Extra: []string{"i64 0", "i32 0"}, Instance: true})
	add("java/util/StringTokenizer", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V",
		&Intrinsic{Sym: "jc_stringtokenizer_init", Ret: "void", Params: []string{"i64", "i64", "i64", "i32"}, Extra: []string{"i32 0"}, Instance: true})
	add("java/util/StringTokenizer", "<init>", "(Ljava/lang/String;Ljava/lang/String;Z)V",
		&Intrinsic{Sym: "jc_stringtokenizer_init", Ret: "void", Params: []string{"i64", "i64", "i64", "i32"}, Instance: true})
	add("java/util/StringTokenizer", "hasMoreTokens", "()Z",
		&Intrinsic{Sym: "jc_stringtokenizer_hasMore", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/StringTokenizer", "nextToken", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_stringtokenizer_next", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/NoSuchElementException"}})
	add("java/util/StringTokenizer", "countTokens", "()I",
		&Intrinsic{Sym: "jc_stringtokenizer_count", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/StringTokenizer", "hasMoreElements", "()Z",
		&Intrinsic{Sym: "jc_stringtokenizer_hasMore", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/StringTokenizer", "nextElement", "()Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_stringtokenizer_next", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/NoSuchElementException"}})

	add("java/util/Stack", "<init>", "()V", &Intrinsic{Sym: "jc_list_init", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/util/Stack", "push", "(Ljava/lang/Object;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_stack_push", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/Stack", "pop", "()Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_list_remove_last", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/NoSuchElementException"}})
	add("java/util/Stack", "peek", "()Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_list_peek_last", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/Stack", "empty", "()Z",
		&Intrinsic{Sym: "jc_list_isEmpty", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/Stack", "search", "(Ljava/lang/Object;)I",
		&Intrinsic{Sym: "jc_list_last_index_of", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})

	// ---- java.time constants ----------------------------------------------
	add("java/time/LocalDate", "of", "(III)Ljava/time/LocalDate;", &Intrinsic{Sym: "jc_localdate_of", Ret: "i64", Params: []string{"i32", "i32", "i32"}, Requires: []string{"java/time/LocalDate"}})
	add("java/time/ZoneOffset", "ofHours", "(I)Ljava/time/ZoneOffset;", &Intrinsic{Sym: "jc_zoneoffset_ofHours", Ret: "i64", Params: []string{"i32"}, Requires: []string{"java/time/ZoneOffset"}})
	add("java/time/ZoneOffset", "ofTotalSeconds", "(I)Ljava/time/ZoneOffset;", &Intrinsic{Sym: "jc_zoneoffset_ofTotalSeconds", Ret: "i64", Params: []string{"i32"}, Requires: []string{"java/time/ZoneOffset"}})

	// ---- java.sql / JDBC core interfaces ----------------------------------
	const sqlEx = "java/sql/SQLException"
	add(sqlEx, "<init>", "()V", &Intrinsic{Sym: "jc_throwable_init", Ret: "void", Params: []string{"i64", "i64"}, Extra: []string{"i64 0"}, Instance: true})
	add(sqlEx, "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_throwable_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add(sqlEx, "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", &Intrinsic{Sym: "jc_sqlexception_init_state", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add(sqlEx, "getSQLState", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_sqlexception_get_state", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(sqlEx, "getErrorCode", "()I", &Intrinsic{Sym: "jc_false", Ret: "i32", Instance: true})
}

// tiny local helpers avoid importing strings only for two calls.
func strings_lastIndexByte(s string, b byte) int {
	for i := len(s) - 1; i >= 0; i-- {
		if s[i] == b {
			return i
		}
	}
	return -1
}

func stringsReplaceAll(s, old string) string {
	out := make([]byte, 0, len(s))
	for i := 0; i < len(s); i++ {
		if s[i] == old[0] {
			continue
		}
		out = append(out, s[i])
	}
	return string(out)
}

func init() {
	for name, def := range map[string]builtinDef{
		"jc/FunctionIdentity":                               {Name: "jc/FunctionIdentity", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/ConcurrentNavigableMap":       {Name: "java/util/concurrent/ConcurrentNavigableMap", Super: "java/util/concurrent/ConcurrentMap", IsIface: true, Size: 8},
		"java/sql/SQLException":                             {Name: "java/sql/SQLException", Super: "java/lang/Exception", Size: 48},
		"java/sql/SQLWarning":                               {Name: "java/sql/SQLWarning", Super: "java/sql/SQLException", Size: 48},
		"java/sql/BatchUpdateException":                     {Name: "java/sql/BatchUpdateException", Super: "java/sql/SQLException", Size: 48},
		"java/sql/SQLDataException":                         {Name: "java/sql/SQLDataException", Super: "java/sql/SQLException", Size: 48},
		"java/sql/SQLIntegrityConstraintViolationException": {Name: "java/sql/SQLIntegrityConstraintViolationException", Super: "java/sql/SQLException", Size: 48},
		"java/sql/SQLSyntaxErrorException":                  {Name: "java/sql/SQLSyntaxErrorException", Super: "java/sql/SQLException", Size: 48},
		"java/sql/SQLFeatureNotSupportedException":          {Name: "java/sql/SQLFeatureNotSupportedException", Super: "java/sql/SQLException", Size: 48},
		"java/sql/SQLTransactionRollbackException":          {Name: "java/sql/SQLTransactionRollbackException", Super: "java/sql/SQLException", Size: 48},
		"java/sql/SQLTransientException":                    {Name: "java/sql/SQLTransientException", Super: "java/sql/SQLException", Size: 48},
		"java/sql/SQLTimeoutException":                      {Name: "java/sql/SQLTimeoutException", Super: "java/sql/SQLTransientException", Size: 48},
		"java/sql/SQLNonTransientException":                 {Name: "java/sql/SQLNonTransientException", Super: "java/sql/SQLException", Size: 48},
		"java/sql/SQLNonTransientConnectionException":       {Name: "java/sql/SQLNonTransientConnectionException", Super: "java/sql/SQLNonTransientException", Size: 48},
		"java/sql/SQLTransientConnectionException":          {Name: "java/sql/SQLTransientConnectionException", Super: "java/sql/SQLTransientException", Size: 48},
		"java/sql/SQLRecoverableException":                  {Name: "java/sql/SQLRecoverableException", Super: "java/sql/SQLException", Size: 48},
		"java/sql/DataTruncation":                           {Name: "java/sql/DataTruncation", Super: "java/sql/SQLWarning", Size: 48},
		"java/sql/DriverManager":                            {Name: "java/sql/DriverManager", Super: "java/lang/Object", Size: 8},
		"java/sql/DriverPropertyInfo":                       {Name: "java/sql/DriverPropertyInfo", Super: "java/lang/Object", Size: 32},
		"java/sql/Types":                                    {Name: "java/sql/Types", Super: "java/lang/Object", Size: 8},
		"java/sql/Date":                                     {Name: "java/sql/Date", Super: "java/util/Date", Size: 16},
		"java/sql/Time":                                     {Name: "java/sql/Time", Super: "java/util/Date", Size: 16},
		"java/sql/Timestamp":                                {Name: "java/sql/Timestamp", Super: "java/util/Date", Size: 16},
		"java/sql/Wrapper":                                  {Name: "java/sql/Wrapper", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/sql/Clob": {Name: "java/sql/Clob", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"length", "()J"}, {"getSubString", "(JI)Ljava/lang/String;"}, {"setString", "(JLjava/lang/String;)I"},
				{"setString", "(JLjava/lang/String;II)I"}, {"getCharacterStream", "()Ljava/io/Reader;"},
				{"getCharacterStream", "(JJ)Ljava/io/Reader;"}, {"free", "()V"}}},
		"java/sql/Blob": {Name: "java/sql/Blob", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"length", "()J"}, {"getBytes", "(JI)[B"}, {"getBinaryStream", "()Ljava/io/InputStream;"},
				{"setBytes", "(J[B)I"}, {"setBytes", "(J[BII)I"}, {"free", "()V"}}},
		"java/sql/Connection": {Name: "java/sql/Connection", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"createStatement", "()Ljava/sql/Statement;"}, {"prepareStatement", "(Ljava/lang/String;)Ljava/sql/PreparedStatement;"},
				{"close", "()V"}, {"isClosed", "()Z"}, {"commit", "()V"}, {"rollback", "()V"}, {"setAutoCommit", "(Z)V"},
				{"getAutoCommit", "()Z"}, {"getMetaData", "()Ljava/sql/DatabaseMetaData;"}}},
		"java/sql/Statement": {Name: "java/sql/Statement", Super: "java/sql/Wrapper", IsIface: true, Size: 8,
			Methods: [][2]string{{"execute", "(Ljava/lang/String;)Z"}, {"executeQuery", "(Ljava/lang/String;)Ljava/sql/ResultSet;"},
				{"executeUpdate", "(Ljava/lang/String;)I"}, {"close", "()V"}, {"getResultSet", "()Ljava/sql/ResultSet;"},
				{"getUpdateCount", "()I"}, {"setMaxRows", "(I)V"}}},
		"java/sql/PreparedStatement": {Name: "java/sql/PreparedStatement", Super: "java/sql/Statement", IsIface: true, Size: 8,
			Methods: [][2]string{{"executeQuery", "()Ljava/sql/ResultSet;"}, {"executeUpdate", "()I"},
				{"setString", "(ILjava/lang/String;)V"}, {"setInt", "(II)V"}, {"setLong", "(IJ)V"},
				{"setObject", "(ILjava/lang/Object;)V"}, {"setBytes", "(I[B)V"}, {"setNull", "(II)V"}}},
		"java/sql/ResultSet": {Name: "java/sql/ResultSet", Super: "java/sql/Wrapper", IsIface: true, Size: 8,
			Methods: [][2]string{{"next", "()Z"}, {"close", "()V"}, {"getString", "(I)Ljava/lang/String;"},
				{"getString", "(Ljava/lang/String;)Ljava/lang/String;"}, {"getInt", "(I)I"}, {"getInt", "(Ljava/lang/String;)I"},
				{"getLong", "(I)J"}, {"getLong", "(Ljava/lang/String;)J"}, {"getBoolean", "(I)Z"},
				{"getBytes", "(I)[B"}, {"getObject", "(I)Ljava/lang/Object;"}, {"getObject", "(Ljava/lang/String;)Ljava/lang/Object;"},
				{"wasNull", "()Z"}, {"getMetaData", "()Ljava/sql/ResultSetMetaData;"}}},
		"java/sql/ResultSetMetaData": {Name: "java/sql/ResultSetMetaData", Super: "java/sql/Wrapper", IsIface: true, Size: 8,
			Methods: [][2]string{{"getColumnCount", "()I"}, {"getColumnName", "(I)Ljava/lang/String;"},
				{"getColumnLabel", "(I)Ljava/lang/String;"}, {"getColumnType", "(I)I"}}},
		"java/sql/DatabaseMetaData": {Name: "java/sql/DatabaseMetaData", Super: "java/sql/Wrapper", IsIface: true, Size: 8,
			Methods: [][2]string{{"getDatabaseProductName", "()Ljava/lang/String;"},
				{"getDatabaseProductVersion", "()Ljava/lang/String;"}, {"getDriverName", "()Ljava/lang/String;"}}},
		"java/sql/ParameterMetaData": {Name: "java/sql/ParameterMetaData", Super: "java/sql/Wrapper", IsIface: true, Size: 8,
			Methods: [][2]string{{"getParameterCount", "()I"}}},
		"java/sql/CallableStatement": {Name: "java/sql/CallableStatement", Super: "java/sql/PreparedStatement", IsIface: true, Size: 8},
		"java/sql/Savepoint": {Name: "java/sql/Savepoint", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getSavepointId", "()I"}, {"getSavepointName", "()Ljava/lang/String;"}}},
		"java/sql/Array": {Name: "java/sql/Array", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getArray", "()Ljava/lang/Object;"}, {"free", "()V"}}},
		"java/sql/Struct": {Name: "java/sql/Struct", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/sql/Ref":    {Name: "java/sql/Ref", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/sql/RowId":  {Name: "java/sql/RowId", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/sql/SQLXML": {Name: "java/sql/SQLXML", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/sql/NClob":  {Name: "java/sql/NClob", Super: "java/sql/Clob", IsIface: true, Size: 8},
	} {
		builtinDefs[name] = def
	}
	// JDBC interface hierarchy.
	extra := map[string][]string{
		"java/sql/Statement":         {"java/sql/Wrapper"},
		"java/sql/PreparedStatement": {"java/sql/Statement"},
		"java/sql/CallableStatement": {"java/sql/PreparedStatement"},
		"java/sql/ResultSet":         {"java/sql/Wrapper"},
		"java/sql/Connection":        {"java/sql/Wrapper"},
		"java/sql/DatabaseMetaData":  {"java/sql/Wrapper"},
		"java/sql/ResultSetMetaData": {"java/sql/Wrapper"},
		"java/sql/ParameterMetaData": {"java/sql/Wrapper"},
		"java/sql/SQLWarning":        {"java/sql/SQLException"},
		"java/sql/SQLDataException":  {"java/sql/SQLException"},
		"java/sql/NClob":             {"java/sql/Clob"},
	}
	for name, ifaces := range extra {
		cur := builtinIfaces[name]
		for _, in := range ifaces {
			dup := false
			for _, have := range cur {
				if have == in {
					dup = true
					break
				}
			}
			if !dup {
				cur = append(cur, in)
			}
		}
		builtinIfaces[name] = cur
	}
}

func init() {
	hier := map[string][]string{
		"java/io/Closeable":                            {"java/lang/AutoCloseable"},
		"java/lang/Iterable":                           {},
		"java/util/Collection":                         {"java/lang/Iterable"},
		"java/util/List":                               {"java/util/Collection"},
		"java/util/Set":                                {"java/util/Collection"},
		"java/util/Queue":                              {"java/util/Collection"},
		"java/util/Deque":                              {"java/util/Queue"},
		"java/util/SortedSet":                          {"java/util/Set"},
		"java/util/NavigableSet":                       {"java/util/SortedSet"},
		"java/util/SortedMap":                          {"java/util/Map"},
		"java/util/NavigableMap":                       {"java/util/SortedMap"},
		"java/util/concurrent/ConcurrentMap":           {"java/util/Map"},
		"java/util/concurrent/ConcurrentNavigableMap":  {"java/util/concurrent/ConcurrentMap", "java/util/NavigableMap"},
		"java/util/AbstractCollection":                 {"java/util/Collection"},
		"java/util/AbstractList":                       {"java/util/List"},
		"java/util/AbstractSet":                        {"java/util/Set"},
		"java/util/AbstractQueue":                      {"java/util/Queue"},
		"java/util/AbstractSequentialList":             {"java/util/List"},
		"java/util/AbstractMap":                        {"java/util/Map"},
		"java/util/HashMap":                            {"java/util/Map"},
		"java/util/LinkedHashMap":                      {"java/util/Map"},
		"java/util/IdentityHashMap":                    {"java/util/Map"},
		"java/util/WeakHashMap":                        {"java/util/Map"},
		"java/util/Hashtable":                          {"java/util/Map"},
		"java/util/Properties":                         {"java/util/Map"},
		"java/util/EnumMap":                            {"java/util/Map"},
		"java/util/TreeMap":                            {"java/util/NavigableMap"},
		"java/util/TreeSet":                            {"java/util/NavigableSet"},
		"java/util/HashSet":                            {"java/util/Set"},
		"java/util/LinkedHashSet":                      {"java/util/Set"},
		"java/util/EnumSet":                            {"java/util/Set"},
		"java/util/ArrayList":                          {"java/util/List", "java/util/RandomAccess"},
		"java/util/LinkedList":                         {"java/util/List", "java/util/Deque"},
		"java/util/ArrayDeque":                         {"java/util/Deque"},
		"java/util/PriorityQueue":                      {"java/util/Queue"},
		"java/util/Stack":                              {"java/util/List"},
		"java/util/concurrent/ConcurrentHashMap":       {"java/util/concurrent/ConcurrentMap"},
		"java/util/concurrent/ConcurrentSkipListMap":   {"java/util/concurrent/ConcurrentNavigableMap"},
		"java/util/concurrent/ConcurrentSkipListSet":   {"java/util/NavigableSet"},
		"java/util/concurrent/CopyOnWriteArrayList":    {"java/util/List", "java/util/RandomAccess"},
		"java/util/concurrent/CopyOnWriteArraySet":     {"java/util/Set"},
		"java/util/concurrent/BlockingQueue":           {"java/util/Queue"},
		"java/util/concurrent/BlockingDeque":           {"java/util/concurrent/BlockingQueue", "java/util/Deque"},
		"java/util/concurrent/TransferQueue":           {"java/util/concurrent/BlockingQueue"},
		"java/lang/Enum":                               {"java/lang/Comparable", "java/io/Serializable"},
		"java/lang/String":                             {"java/io/Serializable", "java/lang/Comparable", "java/lang/CharSequence"},
		"java/lang/StringBuilder":                      {"java/lang/CharSequence", "java/lang/Appendable", "java/io/Serializable"},
		"java/lang/StringBuffer":                       {"java/lang/CharSequence", "java/lang/Appendable", "java/io/Serializable"},
		"java/lang/Throwable":                          {"java/io/Serializable"},
		"java/lang/Thread":                             {"java/lang/Runnable"},
		"java/lang/Class":                              {"java/lang/reflect/Type", "java/lang/reflect/GenericDeclaration", "java/lang/reflect/AnnotatedElement"},
		"java/lang/reflect/Type":                       {"java/lang/reflect/AnnotatedElement"},
		"java/lang/reflect/ParameterizedType":          {"java/lang/reflect/Type"},
		"java/lang/reflect/GenericArrayType":           {"java/lang/reflect/Type"},
		"java/lang/reflect/WildcardType":               {"java/lang/reflect/Type"},
		"java/lang/reflect/TypeVariable":               {"java/lang/reflect/Type"},
		"java/lang/reflect/AnnotatedType":              {"java/lang/reflect/AnnotatedElement"},
		"java/lang/reflect/AnnotatedArrayType":         {"java/lang/reflect/AnnotatedType"},
		"java/lang/reflect/AnnotatedParameterizedType": {"java/lang/reflect/AnnotatedType"},
		"java/lang/reflect/AnnotatedTypeVariable":      {"java/lang/reflect/AnnotatedType"},
		"java/lang/reflect/AnnotatedWildcardType":      {"java/lang/reflect/AnnotatedType"},
		"java/lang/reflect/Member":                     {"java/lang/reflect/AnnotatedElement"},
		"java/lang/reflect/Executable":                 {"java/lang/reflect/Member", "java/lang/reflect/GenericDeclaration", "java/lang/reflect/AnnotatedElement"},
		"java/lang/reflect/Method":                     {"java/lang/reflect/Executable"},
		"java/lang/reflect/Constructor":                {"java/lang/reflect/Executable"},
		"java/lang/reflect/Field":                      {"java/lang/reflect/Member"},
		"java/util/function/UnaryOperator":             {"java/util/function/Function"},
		"java/util/function/BinaryOperator":            {"java/util/function/BiFunction"},
		"java/io/InputStream":                          {"java/io/Closeable"},
		"java/io/OutputStream":                         {"java/io/Closeable", "java/io/Flushable"},
		"java/io/Reader":                               {"java/lang/Readable", "java/io/Closeable"},
		"java/io/Writer":                               {"java/lang/Appendable", "java/io/Closeable", "java/io/Flushable"},
		"java/io/PrintStream":                          {"java/lang/Appendable", "java/io/Closeable", "java/io/Flushable"},
		"java/io/PrintWriter":                          {"java/lang/Appendable", "java/io/Closeable", "java/io/Flushable"},
		"java/io/DataInputStream":                      {"java/io/DataInput", "java/io/Closeable"},
		"java/io/DataOutputStream":                     {"java/io/DataOutput", "java/io/Closeable", "java/io/Flushable"},
		"java/io/ObjectInputStream":                    {"java/io/ObjectInput", "java/io/Closeable"},
		"java/io/ObjectOutputStream":                   {"java/io/ObjectOutput", "java/io/Closeable", "java/io/Flushable"},
		"java/io/RandomAccessFile":                     {"java/io/Closeable"},
		"java/io/ByteArrayInputStream":                 {"java/io/Closeable"},
		"java/io/ByteArrayOutputStream":                {"java/io/Closeable", "java/io/Flushable"},
		"java/io/FileInputStream":                      {"java/io/Closeable"},
		"java/io/FileOutputStream":                     {"java/io/Closeable", "java/io/Flushable"},
		"java/io/BufferedReader":                       {"java/lang/Readable", "java/io/Closeable"},
		"java/io/BufferedWriter":                       {"java/lang/Appendable", "java/io/Closeable", "java/io/Flushable"},
		"java/nio/channels/FileChannel":                {"java/nio/channels/Channel"},
		"java/util/StringTokenizer":                    {"java/util/Enumeration"},
		"java/util/concurrent/Delayed":                 {"java/lang/Comparable"},
		"java/sql/SQLWarning":                          {"java/sql/SQLException"},
	}
	for name, ifaces := range hier {
		cur := builtinIfaces[name]
		for _, in := range ifaces {
			if in == "" {
				continue
			}
			dup := false
			for _, have := range cur {
				if have == in {
					dup = true
					break
				}
			}
			if !dup {
				cur = append(cur, in)
			}
		}
		builtinIfaces[name] = cur
	}
}

func init() {
	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		intrinsics[intKey(owner, name, desc)] = in
	}
	for name, def := range map[string]builtinDef{
		"java/lang/NoSuchFieldError":                {Name: "java/lang/NoSuchFieldError", Super: "java/lang/IncompatibleClassChangeError", Size: 40},
		"java/lang/NoSuchMethodError":               {Name: "java/lang/NoSuchMethodError", Super: "java/lang/IncompatibleClassChangeError", Size: 40},
		"java/lang/IncompatibleClassChangeError":    {Name: "java/lang/IncompatibleClassChangeError", Super: "java/lang/LinkageError", Size: 40},
		"java/lang/IllegalAccessError":              {Name: "java/lang/IllegalAccessError", Super: "java/lang/IncompatibleClassChangeError", Size: 40},
		"java/lang/InstantiationError":              {Name: "java/lang/InstantiationError", Super: "java/lang/IncompatibleClassChangeError", Size: 40},
		"java/lang/AbstractMethodError":             {Name: "java/lang/AbstractMethodError", Super: "java/lang/IncompatibleClassChangeError", Size: 40},
		"java/lang/VerifyError":                     {Name: "java/lang/VerifyError", Super: "java/lang/LinkageError", Size: 40},
		"java/lang/UnsatisfiedLinkError":            {Name: "java/lang/UnsatisfiedLinkError", Super: "java/lang/LinkageError", Size: 40},
		"java/lang/BootstrapMethodError":            {Name: "java/lang/BootstrapMethodError", Super: "java/lang/LinkageError", Size: 40},
		"java/lang/InheritableThreadLocal":          {Name: "java/lang/InheritableThreadLocal", Super: "java/lang/ThreadLocal", Size: 16},
		"java/lang/Void":                            {Name: "java/lang/Void", Super: "java/lang/Object", Size: 8},
		"java/lang/RuntimePermission":               {Name: "java/lang/RuntimePermission", Super: "java/security/Permission", Size: 16},
		"java/io/InterruptedIOException":            {Name: "java/io/InterruptedIOException", Super: "java/io/IOException", Size: 48},
		"java/util/ConcurrentModificationException": {Name: "java/util/ConcurrentModificationException", Super: "java/lang/RuntimeException", Size: 40},
		"java/lang/ClassValue":                      {Name: "java/lang/ClassValue", Super: "java/lang/Object", Size: 16},
		"java/lang/Throwable$WrappedPrintStream":    {Name: "java/lang/Throwable$WrappedPrintStream", Super: "java/lang/Object", Size: 16},
	} {
		builtinDefs[name] = def
	}
	for _, name := range []string{"java/lang/NoSuchFieldError", "java/lang/NoSuchMethodError",
		"java/lang/IllegalAccessError", "java/lang/InstantiationError", "java/lang/AbstractMethodError",
		"java/lang/VerifyError", "java/lang/UnsatisfiedLinkError", "java/lang/BootstrapMethodError",
		"java/lang/IncompatibleClassChangeError", "java/io/InterruptedIOException", "java/util/ConcurrentModificationException"} {
		add(name, "<init>", "(Ljava/lang/String;)V",
			&Intrinsic{Sym: "jc_throwable_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
		add(name, "<init>", "()V",
			&Intrinsic{Sym: "jc_throwable_init", Ret: "void", Params: []string{"i64", "i64"}, Extra: []string{"i64 0"}, Instance: true})
	}
	add("java/lang/Throwable", "printStackTrace", "(Ljava/io/PrintStream;)V",
		&Intrinsic{Sym: "jc_print_stack_trace", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/lang/Throwable", "printStackTrace", "(Ljava/io/PrintWriter;)V",
		&Intrinsic{Sym: "jc_print_stack_trace", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/lang/Class", "asSubclass", "(Ljava/lang/Class;)Ljava/lang/Class;",
		&Intrinsic{Sym: "jc_class_asSubclass", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/ClassCastException"}})
	add("java/lang/ClassLoader", "getParent", "()Ljava/lang/ClassLoader;",
		&Intrinsic{Sym: "jc_null_obj", Ret: "i64", Instance: true})
	add("java/lang/ClassLoader", "getResources", "(Ljava/lang/String;)Ljava/util/Enumeration;",
		&Intrinsic{Sym: "jc_classloader_empty_enum", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/util/Enumeration"}})
	add("java/lang/ClassLoader", "getSystemResources", "(Ljava/lang/String;)Ljava/util/Enumeration;",
		&Intrinsic{Sym: "jc_classloader_empty_enum_static", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/util/Enumeration"}})
	add("java/time/ZoneOffset", "ofHours", "(I)Ljava/time/ZoneOffset;",
		&Intrinsic{Sym: "jc_zoneoffset_ofHours", Ret: "i64", Params: []string{"i32"}, Requires: []string{"java/time/ZoneOffset"}})
	add("java/time/ZoneOffset", "ofTotalSeconds", "(I)Ljava/time/ZoneOffset;",
		&Intrinsic{Sym: "jc_zoneoffset_ofTotalSeconds", Ret: "i64", Params: []string{"i32"}, Requires: []string{"java/time/ZoneOffset"}})
	// DateFormat instance factories (Gson's default date adapter).
	for _, spec := range []struct {
		name, desc, sym string
		params          []string
	}{
		{"getDateInstance", "(I)Ljava/text/DateFormat;", "jc_dateformat_getDateInstance", []string{"i32"}},
		{"getDateInstance", "(ILjava/util/Locale;)Ljava/text/DateFormat;", "jc_dateformat_getDateInstance_locale", []string{"i32", "i64"}},
		{"getDateTimeInstance", "(II)Ljava/text/DateFormat;", "jc_dateformat_getDateTimeInstance", []string{"i32", "i32"}},
		{"getDateTimeInstance", "(IILjava/util/Locale;)Ljava/text/DateFormat;", "jc_dateformat_getDateTimeInstance_locale", []string{"i32", "i32", "i64"}},
		{"getTimeInstance", "(I)Ljava/text/DateFormat;", "jc_dateformat_getTimeInstance", []string{"i32"}},
		{"getTimeInstance", "(ILjava/util/Locale;)Ljava/text/DateFormat;", "jc_dateformat_getTimeInstance_locale", []string{"i32", "i64"}},
	} {
		add("java/text/DateFormat", spec.name, spec.desc,
			&Intrinsic{Sym: spec.sym, Ret: "i64", Params: spec.params, Requires: []string{"java/text/SimpleDateFormat", "java/util/Locale"}})
	}
	// String.CASE_INSENSITIVE_ORDER comparator.
	staticKinds["java/lang/String.CASE_INSENSITIVE_ORDER"] = "str_case_insensitive_order"
	builtinDefs["jc/CaseInsensitiveComparator"] = builtinDef{Name: "jc/CaseInsensitiveComparator", Super: "java/lang/Object", Size: 8}
}

func init() {
	for name, def := range map[string]builtinDef{
		"java/lang/reflect/InvocationTargetException": {Name: "java/lang/reflect/InvocationTargetException", Super: "java/lang/ReflectiveOperationException", Size: 40},
		"java/util/Comparator": {Name: "java/util/Comparator", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"compare", "(Ljava/lang/Object;Ljava/lang/Object;)I"}, {"equals", "(Ljava/lang/Object;)Z"},
				{"reversed", "()Ljava/util/Comparator;"}, {"thenComparing", "(Ljava/util/Comparator;)Ljava/util/Comparator;"},
				{"thenComparing", "(Ljava/util/function/Function;)Ljava/util/Comparator;"}}},
	} {
		builtinDefs[name] = def
	}
	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		intrinsics[intKey(owner, name, desc)] = in
	}
	add("java/lang/reflect/InvocationTargetException", "<init>", "(Ljava/lang/Throwable;)V",
		&Intrinsic{Sym: "jc_throwable_init_cause_only", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/lang/reflect/InvocationTargetException", "<init>", "(Ljava/lang/Throwable;Ljava/lang/String;)V",
		&Intrinsic{Sym: "jc_throwable_init_cause", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/lang/reflect/InvocationTargetException", "getCause", "()Ljava/lang/Throwable;",
		&Intrinsic{Sym: "jc_throwable_getCause", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/lang/reflect/InvocationTargetException", "getTarget", "()Ljava/lang/Throwable;",
		&Intrinsic{Sym: "jc_throwable_getCause", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/lang/Class", "getEnumConstants", "()[Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_class_getEnumConstants", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"[Ljava/lang/Object;"}})
	add("java/lang/reflect/AccessibleObject", "setAccessible", "([Ljava/lang/reflect/AccessibleObject;Z)V",
		&Intrinsic{Sym: "jc_reflect_setAccessible_array", Ret: "void", Params: []string{"i64", "i32"}, Requires: []string{"[Ljava/lang/reflect/AccessibleObject;"}})
	add("java/lang/String", "valueOf", "(Ljava/lang/Object;)Ljava/lang/String;",
		&Intrinsic{Sym: "jc_obj_toString", Ret: "i64", Params: []string{"i64"}})
	add("java/lang/Character", "isHighSurrogate", "(C)Z", &Intrinsic{Sym: "jc_char_isHighSurrogate", Ret: "i32", Params: []string{"i32"}})
	// java.text DateFormat factory overloads without Locale and with DateFormat.Field omitted.
	add("java/text/DateFormat", "getDateInstance", "()Ljava/text/DateFormat;",
		&Intrinsic{Sym: "jc_dateformat_getDateInstance", Ret: "i64", Params: []string{"i32"}, Extra: []string{"i32 2"}, Requires: []string{"java/text/SimpleDateFormat"}})
	add("java/text/DateFormat", "getDateTimeInstance", "()Ljava/text/DateFormat;",
		&Intrinsic{Sym: "jc_dateformat_getDateTimeInstance", Ret: "i64", Params: []string{"i32", "i32"}, Extra: []string{"i32 2", "i32 2"}, Requires: []string{"java/text/SimpleDateFormat"}})
	add("java/text/DateFormat", "getTimeInstance", "()Ljava/text/DateFormat;",
		&Intrinsic{Sym: "jc_dateformat_getTimeInstance", Ret: "i64", Params: []string{"i32"}, Extra: []string{"i32 2"}, Requires: []string{"java/text/SimpleDateFormat"}})
}

func init() {
	for name, def := range map[string]builtinDef{
		"java/util/concurrent/atomic/AtomicIntegerArray":          {Name: "java/util/concurrent/atomic/AtomicIntegerArray", Super: "java/lang/Object", Size: 24},
		"java/util/concurrent/atomic/AtomicLongArray":             {Name: "java/util/concurrent/atomic/AtomicLongArray", Super: "java/lang/Object", Size: 24},
		"java/util/concurrent/atomic/AtomicReferenceArray":        {Name: "java/util/concurrent/atomic/AtomicReferenceArray", Super: "java/lang/Object", Size: 24},
		"java/util/concurrent/atomic/LongAdder":                   {Name: "java/util/concurrent/atomic/LongAdder", Super: "java/lang/Number", Size: 16},
		"java/util/concurrent/ThreadLocalRandom":                  {Name: "java/util/concurrent/ThreadLocalRandom", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/atomic/AtomicReferenceFieldUpdater": {Name: "java/util/concurrent/atomic/AtomicReferenceFieldUpdater", Super: "java/lang/Object", Size: 16},
		"java/sql/DriverPropertyInfo": {Name: "java/sql/DriverPropertyInfo", Super: "java/lang/Object", Size: 48,
			Fields: map[string]int{
				"nameLjava/lang/String;": 8, "valueLjava/lang/String;": 16,
				"descriptionLjava/lang/String;": 24, "choices[Ljava/lang/String;": 32,
				"requiredZ": 40,
			}},
	} {
		builtinDefs[name] = def
	}
	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		intrinsics[intKey(owner, name, desc)] = in
	}
	req := []string{"java/util/concurrent/atomic/AtomicIntegerArray", "java/util/concurrent/atomic/AtomicLongArray",
		"java/util/concurrent/atomic/AtomicReferenceArray", "java/lang/IndexOutOfBoundsException"}
	for _, owner := range []string{"java/util/concurrent/atomic/AtomicIntegerArray", "java/util/concurrent/atomic/AtomicLongArray"} {
		add(owner, "<init>", "(I)V", &Intrinsic{Sym: "jc_atomicarray_init", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Requires: req})
		add(owner, "<init>", "([I)V", &Intrinsic{Sym: "jc_atomicarray_init_intarr", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: req})
		add(owner, "<init>", "([J)V", &Intrinsic{Sym: "jc_atomicarray_init_longarr", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: req})
		add(owner, "length", "()I", &Intrinsic{Sym: "jc_atomicarray_length", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(owner, "get", "(I)I", &Intrinsic{Sym: "jc_atomicarray_get", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true, Requires: []string{"java/lang/IndexOutOfBoundsException"}})
		add(owner, "get", "(I)J", &Intrinsic{Sym: "jc_atomicarray_get", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true, Requires: []string{"java/lang/IndexOutOfBoundsException"}})
		add(owner, "set", "(II)V", &Intrinsic{Sym: "jc_atomicarray_set", Ret: "void", Params: []string{"i64", "i32", "i32"}, Instance: true, Requires: []string{"java/lang/IndexOutOfBoundsException"}})
		add(owner, "set", "(IJ)V", &Intrinsic{Sym: "jc_atomicarray_set", Ret: "void", Params: []string{"i64", "i32", "i64"}, Instance: true, Requires: []string{"java/lang/IndexOutOfBoundsException"}})
		add(owner, "lazySet", "(II)V", &Intrinsic{Sym: "jc_atomicarray_set", Ret: "void", Params: []string{"i64", "i32", "i32"}, Instance: true})
		add(owner, "lazySet", "(IJ)V", &Intrinsic{Sym: "jc_atomicarray_set", Ret: "void", Params: []string{"i64", "i32", "i64"}, Instance: true})
		add(owner, "getAndSet", "(II)I", &Intrinsic{Sym: "jc_atomicarray_getAndSet", Ret: "i64", Params: []string{"i64", "i32", "i32"}, Instance: true})
		add(owner, "getAndSet", "(IJ)J", &Intrinsic{Sym: "jc_atomicarray_getAndSet", Ret: "i64", Params: []string{"i64", "i32", "i64"}, Instance: true})
		add(owner, "compareAndSet", "(III)Z", &Intrinsic{Sym: "jc_atomicarray_compareAndSet", Ret: "i32", Params: []string{"i64", "i32", "i32", "i32"}, Instance: true})
		add(owner, "compareAndSet", "(IJJ)Z", &Intrinsic{Sym: "jc_atomicarray_compareAndSet", Ret: "i32", Params: []string{"i64", "i32", "i64", "i64"}, Instance: true})
		add(owner, "addAndGet", "(II)I", &Intrinsic{Sym: "jc_atomicarray_addAndGet", Ret: "i64", Params: []string{"i64", "i32", "i32"}, Instance: true})
		add(owner, "addAndGet", "(IJ)J", &Intrinsic{Sym: "jc_atomicarray_addAndGet", Ret: "i64", Params: []string{"i64", "i32", "i64"}, Instance: true})
		add(owner, "getAndAdd", "(II)I", &Intrinsic{Sym: "jc_atomicarray_getAndAdd", Ret: "i64", Params: []string{"i64", "i32", "i32"}, Instance: true})
		add(owner, "getAndAdd", "(IJ)J", &Intrinsic{Sym: "jc_atomicarray_getAndAdd", Ret: "i64", Params: []string{"i64", "i32", "i64"}, Instance: true})
		add(owner, "incrementAndGet", "(I)I", &Intrinsic{Sym: "jc_atomicarray_addAndGet", Ret: "i64", Params: []string{"i64", "i32", "i32"}, Extra: []string{"i32 1"}, Instance: true})
		add(owner, "incrementAndGet", "(I)J", &Intrinsic{Sym: "jc_atomicarray_addAndGet", Ret: "i64", Params: []string{"i64", "i32", "i64"}, Extra: []string{"i64 1"}, Instance: true})
		add(owner, "decrementAndGet", "(I)I", &Intrinsic{Sym: "jc_atomicarray_addAndGet", Ret: "i64", Params: []string{"i64", "i32", "i32"}, Extra: []string{"i32 -1"}, Instance: true})
		add(owner, "decrementAndGet", "(I)J", &Intrinsic{Sym: "jc_atomicarray_addAndGet", Ret: "i64", Params: []string{"i64", "i32", "i64"}, Extra: []string{"i64 -1"}, Instance: true})
		add(owner, "getAndIncrement", "(I)I", &Intrinsic{Sym: "jc_atomicarray_getAndAdd", Ret: "i64", Params: []string{"i64", "i32", "i32"}, Extra: []string{"i32 1"}, Instance: true})
		add(owner, "getAndIncrement", "(I)J", &Intrinsic{Sym: "jc_atomicarray_getAndAdd", Ret: "i64", Params: []string{"i64", "i32", "i64"}, Extra: []string{"i64 1"}, Instance: true})
		add(owner, "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_obj_toString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	}
	ref := "java/util/concurrent/atomic/AtomicReferenceArray"
	add(ref, "<init>", "(I)V", &Intrinsic{Sym: "jc_atomicarray_init", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Requires: req})
	add(ref, "<init>", "([Ljava/lang/Object;)V", &Intrinsic{Sym: "jc_atomicarray_init_objarr", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: req})
	add(ref, "length", "()I", &Intrinsic{Sym: "jc_atomicarray_length", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add(ref, "get", "(I)Ljava/lang/Object;", &Intrinsic{Sym: "jc_atomicarray_get", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true, Requires: []string{"java/lang/IndexOutOfBoundsException"}})
	add(ref, "set", "(ILjava/lang/Object;)V", &Intrinsic{Sym: "jc_atomicarray_set", Ret: "void", Params: []string{"i64", "i32", "i64"}, Instance: true, Requires: []string{"java/lang/IndexOutOfBoundsException"}})
	add(ref, "lazySet", "(ILjava/lang/Object;)V", &Intrinsic{Sym: "jc_atomicarray_set", Ret: "void", Params: []string{"i64", "i32", "i64"}, Instance: true})
	add(ref, "getAndSet", "(ILjava/lang/Object;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_atomicarray_getAndSet", Ret: "i64", Params: []string{"i64", "i32", "i64"}, Instance: true})
	add(ref, "compareAndSet", "(ILjava/lang/Object;Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_atomicarray_compareAndSet", Ret: "i32", Params: []string{"i64", "i32", "i64", "i64"}, Instance: true})

	la := "java/util/concurrent/atomic/LongAdder"
	lreq := []string{"java/util/concurrent/atomic/LongAdder"}
	add(la, "<init>", "()V", &Intrinsic{Sym: "jc_longadder_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: lreq})
	add(la, "add", "(J)V", &Intrinsic{Sym: "jc_longadder_add", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add(la, "increment", "()V", &Intrinsic{Sym: "jc_longadder_add", Ret: "void", Params: []string{"i64", "i64"}, Extra: []string{"i64 1"}, Instance: true})
	add(la, "decrement", "()V", &Intrinsic{Sym: "jc_longadder_add", Ret: "void", Params: []string{"i64", "i64"}, Extra: []string{"i64 -1"}, Instance: true})
	add(la, "sum", "()J", &Intrinsic{Sym: "jc_longadder_sum", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(la, "longValue", "()J", &Intrinsic{Sym: "jc_longadder_sum", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(la, "intValue", "()I", &Intrinsic{Sym: "jc_longadder_sum", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(la, "reset", "()V", &Intrinsic{Sym: "jc_longadder_reset", Ret: "void", Params: []string{"i64"}, Instance: true})
	add(la, "sumThenReset", "()J", &Intrinsic{Sym: "jc_longadder_sumThenReset", Ret: "i64", Params: []string{"i64"}, Instance: true})

	tlr := "java/util/concurrent/ThreadLocalRandom"
	tlreq := []string{"java/util/concurrent/ThreadLocalRandom"}
	add(tlr, "current", "()Ljava/util/concurrent/ThreadLocalRandom;", &Intrinsic{Sym: "jc_tlr_current", Ret: "i64", Requires: tlreq})
	add(tlr, "nextInt", "()I", &Intrinsic{Sym: "jc_tlr_nextInt", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add(tlr, "nextInt", "(I)I", &Intrinsic{Sym: "jc_tlr_nextIntBound", Ret: "i32", Params: []string{"i64", "i32"}, Instance: true, Requires: []string{"java/lang/IllegalArgumentException"}})
	add(tlr, "nextLong", "()J", &Intrinsic{Sym: "jc_tlr_nextLong", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(tlr, "nextDouble", "()D", &Intrinsic{Sym: "jc_tlr_nextDouble", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(tlr, "nextBoolean", "()Z", &Intrinsic{Sym: "jc_tlr_nextBoolean", Ret: "i32", Params: []string{"i64"}, Instance: true})

	chm := "java/util/concurrent/ConcurrentHashMap"
	add(chm, "<init>", "(IF)V", &Intrinsic{Sym: "jc_chm_init_if", Ret: "void", Params: []string{"i64", "i32", "i64"}, Instance: true})
	add(chm, "<init>", "(IFI)V", &Intrinsic{Sym: "jc_chm_init_ifi", Ret: "void", Params: []string{"i64", "i32", "i64", "i32"}, Instance: true})

	// DriverPropertyInfo constructor.
	add("java/sql/DriverPropertyInfo", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V",
		&Intrinsic{Sym: "jc_driverprop_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
}
