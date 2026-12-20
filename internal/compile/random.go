package compile

import "strings"

// java.util.random RandomGenerator and jdk.random provider algorithms.
// The bit-exact provider implementations and factory dispatch live in
// runtime/jc_randomgen.c and runtime/jc_randomzig.c.

var randomReq = []string{
	"java/lang/Object", "java/lang/String", "java/lang/Class",
	"java/lang/IllegalArgumentException", "java/lang/NullPointerException",
	"java/lang/IllegalStateException", "java/math/BigInteger",
	"java/util/random/RandomGenerator",
	"java/util/random/RandomGenerator$StreamableGenerator",
	"java/util/random/RandomGenerator$SplittableGenerator",
	"java/util/random/RandomGenerator$JumpableGenerator",
	"java/util/random/RandomGenerator$LeapableGenerator",
	"java/util/random/RandomGenerator$ArbitrarilyJumpableGenerator",
	"java/util/random/RandomGeneratorFactory",
	"jdk/random/L32X64MixRandom",
	"jdk/random/L64X128MixRandom",
	"jdk/random/L64X128StarStarRandom",
	"jdk/random/L64X256MixRandom",
	"jdk/random/L64X1024MixRandom",
	"jdk/random/L128X128MixRandom",
	"jdk/random/L128X256MixRandom",
	"jdk/random/L128X1024MixRandom",
	"jdk/random/Xoroshiro128PlusPlus",
	"jdk/random/Xoshiro256PlusPlus",
	"java/util/stream/Stream", "java/util/stream/IntStream",
	"java/util/stream/LongStream", "java/util/stream/DoubleStream",
	"[Ljava/lang/Object;", "[B",
	"java/util/function/IntSupplier", "java/util/function/LongSupplier",
	"java/util/function/DoubleSupplier",
	"jc/RandomIntSupplier", "jc/RandomLongSupplier", "jc/RandomDoubleSupplier",
}

var randomInterfaces = []string{
	"java/util/random/RandomGenerator",
	"java/util/random/RandomGenerator$StreamableGenerator",
	"java/util/random/RandomGenerator$SplittableGenerator",
	"java/util/random/RandomGenerator$JumpableGenerator",
	"java/util/random/RandomGenerator$LeapableGenerator",
	"java/util/random/RandomGenerator$ArbitrarilyJumpableGenerator",
}

var randomAlgorithms = []string{
	"jdk/random/L32X64MixRandom",
	"jdk/random/L64X128MixRandom",
	"jdk/random/L64X128StarStarRandom",
	"jdk/random/L64X256MixRandom",
	"jdk/random/L64X1024MixRandom",
	"jdk/random/L128X128MixRandom",
	"jdk/random/L128X256MixRandom",
	"jdk/random/L128X1024MixRandom",
	"jdk/random/Xoroshiro128PlusPlus",
	"jdk/random/Xoshiro256PlusPlus",
}

