package compile

// jdk.dynalink (Dynalink invokedynamic runtime) and netscape.javascript
// bridge layouts are registered in jsobject.go. The native implementation
// lives in runtime/jc_dynalink.c.

var dynalinkReq = []string{
	"jdk/dynalink/DynamicLinker", "jdk/dynalink/DynamicLinkerFactory",
	"jdk/dynalink/CallSiteDescriptor", "jdk/dynalink/SecureLookupSupplier",
	"jdk/dynalink/Operation", "jdk/dynalink/StandardOperation",
	"jdk/dynalink/Namespace", "jdk/dynalink/StandardNamespace",
	"jdk/dynalink/NamedOperation", "jdk/dynalink/NamespaceOperation",
	"jdk/dynalink/RelinkableCallSite", "jdk/dynalink/NoSuchDynamicMethodException",
	"jdk/dynalink/linker/LinkerServices", "jdk/dynalink/linker/GuardedInvocation",
	"jdk/dynalink/linker/GuardingDynamicLinker", "jdk/dynalink/linker/TypeBasedGuardingDynamicLinker",
	"jdk/dynalink/linker/LinkRequest", "jdk/dynalink/linker/GuardedInvocationTransformer",
	"jdk/dynalink/linker/MethodHandleTransformer", "jdk/dynalink/linker/MethodTypeConversionStrategy",
	"jdk/dynalink/linker/ConversionComparator", "jdk/dynalink/linker/ConversionComparator$Comparison",
	"jdk/dynalink/linker/GuardingDynamicLinkerExporter",
	"jdk/dynalink/beans/BeansLinker", "jdk/dynalink/beans/MissingMemberHandlerFactory",
	"jdk/dynalink/beans/StaticClass",
	"jdk/dynalink/linker/support/SimpleLinkRequest",
	"jdk/dynalink/linker/support/DefaultInternalObjectFilter",
	"jdk/dynalink/linker/support/CompositeGuardingDynamicLinker",
	"jdk/dynalink/linker/support/CompositeTypeBasedGuardingDynamicLinker",
	"jdk/dynalink/linker/support/TypeUtilities",
	"jdk/dynalink/support/AbstractRelinkableCallSite",
	"jdk/dynalink/support/SimpleRelinkableCallSite",
	"jdk/dynalink/support/ChainedCallSite",
	"jc/DynalinkLinkRequest", "jc/DynalinkLinkerServices",
	"jdk/dynalink/beans/SimpleDynamicMethod",
	"java/lang/Object", "java/lang/Class", "java/lang/String", "java/lang/Enum",
	"java/lang/Throwable", "java/lang/Exception", "java/lang/RuntimeException",
	"java/lang/IllegalArgumentException", "java/lang/IllegalStateException",
	"java/lang/NullPointerException", "java/lang/UnsupportedOperationException",
	"java/lang/StackTraceElement", "java/lang/invoke/MethodHandle",
	"java/lang/invoke/MethodType", "java/lang/invoke/MethodHandles",
	"java/lang/invoke/MethodHandles$Lookup", "java/lang/invoke/CallSite",
	"java/lang/invoke/MutableCallSite", "java/lang/invoke/ConstantCallSite",
	"java/lang/invoke/SwitchPoint", "java/lang/invoke/CallSite",
	"java/util/List", "java/util/ArrayList", "java/util/Set", "java/util/HashSet",
	"java/util/LinkedHashSet", "java/util/Collection", "java/util/Iterator",
	"java/util/Map", "java/util/HashMap", "java/util/function/Supplier",
	"[Ljava/lang/Object;", "[Ljava/lang/Class;", "[Ljava/lang/String;",
	"[Ljdk/dynalink/Namespace;", "[Ljava/lang/invoke/SwitchPoint;",
	"[Ljdk/dynalink/beans/StaticClass;",
}

