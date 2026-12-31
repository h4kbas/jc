package compile

import (
	"fmt"
	"os"
	"strings"
	"time"

	"github.com/h4kbas/jc/internal/classfile"
)

// Reachable computes the set of methods that must be emitted, starting at the
// entry point. Only reached methods are lowered, which keeps unrelated library
// code (and its JDK dependencies) out of the compilation.
func (w *World) Reachable(entry *MethodInfo) error {
	reachStart := time.Now()
	w.setPhase("reachability")
	defer func() {
		w.Timings.ReachabilityMs = time.Since(reachStart).Milliseconds()
		w.setPhase("")
	}()
	w.Reached = map[string]bool{}
	w.InitSet = map[string]bool{}
	w.virtualTargetCache = nil
	defer func() { w.virtualTargetCache = nil }()
	queue := []*MethodInfo{}
	cur := "entry"
	needEnumInit := false
	add := func(mi *MethodInfo) {
		if mi == nil || mi.Abstract {
			return
		}
		if mi.M == nil || (mi.M.Code == nil && !mi.Native) {
			if mi.Owner == nil || !mi.Owner.Synthetic {
				return
			}
		}
		if mi.Native {
			w.needsJNI = true
			w.reflection = true
		}
		if w.Reached[mi.Sym] {
			return
		}
		if os.Getenv("JC_REACH") != "" {
			fmt.Fprintf(os.Stderr, "REACH %s.%s%s <- %s\n", mi.Owner.Name, mi.Name, mi.Desc, cur)
		}
		w.Reached[mi.Sym] = true
		queue = append(queue, mi)
	}
	addInit := func(ci *ClassInfo) {
		mark := func(c *ClassInfo) {
			if c == nil || c.CF == nil || w.InitSet[c.Name] {
				return
			}
			w.InitSet[c.Name] = true
			if c.Clinit != "" {
				add(c.Methods["<clinit>()V"])
			}
		}
		for c := ci; c != nil && c.CF != nil; c = c.Sup {
			mark(c)
		}
		// Initializing a class or interface also initializes its
		// superinterfaces that declare default methods.
		for _, in := range w.defaultInitIfaces(ci) {
			mark(in)
		}
	}

	addImpls := func(name, desc string) {
		for _, m := range w.methodsByKey(name + desc) {
			if !m.Static && !m.Abstract {
				add(m)
			}
		}
	}
	addImplsFor := func(owner, name, desc string) {
		for _, m := range w.methodsByKey(name + desc) {
			if !m.Static && !m.Abstract && w.assignableName(m.Owner.Name, owner) {
				add(m)
			}
		}
	}

	ensureAllClassInit := func() {
		for _, n := range w.Order {
			c := w.Classes[n]
			if c.CF != nil {
				addInit(c)
			}
		}
	}

	streamCallbacksDone := false
	hookCollectionIntrinsic := func(sym string) {
		if sym == "jc_enum_hasMore" || sym == "jc_enum_next" {
			addImpls("hasMoreElements", "()Z")
			addImpls("nextElement", "()Ljava/lang/Object;")
			w.mustClass("java/util/Enumeration")
		}
		if sym == "jc_collections_enumeration" {
			addImpls("iterator", "()Ljava/util/Iterator;")
			addImpls("hasNext", "()Z")
			addImpls("next", "()Ljava/lang/Object;")
			w.mustClass("java/util/Collection")
			w.mustClass("java/lang/Iterable")
			w.mustClass("java/util/Iterator")
			w.mustClass("java/util/Enumeration")
			w.mustClass("jc/CollectionEnum")
		}
		isStreamSym := strings.HasPrefix(sym, "jc_stream") || strings.HasPrefix(sym, "jc_intstream") ||
			strings.HasPrefix(sym, "jc_longstream") || strings.HasPrefix(sym, "jc_doublestream") ||
			strings.HasPrefix(sym, "jc_collector") || strings.HasPrefix(sym, "jc_spliterator") ||
			strings.HasPrefix(sym, "jc_coll_spliterator") || strings.HasPrefix(sym, "jc_primiter") ||
			strings.HasPrefix(sym, "jc_opt")
		if isStreamSym && !streamCallbacksDone {
			streamCallbacksDone = true
			for _, sig := range [][2]string{
				{"apply", "(Ljava/lang/Object;)Ljava/lang/Object;"},
				{"apply", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"test", "(Ljava/lang/Object;)Z"},
				{"test", "(Ljava/lang/Object;Ljava/lang/Object;)Z"},
				{"applyAsInt", "(Ljava/lang/Object;)I"},
				{"applyAsInt", "(Ljava/lang/Object;Ljava/lang/Object;)I"},
				{"applyAsInt", "(I)I"},
				{"applyAsInt", "(II)I"},
				{"applyAsLong", "(Ljava/lang/Object;)J"},
				{"applyAsLong", "(Ljava/lang/Object;Ljava/lang/Object;)J"},
				{"applyAsLong", "(J)J"},
				{"applyAsLong", "(JJ)J"},
				{"applyAsDouble", "(Ljava/lang/Object;)D"},
				{"applyAsDouble", "(Ljava/lang/Object;Ljava/lang/Object;)D"},
				{"applyAsDouble", "(D)D"},
				{"applyAsDouble", "(DD)D"},
				{"test", "(I)Z"}, {"test", "(J)Z"}, {"test", "(D)Z"},
				{"accept", "(Ljava/lang/Object;)V"},
				{"accept", "(Ljava/lang/Object;Ljava/lang/Object;)V"},
				{"accept", "(I)V"}, {"accept", "(J)V"}, {"accept", "(D)V"},
				{"accept", "(Ljava/lang/Object;I)V"},
				{"accept", "(Ljava/lang/Object;J)V"},
				{"accept", "(Ljava/lang/Object;D)V"},
				{"accept", "(ILjava/util/function/IntConsumer;)V"},
				{"accept", "(JLjava/util/function/LongConsumer;)V"},
				{"accept", "(DLjava/util/function/DoubleConsumer;)V"},
				{"get", "()Ljava/lang/Object;"},
				{"getAsInt", "()I"}, {"getAsLong", "()J"}, {"getAsDouble", "()D"},
				{"apply", "(I)Ljava/lang/Object;"},
				{"apply", "(J)Ljava/lang/Object;"},
				{"apply", "(D)Ljava/lang/Object;"},
				{"applyAsLong", "(I)J"}, {"applyAsDouble", "(I)D"},
				{"applyAsInt", "(J)I"}, {"applyAsDouble", "(J)D"},
				{"applyAsInt", "(D)I"}, {"applyAsLong", "(D)J"},
				{"compare", "(Ljava/lang/Object;Ljava/lang/Object;)I"},
				{"run", "()V"},
				{"hasNext", "()Z"}, {"next", "()Ljava/lang/Object;"}, {"remove", "()V"},
				{"nextInt", "()I"}, {"nextLong", "()J"}, {"nextDouble", "()D"},
				{"forEachRemaining", "(Ljava/util/function/Consumer;)V"},
				{"forEachRemaining", "(Ljava/util/function/IntConsumer;)V"},
				{"forEachRemaining", "(Ljava/util/function/LongConsumer;)V"},
				{"forEachRemaining", "(Ljava/util/function/DoubleConsumer;)V"},
				{"tryAdvance", "(Ljava/util/function/Consumer;)Z"},
				{"tryAdvance", "(Ljava/util/function/IntConsumer;)Z"},
				{"tryAdvance", "(Ljava/util/function/LongConsumer;)Z"},
				{"tryAdvance", "(Ljava/util/function/DoubleConsumer;)Z"},
				{"trySplit", "()Ljava/util/Spliterator;"},
				{"trySplit", "()Ljava/util/Spliterator$OfInt;"},
				{"trySplit", "()Ljava/util/Spliterator$OfLong;"},
				{"trySplit", "()Ljava/util/Spliterator$OfDouble;"},
				{"estimateSize", "()J"}, {"characteristics", "()I"},
				{"hasCharacteristics", "(I)Z"},
				{"getExactSizeIfKnown", "()J"},
				{"getComparator", "()Ljava/util/Comparator;"},
			} {
				addImpls(sig[0], sig[1])
			}
			for _, c := range []string{
				"java/util/Spliterator", "java/util/Spliterator$OfInt",
				"java/util/Spliterator$OfLong", "java/util/Spliterator$OfDouble",
				"java/util/PrimitiveIterator$OfInt", "java/util/PrimitiveIterator$OfLong",
				"java/util/PrimitiveIterator$OfDouble",
				"java/util/stream/IntStream$IntMapMultiConsumer",
				"java/util/stream/LongStream$LongMapMultiConsumer",
				"java/util/stream/DoubleStream$DoubleMapMultiConsumer",
			} {
				w.mustClass(c)
			}
		}
		if (strings.HasPrefix(sym, "jc_enumset_") || strings.HasPrefix(sym, "jc_enummap_")) && !w.Reduced {
			ensureAllClassInit()
		}
		if strings.HasPrefix(sym, "jc_map_") {
			addImpls("removeEldestEntry", "(Ljava/util/Map$Entry;)Z")
			w.mustClass("java/util/Map$Entry")
		}
		if strings.HasPrefix(sym, "jc_chm_") {
			for _, sig := range [][2]string{
				{"apply", "(Ljava/lang/Object;)Ljava/lang/Object;"},
				{"apply", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"accept", "(Ljava/lang/Object;)V"},
				{"accept", "(Ljava/lang/Object;Ljava/lang/Object;)V"},
				{"applyAsInt", "(Ljava/lang/Object;)I"},
				{"applyAsInt", "(Ljava/lang/Object;Ljava/lang/Object;)I"},
				{"applyAsInt", "(II)I"},
				{"applyAsLong", "(Ljava/lang/Object;)J"},
				{"applyAsLong", "(Ljava/lang/Object;Ljava/lang/Object;)J"},
				{"applyAsLong", "(JJ)J"},
				{"applyAsDouble", "(Ljava/lang/Object;)D"},
				{"applyAsDouble", "(Ljava/lang/Object;Ljava/lang/Object;)D"},
				{"applyAsDouble", "(DD)D"},
			} {
				addImpls(sig[0], sig[1])
			}
			for _, c := range []string{
				"java/util/function/Function", "java/util/function/BiFunction",
				"java/util/function/Consumer", "java/util/function/BiConsumer",
				"java/util/function/ToIntFunction", "java/util/function/ToIntBiFunction",
				"java/util/function/ToLongFunction", "java/util/function/ToLongBiFunction",
				"java/util/function/ToDoubleFunction", "java/util/function/ToDoubleBiFunction",
				"java/util/function/IntBinaryOperator", "java/util/function/LongBinaryOperator",
				"java/util/function/DoubleBinaryOperator", "java/util/Map$Entry",
			} {
				w.mustClass(c)
			}
		}
		if strings.HasPrefix(sym, "jc_fj_") {
			for _, n := range w.Order {
				c := w.Classes[n]
				if c.CF == nil || c.Methods == nil {
					continue
				}
				for sig, m := range c.Methods {
					if strings.HasPrefix(sig, "compute(") && !m.Static && !m.Abstract {
						add(m)
					}
				}
			}
			addImpls("compute", "()Ljava/lang/Object;")
			addImpls("compute", "()V")
			addImpls("call", "()Ljava/lang/Object;")
			addImpls("run", "()V")
			for _, c := range []string{
				"java/util/concurrent/ForkJoinPool",
				"java/util/concurrent/ForkJoinTask",
				"java/util/concurrent/RecursiveTask",
				"java/util/concurrent/RecursiveAction",
				"java/util/concurrent/CancellationException",
				"java/util/concurrent/ForkJoinPool$ForkJoinWorkerThreadFactory",
				"java/util/concurrent/ForkJoinWorkerThread",
				"java/util/concurrent/Callable", "java/lang/Runnable",
				"java/util/concurrent/Future", "java/lang/Thread",
			} {
				w.mustClass(c)
			}
		}
	}

	hookManagementIntrinsic := func(sym string) {
		if !strings.HasPrefix(sym, "jc_jmx_") && !strings.HasPrefix(sym, "jc_mgmt_") && !strings.HasPrefix(sym, "jc_agent_") {
			return
		}
		w.reflection = true
		w.Traces = true
		if hc := w.Classes["jc/RmiHandler"]; hc != nil {
			if mi, ok := hc.Methods["invoke(Ljava/lang/Object;Ljava/lang/reflect/Method;[Ljava/lang/Object;)Ljava/lang/Object;"]; ok && mi != nil {
				add(mi)
			}
		}
		for _, cls := range []string{
			"javax/management/ObjectName", "javax/management/ObjectInstance", "javax/management/Attribute",
			"javax/management/AttributeList", "javax/management/ImmutableDescriptor", "javax/management/MBeanInfo",
			"javax/management/MBeanAttributeInfo", "javax/management/MBeanOperationInfo", "javax/management/MBeanConstructorInfo",
			"javax/management/MBeanParameterInfo", "javax/management/MBeanNotificationInfo", "javax/management/Notification",
			"javax/management/NotificationBroadcasterSupport", "javax/management/StandardMBean", "javax/management/MBeanServer",
			"javax/management/MBeanServerConnection", "javax/management/remote/JMXServiceURL", "javax/management/remote/JMXConnectorServer",
			"javax/management/remote/rmi/RMIConnectorServer", "javax/management/remote/rmi/RMIConnector",
			"java/lang/management/ManagementFactory", "java/lang/management/RuntimeMXBean", "java/lang/management/MemoryMXBean",
			"java/lang/management/MemoryPoolMXBean", "java/lang/management/MemoryManagerMXBean", "java/lang/management/ThreadMXBean",
			"java/lang/management/ClassLoadingMXBean", "java/lang/management/GarbageCollectorMXBean", "java/lang/management/OperatingSystemMXBean",
			"java/lang/management/CompilationMXBean", "java/lang/management/MemoryUsage", "java/lang/management/MemoryType",
			"java/lang/management/MemoryNotificationInfo", "java/lang/management/ThreadInfo", "java/lang/Thread$State",
			"java/lang/management/LockInfo", "java/lang/management/MonitorInfo", "java/lang/management/PlatformManagedObject",
			"java/lang/management/BufferPoolMXBean", "com/sun/management/OperatingSystemMXBean", "com/sun/management/ThreadMXBean",
			"com/sun/management/GarbageCollectorMXBean", "com/sun/management/GcInfo",
			"javax/management/openmbean/OpenDataException", "javax/management/openmbean/InvalidKeyException",
			"javax/management/openmbean/OpenType",
			"javax/management/openmbean/SimpleType", "javax/management/openmbean/CompositeType",
			"javax/management/openmbean/CompositeData", "javax/management/openmbean/CompositeDataSupport",
			"javax/management/openmbean/CompositeDataView",
			"java/util/ArrayList", "java/util/HashSet", "java/util/HashMap", "java/util/TreeMap",
			"java/util/TreeSet", "java/util/Set", "java/util/Comparator",
			"java/util/Collections$UnmodifiableSet", "java/util/Collections$UnmodifiableCollection",
			"java/util/Vector", "java/util/Properties", "java/util/Hashtable",
			"java/lang/ArrayStoreException",
			"java/lang/Boolean", "java/lang/Integer", "java/lang/Long", "java/lang/Short", "java/lang/Byte", "java/lang/Character",
			"java/lang/Float", "java/lang/Double", "java/lang/IllegalStateException", "java/lang/IllegalArgumentException",
			"java/lang/UnsupportedOperationException", "java/net/MalformedURLException", "java/io/IOException",
			"jc/MBeanServerImpl", "jc/JmxListener", "jc/JmxRmiServer", "jc/JmxRmiConnection",
			"jc/JmxRemoteConnection", "jc/JmxRemoteListenerImpl", "jc/JmxRemoteNotifyListener", "jc/JmxRemoteCallback",
			"jdk/internal/agent/Agent", "jdk/internal/agent/AgentConfigurationError", "jdk/internal/agent/ConnectorAddressLink",
			"javax/management/remote/JMXConnector", "javax/management/remote/JMXConnectorServerMBean", "javax/management/remote/JMXAddressable",
			"javax/management/remote/JMXConnectorProvider", "javax/management/remote/JMXConnectorServerProvider",
			"javax/management/DynamicMBean", "javax/management/MBeanRegistration", "javax/management/NotificationListener",
			"javax/management/NotificationFilter", "javax/management/NotificationBroadcaster", "javax/management/NotificationEmitter",
			"javax/management/QueryExp", "javax/management/Descriptor", "javax/management/DescriptorSupport",
			"javax/management/MBeanServerFactory", "javax/management/MBeanServerDelegate", "javax/management/MBeanServerDelegateMBean",
			"javax/management/JMException", "javax/management/OperationsException", "javax/management/RuntimeOperationsException",
			"javax/management/MalformedObjectNameException", "javax/management/InstanceNotFoundException",
			"javax/management/InstanceAlreadyExistsException", "javax/management/NotCompliantMBeanException",
			"javax/management/AttributeNotFoundException", "javax/management/IntrospectionException",
			"javax/management/InvalidAttributeValueException", "javax/management/ListenerNotFoundException",
			"javax/management/ServiceNotFoundException", "javax/management/ReflectionException", "javax/management/MBeanException",
			"javax/management/MBeanRegistrationException", "javax/management/BadAttributeValueExpException",
			"javax/management/remote/JMXProviderException", "javax/management/remote/JMXServerErrorException",
			"javax/management/remote/rmi/RMIServer", "javax/management/remote/rmi/RMIConnection", "javax/management/remote/rmi/RMIServerImpl",
			"javax/security/auth/Subject", "javax/management/loading/ClassLoaderRepository",
			"java/lang/reflect/Method", "java/lang/reflect/Constructor", "java/lang/reflect/Field",
			"[Ljava/lang/reflect/Method;", "[Ljava/lang/reflect/Constructor;", "[Ljava/lang/reflect/Field;",
			"[Ljava/lang/Object;", "[Ljava/lang/String;", "[Ljava/lang/Class;", "[J", "[Ljava/lang/management/ThreadInfo;",
			"[Ljava/lang/StackTraceElement;", "java/lang/StackTraceElement", "[Ljava/lang/management/MemoryType;",
			"[Ljava/lang/Thread$State;", "[Ljava/lang/management/MemoryPoolMXBean;",
			"[Ljava/lang/management/MemoryManagerMXBean;", "[Ljava/lang/management/GarbageCollectorMXBean;",
		} {
			w.mustClass(cls)
		}
	}

	hookScriptingIntrinsic := func(sym string) {
		if !strings.HasPrefix(sym, "jc_script_") && !strings.HasPrefix(sym, "jc_dynalink_") &&
			!strings.HasPrefix(sym, "jc_jsobject_") {
			return
		}
		w.reflection = true
		w.needsResources = true
		for _, sig := range [][2]string{
			{"eval", "(Ljava/lang/String;Ljavax/script/ScriptContext;)Ljava/lang/Object;"},
			{"eval", "(Ljava/io/Reader;Ljavax/script/ScriptContext;)Ljava/lang/Object;"},
			{"eval", "(Ljava/lang/String;)Ljava/lang/Object;"},
			{"eval", "(Ljava/io/Reader;)Ljava/lang/Object;"},
			{"eval", "(Ljava/lang/String;Ljavax/script/Bindings;)Ljava/lang/Object;"},
			{"eval", "(Ljava/io/Reader;Ljavax/script/Bindings;)Ljava/lang/Object;"},
			{"get", "(Ljava/lang/String;)Ljava/lang/Object;"},
			{"put", "(Ljava/lang/String;Ljava/lang/Object;)V"},
			{"getBindings", "(I)Ljavax/script/Bindings;"},
			{"setBindings", "(Ljavax/script/Bindings;I)V"},
			{"createBindings", "()Ljavax/script/Bindings;"},
			{"getContext", "()Ljavax/script/ScriptContext;"},
			{"setContext", "(Ljavax/script/ScriptContext;)V"},
			{"getFactory", "()Ljavax/script/ScriptEngineFactory;"},
			{"getEngineName", "()Ljava/lang/String;"},
			{"getEngineVersion", "()Ljava/lang/String;"},
			{"getExtensions", "()Ljava/util/List;"},
			{"getMimeTypes", "()Ljava/util/List;"},
			{"getNames", "()Ljava/util/List;"},
			{"getLanguageName", "()Ljava/lang/String;"},
			{"getLanguageVersion", "()Ljava/lang/String;"},
			{"getParameter", "(Ljava/lang/String;)Ljava/lang/Object;"},
			{"getMethodCallSyntax", "(Ljava/lang/String;Ljava/lang/String;[Ljava/lang/String;)Ljava/lang/String;"},
			{"getOutputStatement", "(Ljava/lang/String;)Ljava/lang/String;"},
			{"getProgram", "([Ljava/lang/String;)Ljava/lang/String;"},
			{"getScriptEngine", "()Ljavax/script/ScriptEngine;"},
			{"setAttribute", "(Ljava/lang/String;Ljava/lang/Object;I)V"},
			{"getAttribute", "(Ljava/lang/String;I)Ljava/lang/Object;"},
			{"removeAttribute", "(Ljava/lang/String;I)Ljava/lang/Object;"},
			{"getAttribute", "(Ljava/lang/String;)Ljava/lang/Object;"},
			{"getAttributesScope", "(Ljava/lang/String;)I"},
			{"getWriter", "()Ljava/io/Writer;"},
			{"getErrorWriter", "()Ljava/io/Writer;"},
			{"setWriter", "(Ljava/io/Writer;)V"},
			{"setErrorWriter", "(Ljava/io/Writer;)V"},
			{"getReader", "()Ljava/io/Reader;"},
			{"setReader", "(Ljava/io/Reader;)V"},
			{"getScopes", "()Ljava/util/List;"},
			{"putAll", "(Ljava/util/Map;)V"},
			{"containsKey", "(Ljava/lang/Object;)Z"},
			{"containsValue", "(Ljava/lang/Object;)Z"},
			{"entrySet", "()Ljava/util/Set;"},
			{"get", "(Ljava/lang/Object;)Ljava/lang/Object;"},
			{"isEmpty", "()Z"},
			{"keySet", "()Ljava/util/Set;"},
			{"remove", "(Ljava/lang/Object;)Ljava/lang/Object;"},
			{"size", "()I"},
			{"values", "()Ljava/util/Collection;"},
			{"clear", "()V"},
			{"call", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/lang/Object;"},
			{"getMember", "(Ljava/lang/String;)Ljava/lang/Object;"},
			{"setMember", "(Ljava/lang/String;Ljava/lang/Object;)V"},
			{"removeMember", "(Ljava/lang/String;)V"},
			{"getSlot", "(I)Ljava/lang/Object;"},
			{"setSlot", "(ILjava/lang/Object;)V"},
			{"getGuardedInvocation", "(Ljdk/dynalink/linker/LinkRequest;Ljdk/dynalink/linker/LinkerServices;)Ljdk/dynalink/linker/GuardedInvocation;"},
			{"canLinkType", "(Ljava/lang/Class;)Z"},
			{"canConvert", "(Ljava/lang/Class;)Z"},
			{"filter", "(Ljdk/dynalink/linker/GuardedInvocation;Ljdk/dynalink/linker/LinkRequest;Ljdk/dynalink/linker/LinkerServices;)Ljdk/dynalink/linker/GuardedInvocation;"},
			{"transform", "(Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;"},
			{"asType", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;"},
			{"createMissingMemberHandler", "(Ljdk/dynalink/linker/LinkRequest;Ljdk/dynalink/linker/LinkerServices;)Ljava/lang/invoke/MethodHandle;"},
			{"get", "()Ljava/util/List;"},
			{"initialize", "(Ljava/lang/invoke/MethodHandle;)V"},
			{"getDescriptor", "()Ljdk/dynalink/CallSiteDescriptor;"},
			{"relink", "(Ljdk/dynalink/linker/GuardedInvocation;Ljava/lang/invoke/MethodHandle;)V"},
			{"resetAndRelink", "(Ljdk/dynalink/linker/GuardedInvocation;Ljava/lang/invoke/MethodHandle;)V"},
			{"getCallSiteDescriptor", "()Ljdk/dynalink/CallSiteDescriptor;"},
			{"getArguments", "()[Ljava/lang/Object;"},
			{"getReceiver", "()Ljava/lang/Object;"},
			{"isCallSiteUnstable", "()Z"},
			{"replaceArguments", "(Ljdk/dynalink/CallSiteDescriptor;[Ljava/lang/Object;)Ljdk/dynalink/linker/LinkRequest;"},
		} {
			addImpls(sig[0], sig[1])
		}
		for _, c := range scriptingReq {
			w.mustClass(c)
		}
		for _, c := range dynalinkReq {
			w.mustClass(c)
		}
		for _, c := range jsobjectReq {
			w.mustClass(c)
		}
	}

	hookUnsafeIntrinsic := func(sym string) {
		switch sym {
		case "jc_unsafe_allocateInstance", "jc_unsafe_ensureClassInitialized",
			"jc_unsafe_shouldBeInitialized":
			if !w.Reduced {
				ensureAllClassInit()
			}
		case "jc_unsafe_defineClass":
			w.reflection = true
		}
	}

	hookInstrumentIntrinsic := func(sym string) {
		if !strings.HasPrefix(sym, "jc_instrument_") {
			return
		}
		w.reflection = true
		for _, c := range instrumentReq {
			w.mustClass(c)
		}
		for _, sig := range [][2]string{
			{"transform", "(Ljava/lang/ClassLoader;Ljava/lang/String;Ljava/lang/Class;Ljava/security/ProtectionDomain;[B)[B"},
			{"transform", "(Ljava/lang/Module;Ljava/lang/ClassLoader;Ljava/lang/String;Ljava/lang/Class;Ljava/security/ProtectionDomain;[B)[B"},
		} {
			addImpls(sig[0], sig[1])
		}
	}

	hookXmlIntrinsic := func(sym string) {
		if !strings.HasPrefix(sym, "jc_xml_") {
			return
		}
		for _, sig := range []string{
			"setDocumentLocator(Lorg/xml/sax/Locator;)V",
			"startDocument()V", "endDocument()V",
			"startPrefixMapping(Ljava/lang/String;Ljava/lang/String;)V",
			"endPrefixMapping(Ljava/lang/String;)V",
			"startElement(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Lorg/xml/sax/Attributes;)V",
			"endElement(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V",
			"characters([CII)V", "ignorableWhitespace([CII)V",
			"processingInstruction(Ljava/lang/String;Ljava/lang/String;)V",
			"skippedEntity(Ljava/lang/String;)V",
			"warning(Lorg/xml/sax/SAXParseException;)V",
			"error(Lorg/xml/sax/SAXParseException;)V",
			"fatalError(Lorg/xml/sax/SAXParseException;)V",
			"resolveEntity(Ljava/lang/String;Ljava/lang/String;)Lorg/xml/sax/InputSource;",
			"notationDecl(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V",
			"unparsedEntityDecl(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V",
			"startDTD(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", "endDTD()V",
			"startEntity(Ljava/lang/String;)V", "endEntity(Ljava/lang/String;)V",
			"startCDATA()V", "endCDATA()V", "comment([CII)V",
			"getNamespaceURI(Ljava/lang/String;)Ljava/lang/String;",
			"getPrefix(Ljava/lang/String;)Ljava/lang/String;",
			"getPrefixes(Ljava/lang/String;)Ljava/util/Iterator;",
			"resolveVariable(Ljavax/xml/namespace/QName;)Ljava/lang/Object;",
			"resolveFunction(Ljavax/xml/namespace/QName;I)Ljavax/xml/xpath/XPathFunction;",
			"evaluate(Ljava/util/List;)Ljava/lang/Object;",
			"warning(Ljavax/xml/transform/TransformerException;)V",
			"error(Ljavax/xml/transform/TransformerException;)V",
			"fatalError(Ljavax/xml/transform/TransformerException;)V",
			"resolve(Ljava/lang/String;Ljava/lang/String;)Ljavax/xml/transform/Source;",
			"select(Ljavax/xml/crypto/XMLValidateContext;)Ljavax/xml/crypto/KeySelectorResult;",
			"getKey()Ljava/security/Key;",
		} {
			addImpls(sig[:strings.IndexByte(sig, '(')], sig[strings.IndexByte(sig, '('):])
		}
		w.mustClass("org/xml/sax/ContentHandler")
		w.mustClass("org/xml/sax/ErrorHandler")
		w.mustClass("org/xml/sax/EntityResolver")
		w.mustClass("org/xml/sax/DTDHandler")
		w.mustClass("org/xml/sax/LexicalHandler")
		w.mustClass("org/xml/sax/Attributes")
		w.mustClass("javax/xml/namespace/NamespaceContext")
	}

	hookClassLoaderIntrinsic := func(sym string) {
		if !strings.HasPrefix(sym, "jc_classloader") && !strings.HasPrefix(sym, "jc_urlclassloader") &&
			sym != "jc_class_getResource" && sym != "jc_class_resource_stream" {
			return
		}
		w.needsResources = true
		if strings.Contains(sym, "loadClass") || strings.Contains(sym, "findClass") ||
			strings.Contains(sym, "defineClass") || strings.HasPrefix(sym, "jc_urlclassloader") {
			w.reflection = true
		}
		for _, sig := range [][2]string{
			{"loadClass", "(Ljava/lang/String;)Ljava/lang/Class;"},
			{"loadClass", "(Ljava/lang/String;Z)Ljava/lang/Class;"},
			{"findClass", "(Ljava/lang/String;)Ljava/lang/Class;"},
			{"findLoadedClass", "(Ljava/lang/String;)Ljava/lang/Class;"},
			{"getName", "()Ljava/lang/String;"},
			{"findResource", "(Ljava/lang/String;)Ljava/net/URL;"},
			{"findResources", "(Ljava/lang/String;)Ljava/util/Enumeration;"},
			{"getResource", "(Ljava/lang/String;)Ljava/net/URL;"},
			{"getResourceAsStream", "(Ljava/lang/String;)Ljava/io/InputStream;"},
			{"getResources", "(Ljava/lang/String;)Ljava/util/Enumeration;"},
		} {
			addImpls(sig[0], sig[1])
		}
		w.mustClass("java/net/URL")
		w.mustClass("java/util/Enumeration")
		w.mustClass("jc/EntryEnum")
		for _, c := range []string{
			"java/security/CodeSource", "java/security/ProtectionDomain",
			"java/security/cert/Certificate", "java/security/cert/X509Certificate",
			"java/security/cert/CertificateException", "javax/security/auth/x500/X500Principal",
			"[Ljava/security/cert/Certificate;", "java/util/Date",
			"jc/RsaPublicKey", "jc/RsaPrivateKey", "jc/EcPublicKey", "jc/EcPrivateKey",
			"java/security/PublicKey", "java/security/PrivateKey", "java/security/Key",
			"java/security/interfaces/RSAPublicKey", "java/security/interfaces/RSAPrivateCrtKey",
			"java/security/interfaces/ECPublicKey", "java/security/interfaces/ECPrivateKey",
			"java/io/Serializable",
		} {
			w.mustClass(c)
		}
	}

	hookBeansIntrinsic := func(sym string) {
		if !strings.HasPrefix(sym, "jc_evt_") && !strings.HasPrefix(sym, "jc_elp_") &&
			!strings.HasPrefix(sym, "jc_pce_") && !strings.HasPrefix(sym, "jc_ipce_") &&
			!strings.HasPrefix(sym, "jc_pve_") && !strings.HasPrefix(sym, "jc_pcs_") &&
			!strings.HasPrefix(sym, "jc_vcs_") && !strings.HasPrefix(sym, "jc_pclp_") &&
			!strings.HasPrefix(sym, "jc_vclp_") && !strings.HasPrefix(sym, "jc_fd_") &&
			!strings.HasPrefix(sym, "jc_bd_") && !strings.HasPrefix(sym, "jc_pd_") &&
			!strings.HasPrefix(sym, "jc_ipd_") && !strings.HasPrefix(sym, "jc_md_") &&
			!strings.HasPrefix(sym, "jc_esd_") && !strings.HasPrefix(sym, "jc_bi_") &&
			!strings.HasPrefix(sym, "jc_intro_") && !strings.HasPrefix(sym, "jc_pes_") &&
			!strings.HasPrefix(sym, "jc_pem_") && !strings.HasPrefix(sym, "jc_beans_") &&
			!strings.HasPrefix(sym, "jc_eventh_") && !strings.HasPrefix(sym, "jc_stmt_") &&
			!strings.HasPrefix(sym, "jc_expr_") && !strings.HasPrefix(sym, "jc_pdleg_") &&
			!strings.HasPrefix(sym, "jc_dpd_") && !strings.HasPrefix(sym, "jc_enc_") &&
			!strings.HasPrefix(sym, "jc_xenc_") && !strings.HasPrefix(sym, "jc_xdec_") &&
			!strings.HasPrefix(sym, "jc_acc_") {
			return
		}
		w.reflection = true
		for _, sig := range [][2]string{
			{"propertyChange", "(Ljava/beans/PropertyChangeEvent;)V"},
			{"vetoableChange", "(Ljava/beans/PropertyChangeEvent;)V"},
			{"exceptionThrown", "(Ljava/lang/Exception;)V"},
			{"writeObject", "(Ljava/lang/Object;Ljava/beans/Encoder;)V"},
			{"getAccessibleContext", "()Ljavax/accessibility/AccessibleContext;"},
			{"getAccessibleRole", "()Ljavax/accessibility/AccessibleRole;"},
			{"getAccessibleStateSet", "()Ljavax/accessibility/AccessibleStateSet;"},
			{"getAccessibleIndexInParent", "()I"},
			{"getAccessibleChildrenCount", "()I"},
			{"getAccessibleChild", "(I)Ljavax/accessibility/Accessible;"},
			{"getLocale", "()Ljava/util/Locale;"},
			{"isValid", "()Z"},
			{"getAccessibleActionCount", "()I"},
			{"doAccessibleAction", "(I)Z"},
			{"getAccessibleActionDescription", "(I)Ljava/lang/String;"},
			{"getAccessibleActionObject", "(I)Ljava/lang/Object;"},
			{"getAccessibleActionAnchor", "(I)Ljava/lang/Object;"},
			{"getStartIndex", "()I"},
			{"getEndIndex", "()I"},
			{"getBeanDescriptor", "()Ljava/beans/BeanDescriptor;"},
			{"getPropertyDescriptors", "()[Ljava/beans/PropertyDescriptor;"},
			{"getEventSetDescriptors", "()[Ljava/beans/EventSetDescriptor;"},
			{"getMethodDescriptors", "()[Ljava/beans/MethodDescriptor;"},
			{"getAdditionalBeanInfo", "()[Ljava/beans/BeanInfo;"},
			{"getDefaultPropertyIndex", "()I"},
			{"getDefaultEventIndex", "()I"},
			{"getIcon", "(I)Ljava/awt/Image;"},
			{"getAsText", "()Ljava/lang/String;"},
			{"setAsText", "(Ljava/lang/String;)V"},
			{"getValue", "()Ljava/lang/Object;"},
			{"setValue", "(Ljava/lang/Object;)V"},
			{"getTags", "()[Ljava/lang/String;"},
		} {
			addImpls(sig[0], sig[1])
		}
		if strings.HasPrefix(sym, "jc_eventh_") {
			addImpls("invoke", "(Ljava/lang/Object;Ljava/lang/reflect/Method;[Ljava/lang/Object;)Ljava/lang/Object;")
			w.mustClass("java/lang/reflect/InvocationHandler")
			w.mustClass("java/lang/reflect/Method")
		}
		w.mustClass("java/lang/reflect/Method")
		w.mustClass("java/lang/reflect/Field")
		w.mustClass("java/lang/reflect/Proxy")
		w.mustClass("jc/EntryEnum")
	}

	hookToolIntrinsic := func(sym string) {
		if !strings.HasPrefix(sym, "jc_tool_") && !strings.HasPrefix(sym, "jc_sourceversion_") {
			return
		}
		for _, sig := range [][2]string{
			{"report", "(Ljavax/tools/Diagnostic;)V"},
			{"getCharContent", "(Z)Ljava/lang/CharSequence;"},
			{"openInputStream", "()Ljava/io/InputStream;"},
			{"openOutputStream", "()Ljava/io/OutputStream;"},
			{"openReader", "(Z)Ljava/io/Reader;"},
			{"openWriter", "()Ljava/io/Writer;"},
			{"getName", "()Ljava/lang/String;"},
			{"toUri", "()Ljava/net/URI;"},
			{"getKind", "()Ljavax/tools/JavaFileObject$Kind;"},
			{"isNameCompatible", "(Ljava/lang/String;Ljavax/tools/JavaFileObject$Kind;)Z"},
			{"getLastModified", "()J"},
			{"delete", "()Z"},
			{"getNestingKind", "()Ljavax/lang/model/element/NestingKind;"},
			{"getAccessLevel", "()Ljavax/lang/model/element/Modifier;"},
			{"getJavaFileForOutput", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljavax/tools/JavaFileObject$Kind;Ljavax/tools/FileObject;)Ljavax/tools/JavaFileObject;"},
			{"getFileForOutput", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljava/lang/String;Ljavax/tools/FileObject;)Ljavax/tools/FileObject;"},
			{"getJavaFileForInput", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljavax/tools/JavaFileObject$Kind;)Ljavax/tools/JavaFileObject;"},
			{"getFileForInput", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljava/lang/String;)Ljavax/tools/FileObject;"},
			{"list", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljava/util/Set;Z)Ljava/lang/Iterable;"},
			{"inferBinaryName", "(Ljavax/tools/JavaFileManager$Location;Ljavax/tools/JavaFileObject;)Ljava/lang/String;"},
			{"isSameFile", "(Ljavax/tools/FileObject;Ljavax/tools/FileObject;)Z"},
			{"handleOption", "(Ljava/lang/String;Ljava/util/Iterator;)Z"},
			{"hasLocation", "(Ljavax/tools/JavaFileManager$Location;)Z"},
			{"flush", "()V"},
			{"close", "()V"},
			{"getLocation", "(Ljavax/tools/JavaFileManager$Location;)Ljava/lang/Iterable;"},
			{"setLocation", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/Iterable;)V"},
			{"getJavaFileObjectsFromFiles", "(Ljava/lang/Iterable;)Ljava/lang/Iterable;"},
			{"getJavaFileObjects", "([Ljava/io/File;)Ljava/lang/Iterable;"},
			{"getJavaFileObjectsFromStrings", "(Ljava/lang/Iterable;)Ljava/lang/Iterable;"},
			{"getJavaFileObjects", "([Ljava/lang/String;)Ljava/lang/Iterable;"},
			{"getJavaFileObjectsFromPaths", "(Ljava/util/Collection;)Ljava/lang/Iterable;"},
			{"getLocationAsPaths", "(Ljavax/tools/JavaFileManager$Location;)Ljava/lang/Iterable;"},
			{"write", "([B)V"},
			{"write", "([BII)V"},
			{"write", "(I)V"},
			{"write", "(Ljava/lang/String;)V"},
			{"write", "([CII)V"},
			{"getSupportedAnnotationTypes", "()Ljava/util/Set;"},
			{"getSupportedSourceVersion", "()Ljavax/lang/model/SourceVersion;"},
			{"getSupportedOptions", "()Ljava/util/Set;"},
			{"init", "(Ljavax/annotation/processing/ProcessingEnvironment;)V"},
			{"process", "(Ljava/util/Set;Ljavax/annotation/processing/RoundEnvironment;)Z"},
		} {
			addImpls(sig[0], sig[1])
		}
		w.reflection = true
	}

	awtCallbacksDone := false
	hookAwtIntrinsic := func(sym string) {
		if !strings.HasPrefix(sym, "jc_awt") || awtCallbacksDone {
			return
		}
		awtCallbacksDone = true
		for _, sig := range [][2]string{
			{"run", "()V"},
			{"dispatch", "()V"},
			{"actionPerformed", "(Ljava/awt/event/ActionEvent;)V"},
			{"paint", "(Ljava/awt/Graphics;)V"},
			{"paintComponent", "(Ljava/awt/Graphics;)V"},
			{"paintChildren", "(Ljava/awt/Graphics;)V"},
			{"paintBorder", "(Ljava/awt/Graphics;)V"},
			{"paintAll", "(Ljava/awt/Graphics;)V"},
			{"update", "(Ljava/awt/Graphics;)V"},
			{"print", "(Ljava/awt/Graphics;)V"},
			{"printAll", "(Ljava/awt/Graphics;)V"},
			{"printComponent", "(Ljava/awt/Graphics;)V"},
			{"printBorder", "(Ljava/awt/Graphics;)V"},
			{"printChildren", "(Ljava/awt/Graphics;)V"},
			{"mouseClicked", "(Ljava/awt/event/MouseEvent;)V"},
			{"mousePressed", "(Ljava/awt/event/MouseEvent;)V"},
			{"mouseReleased", "(Ljava/awt/event/MouseEvent;)V"},
			{"mouseEntered", "(Ljava/awt/event/MouseEvent;)V"},
			{"mouseExited", "(Ljava/awt/event/MouseEvent;)V"},
			{"mouseDragged", "(Ljava/awt/event/MouseEvent;)V"},
			{"mouseMoved", "(Ljava/awt/event/MouseEvent;)V"},
			{"mouseWheelMoved", "(Ljava/awt/event/MouseWheelEvent;)V"},
			{"keyTyped", "(Ljava/awt/event/KeyEvent;)V"},
			{"keyPressed", "(Ljava/awt/event/KeyEvent;)V"},
			{"keyReleased", "(Ljava/awt/event/KeyEvent;)V"},
			{"windowOpened", "(Ljava/awt/event/WindowEvent;)V"},
			{"windowClosing", "(Ljava/awt/event/WindowEvent;)V"},
			{"windowClosed", "(Ljava/awt/event/WindowEvent;)V"},
			{"windowIconified", "(Ljava/awt/event/WindowEvent;)V"},
			{"windowDeiconified", "(Ljava/awt/event/WindowEvent;)V"},
			{"windowActivated", "(Ljava/awt/event/WindowEvent;)V"},
			{"windowDeactivated", "(Ljava/awt/event/WindowEvent;)V"},
			{"windowStateChanged", "(Ljava/awt/event/WindowEvent;)V"},
			{"windowGainedFocus", "(Ljava/awt/event/WindowEvent;)V"},
			{"windowLostFocus", "(Ljava/awt/event/WindowEvent;)V"},
			{"focusGained", "(Ljava/awt/event/FocusEvent;)V"},
			{"focusLost", "(Ljava/awt/event/FocusEvent;)V"},
			{"componentResized", "(Ljava/awt/event/ComponentEvent;)V"},
			{"componentMoved", "(Ljava/awt/event/ComponentEvent;)V"},
			{"componentShown", "(Ljava/awt/event/ComponentEvent;)V"},
			{"componentHidden", "(Ljava/awt/event/ComponentEvent;)V"},
			{"componentAdded", "(Ljava/awt/event/ContainerEvent;)V"},
			{"componentRemoved", "(Ljava/awt/event/ContainerEvent;)V"},
			{"hierarchyChanged", "(Ljava/awt/event/HierarchyEvent;)V"},
			{"itemStateChanged", "(Ljava/awt/event/ItemEvent;)V"},
			{"textValueChanged", "(Ljava/awt/event/TextEvent;)V"},
			{"adjustmentValueChanged", "(Ljava/awt/event/AdjustmentEvent;)V"},
			{"eventDispatched", "(Ljava/awt/AWTEvent;)V"},
			{"lostOwnership", "(Ljava/awt/datatransfer/Clipboard;Ljava/awt/datatransfer/Transferable;)V"},
			{"flavorsChanged", "(Ljava/awt/datatransfer/FlavorEvent;)V"},
			{"getTransferDataFlavors", "()[Ljava/awt/datatransfer/DataFlavor;"},
			{"isDataFlavorSupported", "(Ljava/awt/datatransfer/DataFlavor;)Z"},
			{"getTransferData", "(Ljava/awt/datatransfer/DataFlavor;)Ljava/lang/Object;"},
			{"dragGestureRecognized", "(Ljava/awt/dnd/DragGestureEvent;)V"},
			{"dragEnter", "(Ljava/awt/dnd/DragSourceDragEvent;)V"},
			{"dragOver", "(Ljava/awt/dnd/DragSourceDragEvent;)V"},
			{"dropActionChanged", "(Ljava/awt/dnd/DragSourceDragEvent;)V"},
			{"dragExit", "(Ljava/awt/dnd/DragSourceEvent;)V"},
			{"dragDropEnd", "(Ljava/awt/dnd/DragSourceDropEvent;)V"},
			{"dragMouseMoved", "(Ljava/awt/dnd/DragSourceDragEvent;)V"},
			{"dragEnter", "(Ljava/awt/dnd/DropTargetDragEvent;)V"},
			{"dragOver", "(Ljava/awt/dnd/DropTargetDragEvent;)V"},
			{"dropActionChanged", "(Ljava/awt/dnd/DropTargetDragEvent;)V"},
			{"dragExit", "(Ljava/awt/dnd/DropTargetEvent;)V"},
			{"drop", "(Ljava/awt/dnd/DropTargetDropEvent;)V"},
			{"print", "(Ljava/awt/Graphics;Ljava/awt/print/PageFormat;I)I"},
			{"getNumberOfPages", "()I"},
			{"getPrintable", "(I)Ljava/awt/print/Printable;"},
			{"getPageFormat", "(I)Ljava/awt/print/PageFormat;"},
			{"layoutContainer", "(Ljava/awt/Container;)V"},
			{"preferredLayoutSize", "(Ljava/awt/Container;)Ljava/awt/Dimension;"},
			{"minimumLayoutSize", "(Ljava/awt/Container;)Ljava/awt/Dimension;"},
			{"maximumLayoutSize", "(Ljava/awt/Container;)Ljava/awt/Dimension;"},
			{"addLayoutComponent", "(Ljava/lang/String;Ljava/awt/Component;)V"},
			{"addLayoutComponent", "(Ljava/awt/Component;Ljava/lang/Object;)V"},
			{"removeLayoutComponent", "(Ljava/awt/Component;)V"},
			{"getLayoutAlignmentX", "(Ljava/awt/Container;)F"},
			{"getLayoutAlignmentY", "(Ljava/awt/Container;)F"},
			{"invalidateLayout", "(Ljava/awt/Container;)V"},
			{"imageUpdate", "(Ljava/awt/Image;IIII)I"},
			{"stateChanged", "(Ljavax/swing/event/ChangeEvent;)V"},
			{"valueChanged", "(Ljavax/swing/event/ListSelectionEvent;)V"},
			{"intervalAdded", "(Ljavax/swing/event/ListDataEvent;)V"},
			{"intervalRemoved", "(Ljavax/swing/event/ListDataEvent;)V"},
			{"contentsChanged", "(Ljavax/swing/event/ListDataEvent;)V"},
			{"tableChanged", "(Ljavax/swing/event/TableModelEvent;)V"},
			{"paintIcon", "(Ljava/awt/Component;Ljava/awt/Graphics;II)V"},
			{"getIconWidth", "()I"},
			{"getIconHeight", "()I"},
			{"getValue", "(Ljava/lang/String;)Ljava/lang/Object;"},
			{"putValue", "(Ljava/lang/String;Ljava/lang/Object;)V"},
			{"setEnabled", "(Z)V"},
			{"isEnabled", "()Z"},
			{"setSelectedItem", "(Ljava/lang/Object;)V"},
			{"getSelectedItem", "()Ljava/lang/Object;"},
			{"getSize", "()I"},
			{"getElementAt", "(I)Ljava/lang/Object;"},
			{"addListDataListener", "(Ljavax/swing/event/ListDataListener;)V"},
			{"removeListDataListener", "(Ljavax/swing/event/ListDataListener;)V"},
			{"getRowCount", "()I"},
			{"getColumnCount", "()I"},
			{"getColumnName", "(I)Ljava/lang/String;"},
			{"getValueAt", "(II)Ljava/lang/Object;"},
			{"setValueAt", "(Ljava/lang/Object;II)V"},
			{"isCellEditable", "(II)Z"},
			{"addTableModelListener", "(Ljavax/swing/event/TableModelListener;)V"},
			{"removeTableModelListener", "(Ljavax/swing/event/TableModelListener;)V"},
			{"addChangeListener", "(Ljavax/swing/event/ChangeListener;)V"},
			{"removeChangeListener", "(Ljavax/swing/event/ChangeListener;)V"},
			{"addListSelectionListener", "(Ljavax/swing/event/ListSelectionListener;)V"},
			{"removeListSelectionListener", "(Ljavax/swing/event/ListSelectionListener;)V"},
			{"paintBorder", "(Ljava/awt/Component;Ljava/awt/Graphics;IIII)V"},
			{"getBorderInsets", "(Ljava/awt/Component;)Ljava/awt/Insets;"},
			{"getBorderInsets", "(Ljava/awt/Component;Ljava/awt/Insets;)Ljava/awt/Insets;"},
			{"isBorderOpaque", "()Z"},
			{"getInteriorRectangle", "(Ljava/awt/Component;IIII)Ljava/awt/Rectangle;"},
			{"getComponent", "()Ljava/awt/Component;"},
			{"processMouseEvent", "(Ljava/awt/event/MouseEvent;[Ljavax/swing/MenuElement;[Ljavax/swing/MenuElement;)V"},
			{"actionPerformed", "(Ljava/awt/event/ActionEvent;)V"},
		} {
			addImpls(sig[0], sig[1])
		}
	}

	psCallbacksDone := false
	hookPsIntrinsic := func(sym string) {
		if psCallbacksDone || (!strings.HasPrefix(sym, "jc_ps") && !strings.HasPrefix(sym, "jc_pss")) {
			return
		}
		psCallbacksDone = true
		for _, sig := range [][2]string{
			{"printDataTransferCompleted", "(Ljavax/print/event/PrintJobEvent;)V"},
			{"printJobCompleted", "(Ljavax/print/event/PrintJobEvent;)V"},
			{"printJobFailed", "(Ljavax/print/event/PrintJobEvent;)V"},
			{"printJobCanceled", "(Ljavax/print/event/PrintJobEvent;)V"},
			{"printJobNoMoreEvents", "(Ljavax/print/event/PrintJobEvent;)V"},
			{"printJobRequiresAttention", "(Ljavax/print/event/PrintJobEvent;)V"},
			{"attributeUpdate", "(Ljavax/print/event/PrintJobAttributeEvent;)V"},
			{"attributeUpdate", "(Ljavax/print/event/PrintServiceAttributeEvent;)V"},
			{"update", "(Ljavax/sound/sampled/LineEvent;)V"},
			{"meta", "(Ljavax/sound/midi/MetaMessage;)V"},
			{"controlChange", "(Ljavax/sound/midi/ShortMessage;)V"},
			{"getDocFlavor", "()Ljavax/print/DocFlavor;"},
			{"getPrintData", "()Ljava/lang/Object;"},
			{"getAttributes", "()Ljavax/print/attribute/DocAttributeSet;"},
			{"getReaderForText", "()Ljava/io/Reader;"},
			{"getStreamForBytes", "()Ljava/io/InputStream;"},
			{"getName", "()Ljava/lang/String;"},
			{"createPrintJob", "()Ljavax/print/DocPrintJob;"},
			{"isDocFlavorSupported", "(Ljavax/print/DocFlavor;)Z"},
		} {
			addImpls(sig[0], sig[1])
		}
	}

	hookHttpServerIntrinsic := func(sym string) {
		if !strings.HasPrefix(sym, "jc_hs_") {
			return
		}
		for _, sig := range [][2]string{
			{"handle", "(Lcom/sun/net/httpserver/HttpExchange;)V"},
			{"doFilter", "(Lcom/sun/net/httpserver/HttpExchange;Lcom/sun/net/httpserver/Filter$Chain;)V"},
			{"description", "()Ljava/lang/String;"},
			{"configure", "(Lcom/sun/net/httpserver/HttpsParameters;)V"},
			{"checkCredentials", "(Ljava/lang/String;Ljava/lang/String;)Z"},
			{"authenticate", "(Lcom/sun/net/httpserver/HttpExchange;)Lcom/sun/net/httpserver/Authenticator$Result;"},
		} {
			addImpls(sig[0], sig[1])
		}
		addImpls("execute", "(Ljava/lang/Runnable;)V")
		addImpls("run", "()V")
		w.mustClass("java/util/concurrent/Executor")
		w.mustClass("java/lang/Runnable")
		w.mustClass("jc/Task")
	}

	hookPlatformIntrinsic := func(sym string) {
		if strings.HasPrefix(sym, "jc_jtimer_") || strings.HasPrefix(sym, "jc_timertask_") {
			w.reflection = true
			addImpls("run", "()V")
			w.mustClass("java/util/Timer")
			w.mustClass("java/util/TimerTask")
		}
		if strings.HasPrefix(sym, "jc_sun_signal_") {
			w.reflection = true
			addImpls("handle", "(Lsun/misc/Signal;)V")
			w.mustClass("sun/misc/Signal")
			w.mustClass("sun/misc/SignalHandler")
			w.mustClass("jc/SignalTermHandler")
		}
	}
	hookSwtIntrinsic := func(sym string) {
		if !strings.HasPrefix(sym, "jc_swt_") && !strings.HasPrefix(sym, "jc_gl_") {
			return
		}
		w.mustClass("java/lang/Runnable")
		for _, sig := range [][2]string{
			{"run", "()V"},
			{"handleEvent", "(Lorg/eclipse/swt/widgets/Event;)V"},
			{"widgetSelected", "(Lorg/eclipse/swt/events/SelectionEvent;)V"},
			{"widgetDefaultSelected", "(Lorg/eclipse/swt/events/SelectionEvent;)V"},
			{"paintControl", "(Lorg/eclipse/swt/events/PaintEvent;)V"},
			{"dispose", "(Lorg/eclipse/swt/events/DisposeEvent;)V"},
			{"keyPressed", "(Lorg/eclipse/swt/events/KeyEvent;)V"},
			{"keyReleased", "(Lorg/eclipse/swt/events/KeyEvent;)V"},
			{"mouseDown", "(Lorg/eclipse/swt/events/MouseEvent;)V"},
			{"mouseUp", "(Lorg/eclipse/swt/events/MouseEvent;)V"},
			{"mouseDoubleClick", "(Lorg/eclipse/swt/events/MouseEvent;)V"},
			{"focusGained", "(Lorg/eclipse/swt/events/FocusEvent;)V"},
			{"focusLost", "(Lorg/eclipse/swt/events/FocusEvent;)V"},
			{"controlMoved", "(Lorg/eclipse/swt/events/ControlEvent;)V"},
			{"controlResized", "(Lorg/eclipse/swt/events/ControlEvent;)V"},
			{"modifyText", "(Lorg/eclipse/swt/events/ModifyEvent;)V"},
			{"verifyText", "(Lorg/eclipse/swt/events/VerifyEvent;)V"},
			{"shellClosed", "(Lorg/eclipse/swt/events/ShellEvent;)V"},
			{"shellActivated", "(Lorg/eclipse/swt/events/ShellEvent;)V"},
			{"shellDeactivated", "(Lorg/eclipse/swt/events/ShellEvent;)V"},
			{"shellDeiconified", "(Lorg/eclipse/swt/events/ShellEvent;)V"},
			{"shellIconified", "(Lorg/eclipse/swt/events/ShellEvent;)V"},
		} {
			addImpls(sig[0], sig[1])
		}
	}

	hookJavafxIntrinsic := func(sym string) {
		if !strings.HasPrefix(sym, "jc_fx_") && sym != "jc_fxlaunch" && sym != "jc_fx_static_obj" && sym != "jc_fx_static_str" {
			return
		}
		w.mustClass("java/lang/Runnable")
		w.mustClass("javafx/stage/Stage")
		for _, sig := range [][2]string{
			{"run", "()V"},
			{"handle", "(Ljavafx/event/Event;)V"},
			{"changed", "(Ljavafx/beans/value/ObservableValue;Ljava/lang/Object;Ljava/lang/Object;)V"},
			{"invalidated", "(Ljavafx/beans/Observable;)V"},
			{"onChanged", "(Ljavafx/collections/ListChangeListener$Change;)V"},
			{"start", "(Ljavafx/stage/Stage;)V"},
			{"init", "()V"},
			{"stop", "()V"},
			{"call", "()Ljava/lang/Object;"},
		} {
			addImpls(sig[0], sig[1])
		}
	}

	hookLoggingIntrinsic := func(sym string) {
		if !strings.HasPrefix(sym, "jc_logger_") &&
			!strings.HasPrefix(sym, "jc_logmanager_") &&
			!strings.HasPrefix(sym, "jc_log_") &&
			!strings.HasPrefix(sym, "jc_level_") &&
			!strings.HasPrefix(sym, "jc_record_") &&
			!strings.HasPrefix(sym, "jc_handler_") &&
			!strings.HasPrefix(sym, "jc_filehandler_") &&
			!strings.HasPrefix(sym, "jc_sockethandler_") &&
			!strings.HasPrefix(sym, "jc_memoryhandler_") &&
			!strings.HasPrefix(sym, "jc_formatter_") &&
			!strings.HasPrefix(sym, "jc_simpleformatter_") &&
			!strings.HasPrefix(sym, "jc_xmlformatter_") &&
			!strings.HasPrefix(sym, "jc_errormanager_") &&
			!strings.HasPrefix(sym, "jc_loggingpermission_") {
			return
		}
		w.Traces = true
		w.needsResources = true
		addImpls("publish", "(Ljava/util/logging/LogRecord;)V")
		addImpls("flush", "()V")
		addImpls("close", "()V")
		addImpls("isLoggable", "(Ljava/util/logging/LogRecord;)Z")
		addImpls("format", "(Ljava/util/logging/LogRecord;)Ljava/lang/String;")
		addImpls("formatMessage", "(Ljava/util/logging/LogRecord;)Ljava/lang/String;")
		addImpls("getHead", "(Ljava/util/logging/Handler;)Ljava/lang/String;")
		addImpls("getTail", "(Ljava/util/logging/Handler;)Ljava/lang/String;")
		addImpls("get", "()Ljava/lang/Object;")
		addImpls("apply", "(Ljava/lang/Object;)Ljava/lang/Object;")
		addImpls("apply", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;")
		for _, n := range w.Order {
			c := w.Classes[n]
			if c.CF == nil || c.Methods == nil {
				continue
			}
			if !w.classExtendsName(c, "java/util/logging/Handler") &&
				!w.classExtendsName(c, "java/util/logging/Formatter") &&
				!w.classExtendsName(c, "java/util/logging/Logger") &&
				!w.classImplements(c, "java/util/logging/Filter") {
				continue
			}
			if mi, ok := c.Methods["<init>()V"]; ok && !mi.Static && !mi.Abstract {
				add(mi)
			}
		}
	}

	hookJndiIntrinsic := func(sym string) {
		if !strings.HasPrefix(sym, "jc_jndi_") {
			return
		}
		w.reflection = true
		for _, sig := range [][2]string{
			{"getInitialContext", "(Ljava/util/Hashtable;)Ljavax/naming/Context;"},
			{"createInitialContextFactory", "(Ljava/util/Hashtable;)Ljavax/naming/spi/InitialContextFactory;"},
			{"createObjectFactory", "(Ljava/lang/Object;Ljava/util/Hashtable;)Ljavax/naming/spi/ObjectFactory;"},
			{"getObjectInstance", "(Ljava/lang/Object;Ljavax/naming/Name;Ljavax/naming/Context;Ljava/util/Hashtable;)Ljava/lang/Object;"},
			{"getObjectInstance", "(Ljava/lang/Object;Ljavax/naming/Name;Ljavax/naming/Context;Ljava/util/Hashtable;Ljavax/naming/directory/Attributes;)Ljava/lang/Object;"},
			{"getStateToBind", "(Ljava/lang/Object;Ljavax/naming/Name;Ljavax/naming/Context;Ljava/util/Hashtable;)Ljavax/naming/spi/State;"},
			{"getStateToBind", "(Ljava/lang/Object;Ljavax/naming/Name;Ljavax/naming/Context;Ljava/util/Hashtable;Ljavax/naming/directory/Attributes;)Ljavax/naming/spi/DirStateFactory$Result;"},
			{"getReference", "()Ljavax/naming/Reference;"},
			{"parse", "(Ljava/lang/String;)Ljavax/naming/Name;"},
			{"getObject", "()Ljava/lang/Object;"},
			{"resolve", "(Ljavax/naming/Name;)Ljavax/naming/spi/ResolveResult;"},
			{"resolve", "(Ljava/lang/String;)Ljavax/naming/spi/ResolveResult;"},
			{"lookup", "(Ljava/lang/String;)Ljava/lang/Object;"},
			{"lookup", "(Ljavax/naming/Name;)Ljava/lang/Object;"},
			{"bind", "(Ljava/lang/String;Ljava/lang/Object;)V"},
			{"bind", "(Ljavax/naming/Name;Ljava/lang/Object;)V"},
			{"rebind", "(Ljava/lang/String;Ljava/lang/Object;)V"},
			{"rebind", "(Ljavax/naming/Name;Ljava/lang/Object;)V"},
			{"unbind", "(Ljava/lang/String;)V"},
			{"unbind", "(Ljavax/naming/Name;)V"},
			{"rename", "(Ljava/lang/String;Ljava/lang/String;)V"},
			{"rename", "(Ljavax/naming/Name;Ljavax/naming/Name;)V"},
			{"list", "(Ljava/lang/String;)Ljavax/naming/NamingEnumeration;"},
			{"list", "(Ljavax/naming/Name;)Ljavax/naming/NamingEnumeration;"},
			{"listBindings", "(Ljava/lang/String;)Ljavax/naming/NamingEnumeration;"},
			{"listBindings", "(Ljavax/naming/Name;)Ljavax/naming/NamingEnumeration;"},
			{"destroySubcontext", "(Ljava/lang/String;)V"},
			{"destroySubcontext", "(Ljavax/naming/Name;)V"},
			{"createSubcontext", "(Ljava/lang/String;)Ljavax/naming/Context;"},
			{"createSubcontext", "(Ljavax/naming/Name;)Ljavax/naming/Context;"},
			{"lookupLink", "(Ljava/lang/String;)Ljava/lang/Object;"},
			{"lookupLink", "(Ljavax/naming/Name;)Ljava/lang/Object;"},
			{"getNameParser", "(Ljava/lang/String;)Ljavax/naming/NameParser;"},
			{"getNameParser", "(Ljavax/naming/Name;)Ljavax/naming/NameParser;"},
			{"composeName", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;"},
			{"composeName", "(Ljavax/naming/Name;Ljavax/naming/Name;)Ljavax/naming/Name;"},
			{"addToEnvironment", "(Ljava/lang/String;Ljava/lang/Object;)Ljava/lang/Object;"},
			{"removeFromEnvironment", "(Ljava/lang/String;)Ljava/lang/Object;"},
			{"getEnvironment", "()Ljava/util/Hashtable;"},
			{"close", "()V"}, {"getNameInNamespace", "()Ljava/lang/String;"},
			{"getAttributes", "(Ljava/lang/String;)Ljavax/naming/directory/Attributes;"},
			{"getAttributes", "(Ljava/lang/String;[Ljava/lang/String;)Ljavax/naming/directory/Attributes;"},
			{"getAttributes", "(Ljavax/naming/Name;)Ljavax/naming/directory/Attributes;"},
			{"getAttributes", "(Ljavax/naming/Name;[Ljava/lang/String;)Ljavax/naming/directory/Attributes;"},
			{"search", "(Ljava/lang/String;Ljavax/naming/directory/Attributes;)Ljavax/naming/NamingEnumeration;"},
			{"search", "(Ljava/lang/String;Ljavax/naming/directory/Attributes;[Ljava/lang/String;)Ljavax/naming/NamingEnumeration;"},
			{"search", "(Ljava/lang/String;Ljavax/naming/directory/Attributes;[Ljava/lang/String;Ljavax/naming/directory/SearchControls;)Ljavax/naming/NamingEnumeration;"},
			{"search", "(Ljavax/naming/Name;Ljavax/naming/directory/Attributes;)Ljavax/naming/NamingEnumeration;"},
			{"search", "(Ljavax/naming/Name;Ljavax/naming/directory/Attributes;[Ljava/lang/String;)Ljavax/naming/NamingEnumeration;"},
			{"search", "(Ljavax/naming/Name;Ljavax/naming/directory/Attributes;[Ljava/lang/String;Ljavax/naming/directory/SearchControls;)Ljavax/naming/NamingEnumeration;"},
			{"bind", "(Ljava/lang/String;Ljava/lang/Object;Ljavax/naming/directory/Attributes;)V"},
			{"bind", "(Ljavax/naming/Name;Ljava/lang/Object;Ljavax/naming/directory/Attributes;)V"},
			{"rebind", "(Ljava/lang/String;Ljava/lang/Object;Ljavax/naming/directory/Attributes;)V"},
			{"rebind", "(Ljavax/naming/Name;Ljava/lang/Object;Ljavax/naming/directory/Attributes;)V"},
			{"createSubcontext", "(Ljava/lang/String;Ljavax/naming/directory/Attributes;)Ljavax/naming/directory/DirContext;"},
			{"createSubcontext", "(Ljavax/naming/Name;Ljavax/naming/directory/Attributes;)Ljavax/naming/directory/DirContext;"},
			{"modifyAttributes", "(Ljava/lang/String;[Ljavax/naming/directory/ModificationItem;)V"},
			{"modifyAttributes", "(Ljavax/naming/Name;[Ljavax/naming/directory/ModificationItem;)V"},
			{"modifyAttributes", "(Ljava/lang/String;I[Ljavax/naming/directory/Attributes;)V"},
			{"modifyAttributes", "(Ljavax/naming/Name;I[Ljavax/naming/directory/Attributes;)V"},
			{"getSchema", "(Ljava/lang/String;)Ljavax/naming/directory/DirContext;"},
			{"getSchema", "(Ljavax/naming/Name;)Ljavax/naming/directory/DirContext;"},
			{"getSchemaClassDefinition", "(Ljava/lang/String;)Ljavax/naming/directory/DirContext;"},
			{"getSchemaClassDefinition", "(Ljavax/naming/Name;)Ljavax/naming/directory/DirContext;"},
			{"next", "()Ljava/lang/Object;"}, {"hasMore", "()Z"}, {"hasMoreElements", "()Z"},
			{"nextElement", "()Ljava/lang/Object;"},
		} {
			addImpls(sig[0], sig[1])
		}
		for _, n := range w.Order {
			ci := w.Classes[n]
			if ci.CF == nil || ci.IsIface {
				continue
			}
			if w.classImplements(ci, "javax/naming/spi/InitialContextFactory") ||
				w.classImplements(ci, "javax/naming/spi/ObjectFactory") ||
				w.classImplements(ci, "javax/naming/spi/StateFactory") ||
				w.classImplements(ci, "javax/naming/Referenceable") ||
				w.classImplements(ci, "javax/naming/NameParser") ||
				w.classImplements(ci, "javax/naming/Context") ||
				w.classImplements(ci, "javax/naming/directory/DirContext") ||
				w.classImplements(ci, "javax/naming/spi/InitialContextFactoryBuilder") ||
				w.classImplements(ci, "javax/naming/spi/ObjectFactoryBuilder") {
				addInit(ci)
				if mi, ok := ci.Methods["<init>()V"]; ok && !mi.Static && !mi.Abstract {
					add(mi)
				}
			}
		}
		for _, c := range []string{
			"javax/naming/Context", "javax/naming/InitialContext",
			"javax/naming/directory/DirContext", "javax/naming/directory/InitialDirContext",
			"javax/naming/ldap/LdapContext", "javax/naming/ldap/InitialLdapContext",
			"javax/naming/spi/NamingManager", "javax/naming/spi/DirectoryManager",
			"javax/naming/spi/ObjectFactory", "javax/naming/spi/DirObjectFactory",
			"javax/naming/spi/StateFactory", "javax/naming/spi/InitialContextFactory",
			"javax/naming/Reference", "javax/naming/LinkRef", "javax/naming/Name",
			"javax/naming/CompositeName", "javax/naming/CompoundName",
			"javax/naming/NamingEnumeration", "jc/JndiContext", "jc/JndiEnum",
			"javax/naming/directory/Attributes", "javax/naming/directory/BasicAttributes",
			"javax/naming/directory/Attribute", "javax/naming/directory/BasicAttribute",
			"javax/naming/directory/SearchControls", "javax/naming/directory/SearchResult",
			"java/util/Hashtable", "java/util/Properties", "java/util/ArrayList",
		} {
			w.mustClass(c)
		}
	}

	hookRmiIntrinsic := func(sym string) {
		if !strings.HasPrefix(sym, "jc_rmi_") {
			return
		}
		w.reflection = true
		w.serialization = true
		if hc := w.Classes["jc/RmiHandler"]; hc != nil {
			if mi, ok := hc.Methods["invoke(Ljava/lang/Object;Ljava/lang/reflect/Method;[Ljava/lang/Object;)Ljava/lang/Object;"]; ok && mi != nil {
				add(mi)
			}
		}
		for _, sig := range [][2]string{
			{"invoke", "(Ljava/lang/Object;Ljava/lang/reflect/Method;[Ljava/lang/Object;)Ljava/lang/Object;"},
			{"createSocket", "(Ljava/lang/String;I)Ljava/net/Socket;"},
			{"createServerSocket", "(I)Ljava/net/ServerSocket;"},
			{"failure", "(Ljava/lang/Exception;)Z"},
			{"unreferenced", "()V"},
			{"getObjectInstance", "(Ljava/lang/Object;Ljavax/naming/Name;Ljavax/naming/Context;Ljava/util/Hashtable;)Ljava/lang/Object;"},
			{"getStateToBind", "(Ljava/lang/Object;Ljavax/naming/Name;Ljavax/naming/Context;Ljava/util/Hashtable;)Ljavax/naming/spi/State;"},
			{"getInitialContext", "(Ljava/util/Hashtable;)Ljavax/naming/Context;"},
			{"parse", "(Ljava/lang/String;)Ljavax/naming/Name;"},
			{"getReference", "()Ljavax/naming/Reference;"},
			{"getStaticField", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/Object;"},
		} {
			addImpls(sig[0], sig[1])
		}
		for _, n := range w.Order {
			ci := w.Classes[n]
			if ci.CF == nil || ci.IsIface {
				continue
			}
			remote := w.classImplements(ci, "java/rmi/Remote") ||
				w.classExtendsName(ci, "java/rmi/server/UnicastRemoteObject") ||
				w.classExtendsName(ci, "java/rmi/server/RemoteObject")
			if remote {
				addInit(ci)
				for key, mi := range ci.Methods {
					if mi == nil || mi.Static || mi.M == nil || mi.M.Code == nil {
						continue
					}
					if strings.HasPrefix(key, "<") {
						continue
					}
					add(mi)
				}
			}
		}
		for _, c := range []string{
			"java/rmi/Remote", "java/rmi/Naming", "java/rmi/registry/Registry",
			"java/rmi/registry/LocateRegistry", "java/rmi/server/UnicastRemoteObject",
			"java/rmi/server/RemoteObject", "java/rmi/server/RemoteServer",
			"java/rmi/server/ObjID", "java/rmi/server/UID", "java/rmi/dgc/VMID",
			"java/rmi/dgc/Lease", "java/rmi/MarshalledObject",
			"java/rmi/server/RMIClassLoader", "java/rmi/server/RMISocketFactory",
			"java/lang/reflect/Proxy", "java/lang/reflect/InvocationHandler",
			"java/lang/reflect/Method", "jc/RmiHandler", "jc/RmiRegistry",
			"java/net/URL", "java/net/URLClassLoader", "java/util/ArrayList",
		} {
			w.mustClass(c)
		}
	}

	hookPrefsIntrinsic := func(sym string) {
		if !strings.HasPrefix(sym, "jc_prefs_") {
			return
		}
		addImpls("preferenceChange", "(Ljava/util/prefs/PreferenceChangeEvent;)V")
		addImpls("childAdded", "(Ljava/util/prefs/NodeChangeEvent;)V")
		addImpls("childRemoved", "(Ljava/util/prefs/NodeChangeEvent;)V")
	}

	hookSslIntrinsic := func(sym string) {
		if !strings.HasPrefix(sym, "jc_ssl") && !strings.HasPrefix(sym, "jc_tls") &&
			!strings.HasPrefix(sym, "jc_https") && !strings.HasPrefix(sym, "jc_sslsf") &&
			!strings.HasPrefix(sym, "jc_sslssf") {
			return
		}
		addImpls("checkServerTrusted", "([Ljava/security/cert/X509Certificate;Ljava/lang/String;)V")
		addImpls("checkClientTrusted", "([Ljava/security/cert/X509Certificate;Ljava/lang/String;)V")
		addImpls("verify", "(Ljava/lang/String;Ljavax/net/ssl/SSLSession;)Z")
	}
	hookJdbcIntrinsic := func(sym string) {
		if !strings.HasPrefix(sym, "jc_drivermanager_") {
			return
		}
		w.needsResources = true
		w.reflection = true
		for _, c := range []string{
			"java/sql/Driver", "java/sql/DriverAction", "java/sql/Connection",
			"java/sql/SQLException", "java/sql/DriverPropertyInfo",
			"java/util/Properties", "java/util/ArrayList", "java/util/Enumeration",
			"java/util/Iterator", "java/util/ServiceLoader", "jc/EntryEnum", "java/io/PrintWriter",
			"java/io/PrintStream", "java/lang/Throwable",
		} {
			w.mustClass(c)
		}
		for _, sig := range [][2]string{
			{"connect", "(Ljava/lang/String;Ljava/util/Properties;)Ljava/sql/Connection;"},
			{"acceptsURL", "(Ljava/lang/String;)Z"},
			{"getPropertyInfo", "(Ljava/lang/String;Ljava/util/Properties;)[Ljava/sql/DriverPropertyInfo;"},
			{"deregister", "()V"},
		} {
			addImpls(sig[0], sig[1])
		}
	}

	hookSecurityIntrinsic := func(sym string) {
		if !strings.HasPrefix(sym, "jc_security_") && !strings.HasPrefix(sym, "jc_sasl_") &&
			!strings.HasPrefix(sym, "jc_jaas_") && !strings.HasPrefix(sym, "jc_login_") &&
			!strings.HasPrefix(sym, "jc_subject_") && !strings.HasPrefix(sym, "jc_callback_") &&
			!strings.HasPrefix(sym, "jc_access_") && !strings.HasPrefix(sym, "jc_policy_") &&
			!strings.HasPrefix(sym, "jc_permission") && !strings.HasPrefix(sym, "jc_permcoll_") &&
			!strings.HasPrefix(sym, "jc_permissions_") && !strings.HasPrefix(sym, "jc_sm_") &&
			!strings.HasPrefix(sym, "jc_gss_") && !strings.HasPrefix(sym, "jc_krb_") {
			return
		}
		for _, sig := range [][2]string{
			{"run", "()Ljava/lang/Object;"}, {"call", "()Ljava/lang/Object;"}, {"run", "()V"},
			{"handle", "([Ljavax/security/auth/callback/Callback;)V"},
			{"call", "([B)[B"},
			{"initialize", "(Ljavax/security/auth/Subject;Ljavax/security/auth/callback/CallbackHandler;Ljava/util/Map;Ljava/util/Map;)V"},
			{"login", "()Z"}, {"commit", "()Z"}, {"abort", "()Z"}, {"logout", "()Z"},
			{"getAppConfigurationEntry", "(Ljava/lang/String;)[Ljavax/security/auth/login/AppConfigurationEntry;"},
			{"implies", "(Ljava/security/Permission;)Z"},
			{"implies", "(Ljava/security/ProtectionDomain;Ljava/security/Permission;)Z"},
			{"getPermissions", "(Ljava/security/CodeSource;)Ljava/security/PermissionCollection;"},
			{"getPermissions", "(Ljava/security/ProtectionDomain;)Ljava/security/PermissionCollection;"},
			{"getActions", "()Ljava/lang/String;"}, {"newPermissionCollection", "()Ljava/security/PermissionCollection;"},
			{"add", "(Ljava/security/Permission;)V"}, {"elements", "()Ljava/util/Enumeration;"},
			{"setReadOnly", "()V"}, {"isReadOnly", "()Z"},
			{"checkPermission", "(Ljava/security/Permission;)V"},
			{"checkPermission", "(Ljava/security/Permission;Ljava/lang/Object;)V"},
			{"checkExit", "(I)V"}, {"checkAccess", "(Ljava/lang/Thread;)V"},
			{"checkAccess", "(Ljava/lang/ThreadGroup;)V"}, {"checkRead", "(Ljava/lang/String;)V"},
			{"checkRead", "(Ljava/io/FileDescriptor;)V"}, {"checkRead", "(Ljava/lang/String;Ljava/lang/Object;)V"},
			{"checkWrite", "(Ljava/lang/String;)V"}, {"checkWrite", "(Ljava/io/FileDescriptor;)V"},
			{"checkDelete", "(Ljava/lang/String;)V"}, {"checkExec", "(Ljava/lang/String;)V"},
			{"checkLink", "(Ljava/lang/String;)V"}, {"checkConnect", "(Ljava/lang/String;I)V"},
			{"checkConnect", "(Ljava/lang/String;ILjava/lang/Object;)V"}, {"checkListen", "(I)V"},
			{"checkAccept", "(Ljava/lang/String;I)V"}, {"checkMulticast", "(Ljava/net/InetAddress;)V"},
			{"checkMulticast", "(Ljava/net/InetAddress;B)V"}, {"checkSetFactory", "()V"},
			{"checkPrintJobAccess", "()V"}, {"checkCreateClassLoader", "()V"},
			{"checkPackageAccess", "(Ljava/lang/String;)V"}, {"checkPackageDefinition", "(Ljava/lang/String;)V"},
			{"checkPropertyAccess", "(Ljava/lang/String;)V"}, {"checkSecurityAccess", "(Ljava/lang/String;)V"},
			{"evaluateChallenge", "([B)[B"}, {"evaluateResponse", "([B)[B"},
			{"hasInitialResponse", "()Z"}, {"isComplete", "()Z"}, {"getMechanismName", "()Ljava/lang/String;"},
			{"getAuthorizationID", "()Ljava/lang/String;"}, {"getNegotiatedProperty", "(Ljava/lang/String;)Ljava/lang/Object;"},
			{"unwrap", "([BII)[B"}, {"wrap", "([BII)[B"}, {"dispose", "()V"},
			{"getMechanismNames", "(Ljava/util/Map;)[Ljava/lang/String;"},
			{"createSaslClient", "([Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/util/Map;Ljavax/security/auth/callback/CallbackHandler;)Ljavax/security/sasl/SaslClient;"},
			{"createSaslServer", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/util/Map;Ljavax/security/auth/callback/CallbackHandler;)Ljavax/security/sasl/SaslServer;"},
			{"refresh", "()V"}, {"getParameters", "()Ljava/security/Policy$Parameters;"},
		} {
			addImpls(sig[0], sig[1])
		}
		if strings.HasPrefix(sym, "jc_login_") || strings.HasPrefix(sym, "jc_jaas_") {
			for _, n := range w.Order {
				ci := w.Classes[n]
				if ci.CF == nil {
					continue
				}
				if w.isSecuritySubtype(n) || w.classImplements(ci, "javax/security/auth/spi/LoginModule") ||
					w.classExtendsName(ci, "javax/security/auth/login/Configuration") {
					if mi, ok := ci.Methods["<init>()V"]; ok && !mi.Static && !mi.Abstract {
						add(mi)
					}
				}
			}
			for _, c := range []string{
				"javax/security/auth/Subject", "javax/security/auth/callback/Callback",
				"javax/security/auth/callback/NameCallback", "javax/security/auth/callback/PasswordCallback",
				"javax/security/auth/callback/TextInputCallback", "javax/security/auth/callback/TextOutputCallback",
				"javax/security/auth/callback/ChoiceCallback", "javax/security/auth/callback/ConfirmationCallback",
				"javax/security/auth/login/AppConfigurationEntry",
				"javax/security/auth/login/AppConfigurationEntry$LoginModuleControlFlag",
				"javax/security/auth/login/Configuration", "javax/security/auth/spi/LoginModule",
				"javax/security/auth/login/LoginContext", "javax/security/auth/login/LoginException",
				"javax/security/auth/login/FailedLoginException",
				"[Ljavax/security/auth/callback/Callback;",
				"[Ljavax/security/auth/login/AppConfigurationEntry;",
			} {
				w.mustClass(c)
			}
		}
		if strings.HasPrefix(sym, "jc_sasl_") {
			for _, c := range []string{
				"javax/security/sasl/Sasl", "javax/security/sasl/SaslClient", "javax/security/sasl/SaslServer",
				"javax/security/sasl/AuthorizeCallback", "javax/security/sasl/SaslException",
				"javax/security/auth/callback/NameCallback", "javax/security/auth/callback/PasswordCallback",
				"javax/security/auth/callback/Callback", "jc/SaslClientImpl", "jc/SaslServerImpl", "jc/SaslFactoryImpl",
				"[Ljavax/security/auth/callback/Callback;", "[B", "[Ljava/lang/String;",
				"java/util/ArrayList", "java/util/HashMap",
			} {
				w.mustClass(c)
			}
		}
		if strings.HasPrefix(sym, "jc_gss_") || strings.HasPrefix(sym, "jc_krb_") {
			for _, c := range []string{
				"org/ietf/jgss/Oid", "org/ietf/jgss/GSSException", "org/ietf/jgss/GSSName",
				"org/ietf/jgss/GSSContext", "org/ietf/jgss/GSSCredential", "org/ietf/jgss/GSSManager",
				"org/ietf/jgss/MessageProp", "org/ietf/jgss/ChannelBinding",
				"jc/GssNameImpl", "jc/GssContextImpl", "jc/GssCredentialImpl",
				"javax/security/auth/kerberos/KerberosPrincipal", "java/security/Principal",
				"javax/security/auth/kerberos/KerberosKey", "javax/security/auth/kerberos/KerberosTicket",
				"javax/security/auth/kerberos/KeyTab", "javax/crypto/SecretKey", "javax/crypto/spec/SecretKeySpec", "java/util/Date",
				"java/net/InetAddress", "java/util/HashSet", "jc/EntryEnum",
				"com/sun/security/jgss/GSSUtil", "com/sun/security/jgss/ExtendedGSSContext",
				"com/sun/security/jgss/ExtendedGSSCredential", "com/sun/security/jgss/InquireType",
				"com/sun/security/jgss/AuthorizationDataEntry", "com/sun/security/jgss/InquireSecContextPermission",
				"java/io/InputStream", "java/io/OutputStream",
			} {
				w.mustClass(c)
			}
		}
		if strings.HasPrefix(sym, "jc_security_") || strings.HasPrefix(sym, "jc_access_") ||
			strings.HasPrefix(sym, "jc_policy_") || strings.HasPrefix(sym, "jc_permission") ||
			strings.HasPrefix(sym, "jc_permcoll_") || strings.HasPrefix(sym, "jc_permissions_") ||
			strings.HasPrefix(sym, "jc_domain_") || strings.HasPrefix(sym, "jc_sm_") ||
			strings.HasPrefix(sym, "jc_system_setSecurityManager") ||
			strings.HasPrefix(sym, "jc_system_getSecurityManager") {
			for _, c := range []string{
				"java/lang/SecurityManager", "java/security/AccessController", "java/security/AccessControlContext",
				"java/security/AccessControlException", "java/security/AccessControlException",
				"java/security/Policy", "java/security/ProtectionDomain", "java/security/CodeSource",
				"java/security/Permission", "java/security/PermissionCollection", "java/security/Permissions",
				"java/security/AllPermission", "java/security/BasicPermission", "java/lang/RuntimePermission",
				"java/security/SecurityPermission", "java/security/PrivilegedActionException",
				"java/security/PrivilegedAction", "java/security/PrivilegedExceptionAction",
				"javax/security/auth/Subject", "javax/security/auth/login/LoginContext",
				"javax/security/auth/login/Configuration", "javax/security/auth/login/AppConfigurationEntry",
				"javax/security/auth/login/AppConfigurationEntry$LoginModuleControlFlag",
				"javax/security/auth/spi/LoginModule", "javax/security/auth/callback/CallbackHandler",
				"javax/security/auth/callback/Callback", "javax/security/auth/callback/NameCallback",
				"javax/security/auth/callback/PasswordCallback", "java/io/FilePermission",
				"java/util/PropertyPermission", "java/net/SocketPermission", "java/util/ArrayList",
				"java/util/HashSet", "java/util/HashMap", "jc/EntryEnum", "javax/crypto/SecretKey",
			} {
				w.mustClass(c)
			}
		}
	}

	hookFormatterIntrinsic := func(sym string) {
		if !strings.HasPrefix(sym, "jc_fmt") && !strings.HasPrefix(sym, "jc_jfmt") {
			return
		}
		w.mustClass("java/util/Formatter")
		w.mustClass("java/util/Formattable")
		w.mustClass("java/lang/Appendable")
		addImpls("formatTo", "(Ljava/util/Formatter;III)V")
		addImpls("append", "(Ljava/lang/CharSequence;)Ljava/lang/Appendable;")
		addImpls("append", "(Ljava/lang/CharSequence;II)Ljava/lang/Appendable;")
		addImpls("append", "(C)Ljava/lang/Appendable;")
		addImpls("toString", "()Ljava/lang/String;")
	}

	markConstantPlan := func(plan *constantBootstrapPlan) {
		switch plan.Kind {
		case "primitiveClass":
			w.mustClass(plan.PrimClass)
		case "enumConstant", "getStaticFinal":
			if plan.Owner != "" {
				if ci := w.mustClass(plan.Owner); ci != nil && ci.CF != nil {
					addInit(ci)
				}
			}
		case "fieldVarHandle", "staticFieldVarHandle", "arrayVarHandle":
			if plan.ClassA != "" {
				w.mustClass(plan.ClassA)
			}
			if plan.ClassB != "" {
				w.mustClass(plan.ClassB)
			}
			for _, c := range []string{"java/lang/invoke/VarHandle", "java/lang/Boolean",
				"java/lang/Byte", "java/lang/Character", "java/lang/Short",
				"java/lang/Integer", "java/lang/Long", "java/lang/Float", "java/lang/Double"} {
				w.mustClass(c)
			}
			if plan.Kind == "fieldVarHandle" || plan.Kind == "staticFieldVarHandle" {
				w.StrID(plan.Site.Name)
			}
		case "invoke":
			owner, name, desc := plan.HandleOwn, plan.HandleName, plan.HandleDesc
			if plan.HandleKind == 8 {
				owner = plan.HandleOwn
				name = "<init>"
				desc = ctorDescOf(plan.HandleDesc)
			}
			planOp := byte(classfile.OpInvokevirtual)
			if plan.HandleKind == 9 {
				planOp = classfile.OpInvokeinterface
			}
			if intr := w.intrinsicFor(owner, name, desc); intr != nil {
				for _, req := range intr.Requires {
					w.mustClass(req)
				}
				hookCollectionIntrinsic(intr.Sym)
				hookManagementIntrinsic(intr.Sym)
				hookUnsafeIntrinsic(intr.Sym)
				hookXmlIntrinsic(intr.Sym)
				hookClassLoaderIntrinsic(intr.Sym)
				hookLoggingIntrinsic(intr.Sym)
				hookPrefsIntrinsic(intr.Sym)
				hookJdbcIntrinsic(intr.Sym)
				hookSecurityIntrinsic(intr.Sym)
				hookSslIntrinsic(intr.Sym)
				hookBeansIntrinsic(intr.Sym)
				hookInstrumentIntrinsic(intr.Sym)
				hookToolIntrinsic(intr.Sym)
				hookFormatterIntrinsic(intr.Sym)
				hookPlatformIntrinsic(intr.Sym)
				hookSwtIntrinsic(intr.Sym)
				hookJavafxIntrinsic(intr.Sym)
				hookJndiIntrinsic(intr.Sym)
				hookRmiIntrinsic(intr.Sym)
				hookHttpServerIntrinsic(intr.Sym)
				hookScriptingIntrinsic(intr.Sym)
				if strings.HasPrefix(intr.Sym, "jc_reflect_") ||
					strings.HasPrefix(intr.Sym, "jc_class_getAnnotation") ||
					strings.HasPrefix(intr.Sym, "jc_class_getAnnotated") ||
					strings.HasPrefix(intr.Sym, "jc_member_getAnnotation") ||
					strings.HasPrefix(intr.Sym, "jc_member_getAnnotated") ||
					strings.HasPrefix(intr.Sym, "jc_annotated_") {
					w.reflection = true
				}
				if strings.HasPrefix(intr.Sym, "jc_ser_") {
					w.serialization = true
					if intr.Sym == "jc_ser_read_set_filter" || intr.Sym == "jc_ser_filter_set_global" {
						addImpls("checkInput", "(Ljava/io/ObjectInputFilter$FilterInfo;)Ljava/io/ObjectInputFilter$Status;")
					}
				}
				if isMethodHandleIntrinsic(intr.Sym) {
					w.reflection = true
				}
				if strings.HasPrefix(intr.Sym, "jc_rb_") {
					w.needsResources = true
					w.reflection = true
				}
				switch intr.Sym {
				case "jc_thread_start":
					addImpls("run", "()V")
					addImpls("uncaughtException", "(Ljava/lang/Thread;Ljava/lang/Throwable;)V")
					w.mustClass("java/lang/Thread")
					w.mustClass("java/lang/Runnable")
					w.mustClass("java/lang/Thread$UncaughtExceptionHandler")
				case "jc_runtime_addShutdownHook":
					addImpls("run", "()V")
					w.mustClass("java/lang/Thread")
					w.mustClass("java/lang/Runnable")
				case "jc_thread_setUncaughtExceptionHandler", "jc_thread_setDefaultUncaughtExceptionHandler",
					"jc_threadgroup_uncaughtException":
					addImpls("uncaughtException", "(Ljava/lang/Thread;Ljava/lang/Throwable;)V")
					w.mustClass("java/lang/Thread$UncaughtExceptionHandler")
					w.mustClass("java/lang/Thread")
				case "jc_print_stack_trace", "jc_throwable_getStackTrace",
					"jc_throwable_fillInStackTrace":
					w.Traces = true
					w.mustClass("[Ljava/lang/StackTraceElement;")
				}
				if stringifyIntrinsics[intr.Sym] {
					addImpls("toString", "()Ljava/lang/String;")
				}
				if !w.intrinsicNeedsDynamic(planOp, owner, name, desc) {
					return
				}
			}
			if plan.HandleKind == 5 || plan.HandleKind == 9 {
				addImpls(name, desc)
			}
			if callee, err := w.lookupMethod(owner, name, desc); err == nil {
				add(callee)
				if plan.HandleKind == 6 || plan.HandleKind == 7 || plan.HandleKind == 8 {
					addInit(callee.Owner)
				}
			} else if ci := w.mustClass(owner); ci != nil && plan.HandleKind == 8 {
				addInit(ci)
			}
		}
	}

	if len(w.annoEnumClasses) > 0 && !w.Reduced {
		for _, en := range w.annoEnumClasses {
			addInit(en)
		}
	}
	add(entry)
	if entry != nil {
		addInit(entry.Owner)
	}
	for i := range w.Agents {
		agent := &w.Agents[i]
		ci := w.mustClass(agent.Class)
		if ci == nil || ci.CF == nil {
			return fmt.Errorf("javaagent class %s not found", agent.Class)
		}
		w.reflection = true
		for _, c := range instrumentReq {
			w.mustClass(c)
		}
		addInit(ci)
		if mi, ok := ci.Methods["premain(Ljava/lang/String;Ljava/lang/instrument/Instrumentation;)V"]; ok &&
			mi.Static && mi.M != nil && mi.M.Code != nil {
			agent.PremainSym = mi.Sym
			agent.PremainUsesInstrumentation = true
			add(mi)
		} else if mi, ok := ci.Methods["premain(Ljava/lang/String;)V"]; ok &&
			mi.Static && mi.M != nil && mi.M.Code != nil {
			agent.PremainSym = mi.Sym
			agent.PremainUsesInstrumentation = false
			add(mi)
		} else {
			return fmt.Errorf("javaagent %s has no premain method", agent.Class)
		}
		w.StrID(agent.Options)
	}
	if !w.Reduced {
		// Runtime finalization invokes finalize() directly on unreachable
		// instances, so overrides must be present even without a call site.
		for _, name := range w.Order {
			ci := w.Classes[name]
			if ci.CF == nil {
				continue
			}
			if mi, ok := ci.Methods["finalize()V"]; ok && !mi.Static && !mi.Abstract &&
				mi.M != nil && mi.M.AccessFlags&classfile.AccPrivate == 0 {
				add(mi)
			}
			// Throwable constructors dispatch fillInStackTrace virtually.
			if mi, ok := ci.Methods["fillInStackTrace()Ljava/lang/Throwable;"]; ok &&
				!mi.Static && !mi.Abstract && mi.M != nil &&
				mi.M.AccessFlags&classfile.AccPrivate == 0 {
				add(mi)
			}
			// Runtime stream/reader/writer close helpers dispatch close() virtually.
			if mi, ok := ci.Methods["close()V"]; ok && !mi.Static && !mi.Abstract &&
				mi.M != nil && mi.M.AccessFlags&classfile.AccPrivate == 0 {
				add(mi)
			}
			// InheritableThreadLocal inheritance dispatches childValue virtually.
			if mi, ok := ci.Methods["childValue(Ljava/lang/Object;)Ljava/lang/Object;"]; ok &&
				!mi.Static && !mi.Abstract && mi.M != nil &&
				mi.M.AccessFlags&classfile.AccPrivate == 0 {
				add(mi)
			}
			// StructuredTaskScope subclasses receive handleComplete callbacks.
			if mi, ok := ci.Methods["handleComplete(Ljava/util/concurrent/StructuredTaskScope$Subtask;)V"]; ok &&
				!mi.Static && !mi.Abstract && mi.M != nil &&
				mi.M.AccessFlags&classfile.AccPrivate == 0 {
				add(mi)
			}
		}
		// Runtime callback hooks (Authenticator, CookieHandler/CookieStore/
		// CookiePolicy, ProxySelector) dispatch through internal interfaces.
		for _, sig := range []string{
			"getPasswordAuthentication()Ljava/net/PasswordAuthentication;",
			"get(Ljava/net/URI;Ljava/util/Map;)Ljava/util/Map;",
			"put(Ljava/net/URI;Ljava/util/Map;)V",
			"select(Ljava/net/URI;)Ljava/util/List;",
			"connectFailed(Ljava/net/URI;Ljava/net/SocketAddress;Ljava/io/IOException;)V",
			"shouldAccept(Ljava/net/URI;Ljava/net/HttpCookie;)Z",
			"add(Ljava/net/URI;Ljava/net/HttpCookie;)V",
			"get(Ljava/net/URI;)Ljava/util/List;",
			"getCookies()Ljava/util/List;",
			"remove(Ljava/net/URI;Ljava/net/HttpCookie;)Z",
			"removeAll()V",
		} {
			for _, name := range w.Order {
				ci := w.Classes[name]
				if ci.CF == nil || ci.Methods == nil {
					continue
				}
				if mi, ok := ci.Methods[sig]; ok && !mi.Static && !mi.Abstract {
					add(mi)
				}
			}
		}
	}
	for _, pm := range w.ProxyMethods {
		w.Reached[pm.sym] = true
	}
	if w.proxyUsed && !w.Reduced {
		// InvocationHandler.invokeDefault can execute any interface default
		// method body even when there is no direct call site.
		for _, name := range w.Order {
			ci := w.Classes[name]
			if ci == nil || !ci.IsIface || ci.CF == nil {
				continue
			}
			for _, m := range ci.CF.Methods {
				if m.Name == "<clinit>" || m.Name == "<init>" || m.Code == nil {
					continue
				}
				if m.AccessFlags&(classfile.AccStatic|classfile.AccAbstract|classfile.AccPrivate) != 0 {
					continue
				}
				if mi := ci.Methods[m.Name+m.Descriptor]; mi != nil {
					add(mi)
				}
			}
		}
	}
	if w.CmpMethod != nil {
		w.Reached[w.CmpMethod.Sym] = true
	}
	if ci := w.Classes["jc/FunctionIdentity"]; ci != nil {
		if mi := ci.Methods["apply(Ljava/lang/Object;)Ljava/lang/Object;"]; mi != nil {
			w.Reached[mi.Sym] = true
		}
	}
	for _, spec := range java21HelperSpecs {
		if ci := w.Classes[spec.name]; ci != nil {
			if mi := ci.Methods[spec.method+spec.desc]; mi != nil {
				w.Reached[mi.Sym] = true
			}
		}
	}
	for _, ai := range w.annoClasses {
		for _, mi := range ai.Method {
			w.Reached[mi.Sym] = true
		}
	}

	hookedIntrinsic := map[string]bool{}
	drain := func() error {
		for len(queue) > 0 {
			mi := queue[0]
			queue = queue[1:]
			cur = mi.Owner.Name + "." + mi.Name + mi.Desc

			// Virtual dispatch may reach any override in a loaded subclass.
			if !mi.Static && mi.Name != "<init>" && mi.Name != "<clinit>" {
				for _, om := range w.methodsByKey(mi.Key()) {
					if om == mi {
						continue
					}
					if om.Owner == mi.Owner || w.assignableName(om.Owner.Name, mi.Owner.Name) {
						add(om)
					}
				}
			}
			if mi.M == nil || mi.M.Code == nil {
				continue
			}

			ins, err := classfile.Decode(mi.M.Code.Bytes)
			if err != nil {
				return fmt.Errorf("%s.%s: %w", mi.Owner.Name, mi.Name, err)
			}
			for _, in := range ins {
				switch in.Op {
				case classfile.OpInvokevirtual, classfile.OpInvokespecial, classfile.OpInvokestatic, classfile.OpInvokeinterface:
					owner, name, desc := mi.Owner.CF.Pool.Member(in.Idx)
					if owner == "" {
						continue
					}
					if intr := w.intrinsicFor(owner, name, desc); intr != nil {
						if !hookedIntrinsic[intr.Sym] {
							hookedIntrinsic[intr.Sym] = true
							hookCollectionIntrinsic(intr.Sym)
							hookManagementIntrinsic(intr.Sym)
							hookAwtIntrinsic(intr.Sym)
							hookPsIntrinsic(intr.Sym)
							hookPlatformIntrinsic(intr.Sym)
							hookUnsafeIntrinsic(intr.Sym)
							hookXmlIntrinsic(intr.Sym)
							hookClassLoaderIntrinsic(intr.Sym)
							if intr.Sym == "jc_enum_valueOf" || intr.Sym == "jc_class_getEnumConstants" {
								needEnumInit = true
							}
							hookLoggingIntrinsic(intr.Sym)
							hookPrefsIntrinsic(intr.Sym)
							hookJdbcIntrinsic(intr.Sym)
							hookSecurityIntrinsic(intr.Sym)
							hookSslIntrinsic(intr.Sym)
							hookBeansIntrinsic(intr.Sym)
							hookInstrumentIntrinsic(intr.Sym)
							hookToolIntrinsic(intr.Sym)
							hookFormatterIntrinsic(intr.Sym)
							hookPlatformIntrinsic(intr.Sym)
							hookSwtIntrinsic(intr.Sym)
							hookJavafxIntrinsic(intr.Sym)
							hookJndiIntrinsic(intr.Sym)
							hookRmiIntrinsic(intr.Sym)
							hookHttpServerIntrinsic(intr.Sym)
							hookScriptingIntrinsic(intr.Sym)
							if strings.HasPrefix(intr.Sym, "jc_reflect_") {
								w.reflection = true
							}
							if intr.Sym == "jc_system_loadLibrary" || intr.Sym == "jc_system_load" ||
								intr.Sym == "jc_runtime_loadLibrary" || intr.Sym == "jc_runtime_load" {
								w.needsJNI = true
								w.reflection = true
								w.needsResources = true
							}
							if strings.HasPrefix(intr.Sym, "jc_ser_") {
								w.serialization = true
								if intr.Sym == "jc_ser_read_set_filter" || intr.Sym == "jc_ser_filter_set_global" {
									addImpls("checkInput", "(Ljava/io/ObjectInputFilter$FilterInfo;)Ljava/io/ObjectInputFilter$Status;")
								}
							}
						}
						if isMethodHandleIntrinsic(intr.Sym) {
							w.reflection = true
						}
						if strings.HasPrefix(intr.Sym, "jc_resource") ||
							strings.HasPrefix(intr.Sym, "jc_class_resource") ||
							strings.HasPrefix(intr.Sym, "jc_classloader") ||
							strings.HasPrefix(intr.Sym, "jc_props") ||
							strings.HasPrefix(intr.Sym, "jc_service") ||
							strings.HasPrefix(intr.Sym, "jc_charset") ||
							strings.Contains(intr.Sym, "charset") ||
							strings.HasPrefix(intr.Sym, "jc_rb_") {
							w.needsResources = true
							if strings.HasPrefix(intr.Sym, "jc_charset") ||
								strings.HasPrefix(intr.Sym, "jc_str_getbytes_charset") ||
								strings.HasPrefix(intr.Sym, "jc_str_init_bytes_charset") ||
								strings.HasPrefix(intr.Sym, "jc_str_init_bytes_range_name") ||
								strings.HasPrefix(intr.Sym, "jc_reader_wrap_stream_name") ||
								strings.HasPrefix(intr.Sym, "jc_writer_stream_init_name") {
								addImpls("charsets", "()Ljava/util/Iterator;")
								addImpls("charsetForName", "(Ljava/lang/String;)Ljava/nio/charset/Charset;")
								addImpls("newEncoder", "()Ljava/nio/charset/CharsetEncoder;")
								addImpls("newDecoder", "()Ljava/nio/charset/CharsetDecoder;")
								addImpls("contains", "(Ljava/nio/charset/Charset;)Z")
								addImpls("hasNext", "()Z")
								addImpls("next", "()Ljava/lang/Object;")
								addImpls("encodeLoop", "(Ljava/nio/CharBuffer;Ljava/nio/ByteBuffer;)Ljava/nio/charset/CoderResult;")
								addImpls("decodeLoop", "(Ljava/nio/ByteBuffer;Ljava/nio/CharBuffer;)Ljava/nio/charset/CoderResult;")
								for _, res := range w.Resources {
									if res.Name == "META-INF/services/java.nio.charset.spi.CharsetProvider" {
										w.reflection = true
										break
									}
								}
							}
						}
						if strings.HasPrefix(intr.Sym, "jc_rb_") {
							// ResourceBundle instantiates bundles and invokes
							// getContents/handleGetObject/Control hooks through
							// the reflection table.
							w.reflection = true
						}
						if intr.Sym == "jc_exec_submit" {
							addImpls("call", "()Ljava/lang/Object;")
							w.mustClass("java/util/concurrent/Callable")
						}
						if intr.Sym == "jc_scope_fork" {
							addImpls("call", "()Ljava/lang/Object;")
							w.mustClass("java/util/concurrent/Callable")
						}
						if intr.Sym == "jc_sv_carrier_run" || intr.Sym == "jc_sv_runWhere" {
							addImpls("run", "()V")
							w.mustClass("java/lang/Runnable")
						}
						if intr.Sym == "jc_sv_carrier_call" || intr.Sym == "jc_sv_callWhere" {
							addImpls("call", "()Ljava/lang/Object;")
							w.mustClass("java/util/concurrent/Callable")
						}
						if intr.Sym == "jc_sv_carrier_getSupplier" || intr.Sym == "jc_sv_getWhere" ||
							intr.Sym == "jc_sv_orElseThrow" {
							addImpls("get", "()Ljava/lang/Object;")
							w.mustClass("java/util/function/Supplier")
						}
						if intr.Sym == "jc_scope_throwIfFailedFn" || intr.Sym == "jc_scope_resultFn" {
							addImpls("apply", "(Ljava/lang/Object;)Ljava/lang/Object;")
							w.mustClass("java/util/function/Function")
						}
						if intr.Sym == "jc_threadfactory_newThread" || intr.Sym == "jc_builder_factory" ||
							intr.Sym == "jc_scope_init" || intr.Sym == "jc_exec_new_thread_per_task" {
							addImpls("newThread", "(Ljava/lang/Runnable;)Ljava/lang/Thread;")
							w.mustClass("java/util/concurrent/ThreadFactory")
						}
						if intr.Sym == "jc_builder_start" || intr.Sym == "jc_builder_unstarted" ||
							intr.Sym == "jc_thread_startVirtualThread" {
							addImpls("run", "()V")
							addImpls("uncaughtException", "(Ljava/lang/Thread;Ljava/lang/Throwable;)V")
							w.mustClass("java/lang/Runnable")
							w.mustClass("java/lang/Thread$UncaughtExceptionHandler")
						}
						if intr.Sym == "jc_os_write_arr" {
							addImpls("write", "(I)V")
						}
						if intr.Sym == "jc_sequence_in_init_enum" {
							addImpls("hasMoreElements", "()Z")
							addImpls("nextElement", "()Ljava/lang/Object;")
							w.mustClass("java/util/Enumeration")
						}
						if intr.Sym == "jc_exec_execute" || intr.Sym == "jc_exec_submit_runnable" ||
							intr.Sym == "jc_exec_submit_runnable_result" {
							addImpls("run", "()V")
							w.mustClass("java/lang/Runnable")
						}
						if intr.Sym == "jc_exec_execute" {
							addImpls("execute", "(Ljava/lang/Runnable;)V")
							w.mustClass("java/util/concurrent/Executor")
						}
						if intr.Sym == "jc_sched_schedule_callable" {
							addImpls("call", "()Ljava/lang/Object;")
							w.mustClass("java/util/concurrent/Callable")
						}
						if intr.Sym == "jc_sched_schedule_runnable" ||
							intr.Sym == "jc_sched_schedule_at_fixed_rate" ||
							intr.Sym == "jc_sched_schedule_with_fixed_delay" {
							addImpls("run", "()V")
							w.mustClass("java/lang/Runnable")
						}
						if intr.Sym == "jc_ecs_submit_callable" {
							addImpls("call", "()Ljava/lang/Object;")
							w.mustClass("java/util/concurrent/Callable")
						}
						if intr.Sym == "jc_ecs_submit_runnable_result" {
							addImpls("run", "()V")
							w.mustClass("java/lang/Runnable")
						}
						if strings.HasPrefix(intr.Sym, "jc_delay_") {
							addImpls("compareTo", "(Ljava/lang/Object;)I")
							addImpls("getDelay", "(Ljava/util/concurrent/TimeUnit;)J")
							w.mustClass("java/util/concurrent/Delayed")
							w.mustClass("java/lang/Comparable")
							w.mustClass("java/util/concurrent/TimeUnit")
						}
						if strings.HasPrefix(intr.Sym, "jc_skipmap_") || strings.HasPrefix(intr.Sym, "jc_skipset_") {
							addImpls("compareTo", "(Ljava/lang/Object;)I")
							addImpls("compare", "(Ljava/lang/Object;Ljava/lang/Object;)I")
							w.mustClass("java/lang/Comparable")
							w.mustClass("java/util/Comparator")
							if intr.Sym == "jc_skipmap_forEach" {
								addImpls("accept", "(Ljava/lang/Object;Ljava/lang/Object;)V")
								w.mustClass("java/util/function/BiConsumer")
							}
							if intr.Sym == "jc_skipmap_replaceAll" ||
								intr.Sym == "jc_skipmap_computeIfPresent" ||
								intr.Sym == "jc_skipmap_compute" ||
								intr.Sym == "jc_skipmap_merge" {
								addImpls("apply", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;")
								w.mustClass("java/util/function/BiFunction")
							}
							if intr.Sym == "jc_skipmap_computeIfAbsent" {
								addImpls("apply", "(Ljava/lang/Object;)Ljava/lang/Object;")
								w.mustClass("java/util/function/Function")
							}
						}
						if strings.HasPrefix(intr.Sym, "jc_class_getAnnotation") ||
							strings.HasPrefix(intr.Sym, "jc_class_isAnnotationPresent") ||
							strings.HasPrefix(intr.Sym, "jc_class_getAnnotations") ||
							strings.HasPrefix(intr.Sym, "jc_member_getAnnotation") ||
							strings.HasPrefix(intr.Sym, "jc_member_isAnnotationPresent") ||
							strings.HasPrefix(intr.Sym, "jc_member_getAnnotations") ||
							strings.HasPrefix(intr.Sym, "jc_class_getAnnotated") ||
							strings.HasPrefix(intr.Sym, "jc_member_getAnnotated") ||
							strings.HasPrefix(intr.Sym, "jc_annotated_") ||
							strings.HasPrefix(intr.Sym, "jc_type_") ||
							strings.HasPrefix(intr.Sym, "jc_parameterized_") ||
							strings.HasPrefix(intr.Sym, "jc_wildcard_") ||
							strings.HasPrefix(intr.Sym, "jc_generic_array_") ||
							strings.HasPrefix(intr.Sym, "jc_typevar_") {
							w.reflection = true
						}
						if intr.Sym == "jc_proxy_new_instance" || intr.Sym == "jc_proxy_new" ||
							intr.Sym == "jc_proxy_get_proxy_class" || intr.Sym == "jc_proxy_invoke_default" {
							addImpls("invoke", "(Ljava/lang/Object;Ljava/lang/reflect/Method;[Ljava/lang/Object;)Ljava/lang/Object;")
							w.mustClass("java/lang/reflect/InvocationHandler")
							w.mustClass("java/lang/reflect/Method")
							w.mustClass("java/lang/reflect/Proxy")
						}
						if strings.HasPrefix(intr.Sym, "jc_service_load") {
							w.reflection = true
							w.mustClass("java/util/ServiceLoader")
						}
						for _, req := range intr.Requires {
							w.mustClass(req)
						}
						// Thread.start dispatches to every reachable run() override.
						if strings.HasPrefix(intr.Sym, "jc_reflect_member_param") ||
							intr.Sym == "jc_class_isPrimitive" || intr.Sym == "jc_class_getComponentType" ||
							intr.Sym == "jc_array_newInstance" || intr.Sym == "jc_array_newInstance_dims" {
							for _, prim := range []string{"int", "long", "short", "byte", "char",
								"boolean", "float", "double", "void"} {
								w.mustClass(prim)
							}
							w.mustClass("[Ljava/lang/Class;")
							for _, arr := range []string{"[I", "[J", "[S", "[B", "[C", "[Z", "[F", "[D",
								"[Ljava/lang/Object;", "[Ljava/lang/String;"} {
								w.mustClass(arr)
							}
						}
						if intr.Sym == "jc_files_find" || intr.Sym == "jc_files_find_opts" {
							addImpls("test", "(Ljava/lang/Object;Ljava/lang/Object;)Z")
							w.mustClass("java/util/function/BiPredicate")
							w.mustClass("java/nio/file/attribute/BasicFileAttributes")
						}
						if intr.Sym == "jc_files_walkFileTree" {
							addImpls("visitFile", "(Ljava/nio/file/Path;Ljava/nio/file/attribute/BasicFileAttributes;)Ljava/nio/file/FileVisitResult;")
							addImpls("preVisitDirectory", "(Ljava/nio/file/Path;Ljava/nio/file/attribute/BasicFileAttributes;)Ljava/nio/file/FileVisitResult;")
							addImpls("postVisitDirectory", "(Ljava/nio/file/Path;Ljava/io/IOException;)Ljava/nio/file/FileVisitResult;")
							addImpls("visitFileFailed", "(Ljava/nio/file/Path;Ljava/io/IOException;)Ljava/nio/file/FileVisitResult;")
							for _, c := range []string{"java/nio/file/FileVisitor", "java/nio/file/SimpleFileVisitor",
								"java/nio/file/FileVisitResult", "java/nio/file/attribute/BasicFileAttributes",
								"java/io/IOException", "java/io/FileNotFoundException"} {
								w.mustClass(c)
							}
						}
						if intr.Sym == "jc_print_stack_trace" || intr.Sym == "jc_throwable_getStackTrace" ||
							intr.Sym == "jc_throwable_fillInStackTrace" {
							w.Traces = true
							w.mustClass("[Ljava/lang/StackTraceElement;")
						}
						if intr.Sym == "jc_thread_start" {
							addImpls("run", "()V")
							addImpls("uncaughtException", "(Ljava/lang/Thread;Ljava/lang/Throwable;)V")
							w.mustClass("java/lang/Thread")
							w.mustClass("java/lang/Runnable")
							w.mustClass("java/lang/Thread$UncaughtExceptionHandler")
						}
						if intr.Sym == "jc_thread_setUncaughtExceptionHandler" ||
							intr.Sym == "jc_thread_setDefaultUncaughtExceptionHandler" ||
							intr.Sym == "jc_threadgroup_uncaughtException" {
							addImpls("uncaughtException", "(Ljava/lang/Thread;Ljava/lang/Throwable;)V")
							w.mustClass("java/lang/Thread$UncaughtExceptionHandler")
							w.mustClass("java/lang/Thread")
						}
						if intr.Sym == "jc_runtime_addShutdownHook" {
							addImpls("run", "()V")
							w.mustClass("java/lang/Thread")
							w.mustClass("java/lang/Runnable")
						}
						// Sorting calls Comparable.compareTo dynamically.
						if intr.Sym == "jc_arrays_sort_obj_cmp" || intr.Sym == "jc_arrays_sort_obj_cmp_all" {
							addImpls("compare", "(Ljava/lang/Object;Ljava/lang/Object;)I")
							w.mustClass("java/util/Comparator")
						}
						if intr.Sym == "jc_arrays_sort_obj" || intr.Sym == "jc_arrays_sort_obj_all" ||
							intr.Sym == "jc_collections_sort" {
							addImpls("compareTo", "(Ljava/lang/Object;)I")
							w.mustClass("java/lang/Comparable")
						}
						if intr.Sym == "jc_collections_min" || intr.Sym == "jc_collections_max" {
							addImpls("compareTo", "(Ljava/lang/Object;)I")
							w.mustClass("java/lang/Comparable")
						}
						if intr.Sym == "jc_collections_min_cmp" || intr.Sym == "jc_collections_max_cmp" {
							addImpls("compare", "(Ljava/lang/Object;Ljava/lang/Object;)I")
							w.mustClass("java/util/Comparator")
						}
						if intr.Sym == "jc_collections_sort_cmp" {
							addImpls("compare", "(Ljava/lang/Object;Ljava/lang/Object;)I")
							w.mustClass("java/util/Comparator")
						}
						if intr.Sym == "jc_optional_ifPresent" {
							addImpls("accept", "(Ljava/lang/Object;)V")
							w.mustClass("java/util/function/Consumer")
						}
						if intr.Sym == "jc_optional_orElseGet" {
							addImpls("get", "()Ljava/lang/Object;")
							w.mustClass("java/util/function/Supplier")
						}
						if intr.Sym == "jc_tree_init_cmp" || intr.Sym == "jc_tree_init_sorted" || intr.Sym == "jc_treeset_init_cmp" {
							addImpls("compare", "(Ljava/lang/Object;Ljava/lang/Object;)I")
							w.mustClass("java/util/Comparator")
						}
						switch intr.Sym {
						case "jc_tree_put", "jc_tree_get", "jc_tree_contains", "jc_tree_remove",
							"jc_tree_init_map",
							"jc_treeset_add", "jc_treeset_remove", "jc_treeset_contains":
							addImpls("compareTo", "(Ljava/lang/Object;)I")
							w.mustClass("java/lang/Comparable")
						}
						switch intr.Sym {
						case "jc_comparator_natural", "jc_comparator_reverse", "jc_tree_comparator", "jc_skipmap_comparator":
							w.mustClass("java/util/Collections$ReverseComparator")
							w.mustClass("java/util/Collections$NaturalComparator")
						case "jc_stream_reduce", "jc_stream_reduce_opt":
							addImpls("apply", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;")
							w.mustClass("java/util/function/BinaryOperator")
						case "jc_stream_map", "jc_stream_mapToInt":
							addImpls("apply", "(Ljava/lang/Object;)Ljava/lang/Object;")
							addImpls("applyAsInt", "(Ljava/lang/Object;)I")
							w.mustClass("java/util/function/Function")
							w.mustClass("java/util/function/ToIntFunction")
						case "jc_stream_filter", "jc_stream_anyMatch", "jc_stream_allMatch", "jc_stream_noneMatch":
							addImpls("test", "(Ljava/lang/Object;)Z")
							addImpls("test", "(I)Z")
							w.mustClass("java/util/function/Predicate")
							w.mustClass("java/util/function/IntPredicate")
						case "jc_stream_forEach":
							addImpls("accept", "(Ljava/lang/Object;)V")
							addImpls("accept", "(I)V")
							w.mustClass("java/util/function/Consumer")
							w.mustClass("java/util/function/IntConsumer")
						case "jc_intstream_map":
							addImpls("applyAsInt", "(I)I")
							w.mustClass("java/util/function/IntUnaryOperator")
						case "jc_stream_sorted_cmp", "jc_stream_sorted":
							addImpls("compare", "(Ljava/lang/Object;Ljava/lang/Object;)I")
							addImpls("compareTo", "(Ljava/lang/Object;)I")
							w.mustClass("java/util/Comparator")
							w.mustClass("java/lang/Comparable")
						case "jc_comparator_comparing":
							addImpls("apply", "(Ljava/lang/Object;)Ljava/lang/Object;")
							w.mustClass("java/util/function/Function")
						case "jc_comparator_then_comparing":
							addImpls("apply", "(Ljava/lang/Object;)Ljava/lang/Object;")
							addImpls("compare", "(Ljava/lang/Object;Ljava/lang/Object;)I")
							w.mustClass("java/util/function/Function")
							w.mustClass("java/util/Comparator")
						case "jc_comparator_comparing_int":
							addImpls("applyAsInt", "(Ljava/lang/Object;)I")
							w.mustClass("java/util/function/ToIntFunction")
						case "jc_comparator_then_comparing_int":
							addImpls("applyAsInt", "(Ljava/lang/Object;)I")
							addImpls("compare", "(Ljava/lang/Object;Ljava/lang/Object;)I")
							w.mustClass("java/util/function/ToIntFunction")
							w.mustClass("java/util/Comparator")
						case "jc_comparator_comparing_cmp":
							addImpls("apply", "(Ljava/lang/Object;)Ljava/lang/Object;")
							addImpls("compare", "(Ljava/lang/Object;Ljava/lang/Object;)I")
							w.mustClass("java/util/function/Function")
							w.mustClass("java/util/Comparator")
						case "jc_comparator_then_comparing_cmp":
							addImpls("apply", "(Ljava/lang/Object;)Ljava/lang/Object;")
							addImpls("compare", "(Ljava/lang/Object;Ljava/lang/Object;)I")
							w.mustClass("java/util/function/Function")
							w.mustClass("java/util/Comparator")
						case "jc_comparator_then_comparing_comparator", "jc_comparator_reversed_cmp",
							"jc_collections_reverse_order_cmp",
							"jc_comparator_nulls_first", "jc_comparator_nulls_last":
							addImpls("compare", "(Ljava/lang/Object;Ljava/lang/Object;)I")
							w.mustClass("java/util/Comparator")
						case "jc_cf_supply_async":
							addImpls("get", "()Ljava/lang/Object;")
							addImpls("execute", "(Ljava/lang/Runnable;)V")
							w.mustClass("java/util/function/Supplier")
							w.mustClass("java/util/concurrent/Executor")
						case "jc_cf_complete_async":
							addImpls("get", "()Ljava/lang/Object;")
							addImpls("execute", "(Ljava/lang/Runnable;)V")
							w.mustClass("java/util/function/Supplier")
							w.mustClass("java/util/concurrent/Executor")
						case "jc_cf_run_async":
							addImpls("run", "()V")
							addImpls("execute", "(Ljava/lang/Runnable;)V")
							w.mustClass("java/lang/Runnable")
							w.mustClass("java/util/concurrent/Executor")
						case "jc_cf_thenApply", "jc_cf_thenCompose", "jc_cf_exceptionally":
							addImpls("apply", "(Ljava/lang/Object;)Ljava/lang/Object;")
							w.mustClass("java/util/function/Function")
						case "jc_cf_thenApply_async", "jc_cf_thenCompose_async", "jc_cf_exceptionally_async":
							addImpls("apply", "(Ljava/lang/Object;)Ljava/lang/Object;")
							addImpls("execute", "(Ljava/lang/Runnable;)V")
							w.mustClass("java/util/function/Function")
							w.mustClass("java/util/concurrent/Executor")
						case "jc_cf_thenAccept":
							addImpls("accept", "(Ljava/lang/Object;)V")
							w.mustClass("java/util/function/Consumer")
						case "jc_cf_thenAccept_async":
							addImpls("accept", "(Ljava/lang/Object;)V")
							addImpls("execute", "(Ljava/lang/Runnable;)V")
							w.mustClass("java/util/function/Consumer")
							w.mustClass("java/util/concurrent/Executor")
						case "jc_cf_thenRun":
							addImpls("run", "()V")
							w.mustClass("java/lang/Runnable")
						case "jc_cf_thenRun_async":
							addImpls("run", "()V")
							addImpls("execute", "(Ljava/lang/Runnable;)V")
							w.mustClass("java/lang/Runnable")
							w.mustClass("java/util/concurrent/Executor")
						case "jc_cf_handle":
							addImpls("apply", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;")
							w.mustClass("java/util/function/BiFunction")
						case "jc_cf_handle_async":
							addImpls("apply", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;")
							addImpls("execute", "(Ljava/lang/Runnable;)V")
							w.mustClass("java/util/function/BiFunction")
							w.mustClass("java/util/concurrent/Executor")
						case "jc_cf_whenComplete":
							addImpls("accept", "(Ljava/lang/Object;Ljava/lang/Object;)V")
							w.mustClass("java/util/function/BiConsumer")
						case "jc_cf_whenComplete_async":
							addImpls("accept", "(Ljava/lang/Object;Ljava/lang/Object;)V")
							addImpls("execute", "(Ljava/lang/Runnable;)V")
							w.mustClass("java/util/function/BiConsumer")
							w.mustClass("java/util/concurrent/Executor")
						case "jc_cf_thenCombine":
							addImpls("apply", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;")
							w.mustClass("java/util/function/BiFunction")
						case "jc_cf_thenCombine_async":
							addImpls("apply", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;")
							addImpls("execute", "(Ljava/lang/Runnable;)V")
							w.mustClass("java/util/function/BiFunction")
							w.mustClass("java/util/concurrent/Executor")
						case "jc_cf_thenAcceptBoth":
							addImpls("accept", "(Ljava/lang/Object;Ljava/lang/Object;)V")
							w.mustClass("java/util/function/BiConsumer")
						case "jc_cf_thenAcceptBoth_async":
							addImpls("accept", "(Ljava/lang/Object;Ljava/lang/Object;)V")
							addImpls("execute", "(Ljava/lang/Runnable;)V")
							w.mustClass("java/util/function/BiConsumer")
							w.mustClass("java/util/concurrent/Executor")
						case "jc_cf_runAfterBoth":
							addImpls("run", "()V")
							w.mustClass("java/lang/Runnable")
						case "jc_cf_runAfterBoth_async":
							addImpls("run", "()V")
							addImpls("execute", "(Ljava/lang/Runnable;)V")
							w.mustClass("java/lang/Runnable")
							w.mustClass("java/util/concurrent/Executor")
						case "jc_cf_applyToEither":
							addImpls("apply", "(Ljava/lang/Object;)Ljava/lang/Object;")
							w.mustClass("java/util/function/Function")
						case "jc_cf_applyToEither_async":
							addImpls("apply", "(Ljava/lang/Object;)Ljava/lang/Object;")
							addImpls("execute", "(Ljava/lang/Runnable;)V")
							w.mustClass("java/util/function/Function")
							w.mustClass("java/util/concurrent/Executor")
						case "jc_cf_acceptEither":
							addImpls("accept", "(Ljava/lang/Object;)V")
							w.mustClass("java/util/function/Consumer")
						case "jc_cf_acceptEither_async":
							addImpls("accept", "(Ljava/lang/Object;)V")
							addImpls("execute", "(Ljava/lang/Runnable;)V")
							w.mustClass("java/util/function/Consumer")
							w.mustClass("java/util/concurrent/Executor")
						case "jc_cf_runAfterEither":
							addImpls("run", "()V")
							w.mustClass("java/lang/Runnable")
						case "jc_cf_runAfterEither_async":
							addImpls("run", "()V")
							addImpls("execute", "(Ljava/lang/Runnable;)V")
							w.mustClass("java/lang/Runnable")
							w.mustClass("java/util/concurrent/Executor")
						case "jc_cf_delayed_executor":
							addImpls("execute", "(Ljava/lang/Runnable;)V")
							w.mustClass("java/util/concurrent/Executor")
						case "jc_map_computeIfAbsent":
							addImpls("apply", "(Ljava/lang/Object;)Ljava/lang/Object;")
							w.mustClass("java/util/function/Function")
						case "jc_map_computeIfPresent", "jc_map_compute", "jc_map_merge",
							"jc_map_replaceAll", "jc_map_search", "jc_map_search_threshold":
							addImpls("apply", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;")
							w.mustClass("java/util/function/BiFunction")
						case "jc_map_forEach":
							addImpls("accept", "(Ljava/lang/Object;Ljava/lang/Object;)V")
							w.mustClass("java/util/function/BiConsumer")
						case "jc_chm_computeIfAbsent":
							addImpls("apply", "(Ljava/lang/Object;)Ljava/lang/Object;")
							w.mustClass("java/util/function/Function")
						case "jc_chm_computeIfPresent", "jc_chm_compute", "jc_chm_merge":
							addImpls("apply", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;")
							w.mustClass("java/util/function/BiFunction")
						case "jc_aarray_update":
							addImpls("applyAsInt", "(I)I")
							addImpls("applyAsLong", "(J)J")
							addImpls("apply", "(Ljava/lang/Object;)Ljava/lang/Object;")
							w.mustClass("java/util/function/IntUnaryOperator")
							w.mustClass("java/util/function/LongUnaryOperator")
							w.mustClass("java/util/function/UnaryOperator")
						case "jc_aarray_accumulate":
							addImpls("applyAsInt", "(II)I")
							addImpls("applyAsLong", "(JJ)J")
							addImpls("apply", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;")
							w.mustClass("java/util/function/IntBinaryOperator")
							w.mustClass("java/util/function/LongBinaryOperator")
							w.mustClass("java/util/function/BinaryOperator")
						case "jc_longaccum_accumulate":
							addImpls("applyAsLong", "(JJ)J")
							w.mustClass("java/util/function/LongBinaryOperator")
						case "jc_doubleaccum_accumulate":
							addImpls("applyAsDouble", "(DD)D")
							w.mustClass("java/util/function/DoubleBinaryOperator")
						case "jc_fieldupd_getAndUpdate_int", "jc_fieldupd_updateAndGet_int":
							addImpls("applyAsInt", "(I)I")
							w.mustClass("java/util/function/IntUnaryOperator")
						case "jc_fieldupd_getAndAccumulate_int", "jc_fieldupd_accumulateAndGet_int":
							addImpls("applyAsInt", "(II)I")
							w.mustClass("java/util/function/IntBinaryOperator")
						case "jc_fieldupd_getAndUpdate_long", "jc_fieldupd_updateAndGet_long":
							addImpls("applyAsLong", "(J)J")
							w.mustClass("java/util/function/LongUnaryOperator")
						case "jc_fieldupd_getAndAccumulate_long", "jc_fieldupd_accumulateAndGet_long":
							addImpls("applyAsLong", "(JJ)J")
							w.mustClass("java/util/function/LongBinaryOperator")
						case "jc_fieldupd_getAndUpdate_ref", "jc_fieldupd_updateAndGet_ref":
							addImpls("apply", "(Ljava/lang/Object;)Ljava/lang/Object;")
							w.mustClass("java/util/function/UnaryOperator")
						case "jc_fieldupd_getAndAccumulate_ref", "jc_fieldupd_accumulateAndGet_ref":
							addImpls("apply", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;")
							w.mustClass("java/util/function/BinaryOperator")
						case "jc_barrier_init_action":
							addImpls("run", "()V")
							w.mustClass("java/lang/Runnable")
						case "jc_pbq_add", "jc_pbq_take", "jc_pbq_poll", "jc_pbq_peek",
							"jc_pbq_contains", "jc_pbq_remove", "jc_pbq_init_cmp":
							addImpls("compareTo", "(Ljava/lang/Object;)I")
							addImpls("compare", "(Ljava/lang/Object;Ljava/lang/Object;)I")
							w.mustClass("java/lang/Comparable")
							w.mustClass("java/util/Comparator")
						case "jc_pq_add", "jc_pq_peek", "jc_pq_poll", "jc_pq_remove_obj", "jc_pq_contains", "jc_pq_init_cmp":
							addImpls("compareTo", "(Ljava/lang/Object;)I")
							addImpls("compare", "(Ljava/lang/Object;Ljava/lang/Object;)I")
							addImpls("toString", "()Ljava/lang/String;")
							w.mustClass("java/lang/Comparable")
							w.mustClass("java/util/Comparator")
						}
						if stringifyIntrinsics[intr.Sym] {
							addImpls("toString", "()Ljava/lang/String;")
						}
						// Runtime toString dispatches through vtable slot 0, so
						// overrides must still be emitted.
						switch name {
						case "toString":
							addImpls("toString", "()Ljava/lang/String;")
						case "hashCode":
							addImpls("hashCode", "()I")
						case "equals":
							addImpls("equals", "(Ljava/lang/Object;)Z")
						}
						if !w.intrinsicNeedsDynamic(in.Op, owner, name, desc) {
							continue
						}
					}
					// Virtual/interface targets may not resolve statically;
					// keep implementations assignable to the call-site owner.
					if (in.Op == classfile.OpInvokevirtual || in.Op == classfile.OpInvokeinterface) && name != "<init>" {
						addImplsFor(owner, name, desc)
					}
					callee, err := w.lookupMethod(owner, name, desc)
					if err != nil {
						continue // reported later if the method is actually lowered
					}
					add(callee)
					if in.Op == classfile.OpInvokestatic || in.Op == classfile.OpInvokespecial {
						if callee.Owner != nil {
							addInit(callee.Owner)
						}
					}
				case classfile.OpLdc, classfile.OpLdcW, classfile.OpLdc2W:
					switch mi.Owner.CF.Pool.Tag(in.Idx) {
					case classfile.TagClass:
						w.mustClass(mi.Owner.CF.Pool.ClassName(in.Idx))
					case classfile.TagDynamic:
						bsmIdx, _, _ := mi.Owner.CF.Pool.Dynamic(in.Idx)
						bsm := mi.Owner.CF.Bootstrap(bsmIdx)
						owner := ""
						if bsm != nil {
							_, owner, _, _ = mi.Owner.CF.Pool.MethodHandle(bsm.MethodHandle)
						}
						if owner == "java/lang/invoke/ConstantBootstraps" {
							if plan, err := w.planConstantBootstrap(mi.Owner.CF, in.Idx); err == nil {
								markConstantPlan(plan)
							}
						} else if gsite, err := parseGenericCondySite(mi.Owner.CF, in.Idx); err == nil {
							if callee, lerr := w.lookupGenericCondyBootstrap(gsite); lerr == nil {
								w.markGenericCondy(mi.Owner.CF, gsite, callee, add, addInit)
							}
						}
					case classfile.TagMethodType:
						w.StrID(mi.Owner.CF.Pool.MethodType(in.Idx))
						for _, c := range mhRuntimeClasses {
							w.mustClass(c)
						}
					case classfile.TagMethodHandle:
						_, owner, name, desc := mi.Owner.CF.Pool.MethodHandle(in.Idx)
						w.mustClass(owner)
						w.StrID(name)
						w.StrID(desc)
						for _, c := range mhRuntimeClasses {
							w.mustClass(c)
						}
						w.reflection = true
					}
				case classfile.OpInvokedynamic:
					bsmIdx, _, _ := mi.Owner.CF.Pool.InvokeDynamic(in.Idx)
					if bsm := mi.Owner.CF.Bootstrap(bsmIdx); bsm != nil {
						_, owner, _, _ := mi.Owner.CF.Pool.MethodHandle(bsm.MethodHandle)
						if owner == "java/lang/invoke/ConstantBootstraps" {
							if plan, err := w.planConstantBootstrap(mi.Owner.CF, in.Idx); err == nil {
								markConstantPlan(plan)
							}
							continue
						}
						if owner == "java/lang/runtime/SwitchBootstraps" {
							if site, err := parseSwitchSite(mi.Owner.CF, in.Idx, bsm); err == nil {
								for _, lab := range site.Labels {
									switch lab.Kind {
									case switchLabelClass:
										w.mustClass(lab.Class)
									case switchLabelString:
										w.StrID(lab.Str)
									}
								}
							}
							continue
						}
					}
					if rm, ok := w.recordSite(mi.Owner.CF, in.Idx); ok {
						w.mustClass(rm.Class)
						for _, part := range rm.Parts {
							w.mustClass(part.Type.Name)
						}
						continue
					}
					if concat, ok := w.concatSite(mi.Owner.CF, in.Idx); ok {
						w.mustClass("java/lang/StringBuilder")
						for _, s := range concat {
							w.StrID(s)
						}
						// Concatenated operands are printed through toString.
						addImpls("toString", "()Ljava/lang/String;")
						continue
					}
					site, err := parseLambdaSite(mi.Owner.CF, in.Idx)
					if err != nil {
						if gsite, gerr := parseGenericIndySite(mi.Owner.CF, in.Idx); gerr == nil {
							callee, lerr := w.lookupGenericIndyBootstrap(gsite)
							if lerr == nil {
								w.markGenericIndy(mi.Owner.CF, gsite, callee, add, addInit)
							}
						}
						continue // reported when the method is lowered
					}
					if site.Factory.Return.Kind == classfile.Object {
						w.mustClass(site.Factory.Return.Name)
					}
					if site.ImplKind == 8 {
						w.mustClass(site.ImplOwner)
						if ctor, err := w.lookupMethod(site.ImplOwner, "<init>", ctorDescOf(site.ImplDesc)); err == nil {
							add(ctor)
							addInit(ctor.Owner)
						}
					} else if callee, err := w.lookupMethod(site.ImplOwner, site.ImplName, site.ImplDesc); err == nil {
						add(callee)
						if site.ImplKind != 5 && site.ImplKind != 9 {
							addInit(callee.Owner)
						}
					}
					// Bridge conversions may need box classes.
					for _, t := range append(append([]classfile.Type{}, site.ImplSig.Params...), site.ImplSig.Return) {
						if box := boxClassFor(t); box != "" && isPrimitiveType(t) {
							w.mustClass(box)
						}
					}
				case classfile.OpGetstatic, classfile.OpPutstatic:
					owner, name, desc := mi.Owner.CF.Pool.Member(in.Idx)
					if kind, ok := staticFieldIntrinsic(owner, name); ok {
						if strings.HasPrefix(kind, "vec_") {
							w.loadVectorRuntime()
						}
						if kind == "zone_short_ids" {
							w.mustClass("java/util/HashMap")
							w.mustClass("java/util/Map")
						}
						if kind == "str_case_insensitive_order" {
							w.mustClass("jc/CaseInsensitiveComparator")
							w.mustClass("java/util/Comparator")
						}
						if strings.HasPrefix(kind, "stdloc_") || strings.HasPrefix(kind, "jfo_kind_") ||
							strings.HasPrefix(kind, "diag_kind_") || strings.HasPrefix(kind, "srcver_") ||
							strings.HasPrefix(kind, "modifier_") || strings.HasPrefix(kind, "nesting_") ||
							strings.HasPrefix(kind, "elemkind_") || strings.HasPrefix(kind, "typekind_") ||
							strings.HasPrefix(kind, "doctree_kind_") || strings.HasPrefix(kind, "docopt_kind_") ||
							strings.HasPrefix(kind, "docmode_") || strings.HasPrefix(kind, "docattr_kind_") {
							w.mustClass(owner)
						}
						if strings.HasPrefix(kind, "fxobj_") {
							w.mustClass(owner)
						}
						if strings.HasPrefix(kind, "fxevt_") {
							w.mustClass("javafx/event/EventType")
						}
						if strings.HasPrefix(kind, "fxstr_") {
							w.mustClass(owner)
						}
						switch {
						case strings.HasPrefix(kind, "mdmod_"):
							w.mustClass("java/lang/module/ModuleDescriptor$Modifier")
						case strings.HasPrefix(kind, "mdreq_"):
							w.mustClass("java/lang/module/ModuleDescriptor$Requires$Modifier")
						case strings.HasPrefix(kind, "mdexp_"):
							w.mustClass("java/lang/module/ModuleDescriptor$Exports$Modifier")
						case strings.HasPrefix(kind, "mdopen_"):
							w.mustClass("java/lang/module/ModuleDescriptor$Opens$Modifier")
						case strings.HasPrefix(kind, "bigint_"):
							w.mustClass("java/math/BigInteger")
						case strings.HasPrefix(kind, "bigdec_"):
							w.mustClass("java/math/BigDecimal")
						case strings.HasPrefix(kind, "mc_"):
							w.mustClass("java/math/MathContext")
						case strings.HasPrefix(kind, "rmobj"):
							w.mustClass("java/math/RoundingMode")
						case strings.HasPrefix(kind, "varhandle_am_"):
							w.mustClass(owner)
						case strings.HasPrefix(kind, "script_str_") || strings.HasPrefix(kind, "dl_stdop_") ||
							strings.HasPrefix(kind, "dl_stdns_") || strings.HasPrefix(kind, "dl_cmp_") ||
							strings.HasPrefix(kind, "dl_str_"):
							w.mustClass(owner)
						case strings.HasPrefix(kind, "acc_role_") || strings.HasPrefix(kind, "acc_state_") ||
							strings.HasPrefix(kind, "acc_relstr_") || strings.HasPrefix(kind, "acc_ctxstr_") ||
							strings.HasPrefix(kind, "acc_actstr_"):
							w.mustClass("javax/accessibility/AccessibleBundle")
							w.mustClass("javax/accessibility/AccessibleRole")
							w.mustClass("javax/accessibility/AccessibleState")
						case strings.HasPrefix(kind, "level_") || kind == "logger_global" ||
							kind == "logger_global_name" || kind == "log_mxbean_name":
							w.mustClass(owner)
							for _, c := range []string{
								"java/util/logging/Level", "java/util/logging/LogRecord",
								"java/util/logging/Logger", "java/util/logging/LogManager",
								"java/util/logging/Handler", "java/util/logging/StreamHandler",
								"java/util/logging/ConsoleHandler", "java/util/logging/FileHandler",
								"java/util/logging/SocketHandler", "java/util/logging/MemoryHandler",
								"java/util/logging/Formatter", "java/util/logging/SimpleFormatter",
								"java/util/logging/XMLFormatter", "java/util/logging/ErrorManager",
								"java/util/logging/Filter", "java/util/logging/LoggingMXBean",
								"java/util/logging/Logging", "java/util/Properties", "java/util/ResourceBundle",
								"java/time/Instant", "java/util/TimeZone", "java/util/Date",
								"java/nio/charset/Charset",
								"java/util/Enumeration", "java/util/ArrayList", "java/io/InputStream",
								"jc/EntryEnum", "[Ljava/lang/Object;", "[Ljava/lang/String;",
								"[Ljava/util/logging/Handler;", "[Ljava/lang/StackTraceElement;",
							} {
								w.mustClass(c)
							}
							hookLoggingIntrinsic("jc_log_static")
						case strings.HasPrefix(kind, "jdbc_jdbctype_"):
							w.mustClass("java/sql/JDBCType")
							w.mustClass("java/sql/SQLType")
						case strings.HasPrefix(kind, "jdbc_rowid_"):
							w.mustClass("java/sql/RowIdLifetime")
						case strings.HasPrefix(kind, "jdbc_clientinfo_"):
							w.mustClass("java/sql/ClientInfoStatus")
						case strings.HasPrefix(kind, "jdbc_pseudocolumn_"):
							w.mustClass("java/sql/PseudoColumnUsage")
						}
						continue
					}
					if ci := w.mustClass(owner); ci != nil {
						if sf, err := w.StaticField(owner, name, desc); err == nil {
							addInit(sf.Owner)
						}
					}
				case classfile.OpNew:
					name := mi.Owner.CF.Pool.ClassName(in.Idx)
					if ci := w.mustClass(name); ci != nil {
						addInit(ci)
					}
				}
			}
		}
		return nil
	}
	// Enum.valueOf may be called with an enum class literal that is not
	// otherwise initialized; make loaded enum initializers available so the
	// runtime can initialize them on demand.
	if !w.Reduced {
		for _, name := range w.Order {
			ci := w.Classes[name]
			if ci.CF == nil {
				continue
			}
			if ci.CF.AccessFlags&classfile.AccEnum != 0 || w.classExtendsName(ci, "java/lang/Enum") {
				addInit(ci)
			}
		}
	}
	if err := drain(); err != nil {
		return err
	}
	if w.serialization {
		hooks := [][2]string{
			{"writeObject", "(Ljava/io/ObjectOutputStream;)V"},
			{"readObject", "(Ljava/io/ObjectInputStream;)V"},
			{"writeReplace", "()Ljava/lang/Object;"},
			{"readResolve", "()Ljava/lang/Object;"},
			{"readObjectNoData", "()V"},
			{"writeExternal", "(Ljava/io/ObjectOutput;)V"},
			{"readExternal", "(Ljava/io/ObjectInput;)V"},
			{"replaceObject", "(Ljava/lang/Object;)Ljava/lang/Object;"},
			{"resolveObject", "(Ljava/lang/Object;)Ljava/lang/Object;"},
			{"annotateClass", "(Ljava/lang/Class;)V"},
			{"annotateProxyClass", "(Ljava/lang/Class;)V"},
			{"resolveClass", "(Ljava/io/ObjectStreamClass;)Ljava/lang/Class;"},
			{"resolveProxyClass", "([Ljava/lang/String;)Ljava/lang/Class;"},
		}
		for _, name := range w.Order {
			ci := w.Classes[name]
			if ci.CF == nil {
				continue
			}
			for _, h := range hooks {
				if mi, ok := ci.Methods[h[0]+h[1]]; ok && !mi.Static && !mi.Abstract {
					add(mi)
				}
			}
			if w.classImplements(ci, "java/io/Externalizable") {
				if mi, ok := ci.Methods["<init>()V"]; ok && !mi.Static && !mi.Abstract {
					add(mi)
				}
			}
			if w.classImplements(ci, "java/io/Serializable") || w.classExtendsName(ci, "java/lang/Enum") {
				for sup := ci.Sup; sup != nil; sup = sup.Sup {
					if w.classImplements(sup, "java/io/Serializable") || w.classExtendsName(sup, "java/lang/Enum") {
						continue
					}
					if sup.CF != nil {
						if mi, ok := sup.Methods["<init>()V"]; ok && !mi.Static && !mi.Abstract {
							add(mi)
						}
					}
					break
				}
			}
		}
		if err := drain(); err != nil {
			return err
		}
	}
	if w.needsJNI {
		for _, n := range []string{
			"[Z", "[B", "[C", "[S", "[I", "[J", "[F", "[D",
			"[Ljava/lang/Object;", "[Ljava/lang/String;",
			"java/lang/String", "java/lang/Throwable",
			"java/lang/UnsatisfiedLinkError", "java/lang/NoSuchMethodError",
			"java/lang/NoSuchFieldError", "java/lang/IllegalMonitorStateException",
			"java/lang/ArrayIndexOutOfBoundsException", "java/lang/NegativeArraySizeException",
			"java/lang/NullPointerException", "java/lang/ClassCastException",
			"java/lang/NoClassDefFoundError", "java/lang/ExceptionInInitializerError",
		} {
			w.mustClass(n)
		}
	}
	if needEnumInit && !w.Reduced {
		ensureAllClassInit()
		if err := drain(); err != nil {
			return err
		}
	}
	if w.reflection && !w.Reduced {
		// Reflection may call any compiled method, so every method of every
		// loaded class with a body becomes a root. Methods that were not
		// reachable before this expansion may use JDK APIs we cannot lower;
		// they are emitted as throwing stubs instead of failing the build.
		base := map[string]bool{}
		for sym := range w.Reached {
			base[sym] = true
		}
		w.reflectionBase = base
		for _, name := range w.Order {
			ci := w.Classes[name]
			if ci.CF == nil {
				continue
			}
			addInit(ci)
			for _, m := range ci.CF.Methods {
				if m.Name == "<clinit>" || (m.Code == nil && m.AccessFlags&classfile.AccNative == 0) {
					continue
				}
				add(ci.Methods[m.Name+m.Descriptor])
			}
		}
		if err := drain(); err != nil {
			return err
		}
		w.reflectionOnly = map[string]bool{}
		for sym := range w.Reached {
			if !base[sym] {
				w.reflectionOnly[sym] = true
			}
		}
	}
	// Intrinsic requirements can materialise additional JDK classes during
	// reachability; refresh module ownership so ModuleFinder sees them.
	w.finalizeModules()
	return nil
}

// recordSite reports an ObjectMethods bootstrap, if the call site is one.
func (w *World) recordSite(cf *classfile.Class, idx uint16) (*recordMethod, bool) {
	bsmIdx, _, _ := cf.Pool.InvokeDynamic(idx)
	bsm := cf.Bootstrap(bsmIdx)
	if bsm == nil {
		return nil, false
	}
	_, owner, _, _ := cf.Pool.MethodHandle(bsm.MethodHandle)
	if owner != "java/lang/runtime/ObjectMethods" {
		return nil, false
	}
	rm, err := parseRecordSite(cf, idx, bsm)
	if err != nil {
		return nil, false
	}
	return rm, true
}

// stringifyIntrinsics stringify their argument through dynamic toString.
var stringifyIntrinsics = map[string]bool{
	"jc_ps_print_obj":       true,
	"jc_ps_println_obj":     true,
	"jc_pw_print_object":    true,
	"jc_pw_println_object":  true,
	"jc_list_to_string":     true,
	"jc_map_to_string":      true,
	"jc_set_to_string":      true,
	"jc_string_join_array":  true,
	"jc_string_join_list":   true,
	"jc_optional_toString":  true,
	"jc_ltq_to_string":      true,
	"jc_delay_to_string":    true,
	"jc_skipmap_to_string":  true,
	"jc_skipset_to_string":  true,
	"jc_cow_list_to_string": true,
	"jc_cow_set_to_string":  true,
	"jc_coll_to_string":     true,
}

// IsReached reports whether a method symbol must be emitted.
func (w *World) IsReached(sym string) bool { return w.Reached[sym] }
