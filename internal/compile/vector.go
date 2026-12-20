package compile

import "fmt"

// jdk.incubator.vector Vector API runtime surface. The implementation lives in
// runtime/jc_vector.c and supports species, typed vectors, masks, operators and
// reductions for the six JDK lane types.

const (
	vecKindByte = iota
	vecKindShort
	vecKindInt
	vecKindLong
	vecKindFloat
	vecKindDouble
)

type vectorTypeDef struct {
	name      string // Byte, Short, Int, Long, Float, Double
	prim      string // byte, short, int, long, float, double
	desc      string // B, S, I, J, F, D
	kind      int
	elemSize  int
	primClass string
	arrayDesc string // [B etc.
	scalar32  bool
}

var vectorTypes = []vectorTypeDef{
	{"Byte", "byte", "B", vecKindByte, 1, "byte", "[B", true},
	{"Short", "short", "S", vecKindShort, 2, "short", "[S", true},
	{"Int", "int", "I", vecKindInt, 4, "int", "[I", true},
	{"Long", "long", "J", vecKindLong, 8, "long", "[J", false},
	{"Float", "float", "F", vecKindFloat, 4, "float", "[F", false},
	{"Double", "double", "D", vecKindDouble, 8, "double", "[D", false},
}

// Operator ids shared with runtime/jc_vector.c.
const (
	vecOpNOT                  = 1
	vecOpZOMO                 = 2
	vecOpABS                  = 3
	vecOpNEG                  = 4
	vecOpBIT_COUNT            = 5
	vecOpTRAILING_ZEROS_COUNT = 6
	vecOpLEADING_ZEROS_COUNT  = 7
	vecOpREVERSE              = 8
	vecOpREVERSE_BYTES        = 9
	vecOpSIN                  = 10
	vecOpCOS                  = 11
	vecOpTAN                  = 12
	vecOpASIN                 = 13
	vecOpACOS                 = 14
	vecOpATAN                 = 15
	vecOpEXP                  = 16
	vecOpLOG                  = 17
	vecOpLOG10                = 18
	vecOpSQRT                 = 19
	vecOpCBRT                 = 20
	vecOpSINH                 = 21
	vecOpCOSH                 = 22
	vecOpTANH                 = 23
	vecOpEXPM1                = 24
	vecOpLOG1P                = 25
	vecOpADD                  = 30
	vecOpSUB                  = 31
	vecOpMUL                  = 32
	vecOpDIV                  = 33
	vecOpMIN                  = 34
	vecOpMAX                  = 35
	vecOpFIRST_NONZERO        = 36
	vecOpAND                  = 37
	vecOpAND_NOT              = 38
	vecOpOR                   = 39
	vecOpXOR                  = 40
	vecOpLSHL                 = 41
	vecOpASHR                 = 42
	vecOpLSHR                 = 43
	vecOpROL                  = 44
	vecOpROR                  = 45
	vecOpCOMPRESS_BITS        = 46
	vecOpEXPAND_BITS          = 47
	vecOpATAN2                = 48
	vecOpPOW                  = 49
	vecOpHYPOT                = 50
	vecOpBITWISE_BLEND        = 60
	vecOpFMA                  = 61
	vecOpIS_DEFAULT           = 70
	vecOpIS_NEGATIVE          = 71
	vecOpIS_FINITE            = 72
	vecOpIS_NAN               = 73
	vecOpIS_INFINITE          = 74
	vecOpEQ                   = 80
	vecOpNE                   = 81
	vecOpLT                   = 82
	vecOpLE                   = 83
	vecOpGT                   = 84
	vecOpGE                   = 85
	vecOpUNSIGNED_LT          = 86
	vecOpUNSIGNED_LE          = 87
	vecOpUNSIGNED_GT          = 88
	vecOpUNSIGNED_GE          = 89
)

var vectorOpNames = map[string]int{
	"NOT": vecOpNOT, "ZOMO": vecOpZOMO, "ABS": vecOpABS, "NEG": vecOpNEG,
	"BIT_COUNT": vecOpBIT_COUNT, "TRAILING_ZEROS_COUNT": vecOpTRAILING_ZEROS_COUNT,
	"LEADING_ZEROS_COUNT": vecOpLEADING_ZEROS_COUNT, "REVERSE": vecOpREVERSE,
	"REVERSE_BYTES": vecOpREVERSE_BYTES,
	"SIN":           vecOpSIN, "COS": vecOpCOS, "TAN": vecOpTAN, "ASIN": vecOpASIN,
	"ACOS": vecOpACOS, "ATAN": vecOpATAN, "EXP": vecOpEXP, "LOG": vecOpLOG,
	"LOG10": vecOpLOG10, "SQRT": vecOpSQRT, "CBRT": vecOpCBRT,
	"SINH": vecOpSINH, "COSH": vecOpCOSH, "TANH": vecOpTANH,
	"EXPM1": vecOpEXPM1, "LOG1P": vecOpLOG1P,
	"ADD": vecOpADD, "SUB": vecOpSUB, "MUL": vecOpMUL, "DIV": vecOpDIV,
	"MIN": vecOpMIN, "MAX": vecOpMAX, "FIRST_NONZERO": vecOpFIRST_NONZERO,
	"AND": vecOpAND, "AND_NOT": vecOpAND_NOT, "OR": vecOpOR, "XOR": vecOpXOR,
	"LSHL": vecOpLSHL, "ASHR": vecOpASHR, "LSHR": vecOpLSHR,
	"ROL": vecOpROL, "ROR": vecOpROR, "COMPRESS_BITS": vecOpCOMPRESS_BITS,
	"EXPAND_BITS": vecOpEXPAND_BITS, "ATAN2": vecOpATAN2, "POW": vecOpPOW,
	"HYPOT": vecOpHYPOT, "BITWISE_BLEND": vecOpBITWISE_BLEND, "FMA": vecOpFMA,
	"IS_DEFAULT": vecOpIS_DEFAULT, "IS_NEGATIVE": vecOpIS_NEGATIVE,
	"IS_FINITE": vecOpIS_FINITE, "IS_NAN": vecOpIS_NAN, "IS_INFINITE": vecOpIS_INFINITE,
	"EQ": vecOpEQ, "NE": vecOpNE, "LT": vecOpLT, "LE": vecOpLE,
	"GT": vecOpGT, "GE": vecOpGE, "UNSIGNED_LT": vecOpUNSIGNED_LT,
	"UNSIGNED_LE": vecOpUNSIGNED_LE, "UNSIGNED_GT": vecOpUNSIGNED_GT,
	"UNSIGNED_GE": vecOpUNSIGNED_GE,
	"B2D":         0, "B2F": 0, "B2I": 0, "B2L": 0, "B2S": 0,
	"D2B": 0, "D2F": 0, "D2I": 0, "D2L": 0, "D2S": 0,
	"F2B": 0, "F2D": 0, "F2I": 0, "F2L": 0, "F2S": 0,
	"I2B": 0, "I2D": 0, "I2F": 0, "I2L": 0, "I2S": 0,
	"L2B": 0, "L2D": 0, "L2F": 0, "L2I": 0, "L2S": 0,
	"S2B": 0, "S2D": 0, "S2F": 0, "S2I": 0, "S2L": 0,
	"REINTERPRET_D2L": 0, "REINTERPRET_F2I": 0,
	"REINTERPRET_I2F": 0, "REINTERPRET_L2D": 0,
	"ZERO_EXTEND_B2I": 0, "ZERO_EXTEND_B2L": 0, "ZERO_EXTEND_B2S": 0,
	"ZERO_EXTEND_I2L": 0, "ZERO_EXTEND_S2I": 0, "ZERO_EXTEND_S2L": 0,
}