func init() {
	for name, def := range map[string]builtinDef{
		"java/lang/invoke/SwitchPoint": {
			Name: "java/lang/invoke/SwitchPoint", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "()V"},
				{"hasBeenInvalidated", "()Z"},
				{"guardWithTest", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;"},
				{"invalidateAll", "([Ljava/lang/invoke/SwitchPoint;)V"},
			},
		},
		"jdk/dynalink/Operation": {
			Name: "jdk/dynalink/Operation", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"withNamespace", "(Ljdk/dynalink/Namespace;)Ljdk/dynalink/NamespaceOperation;"},
				{"withNamespaces", "([Ljdk/dynalink/Namespace;)Ljdk/dynalink/NamespaceOperation;"},
				{"named", "(Ljava/lang/Object;)Ljdk/dynalink/NamedOperation;"},
			},
		},
		"jdk/dynalink/Namespace": {
			Name: "jdk/dynalink/Namespace", Super: "java/lang/Object", IsIface: true, Size: 8,
		},
		"jdk/dynalink/StandardOperation": {
			Name: "jdk/dynalink/StandardOperation", Super: "java/lang/Enum", Size: 24,
			Methods: [][2]string{
				{"values", "()[Ljdk/dynalink/StandardOperation;"},
				{"valueOf", "(Ljava/lang/String;)Ljdk/dynalink/StandardOperation;"},
				{"name", "()Ljava/lang/String;"}, {"toString", "()Ljava/lang/String;"},
				{"ordinal", "()I"}, {"compareTo", "(Ljava/lang/Enum;)I"},
				{"withNamespace", "(Ljdk/dynalink/Namespace;)Ljdk/dynalink/NamespaceOperation;"},
				{"withNamespaces", "([Ljdk/dynalink/Namespace;)Ljdk/dynalink/NamespaceOperation;"},
				{"named", "(Ljava/lang/Object;)Ljdk/dynalink/NamedOperation;"},
			},
		},
		"jdk/dynalink/StandardNamespace": {
			Name: "jdk/dynalink/StandardNamespace", Super: "java/lang/Enum", Size: 24,
			Methods: [][2]string{
				{"values", "()[Ljdk/dynalink/StandardNamespace;"},
				{"valueOf", "(Ljava/lang/String;)Ljdk/dynalink/StandardNamespace;"},
				{"findFirst", "(Ljdk/dynalink/Operation;)Ljdk/dynalink/StandardNamespace;"},
				{"name", "()Ljava/lang/String;"}, {"toString", "()Ljava/lang/String;"},
				{"ordinal", "()I"}, {"compareTo", "(Ljava/lang/Enum;)I"},
			},
		},
		"jdk/dynalink/NamedOperation": {
			Name: "jdk/dynalink/NamedOperation", Super: "java/lang/Object", Size: 24,
			Fields: map[string]int{
				"baseOperationLjdk/dynalink/Operation;": 8,
				"nameLjava/lang/Object;":                16,
			},
			Methods: [][2]string{
				{"<init>", "(Ljdk/dynalink/Operation;Ljava/lang/Object;)V"},
				{"getBaseOperation", "()Ljdk/dynalink/Operation;"},
				{"getName", "()Ljava/lang/Object;"},
				{"changeName", "(Ljava/lang/String;)Ljdk/dynalink/NamedOperation;"},
				{"equals", "(Ljava/lang/Object;)Z"}, {"hashCode", "()I"}, {"toString", "()Ljava/lang/String;"},
				{"getBaseOperation", "(Ljdk/dynalink/Operation;)Ljdk/dynalink/Operation;"},
				{"getName", "(Ljdk/dynalink/Operation;)Ljava/lang/Object;"},
			},
		},
		"jdk/dynalink/NamespaceOperation": {
			Name: "jdk/dynalink/NamespaceOperation", Super: "java/lang/Object", Size: 24,
			Fields: map[string]int{
				"baseOperationLjdk/dynalink/Operation;": 8,
				"namespacesLjava/lang/Object;":          16,
			},
			Methods: [][2]string{
				{"<init>", "(Ljdk/dynalink/Operation;[Ljdk/dynalink/Namespace;)V"},
				{"getBaseOperation", "()Ljdk/dynalink/Operation;"},
				{"getNamespaces", "()[Ljdk/dynalink/Namespace;"},
				{"getNamespaceCount", "()I"},
				{"getNamespace", "(I)Ljdk/dynalink/Namespace;"},
				{"contains", "(Ljdk/dynalink/Namespace;)Z"},
				{"equals", "(Ljava/lang/Object;)Z"}, {"hashCode", "()I"}, {"toString", "()Ljava/lang/String;"},
				{"getBaseOperation", "(Ljdk/dynalink/Operation;)Ljdk/dynalink/Operation;"},
				{"getNamespaces", "(Ljdk/dynalink/Operation;)[Ljdk/dynalink/Namespace;"},
				{"contains", "(Ljdk/dynalink/Operation;Ljdk/dynalink/Operation;Ljdk/dynalink/Namespace;)Z"},
			},
		},
		"jdk/dynalink/SecureLookupSupplier": {
			Name: "jdk/dynalink/SecureLookupSupplier", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "(Ljava/lang/invoke/MethodHandles$Lookup;)V"},
				{"getLookup", "()Ljava/lang/invoke/MethodHandles$Lookup;"},
				{"getLookupPrivileged", "()Ljava/lang/invoke/MethodHandles$Lookup;"},
			},
		},
		"jdk/dynalink/CallSiteDescriptor": {
			Name: "jdk/dynalink/CallSiteDescriptor", Super: "jdk/dynalink/SecureLookupSupplier", Size: 32,
			Methods: [][2]string{
				{"<init>", "(Ljava/lang/invoke/MethodHandles$Lookup;Ljdk/dynalink/Operation;Ljava/lang/invoke/MethodType;)V"},
				{"getOperation", "()Ljdk/dynalink/Operation;"},
				{"getMethodType", "()Ljava/lang/invoke/MethodType;"},
				{"changeMethodType", "(Ljava/lang/invoke/MethodType;)Ljdk/dynalink/CallSiteDescriptor;"},
				{"changeMethodTypeInternal", "(Ljava/lang/invoke/MethodType;)Ljdk/dynalink/CallSiteDescriptor;"},
				{"changeOperation", "(Ljdk/dynalink/Operation;)Ljdk/dynalink/CallSiteDescriptor;"},
				{"changeOperationInternal", "(Ljdk/dynalink/Operation;)Ljdk/dynalink/CallSiteDescriptor;"},
				{"equals", "(Ljava/lang/Object;)Z"}, {"hashCode", "()I"}, {"toString", "()Ljava/lang/String;"},
			},
		},
		"jdk/dynalink/DynamicLinkerFactory": {
			Name: "jdk/dynalink/DynamicLinkerFactory", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "()V"},
				{"setClassLoader", "(Ljava/lang/ClassLoader;)V"},
				{"setPrioritizedLinkers", "(Ljava/util/List;)V"},
				{"setPrioritizedLinkers", "([Ljdk/dynalink/linker/GuardingDynamicLinker;)V"},
				{"setPrioritizedLinker", "(Ljdk/dynalink/linker/GuardingDynamicLinker;)V"},
				{"setFallbackLinkers", "(Ljava/util/List;)V"},
				{"setFallbackLinkers", "([Ljdk/dynalink/linker/GuardingDynamicLinker;)V"},
				{"setSyncOnRelink", "(Z)V"},
				{"setUnstableRelinkThreshold", "(I)V"},
				{"setPrelinkTransformer", "(Ljdk/dynalink/linker/GuardedInvocationTransformer;)V"},
				{"setAutoConversionStrategy", "(Ljdk/dynalink/linker/MethodTypeConversionStrategy;)V"},
				{"setInternalObjectsFilter", "(Ljdk/dynalink/linker/MethodHandleTransformer;)V"},
				{"createLinker", "()Ljdk/dynalink/DynamicLinker;"},
				{"getAutoLoadingErrors", "()Ljava/util/List;"},
			},
		},
		"jdk/dynalink/DynamicLinker": {
			Name: "jdk/dynalink/DynamicLinker", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"link", "(Ljdk/dynalink/RelinkableCallSite;)Ljdk/dynalink/RelinkableCallSite;"},
				{"getLinkerServices", "()Ljdk/dynalink/linker/LinkerServices;"},
				{"getLinkedCallSiteLocation", "()Ljava/lang/StackTraceElement;"},
			},
		},
		"jdk/dynalink/RelinkableCallSite": {
			Name: "jdk/dynalink/RelinkableCallSite", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"initialize", "(Ljava/lang/invoke/MethodHandle;)V"},
				{"getDescriptor", "()Ljdk/dynalink/CallSiteDescriptor;"},
				{"relink", "(Ljdk/dynalink/linker/GuardedInvocation;Ljava/lang/invoke/MethodHandle;)V"},
				{"resetAndRelink", "(Ljdk/dynalink/linker/GuardedInvocation;Ljava/lang/invoke/MethodHandle;)V"},
			},
		},
		"jdk/dynalink/linker/LinkerServices": {
			Name: "jdk/dynalink/linker/LinkerServices", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"asType", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;"},
				{"asTypeLosslessReturn", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;"},
				{"getTypeConverter", "(Ljava/lang/Class;Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;"},
				{"canConvert", "(Ljava/lang/Class;Ljava/lang/Class;)Z"},
				{"getGuardedInvocation", "(Ljdk/dynalink/linker/LinkRequest;)Ljdk/dynalink/linker/GuardedInvocation;"},
				{"compareConversion", "(Ljava/lang/Class;Ljava/lang/Class;Ljava/lang/Class;)Ljdk/dynalink/linker/ConversionComparator$Comparison;"},
				{"filterInternalObjects", "(Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;"},
				{"getWithLookup", "(Ljava/util/function/Supplier;Ljdk/dynalink/SecureLookupSupplier;)Ljava/lang/Object;"},
			},
		},
		"jdk/dynalink/linker/GuardedInvocation": {
			Name: "jdk/dynalink/linker/GuardedInvocation", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "(Ljava/lang/invoke/MethodHandle;)V"},
				{"<init>", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;)V"},
				{"<init>", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/SwitchPoint;)V"},
				{"<init>", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/SwitchPoint;)V"},
				{"<init>", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/SwitchPoint;Ljava/lang/Class;)V"},
				{"<init>", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;[Ljava/lang/invoke/SwitchPoint;Ljava/lang/Class;)V"},
				{"getInvocation", "()Ljava/lang/invoke/MethodHandle;"},
				{"getGuard", "()Ljava/lang/invoke/MethodHandle;"},
				{"getSwitchPoints", "()[Ljava/lang/invoke/SwitchPoint;"},
				{"getException", "()Ljava/lang/Class;"},
				{"hasBeenInvalidated", "()Z"},
				{"replaceMethods", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;)Ljdk/dynalink/linker/GuardedInvocation;"},
				{"addSwitchPoint", "(Ljava/lang/invoke/SwitchPoint;)Ljdk/dynalink/linker/GuardedInvocation;"},
				{"asType", "(Ljava/lang/invoke/MethodType;)Ljdk/dynalink/linker/GuardedInvocation;"},
				{"asType", "(Ljdk/dynalink/linker/LinkerServices;Ljava/lang/invoke/MethodType;)Ljdk/dynalink/linker/GuardedInvocation;"},
				{"asTypeSafeReturn", "(Ljdk/dynalink/linker/LinkerServices;Ljava/lang/invoke/MethodType;)Ljdk/dynalink/linker/GuardedInvocation;"},
				{"asType", "(Ljdk/dynalink/CallSiteDescriptor;)Ljdk/dynalink/linker/GuardedInvocation;"},
				{"filterArguments", "(I[Ljava/lang/invoke/MethodHandle;)Ljdk/dynalink/linker/GuardedInvocation;"},
				{"dropArguments", "(ILjava/util/List;)Ljdk/dynalink/linker/GuardedInvocation;"},
				{"dropArguments", "(I[Ljava/lang/Class;)Ljdk/dynalink/linker/GuardedInvocation;"},
				{"compose", "(Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;"},
				{"compose", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;"},
			},
		},
		"jdk/dynalink/linker/GuardingDynamicLinker": {
			Name: "jdk/dynalink/linker/GuardingDynamicLinker", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getGuardedInvocation", "(Ljdk/dynalink/linker/LinkRequest;Ljdk/dynalink/linker/LinkerServices;)Ljdk/dynalink/linker/GuardedInvocation;"},
			},
		},
		"jdk/dynalink/linker/TypeBasedGuardingDynamicLinker": {
			Name: "jdk/dynalink/linker/TypeBasedGuardingDynamicLinker", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"canLinkType", "(Ljava/lang/Class;)Z"},
				{"getGuardedInvocation", "(Ljdk/dynalink/linker/LinkRequest;Ljdk/dynalink/linker/LinkerServices;)Ljdk/dynalink/linker/GuardedInvocation;"},
			},
		},
		"jdk/dynalink/linker/LinkRequest": {
			Name: "jdk/dynalink/linker/LinkRequest", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getCallSiteDescriptor", "()Ljdk/dynalink/CallSiteDescriptor;"},
				{"getArguments", "()[Ljava/lang/Object;"},
				{"getReceiver", "()Ljava/lang/Object;"},
				{"isCallSiteUnstable", "()Z"},
				{"replaceArguments", "(Ljdk/dynalink/CallSiteDescriptor;[Ljava/lang/Object;)Ljdk/dynalink/linker/LinkRequest;"},
			},
		},
		"jdk/dynalink/linker/GuardedInvocationTransformer": {
			Name: "jdk/dynalink/linker/GuardedInvocationTransformer", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"filter", "(Ljdk/dynalink/linker/GuardedInvocation;Ljdk/dynalink/linker/LinkRequest;Ljdk/dynalink/linker/LinkerServices;)Ljdk/dynalink/linker/GuardedInvocation;"},
			},
		},
		"jdk/dynalink/linker/MethodHandleTransformer": {
			Name: "jdk/dynalink/linker/MethodHandleTransformer", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"transform", "(Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;"},
			},
		},
		"jdk/dynalink/linker/MethodTypeConversionStrategy": {
			Name: "jdk/dynalink/linker/MethodTypeConversionStrategy", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"asType", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;"},
			},
		},
		"jdk/dynalink/linker/ConversionComparator": {
			Name: "jdk/dynalink/linker/ConversionComparator", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"compareConversion", "(Ljava/lang/Class;Ljava/lang/Class;Ljava/lang/Class;)Ljdk/dynalink/linker/ConversionComparator$Comparison;"},
			},
		},
		"jdk/dynalink/linker/ConversionComparator$Comparison": {
			Name: "jdk/dynalink/linker/ConversionComparator$Comparison", Super: "java/lang/Enum", Size: 24,
			Methods: [][2]string{
				{"values", "()[Ljdk/dynalink/linker/ConversionComparator$Comparison;"},
				{"valueOf", "(Ljava/lang/String;)Ljdk/dynalink/linker/ConversionComparator$Comparison;"},
				{"name", "()Ljava/lang/String;"}, {"toString", "()Ljava/lang/String;"},
				{"ordinal", "()I"}, {"compareTo", "(Ljava/lang/Enum;)I"},
			},
		},
		"jdk/dynalink/linker/GuardingDynamicLinkerExporter": {
			Name: "jdk/dynalink/linker/GuardingDynamicLinkerExporter", Super: "java/lang/Object", Size: 8,
			Methods: [][2]string{{"<init>", "()V"}, {"get", "()Ljava/util/List;"}},
		},
		"jdk/dynalink/NoSuchDynamicMethodException": {
			Name: "jdk/dynalink/NoSuchDynamicMethodException", Super: "java/lang/RuntimeException", Size: 24,
			Methods: [][2]string{{"<init>", "(Ljava/lang/String;)V"}},
		},
		"jdk/dynalink/beans/MissingMemberHandlerFactory": {
			Name: "jdk/dynalink/beans/MissingMemberHandlerFactory", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"createMissingMemberHandler", "(Ljdk/dynalink/linker/LinkRequest;Ljdk/dynalink/linker/LinkerServices;)Ljava/lang/invoke/MethodHandle;"},
			},
		},
		"jdk/dynalink/beans/BeansLinker": {
			Name: "jdk/dynalink/beans/BeansLinker", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "()V"},
				{"<init>", "(Ljdk/dynalink/beans/MissingMemberHandlerFactory;)V"},
				{"getLinkerForClass", "(Ljava/lang/Class;)Ljdk/dynalink/linker/TypeBasedGuardingDynamicLinker;"},
				{"isDynamicMethod", "(Ljava/lang/Object;)Z"},
				{"isDynamicConstructor", "(Ljava/lang/Object;)Z"},
				{"getConstructorMethod", "(Ljava/lang/Class;Ljava/lang/String;)Ljava/lang/Object;"},
				{"getReadableInstancePropertyNames", "(Ljava/lang/Class;)Ljava/util/Set;"},
				{"getWritableInstancePropertyNames", "(Ljava/lang/Class;)Ljava/util/Set;"},
				{"getInstanceMethodNames", "(Ljava/lang/Class;)Ljava/util/Set;"},
				{"getReadableStaticPropertyNames", "(Ljava/lang/Class;)Ljava/util/Set;"},
				{"getWritableStaticPropertyNames", "(Ljava/lang/Class;)Ljava/util/Set;"},
				{"getStaticMethodNames", "(Ljava/lang/Class;)Ljava/util/Set;"},
				{"getGuardedInvocation", "(Ljdk/dynalink/linker/LinkRequest;Ljdk/dynalink/linker/LinkerServices;)Ljdk/dynalink/linker/GuardedInvocation;"},
			},
		},
		"jdk/dynalink/beans/StaticClass": {
			Name: "jdk/dynalink/beans/StaticClass", Super: "java/lang/Object", Size: 16,
			Fields: map[string]int{"clazzLjava/lang/Class;": 8},
			Methods: [][2]string{
				{"forClass", "(Ljava/lang/Class;)Ljdk/dynalink/beans/StaticClass;"},
				{"getRepresentedClass", "()Ljava/lang/Class;"},
				{"toString", "()Ljava/lang/String;"},
			},
		},
		"jdk/dynalink/linker/support/SimpleLinkRequest": {
			Name: "jdk/dynalink/linker/support/SimpleLinkRequest", Super: "java/lang/Object", Size: 24,
			Fields: map[string]int{
				"callSiteDescriptorLjdk/dynalink/CallSiteDescriptor;": 8,
				"argumentsLjava/lang/Object;":                         16,
			},
			Methods: [][2]string{
				{"<init>", "(Ljdk/dynalink/CallSiteDescriptor;Z[Ljava/lang/Object;)V"},
				{"getArguments", "()[Ljava/lang/Object;"},
				{"getReceiver", "()Ljava/lang/Object;"},
				{"getCallSiteDescriptor", "()Ljdk/dynalink/CallSiteDescriptor;"},
				{"isCallSiteUnstable", "()Z"},
				{"replaceArguments", "(Ljdk/dynalink/CallSiteDescriptor;[Ljava/lang/Object;)Ljdk/dynalink/linker/LinkRequest;"},
			},
		},
		"jdk/dynalink/linker/support/DefaultInternalObjectFilter": {
			Name: "jdk/dynalink/linker/support/DefaultInternalObjectFilter", Super: "java/lang/Object", Size: 24,
			Methods: [][2]string{
				{"<init>", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;)V"},
				{"transform", "(Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;"},
			},
		},
		"jdk/dynalink/linker/support/CompositeGuardingDynamicLinker": {
			Name: "jdk/dynalink/linker/support/CompositeGuardingDynamicLinker", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "(Ljava/lang/Iterable;)V"},
				{"getGuardedInvocation", "(Ljdk/dynalink/linker/LinkRequest;Ljdk/dynalink/linker/LinkerServices;)Ljdk/dynalink/linker/GuardedInvocation;"},
			},
		},
		"jdk/dynalink/linker/support/CompositeTypeBasedGuardingDynamicLinker": {
			Name: "jdk/dynalink/linker/support/CompositeTypeBasedGuardingDynamicLinker", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "(Ljava/lang/Iterable;)V"},
				{"canLinkType", "(Ljava/lang/Class;)Z"},
				{"getGuardedInvocation", "(Ljdk/dynalink/linker/LinkRequest;Ljdk/dynalink/linker/LinkerServices;)Ljdk/dynalink/linker/GuardedInvocation;"},
				{"optimize", "(Ljava/lang/Iterable;)Ljava/util/List;"},
			},
		},
		"jdk/dynalink/linker/support/TypeUtilities": {
			Name: "jdk/dynalink/linker/support/TypeUtilities", Super: "java/lang/Object", Size: 8,
			Methods: [][2]string{
				{"isMethodInvocationConvertible", "(Ljava/lang/Class;Ljava/lang/Class;)Z"},
				{"isConvertibleWithoutLoss", "(Ljava/lang/Class;Ljava/lang/Class;)Z"},
				{"isSubtype", "(Ljava/lang/Class;Ljava/lang/Class;)Z"},
				{"getPrimitiveTypeByName", "(Ljava/lang/String;)Ljava/lang/Class;"},
				{"getPrimitiveType", "(Ljava/lang/Class;)Ljava/lang/Class;"},
				{"getWrapperType", "(Ljava/lang/Class;)Ljava/lang/Class;"},
				{"isWrapperType", "(Ljava/lang/Class;)Z"},
			},
		},
		"jdk/dynalink/support/AbstractRelinkableCallSite": {
			Name: "jdk/dynalink/support/AbstractRelinkableCallSite", Super: "java/lang/invoke/MutableCallSite", Size: 16,
			Methods: [][2]string{
				{"<init>", "(Ljdk/dynalink/CallSiteDescriptor;)V"},
				{"getDescriptor", "()Ljdk/dynalink/CallSiteDescriptor;"},
				{"initialize", "(Ljava/lang/invoke/MethodHandle;)V"},
			},
		},
		"jdk/dynalink/support/SimpleRelinkableCallSite": {
			Name: "jdk/dynalink/support/SimpleRelinkableCallSite", Super: "jdk/dynalink/support/AbstractRelinkableCallSite", Size: 16,
			Methods: [][2]string{
				{"<init>", "(Ljdk/dynalink/CallSiteDescriptor;)V"},
				{"relink", "(Ljdk/dynalink/linker/GuardedInvocation;Ljava/lang/invoke/MethodHandle;)V"},
				{"resetAndRelink", "(Ljdk/dynalink/linker/GuardedInvocation;Ljava/lang/invoke/MethodHandle;)V"},
			},
		},
		"jdk/dynalink/support/ChainedCallSite": {
			Name: "jdk/dynalink/support/ChainedCallSite", Super: "jdk/dynalink/support/AbstractRelinkableCallSite", Size: 16,
			Methods: [][2]string{
				{"<init>", "(Ljdk/dynalink/CallSiteDescriptor;)V"},
				{"getMaxChainLength", "()I"},
				{"relink", "(Ljdk/dynalink/linker/GuardedInvocation;Ljava/lang/invoke/MethodHandle;)V"},
				{"resetAndRelink", "(Ljdk/dynalink/linker/GuardedInvocation;Ljava/lang/invoke/MethodHandle;)V"},
			},
		},
		"jdk/dynalink/beans/SimpleDynamicMethod": {
			Name: "jdk/dynalink/beans/SimpleDynamicMethod", Super: "java/lang/Object", Size: 32,
			Methods: [][2]string{{"toString", "()Ljava/lang/String;"}},
		},
		"jc/DynalinkLinkRequest": {
			Name: "jc/DynalinkLinkRequest", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"getCallSiteDescriptor", "()Ljdk/dynalink/CallSiteDescriptor;"},
				{"getArguments", "()[Ljava/lang/Object;"},
				{"getReceiver", "()Ljava/lang/Object;"},
				{"isCallSiteUnstable", "()Z"},
				{"replaceArguments", "(Ljdk/dynalink/CallSiteDescriptor;[Ljava/lang/Object;)Ljdk/dynalink/linker/LinkRequest;"},
			},
		},
		"jc/DynalinkLinkerServices": {
			Name: "jc/DynalinkLinkerServices", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"asType", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;"},
				{"asTypeLosslessReturn", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;"},
				{"getTypeConverter", "(Ljava/lang/Class;Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;"},
				{"canConvert", "(Ljava/lang/Class;Ljava/lang/Class;)Z"},
				{"getGuardedInvocation", "(Ljdk/dynalink/linker/LinkRequest;)Ljdk/dynalink/linker/GuardedInvocation;"},
				{"compareConversion", "(Ljava/lang/Class;Ljava/lang/Class;Ljava/lang/Class;)Ljdk/dynalink/linker/ConversionComparator$Comparison;"},
				{"filterInternalObjects", "(Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;"},
				{"getWithLookup", "(Ljava/util/function/Supplier;Ljdk/dynalink/SecureLookupSupplier;)Ljava/lang/Object;"},
			},
		},
	} {
		builtinDefs[name] = def
	}
	builtinIfaces["jdk/dynalink/StandardOperation"] = []string{"jdk/dynalink/Operation"}
	builtinIfaces["jdk/dynalink/StandardNamespace"] = []string{"jdk/dynalink/Namespace"}
	builtinIfaces["jdk/dynalink/linker/TypeBasedGuardingDynamicLinker"] = []string{"jdk/dynalink/linker/GuardingDynamicLinker"}
	builtinIfaces["jdk/dynalink/beans/BeansLinker"] = []string{"jdk/dynalink/linker/GuardingDynamicLinker"}
	builtinIfaces["jdk/dynalink/linker/support/CompositeGuardingDynamicLinker"] = []string{"jdk/dynalink/linker/GuardingDynamicLinker"}
	builtinIfaces["jdk/dynalink/linker/support/CompositeTypeBasedGuardingDynamicLinker"] = []string{"jdk/dynalink/linker/TypeBasedGuardingDynamicLinker", "jdk/dynalink/linker/GuardingDynamicLinker"}
	builtinIfaces["jdk/dynalink/linker/support/DefaultInternalObjectFilter"] = []string{"jdk/dynalink/linker/MethodHandleTransformer"}
	builtinIfaces["jdk/dynalink/support/AbstractRelinkableCallSite"] = []string{"jdk/dynalink/RelinkableCallSite"}
	builtinIfaces["jdk/dynalink/support/SimpleRelinkableCallSite"] = []string{"jdk/dynalink/RelinkableCallSite"}
	builtinIfaces["jdk/dynalink/support/ChainedCallSite"] = []string{"jdk/dynalink/RelinkableCallSite"}
	builtinIfaces["jdk/dynalink/linker/GuardingDynamicLinkerExporter"] = []string{"java/util/function/Supplier", "java/io/Serializable"}
	builtinIfaces["jdk/dynalink/beans/StaticClass"] = []string{"java/io/Serializable"}
	builtinIfaces["jc/DynalinkLinkRequest"] = []string{"jdk/dynalink/linker/LinkRequest"}
	builtinIfaces["jc/DynalinkLinkerServices"] = []string{"jdk/dynalink/linker/LinkerServices"}

	staticKinds["jdk/dynalink/StandardOperation.GET"] = "dl_stdop_0"
	staticKinds["jdk/dynalink/StandardOperation.SET"] = "dl_stdop_1"
	staticKinds["jdk/dynalink/StandardOperation.REMOVE"] = "dl_stdop_2"
	staticKinds["jdk/dynalink/StandardOperation.CALL"] = "dl_stdop_3"
	staticKinds["jdk/dynalink/StandardOperation.NEW"] = "dl_stdop_4"
	staticKinds["jdk/dynalink/StandardNamespace.PROPERTY"] = "dl_stdns_0"
	staticKinds["jdk/dynalink/StandardNamespace.ELEMENT"] = "dl_stdns_1"
	staticKinds["jdk/dynalink/StandardNamespace.METHOD"] = "dl_stdns_2"
	staticKinds["jdk/dynalink/linker/ConversionComparator$Comparison.INDETERMINATE"] = "dl_cmp_0"
	staticKinds["jdk/dynalink/linker/ConversionComparator$Comparison.TYPE_1_BETTER"] = "dl_cmp_1"
	staticKinds["jdk/dynalink/linker/ConversionComparator$Comparison.TYPE_2_BETTER"] = "dl_cmp_2"
	staticKinds["jdk/dynalink/SecureLookupSupplier.GET_LOOKUP_PERMISSION_NAME"] = "dl_str_0"

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if len(in.Requires) == 0 {
			in.Requires = dynalinkReq
		}
		registerRuntimeDecl(in)
		intrinsics[intKey(owner, name, desc)] = in
	}
	stat := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params})
	}
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true})
	}

	sp := "java/lang/invoke/SwitchPoint"
	inst(sp, "<init>", "()V", "jc_dynalink_sp_init", "void")
	inst(sp, "hasBeenInvalidated", "()Z", "jc_dynalink_sp_invalidated", "i32")
	inst(sp, "guardWithTest", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", "jc_dynalink_sp_guard", "i64", "i64", "i64")
	stat(sp, "invalidateAll", "([Ljava/lang/invoke/SwitchPoint;)V", "jc_dynalink_sp_invalidateAll", "void", "i64")

	op := "jdk/dynalink/Operation"
	inst(op, "withNamespace", "(Ljdk/dynalink/Namespace;)Ljdk/dynalink/NamespaceOperation;", "jc_dynalink_op_withNamespace", "i64", "i64")
	inst(op, "withNamespaces", "([Ljdk/dynalink/Namespace;)Ljdk/dynalink/NamespaceOperation;", "jc_dynalink_op_withNamespaces", "i64", "i64")
	inst(op, "named", "(Ljava/lang/Object;)Ljdk/dynalink/NamedOperation;", "jc_dynalink_op_named", "i64", "i64")

	so := "jdk/dynalink/StandardOperation"
	stat(so, "values", "()[Ljdk/dynalink/StandardOperation;", "jc_dynalink_stdop_values", "i64")
	stat(so, "valueOf", "(Ljava/lang/String;)Ljdk/dynalink/StandardOperation;", "jc_dynalink_stdop_valueOf", "i64", "i64")
	inst(so, "withNamespace", "(Ljdk/dynalink/Namespace;)Ljdk/dynalink/NamespaceOperation;", "jc_dynalink_op_withNamespace", "i64", "i64")
	inst(so, "withNamespaces", "([Ljdk/dynalink/Namespace;)Ljdk/dynalink/NamespaceOperation;", "jc_dynalink_op_withNamespaces", "i64", "i64")
	inst(so, "named", "(Ljava/lang/Object;)Ljdk/dynalink/NamedOperation;", "jc_dynalink_op_named", "i64", "i64")

	sn := "jdk/dynalink/StandardNamespace"
	stat(sn, "values", "()[Ljdk/dynalink/StandardNamespace;", "jc_dynalink_stdns_values", "i64")
	stat(sn, "valueOf", "(Ljava/lang/String;)Ljdk/dynalink/StandardNamespace;", "jc_dynalink_stdns_valueOf", "i64", "i64")
	stat(sn, "findFirst", "(Ljdk/dynalink/Operation;)Ljdk/dynalink/StandardNamespace;", "jc_dynalink_stdns_findFirst", "i64", "i64")

	for _, opCls := range []string{"jdk/dynalink/NamedOperation", "jdk/dynalink/NamespaceOperation"} {
		inst(opCls, "withNamespace", "(Ljdk/dynalink/Namespace;)Ljdk/dynalink/NamespaceOperation;", "jc_dynalink_op_withNamespace", "i64", "i64")
		inst(opCls, "withNamespaces", "([Ljdk/dynalink/Namespace;)Ljdk/dynalink/NamespaceOperation;", "jc_dynalink_op_withNamespaces", "i64", "i64")
		inst(opCls, "named", "(Ljava/lang/Object;)Ljdk/dynalink/NamedOperation;", "jc_dynalink_op_named", "i64", "i64")
	}

	nm := "jdk/dynalink/NamedOperation"
	inst(nm, "<init>", "(Ljdk/dynalink/Operation;Ljava/lang/Object;)V", "jc_dynalink_named_init", "void", "i64", "i64")
	inst(nm, "getBaseOperation", "()Ljdk/dynalink/Operation;", "jc_dynalink_named_getBaseOperation", "i64")
	inst(nm, "getName", "()Ljava/lang/Object;", "jc_dynalink_named_getName", "i64")
	inst(nm, "changeName", "(Ljava/lang/String;)Ljdk/dynalink/NamedOperation;", "jc_dynalink_named_changeName", "i64", "i64")
	inst(nm, "equals", "(Ljava/lang/Object;)Z", "jc_dynalink_named_equals", "i32", "i64")
	inst(nm, "hashCode", "()I", "jc_dynalink_named_hashCode", "i32")
	inst(nm, "toString", "()Ljava/lang/String;", "jc_dynalink_named_toString", "i64")
	stat(nm, "getBaseOperation", "(Ljdk/dynalink/Operation;)Ljdk/dynalink/Operation;", "jc_dynalink_named_static_getBaseOperation", "i64", "i64")
	stat(nm, "getName", "(Ljdk/dynalink/Operation;)Ljava/lang/Object;", "jc_dynalink_named_static_getName", "i64", "i64")

	nsop := "jdk/dynalink/NamespaceOperation"
	inst(nsop, "<init>", "(Ljdk/dynalink/Operation;[Ljdk/dynalink/Namespace;)V", "jc_dynalink_nsop_init", "void", "i64", "i64")
	inst(nsop, "getBaseOperation", "()Ljdk/dynalink/Operation;", "jc_dynalink_nsop_getBaseOperation", "i64")
	inst(nsop, "getNamespaces", "()[Ljdk/dynalink/Namespace;", "jc_dynalink_nsop_getNamespaces", "i64")
	inst(nsop, "getNamespaceCount", "()I", "jc_dynalink_nsop_getNamespaceCount", "i32")
	inst(nsop, "getNamespace", "(I)Ljdk/dynalink/Namespace;", "jc_dynalink_nsop_getNamespace", "i64", "i32")
	inst(nsop, "contains", "(Ljdk/dynalink/Namespace;)Z", "jc_dynalink_nsop_contains", "i32", "i64")
	inst(nsop, "equals", "(Ljava/lang/Object;)Z", "jc_dynalink_nsop_equals", "i32", "i64")
	inst(nsop, "hashCode", "()I", "jc_dynalink_nsop_hashCode", "i32")
	inst(nsop, "toString", "()Ljava/lang/String;", "jc_dynalink_nsop_toString", "i64")
	stat(nsop, "getBaseOperation", "(Ljdk/dynalink/Operation;)Ljdk/dynalink/Operation;", "jc_dynalink_nsop_static_getBaseOperation", "i64", "i64")
	stat(nsop, "getNamespaces", "(Ljdk/dynalink/Operation;)[Ljdk/dynalink/Namespace;", "jc_dynalink_nsop_static_getNamespaces", "i64", "i64")
	stat(nsop, "contains", "(Ljdk/dynalink/Operation;Ljdk/dynalink/Operation;Ljdk/dynalink/Namespace;)Z", "jc_dynalink_nsop_static_contains", "i32", "i64", "i64", "i64")

	sls := "jdk/dynalink/SecureLookupSupplier"
	inst(sls, "<init>", "(Ljava/lang/invoke/MethodHandles$Lookup;)V", "jc_dynalink_sls_init", "void", "i64")
	inst(sls, "getLookup", "()Ljava/lang/invoke/MethodHandles$Lookup;", "jc_dynalink_sls_getLookup", "i64")
	inst(sls, "getLookupPrivileged", "()Ljava/lang/invoke/MethodHandles$Lookup;", "jc_dynalink_sls_getLookup", "i64")

	csd := "jdk/dynalink/CallSiteDescriptor"
	inst(csd, "<init>", "(Ljava/lang/invoke/MethodHandles$Lookup;Ljdk/dynalink/Operation;Ljava/lang/invoke/MethodType;)V", "jc_dynalink_csd_init", "void", "i64", "i64", "i64")
	inst(csd, "getOperation", "()Ljdk/dynalink/Operation;", "jc_dynalink_csd_getOperation", "i64")
	inst(csd, "getMethodType", "()Ljava/lang/invoke/MethodType;", "jc_dynalink_csd_getMethodType", "i64")
	inst(csd, "changeMethodType", "(Ljava/lang/invoke/MethodType;)Ljdk/dynalink/CallSiteDescriptor;", "jc_dynalink_csd_changeMethodType", "i64", "i64")
	inst(csd, "changeMethodTypeInternal", "(Ljava/lang/invoke/MethodType;)Ljdk/dynalink/CallSiteDescriptor;", "jc_dynalink_csd_changeMethodType", "i64", "i64")
	inst(csd, "changeOperation", "(Ljdk/dynalink/Operation;)Ljdk/dynalink/CallSiteDescriptor;", "jc_dynalink_csd_changeOperation", "i64", "i64")
	inst(csd, "changeOperationInternal", "(Ljdk/dynalink/Operation;)Ljdk/dynalink/CallSiteDescriptor;", "jc_dynalink_csd_changeOperation", "i64", "i64")
	inst(csd, "equals", "(Ljava/lang/Object;)Z", "jc_dynalink_csd_equals", "i32", "i64")
	inst(csd, "hashCode", "()I", "jc_dynalink_csd_hashCode", "i32")
	inst(csd, "toString", "()Ljava/lang/String;", "jc_dynalink_csd_toString", "i64")

	fac := "jdk/dynalink/DynamicLinkerFactory"
	inst(fac, "<init>", "()V", "jc_dynalink_factory_init", "void")
	inst(fac, "setClassLoader", "(Ljava/lang/ClassLoader;)V", "jc_dynalink_factory_setClassLoader", "void", "i64")
	inst(fac, "setPrioritizedLinkers", "(Ljava/util/List;)V", "jc_dynalink_factory_setPrioritizedList", "void", "i64")
	inst(fac, "setPrioritizedLinkers", "([Ljdk/dynalink/linker/GuardingDynamicLinker;)V", "jc_dynalink_factory_setPrioritizedArray", "void", "i64")
	inst(fac, "setPrioritizedLinker", "(Ljdk/dynalink/linker/GuardingDynamicLinker;)V", "jc_dynalink_factory_setPrioritizedOne", "void", "i64")
	inst(fac, "setFallbackLinkers", "(Ljava/util/List;)V", "jc_dynalink_factory_setFallbackList", "void", "i64")
	inst(fac, "setFallbackLinkers", "([Ljdk/dynalink/linker/GuardingDynamicLinker;)V", "jc_dynalink_factory_setFallbackArray", "void", "i64")
	inst(fac, "setSyncOnRelink", "(Z)V", "jc_dynalink_factory_setSync", "void", "i32")
	inst(fac, "setUnstableRelinkThreshold", "(I)V", "jc_dynalink_factory_setThreshold", "void", "i32")
	inst(fac, "setPrelinkTransformer", "(Ljdk/dynalink/linker/GuardedInvocationTransformer;)V", "jc_dynalink_factory_setPrelink", "void", "i64")
	inst(fac, "setAutoConversionStrategy", "(Ljdk/dynalink/linker/MethodTypeConversionStrategy;)V", "jc_dynalink_factory_setConv", "void", "i64")
	inst(fac, "setInternalObjectsFilter", "(Ljdk/dynalink/linker/MethodHandleTransformer;)V", "jc_dynalink_factory_setFilter", "void", "i64")
	inst(fac, "createLinker", "()Ljdk/dynalink/DynamicLinker;", "jc_dynalink_factory_create", "i64")
	inst(fac, "getAutoLoadingErrors", "()Ljava/util/List;", "jc_dynalink_factory_getErrors", "i64")

	dl := "jdk/dynalink/DynamicLinker"
	inst(dl, "link", "(Ljdk/dynalink/RelinkableCallSite;)Ljdk/dynalink/RelinkableCallSite;", "jc_dynalink_link", "i64", "i64")
	inst(dl, "getLinkerServices", "()Ljdk/dynalink/linker/LinkerServices;", "jc_dynalink_getLinkerServices", "i64")
	stat(dl, "getLinkedCallSiteLocation", "()Ljava/lang/StackTraceElement;", "jc_dynalink_getLinkedCallSiteLocation", "i64")

	gi := "jdk/dynalink/linker/GuardedInvocation"
	inst(gi, "<init>", "(Ljava/lang/invoke/MethodHandle;)V", "jc_dynalink_gi_init1", "void", "i64")
	inst(gi, "<init>", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;)V", "jc_dynalink_gi_init2", "void", "i64", "i64")
	inst(gi, "<init>", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/SwitchPoint;)V", "jc_dynalink_gi_init_sp", "void", "i64", "i64")
	inst(gi, "<init>", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/SwitchPoint;)V", "jc_dynalink_gi_init2sp", "void", "i64", "i64", "i64")
	inst(gi, "<init>", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/SwitchPoint;Ljava/lang/Class;)V", "jc_dynalink_gi_init2spx", "void", "i64", "i64", "i64", "i64")
	inst(gi, "<init>", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;[Ljava/lang/invoke/SwitchPoint;Ljava/lang/Class;)V", "jc_dynalink_gi_init_full", "void", "i64", "i64", "i64", "i64")
	inst(gi, "getInvocation", "()Ljava/lang/invoke/MethodHandle;", "jc_dynalink_gi_getInvocation", "i64")
	inst(gi, "getGuard", "()Ljava/lang/invoke/MethodHandle;", "jc_dynalink_gi_getGuard", "i64")
	inst(gi, "getSwitchPoints", "()[Ljava/lang/invoke/SwitchPoint;", "jc_dynalink_gi_getSwitchPoints", "i64")
	inst(gi, "getException", "()Ljava/lang/Class;", "jc_dynalink_gi_getException", "i64")
	inst(gi, "hasBeenInvalidated", "()Z", "jc_dynalink_gi_hasBeenInvalidated", "i32")
	inst(gi, "replaceMethods", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;)Ljdk/dynalink/linker/GuardedInvocation;", "jc_dynalink_gi_replaceMethods", "i64", "i64", "i64")
	inst(gi, "addSwitchPoint", "(Ljava/lang/invoke/SwitchPoint;)Ljdk/dynalink/linker/GuardedInvocation;", "jc_dynalink_gi_addSwitchPoint", "i64", "i64")
	inst(gi, "asType", "(Ljava/lang/invoke/MethodType;)Ljdk/dynalink/linker/GuardedInvocation;", "jc_dynalink_gi_asType", "i64", "i64")
	inst(gi, "asType", "(Ljdk/dynalink/linker/LinkerServices;Ljava/lang/invoke/MethodType;)Ljdk/dynalink/linker/GuardedInvocation;", "jc_dynalink_gi_asType_ls", "i64", "i64", "i64")
	inst(gi, "asTypeSafeReturn", "(Ljdk/dynalink/linker/LinkerServices;Ljava/lang/invoke/MethodType;)Ljdk/dynalink/linker/GuardedInvocation;", "jc_dynalink_gi_asType_ls", "i64", "i64", "i64")
	inst(gi, "asType", "(Ljdk/dynalink/CallSiteDescriptor;)Ljdk/dynalink/linker/GuardedInvocation;", "jc_dynalink_gi_asType_desc", "i64", "i64")
	inst(gi, "filterArguments", "(I[Ljava/lang/invoke/MethodHandle;)Ljdk/dynalink/linker/GuardedInvocation;", "jc_dynalink_gi_filterArguments", "i64", "i32", "i64")
	inst(gi, "dropArguments", "(ILjava/util/List;)Ljdk/dynalink/linker/GuardedInvocation;", "jc_dynalink_gi_dropArguments_list", "i64", "i32", "i64")
	inst(gi, "dropArguments", "(I[Ljava/lang/Class;)Ljdk/dynalink/linker/GuardedInvocation;", "jc_dynalink_gi_dropArguments_arr", "i64", "i32", "i64")
	inst(gi, "compose", "(Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", "jc_dynalink_gi_compose1", "i64", "i64")
	inst(gi, "compose", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", "jc_dynalink_gi_compose3", "i64", "i64", "i64", "i64")

	cmp := "jdk/dynalink/linker/ConversionComparator$Comparison"
	stat(cmp, "values", "()[Ljdk/dynalink/linker/ConversionComparator$Comparison;", "jc_dynalink_cmp_values", "i64")
	stat(cmp, "valueOf", "(Ljava/lang/String;)Ljdk/dynalink/linker/ConversionComparator$Comparison;", "jc_dynalink_cmp_valueOf", "i64", "i64")

	ex := "jdk/dynalink/NoSuchDynamicMethodException"
	inst(ex, "<init>", "(Ljava/lang/String;)V", "jc_dynalink_throwable_init", "void", "i64")
	addExtraRuntimeDecl("jc_dynalink_throwable_init", "void", "i64", "i64")

	bl := "jdk/dynalink/beans/BeansLinker"
	inst(bl, "<init>", "()V", "jc_dynalink_beans_init", "void")
	inst(bl, "<init>", "(Ljdk/dynalink/beans/MissingMemberHandlerFactory;)V", "jc_dynalink_beans_init_missing", "void", "i64")
	inst(bl, "getLinkerForClass", "(Ljava/lang/Class;)Ljdk/dynalink/linker/TypeBasedGuardingDynamicLinker;", "jc_dynalink_beans_getLinkerForClass", "i64", "i64")
	stat(bl, "isDynamicMethod", "(Ljava/lang/Object;)Z", "jc_dynalink_isDynamicMethod", "i32", "i64")
	stat(bl, "isDynamicConstructor", "(Ljava/lang/Object;)Z", "jc_dynalink_isDynamicConstructor", "i32", "i64")
	stat(bl, "getConstructorMethod", "(Ljava/lang/Class;Ljava/lang/String;)Ljava/lang/Object;", "jc_dynalink_getConstructorMethod", "i64", "i64", "i64")
	stat(bl, "getReadableInstancePropertyNames", "(Ljava/lang/Class;)Ljava/util/Set;", "jc_dynalink_beans_props0", "i64", "i64")
	stat(bl, "getWritableInstancePropertyNames", "(Ljava/lang/Class;)Ljava/util/Set;", "jc_dynalink_beans_props1", "i64", "i64")
	stat(bl, "getInstanceMethodNames", "(Ljava/lang/Class;)Ljava/util/Set;", "jc_dynalink_beans_props2", "i64", "i64")
	stat(bl, "getReadableStaticPropertyNames", "(Ljava/lang/Class;)Ljava/util/Set;", "jc_dynalink_beans_props3", "i64", "i64")
	stat(bl, "getWritableStaticPropertyNames", "(Ljava/lang/Class;)Ljava/util/Set;", "jc_dynalink_beans_props4", "i64", "i64")
	stat(bl, "getStaticMethodNames", "(Ljava/lang/Class;)Ljava/util/Set;", "jc_dynalink_beans_props5", "i64", "i64")
	inst(bl, "getGuardedInvocation", "(Ljdk/dynalink/linker/LinkRequest;Ljdk/dynalink/linker/LinkerServices;)Ljdk/dynalink/linker/GuardedInvocation;", "jc_dynalink_linker_getGuarded", "i64", "i64", "i64")

	inst("jdk/dynalink/beans/SimpleDynamicMethod", "toString", "()Ljava/lang/String;", "jc_dynalink_sdm_toString", "i64")

	sc := "jdk/dynalink/beans/StaticClass"
	stat(sc, "forClass", "(Ljava/lang/Class;)Ljdk/dynalink/beans/StaticClass;", "jc_dynalink_staticclass_forClass", "i64", "i64")
	inst(sc, "getRepresentedClass", "()Ljava/lang/Class;", "jc_dynalink_staticclass_getRepresentedClass", "i64")
	inst(sc, "toString", "()Ljava/lang/String;", "jc_dynalink_staticclass_toString", "i64")

	slr := "jdk/dynalink/linker/support/SimpleLinkRequest"
	inst(slr, "<init>", "(Ljdk/dynalink/CallSiteDescriptor;Z[Ljava/lang/Object;)V", "jc_dynalink_slr_init", "void", "i64", "i32", "i64")
	add(slr, "getArguments", "()[Ljava/lang/Object;", &Intrinsic{Sym: "jc_dynalink_req_getArguments", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(slr, "getReceiver", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_dynalink_req_getReceiver", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(slr, "getCallSiteDescriptor", "()Ljdk/dynalink/CallSiteDescriptor;", &Intrinsic{Sym: "jc_dynalink_req_getCallSiteDescriptor", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(slr, "isCallSiteUnstable", "()Z", &Intrinsic{Sym: "jc_dynalink_req_isCallSiteUnstable", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add(slr, "replaceArguments", "(Ljdk/dynalink/CallSiteDescriptor;[Ljava/lang/Object;)Ljdk/dynalink/linker/LinkRequest;", &Intrinsic{Sym: "jc_dynalink_req_replaceArguments", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})

	fr := "jc/DynalinkLinkRequest"
	add(fr, "getCallSiteDescriptor", "()Ljdk/dynalink/CallSiteDescriptor;", &Intrinsic{Sym: "jc_dynalink_req_getCallSiteDescriptor", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(fr, "getArguments", "()[Ljava/lang/Object;", &Intrinsic{Sym: "jc_dynalink_req_getArguments", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(fr, "getReceiver", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_dynalink_req_getReceiver", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(fr, "isCallSiteUnstable", "()Z", &Intrinsic{Sym: "jc_dynalink_req_isCallSiteUnstable", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add(fr, "replaceArguments", "(Ljdk/dynalink/CallSiteDescriptor;[Ljava/lang/Object;)Ljdk/dynalink/linker/LinkRequest;", &Intrinsic{Sym: "jc_dynalink_req_replaceArguments", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})

	ls := "jc/DynalinkLinkerServices"
	add(ls, "asType", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;", &Intrinsic{Sym: "jc_dynalink_ls_asType", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add(ls, "asTypeLosslessReturn", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;", &Intrinsic{Sym: "jc_dynalink_ls_asType", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add(ls, "getTypeConverter", "(Ljava/lang/Class;Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", &Intrinsic{Sym: "jc_dynalink_ls_getTypeConverter", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add(ls, "canConvert", "(Ljava/lang/Class;Ljava/lang/Class;)Z", &Intrinsic{Sym: "jc_dynalink_ls_canConvert", Ret: "i32", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add(ls, "getGuardedInvocation", "(Ljdk/dynalink/linker/LinkRequest;)Ljdk/dynalink/linker/GuardedInvocation;", &Intrinsic{Sym: "jc_dynalink_ls_getGuardedInvocation", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add(ls, "compareConversion", "(Ljava/lang/Class;Ljava/lang/Class;Ljava/lang/Class;)Ljdk/dynalink/linker/ConversionComparator$Comparison;", &Intrinsic{Sym: "jc_dynalink_ls_compareConversion", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true})
	add(ls, "filterInternalObjects", "(Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", &Intrinsic{Sym: "jc_dynalink_ls_filterInternalObjects", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add(ls, "getWithLookup", "(Ljava/util/function/Supplier;Ljdk/dynalink/SecureLookupSupplier;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_dynalink_ls_getWithLookup", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})

	// LinkerServices / LinkRequest interfaces dispatch through the runtime
	// implementations so invokeinterface calls do not depend on their itables.
	lsif := "jdk/dynalink/linker/LinkerServices"
	add(lsif, "asType", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;", &Intrinsic{Sym: "jc_dynalink_ls_asType", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add(lsif, "asTypeLosslessReturn", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;", &Intrinsic{Sym: "jc_dynalink_ls_asType", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add(lsif, "getTypeConverter", "(Ljava/lang/Class;Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", &Intrinsic{Sym: "jc_dynalink_ls_getTypeConverter", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add(lsif, "canConvert", "(Ljava/lang/Class;Ljava/lang/Class;)Z", &Intrinsic{Sym: "jc_dynalink_ls_canConvert", Ret: "i32", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add(lsif, "getGuardedInvocation", "(Ljdk/dynalink/linker/LinkRequest;)Ljdk/dynalink/linker/GuardedInvocation;", &Intrinsic{Sym: "jc_dynalink_ls_getGuardedInvocation", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add(lsif, "compareConversion", "(Ljava/lang/Class;Ljava/lang/Class;Ljava/lang/Class;)Ljdk/dynalink/linker/ConversionComparator$Comparison;", &Intrinsic{Sym: "jc_dynalink_ls_compareConversion", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true})
	add(lsif, "filterInternalObjects", "(Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", &Intrinsic{Sym: "jc_dynalink_ls_filterInternalObjects", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add(lsif, "getWithLookup", "(Ljava/util/function/Supplier;Ljdk/dynalink/SecureLookupSupplier;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_dynalink_ls_getWithLookup", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})

	lr := "jdk/dynalink/linker/LinkRequest"
	add(lr, "getCallSiteDescriptor", "()Ljdk/dynalink/CallSiteDescriptor;", &Intrinsic{Sym: "jc_dynalink_req_getCallSiteDescriptor", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(lr, "getArguments", "()[Ljava/lang/Object;", &Intrinsic{Sym: "jc_dynalink_req_getArguments", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(lr, "getReceiver", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_dynalink_req_getReceiver", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(lr, "isCallSiteUnstable", "()Z", &Intrinsic{Sym: "jc_dynalink_req_isCallSiteUnstable", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add(lr, "replaceArguments", "(Ljdk/dynalink/CallSiteDescriptor;[Ljava/lang/Object;)Ljdk/dynalink/linker/LinkRequest;", &Intrinsic{Sym: "jc_dynalink_req_replaceArguments", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})

	gex := "jdk/dynalink/linker/GuardingDynamicLinkerExporter"
	inst(gex, "<init>", "()V", "jc_dynalink_noop", "void")

	filter := "jdk/dynalink/linker/support/DefaultInternalObjectFilter"
	inst(filter, "<init>", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;)V", "jc_dynalink_filter_init", "void", "i64", "i64")
	inst(filter, "transform", "(Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", "jc_dynalink_filter_transform", "i64", "i64")

	comp := "jdk/dynalink/linker/support/CompositeGuardingDynamicLinker"
	inst(comp, "<init>", "(Ljava/lang/Iterable;)V", "jc_dynalink_composite_init", "void", "i64")
	inst(comp, "getGuardedInvocation", "(Ljdk/dynalink/linker/LinkRequest;Ljdk/dynalink/linker/LinkerServices;)Ljdk/dynalink/linker/GuardedInvocation;", "jc_dynalink_composite_getGuarded", "i64", "i64", "i64")

	ct := "jdk/dynalink/linker/support/CompositeTypeBasedGuardingDynamicLinker"
	inst(ct, "<init>", "(Ljava/lang/Iterable;)V", "jc_dynalink_composite_init", "void", "i64")
	inst(ct, "canLinkType", "(Ljava/lang/Class;)Z", "jc_dynalink_composite_canLinkType", "i32", "i64")
	inst(ct, "getGuardedInvocation", "(Ljdk/dynalink/linker/LinkRequest;Ljdk/dynalink/linker/LinkerServices;)Ljdk/dynalink/linker/GuardedInvocation;", "jc_dynalink_composite_getGuarded", "i64", "i64", "i64")
	stat(ct, "optimize", "(Ljava/lang/Iterable;)Ljava/util/List;", "jc_dynalink_composite_optimize", "i64", "i64")

	tu := "jdk/dynalink/linker/support/TypeUtilities"
	stat(tu, "isMethodInvocationConvertible", "(Ljava/lang/Class;Ljava/lang/Class;)Z", "jc_dynalink_tu_isInvocationConvertible", "i32", "i64", "i64")
	stat(tu, "isConvertibleWithoutLoss", "(Ljava/lang/Class;Ljava/lang/Class;)Z", "jc_dynalink_tu_isConvertibleWithoutLoss", "i32", "i64", "i64")
	stat(tu, "isSubtype", "(Ljava/lang/Class;Ljava/lang/Class;)Z", "jc_dynalink_tu_isSubtype", "i32", "i64", "i64")
	stat(tu, "getPrimitiveTypeByName", "(Ljava/lang/String;)Ljava/lang/Class;", "jc_dynalink_tu_getPrimitiveTypeByName", "i64", "i64")
	stat(tu, "getPrimitiveType", "(Ljava/lang/Class;)Ljava/lang/Class;", "jc_dynalink_tu_getPrimitiveType", "i64", "i64")
	stat(tu, "getWrapperType", "(Ljava/lang/Class;)Ljava/lang/Class;", "jc_dynalink_tu_getWrapperType", "i64", "i64")
	stat(tu, "isWrapperType", "(Ljava/lang/Class;)Z", "jc_dynalink_tu_isWrapperType", "i32", "i64")

	siteBase := "jdk/dynalink/support/AbstractRelinkableCallSite"
	inst(siteBase, "<init>", "(Ljdk/dynalink/CallSiteDescriptor;)V", "jc_dynalink_site_init", "void", "i64")
	inst(siteBase, "getDescriptor", "()Ljdk/dynalink/CallSiteDescriptor;", "jc_dynalink_site_getDescriptor", "i64")
	inst(siteBase, "initialize", "(Ljava/lang/invoke/MethodHandle;)V", "jc_dynalink_site_initialize", "void", "i64")

	site := "jdk/dynalink/support/SimpleRelinkableCallSite"
	inst(site, "<init>", "(Ljdk/dynalink/CallSiteDescriptor;)V", "jc_dynalink_site_init", "void", "i64")
	inst(site, "relink", "(Ljdk/dynalink/linker/GuardedInvocation;Ljava/lang/invoke/MethodHandle;)V", "jc_dynalink_site_relink", "void", "i64", "i64")
	inst(site, "resetAndRelink", "(Ljdk/dynalink/linker/GuardedInvocation;Ljava/lang/invoke/MethodHandle;)V", "jc_dynalink_site_relink", "void", "i64", "i64")

	chained := "jdk/dynalink/support/ChainedCallSite"
	inst(chained, "<init>", "(Ljdk/dynalink/CallSiteDescriptor;)V", "jc_dynalink_site_init", "void", "i64")
	inst(chained, "getMaxChainLength", "()I", "jc_dynalink_site_maxChain", "i32")
	inst(chained, "relink", "(Ljdk/dynalink/linker/GuardedInvocation;Ljava/lang/invoke/MethodHandle;)V", "jc_dynalink_site_relink", "void", "i64", "i64")
	inst(chained, "resetAndRelink", "(Ljdk/dynalink/linker/GuardedInvocation;Ljava/lang/invoke/MethodHandle;)V", "jc_dynalink_site_relink", "void", "i64", "i64")

	addExtraRuntimeDecl("jc_dynalink_stdop_of", "i64", "i32")
	addExtraRuntimeDecl("jc_dynalink_stdns_of", "i64", "i32")
	addExtraRuntimeDecl("jc_dynalink_cmp_of", "i64", "i32")
	addExtraRuntimeDecl("jc_dynalink_const_string", "i64", "i32")
	addExtraRuntimeDecl("jc_dynalink_handle_invoke", "i64", "i64", "ptr", "i32")
	addExtraRuntimeDecl("jc_dynalink_mh_new", "i64", "i64", "ptr")
	addExtraRuntimeDecl("jc_dynalink_guarded_state", "i64", "i64")
	addExtraRuntimeDecl("jc_dynalink_linker_state", "i64", "i64")
}
