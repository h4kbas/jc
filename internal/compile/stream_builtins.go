package compile

import "strings"

// Stream, primitive stream, spliterator and collector runtime surfaces.

func init() {
	// Runtime layouts for the extended stream surface.
	for name, def := range map[string]builtinDef{
		"java/util/stream/Stream":                              {Name: "java/util/stream/Stream", Super: "java/lang/Object", Size: 16},
		"java/util/stream/IntStream":                           {Name: "java/util/stream/IntStream", Super: "java/lang/Object", Size: 16},
		"java/util/stream/LongStream":                          {Name: "java/util/stream/LongStream", Super: "java/lang/Object", Size: 16},
		"java/util/stream/DoubleStream":                        {Name: "java/util/stream/DoubleStream", Super: "java/lang/Object", Size: 16},
		"java/util/stream/BaseStream":                          {Name: "java/util/stream/BaseStream", Super: "java/lang/Object", Size: 16, IsIface: true},
		"java/util/stream/Collector":                           {Name: "java/util/stream/Collector", Super: "java/lang/Object", Size: 16},
		"java/util/stream/Collectors":                          {Name: "java/util/stream/Collectors", Super: "java/lang/Object", Size: 8},
		"java/util/stream/StreamSupport":                       {Name: "java/util/stream/StreamSupport", Super: "java/lang/Object", Size: 8},
		"java/util/stream/Stream$Builder":                      {Name: "java/util/stream/Stream$Builder", Super: "java/lang/Object", IsIface: true, Size: 16},
		"java/util/stream/IntStream$Builder":                   {Name: "java/util/stream/IntStream$Builder", Super: "java/lang/Object", IsIface: true, Size: 16},
		"java/util/stream/LongStream$Builder":                  {Name: "java/util/stream/LongStream$Builder", Super: "java/lang/Object", IsIface: true, Size: 16},
		"java/util/stream/DoubleStream$Builder":                {Name: "java/util/stream/DoubleStream$Builder", Super: "java/lang/Object", IsIface: true, Size: 16},
		"java/util/stream/Collector$Characteristics":           {Name: "java/util/stream/Collector$Characteristics", Super: "java/lang/Enum", Size: 24},
		"java/util/stream/IntStream$IntMapMultiConsumer":       {Name: "java/util/stream/IntStream$IntMapMultiConsumer", Super: "java/lang/Object", IsIface: true, Size: 16},
		"java/util/stream/LongStream$LongMapMultiConsumer":     {Name: "java/util/stream/LongStream$LongMapMultiConsumer", Super: "java/lang/Object", IsIface: true, Size: 16},
		"java/util/stream/DoubleStream$DoubleMapMultiConsumer": {Name: "java/util/stream/DoubleStream$DoubleMapMultiConsumer", Super: "java/lang/Object", IsIface: true, Size: 16},
		"jc/MapMultiSink":                                      {Name: "jc/MapMultiSink", Super: "java/lang/Object", Size: 16},
		"java/util/IntSummaryStatistics":                       {Name: "java/util/IntSummaryStatistics", Super: "java/lang/Object", Size: 16},
		"java/util/LongSummaryStatistics":                      {Name: "java/util/LongSummaryStatistics", Super: "java/lang/Object", Size: 16},
		"java/util/DoubleSummaryStatistics":                    {Name: "java/util/DoubleSummaryStatistics", Super: "java/lang/Object", Size: 16},
		"java/util/OptionalInt":                                {Name: "java/util/OptionalInt", Super: "java/lang/Object", Size: 24},
		"java/util/OptionalLong":                               {Name: "java/util/OptionalLong", Super: "java/lang/Object", Size: 24},
		"java/util/OptionalDouble":                             {Name: "java/util/OptionalDouble", Super: "java/lang/Object", Size: 24},
		"java/util/Spliterators":                               {Name: "java/util/Spliterators", Super: "java/lang/Object", Size: 8},
		"java/util/Spliterators$AbstractSpliterator":           {Name: "java/util/Spliterators$AbstractSpliterator", Super: "java/lang/Object", Size: 32},
		"java/util/PrimitiveIterator":                          {Name: "java/util/PrimitiveIterator", Super: "java/lang/Object", IsIface: true, Size: 16},
		"java/util/PrimitiveIterator$OfInt":                    {Name: "java/util/PrimitiveIterator$OfInt", Super: "java/util/PrimitiveIterator", IsIface: true, Size: 16},
		"java/util/PrimitiveIterator$OfLong":                   {Name: "java/util/PrimitiveIterator$OfLong", Super: "java/util/PrimitiveIterator", IsIface: true, Size: 16},
		"java/util/PrimitiveIterator$OfDouble":                 {Name: "java/util/PrimitiveIterator$OfDouble", Super: "java/util/PrimitiveIterator", IsIface: true, Size: 16},
		"jc/SpliteratorImpl":                                   {Name: "jc/SpliteratorImpl", Super: "java/lang/Object", Size: 16},
		"jc/SpliteratorSink":                                   {Name: "jc/SpliteratorSink", Super: "java/lang/Object", Size: 16},
		"jc/SpliteratorIterator":                               {Name: "jc/SpliteratorIterator", Super: "java/lang/Object", Size: 24},
		"jc/StreamBuilderImpl":                                 {Name: "jc/StreamBuilderImpl", Super: "java/lang/Object", Size: 16},
	} {
		builtinDefs[name] = def
	}

	for name, def := range map[string]builtinDef{
		"java/util/Spliterator": {Name: "java/util/Spliterator", Super: "java/lang/Object", IsIface: true, Size: 16,
			Methods: [][2]string{
				{"tryAdvance", "(Ljava/util/function/Consumer;)Z"},
				{"forEachRemaining", "(Ljava/util/function/Consumer;)V"},
				{"trySplit", "()Ljava/util/Spliterator;"},
				{"estimateSize", "()J"},
				{"getExactSizeIfKnown", "()J"},
				{"characteristics", "()I"},
				{"hasCharacteristics", "(I)Z"},
				{"getComparator", "()Ljava/util/Comparator;"},
			}},
		"java/util/Spliterator$OfPrimitive": {Name: "java/util/Spliterator$OfPrimitive", Super: "java/util/Spliterator", IsIface: true, Size: 16,
			Methods: [][2]string{
				{"trySplit", "()Ljava/util/Spliterator$OfPrimitive;"},
				{"forEachRemaining", "(Ljava/lang/Object;)V"},
			}},
		"java/util/Spliterator$OfInt": {Name: "java/util/Spliterator$OfInt", Super: "java/util/Spliterator$OfPrimitive", IsIface: true, Size: 16,
			Methods: [][2]string{
				{"tryAdvance", "(Ljava/util/function/IntConsumer;)Z"},
				{"forEachRemaining", "(Ljava/util/function/IntConsumer;)V"},
				{"trySplit", "()Ljava/util/Spliterator$OfInt;"},
				{"tryAdvance", "(Ljava/util/function/Consumer;)Z"},
				{"forEachRemaining", "(Ljava/util/function/Consumer;)V"},
			}},
		"java/util/Spliterator$OfLong": {Name: "java/util/Spliterator$OfLong", Super: "java/util/Spliterator$OfPrimitive", IsIface: true, Size: 16,
			Methods: [][2]string{
				{"tryAdvance", "(Ljava/util/function/LongConsumer;)Z"},
				{"forEachRemaining", "(Ljava/util/function/LongConsumer;)V"},
				{"trySplit", "()Ljava/util/Spliterator$OfLong;"},
				{"tryAdvance", "(Ljava/util/function/Consumer;)Z"},
				{"forEachRemaining", "(Ljava/util/function/Consumer;)V"},
			}},
		"java/util/Spliterator$OfDouble": {Name: "java/util/Spliterator$OfDouble", Super: "java/util/Spliterator$OfPrimitive", IsIface: true, Size: 16,
			Methods: [][2]string{
				{"tryAdvance", "(Ljava/util/function/DoubleConsumer;)Z"},
				{"forEachRemaining", "(Ljava/util/function/DoubleConsumer;)V"},
				{"trySplit", "()Ljava/util/Spliterator$OfDouble;"},
				{"tryAdvance", "(Ljava/util/function/Consumer;)Z"},
				{"forEachRemaining", "(Ljava/util/function/Consumer;)V"},
			}},
		"java/util/PrimitiveIterator": {Name: "java/util/PrimitiveIterator", Super: "java/util/Iterator", IsIface: true, Size: 16},
		"java/util/PrimitiveIterator$OfInt": {Name: "java/util/PrimitiveIterator$OfInt", Super: "java/util/PrimitiveIterator", IsIface: true, Size: 16,
			Methods: [][2]string{
				{"nextInt", "()I"}, {"forEachRemaining", "(Ljava/util/function/IntConsumer;)V"},
				{"next", "()Ljava/lang/Object;"}, {"hasNext", "()Z"}, {"remove", "()V"},
			}},
		"java/util/PrimitiveIterator$OfLong": {Name: "java/util/PrimitiveIterator$OfLong", Super: "java/util/PrimitiveIterator", IsIface: true, Size: 16,
			Methods: [][2]string{
				{"nextLong", "()J"}, {"forEachRemaining", "(Ljava/util/function/LongConsumer;)V"},
				{"next", "()Ljava/lang/Object;"}, {"hasNext", "()Z"}, {"remove", "()V"},
			}},
		"java/util/PrimitiveIterator$OfDouble": {Name: "java/util/PrimitiveIterator$OfDouble", Super: "java/util/PrimitiveIterator", IsIface: true, Size: 16,
			Methods: [][2]string{
				{"nextDouble", "()D"}, {"forEachRemaining", "(Ljava/util/function/DoubleConsumer;)V"},
				{"next", "()Ljava/lang/Object;"}, {"hasNext", "()Z"}, {"remove", "()V"},
			}},
		"java/util/stream/Stream$Builder": {Name: "java/util/stream/Stream$Builder", Super: "java/util/function/Consumer", IsIface: true, Size: 16,
			Methods: [][2]string{{"accept", "(Ljava/lang/Object;)V"}, {"add", "(Ljava/lang/Object;)Ljava/util/stream/Stream$Builder;"}, {"build", "()Ljava/util/stream/Stream;"}}},
		"java/util/stream/IntStream$Builder": {Name: "java/util/stream/IntStream$Builder", Super: "java/util/function/IntConsumer", IsIface: true, Size: 16,
			Methods: [][2]string{{"accept", "(I)V"}, {"add", "(I)Ljava/util/stream/IntStream$Builder;"}, {"build", "()Ljava/util/stream/IntStream;"}}},
		"java/util/stream/LongStream$Builder": {Name: "java/util/stream/LongStream$Builder", Super: "java/util/function/LongConsumer", IsIface: true, Size: 16,
			Methods: [][2]string{{"accept", "(J)V"}, {"add", "(J)Ljava/util/stream/LongStream$Builder;"}, {"build", "()Ljava/util/stream/LongStream;"}}},
		"java/util/stream/DoubleStream$Builder": {Name: "java/util/stream/DoubleStream$Builder", Super: "java/util/function/DoubleConsumer", IsIface: true, Size: 16,
			Methods: [][2]string{{"accept", "(D)V"}, {"add", "(D)Ljava/util/stream/DoubleStream$Builder;"}, {"build", "()Ljava/util/stream/DoubleStream;"}}},
		"java/util/function/IntFunction": {Name: "java/util/function/IntFunction", Super: "java/lang/Object", IsIface: true, Size: 16,
			Methods: [][2]string{{"apply", "(I)Ljava/lang/Object;"}}},
		"java/util/function/LongFunction": {Name: "java/util/function/LongFunction", Super: "java/lang/Object", IsIface: true, Size: 16,
			Methods: [][2]string{{"apply", "(J)Ljava/lang/Object;"}}},
		"java/util/function/DoubleFunction": {Name: "java/util/function/DoubleFunction", Super: "java/lang/Object", IsIface: true, Size: 16,
			Methods: [][2]string{{"apply", "(D)Ljava/lang/Object;"}}},
		"java/util/function/LongPredicate": {Name: "java/util/function/LongPredicate", Super: "java/lang/Object", IsIface: true, Size: 16,
			Methods: [][2]string{{"test", "(J)Z"}}},
		"java/util/function/DoublePredicate": {Name: "java/util/function/DoublePredicate", Super: "java/lang/Object", IsIface: true, Size: 16,
			Methods: [][2]string{{"test", "(D)Z"}}},
		"java/util/function/LongConsumer": {Name: "java/util/function/LongConsumer", Super: "java/lang/Object", IsIface: true, Size: 16,
			Methods: [][2]string{{"accept", "(J)V"}}},
		"java/util/function/DoubleConsumer": {Name: "java/util/function/DoubleConsumer", Super: "java/lang/Object", IsIface: true, Size: 16,
			Methods: [][2]string{{"accept", "(D)V"}}},
		"java/util/function/IntSupplier": {Name: "java/util/function/IntSupplier", Super: "java/lang/Object", IsIface: true, Size: 16,
			Methods: [][2]string{{"getAsInt", "()I"}}},
		"java/util/function/LongSupplier": {Name: "java/util/function/LongSupplier", Super: "java/lang/Object", IsIface: true, Size: 16,
			Methods: [][2]string{{"getAsLong", "()J"}}},
		"java/util/function/DoubleSupplier": {Name: "java/util/function/DoubleSupplier", Super: "java/lang/Object", IsIface: true, Size: 16,
			Methods: [][2]string{{"getAsDouble", "()D"}}},
		"java/util/function/IntToLongFunction": {Name: "java/util/function/IntToLongFunction", Super: "java/lang/Object", IsIface: true, Size: 16,
			Methods: [][2]string{{"applyAsLong", "(I)J"}}},
		"java/util/function/IntToDoubleFunction": {Name: "java/util/function/IntToDoubleFunction", Super: "java/lang/Object", IsIface: true, Size: 16,
			Methods: [][2]string{{"applyAsDouble", "(I)D"}}},
		"java/util/function/LongToIntFunction": {Name: "java/util/function/LongToIntFunction", Super: "java/lang/Object", IsIface: true, Size: 16,
			Methods: [][2]string{{"applyAsInt", "(J)I"}}},
		"java/util/function/LongToDoubleFunction": {Name: "java/util/function/LongToDoubleFunction", Super: "java/lang/Object", IsIface: true, Size: 16,
			Methods: [][2]string{{"applyAsDouble", "(J)D"}}},
		"java/util/function/DoubleToIntFunction": {Name: "java/util/function/DoubleToIntFunction", Super: "java/lang/Object", IsIface: true, Size: 16,
			Methods: [][2]string{{"applyAsInt", "(D)I"}}},
		"java/util/function/DoubleToLongFunction": {Name: "java/util/function/DoubleToLongFunction", Super: "java/lang/Object", IsIface: true, Size: 16,
			Methods: [][2]string{{"applyAsLong", "(D)J"}}},
		"java/util/function/ObjIntConsumer": {Name: "java/util/function/ObjIntConsumer", Super: "java/lang/Object", IsIface: true, Size: 16,
			Methods: [][2]string{{"accept", "(Ljava/lang/Object;I)V"}}},
		"java/util/function/ObjLongConsumer": {Name: "java/util/function/ObjLongConsumer", Super: "java/lang/Object", IsIface: true, Size: 16,
			Methods: [][2]string{{"accept", "(Ljava/lang/Object;J)V"}}},
		"java/util/function/ObjDoubleConsumer": {Name: "java/util/function/ObjDoubleConsumer", Super: "java/lang/Object", IsIface: true, Size: 16,
			Methods: [][2]string{{"accept", "(Ljava/lang/Object;D)V"}}},
	} {
		builtinDefs[name] = def
	}

	builtinIfaces["java/util/Spliterators$AbstractSpliterator"] = []string{"java/util/Spliterator"}
	builtinIfaces["java/util/Spliterator$OfPrimitive"] = []string{"java/util/Spliterator"}
	builtinIfaces["java/util/Spliterator$OfInt"] = []string{"java/util/Spliterator$OfPrimitive", "java/util/Spliterator"}
	builtinIfaces["java/util/Spliterator$OfLong"] = []string{"java/util/Spliterator$OfPrimitive", "java/util/Spliterator"}
	builtinIfaces["java/util/Spliterator$OfDouble"] = []string{"java/util/Spliterator$OfPrimitive", "java/util/Spliterator"}
	builtinIfaces["java/util/PrimitiveIterator$OfInt"] = []string{"java/util/Iterator"}
	builtinIfaces["java/util/PrimitiveIterator$OfLong"] = []string{"java/util/Iterator"}
	builtinIfaces["java/util/PrimitiveIterator$OfDouble"] = []string{"java/util/Iterator"}
	builtinIfaces["jc/SpliteratorIterator"] = []string{"java/util/Iterator", "java/util/PrimitiveIterator$OfInt", "java/util/PrimitiveIterator$OfLong", "java/util/PrimitiveIterator$OfDouble"}
	builtinIfaces["jc/SpliteratorImpl"] = []string{"java/util/Spliterator", "java/util/Spliterator$OfInt", "java/util/Spliterator$OfLong", "java/util/Spliterator$OfDouble"}
	builtinIfaces["jc/SpliteratorSink"] = []string{"java/util/function/Consumer", "java/util/function/IntConsumer", "java/util/function/LongConsumer", "java/util/function/DoubleConsumer"}
	builtinIfaces["jc/StreamBuilderImpl"] = []string{"java/util/stream/Stream$Builder", "java/util/stream/IntStream$Builder", "java/util/stream/LongStream$Builder", "java/util/stream/DoubleStream$Builder", "java/util/function/Consumer", "java/util/function/IntConsumer", "java/util/function/LongConsumer", "java/util/function/DoubleConsumer"}
	builtinIfaces["java/util/IntSummaryStatistics"] = []string{"java/util/function/IntConsumer"}
	builtinIfaces["java/util/LongSummaryStatistics"] = []string{"java/util/function/LongConsumer", "java/util/function/IntConsumer"}
	builtinIfaces["java/util/DoubleSummaryStatistics"] = []string{"java/util/function/DoubleConsumer"}
	builtinIfaces["jc/MapMultiSink"] = []string{"java/util/function/Consumer", "java/util/function/IntConsumer", "java/util/function/LongConsumer", "java/util/function/DoubleConsumer"}
	staticKinds["java/util/stream/Collector$Characteristics.CONCURRENT"] = "collector_char_0"
	staticKinds["java/util/stream/Collector$Characteristics.UNORDERED"] = "collector_char_1"
	staticKinds["java/util/stream/Collector$Characteristics.IDENTITY_FINISH"] = "collector_char_2"
}

