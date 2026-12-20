package compile

// jdk.internal.vm.ci (JVMCI) meta/code/runtime/service surface. The lightweight
// runtime model lives in runtime/jc_jdktools.c; JVMCI execution is disabled
// unless a compiler backend is present, matching HotSpot's default.

var jvmciReq = []string{
	"java/lang/Object", "java/lang/String", "java/lang/Class", "java/lang/Enum",
	"java/lang/Boolean", "java/lang/Byte", "java/lang/Character", "java/lang/Short",
	"java/lang/Integer", "java/lang/Long", "java/lang/Float", "java/lang/Double",
	"java/lang/Number", "java/lang/Throwable", "java/lang/Exception", "java/lang/Error",
	"java/lang/RuntimeException", "java/lang/IllegalArgumentException",
	"java/lang/IllegalStateException", "java/lang/NullPointerException",
	"java/lang/InternalError", "java/lang/reflect/Executable",
	"java/lang/reflect/Field", "java/lang/reflect/AnnotatedElement", "java/lang/reflect/Type",
	"java/util/List", "java/util/ArrayList", "java/util/Map", "java/util/HashMap",
	"java/util/Set", "java/util/Collection", "java/util/Iterator", "java/util/Properties",
	"java/util/EnumSet", "java/util/EnumMap", "java/nio/ByteBuffer", "java/nio/ByteOrder",
	"java/lang/ThreadLocal", "java/util/function/Supplier", "java/util/function/Consumer",
	"jdk/vm/ci/meta/JavaKind", "jdk/vm/ci/meta/Constant", "jdk/vm/ci/meta/JavaValue",
	"jdk/vm/ci/meta/SerializableConstant", "jdk/vm/ci/meta/JavaConstant",
	"jdk/vm/ci/meta/PrimitiveConstant", "jdk/vm/ci/meta/JavaType",
	"jdk/vm/ci/meta/ResolvedJavaType", "jdk/vm/ci/meta/JavaMethod",
	"jdk/vm/ci/meta/JavaField", "jdk/vm/ci/meta/ResolvedJavaField",
	"jdk/vm/ci/meta/Signature", "jdk/vm/ci/meta/ModifiersProvider",
	"jdk/vm/ci/meta/Annotated", "jdk/vm/ci/meta/InvokeTarget",
	"jdk/vm/ci/meta/ConstantPool", "jdk/vm/ci/meta/ProfilingInfo",
	"jdk/vm/ci/meta/MetaAccessProvider", "jdk/vm/ci/meta/ConstantReflectionProvider",
	"jdk/vm/ci/meta/Assumptions", "jdk/vm/ci/meta/Assumptions$Assumption",
	"jdk/vm/ci/meta/Assumptions$AssumptionResult", "jdk/vm/ci/meta/SpeculationLog",
	"jdk/vm/ci/meta/SpeculationLog$Speculation",
	"jdk/vm/ci/meta/SpeculationLog$SpeculationReason",
	"jdk/vm/ci/meta/DeoptimizationAction", "jdk/vm/ci/meta/DeoptimizationReason",
	"jdk/vm/ci/meta/TriState", "jdk/vm/ci/meta/ExceptionHandler",
	"jdk/vm/ci/meta/LineNumberTable", "jdk/vm/ci/meta/LocalVariableTable",
	"jdk/vm/ci/meta/AnnotationData", "jdk/vm/ci/meta/PlatformKind",
	"jdk/vm/ci/meta/ValueKind", "jdk/vm/ci/meta/Value", "jdk/vm/ci/meta/AllocatableValue",
	"jdk/vm/ci/meta/MethodHandleAccessProvider", "jdk/vm/ci/meta/MemoryAccessProvider",
	"jdk/vm/ci/code/Architecture", "jdk/vm/ci/code/TargetDescription",
	"jdk/vm/ci/code/Register", "jdk/vm/ci/code/Register$RegisterCategory",
	"jdk/vm/ci/code/RegisterArray", "jdk/vm/ci/code/InstalledCode",
	"jdk/vm/ci/code/CompiledCode", "jdk/vm/ci/code/CodeCacheProvider",
	"jdk/vm/ci/code/RegisterConfig", "jdk/vm/ci/code/CallingConvention",
	"jdk/vm/ci/code/CallingConvention$Type", "jdk/vm/ci/code/CompilationRequest",
	"jdk/vm/ci/code/CompilationRequestResult", "jdk/vm/ci/code/BailoutException",
	"jdk/vm/ci/code/BytecodePosition", "jdk/vm/ci/code/BytecodeFrame",
	"jdk/vm/ci/code/ValueKindFactory", "jdk/vm/ci/code/stack/StackIntrospection",
	"jdk/vm/ci/amd64/AMD64", "jdk/vm/ci/aarch64/AArch64",
	"jdk/vm/ci/runtime/JVMCI", "jdk/vm/ci/runtime/JVMCIRuntime",
	"jdk/vm/ci/runtime/JVMCICompiler", "jdk/vm/ci/runtime/JVMCIBackend",
	"jdk/vm/ci/services/Services", "jdk/vm/ci/services/JVMCIServiceLocator",
}