func init() {
	vectorClasses := []string{
		"jdk/incubator/vector/Vector",
		"jdk/incubator/vector/AbstractVector",
		"jdk/incubator/vector/VectorMask",
		"jdk/incubator/vector/AbstractMask",
		"jdk/incubator/vector/VectorSpecies",
		"jdk/incubator/vector/AbstractSpecies",
		"jdk/incubator/vector/VectorShuffle",
		"jdk/incubator/vector/AbstractShuffle",
		"jdk/incubator/vector/VectorOperators",
		"jdk/incubator/vector/VectorOperators$Operator",
		"jdk/incubator/vector/VectorOperators$Unary",
		"jdk/incubator/vector/VectorOperators$Binary",
		"jdk/incubator/vector/VectorOperators$Associative",
		"jdk/incubator/vector/VectorOperators$Ternary",
		"jdk/incubator/vector/VectorOperators$Test",
		"jdk/incubator/vector/VectorOperators$Comparison",
		"jdk/incubator/vector/VectorOperators$Conversion",
		"jdk/incubator/vector/VectorOperators$OperatorImpl",
		"jdk/incubator/vector/VectorShape",
		"jdk/incubator/vector/LaneType",
	}
	for _, name := range vectorClasses {
		builtinDefs[name] = builtinDef{Name: name, Super: "java/lang/Object", Size: 24}
	}
	// Vector hierarchy and layouts.
	builtinDefs["jdk/incubator/vector/Vector"] = builtinDef{Name: "jdk/incubator/vector/Vector", Super: "java/lang/Object", Size: 96}
	builtinDefs["jdk/incubator/vector/AbstractVector"] = builtinDef{Name: "jdk/incubator/vector/AbstractVector", Super: "jdk/incubator/vector/Vector", Size: 96}
	for _, t := range vectorTypes {
		name := "jdk/incubator/vector/" + t.name + "Vector"
		builtinDefs[name] = builtinDef{Name: name, Super: "jdk/incubator/vector/AbstractVector", Size: 96}
	}
	builtinDefs["jdk/incubator/vector/VectorSpecies"] = builtinDef{Name: "jdk/incubator/vector/VectorSpecies", Super: "java/lang/Object", IsIface: true, Size: 24}
	builtinDefs["jdk/incubator/vector/AbstractSpecies"] = builtinDef{Name: "jdk/incubator/vector/AbstractSpecies", Super: "java/lang/Object", Size: 24}
	builtinDefs["jdk/incubator/vector/VectorMask"] = builtinDef{Name: "jdk/incubator/vector/VectorMask", Super: "java/lang/Object", Size: 24}
	builtinDefs["jdk/incubator/vector/AbstractMask"] = builtinDef{Name: "jdk/incubator/vector/AbstractMask", Super: "jdk/incubator/vector/VectorMask", Size: 24}
	builtinDefs["jdk/incubator/vector/VectorOperators"] = builtinDef{Name: "jdk/incubator/vector/VectorOperators", Super: "java/lang/Object", Size: 8}
	builtinDefs["jdk/incubator/vector/VectorOperators$OperatorImpl"] = builtinDef{Name: "jdk/incubator/vector/VectorOperators$OperatorImpl", Super: "java/lang/Object", Size: 48}
	builtinDefs["jdk/incubator/vector/VectorShape"] = builtinDef{Name: "jdk/incubator/vector/VectorShape", Super: "java/lang/Enum", Size: 24}
	builtinDefs["jdk/incubator/vector/VectorShuffle"] = builtinDef{Name: "jdk/incubator/vector/VectorShuffle", Super: "java/lang/Object", Size: 32}
	builtinDefs["jdk/incubator/vector/AbstractShuffle"] = builtinDef{Name: "jdk/incubator/vector/AbstractShuffle", Super: "jdk/incubator/vector/VectorShuffle", Size: 32}
	builtinDefs["jdk/incubator/vector/LaneType"] = builtinDef{Name: "jdk/incubator/vector/LaneType", Super: "java/lang/Enum", Size: 24}

	builtinIfaces["jdk/incubator/vector/AbstractSpecies"] = []string{"jdk/incubator/vector/VectorSpecies"}
	builtinIfaces["jdk/incubator/vector/VectorOperators$Unary"] = []string{"jdk/incubator/vector/VectorOperators$Operator"}
	builtinIfaces["jdk/incubator/vector/VectorOperators$Binary"] = []string{"jdk/incubator/vector/VectorOperators$Operator"}
	builtinIfaces["jdk/incubator/vector/VectorOperators$Associative"] = []string{"jdk/incubator/vector/VectorOperators$Binary", "jdk/incubator/vector/VectorOperators$Operator"}
	builtinIfaces["jdk/incubator/vector/VectorOperators$Ternary"] = []string{"jdk/incubator/vector/VectorOperators$Operator"}
	builtinIfaces["jdk/incubator/vector/VectorOperators$Test"] = []string{"jdk/incubator/vector/VectorOperators$Operator"}
	builtinIfaces["jdk/incubator/vector/VectorOperators$Comparison"] = []string{"jdk/incubator/vector/VectorOperators$Operator"}
	builtinIfaces["jdk/incubator/vector/VectorOperators$Conversion"] = []string{"jdk/incubator/vector/VectorOperators$Operator"}
	builtinIfaces["jdk/incubator/vector/VectorOperators$OperatorImpl"] = []string{
		"jdk/incubator/vector/VectorOperators$Operator",
		"jdk/incubator/vector/VectorOperators$Unary",
		"jdk/incubator/vector/VectorOperators$Binary",
		"jdk/incubator/vector/VectorOperators$Associative",
		"jdk/incubator/vector/VectorOperators$Ternary",
		"jdk/incubator/vector/VectorOperators$Test",
		"jdk/incubator/vector/VectorOperators$Comparison",
		"jdk/incubator/vector/VectorOperators$Conversion",
	}
	// Static fields: vector species constants, vector operators and shapes.
	for _, t := range vectorTypes {
		owner := "jdk/incubator/vector/" + t.name + "Vector"
		for _, spec := range []struct {
			name string
			bits string
		}{
			{"SPECIES_64", "64"}, {"SPECIES_128", "128"}, {"SPECIES_256", "256"},
			{"SPECIES_512", "512"}, {"SPECIES_MAX", "512"}, {"SPECIES_PREFERRED", "512"},
		} {
			staticKinds[owner+"."+spec.name] = fmt.Sprintf("vec_species_%d_%s", t.kind, spec.bits)
		}
	}
	for name := range vectorOpNames {
		staticKinds["jdk/incubator/vector/VectorOperators."+name] = "vec_op_" + name
	}
	for i, name := range []string{"S_64_BIT", "S_128_BIT", "S_256_BIT", "S_512_BIT", "S_Max_BIT"} {
		staticKinds["jdk/incubator/vector/VectorShape."+name] = fmt.Sprintf("vec_shape_%d", i)
	}

	// All vector runtime classes are preloaded whenever the API is used so the
	// runtime can allocate species, masks and typed vectors by name.
	vecReq := []string{
		"jdk/incubator/vector/Vector", "jdk/incubator/vector/AbstractVector",
		"jdk/incubator/vector/VectorMask", "jdk/incubator/vector/AbstractMask",
		"jdk/incubator/vector/VectorSpecies", "jdk/incubator/vector/AbstractSpecies",
		"jdk/incubator/vector/VectorOperators",
		"jdk/incubator/vector/VectorOperators$Operator",
		"jdk/incubator/vector/VectorOperators$Unary",
		"jdk/incubator/vector/VectorOperators$Binary",
		"jdk/incubator/vector/VectorOperators$Associative",
		"jdk/incubator/vector/VectorOperators$Ternary",
		"jdk/incubator/vector/VectorOperators$Test",
		"jdk/incubator/vector/VectorOperators$Comparison",
		"jdk/incubator/vector/VectorOperators$Conversion",
		"jdk/incubator/vector/VectorOperators$OperatorImpl",
		"jdk/incubator/vector/VectorShape",
		"jdk/incubator/vector/VectorShuffle",
		"jdk/incubator/vector/AbstractShuffle",
		"jdk/incubator/vector/LaneType",
		"java/lang/Object", "java/lang/Class", "java/lang/String",
		"java/lang/IllegalArgumentException", "java/lang/ClassCastException",
		"java/lang/IndexOutOfBoundsException", "java/lang/ArrayIndexOutOfBoundsException",
		"java/lang/ArithmeticException", "java/lang/NullPointerException",
		"byte", "short", "int", "long", "float", "double",
		"[Ljava/lang/Object;", "[Z", "[B", "[S", "[I", "[J", "[F", "[D",
		"[Ljdk/incubator/vector/VectorShape;", "[Ljdk/incubator/vector/Vector;",
	}
	for _, t := range vectorTypes {
		vecReq = append(vecReq, "jdk/incubator/vector/"+t.name+"Vector")
	}

	add := func(owner, name, desc string, in *Intrinsic) {
		in.Requires = vecReq
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		// Lowering requires a parameter slot for each Extra constant even
		// though those slots are not consumed from the operand stack.
		for _, e := range in.Extra {
			typ := e
			for i := 0; i < len(e); i++ {
				if e[i] == ' ' {
					typ = e[:i]
					break
				}
			}
			if typ != "" {
				in.Params = append(in.Params, typ)
			}
		}
		ps := append([]string(nil), in.Params...)
		if in.StaticClass != "" || in.CallerArg {
			ps = append(ps, "ptr")
		}
		addExtraRuntimeDecl(in.Sym, in.Ret, ps...)
		if in.Dispatch != "" {
			addExtraRuntimeDecl(in.Dispatch, in.Ret, ps...)
		}
		intrinsics[intKey(owner, name, desc)] = in
	}
	m := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: append([]string{"i64"}, params...), Instance: true})
	}
	mExtra := func(owner, name, desc, sym, ret string, extra []string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: append([]string{"i64"}, params...), Instance: true, Extra: extra})
	}
	stat := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params})
	}
	statClass := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, StaticClass: owner})
	}
	vec := "Ljdk/incubator/vector/Vector;"
	mask := "Ljdk/incubator/vector/VectorMask;"
	spc := "Ljdk/incubator/vector/VectorSpecies;"

	// Species APIs.
	speciesOwners := []string{"jdk/incubator/vector/VectorSpecies", "jdk/incubator/vector/AbstractSpecies"}
	for _, owner := range speciesOwners {
		m(owner, "length", "()I", "jc_vector_species_length", "i32")
		m(owner, "elementType", "()Ljava/lang/Class;", "jc_vector_species_element_type", "i64")
		m(owner, "vectorType", "()Ljava/lang/Class;", "jc_vector_species_vector_type", "i64")
		m(owner, "maskType", "()Ljava/lang/Class;", "jc_vector_species_mask_type", "i64")
		m(owner, "elementSize", "()I", "jc_vector_species_element_size", "i32")
		m(owner, "vectorShape", "()Ljdk/incubator/vector/VectorShape;", "jc_vector_species_shape", "i64")
		m(owner, "vectorBitSize", "()I", "jc_vector_species_bits", "i32")
		m(owner, "vectorByteSize", "()I", "jc_vector_species_bytes", "i32")
		m(owner, "loopBound", "(I)I", "jc_vector_loop_bound_i", "i32", "i32")
		m(owner, "loopBound", "(J)J", "jc_vector_loop_bound_l", "i64", "i64")
		m(owner, "indexInRange", "(II)"+mask, "jc_vector_species_index_in_range_i", "i64", "i32", "i32")
		m(owner, "indexInRange", "(JJ)"+mask, "jc_vector_species_index_in_range_l", "i64", "i64", "i64")
		m(owner, "check", "(Ljava/lang/Class;)"+spc, "jc_vector_species_check", "i64", "i64")
		m(owner, "partLimit", "("+spc+"Z)I", "jc_vector_species_part_limit", "i32", "i64", "i32")
		m(owner, "withLanes", "(Ljava/lang/Class;)"+spc, "jc_vector_species_with_lanes", "i64", "i64")
		m(owner, "withShape", "(Ljdk/incubator/vector/VectorShape;)"+spc, "jc_vector_species_with_shape", "i64", "i64")
		m(owner, "zero", "()"+vec, "jc_vector_species_zero", "i64")
		m(owner, "fromArray", "(Ljava/lang/Object;I)"+vec, "jc_vector_species_from_array", "i64", "i64", "i32")
		m(owner, "loadMask", "([ZI)"+mask, "jc_vector_species_load_mask", "i64", "i64", "i32")
		m(owner, "maskAll", "(Z)"+mask, "jc_vector_species_mask_all", "i64", "i32")
		m(owner, "broadcast", "(J)"+vec, "jc_vector_species_broadcast", "i64", "i64")
		m(owner, "checkValue", "(J)J", "jc_vector_species_check_value", "i64", "i64")
		m(owner, "toString", "()Ljava/lang/String;", "jc_vector_species_to_string", "i64")
		m(owner, "equals", "(Ljava/lang/Object;)Z", "jc_vector_species_equals", "i32", "i64")
		m(owner, "hashCode", "()I", "jc_vector_species_hash_code", "i32")
	}
	stat("jdk/incubator/vector/VectorSpecies", "of", "(Ljava/lang/Class;Ljdk/incubator/vector/VectorShape;)"+spc, "jc_vector_species_of", "i64", "i64", "i64")
	stat("jdk/incubator/vector/VectorSpecies", "ofLargestShape", "(Ljava/lang/Class;)"+spc, "jc_vector_species_of_largest", "i64", "i64")
	stat("jdk/incubator/vector/VectorSpecies", "ofPreferred", "(Ljava/lang/Class;)"+spc, "jc_vector_species_of_preferred", "i64", "i64")
	stat("jdk/incubator/vector/VectorSpecies", "elementSize", "(Ljava/lang/Class;)I", "jc_vector_element_size_class", "i32", "i64")

	// VectorShape surface.
	shape := "Ljdk/incubator/vector/VectorShape;"
	stat("jdk/incubator/vector/VectorShape", "values", "()["+shape, "jc_vector_shape_values", "i64")
	stat("jdk/incubator/vector/VectorShape", "valueOf", "(Ljava/lang/String;)"+shape, "jc_vector_shape_value_of", "i64", "i64")
	m("jdk/incubator/vector/VectorShape", "vectorBitSize", "()I", "jc_vector_shape_bits", "i32")
	stat("jdk/incubator/vector/VectorShape", "forBitSize", "(I)"+shape, "jc_vector_shape_for_bits", "i64", "i32")
	stat("jdk/incubator/vector/VectorShape", "preferredShape", "()"+shape, "jc_vector_shape_preferred", "i64")
	stat("jdk/incubator/vector/VectorShape", "forIndexBitSize", "(II)"+shape, "jc_vector_shape_for_index_bits", "i64", "i32", "i32")
	m("jdk/incubator/vector/VectorShape", "withLanes", "(Ljava/lang/Class;)"+spc, "jc_vector_shape_with_lanes", "i64", "i64")
	m("jdk/incubator/vector/VectorShape", "toString", "()Ljava/lang/String;", "jc_vector_shape_to_string", "i64")

	// Operator helpers.
	for _, owner := range []string{
		"jdk/incubator/vector/VectorOperators$Operator",
		"jdk/incubator/vector/VectorOperators$Unary",
		"jdk/incubator/vector/VectorOperators$Binary",
		"jdk/incubator/vector/VectorOperators$Associative",
		"jdk/incubator/vector/VectorOperators$Ternary",
		"jdk/incubator/vector/VectorOperators$Test",
		"jdk/incubator/vector/VectorOperators$Comparison",
		"jdk/incubator/vector/VectorOperators$Conversion",
		"jdk/incubator/vector/VectorOperators$OperatorImpl",
	} {
		m(owner, "name", "()Ljava/lang/String;", "jc_vector_op_name", "i64")
		m(owner, "operatorName", "()Ljava/lang/String;", "jc_vector_op_operator_name", "i64")
		m(owner, "toString", "()Ljava/lang/String;", "jc_vector_op_to_string", "i64")
		m(owner, "arity", "()I", "jc_vector_op_arity", "i32")
	}

	// Shared vector method registrations. The typed classes return their own
	// vector type; the erased Vector/AbstractVector surface returns Vector.
	regVector := func(owner, ret string) {
		unaryOps := []string{"NEG", "ABS", "NOT", "SQRT"}
		binOps := []string{"ADD", "SUB", "MUL", "DIV", "MIN", "MAX", "AND", "OR", "XOR"}
		for _, op := range unaryOps {
			id := vectorOpNames[op]
			mExtra(owner, map[string]string{"NEG": "neg", "ABS": "abs", "NOT": "not", "SQRT": "sqrt"}[op],
				"()"+ret, "jc_vector_unary", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", id)})
			mExtra(owner, map[string]string{"NEG": "neg", "ABS": "abs", "NOT": "not", "SQRT": "sqrt"}[op],
				"("+mask+")"+ret, "jc_vector_unary", "i64", []string{fmt.Sprintf("i32 %d", id)})
		}
		for _, op := range binOps {
			id := vectorOpNames[op]
			lname := map[string]string{"ADD": "add", "SUB": "sub", "MUL": "mul", "DIV": "div", "MIN": "min", "MAX": "max", "AND": "and", "OR": "or", "XOR": "xor"}[op]
			mExtra(owner, lname, "("+vec+")"+ret, "jc_vector_binary", "i64",
				[]string{"i64 0", fmt.Sprintf("i32 %d", id)}, "i64")
			mExtra(owner, lname, "("+vec+mask+")"+ret, "jc_vector_binary", "i64",
				[]string{fmt.Sprintf("i32 %d", id)}, "i64", "i64")
		}
		m(owner, "species", "()"+spc, "jc_vector_species_of_vector", "i64")
		m(owner, "elementType", "()Ljava/lang/Class;", "jc_vector_element_type", "i64")
		m(owner, "elementSize", "()I", "jc_vector_element_size", "i32")
		m(owner, "shape", "()"+shape, "jc_vector_shape_of_vector", "i64")
		m(owner, "length", "()I", "jc_vector_length", "i32")
		m(owner, "bitSize", "()I", "jc_vector_bit_size", "i32")
		m(owner, "byteSize", "()I", "jc_vector_byte_size", "i32")
		m(owner, "broadcast", "(J)"+ret, "jc_vector_broadcast_long_inst", "i64", "i64")
		m(owner, "maskAll", "(Z)"+mask, "jc_vector_mask_all", "i64", "i32")
		mExtra(owner, "lanewise", "(Ljdk/incubator/vector/VectorOperators$Unary;)"+ret, "jc_vector_lanewise_unary", "i64", []string{"i64 0"}, "i64")
		m(owner, "lanewise", "(Ljdk/incubator/vector/VectorOperators$Unary;"+mask+")"+ret, "jc_vector_lanewise_unary", "i64", "i64", "i64")
		mExtra(owner, "lanewise", "(Ljdk/incubator/vector/VectorOperators$Binary;"+vec+")"+ret, "jc_vector_lanewise_binary", "i64", []string{"i64 0"}, "i64", "i64")
		m(owner, "lanewise", "(Ljdk/incubator/vector/VectorOperators$Binary;"+vec+mask+")"+ret, "jc_vector_lanewise_binary", "i64", "i64", "i64", "i64")
		mExtra(owner, "lanewise", "(Ljdk/incubator/vector/VectorOperators$Binary;J)"+ret, "jc_vector_lanewise_binary_long", "i64", []string{"i64 0"}, "i64", "i64")
		m(owner, "lanewise", "(Ljdk/incubator/vector/VectorOperators$Binary;J"+mask+")"+ret, "jc_vector_lanewise_binary_long", "i64", "i64", "i64", "i64")
		mExtra(owner, "lanewise", "(Ljdk/incubator/vector/VectorOperators$Ternary;"+vec+vec+")"+ret, "jc_vector_lanewise_ternary", "i64", []string{"i64 0"}, "i64", "i64", "i64")
		m(owner, "lanewise", "(Ljdk/incubator/vector/VectorOperators$Ternary;"+vec+vec+mask+")"+ret, "jc_vector_lanewise_ternary", "i64", "i64", "i64", "i64", "i64")
		mExtra(owner, "test", "(Ljdk/incubator/vector/VectorOperators$Test;)"+mask, "jc_vector_test", "i64", []string{"i64 0"}, "i64")
		m(owner, "test", "(Ljdk/incubator/vector/VectorOperators$Test;"+mask+")"+mask, "jc_vector_test", "i64", "i64", "i64")
		mExtra(owner, "eq", "("+vec+")"+mask, "jc_vector_compare", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", vecOpEQ)}, "i64")
		mExtra(owner, "lt", "("+vec+")"+mask, "jc_vector_compare", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", vecOpLT)}, "i64")
		mExtra(owner, "compare", "(Ljdk/incubator/vector/VectorOperators$Comparison;"+vec+")"+mask, "jc_vector_compare_op", "i64", []string{"i64 0"}, "i64", "i64")
		m(owner, "compare", "(Ljdk/incubator/vector/VectorOperators$Comparison;"+vec+mask+")"+mask, "jc_vector_compare_op", "i64", "i64", "i64", "i64")
		mExtra(owner, "compare", "(Ljdk/incubator/vector/VectorOperators$Comparison;J)"+mask, "jc_vector_compare_op_scalar_long", "i64", []string{"i64 0"}, "i64", "i64")
		m(owner, "compare", "(Ljdk/incubator/vector/VectorOperators$Comparison;J"+mask+")"+mask, "jc_vector_compare_op_scalar_long", "i64", "i64", "i64", "i64")
		m(owner, "blend", "("+vec+mask+")"+ret, "jc_vector_blend_vector", "i64", "i64", "i64")
		m(owner, "blend", "(J"+mask+")"+ret, "jc_vector_blend_scalar_long", "i64", "i64", "i64")
		mExtra(owner, "reduceLanesToLong", "(Ljdk/incubator/vector/VectorOperators$Associative;)J", "jc_vector_reduce_to_long", "i64", []string{"i64 0"}, "i64")
		m(owner, "reduceLanesToLong", "(Ljdk/incubator/vector/VectorOperators$Associative;"+mask+")J", "jc_vector_reduce_to_long", "i64", "i64", "i64")
		m(owner, "toString", "()Ljava/lang/String;", "jc_vector_to_string", "i64")
		m(owner, "equals", "(Ljava/lang/Object;)Z", "jc_vector_equals", "i32", "i64")
		m(owner, "hashCode", "()I", "jc_vector_hash_code", "i32")
		m(owner, "toArray", "()Ljava/lang/Object;", "jc_vector_to_array", "i64")
		m(owner, "addIndex", "(I)"+ret, "jc_vector_add_index", "i64", "i32")
		m(owner, "reinterpretAsBytes", "()Ljdk/incubator/vector/ByteVector;", "jc_vector_reinterpret_as_byte", "i64")
		m(owner, "reinterpretAsShorts", "()Ljdk/incubator/vector/ShortVector;", "jc_vector_reinterpret_as_short", "i64")
		m(owner, "reinterpretAsInts", "()Ljdk/incubator/vector/IntVector;", "jc_vector_reinterpret_as_int", "i64")
		m(owner, "reinterpretAsLongs", "()Ljdk/incubator/vector/LongVector;", "jc_vector_reinterpret_as_long", "i64")
		m(owner, "reinterpretAsFloats", "()Ljdk/incubator/vector/FloatVector;", "jc_vector_reinterpret_as_float", "i64")
		m(owner, "reinterpretAsDoubles", "()Ljdk/incubator/vector/DoubleVector;", "jc_vector_reinterpret_as_double", "i64")
		m(owner, "viewAsIntegralLanes", "()"+vec, "jc_vector_view_as_integral", "i64")
		m(owner, "viewAsFloatingLanes", "()"+vec, "jc_vector_view_as_floating", "i64")
	}

	for _, base := range []string{"jdk/incubator/vector/Vector", "jdk/incubator/vector/AbstractVector"} {
		regVector(base, vec)
	}
	for _, t := range vectorTypes {
		owner := "jdk/incubator/vector/" + t.name + "Vector"
		ret := "L" + owner + ";"
		regVector(owner, ret)
		scalarDesc := t.desc
		// scalar constructors / operations
		if t.scalar32 {
			m(owner, "broadcast", "("+scalarDesc+")"+ret, "jc_vector_broadcast_inst32", "i64", "i32")
			mExtra(owner, "add", "("+scalarDesc+")"+ret, "jc_vector_binary_scalar32", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", vecOpADD)}, "i32")
			mExtra(owner, "add", "("+scalarDesc+mask+")"+ret, "jc_vector_binary_scalar32", "i64", []string{fmt.Sprintf("i32 %d", vecOpADD)}, "i32", "i64")
			mExtra(owner, "sub", "("+scalarDesc+")"+ret, "jc_vector_binary_scalar32", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", vecOpSUB)}, "i32")
			mExtra(owner, "sub", "("+scalarDesc+mask+")"+ret, "jc_vector_binary_scalar32", "i64", []string{fmt.Sprintf("i32 %d", vecOpSUB)}, "i32", "i64")
			mExtra(owner, "mul", "("+scalarDesc+")"+ret, "jc_vector_binary_scalar32", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", vecOpMUL)}, "i32")
			mExtra(owner, "mul", "("+scalarDesc+mask+")"+ret, "jc_vector_binary_scalar32", "i64", []string{fmt.Sprintf("i32 %d", vecOpMUL)}, "i32", "i64")
			mExtra(owner, "div", "("+scalarDesc+")"+ret, "jc_vector_binary_scalar32", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", vecOpDIV)}, "i32")
			mExtra(owner, "div", "("+scalarDesc+mask+")"+ret, "jc_vector_binary_scalar32", "i64", []string{fmt.Sprintf("i32 %d", vecOpDIV)}, "i32", "i64")
			mExtra(owner, "min", "("+scalarDesc+")"+ret, "jc_vector_binary_scalar32", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", vecOpMIN)}, "i32")
			mExtra(owner, "max", "("+scalarDesc+")"+ret, "jc_vector_binary_scalar32", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", vecOpMAX)}, "i32")
			mExtra(owner, "and", "("+scalarDesc+")"+ret, "jc_vector_binary_scalar32", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", vecOpAND)}, "i32")
			mExtra(owner, "or", "("+scalarDesc+")"+ret, "jc_vector_binary_scalar32", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", vecOpOR)}, "i32")
			mExtra(owner, "eq", "("+scalarDesc+")"+mask, "jc_vector_compare_scalar32", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", vecOpEQ)}, "i32")
			mExtra(owner, "lt", "("+scalarDesc+")"+mask, "jc_vector_compare_scalar32", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", vecOpLT)}, "i32")
			mExtra(owner, "compare", "(Ljdk/incubator/vector/VectorOperators$Comparison;"+scalarDesc+")"+mask, "jc_vector_compare_op_scalar32", "i64", []string{"i64 0"}, "i64", "i32")
			mExtra(owner, "compare", "(Ljdk/incubator/vector/VectorOperators$Comparison;"+scalarDesc+mask+")"+mask, "jc_vector_compare_op_scalar32", "i64", nil, "i64", "i32", "i64")
			m(owner, "blend", "("+scalarDesc+mask+")"+ret, "jc_vector_blend_scalar32", "i64", "i32", "i64")
			mExtra(owner, "lanewise", "(Ljdk/incubator/vector/VectorOperators$Binary;"+scalarDesc+")"+ret, "jc_vector_lanewise_binary_scalar32", "i64", []string{"i64 0"}, "i64", "i32")
			m(owner, "lanewise", "(Ljdk/incubator/vector/VectorOperators$Binary;"+scalarDesc+mask+")"+ret, "jc_vector_lanewise_binary_scalar32", "i64", "i64", "i32", "i64")
			statClass(owner, "broadcast", "("+spc+scalarDesc+")"+ret, "jc_vector_broadcast_static32", "i64", "i64", "i32")
			m(owner, "withLane", "(I"+scalarDesc+")"+ret, "jc_vector_with_lane32", "i64", "i32", "i32")
			m(owner, "lane", "(I)"+map[string]string{"Byte": "B", "Short": "S", "Int": "I"}[t.name], "jc_vector_lane_i32", "i32", "i32")
		} else {
			m(owner, "broadcast", "("+scalarDesc+")"+ret, "jc_vector_broadcast_inst64", "i64", "i64")
			mExtra(owner, "add", "("+scalarDesc+")"+ret, "jc_vector_binary_scalar64", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", vecOpADD)}, "i64")
			mExtra(owner, "add", "("+scalarDesc+mask+")"+ret, "jc_vector_binary_scalar64", "i64", []string{fmt.Sprintf("i32 %d", vecOpADD)}, "i64", "i64")
			mExtra(owner, "sub", "("+scalarDesc+")"+ret, "jc_vector_binary_scalar64", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", vecOpSUB)}, "i64")
			mExtra(owner, "sub", "("+scalarDesc+mask+")"+ret, "jc_vector_binary_scalar64", "i64", []string{fmt.Sprintf("i32 %d", vecOpSUB)}, "i64", "i64")
			mExtra(owner, "mul", "("+scalarDesc+")"+ret, "jc_vector_binary_scalar64", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", vecOpMUL)}, "i64")
			mExtra(owner, "mul", "("+scalarDesc+mask+")"+ret, "jc_vector_binary_scalar64", "i64", []string{fmt.Sprintf("i32 %d", vecOpMUL)}, "i64", "i64")
			mExtra(owner, "div", "("+scalarDesc+")"+ret, "jc_vector_binary_scalar64", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", vecOpDIV)}, "i64")
			mExtra(owner, "div", "("+scalarDesc+mask+")"+ret, "jc_vector_binary_scalar64", "i64", []string{fmt.Sprintf("i32 %d", vecOpDIV)}, "i64", "i64")
			mExtra(owner, "min", "("+scalarDesc+")"+ret, "jc_vector_binary_scalar64", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", vecOpMIN)}, "i64")
			mExtra(owner, "max", "("+scalarDesc+")"+ret, "jc_vector_binary_scalar64", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", vecOpMAX)}, "i64")
			mExtra(owner, "eq", "("+scalarDesc+")"+mask, "jc_vector_compare_scalar64", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", vecOpEQ)}, "i64")
			mExtra(owner, "lt", "("+scalarDesc+")"+mask, "jc_vector_compare_scalar64", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", vecOpLT)}, "i64")
			mExtra(owner, "compare", "(Ljdk/incubator/vector/VectorOperators$Comparison;"+scalarDesc+")"+mask, "jc_vector_compare_op_scalar64", "i64", []string{"i64 0"}, "i64", "i64")
			m(owner, "compare", "(Ljdk/incubator/vector/VectorOperators$Comparison;"+scalarDesc+mask+")"+mask, "jc_vector_compare_op_scalar64", "i64", "i64", "i64", "i64")
			m(owner, "blend", "("+scalarDesc+mask+")"+ret, "jc_vector_blend_scalar64", "i64", "i64", "i64")
			mExtra(owner, "lanewise", "(Ljdk/incubator/vector/VectorOperators$Binary;"+scalarDesc+")"+ret, "jc_vector_lanewise_binary_scalar64", "i64", []string{"i64 0"}, "i64", "i64")
			m(owner, "lanewise", "(Ljdk/incubator/vector/VectorOperators$Binary;"+scalarDesc+mask+")"+ret, "jc_vector_lanewise_binary_scalar64", "i64", "i64", "i64", "i64")
			if t.kind == vecKindFloat || t.kind == vecKindDouble {
				statClass(owner, "broadcast", "("+spc+scalarDesc+")"+ret, "jc_vector_broadcast_static64", "i64", "i64", "i64")
			}
			m(owner, "withLane", "(I"+scalarDesc+")"+ret, "jc_vector_with_lane64", "i64", "i32", "i64")
			if t.kind == vecKindLong {
				m(owner, "lane", "(I)J", "jc_vector_lane_i64", "i64", "i32")
			} else {
				m(owner, "lane", "(I)"+map[string]string{"Float": "F", "Double": "D"}[t.name], "jc_vector_lane_i64", "i64", "i32")
			}
		}
		// static zero/fromArray/intoArray/toArray/lane/reduce
		statClass(owner, "zero", "("+spc+")"+ret, "jc_vector_zero", "i64", "i64")
		statClass(owner, "broadcast", "("+spc+"J)"+ret, "jc_vector_broadcast_static_long", "i64", "i64", "i64")
		add(owner, "fromArray", "("+spc+t.arrayDesc+"I)"+ret, &Intrinsic{Sym: "jc_vector_from_array", Ret: "i64", Params: []string{"i64", "i64", "i32"}, Extra: []string{"i64 0"}, StaticClass: owner})
		statClass(owner, "fromArray", "("+spc+t.arrayDesc+"I"+mask+")"+ret, "jc_vector_from_array", "i64", "i64", "i64", "i32", "i64")
		mExtra(owner, "intoArray", "("+t.arrayDesc+"I)V", "jc_vector_into_array", "void", []string{"i64 0"}, "i64", "i32")
		m(owner, "intoArray", "("+t.arrayDesc+"I"+mask+")V", "jc_vector_into_array", "void", "i64", "i32", "i64")
		m(owner, "toArray", "()"+t.arrayDesc, "jc_vector_to_array", "i64")
		m(owner, "toIntArray", "()[I", "jc_vector_to_int_array", "i64")
		m(owner, "toLongArray", "()[J", "jc_vector_to_long_array", "i64")
		m(owner, "toDoubleArray", "()[D", "jc_vector_to_double_array", "i64")
		assoc := "Ljdk/incubator/vector/VectorOperators$Associative;"
		if t.kind == vecKindFloat || t.kind == vecKindDouble {
			mExtra(owner, "reduceLanes", "("+assoc+")"+scalarDesc, "jc_vector_reduce_fp", "i64", []string{"i64 0"}, "i64")
			m(owner, "reduceLanes", "("+assoc+mask+")"+scalarDesc, "jc_vector_reduce_fp", "i64", "i64", "i64")
		} else if t.kind == vecKindLong {
			mExtra(owner, "reduceLanes", "("+assoc+")J", "jc_vector_reduce_long", "i64", []string{"i64 0"}, "i64")
			m(owner, "reduceLanes", "("+assoc+mask+")J", "jc_vector_reduce_long", "i64", "i64", "i64")
		} else {
			mExtra(owner, "reduceLanes", "("+assoc+")"+scalarDesc, "jc_vector_reduce_int", "i32", []string{"i64 0"}, "i64")
			m(owner, "reduceLanes", "("+assoc+mask+")"+scalarDesc, "jc_vector_reduce_int", "i32", "i64", "i64")
		}
	}

	// Fix up Float/Double pow/fma/sqrt and scalar size overloads. Register pow
	// with the right arity directly.
	for _, t := range vectorTypes {
		if t.kind != vecKindFloat && t.kind != vecKindDouble {
			continue
		}
		owner := "jdk/incubator/vector/" + t.name + "Vector"
		ret := "L" + owner + ";"
		// remove the malformed pow registration made above by overwriting.
		delete(intrinsics, intKey(owner, "pow", "("+vec+")"+ret))
		mExtra(owner, "pow", "("+vec+")"+ret, "jc_vector_binary", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", vecOpPOW)}, "i64")
		mExtra(owner, "fma", "("+vec+vec+")"+ret, "jc_vector_ternary", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", vecOpFMA)}, "i64", "i64")
		mExtra(owner, "fma", "("+vec+vec+mask+")"+ret, "jc_vector_ternary", "i64", []string{fmt.Sprintf("i32 %d", vecOpFMA)}, "i64", "i64", "i64")
		scalarDesc := t.desc
		mExtra(owner, "pow", "("+scalarDesc+")"+ret, "jc_vector_binary_scalar64", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", vecOpPOW)}, "i64")
		mExtra(owner, "fma", "("+scalarDesc+scalarDesc+")"+ret, "jc_vector_fma_scalar", "i64", nil, "i64", "i64")
		mExtra(owner, "sqrt", "()"+ret, "jc_vector_unary", "i64", []string{"i64 0", fmt.Sprintf("i32 %d", vecOpSQRT)})
	}

	// Mask API.
	maskOwners := []string{"jdk/incubator/vector/VectorMask", "jdk/incubator/vector/AbstractMask"}
	for _, owner := range maskOwners {
		m(owner, "length", "()I", "jc_mask_length", "i32")
		m(owner, "vectorSpecies", "()"+spc, "jc_mask_species", "i64")
		m(owner, "cast", "("+spc+")"+mask, "jc_mask_cast", "i64", "i64")
		m(owner, "toLong", "()J", "jc_mask_to_long", "i64")
		m(owner, "toArray", "()[Z", "jc_mask_to_array", "i64")
		m(owner, "intoArray", "([ZI)V", "jc_mask_into_array", "void", "i64", "i32")
		m(owner, "anyTrue", "()Z", "jc_mask_any_true", "i32")
		m(owner, "allTrue", "()Z", "jc_mask_all_true", "i32")
		m(owner, "trueCount", "()I", "jc_mask_true_count", "i32")
		m(owner, "firstTrue", "()I", "jc_mask_first_true", "i32")
		m(owner, "lastTrue", "()I", "jc_mask_last_true", "i32")
		mExtra(owner, "and", "("+mask+")"+mask, "jc_mask_binary", "i64", []string{"i32 1"}, "i64")
		mExtra(owner, "or", "("+mask+")"+mask, "jc_mask_binary", "i64", []string{"i32 2"}, "i64")
		mExtra(owner, "xor", "("+mask+")"+mask, "jc_mask_binary", "i64", []string{"i32 3"}, "i64")
		mExtra(owner, "andNot", "("+mask+")"+mask, "jc_mask_binary", "i64", []string{"i32 4"}, "i64")
		mExtra(owner, "eq", "("+mask+")"+mask, "jc_mask_binary", "i64", []string{"i32 5"}, "i64")
		m(owner, "not", "()"+mask, "jc_mask_not", "i64")
		m(owner, "indexInRange", "(II)"+mask, "jc_mask_index_in_range_i", "i64", "i32", "i32")
		m(owner, "indexInRange", "(JJ)"+mask, "jc_mask_index_in_range_l", "i64", "i64", "i64")
		m(owner, "toVector", "()"+vec, "jc_mask_to_vector", "i64")
		m(owner, "laneIsSet", "(I)Z", "jc_mask_lane_is_set", "i32", "i32")
		m(owner, "check", "(Ljava/lang/Class;)"+mask, "jc_mask_check", "i64", "i64")
		m(owner, "check", "("+spc+")"+mask, "jc_mask_check", "i64", "i64")
		m(owner, "compress", "()"+mask, "jc_mask_compress", "i64")
		m(owner, "toString", "()Ljava/lang/String;", "jc_mask_to_string", "i64")
		m(owner, "equals", "(Ljava/lang/Object;)Z", "jc_mask_equals", "i32", "i64")
		m(owner, "hashCode", "()I", "jc_mask_hash_code", "i32")
	}
	stat("jdk/incubator/vector/VectorMask", "fromValues", "("+spc+"[Z)"+mask, "jc_mask_from_values", "i64", "i64", "i64")
	stat("jdk/incubator/vector/VectorMask", "fromArray", "("+spc+"[ZI)"+mask, "jc_mask_from_array", "i64", "i64", "i64", "i32")
	stat("jdk/incubator/vector/VectorMask", "fromLong", "("+spc+"J)"+mask, "jc_mask_from_long", "i64", "i64", "i64")
	addExtraRuntimeDecl("jc_vector_species_const", "i64", "i32", "i32")
	addExtraRuntimeDecl("jc_vector_op_const", "i64", "ptr")
	addExtraRuntimeDecl("jc_vector_shape_const", "i64", "i32")
}

// loadVectorRuntime ensures all builtin classes referenced by runtime helpers
// are part of the compiled world when only a static Vector API field is used.
func (w *World) loadVectorRuntime() {
	for _, name := range []string{
		"jdk/incubator/vector/Vector",
		"jdk/incubator/vector/AbstractVector",
		"jdk/incubator/vector/VectorMask",
		"jdk/incubator/vector/AbstractMask",
		"jdk/incubator/vector/VectorSpecies",
		"jdk/incubator/vector/AbstractSpecies",
		"jdk/incubator/vector/VectorOperators",
		"jdk/incubator/vector/VectorOperators$Operator",
		"jdk/incubator/vector/VectorOperators$Unary",
		"jdk/incubator/vector/VectorOperators$Binary",
		"jdk/incubator/vector/VectorOperators$Associative",
		"jdk/incubator/vector/VectorOperators$Ternary",
		"jdk/incubator/vector/VectorOperators$Test",
		"jdk/incubator/vector/VectorOperators$Comparison",
		"jdk/incubator/vector/VectorOperators$Conversion",
		"jdk/incubator/vector/VectorOperators$OperatorImpl",
		"jdk/incubator/vector/VectorShape",
		"jdk/incubator/vector/VectorShuffle",
		"jdk/incubator/vector/AbstractShuffle",
		"jdk/incubator/vector/LaneType",
		"jdk/incubator/vector/ByteVector",
		"jdk/incubator/vector/ShortVector",
		"jdk/incubator/vector/IntVector",
		"jdk/incubator/vector/LongVector",
		"jdk/incubator/vector/FloatVector",
		"jdk/incubator/vector/DoubleVector",
		"byte", "short", "int", "long", "float", "double",
		"[Z", "[B", "[S", "[I", "[J", "[F", "[D",
		"[Ljdk/incubator/vector/VectorShape;",
	} {
		w.mustClass(name)
	}
}