func addStreamIntrinsics(m map[string]*Intrinsic, add func(owner, name, desc string, in *Intrinsic)) {
	req := []string{
		"java/util/stream/Stream", "java/util/stream/IntStream",
		"java/util/stream/LongStream", "java/util/stream/DoubleStream",
		"java/util/stream/BaseStream", "java/util/stream/Collector",
		"java/util/stream/Collectors", "java/util/stream/StreamSupport",
		"java/util/stream/Stream$Builder", "java/util/stream/IntStream$Builder",
		"java/util/stream/LongStream$Builder", "java/util/stream/DoubleStream$Builder",
		"java/util/stream/Collector$Characteristics",
		"java/util/Spliterator", "java/util/Spliterator$OfInt",
		"java/util/Spliterator$OfLong", "java/util/Spliterator$OfDouble",
		"java/util/Spliterators", "java/util/PrimitiveIterator$OfInt",
		"java/util/PrimitiveIterator$OfLong", "java/util/PrimitiveIterator$OfDouble",
		"java/util/IntSummaryStatistics", "java/util/LongSummaryStatistics",
		"java/util/DoubleSummaryStatistics",
		"java/util/Optional", "java/util/OptionalInt", "java/util/OptionalLong",
		"java/util/OptionalDouble", "java/util/Comparator", "java/util/ArrayList",
		"java/util/List", "java/util/Collection", "java/util/Set", "java/util/HashMap",
		"java/util/LinkedHashMap", "java/util/TreeMap", "java/util/Map",
		"java/util/Iterator", "java/util/function/Function", "java/util/function/Predicate",
		"java/util/function/Consumer", "java/util/function/Supplier",
		"java/util/function/BiConsumer", "java/util/function/BiFunction",
		"java/util/function/BinaryOperator", "java/util/function/UnaryOperator",
		"java/util/function/ToIntFunction", "java/util/function/ToLongFunction",
		"java/util/function/ToDoubleFunction", "java/util/function/IntPredicate",
		"java/util/function/LongPredicate", "java/util/function/DoublePredicate",
		"java/util/function/IntConsumer", "java/util/function/LongConsumer",
		"java/util/function/DoubleConsumer", "java/util/function/IntSupplier",
		"java/util/function/LongSupplier", "java/util/function/DoubleSupplier",
		"java/util/function/IntUnaryOperator", "java/util/function/LongUnaryOperator",
		"java/util/function/DoubleUnaryOperator", "java/util/function/IntBinaryOperator",
		"java/util/function/LongBinaryOperator", "java/util/function/DoubleBinaryOperator",
		"java/util/function/IntFunction", "java/util/function/LongFunction",
		"java/util/function/DoubleFunction", "java/util/function/IntToLongFunction",
		"java/util/function/IntToDoubleFunction", "java/util/function/LongToIntFunction",
		"java/util/function/LongToDoubleFunction", "java/util/function/DoubleToIntFunction",
		"java/util/function/DoubleToLongFunction", "java/util/function/ObjIntConsumer",
		"java/util/function/ObjLongConsumer", "java/util/function/ObjDoubleConsumer",
		"java/lang/StringBuilder", "java/lang/Integer", "java/lang/Long",
		"java/lang/Double", "java/lang/Boolean", "java/lang/String",
		"java/lang/IllegalArgumentException", "java/lang/IllegalStateException",
		"java/lang/UnsupportedOperationException", "java/util/NoSuchElementException",
		"[Ljava/lang/Object;", "[I", "[J", "[D",
		"[Ljava/util/stream/Collector$Characteristics;",
		"jc/SpliteratorImpl", "jc/SpliteratorSink", "jc/SpliteratorIterator",
		"jc/StreamBuilderImpl", "jc/MapMultiSink",
		"java/util/stream/IntStream$IntMapMultiConsumer",
		"java/util/stream/LongStream$LongMapMultiConsumer",
		"java/util/stream/DoubleStream$DoubleMapMultiConsumer",
		"java/util/Collections$UnmodifiableList", "java/util/Collections$UnmodifiableSet",
		"java/util/Collections$UnmodifiableMap", "java/util/Collections$UnmodifiableCollection",
		"java/util/LinkedList", "java/util/concurrent/ConcurrentHashMap",
	}
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, Instance: true, Requires: req})
	}
	stat := func(owner, name, desc, sym, ret string, params []string, extra ...string) {
		full := append([]string{}, params...)
		for _, e := range extra {
			parts := strings.Fields(e)
			if len(parts) > 0 {
				full = append(full, parts[0])
			}
		}
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: full, Extra: extra, Requires: req})
	}

	// BaseStream methods on every stream type.
	streamOwners := []struct{ owner, self string }{
		{"java/util/stream/Stream", "java/util/stream/Stream"},
		{"java/util/stream/IntStream", "java/util/stream/IntStream"},
		{"java/util/stream/LongStream", "java/util/stream/LongStream"},
		{"java/util/stream/DoubleStream", "java/util/stream/DoubleStream"},
		{"java/util/stream/BaseStream", "java/util/stream/BaseStream"},
	}
	for _, so := range streamOwners {
		o := so.owner
		self := so.self
		inst(o, "parallel", "()L"+self+";", "jc_stream_parallel", "i64", "i64")
		inst(o, "parallel", "()Ljava/util/stream/BaseStream;", "jc_stream_parallel", "i64", "i64")
		inst(o, "sequential", "()L"+self+";", "jc_stream_sequential", "i64", "i64")
		inst(o, "sequential", "()Ljava/util/stream/BaseStream;", "jc_stream_sequential", "i64", "i64")
		inst(o, "unordered", "()L"+self+";", "jc_stream_unordered", "i64", "i64")
		inst(o, "unordered", "()Ljava/util/stream/BaseStream;", "jc_stream_unordered", "i64", "i64")
		inst(o, "isParallel", "()Z", "jc_stream_isParallel", "i32", "i64")
		inst(o, "onClose", "(Ljava/lang/Runnable;)L"+self+";", "jc_stream_onClose", "i64", "i64", "i64")
		inst(o, "onClose", "(Ljava/lang/Runnable;)Ljava/util/stream/BaseStream;", "jc_stream_onClose", "i64", "i64", "i64")
		inst(o, "close", "()V", "jc_stream_close", "void", "i64")
	}
	inst("java/util/stream/Stream", "iterator", "()Ljava/util/Iterator;", "jc_stream_iterator", "i64", "i64")
	inst("java/util/stream/IntStream", "iterator", "()Ljava/util/PrimitiveIterator$OfInt;", "jc_stream_iterator", "i64", "i64")
	inst("java/util/stream/LongStream", "iterator", "()Ljava/util/PrimitiveIterator$OfLong;", "jc_stream_iterator", "i64", "i64")
	inst("java/util/stream/DoubleStream", "iterator", "()Ljava/util/PrimitiveIterator$OfDouble;", "jc_stream_iterator", "i64", "i64")
	inst("java/util/stream/Stream", "spliterator", "()Ljava/util/Spliterator;", "jc_stream_spliterator", "i64", "i64")
	inst("java/util/stream/IntStream", "spliterator", "()Ljava/util/Spliterator$OfInt;", "jc_stream_spliterator", "i64", "i64")
	inst("java/util/stream/LongStream", "spliterator", "()Ljava/util/Spliterator$OfLong;", "jc_stream_spliterator", "i64", "i64")
	inst("java/util/stream/DoubleStream", "spliterator", "()Ljava/util/Spliterator$OfDouble;", "jc_stream_spliterator", "i64", "i64")

	// Object Stream surface.
	inst("java/util/stream/Stream", "filter", "(Ljava/util/function/Predicate;)Ljava/util/stream/Stream;", "jc_stream_filter", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "map", "(Ljava/util/function/Function;)Ljava/util/stream/Stream;", "jc_stream_map", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "mapToInt", "(Ljava/util/function/ToIntFunction;)Ljava/util/stream/IntStream;", "jc_stream_mapToInt", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "mapToLong", "(Ljava/util/function/ToLongFunction;)Ljava/util/stream/LongStream;", "jc_stream_mapToLong", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "mapToDouble", "(Ljava/util/function/ToDoubleFunction;)Ljava/util/stream/DoubleStream;", "jc_stream_mapToDouble", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "flatMap", "(Ljava/util/function/Function;)Ljava/util/stream/Stream;", "jc_stream_flatMap", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "flatMapToInt", "(Ljava/util/function/Function;)Ljava/util/stream/IntStream;", "jc_stream_flatMapToInt", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "flatMapToLong", "(Ljava/util/function/Function;)Ljava/util/stream/LongStream;", "jc_stream_flatMapToLong", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "flatMapToDouble", "(Ljava/util/function/Function;)Ljava/util/stream/DoubleStream;", "jc_stream_flatMapToDouble", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "mapMulti", "(Ljava/util/function/BiConsumer;)Ljava/util/stream/Stream;", "jc_stream_mapMulti", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "mapMultiToInt", "(Ljava/util/function/BiConsumer;)Ljava/util/stream/IntStream;", "jc_stream_mapMultiToInt", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "mapMultiToLong", "(Ljava/util/function/BiConsumer;)Ljava/util/stream/LongStream;", "jc_stream_mapMultiToLong", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "mapMultiToDouble", "(Ljava/util/function/BiConsumer;)Ljava/util/stream/DoubleStream;", "jc_stream_mapMultiToDouble", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "distinct", "()Ljava/util/stream/Stream;", "jc_stream_distinct", "i64", "i64")
	inst("java/util/stream/Stream", "sorted", "()Ljava/util/stream/Stream;", "jc_stream_sorted", "i64", "i64")
	inst("java/util/stream/Stream", "sorted", "(Ljava/util/Comparator;)Ljava/util/stream/Stream;", "jc_stream_sorted_cmp", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "peek", "(Ljava/util/function/Consumer;)Ljava/util/stream/Stream;", "jc_stream_peek", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "limit", "(J)Ljava/util/stream/Stream;", "jc_stream_limit", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "skip", "(J)Ljava/util/stream/Stream;", "jc_stream_skip", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "takeWhile", "(Ljava/util/function/Predicate;)Ljava/util/stream/Stream;", "jc_stream_takeWhile", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "dropWhile", "(Ljava/util/function/Predicate;)Ljava/util/stream/Stream;", "jc_stream_dropWhile", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "forEach", "(Ljava/util/function/Consumer;)V", "jc_stream_forEach", "void", "i64", "i64")
	inst("java/util/stream/Stream", "forEachOrdered", "(Ljava/util/function/Consumer;)V", "jc_stream_forEachOrdered", "void", "i64", "i64")
	inst("java/util/stream/Stream", "toArray", "()[Ljava/lang/Object;", "jc_stream_toArray", "i64", "i64")
	inst("java/util/stream/Stream", "toArray", "(Ljava/util/function/IntFunction;)[Ljava/lang/Object;", "jc_stream_toArray_gen", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "reduce", "(Ljava/lang/Object;Ljava/util/function/BinaryOperator;)Ljava/lang/Object;", "jc_stream_reduce", "i64", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "reduce", "(Ljava/util/function/BinaryOperator;)Ljava/util/Optional;", "jc_stream_reduce_opt", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "reduce", "(Ljava/lang/Object;Ljava/util/function/BiFunction;Ljava/util/function/BinaryOperator;)Ljava/lang/Object;", "jc_stream_reduce3", "i64", "i64", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "collect", "(Ljava/util/function/Supplier;Ljava/util/function/BiConsumer;Ljava/util/function/BiConsumer;)Ljava/lang/Object;", "jc_stream_collect3", "i64", "i64", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "collect", "(Ljava/util/stream/Collector;)Ljava/lang/Object;", "jc_stream_collect", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "toList", "()Ljava/util/List;", "jc_stream_toList", "i64", "i64")
	inst("java/util/stream/Stream", "min", "(Ljava/util/Comparator;)Ljava/util/Optional;", "jc_stream_min_cmp", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "max", "(Ljava/util/Comparator;)Ljava/util/Optional;", "jc_stream_max_cmp", "i64", "i64", "i64")
	inst("java/util/stream/Stream", "count", "()J", "jc_stream_count", "i64", "i64")
	inst("java/util/stream/Stream", "anyMatch", "(Ljava/util/function/Predicate;)Z", "jc_stream_anyMatch", "i32", "i64", "i64")
	inst("java/util/stream/Stream", "allMatch", "(Ljava/util/function/Predicate;)Z", "jc_stream_allMatch", "i32", "i64", "i64")
	inst("java/util/stream/Stream", "noneMatch", "(Ljava/util/function/Predicate;)Z", "jc_stream_noneMatch", "i32", "i64", "i64")
	inst("java/util/stream/Stream", "findFirst", "()Ljava/util/Optional;", "jc_stream_findFirst", "i64", "i64")
	inst("java/util/stream/Stream", "findAny", "()Ljava/util/Optional;", "jc_stream_findFirst", "i64", "i64")
	stat("java/util/stream/Stream", "builder", "()Ljava/util/stream/Stream$Builder;", "jc_stream_builder_new", "i64", nil, "i32 0")
	stat("java/util/stream/Stream", "empty", "()Ljava/util/stream/Stream;", "jc_stream_empty", "i64", nil, "i32 0")
	stat("java/util/stream/Stream", "of", "(Ljava/lang/Object;)Ljava/util/stream/Stream;", "jc_stream_of_obj", "i64", []string{"i64"})
	stat("java/util/stream/Stream", "ofNullable", "(Ljava/lang/Object;)Ljava/util/stream/Stream;", "jc_stream_of_nullable", "i64", []string{"i64"})
	stat("java/util/stream/Stream", "of", "([Ljava/lang/Object;)Ljava/util/stream/Stream;", "jc_stream_of_array", "i64", []string{"i64"})
	stat("java/util/stream/Stream", "iterate", "(Ljava/lang/Object;Ljava/util/function/UnaryOperator;)Ljava/util/stream/Stream;", "jc_stream_iterate_obj", "i64", []string{"i64", "i64"})
	stat("java/util/stream/Stream", "iterate", "(Ljava/lang/Object;Ljava/util/function/Predicate;Ljava/util/function/UnaryOperator;)Ljava/util/stream/Stream;", "jc_stream_iterate_obj_pred", "i64", []string{"i64", "i64", "i64"})
	stat("java/util/stream/Stream", "generate", "(Ljava/util/function/Supplier;)Ljava/util/stream/Stream;", "jc_stream_generate_obj", "i64", []string{"i64"})
	stat("java/util/stream/Stream", "concat", "(Ljava/util/stream/Stream;Ljava/util/stream/Stream;)Ljava/util/stream/Stream;", "jc_stream_concat", "i64", []string{"i64", "i64"})
	stat("java/util/Arrays", "stream", "([Ljava/lang/Object;)Ljava/util/stream/Stream;", "jc_stream_of_array", "i64", []string{"i64"})
	stat("java/util/Arrays", "stream", "([Ljava/lang/Object;II)Ljava/util/stream/Stream;", "jc_stream_of_array_range", "i64", []string{"i64", "i32", "i32"}, "i32 0")
	stat("java/util/Arrays", "stream", "([I)Ljava/util/stream/IntStream;", "jc_intstream_of_array", "i64", []string{"i64"})
	stat("java/util/Arrays", "stream", "([III)Ljava/util/stream/IntStream;", "jc_stream_of_array_range", "i64", []string{"i64", "i32", "i32"}, "i32 1")
	stat("java/util/Arrays", "stream", "([J)Ljava/util/stream/LongStream;", "jc_longstream_of_array", "i64", []string{"i64"})
	stat("java/util/Arrays", "stream", "([JII)Ljava/util/stream/LongStream;", "jc_stream_of_array_range", "i64", []string{"i64", "i32", "i32"}, "i32 2")
	stat("java/util/Arrays", "stream", "([D)Ljava/util/stream/DoubleStream;", "jc_doublestream_of_array", "i64", []string{"i64"})
	stat("java/util/Arrays", "stream", "([DII)Ljava/util/stream/DoubleStream;", "jc_stream_of_array_range", "i64", []string{"i64", "i32", "i32"}, "i32 3")
	stat("java/util/Arrays", "spliterator", "([Ljava/lang/Object;)Ljava/util/Spliterator;", "jc_spliterators_array2", "i64", []string{"i64"}, "i32 1296", "i32 0")
	stat("java/util/Arrays", "spliterator", "([Ljava/lang/Object;II)Ljava/util/Spliterator;", "jc_spliterators_array4", "i64", []string{"i64", "i32", "i32"}, "i32 1296", "i32 0")
	stat("java/util/Arrays", "spliterator", "([I)Ljava/util/Spliterator$OfInt;", "jc_spliterators_array2", "i64", []string{"i64"}, "i32 1296", "i32 1")
	stat("java/util/Arrays", "spliterator", "([III)Ljava/util/Spliterator$OfInt;", "jc_spliterators_array4", "i64", []string{"i64", "i32", "i32"}, "i32 1296", "i32 1")
	stat("java/util/Arrays", "spliterator", "([J)Ljava/util/Spliterator$OfLong;", "jc_spliterators_array2", "i64", []string{"i64"}, "i32 1296", "i32 2")
	stat("java/util/Arrays", "spliterator", "([JII)Ljava/util/Spliterator$OfLong;", "jc_spliterators_array4", "i64", []string{"i64", "i32", "i32"}, "i32 1296", "i32 2")
	stat("java/util/Arrays", "spliterator", "([D)Ljava/util/Spliterator$OfDouble;", "jc_spliterators_array2", "i64", []string{"i64"}, "i32 1296", "i32 3")
	stat("java/util/Arrays", "spliterator", "([DII)Ljava/util/Spliterator$OfDouble;", "jc_spliterators_array4", "i64", []string{"i64", "i32", "i32"}, "i32 1296", "i32 3")

	// IntStream.
	inst("java/util/stream/IntStream", "filter", "(Ljava/util/function/IntPredicate;)Ljava/util/stream/IntStream;", "jc_stream_filter", "i64", "i64", "i64")
	inst("java/util/stream/IntStream", "map", "(Ljava/util/function/IntUnaryOperator;)Ljava/util/stream/IntStream;", "jc_stream_map", "i64", "i64", "i64")
	inst("java/util/stream/IntStream", "mapToObj", "(Ljava/util/function/IntFunction;)Ljava/util/stream/Stream;", "jc_stream_mapToObj", "i64", "i64", "i64")
	inst("java/util/stream/IntStream", "mapToLong", "(Ljava/util/function/IntToLongFunction;)Ljava/util/stream/LongStream;", "jc_stream_mapToLong", "i64", "i64", "i64")
	inst("java/util/stream/IntStream", "mapToDouble", "(Ljava/util/function/IntToDoubleFunction;)Ljava/util/stream/DoubleStream;", "jc_stream_mapToDouble", "i64", "i64", "i64")
	inst("java/util/stream/IntStream", "flatMap", "(Ljava/util/function/IntFunction;)Ljava/util/stream/IntStream;", "jc_stream_flatMap", "i64", "i64", "i64")
	inst("java/util/stream/IntStream", "mapMulti", "(Ljava/util/stream/IntStream$IntMapMultiConsumer;)Ljava/util/stream/IntStream;", "jc_stream_mapMulti", "i64", "i64", "i64")
	inst("java/util/stream/IntStream", "distinct", "()Ljava/util/stream/IntStream;", "jc_stream_distinct", "i64", "i64")
	inst("java/util/stream/IntStream", "sorted", "()Ljava/util/stream/IntStream;", "jc_stream_sorted", "i64", "i64")
	inst("java/util/stream/IntStream", "peek", "(Ljava/util/function/IntConsumer;)Ljava/util/stream/IntStream;", "jc_stream_peek", "i64", "i64", "i64")
	inst("java/util/stream/IntStream", "limit", "(J)Ljava/util/stream/IntStream;", "jc_stream_limit", "i64", "i64", "i64")
	inst("java/util/stream/IntStream", "skip", "(J)Ljava/util/stream/IntStream;", "jc_stream_skip", "i64", "i64", "i64")
	inst("java/util/stream/IntStream", "takeWhile", "(Ljava/util/function/IntPredicate;)Ljava/util/stream/IntStream;", "jc_stream_takeWhile", "i64", "i64", "i64")
	inst("java/util/stream/IntStream", "dropWhile", "(Ljava/util/function/IntPredicate;)Ljava/util/stream/IntStream;", "jc_stream_dropWhile", "i64", "i64", "i64")
	inst("java/util/stream/IntStream", "forEach", "(Ljava/util/function/IntConsumer;)V", "jc_stream_forEach", "void", "i64", "i64")
	inst("java/util/stream/IntStream", "forEachOrdered", "(Ljava/util/function/IntConsumer;)V", "jc_stream_forEachOrdered", "void", "i64", "i64")
	inst("java/util/stream/IntStream", "toArray", "()[I", "jc_intstream_toArray", "i64", "i64")
	inst("java/util/stream/IntStream", "reduce", "(ILjava/util/function/IntBinaryOperator;)I", "jc_intstream_reduce", "i32", "i64", "i32", "i64")
	inst("java/util/stream/IntStream", "reduce", "(Ljava/util/function/IntBinaryOperator;)Ljava/util/OptionalInt;", "jc_intstream_reduce_opt", "i64", "i64", "i64")
	inst("java/util/stream/IntStream", "collect", "(Ljava/util/function/Supplier;Ljava/util/function/ObjIntConsumer;Ljava/util/function/BiConsumer;)Ljava/lang/Object;", "jc_stream_collect3", "i64", "i64", "i64", "i64", "i64")
	inst("java/util/stream/IntStream", "sum", "()I", "jc_intstream_sum", "i32", "i64")
	inst("java/util/stream/IntStream", "min", "()Ljava/util/OptionalInt;", "jc_intstream_minopt", "i64", "i64")
	inst("java/util/stream/IntStream", "max", "()Ljava/util/OptionalInt;", "jc_intstream_maxopt", "i64", "i64")
	inst("java/util/stream/IntStream", "count", "()J", "jc_stream_count", "i64", "i64")
	inst("java/util/stream/IntStream", "average", "()Ljava/util/OptionalDouble;", "jc_stream_average", "i64", "i64")
	inst("java/util/stream/IntStream", "summaryStatistics", "()Ljava/util/IntSummaryStatistics;", "jc_stream_summaryStatistics", "i64", "i64")
	inst("java/util/stream/IntStream", "anyMatch", "(Ljava/util/function/IntPredicate;)Z", "jc_stream_anyMatch", "i32", "i64", "i64")
	inst("java/util/stream/IntStream", "allMatch", "(Ljava/util/function/IntPredicate;)Z", "jc_stream_allMatch", "i32", "i64", "i64")
	inst("java/util/stream/IntStream", "noneMatch", "(Ljava/util/function/IntPredicate;)Z", "jc_stream_noneMatch", "i32", "i64", "i64")
	inst("java/util/stream/IntStream", "findFirst", "()Ljava/util/OptionalInt;", "jc_intstream_findFirst", "i64", "i64")
	inst("java/util/stream/IntStream", "findAny", "()Ljava/util/OptionalInt;", "jc_intstream_findFirst", "i64", "i64")
	inst("java/util/stream/IntStream", "asLongStream", "()Ljava/util/stream/LongStream;", "jc_stream_as_long", "i64", "i64")
	inst("java/util/stream/IntStream", "asDoubleStream", "()Ljava/util/stream/DoubleStream;", "jc_stream_as_double", "i64", "i64")
	inst("java/util/stream/IntStream", "boxed", "()Ljava/util/stream/Stream;", "jc_stream_boxed", "i64", "i64")
	stat("java/util/stream/IntStream", "builder", "()Ljava/util/stream/IntStream$Builder;", "jc_stream_builder_new", "i64", nil, "i32 1")
	stat("java/util/stream/IntStream", "empty", "()Ljava/util/stream/IntStream;", "jc_stream_empty", "i64", nil, "i32 1")
	stat("java/util/stream/IntStream", "of", "(I)Ljava/util/stream/IntStream;", "jc_stream_of_int", "i64", []string{"i32"})
	stat("java/util/stream/IntStream", "of", "([I)Ljava/util/stream/IntStream;", "jc_intstream_of_array", "i64", []string{"i64"})
	stat("java/util/stream/IntStream", "iterate", "(ILjava/util/function/IntUnaryOperator;)Ljava/util/stream/IntStream;", "jc_intstream_iterate", "i64", []string{"i32", "i64"})
	stat("java/util/stream/IntStream", "iterate", "(ILjava/util/function/IntPredicate;Ljava/util/function/IntUnaryOperator;)Ljava/util/stream/IntStream;", "jc_intstream_iterate_pred", "i64", []string{"i32", "i64", "i64"})
	stat("java/util/stream/IntStream", "generate", "(Ljava/util/function/IntSupplier;)Ljava/util/stream/IntStream;", "jc_intstream_generate", "i64", []string{"i64"})
	stat("java/util/stream/IntStream", "range", "(II)Ljava/util/stream/IntStream;", "jc_intstream_range", "i64", []string{"i32", "i32"}, "i32 0")
	stat("java/util/stream/IntStream", "rangeClosed", "(II)Ljava/util/stream/IntStream;", "jc_intstream_range", "i64", []string{"i32", "i32"}, "i32 1")
	stat("java/util/stream/IntStream", "concat", "(Ljava/util/stream/IntStream;Ljava/util/stream/IntStream;)Ljava/util/stream/IntStream;", "jc_stream_concat", "i64", []string{"i64", "i64"})

	// LongStream.
	inst("java/util/stream/LongStream", "filter", "(Ljava/util/function/LongPredicate;)Ljava/util/stream/LongStream;", "jc_stream_filter", "i64", "i64", "i64")
	inst("java/util/stream/LongStream", "map", "(Ljava/util/function/LongUnaryOperator;)Ljava/util/stream/LongStream;", "jc_stream_map", "i64", "i64", "i64")
	inst("java/util/stream/LongStream", "mapToObj", "(Ljava/util/function/LongFunction;)Ljava/util/stream/Stream;", "jc_stream_mapToObj", "i64", "i64", "i64")
	inst("java/util/stream/LongStream", "mapToInt", "(Ljava/util/function/LongToIntFunction;)Ljava/util/stream/IntStream;", "jc_stream_mapToInt", "i64", "i64", "i64")
	inst("java/util/stream/LongStream", "mapToDouble", "(Ljava/util/function/LongToDoubleFunction;)Ljava/util/stream/DoubleStream;", "jc_stream_mapToDouble", "i64", "i64", "i64")
	inst("java/util/stream/LongStream", "flatMap", "(Ljava/util/function/LongFunction;)Ljava/util/stream/LongStream;", "jc_stream_flatMap", "i64", "i64", "i64")
	inst("java/util/stream/LongStream", "mapMulti", "(Ljava/util/stream/LongStream$LongMapMultiConsumer;)Ljava/util/stream/LongStream;", "jc_stream_mapMulti", "i64", "i64", "i64")
	inst("java/util/stream/LongStream", "distinct", "()Ljava/util/stream/LongStream;", "jc_stream_distinct", "i64", "i64")
	inst("java/util/stream/LongStream", "sorted", "()Ljava/util/stream/LongStream;", "jc_stream_sorted", "i64", "i64")
	inst("java/util/stream/LongStream", "peek", "(Ljava/util/function/LongConsumer;)Ljava/util/stream/LongStream;", "jc_stream_peek", "i64", "i64", "i64")
	inst("java/util/stream/LongStream", "limit", "(J)Ljava/util/stream/LongStream;", "jc_stream_limit", "i64", "i64", "i64")
	inst("java/util/stream/LongStream", "skip", "(J)Ljava/util/stream/LongStream;", "jc_stream_skip", "i64", "i64", "i64")
	inst("java/util/stream/LongStream", "takeWhile", "(Ljava/util/function/LongPredicate;)Ljava/util/stream/LongStream;", "jc_stream_takeWhile", "i64", "i64", "i64")
	inst("java/util/stream/LongStream", "dropWhile", "(Ljava/util/function/LongPredicate;)Ljava/util/stream/LongStream;", "jc_stream_dropWhile", "i64", "i64", "i64")
	inst("java/util/stream/LongStream", "forEach", "(Ljava/util/function/LongConsumer;)V", "jc_stream_forEach", "void", "i64", "i64")
	inst("java/util/stream/LongStream", "forEachOrdered", "(Ljava/util/function/LongConsumer;)V", "jc_stream_forEachOrdered", "void", "i64", "i64")
	inst("java/util/stream/LongStream", "toArray", "()[J", "jc_longstream_toArray", "i64", "i64")
	inst("java/util/stream/LongStream", "reduce", "(JLjava/util/function/LongBinaryOperator;)J", "jc_longstream_reduce", "i64", "i64", "i64", "i64")
	inst("java/util/stream/LongStream", "reduce", "(Ljava/util/function/LongBinaryOperator;)Ljava/util/OptionalLong;", "jc_longstream_reduce_opt", "i64", "i64", "i64")
	inst("java/util/stream/LongStream", "collect", "(Ljava/util/function/Supplier;Ljava/util/function/ObjLongConsumer;Ljava/util/function/BiConsumer;)Ljava/lang/Object;", "jc_stream_collect3", "i64", "i64", "i64", "i64", "i64")
	inst("java/util/stream/LongStream", "sum", "()J", "jc_longstream_sum", "i64", "i64")
	inst("java/util/stream/LongStream", "min", "()Ljava/util/OptionalLong;", "jc_longstream_minopt", "i64", "i64")
	inst("java/util/stream/LongStream", "max", "()Ljava/util/OptionalLong;", "jc_longstream_maxopt", "i64", "i64")
	inst("java/util/stream/LongStream", "count", "()J", "jc_stream_count", "i64", "i64")
	inst("java/util/stream/LongStream", "average", "()Ljava/util/OptionalDouble;", "jc_stream_average", "i64", "i64")
	inst("java/util/stream/LongStream", "summaryStatistics", "()Ljava/util/LongSummaryStatistics;", "jc_stream_summaryStatistics", "i64", "i64")
	inst("java/util/stream/LongStream", "anyMatch", "(Ljava/util/function/LongPredicate;)Z", "jc_stream_anyMatch", "i32", "i64", "i64")
	inst("java/util/stream/LongStream", "allMatch", "(Ljava/util/function/LongPredicate;)Z", "jc_stream_allMatch", "i32", "i64", "i64")
	inst("java/util/stream/LongStream", "noneMatch", "(Ljava/util/function/LongPredicate;)Z", "jc_stream_noneMatch", "i32", "i64", "i64")
	inst("java/util/stream/LongStream", "findFirst", "()Ljava/util/OptionalLong;", "jc_longstream_findFirst", "i64", "i64")
	inst("java/util/stream/LongStream", "findAny", "()Ljava/util/OptionalLong;", "jc_longstream_findFirst", "i64", "i64")
	inst("java/util/stream/LongStream", "asDoubleStream", "()Ljava/util/stream/DoubleStream;", "jc_stream_as_double", "i64", "i64")
	inst("java/util/stream/LongStream", "boxed", "()Ljava/util/stream/Stream;", "jc_stream_boxed", "i64", "i64")
	stat("java/util/stream/LongStream", "builder", "()Ljava/util/stream/LongStream$Builder;", "jc_stream_builder_new", "i64", nil, "i32 2")
	stat("java/util/stream/LongStream", "empty", "()Ljava/util/stream/LongStream;", "jc_stream_empty", "i64", nil, "i32 2")
	stat("java/util/stream/LongStream", "of", "(J)Ljava/util/stream/LongStream;", "jc_stream_of_long", "i64", []string{"i64"})
	stat("java/util/stream/LongStream", "of", "([J)Ljava/util/stream/LongStream;", "jc_longstream_of_array", "i64", []string{"i64"})
	stat("java/util/stream/LongStream", "iterate", "(JLjava/util/function/LongUnaryOperator;)Ljava/util/stream/LongStream;", "jc_longstream_iterate", "i64", []string{"i64", "i64"})
	stat("java/util/stream/LongStream", "iterate", "(JLjava/util/function/LongPredicate;Ljava/util/function/LongUnaryOperator;)Ljava/util/stream/LongStream;", "jc_longstream_iterate_pred", "i64", []string{"i64", "i64", "i64"})
	stat("java/util/stream/LongStream", "generate", "(Ljava/util/function/LongSupplier;)Ljava/util/stream/LongStream;", "jc_longstream_generate", "i64", []string{"i64"})
	stat("java/util/stream/LongStream", "range", "(JJ)Ljava/util/stream/LongStream;", "jc_longstream_range", "i64", []string{"i64", "i64"}, "i32 0")
	stat("java/util/stream/LongStream", "rangeClosed", "(JJ)Ljava/util/stream/LongStream;", "jc_longstream_range", "i64", []string{"i64", "i64"}, "i32 1")
	stat("java/util/stream/LongStream", "concat", "(Ljava/util/stream/LongStream;Ljava/util/stream/LongStream;)Ljava/util/stream/LongStream;", "jc_stream_concat", "i64", []string{"i64", "i64"})

	// DoubleStream.
	inst("java/util/stream/DoubleStream", "filter", "(Ljava/util/function/DoublePredicate;)Ljava/util/stream/DoubleStream;", "jc_stream_filter", "i64", "i64", "i64")
	inst("java/util/stream/DoubleStream", "map", "(Ljava/util/function/DoubleUnaryOperator;)Ljava/util/stream/DoubleStream;", "jc_stream_map", "i64", "i64", "i64")
	inst("java/util/stream/DoubleStream", "mapToObj", "(Ljava/util/function/DoubleFunction;)Ljava/util/stream/Stream;", "jc_stream_mapToObj", "i64", "i64", "i64")
	inst("java/util/stream/DoubleStream", "mapToInt", "(Ljava/util/function/DoubleToIntFunction;)Ljava/util/stream/IntStream;", "jc_stream_mapToInt", "i64", "i64", "i64")
	inst("java/util/stream/DoubleStream", "mapToLong", "(Ljava/util/function/DoubleToLongFunction;)Ljava/util/stream/LongStream;", "jc_stream_mapToLong", "i64", "i64", "i64")
	inst("java/util/stream/DoubleStream", "flatMap", "(Ljava/util/function/DoubleFunction;)Ljava/util/stream/DoubleStream;", "jc_stream_flatMap", "i64", "i64", "i64")
	inst("java/util/stream/DoubleStream", "mapMulti", "(Ljava/util/stream/DoubleStream$DoubleMapMultiConsumer;)Ljava/util/stream/DoubleStream;", "jc_stream_mapMulti", "i64", "i64", "i64")
	inst("java/util/stream/DoubleStream", "distinct", "()Ljava/util/stream/DoubleStream;", "jc_stream_distinct", "i64", "i64")
	inst("java/util/stream/DoubleStream", "sorted", "()Ljava/util/stream/DoubleStream;", "jc_stream_sorted", "i64", "i64")
	inst("java/util/stream/DoubleStream", "peek", "(Ljava/util/function/DoubleConsumer;)Ljava/util/stream/DoubleStream;", "jc_stream_peek", "i64", "i64", "i64")
	inst("java/util/stream/DoubleStream", "limit", "(J)Ljava/util/stream/DoubleStream;", "jc_stream_limit", "i64", "i64", "i64")
	inst("java/util/stream/DoubleStream", "skip", "(J)Ljava/util/stream/DoubleStream;", "jc_stream_skip", "i64", "i64", "i64")
	inst("java/util/stream/DoubleStream", "takeWhile", "(Ljava/util/function/DoublePredicate;)Ljava/util/stream/DoubleStream;", "jc_stream_takeWhile", "i64", "i64", "i64")
	inst("java/util/stream/DoubleStream", "dropWhile", "(Ljava/util/function/DoublePredicate;)Ljava/util/stream/DoubleStream;", "jc_stream_dropWhile", "i64", "i64", "i64")
	inst("java/util/stream/DoubleStream", "forEach", "(Ljava/util/function/DoubleConsumer;)V", "jc_stream_forEach", "void", "i64", "i64")
	inst("java/util/stream/DoubleStream", "forEachOrdered", "(Ljava/util/function/DoubleConsumer;)V", "jc_stream_forEachOrdered", "void", "i64", "i64")
	inst("java/util/stream/DoubleStream", "toArray", "()[D", "jc_doublestream_toArray", "i64", "i64")
	inst("java/util/stream/DoubleStream", "reduce", "(DLjava/util/function/DoubleBinaryOperator;)D", "jc_doublestream_reduce", "i64", "i64", "i64", "i64")
	inst("java/util/stream/DoubleStream", "reduce", "(Ljava/util/function/DoubleBinaryOperator;)Ljava/util/OptionalDouble;", "jc_doublestream_reduce_opt", "i64", "i64", "i64")
	inst("java/util/stream/DoubleStream", "collect", "(Ljava/util/function/Supplier;Ljava/util/function/ObjDoubleConsumer;Ljava/util/function/BiConsumer;)Ljava/lang/Object;", "jc_stream_collect3", "i64", "i64", "i64", "i64", "i64")
	inst("java/util/stream/DoubleStream", "sum", "()D", "jc_doublestream_sum", "i64", "i64")
	inst("java/util/stream/DoubleStream", "min", "()Ljava/util/OptionalDouble;", "jc_doublestream_minopt", "i64", "i64")
	inst("java/util/stream/DoubleStream", "max", "()Ljava/util/OptionalDouble;", "jc_doublestream_maxopt", "i64", "i64")
	inst("java/util/stream/DoubleStream", "count", "()J", "jc_stream_count", "i64", "i64")
	inst("java/util/stream/DoubleStream", "average", "()Ljava/util/OptionalDouble;", "jc_stream_average", "i64", "i64")
	inst("java/util/stream/DoubleStream", "summaryStatistics", "()Ljava/util/DoubleSummaryStatistics;", "jc_stream_summaryStatistics", "i64", "i64")
	inst("java/util/stream/DoubleStream", "anyMatch", "(Ljava/util/function/DoublePredicate;)Z", "jc_stream_anyMatch", "i32", "i64", "i64")
	inst("java/util/stream/DoubleStream", "allMatch", "(Ljava/util/function/DoublePredicate;)Z", "jc_stream_allMatch", "i32", "i64", "i64")
	inst("java/util/stream/DoubleStream", "noneMatch", "(Ljava/util/function/DoublePredicate;)Z", "jc_stream_noneMatch", "i32", "i64", "i64")
	inst("java/util/stream/DoubleStream", "findFirst", "()Ljava/util/OptionalDouble;", "jc_doublestream_findFirst", "i64", "i64")
	inst("java/util/stream/DoubleStream", "findAny", "()Ljava/util/OptionalDouble;", "jc_doublestream_findFirst", "i64", "i64")
	inst("java/util/stream/DoubleStream", "boxed", "()Ljava/util/stream/Stream;", "jc_stream_boxed", "i64", "i64")
	stat("java/util/stream/DoubleStream", "builder", "()Ljava/util/stream/DoubleStream$Builder;", "jc_stream_builder_new", "i64", nil, "i32 3")
	stat("java/util/stream/DoubleStream", "empty", "()Ljava/util/stream/DoubleStream;", "jc_stream_empty", "i64", nil, "i32 3")
	stat("java/util/stream/DoubleStream", "of", "(D)Ljava/util/stream/DoubleStream;", "jc_stream_of_double", "i64", []string{"i64"})
	stat("java/util/stream/DoubleStream", "of", "([D)Ljava/util/stream/DoubleStream;", "jc_doublestream_of_array", "i64", []string{"i64"})
	stat("java/util/stream/DoubleStream", "iterate", "(DLjava/util/function/DoubleUnaryOperator;)Ljava/util/stream/DoubleStream;", "jc_doublestream_iterate", "i64", []string{"i64", "i64"})
	stat("java/util/stream/DoubleStream", "iterate", "(DLjava/util/function/DoublePredicate;Ljava/util/function/DoubleUnaryOperator;)Ljava/util/stream/DoubleStream;", "jc_doublestream_iterate_pred", "i64", []string{"i64", "i64", "i64"})
	stat("java/util/stream/DoubleStream", "generate", "(Ljava/util/function/DoubleSupplier;)Ljava/util/stream/DoubleStream;", "jc_doublestream_generate", "i64", []string{"i64"})
	stat("java/util/stream/DoubleStream", "concat", "(Ljava/util/stream/DoubleStream;Ljava/util/stream/DoubleStream;)Ljava/util/stream/DoubleStream;", "jc_stream_concat", "i64", []string{"i64", "i64"})

	// Builders.
	inst("java/util/stream/Stream$Builder", "accept", "(Ljava/lang/Object;)V", "jc_stream_builder_accept_obj", "void", "i64", "i64")
	inst("java/util/stream/Stream$Builder", "add", "(Ljava/lang/Object;)Ljava/util/stream/Stream$Builder;", "jc_stream_builder_accept_obj", "i64", "i64", "i64")
	add("java/util/stream/Stream$Builder", "add", "(Ljava/lang/Object;)Ljava/util/stream/Stream$Builder;", &Intrinsic{Sym: "jc_stream_builder_accept_obj", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Self: true, Requires: req})
	inst("java/util/stream/Stream$Builder", "build", "()Ljava/util/stream/Stream;", "jc_stream_builder_build", "i64", "i64")
	inst("java/util/stream/IntStream$Builder", "accept", "(I)V", "jc_stream_builder_accept_int", "void", "i64", "i32")
	add("java/util/stream/IntStream$Builder", "add", "(I)Ljava/util/stream/IntStream$Builder;", &Intrinsic{Sym: "jc_stream_builder_accept_int", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true, Self: true, Requires: req})
	inst("java/util/stream/IntStream$Builder", "build", "()Ljava/util/stream/IntStream;", "jc_stream_builder_build", "i64", "i64")
	inst("java/util/stream/LongStream$Builder", "accept", "(J)V", "jc_stream_builder_accept_long", "void", "i64", "i64")
	add("java/util/stream/LongStream$Builder", "add", "(J)Ljava/util/stream/LongStream$Builder;", &Intrinsic{Sym: "jc_stream_builder_accept_long", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Self: true, Requires: req})
	inst("java/util/stream/LongStream$Builder", "build", "()Ljava/util/stream/LongStream;", "jc_stream_builder_build", "i64", "i64")
	inst("java/util/stream/DoubleStream$Builder", "accept", "(D)V", "jc_stream_builder_accept_double", "void", "i64", "i64")
	add("java/util/stream/DoubleStream$Builder", "add", "(D)Ljava/util/stream/DoubleStream$Builder;", &Intrinsic{Sym: "jc_stream_builder_accept_double", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Self: true, Requires: req})
	inst("java/util/stream/DoubleStream$Builder", "build", "()Ljava/util/stream/DoubleStream;", "jc_stream_builder_build", "i64", "i64")

	// Collectors.
	stat("java/util/stream/Collectors", "toCollection", "(Ljava/util/function/Supplier;)Ljava/util/stream/Collector;", "jc_collector_toCollection", "i64", []string{"i64"})
	stat("java/util/stream/Collectors", "toList", "()Ljava/util/stream/Collector;", "jc_collector_toList", "i64", nil)
	stat("java/util/stream/Collectors", "toUnmodifiableList", "()Ljava/util/stream/Collector;", "jc_collector_toUnmodList", "i64", nil)
	stat("java/util/stream/Collectors", "toSet", "()Ljava/util/stream/Collector;", "jc_collector_toSet", "i64", nil)
	stat("java/util/stream/Collectors", "toUnmodifiableSet", "()Ljava/util/stream/Collector;", "jc_collector_toUnmodSet", "i64", nil)
	stat("java/util/stream/Collectors", "joining", "()Ljava/util/stream/Collector;", "jc_collector_joining", "i64", nil)
	stat("java/util/stream/Collectors", "joining", "(Ljava/lang/CharSequence;)Ljava/util/stream/Collector;", "jc_collector_joining_sep", "i64", []string{"i64"})
	stat("java/util/stream/Collectors", "joining", "(Ljava/lang/CharSequence;Ljava/lang/CharSequence;Ljava/lang/CharSequence;)Ljava/util/stream/Collector;", "jc_collector_joining3", "i64", []string{"i64", "i64", "i64"})
	stat("java/util/stream/Collectors", "mapping", "(Ljava/util/function/Function;Ljava/util/stream/Collector;)Ljava/util/stream/Collector;", "jc_collector_mapping", "i64", []string{"i64", "i64"})
	stat("java/util/stream/Collectors", "flatMapping", "(Ljava/util/function/Function;Ljava/util/stream/Collector;)Ljava/util/stream/Collector;", "jc_collector_flatMapping", "i64", []string{"i64", "i64"})
	stat("java/util/stream/Collectors", "filtering", "(Ljava/util/function/Predicate;Ljava/util/stream/Collector;)Ljava/util/stream/Collector;", "jc_collector_filtering", "i64", []string{"i64", "i64"})
	stat("java/util/stream/Collectors", "collectingAndThen", "(Ljava/util/stream/Collector;Ljava/util/function/Function;)Ljava/util/stream/Collector;", "jc_collector_andThen", "i64", []string{"i64", "i64"})
	stat("java/util/stream/Collectors", "counting", "()Ljava/util/stream/Collector;", "jc_collector_counting", "i64", nil)
	stat("java/util/stream/Collectors", "minBy", "(Ljava/util/Comparator;)Ljava/util/stream/Collector;", "jc_collector_minmax", "i64", []string{"i64"}, "i32 0")
	stat("java/util/stream/Collectors", "maxBy", "(Ljava/util/Comparator;)Ljava/util/stream/Collector;", "jc_collector_minmax", "i64", []string{"i64"}, "i32 1")
	stat("java/util/stream/Collectors", "summingInt", "(Ljava/util/function/ToIntFunction;)Ljava/util/stream/Collector;", "jc_collector_summing", "i64", []string{"i64"}, "i32 1")
	stat("java/util/stream/Collectors", "summingLong", "(Ljava/util/function/ToLongFunction;)Ljava/util/stream/Collector;", "jc_collector_summing", "i64", []string{"i64"}, "i32 2")
	stat("java/util/stream/Collectors", "summingDouble", "(Ljava/util/function/ToDoubleFunction;)Ljava/util/stream/Collector;", "jc_collector_summing", "i64", []string{"i64"}, "i32 3")
	stat("java/util/stream/Collectors", "averagingInt", "(Ljava/util/function/ToIntFunction;)Ljava/util/stream/Collector;", "jc_collector_averaging", "i64", []string{"i64"}, "i32 1")
	stat("java/util/stream/Collectors", "averagingLong", "(Ljava/util/function/ToLongFunction;)Ljava/util/stream/Collector;", "jc_collector_averaging", "i64", []string{"i64"}, "i32 2")
	stat("java/util/stream/Collectors", "averagingDouble", "(Ljava/util/function/ToDoubleFunction;)Ljava/util/stream/Collector;", "jc_collector_averaging", "i64", []string{"i64"}, "i32 3")
	stat("java/util/stream/Collectors", "summarizingInt", "(Ljava/util/function/ToIntFunction;)Ljava/util/stream/Collector;", "jc_collector_summarizing", "i64", []string{"i64"}, "i32 1")
	stat("java/util/stream/Collectors", "summarizingLong", "(Ljava/util/function/ToLongFunction;)Ljava/util/stream/Collector;", "jc_collector_summarizing", "i64", []string{"i64"}, "i32 2")
	stat("java/util/stream/Collectors", "summarizingDouble", "(Ljava/util/function/ToDoubleFunction;)Ljava/util/stream/Collector;", "jc_collector_summarizing", "i64", []string{"i64"}, "i32 3")
	stat("java/util/stream/Collectors", "reducing", "(Ljava/lang/Object;Ljava/util/function/BinaryOperator;)Ljava/util/stream/Collector;", "jc_collector_reducing_id", "i64", []string{"i64", "i64"})
	stat("java/util/stream/Collectors", "reducing", "(Ljava/util/function/BinaryOperator;)Ljava/util/stream/Collector;", "jc_collector_reducing_opt", "i64", []string{"i64"})
	stat("java/util/stream/Collectors", "reducing", "(Ljava/lang/Object;Ljava/util/function/Function;Ljava/util/function/BinaryOperator;)Ljava/util/stream/Collector;", "jc_collector_reducing_map", "i64", []string{"i64", "i64", "i64"})
	stat("java/util/stream/Collectors", "groupingBy", "(Ljava/util/function/Function;)Ljava/util/stream/Collector;", "jc_collector_grouping", "i64", []string{"i64"}, "i64 0", "i64 0")
	stat("java/util/stream/Collectors", "groupingBy", "(Ljava/util/function/Function;Ljava/util/stream/Collector;)Ljava/util/stream/Collector;", "jc_collector_grouping", "i64", []string{"i64", "i64"}, "i64 0")
	stat("java/util/stream/Collectors", "groupingBy", "(Ljava/util/function/Function;Ljava/util/function/Supplier;Ljava/util/stream/Collector;)Ljava/util/stream/Collector;", "jc_collector_grouping3", "i64", []string{"i64", "i64", "i64"})
	stat("java/util/stream/Collectors", "groupingByConcurrent", "(Ljava/util/function/Function;)Ljava/util/stream/Collector;", "jc_collector_grouping", "i64", []string{"i64"}, "i64 0", "i64 0")
	stat("java/util/stream/Collectors", "groupingByConcurrent", "(Ljava/util/function/Function;Ljava/util/stream/Collector;)Ljava/util/stream/Collector;", "jc_collector_grouping", "i64", []string{"i64", "i64"}, "i64 0")
	stat("java/util/stream/Collectors", "groupingByConcurrent", "(Ljava/util/function/Function;Ljava/util/function/Supplier;Ljava/util/stream/Collector;)Ljava/util/stream/Collector;", "jc_collector_grouping3", "i64", []string{"i64", "i64", "i64"})
	stat("java/util/stream/Collectors", "partitioningBy", "(Ljava/util/function/Predicate;)Ljava/util/stream/Collector;", "jc_collector_partitioning", "i64", []string{"i64"}, "i64 0")
	stat("java/util/stream/Collectors", "partitioningBy", "(Ljava/util/function/Predicate;Ljava/util/stream/Collector;)Ljava/util/stream/Collector;", "jc_collector_partitioning", "i64", []string{"i64", "i64"})
	map2 := []string{"i64", "i64"}
	map3 := []string{"i64", "i64", "i64"}
	map4 := []string{"i64", "i64", "i64", "i64"}
	stat("java/util/stream/Collectors", "toMap", "(Ljava/util/function/Function;Ljava/util/function/Function;)Ljava/util/stream/Collector;", "jc_collector_toMap", "i64", map2, "i64 0", "i64 0", "i32 0")
	stat("java/util/stream/Collectors", "toMap", "(Ljava/util/function/Function;Ljava/util/function/Function;Ljava/util/function/BinaryOperator;)Ljava/util/stream/Collector;", "jc_collector_toMap", "i64", map3, "i64 0", "i32 0")
	stat("java/util/stream/Collectors", "toMap", "(Ljava/util/function/Function;Ljava/util/function/Function;Ljava/util/function/BinaryOperator;Ljava/util/function/Supplier;)Ljava/util/stream/Collector;", "jc_collector_toMap", "i64", map4, "i32 0")
	stat("java/util/stream/Collectors", "toUnmodifiableMap", "(Ljava/util/function/Function;Ljava/util/function/Function;)Ljava/util/stream/Collector;", "jc_collector_toMap", "i64", map2, "i64 0", "i64 0", "i32 1")
	stat("java/util/stream/Collectors", "toUnmodifiableMap", "(Ljava/util/function/Function;Ljava/util/function/Function;Ljava/util/function/BinaryOperator;)Ljava/util/stream/Collector;", "jc_collector_toMap", "i64", map3, "i64 0", "i32 1")
	stat("java/util/stream/Collectors", "toConcurrentMap", "(Ljava/util/function/Function;Ljava/util/function/Function;)Ljava/util/stream/Collector;", "jc_collector_toMap", "i64", map2, "i64 0", "i64 0", "i32 2")
	stat("java/util/stream/Collectors", "toConcurrentMap", "(Ljava/util/function/Function;Ljava/util/function/Function;Ljava/util/function/BinaryOperator;)Ljava/util/stream/Collector;", "jc_collector_toMap", "i64", map3, "i64 0", "i32 2")
	stat("java/util/stream/Collectors", "toConcurrentMap", "(Ljava/util/function/Function;Ljava/util/function/Function;Ljava/util/function/BinaryOperator;Ljava/util/function/Supplier;)Ljava/util/stream/Collector;", "jc_collector_toMap", "i64", map4, "i32 2")
	stat("java/util/stream/Collectors", "teeing", "(Ljava/util/stream/Collector;Ljava/util/stream/Collector;Ljava/util/function/BiFunction;)Ljava/util/stream/Collector;", "jc_collector_teeing", "i64", []string{"i64", "i64", "i64"})

	// Collector.of and interface methods.
	inst("java/util/stream/Collector", "supplier", "()Ljava/util/function/Supplier;", "jc_collector_supplier", "i64", "i64")
	inst("java/util/stream/Collector", "accumulator", "()Ljava/util/function/BiConsumer;", "jc_collector_accumulator", "i64", "i64")
	inst("java/util/stream/Collector", "combiner", "()Ljava/util/function/BinaryOperator;", "jc_collector_combiner", "i64", "i64")
	inst("java/util/stream/Collector", "finisher", "()Ljava/util/function/Function;", "jc_collector_finisher", "i64", "i64")
	inst("java/util/stream/Collector", "characteristics", "()Ljava/util/Set;", "jc_collector_characteristics", "i64", "i64")
	stat("java/util/stream/Collector", "of", "(Ljava/util/function/Supplier;Ljava/util/function/BiConsumer;Ljava/util/function/BinaryOperator;[Ljava/util/stream/Collector$Characteristics;)Ljava/util/stream/Collector;", "jc_collector_of4", "i64", []string{"i64", "i64", "i64", "i64"})
	stat("java/util/stream/Collector", "of", "(Ljava/util/function/Supplier;Ljava/util/function/BiConsumer;Ljava/util/function/BinaryOperator;Ljava/util/function/Function;[Ljava/util/stream/Collector$Characteristics;)Ljava/util/stream/Collector;", "jc_collector_of5", "i64", []string{"i64", "i64", "i64", "i64", "i64"})

	// Spliterator API.
	inst("java/util/Spliterator", "tryAdvance", "(Ljava/util/function/Consumer;)Z", "jc_spliterator_tryAdvance", "i32", "i64", "i64")
	inst("java/util/Spliterator", "forEachRemaining", "(Ljava/util/function/Consumer;)V", "jc_spliterator_forEachRemaining", "void", "i64", "i64")
	inst("java/util/Spliterator", "trySplit", "()Ljava/util/Spliterator;", "jc_spliterator_trySplit", "i64", "i64")
	inst("java/util/Spliterator", "estimateSize", "()J", "jc_spliterator_estimateSize", "i64", "i64")
	inst("java/util/Spliterator", "getExactSizeIfKnown", "()J", "jc_spliterator_getExactSizeIfKnown", "i64", "i64")
	inst("java/util/Spliterator", "characteristics", "()I", "jc_spliterator_characteristics", "i32", "i64")
	inst("java/util/Spliterator", "hasCharacteristics", "(I)Z", "jc_spliterator_hasCharacteristics", "i32", "i64", "i32")
	inst("java/util/Spliterator", "getComparator", "()Ljava/util/Comparator;", "jc_spliterator_getComparator", "i64", "i64")
	inst("java/util/Spliterator$OfInt", "tryAdvance", "(Ljava/util/function/IntConsumer;)Z", "jc_spliterator_tryAdvance_int", "i32", "i64", "i64")
	inst("java/util/Spliterator$OfInt", "forEachRemaining", "(Ljava/util/function/IntConsumer;)V", "jc_spliterator_forEachRemaining_int", "void", "i64", "i64")
	inst("java/util/Spliterator$OfInt", "trySplit", "()Ljava/util/Spliterator$OfInt;", "jc_spliterator_trySplit_int", "i64", "i64")
	inst("java/util/Spliterator$OfInt", "tryAdvance", "(Ljava/util/function/Consumer;)Z", "jc_spliterator_tryAdvance", "i32", "i64", "i64")
	inst("java/util/Spliterator$OfInt", "forEachRemaining", "(Ljava/util/function/Consumer;)V", "jc_spliterator_forEachRemaining", "void", "i64", "i64")
	inst("java/util/Spliterator$OfLong", "tryAdvance", "(Ljava/util/function/LongConsumer;)Z", "jc_spliterator_tryAdvance_long", "i32", "i64", "i64")
	inst("java/util/Spliterator$OfLong", "forEachRemaining", "(Ljava/util/function/LongConsumer;)V", "jc_spliterator_forEachRemaining_long", "void", "i64", "i64")
	inst("java/util/Spliterator$OfLong", "trySplit", "()Ljava/util/Spliterator$OfLong;", "jc_spliterator_trySplit_long", "i64", "i64")
	inst("java/util/Spliterator$OfLong", "tryAdvance", "(Ljava/util/function/Consumer;)Z", "jc_spliterator_tryAdvance", "i32", "i64", "i64")
	inst("java/util/Spliterator$OfLong", "forEachRemaining", "(Ljava/util/function/Consumer;)V", "jc_spliterator_forEachRemaining", "void", "i64", "i64")
	inst("java/util/Spliterator$OfDouble", "tryAdvance", "(Ljava/util/function/DoubleConsumer;)Z", "jc_spliterator_tryAdvance_double", "i32", "i64", "i64")
	inst("java/util/Spliterator$OfDouble", "forEachRemaining", "(Ljava/util/function/DoubleConsumer;)V", "jc_spliterator_forEachRemaining_double", "void", "i64", "i64")
	inst("java/util/Spliterator$OfDouble", "trySplit", "()Ljava/util/Spliterator$OfDouble;", "jc_spliterator_trySplit_double", "i64", "i64")
	inst("java/util/Spliterator$OfDouble", "tryAdvance", "(Ljava/util/function/Consumer;)Z", "jc_spliterator_tryAdvance", "i32", "i64", "i64")
	inst("java/util/Spliterator$OfDouble", "forEachRemaining", "(Ljava/util/function/Consumer;)V", "jc_spliterator_forEachRemaining", "void", "i64", "i64")

	stat("java/util/Spliterators", "emptySpliterator", "()Ljava/util/Spliterator;", "jc_spliterators_empty_obj", "i64", nil)
	stat("java/util/Spliterators", "emptyIntSpliterator", "()Ljava/util/Spliterator$OfInt;", "jc_spliterators_empty_int", "i64", nil)
	stat("java/util/Spliterators", "emptyLongSpliterator", "()Ljava/util/Spliterator$OfLong;", "jc_spliterators_empty_long", "i64", nil)
	stat("java/util/Spliterators", "emptyDoubleSpliterator", "()Ljava/util/Spliterator$OfDouble;", "jc_spliterators_empty_double", "i64", nil)
	stat("java/util/Spliterators", "spliterator", "([Ljava/lang/Object;I)Ljava/util/Spliterator;", "jc_spliterators_array2", "i64", []string{"i64", "i32"}, "i32 0")
	stat("java/util/Spliterators", "spliterator", "([Ljava/lang/Object;III)Ljava/util/Spliterator;", "jc_spliterators_array4", "i64", []string{"i64", "i32", "i32", "i32"}, "i32 0")
	stat("java/util/Spliterators", "spliterator", "([II)Ljava/util/Spliterator$OfInt;", "jc_spliterators_array2", "i64", []string{"i64", "i32"}, "i32 1")
	stat("java/util/Spliterators", "spliterator", "([IIII)Ljava/util/Spliterator$OfInt;", "jc_spliterators_array4", "i64", []string{"i64", "i32", "i32", "i32"}, "i32 1")
	stat("java/util/Spliterators", "spliterator", "([JI)Ljava/util/Spliterator$OfLong;", "jc_spliterators_array2", "i64", []string{"i64", "i32"}, "i32 2")
	stat("java/util/Spliterators", "spliterator", "([JIII)Ljava/util/Spliterator$OfLong;", "jc_spliterators_array4", "i64", []string{"i64", "i32", "i32", "i32"}, "i32 2")
	stat("java/util/Spliterators", "spliterator", "([DI)Ljava/util/Spliterator$OfDouble;", "jc_spliterators_array2", "i64", []string{"i64", "i32"}, "i32 3")
	stat("java/util/Spliterators", "spliterator", "([DIII)Ljava/util/Spliterator$OfDouble;", "jc_spliterators_array4", "i64", []string{"i64", "i32", "i32", "i32"}, "i32 3")
	stat("java/util/Spliterators", "spliterator", "(Ljava/util/Collection;I)Ljava/util/Spliterator;", "jc_spliterators_collection", "i64", []string{"i64", "i32"})
	stat("java/util/Spliterators", "spliterator", "(Ljava/util/Iterator;JI)Ljava/util/Spliterator;", "jc_spliterators_iterator_src", "i64", []string{"i64", "i64", "i32"}, "i32 0")
	stat("java/util/Spliterators", "spliteratorUnknownSize", "(Ljava/util/Iterator;I)Ljava/util/Spliterator;", "jc_spliterators_iterator_unknown", "i64", []string{"i64", "i32"}, "i32 0")
	stat("java/util/Spliterators", "spliterator", "(Ljava/util/PrimitiveIterator$OfInt;JI)Ljava/util/Spliterator$OfInt;", "jc_spliterators_iterator_src", "i64", []string{"i64", "i64", "i32"}, "i32 1")
	stat("java/util/Spliterators", "spliteratorUnknownSize", "(Ljava/util/PrimitiveIterator$OfInt;I)Ljava/util/Spliterator$OfInt;", "jc_spliterators_iterator_unknown", "i64", []string{"i64", "i32"}, "i32 1")
	stat("java/util/Spliterators", "spliterator", "(Ljava/util/PrimitiveIterator$OfLong;JI)Ljava/util/Spliterator$OfLong;", "jc_spliterators_iterator_src", "i64", []string{"i64", "i64", "i32"}, "i32 2")
	stat("java/util/Spliterators", "spliteratorUnknownSize", "(Ljava/util/PrimitiveIterator$OfLong;I)Ljava/util/Spliterator$OfLong;", "jc_spliterators_iterator_unknown", "i64", []string{"i64", "i32"}, "i32 2")
	stat("java/util/Spliterators", "spliterator", "(Ljava/util/PrimitiveIterator$OfDouble;JI)Ljava/util/Spliterator$OfDouble;", "jc_spliterators_iterator_src", "i64", []string{"i64", "i64", "i32"}, "i32 3")
	stat("java/util/Spliterators", "spliteratorUnknownSize", "(Ljava/util/PrimitiveIterator$OfDouble;I)Ljava/util/Spliterator$OfDouble;", "jc_spliterators_iterator_unknown", "i64", []string{"i64", "i32"}, "i32 3")
	stat("java/util/Spliterators", "iterator", "(Ljava/util/Spliterator;)Ljava/util/Iterator;", "jc_spliterators_iterator", "i64", []string{"i64"})
	stat("java/util/Spliterators", "iterator", "(Ljava/util/Spliterator$OfInt;)Ljava/util/PrimitiveIterator$OfInt;", "jc_spliterators_iterator_int", "i64", []string{"i64"})
	stat("java/util/Spliterators", "iterator", "(Ljava/util/Spliterator$OfLong;)Ljava/util/PrimitiveIterator$OfLong;", "jc_spliterators_iterator_long", "i64", []string{"i64"})
	stat("java/util/Spliterators", "iterator", "(Ljava/util/Spliterator$OfDouble;)Ljava/util/PrimitiveIterator$OfDouble;", "jc_spliterators_iterator_double", "i64", []string{"i64"})

	// StreamSupport.
	stat("java/util/stream/StreamSupport", "stream", "(Ljava/util/Spliterator;Z)Ljava/util/stream/Stream;", "jc_streamsupport_stream", "i64", []string{"i64", "i32"})
	stat("java/util/stream/StreamSupport", "stream", "(Ljava/util/function/Supplier;IZ)Ljava/util/stream/Stream;", "jc_streamsupport_stream_supplier", "i64", []string{"i64", "i32", "i32"}, "i32 0")
	stat("java/util/stream/StreamSupport", "intStream", "(Ljava/util/Spliterator$OfInt;Z)Ljava/util/stream/IntStream;", "jc_streamsupport_intStream", "i64", []string{"i64", "i32"})
	stat("java/util/stream/StreamSupport", "intStream", "(Ljava/util/function/Supplier;IZ)Ljava/util/stream/IntStream;", "jc_streamsupport_stream_supplier", "i64", []string{"i64", "i32", "i32"}, "i32 1")
	stat("java/util/stream/StreamSupport", "longStream", "(Ljava/util/Spliterator$OfLong;Z)Ljava/util/stream/LongStream;", "jc_streamsupport_longStream", "i64", []string{"i64", "i32"})
	stat("java/util/stream/StreamSupport", "longStream", "(Ljava/util/function/Supplier;IZ)Ljava/util/stream/LongStream;", "jc_streamsupport_stream_supplier", "i64", []string{"i64", "i32", "i32"}, "i32 2")
	stat("java/util/stream/StreamSupport", "doubleStream", "(Ljava/util/Spliterator$OfDouble;Z)Ljava/util/stream/DoubleStream;", "jc_streamsupport_doubleStream", "i64", []string{"i64", "i32"})
	stat("java/util/stream/StreamSupport", "doubleStream", "(Ljava/util/function/Supplier;IZ)Ljava/util/stream/DoubleStream;", "jc_streamsupport_stream_supplier", "i64", []string{"i64", "i32", "i32"}, "i32 3")

	// Collection.spliterator.
	for _, owner := range []string{"java/util/ArrayList", "java/util/LinkedList", "java/util/ArrayDeque",
		"java/util/HashSet", "java/util/LinkedHashSet", "java/util/TreeSet", "java/util/EnumSet",
		"java/util/List", "java/util/Set", "java/util/Collection",
		"java/util/concurrent/CopyOnWriteArrayList", "java/util/concurrent/CopyOnWriteArraySet"} {
		inst(owner, "spliterator", "()Ljava/util/Spliterator;", "jc_coll_spliterator", "i64", "i64")
	}

	// PrimitiveIterator API.
	for _, owner := range []string{"java/util/PrimitiveIterator$OfInt"} {
		inst(owner, "nextInt", "()I", "jc_primiter_nextInt", "i32", "i64")
		inst(owner, "next", "()Ljava/lang/Object;", "jc_iter_next", "i64", "i64")
		inst(owner, "hasNext", "()Z", "jc_iter_hasNext", "i32", "i64")
		inst(owner, "remove", "()V", "jc_iter_remove", "void", "i64")
		inst(owner, "forEachRemaining", "(Ljava/util/function/IntConsumer;)V", "jc_primiter_forEachRemaining_int", "void", "i64", "i64")
	}
	for _, owner := range []string{"java/util/PrimitiveIterator$OfLong"} {
		inst(owner, "nextLong", "()J", "jc_primiter_nextLong", "i64", "i64")
		inst(owner, "next", "()Ljava/lang/Object;", "jc_iter_next", "i64", "i64")
		inst(owner, "hasNext", "()Z", "jc_iter_hasNext", "i32", "i64")
		inst(owner, "remove", "()V", "jc_iter_remove", "void", "i64")
		inst(owner, "forEachRemaining", "(Ljava/util/function/LongConsumer;)V", "jc_primiter_forEachRemaining_long", "void", "i64", "i64")
	}
	for _, owner := range []string{"java/util/PrimitiveIterator$OfDouble"} {
		inst(owner, "nextDouble", "()D", "jc_primiter_nextDouble", "i64", "i64")
		inst(owner, "next", "()Ljava/lang/Object;", "jc_iter_next", "i64", "i64")
		inst(owner, "hasNext", "()Z", "jc_iter_hasNext", "i32", "i64")
		inst(owner, "remove", "()V", "jc_iter_remove", "void", "i64")
		inst(owner, "forEachRemaining", "(Ljava/util/function/DoubleConsumer;)V", "jc_primiter_forEachRemaining_double", "void", "i64", "i64")
	}
	inst("java/util/Iterator", "forEachRemaining", "(Ljava/util/function/Consumer;)V", "jc_iter_forEachRemaining", "void", "i64", "i64")

	// Summary statistics.
	inst("java/util/IntSummaryStatistics", "<init>", "()V", "jc_intstats_init", "void", "i64")
	inst("java/util/IntSummaryStatistics", "<init>", "(JIIJ)V", "jc_intstats_init4", "void", "i64", "i64", "i32", "i32", "i64")
	inst("java/util/IntSummaryStatistics", "accept", "(I)V", "jc_intstats_accept", "void", "i64", "i32")
	inst("java/util/IntSummaryStatistics", "combine", "(Ljava/util/IntSummaryStatistics;)V", "jc_intstats_combine", "void", "i64", "i64")
	inst("java/util/IntSummaryStatistics", "getCount", "()J", "jc_intstats_count", "i64", "i64")
	inst("java/util/IntSummaryStatistics", "getSum", "()J", "jc_intstats_sum", "i64", "i64")
	inst("java/util/IntSummaryStatistics", "getMin", "()I", "jc_intstats_min", "i32", "i64")
	inst("java/util/IntSummaryStatistics", "getMax", "()I", "jc_intstats_max", "i32", "i64")
	inst("java/util/IntSummaryStatistics", "getAverage", "()D", "jc_intstats_avg", "i64", "i64")
	inst("java/util/IntSummaryStatistics", "toString", "()Ljava/lang/String;", "jc_intstats_toString", "i64", "i64")
	inst("java/util/LongSummaryStatistics", "<init>", "()V", "jc_longstats_init", "void", "i64")
	inst("java/util/LongSummaryStatistics", "<init>", "(JJJJ)V", "jc_longstats_init4", "void", "i64", "i64", "i64", "i64", "i64")
	inst("java/util/LongSummaryStatistics", "accept", "(I)V", "jc_longstats_accept_int", "void", "i64", "i32")
	inst("java/util/LongSummaryStatistics", "accept", "(J)V", "jc_longstats_accept", "void", "i64", "i64")
	inst("java/util/LongSummaryStatistics", "combine", "(Ljava/util/LongSummaryStatistics;)V", "jc_longstats_combine", "void", "i64", "i64")
	inst("java/util/LongSummaryStatistics", "getCount", "()J", "jc_longstats_count", "i64", "i64")
	inst("java/util/LongSummaryStatistics", "getSum", "()J", "jc_longstats_sum", "i64", "i64")
	inst("java/util/LongSummaryStatistics", "getMin", "()J", "jc_longstats_min", "i64", "i64")
	inst("java/util/LongSummaryStatistics", "getMax", "()J", "jc_longstats_max", "i64", "i64")
	inst("java/util/LongSummaryStatistics", "getAverage", "()D", "jc_longstats_avg", "i64", "i64")
	inst("java/util/LongSummaryStatistics", "toString", "()Ljava/lang/String;", "jc_longstats_toString", "i64", "i64")
	inst("java/util/DoubleSummaryStatistics", "<init>", "()V", "jc_doublestats_init", "void", "i64")
	inst("java/util/DoubleSummaryStatistics", "<init>", "(JDDD)V", "jc_doublestats_init4", "void", "i64", "i64", "i64", "i64", "i64")
	inst("java/util/DoubleSummaryStatistics", "accept", "(D)V", "jc_doublestats_accept", "void", "i64", "i64")
	inst("java/util/DoubleSummaryStatistics", "combine", "(Ljava/util/DoubleSummaryStatistics;)V", "jc_doublestats_combine", "void", "i64", "i64")
	inst("java/util/DoubleSummaryStatistics", "getCount", "()J", "jc_doublestats_count", "i64", "i64")
	inst("java/util/DoubleSummaryStatistics", "getSum", "()D", "jc_doublestats_sum", "i64", "i64")
	inst("java/util/DoubleSummaryStatistics", "getMin", "()D", "jc_doublestats_min", "i64", "i64")
	inst("java/util/DoubleSummaryStatistics", "getMax", "()D", "jc_doublestats_max", "i64", "i64")
	inst("java/util/DoubleSummaryStatistics", "getAverage", "()D", "jc_doublestats_avg", "i64", "i64")
	inst("java/util/DoubleSummaryStatistics", "toString", "()Ljava/lang/String;", "jc_doublestats_toString", "i64", "i64")

	// OptionalInt / OptionalLong / OptionalDouble.
	optInt := []string{"java/util/OptionalInt"}
	for _, owner := range optInt {
		stat(owner, "empty", "()Ljava/util/OptionalInt;", "jc_optint_empty", "i64", nil)
		stat(owner, "of", "(I)Ljava/util/OptionalInt;", "jc_optint_of", "i64", []string{"i32"})
		inst(owner, "isPresent", "()Z", "jc_optint_isPresent", "i32", "i64")
		inst(owner, "isEmpty", "()Z", "jc_optint_isEmpty", "i32", "i64")
		inst(owner, "getAsInt", "()I", "jc_optint_get", "i32", "i64")
		inst(owner, "orElse", "(I)I", "jc_optint_orElse", "i32", "i64", "i32")
		inst(owner, "orElseGet", "(Ljava/util/function/IntSupplier;)I", "jc_optint_orElseGet", "i32", "i64", "i64")
		inst(owner, "ifPresent", "(Ljava/util/function/IntConsumer;)V", "jc_optint_ifPresent", "void", "i64", "i64")
		inst(owner, "orElseThrow", "()I", "jc_optint_orElseThrow", "i32", "i64")
		inst(owner, "stream", "()Ljava/util/stream/IntStream;", "jc_optint_stream", "i64", "i64")
		inst(owner, "toString", "()Ljava/lang/String;", "jc_optint_toString", "i64", "i64")
		inst(owner, "equals", "(Ljava/lang/Object;)Z", "jc_optint_equals", "i32", "i64", "i64")
		inst(owner, "hashCode", "()I", "jc_optint_hashCode", "i32", "i64")
	}
	for _, owner := range []string{"java/util/OptionalLong"} {
		stat(owner, "empty", "()Ljava/util/OptionalLong;", "jc_optlong_empty", "i64", nil)
		stat(owner, "of", "(J)Ljava/util/OptionalLong;", "jc_optlong_of", "i64", []string{"i64"})
		inst(owner, "isPresent", "()Z", "jc_optlong_isPresent", "i32", "i64")
		inst(owner, "isEmpty", "()Z", "jc_optlong_isEmpty", "i32", "i64")
		inst(owner, "getAsLong", "()J", "jc_optlong_get", "i64", "i64")
		inst(owner, "orElse", "(J)J", "jc_optlong_orElse", "i64", "i64", "i64")
		inst(owner, "orElseGet", "(Ljava/util/function/LongSupplier;)J", "jc_optlong_orElseGet", "i64", "i64", "i64")
		inst(owner, "ifPresent", "(Ljava/util/function/LongConsumer;)V", "jc_optlong_ifPresent", "void", "i64", "i64")
		inst(owner, "orElseThrow", "()J", "jc_optlong_orElseThrow", "i64", "i64")
		inst(owner, "stream", "()Ljava/util/stream/LongStream;", "jc_optlong_stream", "i64", "i64")
		inst(owner, "toString", "()Ljava/lang/String;", "jc_optlong_toString", "i64", "i64")
		inst(owner, "equals", "(Ljava/lang/Object;)Z", "jc_optlong_equals", "i32", "i64", "i64")
		inst(owner, "hashCode", "()I", "jc_optlong_hashCode", "i32", "i64")
	}
	for _, owner := range []string{"java/util/OptionalDouble"} {
		stat(owner, "empty", "()Ljava/util/OptionalDouble;", "jc_optdouble_empty", "i64", nil)
		stat(owner, "of", "(D)Ljava/util/OptionalDouble;", "jc_optdouble_of", "i64", []string{"i64"})
		inst(owner, "isPresent", "()Z", "jc_optdouble_isPresent", "i32", "i64")
		inst(owner, "isEmpty", "()Z", "jc_optdouble_isEmpty", "i32", "i64")
		inst(owner, "getAsDouble", "()D", "jc_optdouble_get", "i64", "i64")
		inst(owner, "orElse", "(D)D", "jc_optdouble_orElse", "i64", "i64", "i64")
		inst(owner, "orElseGet", "(Ljava/util/function/DoubleSupplier;)D", "jc_optdouble_orElseGet", "i64", "i64", "i64")
		inst(owner, "ifPresent", "(Ljava/util/function/DoubleConsumer;)V", "jc_optdouble_ifPresent", "void", "i64", "i64")
		inst(owner, "orElseThrow", "()D", "jc_optdouble_orElseThrow", "i64", "i64")
		inst(owner, "stream", "()Ljava/util/stream/DoubleStream;", "jc_optdouble_stream", "i64", "i64")
		inst(owner, "toString", "()Ljava/lang/String;", "jc_optdouble_toString", "i64", "i64")
		inst(owner, "equals", "(Ljava/lang/Object;)Z", "jc_optdouble_equals", "i32", "i64", "i64")
		inst(owner, "hashCode", "()I", "jc_optdouble_hashCode", "i32", "i64")
	}
}