func init() {
	for name, def := range map[string]builtinDef{
		"jdk/vm/ci/meta/Constant": {
			Name: "jdk/vm/ci/meta/Constant", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"isDefaultForKind", "()Z"}, {"toValueString", "()Ljava/lang/String;"}},
		},
		"jdk/vm/ci/meta/JavaValue": {
			Name: "jdk/vm/ci/meta/JavaValue", Super: "java/lang/Object", IsIface: true, Size: 8,
		},
		"jdk/vm/ci/meta/SerializableConstant": {
			Name: "jdk/vm/ci/meta/SerializableConstant", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getSerializedSize", "()I"}, {"serialize", "(Ljava/nio/ByteBuffer;)V"}},
		},
		"jdk/vm/ci/meta/JavaConstant": {
			Name: "jdk/vm/ci/meta/JavaConstant", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getJavaKind", "()Ljdk/vm/ci/meta/JavaKind;"}, {"isNull", "()Z"},
				{"isDefaultForKind", "()Z"}, {"asBoxedPrimitive", "()Ljava/lang/Object;"},
				{"asInt", "()I"}, {"asBoolean", "()Z"}, {"asLong", "()J"},
				{"asFloat", "()F"}, {"asDouble", "()D"}, {"toValueString", "()Ljava/lang/String;"},
				{"forDouble", "(D)Ljdk/vm/ci/meta/PrimitiveConstant;"},
				{"forFloat", "(F)Ljdk/vm/ci/meta/PrimitiveConstant;"},
				{"forLong", "(J)Ljdk/vm/ci/meta/PrimitiveConstant;"},
				{"forInt", "(I)Ljdk/vm/ci/meta/PrimitiveConstant;"},
				{"forByte", "(B)Ljdk/vm/ci/meta/PrimitiveConstant;"},
				{"forBoolean", "(Z)Ljdk/vm/ci/meta/PrimitiveConstant;"},
				{"forChar", "(C)Ljdk/vm/ci/meta/PrimitiveConstant;"},
				{"forShort", "(S)Ljdk/vm/ci/meta/PrimitiveConstant;"},
				{"forIntegerKind", "(Ljdk/vm/ci/meta/JavaKind;J)Ljdk/vm/ci/meta/PrimitiveConstant;"},
				{"forPrimitiveInt", "(IJ)Ljdk/vm/ci/meta/PrimitiveConstant;"},
				{"forPrimitive", "(Ljdk/vm/ci/meta/JavaKind;J)Ljdk/vm/ci/meta/PrimitiveConstant;"},
				{"forBoxedPrimitive", "(Ljava/lang/Object;)Ljdk/vm/ci/meta/PrimitiveConstant;"},
				{"forIllegal", "()Ljdk/vm/ci/meta/PrimitiveConstant;"},
				{"defaultForKind", "(Ljdk/vm/ci/meta/JavaKind;)Ljdk/vm/ci/meta/JavaConstant;"},
				{"isNull", "(Ljdk/vm/ci/meta/Constant;)Z"},
				{"toString", "(Ljdk/vm/ci/meta/JavaConstant;)Ljava/lang/String;"},
			},
		},
		"jdk/vm/ci/meta/PrimitiveConstant": {
			Name: "jdk/vm/ci/meta/PrimitiveConstant", Super: "java/lang/Object", Size: 24,
			Methods: [][2]string{
				{"<init>", "(Ljdk/vm/ci/meta/JavaKind;J)V"}, {"getRawValue", "()J"},
				{"getJavaKind", "()Ljdk/vm/ci/meta/JavaKind;"}, {"isNull", "()Z"},
				{"isDefaultForKind", "()Z"}, {"asBoolean", "()Z"}, {"asInt", "()I"},
				{"asLong", "()J"}, {"asFloat", "()F"}, {"asDouble", "()D"},
				{"asBoxedPrimitive", "()Ljava/lang/Object;"}, {"getSerializedSize", "()I"},
				{"serialize", "(Ljava/nio/ByteBuffer;)V"}, {"hashCode", "()I"},
				{"equals", "(Ljava/lang/Object;)Z"}, {"toString", "()Ljava/lang/String;"},
				{"toValueString", "()Ljava/lang/String;"},
			},
		},
		"jdk/vm/ci/meta/JavaType": {
			Name: "jdk/vm/ci/meta/JavaType", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getName", "()Ljava/lang/String;"}, {"getComponentType", "()Ljdk/vm/ci/meta/JavaType;"},
				{"getArrayClass", "()Ljdk/vm/ci/meta/JavaType;"}, {"getJavaKind", "()Ljdk/vm/ci/meta/JavaKind;"},
				{"resolve", "(Ljdk/vm/ci/meta/ResolvedJavaType;)Ljdk/vm/ci/meta/ResolvedJavaType;"},
			},
		},
		"jdk/vm/ci/meta/ResolvedJavaType": {
			Name: "jdk/vm/ci/meta/ResolvedJavaType", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getName", "()Ljava/lang/String;"}, {"getModifiers", "()I"},
				{"isInterface", "()Z"}, {"isInstanceClass", "()Z"}, {"isPrimitive", "()Z"},
				{"isEnum", "()Z"}, {"isInitialized", "()Z"}, {"initialize", "()V"},
				{"isLinked", "()Z"}, {"isAssignableFrom", "(Ljdk/vm/ci/meta/ResolvedJavaType;)Z"},
				{"isInstance", "(Ljdk/vm/ci/meta/JavaConstant;)Z"},
				{"getSuperclass", "()Ljdk/vm/ci/meta/ResolvedJavaType;"},
				{"getComponentType", "()Ljdk/vm/ci/meta/ResolvedJavaType;"},
				{"getArrayClass", "()Ljdk/vm/ci/meta/ResolvedJavaType;"},
				{"getDeclaredMethods", "()[Ljdk/vm/ci/meta/ResolvedJavaMethod;"},
				{"getDeclaredConstructors", "()[Ljdk/vm/ci/meta/ResolvedJavaMethod;"},
			},
		},
		"jdk/vm/ci/meta/JavaMethod": {
			Name: "jdk/vm/ci/meta/JavaMethod", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getName", "()Ljava/lang/String;"}, {"getDeclaringClass", "()Ljdk/vm/ci/meta/JavaType;"},
				{"getSignature", "()Ljdk/vm/ci/meta/Signature;"}, {"format", "(Ljava/lang/String;)Ljava/lang/String;"},
			},
		},
		"jdk/vm/ci/meta/InvokeTarget": {
			Name: "jdk/vm/ci/meta/InvokeTarget", Super: "java/lang/Object", IsIface: true, Size: 8,
		},
		"jdk/vm/ci/meta/ModifiersProvider": {
			Name: "jdk/vm/ci/meta/ModifiersProvider", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getModifiers", "()I"}},
		},
		"jdk/vm/ci/meta/Annotated": {
			Name: "jdk/vm/ci/meta/Annotated", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getAnnotationData", "(Ljdk/vm/ci/meta/ResolvedJavaType;)Ljdk/vm/ci/meta/AnnotationData;"},
				{"getAnnotationData", "(Ljdk/vm/ci/meta/ResolvedJavaType;Ljdk/vm/ci/meta/ResolvedJavaType;[Ljdk/vm/ci/meta/ResolvedJavaType;)Ljava/util/List;"},
			},
		},
		"jdk/vm/ci/meta/ResolvedJavaMethod": {
			Name: "jdk/vm/ci/meta/ResolvedJavaMethod", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getName", "()Ljava/lang/String;"}, {"getDeclaringClass", "()Ljdk/vm/ci/meta/ResolvedJavaType;"},
				{"getSignature", "()Ljdk/vm/ci/meta/Signature;"}, {"getModifiers", "()I"},
				{"getCode", "()[B"}, {"getCodeSize", "()I"}, {"getMaxLocals", "()I"},
				{"getMaxStackSize", "()I"}, {"isSynthetic", "()Z"}, {"isVarArgs", "()Z"},
				{"isBridge", "()Z"}, {"isDefault", "()Z"}, {"isClassInitializer", "()Z"},
				{"isConstructor", "()Z"}, {"canBeStaticallyBound", "()Z"},
				{"getExceptionHandlers", "()[Ljdk/vm/ci/meta/ExceptionHandler;"},
				{"asStackTraceElement", "(I)Ljava/lang/StackTraceElement;"},
				{"getProfilingInfo", "()Ljdk/vm/ci/meta/ProfilingInfo;"},
				{"getProfilingInfo", "(ZZ)Ljdk/vm/ci/meta/ProfilingInfo;"},
				{"reprofile", "()V"}, {"getConstantPool", "()Ljdk/vm/ci/meta/ConstantPool;"},
				{"getLineNumberTable", "()Ljdk/vm/ci/meta/LineNumberTable;"},
				{"getLocalVariableTable", "()Ljdk/vm/ci/meta/LocalVariableTable;"},
				{"getSpeculationLog", "()Ljdk/vm/ci/meta/SpeculationLog;"},
				{"format", "(Ljava/lang/String;)Ljava/lang/String;"},
			},
		},
		"jdk/vm/ci/meta/JavaField": {
			Name: "jdk/vm/ci/meta/JavaField", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getName", "()Ljava/lang/String;"}, {"getType", "()Ljdk/vm/ci/meta/JavaType;"},
				{"getDeclaringClass", "()Ljdk/vm/ci/meta/JavaType;"},
			},
		},
		"jdk/vm/ci/meta/ResolvedJavaField": {
			Name: "jdk/vm/ci/meta/ResolvedJavaField", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getName", "()Ljava/lang/String;"}, {"getType", "()Ljdk/vm/ci/meta/JavaType;"},
				{"getDeclaringClass", "()Ljdk/vm/ci/meta/ResolvedJavaType;"},
				{"getModifiers", "()I"}, {"getOffset", "()I"},
			},
		},
		"jdk/vm/ci/meta/Signature": {
			Name: "jdk/vm/ci/meta/Signature", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getParameterCount", "(Z)I"},
				{"getParameterType", "(ILjdk/vm/ci/meta/ResolvedJavaType;)Ljdk/vm/ci/meta/JavaType;"},
				{"getReturnType", "(Ljdk/vm/ci/meta/ResolvedJavaType;)Ljdk/vm/ci/meta/JavaType;"},
				{"toMethodDescriptor", "()Ljava/lang/String;"},
			},
		},
		"jdk/vm/ci/meta/ConstantPool": {
			Name: "jdk/vm/ci/meta/ConstantPool", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"length", "()I"}, {"loadReferencedType", "(II)V"},
				{"lookupType", "(II)Ljdk/vm/ci/meta/JavaType;"},
				{"lookupField", "(ILjdk/vm/ci/meta/ResolvedJavaMethod;I)Ljdk/vm/ci/meta/JavaField;"},
				{"lookupMethod", "(II)Ljdk/vm/ci/meta/JavaMethod;"},
				{"lookupUtf8", "(I)Ljava/lang/String;"},
				{"lookupSignature", "(I)Ljdk/vm/ci/meta/Signature;"},
				{"lookupConstant", "(I)Ljava/lang/Object;"},
			},
		},
		"jdk/vm/ci/meta/ProfilingInfo": {
			Name: "jdk/vm/ci/meta/ProfilingInfo", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getCodeSize", "()I"}, {"getBranchTakenProbability", "(I)D"},
				{"getExceptionSeen", "(I)Ljdk/vm/ci/meta/TriState;"},
				{"getNullSeen", "(I)Ljdk/vm/ci/meta/TriState;"},
				{"getExecutionCount", "(I)I"},
				{"getDeoptimizationCount", "(Ljdk/vm/ci/meta/DeoptimizationReason;)I"},
				{"isMature", "()Z"}, {"setMature", "()V"},
			},
		},
		"jdk/vm/ci/meta/MetaAccessProvider": {
			Name: "jdk/vm/ci/meta/MetaAccessProvider", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"lookupJavaType", "(Ljava/lang/Class;)Ljdk/vm/ci/meta/ResolvedJavaType;"},
				{"lookupJavaMethod", "(Ljava/lang/reflect/Executable;)Ljdk/vm/ci/meta/ResolvedJavaMethod;"},
				{"lookupJavaField", "(Ljava/lang/reflect/Field;)Ljdk/vm/ci/meta/ResolvedJavaField;"},
				{"parseMethodDescriptor", "(Ljava/lang/String;)Ljdk/vm/ci/meta/Signature;"},
				{"getMemorySize", "(Ljdk/vm/ci/meta/JavaConstant;)J"},
				{"encodeDeoptActionAndReason", "(Ljdk/vm/ci/meta/DeoptimizationAction;Ljdk/vm/ci/meta/DeoptimizationReason;I)Ljdk/vm/ci/meta/JavaConstant;"},
				{"getArrayBaseOffset", "(Ljdk/vm/ci/meta/JavaKind;)I"},
				{"getArrayIndexScale", "(Ljdk/vm/ci/meta/JavaKind;)I"},
			},
		},
		"jdk/vm/ci/meta/ConstantReflectionProvider": {
			Name: "jdk/vm/ci/meta/ConstantReflectionProvider", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"constantEquals", "(Ljdk/vm/ci/meta/Constant;Ljdk/vm/ci/meta/Constant;)Ljava/lang/Boolean;"},
				{"readArrayLength", "(Ljdk/vm/ci/meta/JavaConstant;)Ljava/lang/Integer;"},
				{"readArrayElement", "(Ljdk/vm/ci/meta/JavaConstant;I)Ljdk/vm/ci/meta/JavaConstant;"},
				{"readFieldValue", "(Ljdk/vm/ci/meta/ResolvedJavaField;Ljdk/vm/ci/meta/JavaConstant;)Ljdk/vm/ci/meta/JavaConstant;"},
				{"boxPrimitive", "(Ljdk/vm/ci/meta/JavaConstant;)Ljdk/vm/ci/meta/JavaConstant;"},
				{"unboxPrimitive", "(Ljdk/vm/ci/meta/JavaConstant;)Ljdk/vm/ci/meta/JavaConstant;"},
				{"forString", "(Ljava/lang/String;)Ljdk/vm/ci/meta/JavaConstant;"},
				{"asJavaType", "(Ljdk/vm/ci/meta/Constant;)Ljdk/vm/ci/meta/ResolvedJavaType;"},
				{"asJavaClass", "(Ljdk/vm/ci/meta/ResolvedJavaType;)Ljdk/vm/ci/meta/JavaConstant;"},
				{"asObjectHub", "(Ljdk/vm/ci/meta/ResolvedJavaType;)Ljdk/vm/ci/meta/Constant;"},
				{"getMethodHandleAccess", "()Ljdk/vm/ci/meta/MethodHandleAccessProvider;"},
				{"getMemoryAccessProvider", "()Ljdk/vm/ci/meta/MemoryAccessProvider;"},
			},
		},
		"jdk/vm/ci/meta/MethodHandleAccessProvider": {
			Name: "jdk/vm/ci/meta/MethodHandleAccessProvider", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"lookupMethodHandleIntrinsic", "(Ljdk/vm/ci/meta/ResolvedJavaMethod;)Ljdk/vm/ci/meta/MethodHandleAccessProvider$IntrinsicMethod;"},
				{"resolveInvokeBasicTarget", "(Ljdk/vm/ci/meta/JavaConstant;Z)Ljdk/vm/ci/meta/ResolvedJavaMethod;"},
				{"resolveLinkToTarget", "(Ljdk/vm/ci/meta/JavaConstant;)Ljdk/vm/ci/meta/ResolvedJavaMethod;"},
			},
		},
		"jdk/vm/ci/meta/MethodHandleAccessProvider$IntrinsicMethod": {
			Name: "jdk/vm/ci/meta/MethodHandleAccessProvider$IntrinsicMethod", Super: "java/lang/Object", IsIface: true, Size: 8,
		},
		"jdk/vm/ci/meta/MemoryAccessProvider": {
			Name: "jdk/vm/ci/meta/MemoryAccessProvider", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"readPrimitiveConstant", "(Ljdk/vm/ci/meta/JavaKind;Ljdk/vm/ci/meta/Constant;JI)Ljdk/vm/ci/meta/JavaConstant;"},
				{"readObjectConstant", "(Ljdk/vm/ci/meta/Constant;J)Ljdk/vm/ci/meta/JavaConstant;"},
			},
		},
		"jdk/vm/ci/meta/PlatformKind": {
			Name: "jdk/vm/ci/meta/PlatformKind", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"name", "()Ljava/lang/String;"}, {"getSizeInBytes", "()I"},
				{"getVectorLength", "()I"}, {"getTypeChar", "()C"}},
		},
		"jdk/vm/ci/meta/ValueKind": {
			Name: "jdk/vm/ci/meta/ValueKind", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "(Ljdk/vm/ci/meta/PlatformKind;)V"},
				{"getPlatformKind", "()Ljdk/vm/ci/meta/PlatformKind;"},
				{"getKindSuffix", "()Ljava/lang/String;"},
			},
		},
		"jdk/vm/ci/meta/Value": {
			Name: "jdk/vm/ci/meta/Value", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "(Ljdk/vm/ci/meta/ValueKind;)V"},
				{"getValueKind", "()Ljdk/vm/ci/meta/ValueKind;"},
				{"getPlatformKind", "()Ljdk/vm/ci/meta/PlatformKind;"},
				{"equals", "(Ljava/lang/Object;)Z"}, {"hashCode", "()I"},
			},
		},
		"jdk/vm/ci/meta/AllocatableValue": {
			Name: "jdk/vm/ci/meta/AllocatableValue", Super: "jdk/vm/ci/meta/Value", Size: 16,
			Methods: [][2]string{{"<init>", "(Ljdk/vm/ci/meta/ValueKind;)V"}},
		},
		"jdk/vm/ci/meta/Assumptions$Assumption": {
			Name: "jdk/vm/ci/meta/Assumptions$Assumption", Super: "java/lang/Object", IsIface: true, Size: 8,
		},
		"jdk/vm/ci/meta/Assumptions": {
			Name: "jdk/vm/ci/meta/Assumptions", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "()V"}, {"isEmpty", "()Z"}, {"hashCode", "()I"},
				{"equals", "(Ljava/lang/Object;)Z"}, {"iterator", "()Ljava/util/Iterator;"},
				{"record", "(Ljdk/vm/ci/meta/Assumptions$Assumption;)V"},
				{"record", "(Ljdk/vm/ci/meta/Assumptions;)V"},
				{"toArray", "()[Ljdk/vm/ci/meta/Assumptions$Assumption;"},
				{"toString", "()Ljava/lang/String;"},
			},
		},
		"jdk/vm/ci/meta/Assumptions$AssumptionResult": {
			Name: "jdk/vm/ci/meta/Assumptions$AssumptionResult", Super: "java/lang/Object", Size: 24,
			Methods: [][2]string{
				{"<init>", "(Ljava/lang/Object;)V"},
				{"<init>", "(Ljava/lang/Object;[Ljdk/vm/ci/meta/Assumptions$Assumption;)V"},
				{"getResult", "()Ljava/lang/Object;"}, {"isAssumptionFree", "()Z"},
				{"add", "(Ljdk/vm/ci/meta/Assumptions$AssumptionResult;)V"},
				{"canRecordTo", "(Ljdk/vm/ci/meta/Assumptions;)Z"},
				{"recordTo", "(Ljdk/vm/ci/meta/Assumptions;)V"},
				{"toString", "()Ljava/lang/String;"},
			},
		},
		"jdk/vm/ci/meta/SpeculationLog": {
			Name: "jdk/vm/ci/meta/SpeculationLog", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"collectFailedSpeculations", "()V"},
				{"maySpeculate", "(Ljdk/vm/ci/meta/SpeculationLog$SpeculationReason;)Z"},
				{"speculate", "(Ljdk/vm/ci/meta/SpeculationLog$SpeculationReason;)Ljdk/vm/ci/meta/SpeculationLog$Speculation;"},
				{"hasSpeculations", "()Z"},
				{"lookupSpeculation", "(Ljdk/vm/ci/meta/JavaConstant;)Ljdk/vm/ci/meta/SpeculationLog$Speculation;"},
			},
		},
		"jdk/vm/ci/meta/SpeculationLog$Speculation": {
			Name: "jdk/vm/ci/meta/SpeculationLog$Speculation", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "(Ljdk/vm/ci/meta/SpeculationLog$SpeculationReason;)V"},
				{"getReason", "()Ljdk/vm/ci/meta/SpeculationLog$SpeculationReason;"},
				{"toString", "()Ljava/lang/String;"}, {"equals", "(Ljava/lang/Object;)Z"},
				{"hashCode", "()I"},
			},
		},
		"jdk/vm/ci/meta/SpeculationLog$SpeculationReason": {
			Name: "jdk/vm/ci/meta/SpeculationLog$SpeculationReason", Super: "java/lang/Object", IsIface: true, Size: 8,
		},
		"jdk/vm/ci/meta/ExceptionHandler": {
			Name: "jdk/vm/ci/meta/ExceptionHandler", Super: "java/lang/Object", Size: 32,
			Methods: [][2]string{
				{"<init>", "(IIIILjdk/vm/ci/meta/JavaType;)V"},
				{"getStartBCI", "()I"}, {"getEndBCI", "()I"}, {"getHandlerBCI", "()I"},
				{"catchTypeCPI", "()I"}, {"isCatchAll", "()Z"},
				{"getCatchType", "()Ljdk/vm/ci/meta/JavaType;"},
				{"equals", "(Ljava/lang/Object;)Z"}, {"toString", "()Ljava/lang/String;"},
				{"hashCode", "()I"},
			},
		},
		"jdk/vm/ci/meta/LineNumberTable": {
			Name: "jdk/vm/ci/meta/LineNumberTable", Super: "java/lang/Object", IsIface: true, Size: 8,
		},
		"jdk/vm/ci/meta/LocalVariableTable": {
			Name: "jdk/vm/ci/meta/LocalVariableTable", Super: "java/lang/Object", IsIface: true, Size: 8,
		},
		"jdk/vm/ci/meta/AnnotationData": {
			Name: "jdk/vm/ci/meta/AnnotationData", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "(Ljdk/vm/ci/meta/JavaType;[Ljava/util/Map$Entry;)V"},
				{"getAnnotationType", "()Ljdk/vm/ci/meta/JavaType;"},
				{"get", "(Ljava/lang/String;Ljava/lang/Class;)Ljava/lang/Object;"},
				{"toString", "()Ljava/lang/String;"}, {"equals", "(Ljava/lang/Object;)Z"},
				{"hashCode", "()I"},
			},
		},
		"jdk/vm/ci/code/Architecture": {
			Name: "jdk/vm/ci/code/Architecture", Super: "java/lang/Object", Size: 24,
			Methods: [][2]string{
				{"<init>", "(Ljava/lang/String;Ljdk/vm/ci/meta/PlatformKind;Ljava/nio/ByteOrder;ZLjdk/vm/ci/code/RegisterArray;III)V"},
				{"getFeatures", "()Ljava/util/Set;"}, {"toString", "()Ljava/lang/String;"},
				{"getWordSize", "()I"}, {"getWordKind", "()Ljdk/vm/ci/meta/PlatformKind;"},
				{"getName", "()Ljava/lang/String;"}, {"getRegisters", "()Ljdk/vm/ci/code/RegisterArray;"},
				{"getAvailableValueRegisters", "()Ljdk/vm/ci/code/RegisterArray;"},
				{"getByteOrder", "()Ljava/nio/ByteOrder;"},
				{"supportsUnalignedMemoryAccess", "()Z"}, {"getReturnAddressSize", "()I"},
				{"getMachineCodeCallDisplacementOffset", "()I"},
				{"canStoreValue", "(Ljdk/vm/ci/code/Register$RegisterCategory;Ljdk/vm/ci/meta/PlatformKind;)Z"},
				{"getLargestStorableKind", "(Ljdk/vm/ci/code/Register$RegisterCategory;)Ljdk/vm/ci/meta/PlatformKind;"},
				{"getPlatformKind", "(Ljdk/vm/ci/meta/JavaKind;)Ljdk/vm/ci/meta/PlatformKind;"},
				{"equals", "(Ljava/lang/Object;)Z"}, {"hashCode", "()I"},
			},
		},
		"jdk/vm/ci/amd64/AMD64": {
			Name: "jdk/vm/ci/amd64/AMD64", Super: "jdk/vm/ci/code/Architecture", Size: 24,
			Methods: [][2]string{
				{"<init>", "(Ljava/util/EnumSet;Ljava/util/EnumSet;)V"},
				{"getFeatures", "()Ljava/util/EnumSet;"}, {"getFlags", "()Ljava/util/EnumSet;"},
				{"getAvailableValueRegisters", "()Ljdk/vm/ci/code/RegisterArray;"},
				{"getPlatformKind", "(Ljdk/vm/ci/meta/JavaKind;)Ljdk/vm/ci/meta/PlatformKind;"},
				{"canStoreValue", "(Ljdk/vm/ci/code/Register$RegisterCategory;Ljdk/vm/ci/meta/PlatformKind;)Z"},
				{"getLargestStorableKind", "(Ljdk/vm/ci/code/Register$RegisterCategory;)Ljdk/vm/ci/meta/PlatformKind;"},
			},
		},
		"jdk/vm/ci/aarch64/AArch64": {
			Name: "jdk/vm/ci/aarch64/AArch64", Super: "jdk/vm/ci/code/Architecture", Size: 24,
			Methods: [][2]string{
				{"<init>", "(Ljava/util/EnumSet;Ljava/util/EnumSet;)V"},
				{"getFeatures", "()Ljava/util/EnumSet;"}, {"getFlags", "()Ljava/util/EnumSet;"},
				{"getPlatformKind", "(Ljdk/vm/ci/meta/JavaKind;)Ljdk/vm/ci/meta/PlatformKind;"},
				{"canStoreValue", "(Ljdk/vm/ci/code/Register$RegisterCategory;Ljdk/vm/ci/meta/PlatformKind;)Z"},
				{"getLargestStorableKind", "(Ljdk/vm/ci/code/Register$RegisterCategory;)Ljdk/vm/ci/meta/PlatformKind;"},
			},
		},
		"jdk/vm/ci/code/TargetDescription": {
			Name: "jdk/vm/ci/code/TargetDescription", Super: "java/lang/Object", Size: 80,
			Fields: map[string]int{
				"linuxOsZ": 8, "macOsZ": 16, "archLjdk/vm/ci/code/Architecture;": 24,
				"isMPZ": 32, "inlineObjectsZ": 40, "wordSizeI": 48,
				"wordJavaKindLjdk/vm/ci/meta/JavaKind;": 56, "stackAlignmentI": 64,
				"implicitNullCheckLimitI": 72,
			},
			Methods: [][2]string{
				{"<init>", "(Ljdk/vm/ci/code/Architecture;ZIIZ)V"},
				{"hashCode", "()I"}, {"equals", "(Ljava/lang/Object;)Z"}, {"toString", "()Ljava/lang/String;"},
			},
		},
		"jdk/vm/ci/code/Register$RegisterCategory": {
			Name: "jdk/vm/ci/code/Register$RegisterCategory", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{{"<init>", "(Ljava/lang/String;)V"},
				{"<init>", "(Ljava/lang/String;Z)V"}, {"toString", "()Ljava/lang/String;"},
				{"hashCode", "()I"}, {"equals", "(Ljava/lang/Object;)Z"}},
		},
		"jdk/vm/ci/code/Register": {
			Name: "jdk/vm/ci/code/Register", Super: "java/lang/Object", Size: 40,
			Fields: map[string]int{
				"numberI": 8, "nameLjava/lang/String;": 16, "encodingI": 24,
				"categoryLjdk/vm/ci/code/Register$RegisterCategory;": 32,
			},
			Methods: [][2]string{
				{"<init>", "(IILjava/lang/String;Ljdk/vm/ci/code/Register$RegisterCategory;)V"},
				{"encoding", "()I"}, {"getRegisterCategory", "()Ljdk/vm/ci/code/Register$RegisterCategory;"},
				{"mayContainReference", "()Z"}, {"isValid", "()Z"},
				{"toString", "()Ljava/lang/String;"}, {"compareTo", "(Ljdk/vm/ci/code/Register;)I"},
				{"hashCode", "()I"}, {"equals", "(Ljava/lang/Object;)Z"},
			},
		},
		"jdk/vm/ci/code/RegisterArray": {
			Name: "jdk/vm/ci/code/RegisterArray", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "([Ljdk/vm/ci/code/Register;)V"},
				{"<init>", "(Ljava/util/Collection;)V"},
				{"size", "()I"}, {"get", "(I)Ljdk/vm/ci/code/Register;"},
				{"asList", "()Ljava/util/List;"}, {"toArray", "()[Ljdk/vm/ci/code/Register;"},
				{"iterator", "()Ljava/util/Iterator;"}, {"hashCode", "()I"},
				{"equals", "(Ljava/lang/Object;)Z"}, {"toString", "()Ljava/lang/String;"},
			},
		},
		"jdk/vm/ci/code/CompiledCode": {
			Name: "jdk/vm/ci/code/CompiledCode", Super: "java/lang/Object", IsIface: true, Size: 8,
		},
		"jdk/vm/ci/code/InstalledCode": {
			Name: "jdk/vm/ci/code/InstalledCode", Super: "java/lang/Object", Size: 48,
			Fields: map[string]int{"addressJ": 8, "entryPointJ": 16, "versionJ": 24, "nameLjava/lang/String;": 32},
			Methods: [][2]string{
				{"<init>", "(Ljava/lang/String;)V"}, {"getAddress", "()J"},
				{"getEntryPoint", "()J"}, {"getVersion", "()J"}, {"getName", "()Ljava/lang/String;"},
				{"getStart", "()J"}, {"isValid", "()Z"}, {"isAlive", "()Z"},
				{"getCode", "()[B"}, {"invalidate", "()V"}, {"invalidate", "(Z)V"},
			},
		},
		"jdk/vm/ci/code/CodeCacheProvider": {
			Name: "jdk/vm/ci/code/CodeCacheProvider", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"installCode", "(Ljdk/vm/ci/meta/ResolvedJavaMethod;Ljdk/vm/ci/code/CompiledCode;Ljdk/vm/ci/code/InstalledCode;Ljdk/vm/ci/meta/SpeculationLog;Z)Ljdk/vm/ci/code/InstalledCode;"},
				{"invalidateInstalledCode", "(Ljdk/vm/ci/code/InstalledCode;)V"},
				{"getRegisterConfig", "()Ljdk/vm/ci/code/RegisterConfig;"},
				{"getMinimumOutgoingSize", "()I"}, {"getTarget", "()Ljdk/vm/ci/code/TargetDescription;"},
				{"createSpeculationLog", "()Ljdk/vm/ci/meta/SpeculationLog;"},
				{"getMaxCallTargetOffset", "(J)J"}, {"shouldDebugNonSafepoints", "()Z"},
			},
		},
		"jdk/vm/ci/code/RegisterConfig": {
			Name: "jdk/vm/ci/code/RegisterConfig", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getReturnRegister", "(Ljdk/vm/ci/meta/JavaKind;)Ljdk/vm/ci/code/Register;"},
				{"getFrameRegister", "()Ljdk/vm/ci/code/Register;"},
				{"getCallingConventionRegisters", "(Ljdk/vm/ci/code/CallingConvention$Type;Ljdk/vm/ci/meta/JavaKind;)Ljdk/vm/ci/code/RegisterArray;"},
				{"getAllocatableRegisters", "()Ljdk/vm/ci/code/RegisterArray;"},
				{"getCallerSaveRegisters", "()Ljdk/vm/ci/code/RegisterArray;"},
				{"getCalleeSaveRegisters", "()Ljdk/vm/ci/code/RegisterArray;"},
				{"areAllAllocatableRegistersCallerSaved", "()Z"},
			},
		},
		"jdk/vm/ci/code/CallingConvention$Type": {
			Name: "jdk/vm/ci/code/CallingConvention$Type", Super: "java/lang/Object", IsIface: true, Size: 8,
		},
		"jdk/vm/ci/code/CallingConvention": {
			Name: "jdk/vm/ci/code/CallingConvention", Super: "java/lang/Object", Size: 32,
			Methods: [][2]string{
				{"<init>", "(ILjdk/vm/ci/meta/AllocatableValue;[Ljdk/vm/ci/meta/AllocatableValue;)V"},
				{"getReturn", "()Ljdk/vm/ci/meta/AllocatableValue;"},
				{"getArgument", "(I)Ljdk/vm/ci/meta/AllocatableValue;"},
				{"getStackSize", "()I"}, {"getArgumentCount", "()I"},
				{"getArguments", "()[Ljdk/vm/ci/meta/AllocatableValue;"},
				{"toString", "()Ljava/lang/String;"},
			},
		},
		"jdk/vm/ci/code/ValueKindFactory": {
			Name: "jdk/vm/ci/code/ValueKindFactory", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getValueKind", "(Ljdk/vm/ci/meta/JavaKind;)Ljdk/vm/ci/meta/ValueKind;"}},
		},
		"jdk/vm/ci/code/stack/StackIntrospection": {
			Name: "jdk/vm/ci/code/stack/StackIntrospection", Super: "java/lang/Object", IsIface: true, Size: 8,
		},
		"jdk/vm/ci/code/CompilationRequest": {
			Name: "jdk/vm/ci/code/CompilationRequest", Super: "java/lang/Object", Size: 24,
			Methods: [][2]string{
				{"<init>", "(Ljdk/vm/ci/meta/ResolvedJavaMethod;)V"},
				{"<init>", "(Ljdk/vm/ci/meta/ResolvedJavaMethod;I)V"},
				{"getMethod", "()Ljdk/vm/ci/meta/ResolvedJavaMethod;"},
				{"getEntryBCI", "()I"}, {"toString", "()Ljava/lang/String;"},
			},
		},
		"jdk/vm/ci/code/CompilationRequestResult": {
			Name: "jdk/vm/ci/code/CompilationRequestResult", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getFailure", "()Ljava/lang/Object;"}},
		},
		"jdk/vm/ci/code/BailoutException": {
			Name: "jdk/vm/ci/code/BailoutException", Super: "java/lang/RuntimeException", Size: 48,
			Fields: map[string]int{"permanentZ": 40},
			Methods: [][2]string{
				{"<init>", "(Ljava/lang/String;[Ljava/lang/Object;)V"},
				{"<init>", "(Ljava/lang/Throwable;Ljava/lang/String;[Ljava/lang/Object;)V"},
				{"<init>", "(ZLjava/lang/String;[Ljava/lang/Object;)V"},
				{"isPermanent", "()Z"},
			},
		},
		"jdk/vm/ci/code/BytecodePosition": {
			Name: "jdk/vm/ci/code/BytecodePosition", Super: "java/lang/Object", Size: 32,
			Fields: map[string]int{
				"callerLjdk/vm/ci/code/BytecodePosition;":   8,
				"methodLjdk/vm/ci/meta/ResolvedJavaMethod;": 16, "bciI": 24,
			},
			Methods: [][2]string{
				{"<init>", "(Ljdk/vm/ci/code/BytecodePosition;Ljdk/vm/ci/meta/ResolvedJavaMethod;I)V"},
				{"toString", "()Ljava/lang/String;"}, {"equals", "(Ljava/lang/Object;)Z"},
				{"hashCode", "()I"}, {"getBCI", "()I"},
				{"getMethod", "()Ljdk/vm/ci/meta/ResolvedJavaMethod;"},
				{"getCaller", "()Ljdk/vm/ci/code/BytecodePosition;"},
				{"addCaller", "(Ljdk/vm/ci/code/BytecodePosition;)Ljdk/vm/ci/code/BytecodePosition;"},
			},
		},
		"jdk/vm/ci/code/BytecodeFrame": {
			Name: "jdk/vm/ci/code/BytecodeFrame", Super: "jdk/vm/ci/code/BytecodePosition", Size: 80,
			Methods: [][2]string{
				{"<init>", "(Ljdk/vm/ci/code/BytecodeFrame;Ljdk/vm/ci/meta/ResolvedJavaMethod;IZZ[Ljdk/vm/ci/meta/JavaValue;[Ljdk/vm/ci/meta/JavaKind;III)V"},
				{"isPlaceholderBci", "(I)Z"},
				{"getPlaceholderBciName", "(I)Ljava/lang/String;"},
				{"caller", "()Ljdk/vm/ci/code/BytecodeFrame;"},
			},
		},
		"jdk/vm/ci/runtime/JVMCI": {
			Name: "jdk/vm/ci/runtime/JVMCI", Super: "java/lang/Object", Size: 8,
			Methods: [][2]string{{"<init>", "()V"}, {"initialize", "()V"},
				{"getRuntime", "()Ljdk/vm/ci/runtime/JVMCIRuntime;"}},
		},
		"jdk/vm/ci/runtime/JVMCIRuntime": {
			Name: "jdk/vm/ci/runtime/JVMCIRuntime", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getCompiler", "()Ljdk/vm/ci/runtime/JVMCICompiler;"},
				{"getHostJVMCIBackend", "()Ljdk/vm/ci/runtime/JVMCIBackend;"},
				{"getJVMCIBackend", "(Ljava/lang/Class;)Ljdk/vm/ci/runtime/JVMCIBackend;"},
			},
		},
		"jdk/vm/ci/runtime/JVMCICompiler": {
			Name: "jdk/vm/ci/runtime/JVMCICompiler", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"compileMethod", "(Ljdk/vm/ci/code/CompilationRequest;)Ljdk/vm/ci/code/CompilationRequestResult;"},
				{"isGCSupported", "(I)Z"},
			},
		},
		"jdk/vm/ci/runtime/JVMCIBackend": {
			Name: "jdk/vm/ci/runtime/JVMCIBackend", Super: "java/lang/Object", Size: 40,
			Methods: [][2]string{
				{"<init>", "(Ljdk/vm/ci/meta/MetaAccessProvider;Ljdk/vm/ci/code/CodeCacheProvider;Ljdk/vm/ci/meta/ConstantReflectionProvider;Ljdk/vm/ci/code/stack/StackIntrospection;)V"},
				{"getMetaAccess", "()Ljdk/vm/ci/meta/MetaAccessProvider;"},
				{"getCodeCache", "()Ljdk/vm/ci/code/CodeCacheProvider;"},
				{"getConstantReflection", "()Ljdk/vm/ci/meta/ConstantReflectionProvider;"},
				{"getTarget", "()Ljdk/vm/ci/code/TargetDescription;"},
				{"getStackIntrospection", "()Ljdk/vm/ci/code/stack/StackIntrospection;"},
			},
		},
		"jdk/vm/ci/services/Services": {
			Name: "jdk/vm/ci/services/Services", Super: "java/lang/Object", Size: 8,
			Methods: [][2]string{
				{"getSavedProperties", "()Ljava/util/Map;"},
				{"getSavedProperty", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;"},
				{"getSavedProperty", "(Ljava/lang/String;)Ljava/lang/String;"},
				{"initializeJVMCI", "()V"},
				{"load", "(Ljava/lang/Class;)Ljava/lang/Iterable;"},
				{"loadSingle", "(Ljava/lang/Class;Z)Ljava/lang/Object;"},
			},
		},
		"jdk/vm/ci/services/JVMCIServiceLocator": {
			Name: "jdk/vm/ci/services/JVMCIServiceLocator", Super: "java/lang/Object", Size: 8,
			Methods: [][2]string{{"<init>", "()V"}, {"getProviders", "(Ljava/lang/Class;)Ljava/util/List;"}},
		},
	} {
		builtinDefs[name] = def
	}
	builtinIfaces["jdk/vm/ci/meta/JavaConstant"] = []string{"jdk/vm/ci/meta/Constant", "jdk/vm/ci/meta/JavaValue"}
	builtinIfaces["jdk/vm/ci/meta/PrimitiveConstant"] = []string{"jdk/vm/ci/meta/JavaConstant", "jdk/vm/ci/meta/SerializableConstant", "jdk/vm/ci/meta/Constant", "jdk/vm/ci/meta/JavaValue"}
	builtinIfaces["jdk/vm/ci/meta/ResolvedJavaType"] = []string{"jdk/vm/ci/meta/JavaType", "jdk/vm/ci/meta/ModifiersProvider", "jdk/vm/ci/meta/Annotated", "java/lang/reflect/AnnotatedElement"}
	builtinIfaces["jdk/vm/ci/meta/ResolvedJavaMethod"] = []string{"jdk/vm/ci/meta/JavaMethod", "jdk/vm/ci/meta/InvokeTarget", "jdk/vm/ci/meta/ModifiersProvider", "jdk/vm/ci/meta/Annotated", "java/lang/reflect/AnnotatedElement"}
	builtinIfaces["jdk/vm/ci/meta/ResolvedJavaField"] = []string{"jdk/vm/ci/meta/JavaField", "jdk/vm/ci/meta/ModifiersProvider", "jdk/vm/ci/meta/Annotated", "java/lang/reflect/AnnotatedElement"}
	builtinIfaces["jdk/vm/ci/code/BailoutException"] = []string{"java/lang/RuntimeException"}
	builtinIfaces["jdk/vm/ci/meta/AllocatableValue"] = []string{"jdk/vm/ci/meta/JavaValue"}

	for i, n := range []string{"NULL_POINTER", "INT_MINUS_1", "INT_0", "INT_1", "INT_2",
		"LONG_0", "LONG_1", "FLOAT_0", "FLOAT_1", "DOUBLE_0", "DOUBLE_1",
		"TRUE", "FALSE", "ILLEGAL"} {
		staticKinds["jdk/vm/ci/meta/JavaConstant."+n] = "jvmci_const_" + strconvIt(i)
	}

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if len(in.Requires) == 0 {
			in.Requires = jvmciReq
		}
		registerRuntimeDecl(in)
		intrinsics[intKey(owner, name, desc)] = in
	}
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: append([]string{"i64"}, params...), Instance: true})
	}
	stat := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params})
	}

	// JavaKind extra surface.
	kind := "jdk/vm/ci/meta/JavaKind"
	inst(kind, "getSlotCount", "()I", "jc_jvmci_kind_slotCount", "i32")
	inst(kind, "needsTwoSlots", "()Z", "jc_jvmci_kind_needsTwoSlots", "i32")
	inst(kind, "getTypeChar", "()C", "jc_jvmci_kind_typeChar", "i32")
	inst(kind, "getBasicType", "()I", "jc_jvmci_kind_basicType", "i32")
	inst(kind, "getJavaName", "()Ljava/lang/String;", "jc_jvmci_kind_javaName", "i64")
	inst(kind, "isPrimitive", "()Z", "jc_jvmci_kind_isPrimitive", "i32")
	inst(kind, "getStackKind", "()Ljdk/vm/ci/meta/JavaKind;", "jc_jvmci_kind_stackKind", "i64")
	inst(kind, "isNumericInteger", "()Z", "jc_jvmci_kind_isNumericInteger", "i32")
	inst(kind, "isUnsigned", "()Z", "jc_jvmci_kind_isUnsigned", "i32")
	inst(kind, "isNumericFloat", "()Z", "jc_jvmci_kind_isNumericFloat", "i32")
	inst(kind, "isObject", "()Z", "jc_jvmci_kind_isObject", "i32")
	stat(kind, "fromTypeString", "(Ljava/lang/String;)Ljdk/vm/ci/meta/JavaKind;", "jc_jvmci_kind_fromTypeString", "i64", "i64")
	stat(kind, "fromWordSize", "(I)Ljdk/vm/ci/meta/JavaKind;", "jc_jvmci_kind_fromWordSize", "i64", "i32")
	stat(kind, "fromPrimitiveOrVoidTypeChar", "(C)Ljdk/vm/ci/meta/JavaKind;", "jc_jvmci_kind_fromTypeChar", "i64", "i32")
	stat(kind, "fromJavaClass", "(Ljava/lang/Class;)Ljdk/vm/ci/meta/JavaKind;", "jc_jvmci_kind_fromClass", "i64", "i64")
	inst(kind, "toJavaClass", "()Ljava/lang/Class;", "jc_jvmci_kind_toClass", "i64")
	inst(kind, "toBoxedJavaClass", "()Ljava/lang/Class;", "jc_jvmci_kind_toBoxedClass", "i64")
	inst(kind, "format", "(Ljava/lang/Object;)Ljava/lang/String;", "jc_jvmci_kind_format", "i64", "i64")
	inst(kind, "getMinValue", "()J", "jc_jvmci_kind_minValue", "i64")
	inst(kind, "getMaxValue", "()J", "jc_jvmci_kind_maxValue", "i64")
	inst(kind, "getByteCount", "()I", "jc_jvmci_kind_byteCount", "i32")
	inst(kind, "getBitCount", "()I", "jc_jvmci_kind_bitCount", "i32")

	// JavaConstant and PrimitiveConstant.
	for _, owner := range []string{"jdk/vm/ci/meta/JavaConstant", "jdk/vm/ci/meta/PrimitiveConstant"} {
		inst(owner, "getJavaKind", "()Ljdk/vm/ci/meta/JavaKind;", "jc_jvmci_const_kind", "i64")
		inst(owner, "isNull", "()Z", "jc_jvmci_const_isNull", "i32")
		inst(owner, "isDefaultForKind", "()Z", "jc_jvmci_const_isDefault", "i32")
		inst(owner, "asBoxedPrimitive", "()Ljava/lang/Object;", "jc_jvmci_const_boxed", "i64")
		inst(owner, "asInt", "()I", "jc_jvmci_const_asInt", "i32")
		inst(owner, "asBoolean", "()Z", "jc_jvmci_const_asBoolean", "i32")
		inst(owner, "asLong", "()J", "jc_jvmci_const_asLong", "i64")
		inst(owner, "asFloat", "()F", "jc_jvmci_const_asFloat", "i64")
		inst(owner, "asDouble", "()D", "jc_jvmci_const_asDouble", "i64")
		inst(owner, "toValueString", "()Ljava/lang/String;", "jc_jvmci_const_valueString", "i64")
		inst(owner, "toString", "()Ljava/lang/String;", "jc_jvmci_const_valueString", "i64")
	}
	pc := "jdk/vm/ci/meta/PrimitiveConstant"
	inst(pc, "<init>", "(Ljdk/vm/ci/meta/JavaKind;J)V", "jc_jvmci_pc_init", "void", "i64", "i64")
	inst(pc, "getRawValue", "()J", "jc_jvmci_const_raw", "i64")
	inst(pc, "getSerializedSize", "()I", "jc_jvmci_const_serializedSize", "i32")
	inst(pc, "serialize", "(Ljava/nio/ByteBuffer;)V", "jc_jvmci_const_serialize", "void", "i64")
	inst(pc, "hashCode", "()I", "jc_jvmci_const_hashCode", "i32")
	inst(pc, "equals", "(Ljava/lang/Object;)Z", "jc_jvmci_const_equals", "i32", "i64")
	jc := "jdk/vm/ci/meta/JavaConstant"
	stat(jc, "forDouble", "(D)Ljdk/vm/ci/meta/PrimitiveConstant;", "jc_jvmci_const_forDouble", "i64", "i64")
	stat(jc, "forFloat", "(F)Ljdk/vm/ci/meta/PrimitiveConstant;", "jc_jvmci_const_forFloat", "i64", "i64")
	stat(jc, "forLong", "(J)Ljdk/vm/ci/meta/PrimitiveConstant;", "jc_jvmci_const_forLong", "i64", "i64")
	stat(jc, "forInt", "(I)Ljdk/vm/ci/meta/PrimitiveConstant;", "jc_jvmci_const_forInt", "i64", "i64")
	stat(jc, "forByte", "(B)Ljdk/vm/ci/meta/PrimitiveConstant;", "jc_jvmci_const_forByte", "i64", "i64")
	stat(jc, "forBoolean", "(Z)Ljdk/vm/ci/meta/PrimitiveConstant;", "jc_jvmci_const_forBoolean", "i64", "i64")
	stat(jc, "forChar", "(C)Ljdk/vm/ci/meta/PrimitiveConstant;", "jc_jvmci_const_forChar", "i64", "i64")
	stat(jc, "forShort", "(S)Ljdk/vm/ci/meta/PrimitiveConstant;", "jc_jvmci_const_forShort", "i64", "i64")
	stat(jc, "forIntegerKind", "(Ljdk/vm/ci/meta/JavaKind;J)Ljdk/vm/ci/meta/PrimitiveConstant;", "jc_jvmci_const_forKind", "i64", "i64", "i64")
	stat(jc, "forPrimitiveInt", "(IJ)Ljdk/vm/ci/meta/PrimitiveConstant;", "jc_jvmci_const_forPrimitiveInt", "i64", "i32", "i64")
	stat(jc, "forPrimitive", "(Ljdk/vm/ci/meta/JavaKind;J)Ljdk/vm/ci/meta/PrimitiveConstant;", "jc_jvmci_const_forKind", "i64", "i64", "i64")
	stat(jc, "forBoxedPrimitive", "(Ljava/lang/Object;)Ljdk/vm/ci/meta/PrimitiveConstant;", "jc_jvmci_const_forBoxed", "i64", "i64")
	stat(jc, "forIllegal", "()Ljdk/vm/ci/meta/PrimitiveConstant;", "jc_jvmci_const_forIllegal", "i64")
	stat(jc, "defaultForKind", "(Ljdk/vm/ci/meta/JavaKind;)Ljdk/vm/ci/meta/JavaConstant;", "jc_jvmci_const_defaultFor", "i64", "i64")
	stat(jc, "isNull", "(Ljdk/vm/ci/meta/Constant;)Z", "jc_jvmci_const_static_isNull", "i32", "i64")
	stat(jc, "toString", "(Ljdk/vm/ci/meta/JavaConstant;)Ljava/lang/String;", "jc_jvmci_const_static_toString", "i64", "i64")

	// DeoptimizationAction extra.
	inst("jdk/vm/ci/meta/DeoptimizationAction", "doesInvalidateCompilation", "()Z", "jc_jvmci_deoptAction_invalidates", "i32")
	// TriState extra.
	ts := "jdk/vm/ci/meta/TriState"
	stat(ts, "get", "(Z)Ljdk/vm/ci/meta/TriState;", "jc_jvmci_tristate_get", "i64", "i32")
	stat(ts, "merge", "(Ljdk/vm/ci/meta/TriState;Ljdk/vm/ci/meta/TriState;)Ljdk/vm/ci/meta/TriState;", "jc_jvmci_tristate_merge", "i64", "i64", "i64")
	for _, m := range []string{"isTrue", "isFalse", "isUnknown", "isKnown", "toBoolean"} {
		inst(ts, m, "()Z", "jc_jvmci_tristate_"+m, "i32")
	}
	// LineReader Option extra methods handled in jline.

	// Assumptions.
	as := "jdk/vm/ci/meta/Assumptions"
	inst(as, "<init>", "()V", "jc_jvmci_assumptions_init", "void")
	inst(as, "isEmpty", "()Z", "jc_tools_true1", "i32")
	inst(as, "iterator", "()Ljava/util/Iterator;", "jc_jvmci_emptyIterator", "i64")
	inst(as, "hashCode", "()I", "jc_tools_zero1", "i32")
	inst(as, "equals", "(Ljava/lang/Object;)Z", "jc_jvmci_assumptions_equals", "i32", "i64")
	inst(as, "record", "(Ljdk/vm/ci/meta/Assumptions$Assumption;)V", "jc_tools_noop2", "void", "i64")
	inst(as, "record", "(Ljdk/vm/ci/meta/Assumptions;)V", "jc_tools_noop2", "void", "i64")
	inst(as, "toArray", "()[Ljdk/vm/ci/meta/Assumptions$Assumption;", "jc_jvmci_emptyAssumptionArray", "i64")
	inst(as, "toString", "()Ljava/lang/String;", "jc_jvmci_assumptions_toString", "i64")
	ar := "jdk/vm/ci/meta/Assumptions$AssumptionResult"
	inst(ar, "<init>", "(Ljava/lang/Object;)V", "jc_jvmci_ar_init", "void", "i64")
	inst(ar, "<init>", "(Ljava/lang/Object;[Ljdk/vm/ci/meta/Assumptions$Assumption;)V", "jc_jvmci_ar_init", "void", "i64")
	inst(ar, "getResult", "()Ljava/lang/Object;", "jc_jvmci_ar_result", "i64")
	inst(ar, "isAssumptionFree", "()Z", "jc_tools_true1", "i32")
	inst(ar, "add", "(Ljdk/vm/ci/meta/Assumptions$AssumptionResult;)V", "jc_tools_noop2", "void", "i64")
	inst(ar, "canRecordTo", "(Ljdk/vm/ci/meta/Assumptions;)Z", "jc_tools_true2", "i32", "i64")
	inst(ar, "recordTo", "(Ljdk/vm/ci/meta/Assumptions;)V", "jc_tools_noop2", "void", "i64")
	inst(ar, "toString", "()Ljava/lang/String;", "jc_jvmci_ar_toString", "i64")

	// Runtime/backend.
	rt := "jdk/vm/ci/runtime/JVMCI"
	inst(rt, "<init>", "()V", "jc_tools_noop1", "void")
	stat(rt, "initialize", "()V", "jc_tools_noop0", "void")
	stat(rt, "getRuntime", "()Ljdk/vm/ci/runtime/JVMCIRuntime;", "jc_jvmci_getRuntime", "i64")
	be := "jdk/vm/ci/runtime/JVMCIBackend"
	inst(be, "<init>", "(Ljdk/vm/ci/meta/MetaAccessProvider;Ljdk/vm/ci/code/CodeCacheProvider;Ljdk/vm/ci/meta/ConstantReflectionProvider;Ljdk/vm/ci/code/stack/StackIntrospection;)V", "jc_jvmci_backend_init", "void", "i64", "i64", "i64", "i64")
	inst(be, "getMetaAccess", "()Ljdk/vm/ci/meta/MetaAccessProvider;", "jc_jvmci_backend_meta", "i64")
	inst(be, "getCodeCache", "()Ljdk/vm/ci/code/CodeCacheProvider;", "jc_jvmci_backend_code", "i64")
	inst(be, "getConstantReflection", "()Ljdk/vm/ci/meta/ConstantReflectionProvider;", "jc_jvmci_backend_reflect", "i64")
	inst(be, "getTarget", "()Ljdk/vm/ci/code/TargetDescription;", "jc_jvmci_backend_target", "i64")
	inst(be, "getStackIntrospection", "()Ljdk/vm/ci/code/stack/StackIntrospection;", "jc_jvmci_backend_stack", "i64")

	// Services.
	sv := "jdk/vm/ci/services/Services"
	stat(sv, "getSavedProperties", "()Ljava/util/Map;", "jc_jvmci_services_props", "i64")
	stat(sv, "getSavedProperty", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", "jc_jvmci_services_prop_def", "i64", "i64", "i64")
	stat(sv, "getSavedProperty", "(Ljava/lang/String;)Ljava/lang/String;", "jc_jvmci_services_prop", "i64", "i64")
	stat(sv, "initializeJVMCI", "()V", "jc_tools_noop0", "void")
	stat(sv, "load", "(Ljava/lang/Class;)Ljava/lang/Iterable;", "jc_jvmci_emptyList", "i64", "i64")
	stat(sv, "loadSingle", "(Ljava/lang/Class;Z)Ljava/lang/Object;", "jc_jvmci_null2", "i64", "i64", "i32")
	loc := "jdk/vm/ci/services/JVMCIServiceLocator"
	inst(loc, "<init>", "()V", "jc_tools_noop1", "void")
	stat(loc, "getProviders", "(Ljava/lang/Class;)Ljava/util/List;", "jc_jvmci_emptyList", "i64", "i64")

	// Code classes.
	arch := "jdk/vm/ci/code/Architecture"
	inst(arch, "<init>", "(Ljava/lang/String;Ljdk/vm/ci/meta/PlatformKind;Ljava/nio/ByteOrder;ZLjdk/vm/ci/code/RegisterArray;III)V", "jc_jvmci_arch_init", "void", "i64", "i64", "i64", "i32", "i64", "i32", "i32", "i32")
	inst(arch, "getFeatures", "()Ljava/util/Set;", "jc_jvmci_arch_features", "i64")
	inst(arch, "toString", "()Ljava/lang/String;", "jc_jvmci_arch_name", "i64")
	inst(arch, "getWordSize", "()I", "jc_jvmci_arch_wordSize", "i32")
	inst(arch, "getWordKind", "()Ljdk/vm/ci/meta/PlatformKind;", "jc_jvmci_arch_wordKind", "i64")
	inst(arch, "getName", "()Ljava/lang/String;", "jc_jvmci_arch_name", "i64")
	inst(arch, "getRegisters", "()Ljdk/vm/ci/code/RegisterArray;", "jc_jvmci_arch_registers", "i64")
	inst(arch, "getAvailableValueRegisters", "()Ljdk/vm/ci/code/RegisterArray;", "jc_jvmci_arch_registers", "i64")
	inst(arch, "getByteOrder", "()Ljava/nio/ByteOrder;", "jc_jvmci_arch_byteOrder", "i64")
	inst(arch, "supportsUnalignedMemoryAccess", "()Z", "jc_tools_true1", "i32")
	inst(arch, "getReturnAddressSize", "()I", "jc_tools_eight1", "i32")
	inst(arch, "getMachineCodeCallDisplacementOffset", "()I", "jc_tools_five1", "i32")
	inst(arch, "canStoreValue", "(Ljdk/vm/ci/code/Register$RegisterCategory;Ljdk/vm/ci/meta/PlatformKind;)Z", "jc_tools_true3", "i32", "i64", "i64")
	inst(arch, "getLargestStorableKind", "(Ljdk/vm/ci/code/Register$RegisterCategory;)Ljdk/vm/ci/meta/PlatformKind;", "jc_jvmci_arch_largest", "i64", "i64")
	inst(arch, "getPlatformKind", "(Ljdk/vm/ci/meta/JavaKind;)Ljdk/vm/ci/meta/PlatformKind;", "jc_jvmci_arch_platformKind", "i64", "i64")
	inst(arch, "equals", "(Ljava/lang/Object;)Z", "jc_jvmci_obj_equals", "i32", "i64")
	inst(arch, "hashCode", "()I", "jc_tools_identity1", "i32")
	for _, sub := range []string{"jdk/vm/ci/amd64/AMD64", "jdk/vm/ci/aarch64/AArch64"} {
		inst(sub, "<init>", "(Ljava/util/EnumSet;Ljava/util/EnumSet;)V", "jc_jvmci_arch_sub_init", "void", "i64", "i64")
		inst(sub, "getFeatures", "()Ljava/util/EnumSet;", "jc_jvmci_arch_features", "i64")
		inst(sub, "getFlags", "()Ljava/util/EnumSet;", "jc_jvmci_arch_flags", "i64")
		inst(sub, "getAvailableValueRegisters", "()Ljdk/vm/ci/code/RegisterArray;", "jc_jvmci_arch_registers", "i64")
		inst(sub, "getPlatformKind", "(Ljdk/vm/ci/meta/JavaKind;)Ljdk/vm/ci/meta/PlatformKind;", "jc_jvmci_arch_platformKind", "i64", "i64")
		inst(sub, "canStoreValue", "(Ljdk/vm/ci/code/Register$RegisterCategory;Ljdk/vm/ci/meta/PlatformKind;)Z", "jc_tools_true3", "i32", "i64", "i64")
		inst(sub, "getLargestStorableKind", "(Ljdk/vm/ci/code/Register$RegisterCategory;)Ljdk/vm/ci/meta/PlatformKind;", "jc_jvmci_arch_largest", "i64", "i64")
	}
	td := "jdk/vm/ci/code/TargetDescription"
	inst(td, "<init>", "(Ljdk/vm/ci/code/Architecture;ZIIZ)V", "jc_jvmci_target_init", "void", "i64", "i32", "i32", "i32", "i32")
	inst(td, "hashCode", "()I", "jc_jvmci_target_hash", "i32")
	inst(td, "equals", "(Ljava/lang/Object;)Z", "jc_jvmci_target_equals", "i32", "i64")
	inst(td, "toString", "()Ljava/lang/String;", "jc_jvmci_target_toString", "i64")
	rc := "jdk/vm/ci/code/Register$RegisterCategory"
	inst(rc, "<init>", "(Ljava/lang/String;)V", "jc_jvmci_regcat_init", "void", "i64")
	inst(rc, "<init>", "(Ljava/lang/String;Z)V", "jc_jvmci_regcat_init", "void", "i64")
	inst(rc, "toString", "()Ljava/lang/String;", "jc_jvmci_regcat_name", "i64")
	inst(rc, "hashCode", "()I", "jc_jvmci_regcat_hash", "i32")
	inst(rc, "equals", "(Ljava/lang/Object;)Z", "jc_jvmci_regcat_equals", "i32", "i64")
	reg := "jdk/vm/ci/code/Register"
	inst(reg, "<init>", "(IILjava/lang/String;Ljdk/vm/ci/code/Register$RegisterCategory;)V", "jc_jvmci_register_init", "void", "i32", "i32", "i64", "i64")
	inst(reg, "encoding", "()I", "jc_jvmci_register_encoding", "i32")
	inst(reg, "getRegisterCategory", "()Ljdk/vm/ci/code/Register$RegisterCategory;", "jc_jvmci_register_category", "i64")
	inst(reg, "mayContainReference", "()Z", "jc_tools_false1", "i32")
	inst(reg, "isValid", "()Z", "jc_jvmci_register_valid", "i32")
	inst(reg, "toString", "()Ljava/lang/String;", "jc_jvmci_register_name", "i64")
	inst(reg, "compareTo", "(Ljdk/vm/ci/code/Register;)I", "jc_jvmci_register_compare", "i32", "i64")
	inst(reg, "hashCode", "()I", "jc_jvmci_register_encoding", "i32")
	inst(reg, "equals", "(Ljava/lang/Object;)Z", "jc_jvmci_register_equals", "i32", "i64")
	ra := "jdk/vm/ci/code/RegisterArray"
	inst(ra, "<init>", "([Ljdk/vm/ci/code/Register;)V", "jc_jvmci_regarray_init_arr", "void", "i64")
	inst(ra, "<init>", "(Ljava/util/Collection;)V", "jc_jvmci_regarray_init_coll", "void", "i64")
	inst(ra, "size", "()I", "jc_jvmci_regarray_size", "i32")
	inst(ra, "get", "(I)Ljdk/vm/ci/code/Register;", "jc_jvmci_regarray_get", "i64", "i32")
	inst(ra, "asList", "()Ljava/util/List;", "jc_jvmci_regarray_list", "i64")
	inst(ra, "toArray", "()[Ljdk/vm/ci/code/Register;", "jc_jvmci_regarray_toArray", "i64")
	inst(ra, "iterator", "()Ljava/util/Iterator;", "jc_jvmci_regarray_iterator", "i64")
	inst(ra, "hashCode", "()I", "jc_tools_identity1", "i32")
	inst(ra, "equals", "(Ljava/lang/Object;)Z", "jc_jvmci_obj_equals", "i32", "i64")
	inst(ra, "toString", "()Ljava/lang/String;", "jc_jvmci_regarray_toString", "i64")
	ic := "jdk/vm/ci/code/InstalledCode"
	inst(ic, "<init>", "(Ljava/lang/String;)V", "jc_jvmci_installed_init", "void", "i64")
	inst(ic, "getAddress", "()J", "jc_jvmci_installed_address", "i64")
	inst(ic, "getEntryPoint", "()J", "jc_jvmci_installed_entry", "i64")
	inst(ic, "getVersion", "()J", "jc_jvmci_installed_version", "i64")
	inst(ic, "getName", "()Ljava/lang/String;", "jc_jvmci_installed_name", "i64")
	inst(ic, "getStart", "()J", "jc_jvmci_installed_address", "i64")
	inst(ic, "isValid", "()Z", "jc_jvmci_installed_valid", "i32")
	inst(ic, "isAlive", "()Z", "jc_jvmci_installed_valid", "i32")
	inst(ic, "getCode", "()[B", "jc_jvmci_installed_code", "i64")
	inst(ic, "invalidate", "()V", "jc_jvmci_installed_invalidate", "void")
	inst(ic, "invalidate", "(Z)V", "jc_jvmci_installed_invalidate_bool", "void", "i32")
	cc := "jdk/vm/ci/code/CallingConvention"
	inst(cc, "<init>", "(ILjdk/vm/ci/meta/AllocatableValue;[Ljdk/vm/ci/meta/AllocatableValue;)V", "jc_jvmci_cc_init", "void", "i32", "i64", "i64")
	inst(cc, "getReturn", "()Ljdk/vm/ci/meta/AllocatableValue;", "jc_jvmci_cc_return", "i64")
	inst(cc, "getArgument", "(I)Ljdk/vm/ci/meta/AllocatableValue;", "jc_jvmci_cc_arg", "i64", "i32")
	inst(cc, "getStackSize", "()I", "jc_jvmci_cc_stack", "i32")
	inst(cc, "getArgumentCount", "()I", "jc_jvmci_cc_argc", "i32")
	inst(cc, "getArguments", "()[Ljdk/vm/ci/meta/AllocatableValue;", "jc_jvmci_cc_argv", "i64")
	inst(cc, "toString", "()Ljava/lang/String;", "jc_jvmci_cc_toString", "i64")
	cr := "jdk/vm/ci/code/CompilationRequest"
	inst(cr, "<init>", "(Ljdk/vm/ci/meta/ResolvedJavaMethod;)V", "jc_jvmci_request_init", "void", "i64")
	inst(cr, "<init>", "(Ljdk/vm/ci/meta/ResolvedJavaMethod;I)V", "jc_jvmci_request_init_bci", "void", "i64", "i32")
	inst(cr, "getMethod", "()Ljdk/vm/ci/meta/ResolvedJavaMethod;", "jc_jvmci_request_method", "i64")
	inst(cr, "getEntryBCI", "()I", "jc_jvmci_request_bci", "i32")
	inst(cr, "toString", "()Ljava/lang/String;", "jc_jvmci_request_toString", "i64")
	bo := "jdk/vm/ci/code/BailoutException"
	inst(bo, "<init>", "(Ljava/lang/String;[Ljava/lang/Object;)V", "jc_jvmci_bailout_init", "void", "i64", "i64")
	inst(bo, "<init>", "(Ljava/lang/Throwable;Ljava/lang/String;[Ljava/lang/Object;)V", "jc_jvmci_bailout_init_cause", "void", "i64", "i64", "i64")
	inst(bo, "<init>", "(ZLjava/lang/String;[Ljava/lang/Object;)V", "jc_jvmci_bailout_init_perm", "void", "i32", "i64", "i64")
	inst(bo, "isPermanent", "()Z", "jc_jvmci_bailout_perm", "i32")
	bp := "jdk/vm/ci/code/BytecodePosition"
	inst(bp, "<init>", "(Ljdk/vm/ci/code/BytecodePosition;Ljdk/vm/ci/meta/ResolvedJavaMethod;I)V", "jc_jvmci_bpos_init", "void", "i64", "i64", "i32")
	inst(bp, "getBCI", "()I", "jc_jvmci_bpos_bci", "i32")
	inst(bp, "getMethod", "()Ljdk/vm/ci/meta/ResolvedJavaMethod;", "jc_jvmci_bpos_method", "i64")
	inst(bp, "getCaller", "()Ljdk/vm/ci/code/BytecodePosition;", "jc_jvmci_bpos_caller", "i64")
	inst(bp, "addCaller", "(Ljdk/vm/ci/code/BytecodePosition;)Ljdk/vm/ci/code/BytecodePosition;", "jc_jvmci_bpos_addCaller", "i64", "i64")
	inst(bp, "toString", "()Ljava/lang/String;", "jc_jvmci_bpos_toString", "i64")
	inst(bp, "equals", "(Ljava/lang/Object;)Z", "jc_jvmci_obj_equals", "i32", "i64")
	inst(bp, "hashCode", "()I", "jc_tools_identity1", "i32")
	bf := "jdk/vm/ci/code/BytecodeFrame"
	inst(bf, "<init>", "(Ljdk/vm/ci/code/BytecodeFrame;Ljdk/vm/ci/meta/ResolvedJavaMethod;IZZ[Ljdk/vm/ci/meta/JavaValue;[Ljdk/vm/ci/meta/JavaKind;III)V", "jc_jvmci_bframe_init", "void", "i64", "i64", "i32", "i32", "i32", "i64", "i64", "i32", "i32", "i32")
	stat(bf, "isPlaceholderBci", "(I)Z", "jc_jvmci_bframe_isPlaceholder", "i32", "i32")
	stat(bf, "getPlaceholderBciName", "(I)Ljava/lang/String;", "jc_jvmci_bframe_placeholderName", "i64", "i32")
	inst(bf, "caller", "()Ljdk/vm/ci/code/BytecodeFrame;", "jc_jvmci_bframe_caller", "i64")

	// ExceptionHandler.
	eh := "jdk/vm/ci/meta/ExceptionHandler"
	inst(eh, "<init>", "(IIIILjdk/vm/ci/meta/JavaType;)V", "jc_jvmci_eh_init", "void", "i32", "i32", "i32", "i32", "i64")
	inst(eh, "getStartBCI", "()I", "jc_jvmci_eh_start", "i32")
	inst(eh, "getEndBCI", "()I", "jc_jvmci_eh_end", "i32")
	inst(eh, "getHandlerBCI", "()I", "jc_jvmci_eh_handler", "i32")
	inst(eh, "catchTypeCPI", "()I", "jc_jvmci_eh_cpi", "i32")
	inst(eh, "isCatchAll", "()Z", "jc_jvmci_eh_catchAll", "i32")
	inst(eh, "getCatchType", "()Ljdk/vm/ci/meta/JavaType;", "jc_jvmci_eh_type", "i64")
	inst(eh, "equals", "(Ljava/lang/Object;)Z", "jc_jvmci_obj_equals", "i32", "i64")
	inst(eh, "hashCode", "()I", "jc_tools_identity1", "i32")
	inst(eh, "toString", "()Ljava/lang/String;", "jc_jvmci_eh_toString", "i64")

	addExtraRuntimeDecl("jc_jvmci_java_const", "i64", "i32")
	addExtraRuntimeDecl("jc_tools_true0", "i32")
	addExtraRuntimeDecl("jc_tools_true3", "i32", "i64", "i64")
	addExtraRuntimeDecl("jc_tools_false1", "i32", "i64")
	addExtraRuntimeDecl("jc_tools_zero1", "i32")
	addExtraRuntimeDecl("jc_tools_eight1", "i32")
	addExtraRuntimeDecl("jc_tools_five1", "i32")
	addExtraRuntimeDecl("jc_tools_identity1", "i32")
}
