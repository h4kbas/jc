package compile

// Java 21 helper surface and Minecraft 1.21.11 check gaps.

import (
	"fmt"
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
	"github.com/h4kbas/jc/internal/llvm"
)

type java21HelperSpec struct {
	name    string
	iface   string
	method  string
	desc    string
	sym     string
	runtime string
	ret     string
	fields  int
}

var java21HelperSpecs = []java21HelperSpec{
	{"jc/FunctionAndThen", "java/util/function/Function", "apply", "(Ljava/lang/Object;)Ljava/lang/Object;", "J21_FN_ANDTHEN_0", "jc_fn_andthen_apply", "i64", 2},
	{"jc/FunctionCompose", "java/util/function/Function", "apply", "(Ljava/lang/Object;)Ljava/lang/Object;", "J21_FN_COMPOSE_0", "jc_fn_compose_apply", "i64", 2},
	{"jc/UnaryIdentity", "java/util/function/UnaryOperator", "apply", "(Ljava/lang/Object;)Ljava/lang/Object;", "J21_UNARY_ID_0", "", "i64", 0},
	{"jc/ConsumerAndThen", "java/util/function/Consumer", "accept", "(Ljava/lang/Object;)V", "J21_CONS_ANDTHEN_0", "jc_consumer_andthen_accept", "void", 2},
	{"jc/PredicateAnd", "java/util/function/Predicate", "test", "(Ljava/lang/Object;)Z", "J21_PRED_AND_0", "jc_pred_and_test", "i32", 2},
	{"jc/PredicateOr", "java/util/function/Predicate", "test", "(Ljava/lang/Object;)Z", "J21_PRED_OR_0", "jc_pred_or_test", "i32", 2},
	{"jc/PredicateNegate", "java/util/function/Predicate", "test", "(Ljava/lang/Object;)Z", "J21_PRED_NEG_0", "jc_pred_negate_test", "i32", 1},
	{"jc/PredicateIsEqual", "java/util/function/Predicate", "test", "(Ljava/lang/Object;)Z", "J21_PRED_EQ_0", "jc_pred_isequal_test", "i32", 1},
}

func (w *World) usesJava21Helpers() bool {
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
			if strings.HasSuffix(owner, "/Function") && (mname == "andThen" || mname == "compose") {
				return true
			}
			if strings.HasSuffix(owner, "/Consumer") && mname == "andThen" {
				return true
			}
			if strings.HasSuffix(owner, "/Predicate") &&
				(mname == "and" || mname == "or" || mname == "negate" || mname == "not" || mname == "isEqual") {
				return true
			}
			if strings.HasSuffix(owner, "/UnaryOperator") && mname == "identity" {
				return true
			}
		}
	}
	return false
}

func (w *World) buildJava21Helpers() {
	for _, spec := range java21HelperSpecs {
		if _, ok := w.Classes[spec.name]; ok {
			continue
		}
		iface := w.mustClass(spec.iface)
		if iface == nil {
			continue
		}
		obj := w.mustClass("java/lang/Object")
		sig, err := classfile.ParseMethodSig(spec.desc)
		if err != nil {
			continue
		}
		ci := &ClassInfo{
			Name: spec.name, Synthetic: true, Sup: obj,
			Ifaces:  []*ClassInfo{iface},
			Fields:  map[string]int{},
			Statics: map[string]*StaticField{},
			Methods: map[string]*MethodInfo{},
			Slots:   map[string]int{},
			Size:    objectHeaderSize + spec.fields*8,
		}
		for i := 0; i < spec.fields; i++ {
			key := fmt.Sprintf("f%dJ", i)
			ci.Fields[key] = objectHeaderSize + i*8
			ci.SynFields = append(ci.SynFields, SynField{Name: fmt.Sprintf("f%d", i), Desc: "J"})
		}
		mi := &MethodInfo{Owner: ci, Name: spec.method, Desc: spec.desc, Sig: sig, Sym: spec.sym}
		ci.Methods[spec.method+spec.desc] = mi
		w.Classes[ci.Name] = ci
		w.Order = append(w.Order, ci.Name)
	}
}

func (w *World) EmitJava21HelperBodies(m *llvm.Module) error {
	for _, spec := range java21HelperSpecs {
		ci := w.Classes[spec.name]
		if ci == nil {
			continue
		}
		mi := ci.Methods[spec.method+spec.desc]
		if mi == nil {
			continue
		}
		ret := spec.ret
		fn := m.Function(mi.Sym, ret, []llvm.Arg{{Type: "i64"}, {Type: "i64"}})
		b := fn.Cur()
		if spec.runtime == "" {
			b.Ret("i64", "%a1")
			continue
		}
		args := []llvm.Arg{{Type: "i64", Val: "%a0"}, {Type: "i64", Val: "%a1"}}
		switch ret {
		case "void":
			b.CallVoid("@"+spec.runtime, args...)
			b.RetVoid()
		case "i32":
			r := b.Call("i32", "@"+spec.runtime, args...)
			b.Ret("i32", r)
		default:
			r := b.Call("i64", "@"+spec.runtime, args...)
			b.Ret("i64", r)
		}
	}
	return nil
}