func init() {
	rgMethods := [][2]string{
		{"isDeprecated", "()Z"},
		{"nextBoolean", "()Z"},
		{"nextBytes", "([B)V"},
		{"nextFloat", "()F"},
		{"nextFloat", "(F)F"},
		{"nextFloat", "(FF)F"},
		{"nextDouble", "()D"},
		{"nextDouble", "(D)D"},
		{"nextDouble", "(DD)D"},
		{"nextInt", "()I"},
		{"nextInt", "(I)I"},
		{"nextInt", "(II)I"},
		{"nextLong", "()J"},
		{"nextLong", "(J)J"},
		{"nextLong", "(JJ)J"},
		{"nextGaussian", "()D"},
		{"nextGaussian", "(DD)D"},
		{"nextExponential", "()D"},
		{"doubles", "()Ljava/util/stream/DoubleStream;"},
		{"doubles", "(DD)Ljava/util/stream/DoubleStream;"},
		{"doubles", "(J)Ljava/util/stream/DoubleStream;"},
		{"doubles", "(JDD)Ljava/util/stream/DoubleStream;"},
		{"ints", "()Ljava/util/stream/IntStream;"},
		{"ints", "(II)Ljava/util/stream/IntStream;"},
		{"ints", "(J)Ljava/util/stream/IntStream;"},
		{"ints", "(JII)Ljava/util/stream/IntStream;"},
		{"longs", "()Ljava/util/stream/LongStream;"},
		{"longs", "(JJ)Ljava/util/stream/LongStream;"},
		{"longs", "(J)Ljava/util/stream/LongStream;"},
		{"longs", "(JJJ)Ljava/util/stream/LongStream;"},
	}
	lxmMethods := [][2]string{
		{"split", "()Ljava/util/random/RandomGenerator$SplittableGenerator;"},
		{"split", "(Ljava/util/random/RandomGenerator$SplittableGenerator;)Ljava/util/random/RandomGenerator$SplittableGenerator;"},
		{"split", "(Ljava/util/random/RandomGenerator$SplittableGenerator;J)Ljava/util/random/RandomGenerator$SplittableGenerator;"},
	}
	jumpMethods := [][2]string{
		{"copy", "()Ljava/util/random/RandomGenerator$JumpableGenerator;"},
		{"copy", "()Ljava/util/random/RandomGenerator$LeapableGenerator;"},
		{"jump", "()V"},
		{"jumpDistance", "()D"},
		{"leap", "()V"},
		{"leapDistance", "()D"},
	}

	for name, def := range map[string]builtinDef{
		"java/util/random/RandomGenerator":                              {Name: "java/util/random/RandomGenerator", Super: "java/lang/Object", IsIface: true, Size: 8, Methods: rgMethods},
		"java/util/random/RandomGenerator$StreamableGenerator":          {Name: "java/util/random/RandomGenerator$StreamableGenerator", Super: "java/lang/Object", IsIface: true, Size: 8, Methods: rgMethods},
		"java/util/random/RandomGenerator$SplittableGenerator":          {Name: "java/util/random/RandomGenerator$SplittableGenerator", Super: "java/lang/Object", IsIface: true, Size: 8, Methods: append(append([][2]string{}, rgMethods...), lxmMethods...)},
		"java/util/random/RandomGenerator$JumpableGenerator":            {Name: "java/util/random/RandomGenerator$JumpableGenerator", Super: "java/lang/Object", IsIface: true, Size: 8, Methods: append(append([][2]string{}, rgMethods...), jumpMethods...)},
		"java/util/random/RandomGenerator$LeapableGenerator":            {Name: "java/util/random/RandomGenerator$LeapableGenerator", Super: "java/lang/Object", IsIface: true, Size: 8, Methods: append(append([][2]string{}, rgMethods...), jumpMethods...)},
		"java/util/random/RandomGenerator$ArbitrarilyJumpableGenerator": {Name: "java/util/random/RandomGenerator$ArbitrarilyJumpableGenerator", Super: "java/lang/Object", IsIface: true, Size: 8, Methods: append(append([][2]string{}, rgMethods...), jumpMethods...)},
		"java/util/random/RandomGeneratorFactory": {Name: "java/util/random/RandomGeneratorFactory", Super: "java/lang/Object", Size: 16, Methods: [][2]string{
			{"name", "()Ljava/lang/String;"},
			{"group", "()Ljava/lang/String;"},
			{"stateBits", "()I"},
			{"equidistribution", "()I"},
			{"period", "()Ljava/math/BigInteger;"},
			{"isStatistical", "()Z"}, {"isStochastic", "()Z"}, {"isHardware", "()Z"},
			{"isArbitrarilyJumpable", "()Z"}, {"isJumpable", "()Z"}, {"isLeapable", "()Z"},
			{"isSplittable", "()Z"}, {"isStreamable", "()Z"}, {"isDeprecated", "()Z"},
			{"create", "()Ljava/util/random/RandomGenerator;"},
			{"create", "(J)Ljava/util/random/RandomGenerator;"},
			{"create", "([B)Ljava/util/random/RandomGenerator;"},
		}},
		"jdk/random/L32X64MixRandom":       {Name: "jdk/random/L32X64MixRandom", Super: "java/lang/Object", Size: 40, Methods: append(append(append([][2]string{}, rgMethods...), lxmMethods...), [][2]string{{"nextInt", "()I"}, {"nextLong", "()J"}, {"<init>", "(IIII)V"}, {"<init>", "(J)V"}, {"<init>", "()V"}, {"<init>", "([B)V"}}...)},
		"jdk/random/L64X128MixRandom":      {Name: "jdk/random/L64X128MixRandom", Super: "java/lang/Object", Size: 40, Methods: append(append(append([][2]string{}, rgMethods...), lxmMethods...), [][2]string{{"nextLong", "()J"}, {"<init>", "(JJJJ)V"}, {"<init>", "(J)V"}, {"<init>", "()V"}, {"<init>", "([B)V"}}...)},
		"jdk/random/L64X128StarStarRandom": {Name: "jdk/random/L64X128StarStarRandom", Super: "java/lang/Object", Size: 40, Methods: append(append(append([][2]string{}, rgMethods...), lxmMethods...), [][2]string{{"nextLong", "()J"}, {"<init>", "(JJJJ)V"}, {"<init>", "(J)V"}, {"<init>", "()V"}, {"<init>", "([B)V"}}...)},
		"jdk/random/L64X256MixRandom":      {Name: "jdk/random/L64X256MixRandom", Super: "java/lang/Object", Size: 56, Methods: append(append(append([][2]string{}, rgMethods...), lxmMethods...), [][2]string{{"nextLong", "()J"}, {"<init>", "(JJJJJJ)V"}, {"<init>", "(J)V"}, {"<init>", "()V"}, {"<init>", "([B)V"}}...)},
		"jdk/random/L64X1024MixRandom":     {Name: "jdk/random/L64X1024MixRandom", Super: "java/lang/Object", Size: 160, Methods: append(append(append([][2]string{}, rgMethods...), lxmMethods...), [][2]string{{"nextLong", "()J"}, {"<init>", "(J)V"}, {"<init>", "()V"}, {"<init>", "([B)V"}}...)},
		"jdk/random/L128X128MixRandom":     {Name: "jdk/random/L128X128MixRandom", Super: "java/lang/Object", Size: 56, Methods: append(append(append([][2]string{}, rgMethods...), lxmMethods...), [][2]string{{"nextLong", "()J"}, {"<init>", "(JJJJJJ)V"}, {"<init>", "(J)V"}, {"<init>", "()V"}, {"<init>", "([B)V"}}...)},
		"jdk/random/L128X256MixRandom":     {Name: "jdk/random/L128X256MixRandom", Super: "java/lang/Object", Size: 72, Methods: append(append(append([][2]string{}, rgMethods...), lxmMethods...), [][2]string{{"nextLong", "()J"}, {"<init>", "(JJJJJJJJ)V"}, {"<init>", "(J)V"}, {"<init>", "()V"}, {"<init>", "([B)V"}}...)},
		"jdk/random/L128X1024MixRandom":    {Name: "jdk/random/L128X1024MixRandom", Super: "java/lang/Object", Size: 176, Methods: append(append(append([][2]string{}, rgMethods...), lxmMethods...), [][2]string{{"nextLong", "()J"}, {"<init>", "(J)V"}, {"<init>", "()V"}, {"<init>", "([B)V"}}...)},
		"jdk/random/Xoroshiro128PlusPlus":  {Name: "jdk/random/Xoroshiro128PlusPlus", Super: "java/lang/Object", Size: 24, Methods: append(append(append([][2]string{}, rgMethods...), jumpMethods...), [][2]string{{"nextLong", "()J"}, {"<init>", "(JJ)V"}, {"<init>", "(J)V"}, {"<init>", "()V"}, {"<init>", "([B)V"}}...)},
		"jdk/random/Xoshiro256PlusPlus":    {Name: "jdk/random/Xoshiro256PlusPlus", Super: "java/lang/Object", Size: 40, Methods: append(append(append([][2]string{}, rgMethods...), jumpMethods...), [][2]string{{"nextLong", "()J"}, {"<init>", "(JJJJ)V"}, {"<init>", "(J)V"}, {"<init>", "()V"}, {"<init>", "([B)V"}}...)},
		"jc/RandomIntSupplier":             {Name: "jc/RandomIntSupplier", Super: "java/lang/Object", Size: 32},
		"jc/RandomLongSupplier":            {Name: "jc/RandomLongSupplier", Super: "java/lang/Object", Size: 32},
		"jc/RandomDoubleSupplier":          {Name: "jc/RandomDoubleSupplier", Super: "java/lang/Object", Size: 32},
	} {
		builtinDefs[name] = def
	}

	builtinIfaces["java/util/random/RandomGenerator$StreamableGenerator"] = []string{"java/util/random/RandomGenerator"}
	builtinIfaces["java/util/random/RandomGenerator$SplittableGenerator"] = []string{"java/util/random/RandomGenerator$StreamableGenerator", "java/util/random/RandomGenerator"}
	builtinIfaces["java/util/random/RandomGenerator$JumpableGenerator"] = []string{"java/util/random/RandomGenerator$StreamableGenerator", "java/util/random/RandomGenerator"}
	builtinIfaces["java/util/random/RandomGenerator$LeapableGenerator"] = []string{"java/util/random/RandomGenerator$JumpableGenerator", "java/util/random/RandomGenerator$StreamableGenerator", "java/util/random/RandomGenerator"}
	builtinIfaces["java/util/random/RandomGenerator$ArbitrarilyJumpableGenerator"] = []string{"java/util/random/RandomGenerator$LeapableGenerator", "java/util/random/RandomGenerator$JumpableGenerator", "java/util/random/RandomGenerator$StreamableGenerator", "java/util/random/RandomGenerator"}
	for _, alg := range randomAlgorithms {
		if strings.Contains(alg, "MixRandom") {
			builtinIfaces[alg] = []string{"java/util/random/RandomGenerator$SplittableGenerator", "java/util/random/RandomGenerator$StreamableGenerator", "java/util/random/RandomGenerator"}
		} else {
			builtinIfaces[alg] = []string{"java/util/random/RandomGenerator$LeapableGenerator", "java/util/random/RandomGenerator$JumpableGenerator", "java/util/random/RandomGenerator$StreamableGenerator", "java/util/random/RandomGenerator"}
		}
	}
	builtinIfaces["jc/RandomIntSupplier"] = []string{"java/util/function/IntSupplier"}
	builtinIfaces["jc/RandomLongSupplier"] = []string{"java/util/function/LongSupplier"}
	builtinIfaces["jc/RandomDoubleSupplier"] = []string{"java/util/function/DoubleSupplier"}

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if len(in.Requires) == 0 {
			in.Requires = randomReq
		}
		registerRuntimeDecl(in)
		intrinsics[intKey(owner, name, desc)] = in
	}
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true})
	}
	stat := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params})
	}

	addCommon := func(owner string) {
		inst(owner, "isDeprecated", "()Z", "jc_rg_is_deprecated", "i32")
		inst(owner, "nextBoolean", "()Z", "jc_rg_nextBoolean", "i32")
		inst(owner, "nextBytes", "([B)V", "jc_rg_nextBytes", "void", "i64")
		inst(owner, "nextFloat", "()F", "jc_rg_nextFloat", "i64")
		inst(owner, "nextFloat", "(F)F", "jc_rg_nextFloat_bound", "i64", "i64")
		inst(owner, "nextFloat", "(FF)F", "jc_rg_nextFloat_range", "i64", "i64", "i64")
		inst(owner, "nextDouble", "()D", "jc_rg_nextDouble", "i64")
		inst(owner, "nextDouble", "(D)D", "jc_rg_nextDouble_bound", "i64", "i64")
		inst(owner, "nextDouble", "(DD)D", "jc_rg_nextDouble_range", "i64", "i64", "i64")
		inst(owner, "nextInt", "()I", "jc_rg_nextInt", "i32")
		inst(owner, "nextInt", "(I)I", "jc_rg_nextInt_bound", "i32", "i32")
		inst(owner, "nextInt", "(II)I", "jc_rg_nextInt_range", "i32", "i32", "i32")
		inst(owner, "nextLong", "()J", "jc_rg_nextLong", "i64")
		inst(owner, "nextLong", "(J)J", "jc_rg_nextLong_bound", "i64", "i64")
		inst(owner, "nextLong", "(JJ)J", "jc_rg_nextLong_range", "i64", "i64", "i64")
		inst(owner, "nextGaussian", "()D", "jc_rg_nextGaussian", "i64")
		inst(owner, "nextGaussian", "(DD)D", "jc_rg_nextGaussian_scale", "i64", "i64", "i64")
		inst(owner, "nextExponential", "()D", "jc_rg_nextExponential", "i64")
		inst(owner, "ints", "()Ljava/util/stream/IntStream;", "jc_rg_ints0", "i64")
		inst(owner, "ints", "(II)Ljava/util/stream/IntStream;", "jc_rg_ints_range", "i64", "i32", "i32")
		inst(owner, "ints", "(J)Ljava/util/stream/IntStream;", "jc_rg_ints_size", "i64", "i64")
		inst(owner, "ints", "(JII)Ljava/util/stream/IntStream;", "jc_rg_ints_size_range", "i64", "i64", "i32", "i32")
		inst(owner, "longs", "()Ljava/util/stream/LongStream;", "jc_rg_longs0", "i64")
		inst(owner, "longs", "(JJ)Ljava/util/stream/LongStream;", "jc_rg_longs_range", "i64", "i64", "i64")
		inst(owner, "longs", "(J)Ljava/util/stream/LongStream;", "jc_rg_longs_size", "i64", "i64")
		inst(owner, "longs", "(JJJ)Ljava/util/stream/LongStream;", "jc_rg_longs_size_range", "i64", "i64", "i64", "i64")
		inst(owner, "doubles", "()Ljava/util/stream/DoubleStream;", "jc_rg_doubles0", "i64")
		inst(owner, "doubles", "(DD)Ljava/util/stream/DoubleStream;", "jc_rg_doubles_range", "i64", "i64", "i64")
		inst(owner, "doubles", "(J)Ljava/util/stream/DoubleStream;", "jc_rg_doubles_size", "i64", "i64")
		inst(owner, "doubles", "(JDD)Ljava/util/stream/DoubleStream;", "jc_rg_doubles_size_range", "i64", "i64", "i64", "i64")
	}
	addSplit := func(owner string) {
		inst(owner, "split", "()Ljava/util/random/RandomGenerator$SplittableGenerator;", "jc_rg_split", "i64")
		inst(owner, "split", "(Ljava/util/random/RandomGenerator$SplittableGenerator;)Ljava/util/random/RandomGenerator$SplittableGenerator;", "jc_rg_split_source", "i64", "i64")
		inst(owner, "split", "(Ljava/util/random/RandomGenerator$SplittableGenerator;J)Ljava/util/random/RandomGenerator$SplittableGenerator;", "jc_rg_split_brine", "i64", "i64", "i64")
	}
	addJump := func(owner string) {
		for _, d := range []string{"()Ljava/util/random/RandomGenerator$JumpableGenerator;", "()Ljava/util/random/RandomGenerator$LeapableGenerator;"} {
			inst(owner, "copy", d, "jc_rg_copy", "i64")
		}
		inst(owner, "jump", "()V", "jc_rg_jump", "void")
		inst(owner, "jumpDistance", "()D", "jc_rg_jumpDistance", "i64")
		inst(owner, "leap", "()V", "jc_rg_leap", "void")
		inst(owner, "leapDistance", "()D", "jc_rg_leapDistance", "i64")
	}

	for _, iface := range randomInterfaces {
		addCommon(iface)
	}
	for _, iface := range []string{
		"java/util/random/RandomGenerator$SplittableGenerator",
		"java/util/random/RandomGenerator$StreamableGenerator",
		"java/util/random/RandomGenerator$JumpableGenerator",
		"java/util/random/RandomGenerator$LeapableGenerator",
		"java/util/random/RandomGenerator$ArbitrarilyJumpableGenerator",
	} {
		addSplit(iface)
	}
	for _, iface := range []string{
		"java/util/random/RandomGenerator$JumpableGenerator",
		"java/util/random/RandomGenerator$LeapableGenerator",
		"java/util/random/RandomGenerator$ArbitrarilyJumpableGenerator",
	} {
		addJump(iface)
	}

	// Static constructors on the RandomGenerator interfaces.
	add("java/util/random/RandomGenerator", "of", "(Ljava/lang/String;)Ljava/util/random/RandomGenerator;",
		&Intrinsic{Sym: "jc_rg_of_cat", Ret: "i64", Params: []string{"i64", "i32"}, Extra: []string{"i32 0"}})
	stat("java/util/random/RandomGenerator", "getDefault", "()Ljava/util/random/RandomGenerator;", "jc_rg_default_generator", "i64")

	type ifaceOf struct {
		owner string
		ret   string
		cat   int
	}
	for _, io := range []ifaceOf{
		{"java/util/random/RandomGenerator$StreamableGenerator", "Ljava/util/random/RandomGenerator$StreamableGenerator;", 1},
		{"java/util/random/RandomGenerator$SplittableGenerator", "Ljava/util/random/RandomGenerator$SplittableGenerator;", 2},
		{"java/util/random/RandomGenerator$JumpableGenerator", "Ljava/util/random/RandomGenerator$JumpableGenerator;", 3},
		{"java/util/random/RandomGenerator$LeapableGenerator", "Ljava/util/random/RandomGenerator$LeapableGenerator;", 4},
		{"java/util/random/RandomGenerator$ArbitrarilyJumpableGenerator", "Ljava/util/random/RandomGenerator$ArbitrarilyJumpableGenerator;", 5},
	} {
		desc := "(Ljava/lang/String;)" + io.ret
		add(io.owner, "of", desc,
			&Intrinsic{Sym: "jc_rg_of_cat", Ret: "i64", Params: []string{"i64", "i32"}, Extra: []string{"i32 " + string(rune('0'+io.cat))}})
	}

	// Providers.
	for i, owner := range randomAlgorithms {
		addCommon(owner)
		if strings.Contains(owner, "MixRandom") {
			addSplit(owner)
		} else {
			addJump(owner)
		}
		if i >= 0 {
			_ = i
		}
		switch owner {
		case "jdk/random/L32X64MixRandom":
			inst(owner, "<init>", "(IIII)V", "jc_rg_init4i", "void", "i32", "i32", "i32", "i32")
		case "jdk/random/L64X128MixRandom", "jdk/random/L64X128StarStarRandom":
			inst(owner, "<init>", "(JJJJ)V", "jc_rg_l64x128_init4l", "void", "i64", "i64", "i64", "i64")
		case "jdk/random/L64X256MixRandom":
			inst(owner, "<init>", "(JJJJJJ)V", "jc_rg_l64x256_init6l", "void", "i64", "i64", "i64", "i64", "i64", "i64")
		case "jdk/random/L64X1024MixRandom":
			inst(owner, "<init>", "("+strings.Repeat("J", 18)+")V", "jc_rg_l64x1024_init18l", "void", strings.Split(strings.Trim(strings.Repeat("i64,", 18), ","), ",")...)
		case "jdk/random/L128X128MixRandom":
			inst(owner, "<init>", "(JJJJJJ)V", "jc_rg_l128x128_init6l", "void", "i64", "i64", "i64", "i64", "i64", "i64")
		case "jdk/random/L128X256MixRandom":
			inst(owner, "<init>", "(JJJJJJJJ)V", "jc_rg_l128x256_init8l", "void", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64")
		case "jdk/random/L128X1024MixRandom":
			inst(owner, "<init>", "("+strings.Repeat("J", 20)+")V", "jc_rg_l128x1024_init20l", "void", strings.Split(strings.Trim(strings.Repeat("i64,", 20), ","), ",")...)
		case "jdk/random/Xoroshiro128PlusPlus":
			inst(owner, "<init>", "(JJ)V", "jc_rg_xoroshiro_init2l", "void", "i64", "i64")
		case "jdk/random/Xoshiro256PlusPlus":
			inst(owner, "<init>", "(JJJJ)V", "jc_rg_xoshiro_init4l", "void", "i64", "i64", "i64", "i64")
		}
		inst(owner, "<init>", "(J)V", "jc_rg_init_seed", "void", "i64")
		inst(owner, "<init>", "()V", "jc_rg_init_default", "void")
		inst(owner, "<init>", "([B)V", "jc_rg_init_bytes", "void", "i64")
	}

	// RandomGeneratorFactory.
	factory := "java/util/random/RandomGeneratorFactory"
	stat(factory, "of", "(Ljava/lang/String;)Ljava/util/random/RandomGeneratorFactory;", "jc_rg_factory_of", "i64", "i64")
	stat(factory, "getDefault", "()Ljava/util/random/RandomGeneratorFactory;", "jc_rg_factory_getDefault", "i64")
	stat(factory, "all", "()Ljava/util/stream/Stream;", "jc_rg_factory_all", "i64")
	inst(factory, "name", "()Ljava/lang/String;", "jc_rg_factory_name", "i64")
	inst(factory, "group", "()Ljava/lang/String;", "jc_rg_factory_group", "i64")
	inst(factory, "stateBits", "()I", "jc_rg_factory_stateBits", "i32")
	inst(factory, "equidistribution", "()I", "jc_rg_factory_equidistribution", "i32")
	inst(factory, "period", "()Ljava/math/BigInteger;", "jc_rg_factory_period", "i64")
	inst(factory, "isStatistical", "()Z", "jc_rg_factory_isStatistical", "i32")
	inst(factory, "isStochastic", "()Z", "jc_rg_factory_isStochastic", "i32")
	inst(factory, "isHardware", "()Z", "jc_rg_factory_isHardware", "i32")
	inst(factory, "isArbitrarilyJumpable", "()Z", "jc_rg_factory_isArbitrarilyJumpable", "i32")
	inst(factory, "isJumpable", "()Z", "jc_rg_factory_isJumpable", "i32")
	inst(factory, "isLeapable", "()Z", "jc_rg_factory_isLeapable", "i32")
	inst(factory, "isSplittable", "()Z", "jc_rg_factory_isSplittable", "i32")
	inst(factory, "isStreamable", "()Z", "jc_rg_factory_isStreamable", "i32")
	inst(factory, "isDeprecated", "()Z", "jc_rg_factory_isDeprecated", "i32")
	inst(factory, "create", "()Ljava/util/random/RandomGenerator;", "jc_rg_factory_create", "i64")
	inst(factory, "create", "(J)Ljava/util/random/RandomGenerator;", "jc_rg_factory_create_seed", "i64", "i64")
	inst(factory, "create", "([B)Ljava/util/random/RandomGenerator;", "jc_rg_factory_create_bytes", "i64", "i64")
	// Unchecked-erasure bridge descriptors some call sites use.
	inst(factory, "create", "()Ljava/util/random/RandomGenerator$SplittableGenerator;", "jc_rg_factory_create", "i64")
	inst(factory, "create", "(J)Ljava/util/random/RandomGenerator$SplittableGenerator;", "jc_rg_factory_create_seed", "i64", "i64")

	_ = add
}