func init() {
	addDef := func(name string, def builtinDef) {
		builtinDefs[name] = def
	}
	appendMethods := func(owner string, methods ...[2]string) {
		d, ok := builtinDefs[owner]
		if !ok {
			return
		}
		seen := map[string]bool{}
		for _, m := range d.Methods {
			seen[m[0]+m[1]] = true
		}
		for _, m := range methods {
			if !seen[m[0]+m[1]] {
				d.Methods = append(d.Methods, m)
				seen[m[0]+m[1]] = true
			}
		}
		builtinDefs[owner] = d
	}
	addIface := func(owner string, ifaces ...string) {
		cur := builtinIfaces[owner]
		seen := map[string]bool{}
		for _, x := range cur {
			seen[x] = true
		}
		for _, x := range ifaces {
			if !seen[x] {
				cur = append(cur, x)
				seen[x] = true
			}
		}
		builtinIfaces[owner] = cur
	}

	appendMethods("java/util/function/Function",
		[2]string{"identity", "()Ljava/util/function/Function;"},
		[2]string{"andThen", "(Ljava/util/function/Function;)Ljava/util/function/Function;"},
		[2]string{"compose", "(Ljava/util/function/Function;)Ljava/util/function/Function;"})
	appendMethods("java/util/function/Consumer",
		[2]string{"andThen", "(Ljava/util/function/Consumer;)Ljava/util/function/Consumer;"})
	appendMethods("java/util/function/Predicate",
		[2]string{"and", "(Ljava/util/function/Predicate;)Ljava/util/function/Predicate;"},
		[2]string{"or", "(Ljava/util/function/Predicate;)Ljava/util/function/Predicate;"},
		[2]string{"negate", "()Ljava/util/function/Predicate;"},
		[2]string{"not", "(Ljava/util/function/Predicate;)Ljava/util/function/Predicate;"},
		[2]string{"isEqual", "(Ljava/lang/Object;)Ljava/util/function/Predicate;"})
	appendMethods("java/util/function/UnaryOperator",
		[2]string{"identity", "()Ljava/util/function/UnaryOperator;"})
	appendMethods("java/util/Comparator",
		[2]string{"comparing", "(Ljava/util/function/Function;)Ljava/util/Comparator;"},
		[2]string{"comparing", "(Ljava/util/function/Function;Ljava/util/Comparator;)Ljava/util/Comparator;"},
		[2]string{"comparingInt", "(Ljava/util/function/ToIntFunction;)Ljava/util/Comparator;"},
		[2]string{"comparingLong", "(Ljava/util/function/ToLongFunction;)Ljava/util/Comparator;"},
		[2]string{"comparingDouble", "(Ljava/util/function/ToDoubleFunction;)Ljava/util/Comparator;"},
		[2]string{"thenComparing", "(Ljava/util/function/Function;)Ljava/util/Comparator;"},
		[2]string{"thenComparing", "(Ljava/util/function/Function;Ljava/util/Comparator;)Ljava/util/Comparator;"},
		[2]string{"thenComparingInt", "(Ljava/util/function/ToIntFunction;)Ljava/util/Comparator;"},
		[2]string{"thenComparingLong", "(Ljava/util/function/ToLongFunction;)Ljava/util/Comparator;"},
		[2]string{"thenComparingDouble", "(Ljava/util/function/ToDoubleFunction;)Ljava/util/Comparator;"},
		[2]string{"reversed", "()Ljava/util/Comparator;"},
		[2]string{"nullsFirst", "(Ljava/util/Comparator;)Ljava/util/Comparator;"},
		[2]string{"nullsLast", "(Ljava/util/Comparator;)Ljava/util/Comparator;"})
	appendMethods("java/util/Optional",
		[2]string{"stream", "()Ljava/util/stream/Stream;"})
	appendMethods("java/util/Objects",
		[2]string{"requireNonNullElse", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;"},
		[2]string{"requireNonNullElseGet", "(Ljava/lang/Object;Ljava/util/function/Supplier;)Ljava/lang/Object;"})
	appendMethods("java/time/Duration",
		[2]string{"toNanos", "()J"},
		[2]string{"between", "(Ljava/time/temporal/Temporal;Ljava/time/temporal/Temporal;)Ljava/time/Duration;"})
	appendMethods("java/time/ZonedDateTime",
		[2]string{"now", "()Ljava/time/ZonedDateTime;"},
		[2]string{"now", "(Ljava/time/ZoneId;)Ljava/time/ZonedDateTime;"})

	// Sequenced collections (Java 21).
	seqCollMethods := [][2]string{
		{"addFirst", "(Ljava/lang/Object;)V"}, {"addLast", "(Ljava/lang/Object;)V"},
		{"getFirst", "()Ljava/lang/Object;"}, {"getLast", "()Ljava/lang/Object;"},
		{"removeFirst", "()Ljava/lang/Object;"}, {"removeLast", "()Ljava/lang/Object;"},
		{"reversed", "()Ljava/util/SequencedCollection;"},
	}
	addDef("java/util/SequencedCollection", builtinDef{Name: "java/util/SequencedCollection", Super: "java/lang/Object", IsIface: true, Size: 8, Methods: seqCollMethods})
	addDef("java/util/SequencedSet", builtinDef{Name: "java/util/SequencedSet", Super: "java/lang/Object", IsIface: true, Size: 8,
		Methods: [][2]string{{"reversed", "()Ljava/util/SequencedSet;"}, {"reversed", "()Ljava/util/SequencedCollection;"}, {"add", "(Ljava/lang/Object;)Z"}, {"remove", "(Ljava/lang/Object;)Z"}, {"contains", "(Ljava/lang/Object;)Z"}}})
	addDef("java/util/SequencedMap", builtinDef{Name: "java/util/SequencedMap", Super: "java/lang/Object", IsIface: true, Size: 8,
		Methods: [][2]string{
			{"reversed", "()Ljava/util/SequencedMap;"}, {"firstEntry", "()Ljava/util/Map$Entry;"},
			{"lastEntry", "()Ljava/util/Map$Entry;"}, {"pollFirstEntry", "()Ljava/util/Map$Entry;"},
			{"pollLastEntry", "()Ljava/util/Map$Entry;"}, {"putFirst", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;"},
			{"putLast", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;"},
			{"sequencedKeySet", "()Ljava/util/SequencedSet;"}, {"sequencedValues", "()Ljava/util/SequencedCollection;"},
			{"sequencedEntrySet", "()Ljava/util/SequencedSet;"},
			{"put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;"}, {"get", "(Ljava/lang/Object;)Ljava/lang/Object;"},
			{"remove", "(Ljava/lang/Object;)Ljava/lang/Object;"}, {"containsKey", "(Ljava/lang/Object;)Z"},
			{"containsValue", "(Ljava/lang/Object;)Z"}, {"computeIfAbsent", "(Ljava/lang/Object;Ljava/util/function/Function;)Ljava/lang/Object;"},
			{"values", "()Ljava/util/Collection;"}, {"keySet", "()Ljava/util/Set;"}, {"entrySet", "()Ljava/util/Set;"},
			{"size", "()I"}, {"isEmpty", "()Z"}, {"clear", "()V"}}})
	addIface("java/util/SequencedCollection", "java/util/Collection")
	addIface("java/util/SequencedSet", "java/util/Set", "java/util/SequencedCollection")
	addIface("java/util/SequencedMap", "java/util/Map")
	for _, owner := range []string{"java/util/List", "java/util/ArrayList", "java/util/LinkedList", "java/util/Deque", "java/util/ArrayDeque", "java/util/Vector", "java/util/Stack"} {
		addIface(owner, "java/util/SequencedCollection")
	}
	for _, owner := range []string{"java/util/LinkedHashSet", "java/util/TreeSet", "java/util/NavigableSet", "java/util/SortedSet"} {
		addIface(owner, "java/util/SequencedSet", "java/util/SequencedCollection")
	}
	for _, owner := range []string{"java/util/LinkedHashMap", "java/util/TreeMap", "java/util/SortedMap", "java/util/NavigableMap"} {
		addIface(owner, "java/util/SequencedMap")
	}

	// Explicit primitive iterator hierarchy metadata for verifier assignability.
	addIface("java/util/PrimitiveIterator", "java/util/Iterator")

	// Missing JDK classes and interfaces.
	addDef("java/util/HexFormat", builtinDef{Name: "java/util/HexFormat", Super: "java/lang/Object", Size: 16,
		Methods: [][2]string{
			{"of", "()Ljava/util/HexFormat;"}, {"ofDelimiter", "(Ljava/lang/String;)Ljava/util/HexFormat;"},
			{"withDelimiter", "(Ljava/lang/String;)Ljava/util/HexFormat;"}, {"withPrefix", "(Ljava/lang/String;)Ljava/util/HexFormat;"},
			{"withSuffix", "(Ljava/lang/String;)Ljava/util/HexFormat;"}, {"withUpperCase", "()Ljava/util/HexFormat;"},
			{"withLowerCase", "()Ljava/util/HexFormat;"}, {"delimiter", "()Ljava/lang/String;"},
			{"prefix", "()Ljava/lang/String;"}, {"suffix", "()Ljava/lang/String;"}, {"isUpperCase", "()Z"},
			{"formatHex", "([B)Ljava/lang/String;"}, {"formatHex", "([BII)Ljava/lang/String;"},
			{"parseHex", "(Ljava/lang/CharSequence;)[B"}, {"parseHex", "(Ljava/lang/CharSequence;II)[B"},
			{"parseHex", "([CII)[B"}, {"toLowHexDigit", "(I)C"}, {"toHighHexDigit", "(I)C"},
			{"toHexDigits", "(B)Ljava/lang/String;"}, {"toHexDigits", "(C)Ljava/lang/String;"},
			{"toHexDigits", "(S)Ljava/lang/String;"}, {"toHexDigits", "(I)Ljava/lang/String;"},
			{"toHexDigits", "(J)Ljava/lang/String;"}, {"toHexDigits", "(JI)Ljava/lang/String;"},
			{"isHexDigit", "(I)Z"}, {"fromHexDigit", "(I)I"}, {"fromHexDigits", "(Ljava/lang/CharSequence;)I"},
			{"fromHexDigits", "(Ljava/lang/CharSequence;II)I"}, {"fromHexDigitsToLong", "(Ljava/lang/CharSequence;)J"},
			{"fromHexDigitsToLong", "(Ljava/lang/CharSequence;II)J"}, {"equals", "(Ljava/lang/Object;)Z"},
			{"hashCode", "()I"}, {"toString", "()Ljava/lang/String;"}}})
	addDef("java/util/zip/Checksum", builtinDef{Name: "java/util/zip/Checksum", Super: "java/lang/Object", IsIface: true, Size: 8,
		Methods: [][2]string{{"reset", "()V"}, {"update", "(I)V"}, {"update", "([BII)V"}, {"update", "([B)V"}, {"getValue", "()J"}}})
	addDef("java/util/concurrent/locks/StampedLock", builtinDef{Name: "java/util/concurrent/locks/StampedLock", Super: "java/lang/Object", Size: 40,
		Methods: [][2]string{
			{"<init>", "()V"}, {"readLock", "()J"}, {"writeLock", "()J"}, {"tryReadLock", "()J"},
			{"tryWriteLock", "()J"}, {"tryReadLock", "(JLjava/util/concurrent/TimeUnit;)J"},
			{"tryWriteLock", "(JLjava/util/concurrent/TimeUnit;)J"}, {"unlockRead", "(J)V"},
			{"unlockWrite", "(J)V"}, {"unlock", "(J)V"}, {"tryOptimisticRead", "()J"},
			{"validate", "(J)Z"}, {"isWriteLocked", "()Z"}, {"isReadLocked", "()Z"},
			{"getReadLockCount", "()I"}, {"convertToReadLock", "(J)J"}, {"convertToWriteLock", "(J)J"},
			{"convertToOptimisticRead", "(J)J"}, {"tryConvertToReadLock", "(J)J"}, {"tryConvertToWriteLock", "(J)J"},
			{"tryConvertToOptimisticRead", "(J)J"}, {"tryUnlockWrite", "()Z"}, {"tryUnlockRead", "()Z"},
			{"isWriteLockStamp", "(J)Z"}, {"isReadLockStamp", "(J)Z"}, {"isLockStamp", "(J)Z"},
			{"isOptimisticReadStamp", "(J)Z"}, {"toString", "()Ljava/lang/String;"},
			{"readLockInterruptibly", "()J"}, {"writeLockInterruptibly", "()J"},
			{"asReadLock", "()Ljava/util/concurrent/locks/Lock;"}, {"asWriteLock", "()Ljava/util/concurrent/locks/Lock;"},
			{"asReadWriteLock", "()Ljava/util/concurrent/locks/ReadWriteLock;"}}})
	addDef("jc/StampedLockReadLock", builtinDef{Name: "jc/StampedLockReadLock", Super: "java/lang/Object", Size: 24})
	addDef("jc/StampedLockWriteLock", builtinDef{Name: "jc/StampedLockWriteLock", Super: "java/lang/Object", Size: 24})
	addDef("jc/StampedLockReadWriteLock", builtinDef{Name: "jc/StampedLockReadWriteLock", Super: "java/lang/Object", Size: 16})
	addIface("jc/StampedLockReadLock", "java/util/concurrent/locks/Lock")
	addIface("jc/StampedLockWriteLock", "java/util/concurrent/locks/Lock")
	addIface("jc/StampedLockReadWriteLock", "java/util/concurrent/locks/ReadWriteLock")
	addDef("java/lang/StackWalker$Option", builtinDef{Name: "java/lang/StackWalker$Option", Super: "java/lang/Enum", Size: 24})
	addDef("java/lang/StackWalker$StackFrame", builtinDef{Name: "java/lang/StackWalker$StackFrame", Super: "java/lang/Object", IsIface: true, Size: 8,
		Methods: [][2]string{
			{"getDeclaringClass", "()Ljava/lang/Class;"}, {"getMethodName", "()Ljava/lang/String;"},
			{"getFileName", "()Ljava/lang/String;"}, {"getLineNumber", "()I"},
			{"getByteCodeIndex", "()I"}, {"getClassName", "()Ljava/lang/String;"},
			{"isNativeMethod", "()Z"}, {"toStackTraceElement", "()Ljava/lang/StackTraceElement;"}}})
	addDef("java/lang/IllegalCallerException", builtinDef{Name: "java/lang/IllegalCallerException", Super: "java/lang/RuntimeException", Size: 24})
	addDef("jc/StackFrameImpl", builtinDef{Name: "jc/StackFrameImpl", Super: "java/lang/Object", Size: 56})
	addIface("jc/StackFrameImpl", "java/lang/StackWalker$StackFrame")
	appendMethods("java/lang/StackWalker",
		[2]string{"getInstance", "()Ljava/lang/StackWalker;"},
		[2]string{"getInstance", "(Ljava/lang/StackWalker$Option;)Ljava/lang/StackWalker;"},
		[2]string{"getInstance", "(Ljava/util/Set;)Ljava/lang/StackWalker;"},
		[2]string{"getInstance", "(Ljava/util/Set;I)Ljava/lang/StackWalker;"},
		[2]string{"walk", "(Ljava/util/function/Function;)Ljava/lang/Object;"},
		[2]string{"forEach", "(Ljava/util/function/Consumer;)V"},
		[2]string{"getCallerClass", "()Ljava/lang/Class;"})

	staticKinds["java/lang/StackWalker$Option.RETAIN_CLASS_REFERENCE"] = "swopt_0"
	staticKinds["java/lang/StackWalker$Option.SHOW_REFLECT_FRAMES"] = "swopt_1"
	staticKinds["java/lang/StackWalker$Option.SHOW_HIDDEN_FRAMES"] = "swopt_2"

	// AtomicReference / AtomicBoolean Java 9+ ordering methods.
	for _, owner := range []string{"java/util/concurrent/atomic/AtomicReference", "java/util/concurrent/atomic/AtomicBoolean"} {
		obj := owner == "java/util/concurrent/atomic/AtomicReference"
		val := func(prim, objT string) string {
			if obj {
				return objT
			}
			return prim
		}
		add := func(name, desc, sym, ret string, params ...string) {
			in := &Intrinsic{Sym: sym, Ret: ret, Params: append([]string{"i64"}, params...), Instance: true, Recv: true}
			intrinsics[intKey(owner, name, desc)] = in
		}
		add("getPlain", "()"+val("Z", "Ljava/lang/Object;"), "jc_atomic_get_plain", val("i32", "i64"))
		add("getOpaque", "()"+val("Z", "Ljava/lang/Object;"), "jc_atomic_get_plain", val("i32", "i64"))
		add("getAcquire", "()"+val("Z", "Ljava/lang/Object;"), "jc_atomic_get_acquire", val("i32", "i64"))
		add("setPlain", "("+val("Z", "Ljava/lang/Object;")+")V", "jc_atomic_set_plain", "void", val("i32", "i64"))
		add("setOpaque", "("+val("Z", "Ljava/lang/Object;")+")V", "jc_atomic_set_plain", "void", val("i32", "i64"))
		add("setRelease", "("+val("Z", "Ljava/lang/Object;")+")V", "jc_atomic_set_release", "void", val("i32", "i64"))
		add("lazySet", "("+val("Z", "Ljava/lang/Object;")+")V", "jc_atomic_set_release", "void", val("i32", "i64"))
		for _, nm := range []string{"weakCompareAndSet", "weakCompareAndSetPlain", "weakCompareAndSetVolatile", "weakCompareAndSetAcquire", "weakCompareAndSetRelease"} {
			add(nm, "("+val("Z", "Ljava/lang/Object;")+val("Z", "Ljava/lang/Object;")+")Z", "jc_atomic_compareAndSet", "i32", val("i32", "i64"), val("i32", "i64"))
		}
		for _, nm := range []string{"compareAndExchange", "compareAndExchangeAcquire", "compareAndExchangeRelease"} {
			add(nm, "("+val("Z", "Ljava/lang/Object;")+val("Z", "Ljava/lang/Object;")+")"+val("Z", "Ljava/lang/Object;"), "jc_atomic_compareAndExchange", val("i32", "i64"), val("i32", "i64"), val("i32", "i64"))
		}
	}

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		intrinsics[intKey(owner, name, desc)] = in
	}
	decl := func(name, ret string, params ...string) {
		addExtraRuntimeDecl(name, ret, params...)
	}
	reqFn := []string{"java/util/function/Function"}
	reqCons := []string{"java/util/function/Consumer"}
	reqPred := []string{"java/util/function/Predicate"}
	// Objects / Optional / functional helpers.
	add("java/util/Objects", "requireNonNullElse", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_objects_requireNonNullElse", Ret: "i64", Params: []string{"i64", "i64"}})
	add("java/util/Objects", "requireNonNullElseGet", "(Ljava/lang/Object;Ljava/util/function/Supplier;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_objects_requireNonNullElseGet", Ret: "i64", Params: []string{"i64", "i64"}, Requires: []string{"java/util/function/Supplier"}})
	add("java/util/Optional", "stream", "()Ljava/util/stream/Stream;",
		&Intrinsic{Sym: "jc_optional_stream", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/stream/Stream"}})
	add("java/util/function/Function", "andThen", "(Ljava/util/function/Function;)Ljava/util/function/Function;",
		&Intrinsic{Sym: "jc_function_andThen", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: append(append([]string{}, reqFn...), "jc/FunctionAndThen")})
	add("java/util/function/Function", "compose", "(Ljava/util/function/Function;)Ljava/util/function/Function;",
		&Intrinsic{Sym: "jc_function_compose", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: append(append([]string{}, reqFn...), "jc/FunctionCompose")})
	add("java/util/function/UnaryOperator", "identity", "()Ljava/util/function/UnaryOperator;",
		&Intrinsic{Sym: "jc_unary_identity", Ret: "i64", Requires: []string{"java/util/function/UnaryOperator", "jc/UnaryIdentity"}})
	add("java/util/function/Consumer", "andThen", "(Ljava/util/function/Consumer;)Ljava/util/function/Consumer;",
		&Intrinsic{Sym: "jc_consumer_andThen", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: append(append([]string{}, reqCons...), "jc/ConsumerAndThen")})
	add("java/util/function/Predicate", "and", "(Ljava/util/function/Predicate;)Ljava/util/function/Predicate;",
		&Intrinsic{Sym: "jc_predicate_and", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: append(append([]string{}, reqPred...), "jc/PredicateAnd")})
	add("java/util/function/Predicate", "or", "(Ljava/util/function/Predicate;)Ljava/util/function/Predicate;",
		&Intrinsic{Sym: "jc_predicate_or", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: append(append([]string{}, reqPred...), "jc/PredicateOr")})
	add("java/util/function/Predicate", "negate", "()Ljava/util/function/Predicate;",
		&Intrinsic{Sym: "jc_predicate_negate", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: append(append([]string{}, reqPred...), "jc/PredicateNegate")})
	add("java/util/function/Predicate", "not", "(Ljava/util/function/Predicate;)Ljava/util/function/Predicate;",
		&Intrinsic{Sym: "jc_predicate_not", Ret: "i64", Params: []string{"i64"}, Requires: append(append([]string{}, reqPred...), "jc/PredicateNegate")})
	add("java/util/function/Predicate", "isEqual", "(Ljava/lang/Object;)Ljava/util/function/Predicate;",
		&Intrinsic{Sym: "jc_predicate_isEqual", Ret: "i64", Params: []string{"i64"}, Requires: append(append([]string{}, reqPred...), "jc/PredicateIsEqual")})

	// Comparator double/long helpers.
	cmpReq := []string{"java/util/Comparator", "java/util/function/Function", "java/util/function/ToIntFunction",
		"java/util/function/ToLongFunction", "java/util/function/ToDoubleFunction"}
	add("java/util/Comparator", "comparingDouble", "(Ljava/util/function/ToDoubleFunction;)Ljava/util/Comparator;",
		&Intrinsic{Sym: "jc_comparator_comparing_double", Ret: "i64", Params: []string{"i64"}, Requires: cmpReq})
	add("java/util/Comparator", "thenComparingDouble", "(Ljava/util/function/ToDoubleFunction;)Ljava/util/Comparator;",
		&Intrinsic{Sym: "jc_comparator_then_comparing_double", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: cmpReq})
	add("java/util/Comparator", "comparingLong", "(Ljava/util/function/ToLongFunction;)Ljava/util/Comparator;",
		&Intrinsic{Sym: "jc_comparator_comparing_long", Ret: "i64", Params: []string{"i64"}, Requires: cmpReq})
	add("java/util/Comparator", "thenComparingLong", "(Ljava/util/function/ToLongFunction;)Ljava/util/Comparator;",
		&Intrinsic{Sym: "jc_comparator_then_comparing_long", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: cmpReq})
	decl("jc_comparator_comparing_double", "i64", "i64")
	decl("jc_comparator_then_comparing_double", "i64", "i64", "i64")
	decl("jc_comparator_comparing_long", "i64", "i64")
	decl("jc_comparator_then_comparing_long", "i64", "i64", "i64")

	// java.time additions.
	timeReq := []string{"java/time/Duration", "java/time/ZonedDateTime", "java/util/TimeZone"}
	add("java/time/Duration", "toNanos", "()J",
		&Intrinsic{Sym: "jc_duration_toNanos", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: timeReq})
	add("java/time/Duration", "between", "(Ljava/time/temporal/Temporal;Ljava/time/temporal/Temporal;)Ljava/time/Duration;",
		&Intrinsic{Sym: "jc_duration_between", Ret: "i64", Params: []string{"i64", "i64"}, Requires: append(append([]string{}, timeReq...), "java/time/Instant", "java/time/temporal/Temporal", "java/lang/ArithmeticException")})
	add("java/time/ZonedDateTime", "now", "()Ljava/time/ZonedDateTime;",
		&Intrinsic{Sym: "jc_zoned_now", Ret: "i64", Params: []string{"i64"}, Extra: []string{"i64 0"}, Requires: timeReq})
	add("java/time/ZonedDateTime", "now", "(Ljava/time/ZoneId;)Ljava/time/ZonedDateTime;",
		&Intrinsic{Sym: "jc_zoned_now", Ret: "i64", Params: []string{"i64"}, Requires: timeReq})
	decl("jc_duration_toNanos", "i64", "i64")
	decl("jc_duration_between", "i64", "i64", "i64")
	decl("jc_zoned_now", "i64", "i64")

	// Helper runtime bodies.
	for _, spec := range java21HelperSpecs {
		if spec.runtime != "" {
			ret := spec.ret
			decl(spec.runtime, ret, "i64", "i64")
		}
	}
	decl("jc_function_andThen", "i64", "i64", "i64")
	decl("jc_function_compose", "i64", "i64", "i64")
	decl("jc_unary_identity", "i64")
	decl("jc_consumer_andThen", "i64", "i64", "i64")
	decl("jc_predicate_and", "i64", "i64", "i64")
	decl("jc_predicate_or", "i64", "i64", "i64")
	decl("jc_predicate_negate", "i64", "i64")
	decl("jc_predicate_not", "i64", "i64")
	decl("jc_predicate_isEqual", "i64", "i64")
	decl("jc_objects_requireNonNullElse", "i64", "i64", "i64")
	decl("jc_objects_requireNonNullElseGet", "i64", "i64", "i64")
	decl("jc_optional_stream", "i64", "i64")

	// HexFormat.
	hx := func(name, desc, sym, ret string, params []string, instance bool) {
		in := &Intrinsic{Sym: sym, Ret: ret, Params: params, Instance: instance}
		add("java/util/HexFormat", name, desc, in)
	}
	hx("of", "()Ljava/util/HexFormat;", "jc_hex_of", "i64", nil, false)
	hx("ofDelimiter", "(Ljava/lang/String;)Ljava/util/HexFormat;", "jc_hex_ofDelimiter", "i64", []string{"i64"}, false)
	hx("withDelimiter", "(Ljava/lang/String;)Ljava/util/HexFormat;", "jc_hex_withDelimiter", "i64", []string{"i64", "i64"}, true)
	hx("withPrefix", "(Ljava/lang/String;)Ljava/util/HexFormat;", "jc_hex_withPrefix", "i64", []string{"i64", "i64"}, true)
	hx("withSuffix", "(Ljava/lang/String;)Ljava/util/HexFormat;", "jc_hex_withSuffix", "i64", []string{"i64", "i64"}, true)
	hx("withUpperCase", "()Ljava/util/HexFormat;", "jc_hex_withUpperCase", "i64", []string{"i64"}, true)
	hx("withLowerCase", "()Ljava/util/HexFormat;", "jc_hex_withLowerCase", "i64", []string{"i64"}, true)
	hx("delimiter", "()Ljava/lang/String;", "jc_hex_delimiter", "i64", []string{"i64"}, true)
	hx("prefix", "()Ljava/lang/String;", "jc_hex_prefix", "i64", []string{"i64"}, true)
	hx("suffix", "()Ljava/lang/String;", "jc_hex_suffix", "i64", []string{"i64"}, true)
	hx("isUpperCase", "()Z", "jc_hex_isUpperCase", "i32", []string{"i64"}, true)
	hx("formatHex", "([B)Ljava/lang/String;", "jc_hex_formatHex", "i64", []string{"i64", "i64"}, true)
	hx("formatHex", "([BII)Ljava/lang/String;", "jc_hex_formatHex_range", "i64", []string{"i64", "i64", "i32", "i32"}, true)
	hx("parseHex", "(Ljava/lang/CharSequence;)[B", "jc_hex_parseHex", "i64", []string{"i64", "i64"}, true)
	hx("parseHex", "(Ljava/lang/CharSequence;II)[B", "jc_hex_parseHex_range", "i64", []string{"i64", "i64", "i32", "i32"}, true)
	hx("parseHex", "([CII)[B", "jc_hex_parseHex_chars", "i64", []string{"i64", "i64", "i32", "i32"}, true)
	hx("toLowHexDigit", "(I)C", "jc_hex_toLowHexDigit", "i32", []string{"i64", "i32"}, true)
	hx("toHighHexDigit", "(I)C", "jc_hex_toHighHexDigit", "i32", []string{"i64", "i32"}, true)
	for _, spec := range []struct {
		name, desc, sym, ret string
		params               []string
		inst                 bool
	}{
		{"toHexDigits", "(B)Ljava/lang/String;", "jc_hex_toHexDigits_byte", "i64", []string{"i64", "i32"}, true},
		{"toHexDigits", "(C)Ljava/lang/String;", "jc_hex_toHexDigits_char", "i64", []string{"i64", "i32"}, true},
		{"toHexDigits", "(S)Ljava/lang/String;", "jc_hex_toHexDigits_short", "i64", []string{"i64", "i32"}, true},
		{"toHexDigits", "(I)Ljava/lang/String;", "jc_hex_toHexDigits_int", "i64", []string{"i64", "i32"}, true},
		{"toHexDigits", "(J)Ljava/lang/String;", "jc_hex_toHexDigits_long", "i64", []string{"i64", "i64"}, true},
		{"toHexDigits", "(JI)Ljava/lang/String;", "jc_hex_toHexDigits_long_digits", "i64", []string{"i64", "i64", "i32"}, true},
		{"isHexDigit", "(I)Z", "jc_hex_isHexDigit", "i32", []string{"i32"}, false},
		{"fromHexDigit", "(I)I", "jc_hex_fromHexDigit", "i32", []string{"i32"}, false},
		{"fromHexDigits", "(Ljava/lang/CharSequence;)I", "jc_hex_fromHexDigits", "i32", []string{"i64"}, false},
		{"fromHexDigits", "(Ljava/lang/CharSequence;II)I", "jc_hex_fromHexDigits_range", "i32", []string{"i64", "i32", "i32"}, false},
		{"fromHexDigitsToLong", "(Ljava/lang/CharSequence;)J", "jc_hex_fromHexDigitsToLong", "i64", []string{"i64"}, false},
		{"fromHexDigitsToLong", "(Ljava/lang/CharSequence;II)J", "jc_hex_fromHexDigitsToLong_range", "i64", []string{"i64", "i32", "i32"}, false},
		{"equals", "(Ljava/lang/Object;)Z", "jc_hex_equals", "i32", []string{"i64", "i64"}, true},
		{"hashCode", "()I", "jc_hex_hashCode", "i32", []string{"i64"}, true},
		{"toString", "()Ljava/lang/String;", "jc_hex_toString", "i64", []string{"i64"}, true},
	} {
		hx(spec.name, spec.desc, spec.sym, spec.ret, spec.params, spec.inst)
	}
	for _, d := range []struct {
		name, ret string
		params    []string
	}{
		{"jc_hex_of", "i64", nil}, {"jc_hex_ofDelimiter", "i64", []string{"i64"}},
		{"jc_hex_withDelimiter", "i64", []string{"i64", "i64"}}, {"jc_hex_withPrefix", "i64", []string{"i64", "i64"}},
		{"jc_hex_withSuffix", "i64", []string{"i64", "i64"}}, {"jc_hex_withUpperCase", "i64", []string{"i64"}},
		{"jc_hex_withLowerCase", "i64", []string{"i64"}}, {"jc_hex_delimiter", "i64", []string{"i64"}},
		{"jc_hex_prefix", "i64", []string{"i64"}}, {"jc_hex_suffix", "i64", []string{"i64"}},
		{"jc_hex_isUpperCase", "i32", []string{"i64"}}, {"jc_hex_formatHex", "i64", []string{"i64", "i64"}},
		{"jc_hex_formatHex_range", "i64", []string{"i64", "i64", "i32", "i32"}},
		{"jc_hex_parseHex", "i64", []string{"i64", "i64"}}, {"jc_hex_parseHex_range", "i64", []string{"i64", "i64", "i32", "i32"}},
		{"jc_hex_parseHex_chars", "i64", []string{"i64", "i64", "i32", "i32"}},
		{"jc_hex_toLowHexDigit", "i32", []string{"i64", "i32"}}, {"jc_hex_toHighHexDigit", "i32", []string{"i64", "i32"}},
		{"jc_hex_toHexDigits_byte", "i64", []string{"i64", "i32"}}, {"jc_hex_toHexDigits_char", "i64", []string{"i64", "i32"}},
		{"jc_hex_toHexDigits_short", "i64", []string{"i64", "i32"}}, {"jc_hex_toHexDigits_int", "i64", []string{"i64", "i32"}},
		{"jc_hex_toHexDigits_long", "i64", []string{"i64", "i64"}}, {"jc_hex_toHexDigits_long_digits", "i64", []string{"i64", "i64", "i32"}},
		{"jc_hex_isHexDigit", "i32", []string{"i32"}}, {"jc_hex_fromHexDigit", "i32", []string{"i32"}},
		{"jc_hex_fromHexDigits", "i32", []string{"i64"}}, {"jc_hex_fromHexDigits_range", "i32", []string{"i64", "i32", "i32"}},
		{"jc_hex_fromHexDigitsToLong", "i64", []string{"i64"}}, {"jc_hex_fromHexDigitsToLong_range", "i64", []string{"i64", "i32", "i32"}},
		{"jc_hex_equals", "i32", []string{"i64", "i64"}}, {"jc_hex_hashCode", "i32", []string{"i64"}}, {"jc_hex_toString", "i64", []string{"i64"}},
	} {
		decl(d.name, d.ret, d.params...)
	}

	// StackWalker additions.
	add("java/lang/StackWalker", "getInstance", "(Ljava/lang/StackWalker$Option;)Ljava/lang/StackWalker;",
		&Intrinsic{Sym: "jc_stackwalker_getInstance_opts", Ret: "i64", Params: []string{"i64", "i32"}, Extra: []string{"i32 0"}, Requires: []string{"java/lang/StackWalker", "java/lang/StackWalker$Option"}})
	add("java/lang/StackWalker", "getInstance", "(Ljava/util/Set;)Ljava/lang/StackWalker;",
		&Intrinsic{Sym: "jc_stackwalker_getInstance_opts", Ret: "i64", Params: []string{"i64", "i32"}, Extra: []string{"i32 0"}, Requires: []string{"java/lang/StackWalker", "java/util/Set"}})
	add("java/lang/StackWalker", "getInstance", "(Ljava/util/Set;I)Ljava/lang/StackWalker;",
		&Intrinsic{Sym: "jc_stackwalker_getInstance_opts", Ret: "i64", Params: []string{"i64", "i32"}, Requires: []string{"java/lang/StackWalker", "java/util/Set"}})
	add("java/lang/StackWalker", "forEach", "(Ljava/util/function/Consumer;)V",
		&Intrinsic{Sym: "jc_stackwalker_foreach", Ret: "void", Params: []string{"i64", "i64"}, Instance: true,
			Requires: []string{"java/lang/StackWalker", "java/util/function/Consumer", "jc/StackFrameImpl", "[Ljava/lang/Object;", "java/lang/StackTraceElement"}})
	add("java/lang/StackWalker", "getCallerClass", "()Ljava/lang/Class;",
		&Intrinsic{Sym: "jc_stackwalker_getCallerClass", Ret: "i64", Params: []string{"i64"}, Instance: true,
			Requires: []string{"java/lang/StackWalker", "java/lang/IllegalCallerException"}})
	decl("jc_stackwalker_option_const", "i64", "i32")
	decl("jc_stackwalker_getCallerClass", "i64", "i64")
	decl("jc_stackwalker_foreach", "void", "i64", "i64")
	decl("jc_stackwalker_getInstance_opts", "i64", "i64", "i32")
	decl("jc_stackframe_getLineNumber", "i32", "i64")
	decl("jc_stackframe_getMethodName", "i64", "i64")
	decl("jc_stackframe_getFileName", "i64", "i64")
	decl("jc_stackframe_isNativeMethod", "i32", "i64")
	decl("jc_stackframe_getByteCodeIndex", "i32", "i64")
	decl("jc_stackframe_getClassName", "i64", "i64")
	decl("jc_stackframe_getDeclaringClass", "i64", "i64")
	decl("jc_stackframe_toStackTraceElement", "i64", "i64")
	for _, m := range []struct{ name, desc, sym, ret string }{
		{"getDeclaringClass", "()Ljava/lang/Class;", "jc_stackframe_getDeclaringClass", "i64"},
		{"getMethodName", "()Ljava/lang/String;", "jc_stackframe_getMethodName", "i64"},
		{"getFileName", "()Ljava/lang/String;", "jc_stackframe_getFileName", "i64"},
		{"getLineNumber", "()I", "jc_stackframe_getLineNumber", "i32"},
		{"getByteCodeIndex", "()I", "jc_stackframe_getByteCodeIndex", "i32"},
		{"getClassName", "()Ljava/lang/String;", "jc_stackframe_getClassName", "i64"},
		{"isNativeMethod", "()Z", "jc_stackframe_isNativeMethod", "i32"},
		{"toStackTraceElement", "()Ljava/lang/StackTraceElement;", "jc_stackframe_toStackTraceElement", "i64"},
	} {
		req := []string{"java/lang/StackWalker$StackFrame"}
		if m.name == "toStackTraceElement" {
			req = append(req, "java/lang/StackTraceElement")
		}
		add("java/lang/StackWalker$StackFrame", m.name, m.desc,
			&Intrinsic{Sym: m.sym, Ret: m.ret, Params: []string{"i64"}, Instance: true, Requires: req})
	}

	// StampedLock.
	sl := func(name, desc, sym, ret string, params ...string) {
		add("java/util/concurrent/locks/StampedLock", name, desc,
			&Intrinsic{Sym: sym, Ret: ret, Params: append([]string{"i64"}, params...), Instance: true})
	}
	add("java/util/concurrent/locks/StampedLock", "<init>", "()V",
		&Intrinsic{Sym: "jc_stampedlock_init", Ret: "void", Params: []string{"i64"}, Instance: true})
	sl("readLock", "()J", "jc_stampedlock_readLock", "i64")
	sl("writeLock", "()J", "jc_stampedlock_writeLock", "i64")
	sl("readLockInterruptibly", "()J", "jc_stampedlock_readLock", "i64")
	sl("writeLockInterruptibly", "()J", "jc_stampedlock_writeLock", "i64")
	sl("tryReadLock", "()J", "jc_stampedlock_tryReadLock", "i64")
	sl("tryWriteLock", "()J", "jc_stampedlock_tryWriteLock", "i64")
	sl("tryReadLock", "(JLjava/util/concurrent/TimeUnit;)J", "jc_stampedlock_tryReadLock_timeout", "i64", "i64", "i64")
	sl("tryWriteLock", "(JLjava/util/concurrent/TimeUnit;)J", "jc_stampedlock_tryWriteLock_timeout", "i64", "i64", "i64")
	sl("tryOptimisticRead", "()J", "jc_stampedlock_tryOptimisticRead", "i64")
	sl("validate", "(J)Z", "jc_stampedlock_validate", "i32", "i64")
	sl("unlockRead", "(J)V", "jc_stampedlock_unlockRead", "void", "i64")
	sl("unlockWrite", "(J)V", "jc_stampedlock_unlockWrite", "void", "i64")
	sl("unlock", "(J)V", "jc_stampedlock_unlock", "void", "i64")
	sl("isWriteLocked", "()Z", "jc_stampedlock_isWriteLocked", "i32")
	sl("isReadLocked", "()Z", "jc_stampedlock_isReadLocked", "i32")
	sl("getReadLockCount", "()I", "jc_stampedlock_getReadLockCount", "i32")
	sl("convertToReadLock", "(J)J", "jc_stampedlock_convertToReadLock", "i64", "i64")
	sl("convertToWriteLock", "(J)J", "jc_stampedlock_convertToWriteLock", "i64", "i64")
	sl("convertToOptimisticRead", "(J)J", "jc_stampedlock_convertToOptimisticRead", "i64", "i64")
	sl("tryConvertToReadLock", "(J)J", "jc_stampedlock_convertToReadLock", "i64", "i64")
	sl("tryConvertToWriteLock", "(J)J", "jc_stampedlock_convertToWriteLock", "i64", "i64")
	sl("tryConvertToOptimisticRead", "(J)J", "jc_stampedlock_convertToOptimisticRead", "i64", "i64")
	sl("tryUnlockWrite", "()Z", "jc_stampedlock_tryUnlockWrite", "i32")
	sl("tryUnlockRead", "()Z", "jc_stampedlock_tryUnlockRead", "i32")
	sl("toString", "()Ljava/lang/String;", "jc_stampedlock_toString", "i64")
	add("java/util/concurrent/locks/StampedLock", "isWriteLockStamp", "(J)Z",
		&Intrinsic{Sym: "jc_stampedlock_isWriteLockStamp", Ret: "i32", Params: []string{"i64"}})
	add("java/util/concurrent/locks/StampedLock", "isReadLockStamp", "(J)Z",
		&Intrinsic{Sym: "jc_stampedlock_isReadLockStamp", Ret: "i32", Params: []string{"i64"}})
	add("java/util/concurrent/locks/StampedLock", "isLockStamp", "(J)Z",
		&Intrinsic{Sym: "jc_stampedlock_isLockStamp", Ret: "i32", Params: []string{"i64"}})
	add("java/util/concurrent/locks/StampedLock", "isOptimisticReadStamp", "(J)Z",
		&Intrinsic{Sym: "jc_stampedlock_isOptimisticReadStamp", Ret: "i32", Params: []string{"i64"}})
	add("java/util/concurrent/locks/StampedLock", "asReadLock", "()Ljava/util/concurrent/locks/Lock;",
		&Intrinsic{Sym: "jc_stampedlock_asReadLock", Ret: "i64", Params: []string{"i64"}, Instance: true,
			Requires: []string{"java/util/concurrent/locks/Lock", "jc/StampedLockReadLock"}})
	add("java/util/concurrent/locks/StampedLock", "asWriteLock", "()Ljava/util/concurrent/locks/Lock;",
		&Intrinsic{Sym: "jc_stampedlock_asWriteLock", Ret: "i64", Params: []string{"i64"}, Instance: true,
			Requires: []string{"java/util/concurrent/locks/Lock", "jc/StampedLockWriteLock"}})
	add("java/util/concurrent/locks/StampedLock", "asReadWriteLock", "()Ljava/util/concurrent/locks/ReadWriteLock;",
		&Intrinsic{Sym: "jc_stampedlock_asReadWriteLock", Ret: "i64", Params: []string{"i64"}, Instance: true,
			Requires: []string{"java/util/concurrent/locks/ReadWriteLock", "java/util/concurrent/locks/Lock",
				"jc/StampedLockReadWriteLock", "jc/StampedLockReadLock", "jc/StampedLockWriteLock"}})
	for _, d := range []struct {
		name, ret string
		params    []string
	}{
		{"jc_stampedlock_init", "void", []string{"i64"}},
		{"jc_stampedlock_readLock", "i64", []string{"i64"}},
		{"jc_stampedlock_writeLock", "i64", []string{"i64"}},
		{"jc_stampedlock_tryReadLock", "i64", []string{"i64"}},
		{"jc_stampedlock_tryWriteLock", "i64", []string{"i64"}},
		{"jc_stampedlock_tryReadLock_timeout", "i64", []string{"i64", "i64", "i64"}},
		{"jc_stampedlock_tryWriteLock_timeout", "i64", []string{"i64", "i64", "i64"}},
		{"jc_stampedlock_tryOptimisticRead", "i64", []string{"i64"}},
		{"jc_stampedlock_validate", "i32", []string{"i64", "i64"}},
		{"jc_stampedlock_unlockRead", "void", []string{"i64", "i64"}},
		{"jc_stampedlock_unlockWrite", "void", []string{"i64", "i64"}},
		{"jc_stampedlock_unlock", "void", []string{"i64", "i64"}},
		{"jc_stampedlock_isWriteLocked", "i32", []string{"i64"}},
		{"jc_stampedlock_isReadLocked", "i32", []string{"i64"}},
		{"jc_stampedlock_getReadLockCount", "i32", []string{"i64"}},
		{"jc_stampedlock_convertToReadLock", "i64", []string{"i64", "i64"}},
		{"jc_stampedlock_convertToWriteLock", "i64", []string{"i64", "i64"}},
		{"jc_stampedlock_convertToOptimisticRead", "i64", []string{"i64", "i64"}},
		{"jc_stampedlock_tryUnlockWrite", "i32", []string{"i64"}},
		{"jc_stampedlock_tryUnlockRead", "i32", []string{"i64"}},
		{"jc_stampedlock_isWriteLockStamp", "i32", []string{"i64"}},
		{"jc_stampedlock_isReadLockStamp", "i32", []string{"i64"}},
		{"jc_stampedlock_isLockStamp", "i32", []string{"i64"}},
		{"jc_stampedlock_isOptimisticReadStamp", "i32", []string{"i64"}},
		{"jc_stampedlock_toString", "i64", []string{"i64"}},
		{"jc_stampedlock_asReadLock", "i64", []string{"i64"}},
		{"jc_stampedlock_asWriteLock", "i64", []string{"i64"}},
		{"jc_stampedlock_asReadWriteLock", "i64", []string{"i64"}},
	} {
		decl(d.name, d.ret, d.params...)
	}

	// Sequenced collections runtime helpers.
	seqMap := func(name, desc, sym, ret string, params ...string) {
		add("java/util/SequencedMap", name, desc,
			&Intrinsic{Sym: sym, Ret: ret, Params: append([]string{"i64"}, params...), Instance: true, Requires: []string{"java/util/SequencedMap", "java/util/Map"}})
	}
	seqMap("put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_map_put", "i64", "i64", "i64")
	seqMap("get", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_map_get", "i64", "i64")
	seqMap("remove", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_map_remove", "i64", "i64")
	seqMap("containsKey", "(Ljava/lang/Object;)Z", "jc_map_contains", "i32", "i64")
	seqMap("containsValue", "(Ljava/lang/Object;)Z", "jc_map_contains", "i32", "i64")
	seqMap("computeIfAbsent", "(Ljava/lang/Object;Ljava/util/function/Function;)Ljava/lang/Object;", "jc_map_computeIfAbsent", "i64", "i64", "i64")
	seqMap("values", "()Ljava/util/Collection;", "jc_map_values", "i64")
	seqMap("keySet", "()Ljava/util/Set;", "jc_map_keySet", "i64")
	seqMap("entrySet", "()Ljava/util/Set;", "jc_map_entrySet", "i64")
	seqMap("size", "()I", "jc_map_size", "i32")
	seqMap("isEmpty", "()Z", "jc_map_isEmpty", "i32")
	seqMap("clear", "()V", "jc_map_clear", "void")
	seqMap("firstEntry", "()Ljava/util/Map$Entry;", "jc_sequenced_map_firstEntry", "i64")
	seqMap("lastEntry", "()Ljava/util/Map$Entry;", "jc_sequenced_map_lastEntry", "i64")
	seqMap("pollFirstEntry", "()Ljava/util/Map$Entry;", "jc_sequenced_map_pollFirstEntry", "i64")
	seqMap("pollLastEntry", "()Ljava/util/Map$Entry;", "jc_sequenced_map_pollLastEntry", "i64")
	seqMap("putFirst", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_sequenced_map_putFirst", "i64", "i64", "i64")
	seqMap("putLast", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_sequenced_map_putLast", "i64", "i64", "i64")
	seqMap("reversed", "()Ljava/util/SequencedMap;", "jc_sequenced_self", "i64")
	seqMap("sequencedKeySet", "()Ljava/util/SequencedSet;", "jc_map_keySet", "i64")
	seqMap("sequencedValues", "()Ljava/util/SequencedCollection;", "jc_map_values", "i64")
	seqMap("sequencedEntrySet", "()Ljava/util/SequencedSet;", "jc_map_entrySet", "i64")
	decl("jc_sequenced_map_firstEntry", "i64", "i64")
	decl("jc_sequenced_map_lastEntry", "i64", "i64")
	decl("jc_sequenced_map_pollFirstEntry", "i64", "i64")
	decl("jc_sequenced_map_pollLastEntry", "i64", "i64")
	decl("jc_sequenced_map_putFirst", "i64", "i64", "i64", "i64")
	decl("jc_sequenced_map_putLast", "i64", "i64", "i64", "i64")
	decl("jc_sequenced_self", "i64", "i64")
	decl("jc_sequenced_coll_first", "i64", "i64")
	decl("jc_sequenced_coll_last", "i64", "i64")
	decl("jc_sequenced_coll_removeFirst", "i64", "i64")
	decl("jc_sequenced_coll_removeLast", "i64", "i64")

	seqColl := func(owner string) {
		for _, m := range []struct{ name, desc, sym, ret string }{
			{"getFirst", "()Ljava/lang/Object;", "jc_sequenced_coll_first", "i64"},
			{"getLast", "()Ljava/lang/Object;", "jc_sequenced_coll_last", "i64"},
			{"removeFirst", "()Ljava/lang/Object;", "jc_sequenced_coll_removeFirst", "i64"},
			{"removeLast", "()Ljava/lang/Object;", "jc_sequenced_coll_removeLast", "i64"},
			{"reversed", "()Ljava/util/SequencedCollection;", "jc_sequenced_self", "i64"},
		} {
			add(owner, m.name, m.desc, &Intrinsic{Sym: m.sym, Ret: m.ret, Params: []string{"i64"}, Instance: true})
		}
	}
	seqColl("java/util/SequencedCollection")
	seqColl("java/util/SequencedSet")
	for _, owner := range []string{"java/util/List", "java/util/ArrayList", "java/util/LinkedList", "java/util/Deque", "java/util/ArrayDeque", "java/util/Vector"} {
		seqColl(owner)
	}
	for _, owner := range []string{"java/util/LinkedHashMap", "java/util/TreeMap"} {
		for _, m := range []struct {
			name, desc, sym, ret string
			params               []string
		}{
			{"firstEntry", "()Ljava/util/Map$Entry;", "jc_sequenced_map_firstEntry", "i64", []string{"i64"}},
			{"lastEntry", "()Ljava/util/Map$Entry;", "jc_sequenced_map_lastEntry", "i64", []string{"i64"}},
			{"pollFirstEntry", "()Ljava/util/Map$Entry;", "jc_sequenced_map_pollFirstEntry", "i64", []string{"i64"}},
			{"pollLastEntry", "()Ljava/util/Map$Entry;", "jc_sequenced_map_pollLastEntry", "i64", []string{"i64"}},
			{"putFirst", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_sequenced_map_putFirst", "i64", []string{"i64", "i64", "i64"}},
			{"putLast", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_sequenced_map_putLast", "i64", []string{"i64", "i64", "i64"}},
			{"reversed", "()Ljava/util/SequencedMap;", "jc_sequenced_self", "i64", []string{"i64"}},
		} {
			add(owner, m.name, m.desc, &Intrinsic{Sym: m.sym, Ret: m.ret, Params: m.params, Instance: true})
		}
	}
	for _, owner := range []string{"java/util/LinkedHashSet", "java/util/TreeSet"} {
		seqColl(owner)
	}
	// Collections sequenced wrappers.
	for _, m := range []struct{ name, desc, sym, req string }{
		{"unmodifiableSequencedSet", "(Ljava/util/SequencedSet;)Ljava/util/SequencedSet;", "jc_collections_unmodifiable_set", "java/util/Collections$UnmodifiableSet"},
		{"unmodifiableSequencedMap", "(Ljava/util/SequencedMap;)Ljava/util/SequencedMap;", "jc_collections_unmodifiable_map", "java/util/Collections$UnmodifiableMap"},
		{"unmodifiableSequencedCollection", "(Ljava/util/SequencedCollection;)Ljava/util/SequencedCollection;", "jc_collections_unmodifiable_list", "java/util/Collections$UnmodifiableList"},
	} {
		add("java/util/Collections", m.name, m.desc,
			&Intrinsic{Sym: m.sym, Ret: "i64", Params: []string{"i64"}, Requires: []string{m.req, "java/util/SequencedCollection"}})
	}
	// New sequenced self helper is used above.
	_ = fmt.Sprint
}
