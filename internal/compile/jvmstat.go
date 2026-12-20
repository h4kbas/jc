package compile

// jdk.internal.jvmstat (sun.jvmstat.monitor) monitoring API. The native
// counters and local VM discovery live in runtime/jc_jdktools.c.

var jvmstatReq = []string{
	"java/lang/Object", "java/lang/String", "java/lang/Class", "java/lang/Integer",
	"java/lang/Long", "java/lang/Boolean", "java/lang/Throwable", "java/lang/Exception",
	"java/lang/RuntimeException", "java/lang/IllegalArgumentException",
	"java/lang/NullPointerException", "java/lang/NumberFormatException",
	"java/net/URI", "java/net/URISyntaxException", "java/util/EventObject",
	"java/util/EventListener", "java/util/List", "java/util/ArrayList", "java/util/Set",
	"java/util/HashSet", "java/util/HashMap", "java/util/Collection", "java/util/Iterator",
	"sun/jvmstat/monitor/Units", "sun/jvmstat/monitor/Variability",
	"sun/jvmstat/monitor/Monitor", "sun/jvmstat/monitor/StringMonitor",
	"sun/jvmstat/monitor/LongMonitor", "sun/jvmstat/monitor/IntegerMonitor",
	"sun/jvmstat/monitor/AbstractMonitor", "sun/jvmstat/monitor/MonitorException",
	"sun/jvmstat/monitor/VmIdentifier", "sun/jvmstat/monitor/HostIdentifier",
	"sun/jvmstat/monitor/MonitoredHost", "sun/jvmstat/monitor/MonitoredVm",
	"sun/jvmstat/monitor/MonitoredHostService", "sun/jvmstat/monitor/MonitoredVmUtil",
	"sun/jvmstat/monitor/event/VmEvent", "sun/jvmstat/monitor/event/HostEvent",
	"sun/jvmstat/monitor/event/MonitorStatusChangeEvent",
	"sun/jvmstat/monitor/event/VmStatusChangeEvent",
	"sun/jvmstat/monitor/event/VmListener", "sun/jvmstat/monitor/event/HostListener",
	"jc/JvmstatMonitoredVm", "jc/JvmstatMonitor",
}

func init() {
	for name, def := range map[string]builtinDef{
		"sun/jvmstat/monitor/Units": {
			Name: "sun/jvmstat/monitor/Units", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{{"toString", "()Ljava/lang/String;"}, {"intValue", "()I"},
				{"toUnits", "(I)Lsun/jvmstat/monitor/Units;"}},
		},
		"sun/jvmstat/monitor/Variability": {
			Name: "sun/jvmstat/monitor/Variability", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{{"toString", "()Ljava/lang/String;"}, {"intValue", "()I"},
				{"toVariability", "(I)Lsun/jvmstat/monitor/Variability;"}},
		},
		"sun/jvmstat/monitor/Monitor": {
			Name: "sun/jvmstat/monitor/Monitor", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getName", "()Ljava/lang/String;"}, {"getBaseName", "()Ljava/lang/String;"},
				{"getUnits", "()Lsun/jvmstat/monitor/Units;"},
				{"getVariability", "()Lsun/jvmstat/monitor/Variability;"},
				{"isVector", "()Z"}, {"getVectorLength", "()I"}, {"isSupported", "()Z"},
				{"getValue", "()Ljava/lang/Object;"},
			},
		},
		"sun/jvmstat/monitor/StringMonitor": {
			Name: "sun/jvmstat/monitor/StringMonitor", Super: "sun/jvmstat/monitor/Monitor", IsIface: true, Size: 8,
			Methods: [][2]string{{"stringValue", "()Ljava/lang/String;"}},
		},
		"sun/jvmstat/monitor/LongMonitor": {
			Name: "sun/jvmstat/monitor/LongMonitor", Super: "sun/jvmstat/monitor/Monitor", IsIface: true, Size: 8,
			Methods: [][2]string{{"longValue", "()J"}},
		},
		"sun/jvmstat/monitor/IntegerMonitor": {
			Name: "sun/jvmstat/monitor/IntegerMonitor", Super: "sun/jvmstat/monitor/Monitor", IsIface: true, Size: 8,
			Methods: [][2]string{{"intValue", "()I"}},
		},
		"jc/JvmstatMonitor": {
			Name: "jc/JvmstatMonitor", Super: "sun/jvmstat/monitor/AbstractMonitor", Size: 40,
		},
		"sun/jvmstat/monitor/AbstractMonitor": {
			Name: "sun/jvmstat/monitor/AbstractMonitor", Super: "java/lang/Object", Size: 32,
			Methods: [][2]string{
				{"<init>", "(Ljava/lang/String;Lsun/jvmstat/monitor/Units;Lsun/jvmstat/monitor/Variability;ZI)V"},
				{"<init>", "(Ljava/lang/String;Lsun/jvmstat/monitor/Units;Lsun/jvmstat/monitor/Variability;Z)V"},
				{"getName", "()Ljava/lang/String;"}, {"getBaseName", "()Ljava/lang/String;"},
				{"getUnits", "()Lsun/jvmstat/monitor/Units;"},
				{"getVariability", "()Lsun/jvmstat/monitor/Variability;"},
				{"isVector", "()Z"}, {"getVectorLength", "()I"}, {"isSupported", "()Z"},
			},
		},
		"sun/jvmstat/monitor/MonitorException": {
			Name: "sun/jvmstat/monitor/MonitorException", Super: "java/lang/Exception", Size: 48,
			Methods: [][2]string{{"<init>", "()V"}, {"<init>", "(Ljava/lang/String;)V"},
				{"<init>", "(Ljava/lang/String;Ljava/lang/Throwable;)V"}, {"<init>", "(Ljava/lang/Throwable;)V"}},
		},
		"sun/jvmstat/monitor/VmIdentifier": {
			Name: "sun/jvmstat/monitor/VmIdentifier", Super: "java/lang/Object", Size: 24,
			Methods: [][2]string{
				{"<init>", "(Ljava/lang/String;)V"}, {"<init>", "(Ljava/net/URI;)V"},
				{"getHostIdentifier", "()Lsun/jvmstat/monitor/HostIdentifier;"},
				{"getScheme", "()Ljava/lang/String;"},
				{"getSchemeSpecificPart", "()Ljava/lang/String;"},
				{"getUserInfo", "()Ljava/lang/String;"}, {"getHost", "()Ljava/lang/String;"},
				{"getPort", "()I"}, {"getAuthority", "()Ljava/lang/String;"},
				{"getPath", "()Ljava/lang/String;"}, {"getQuery", "()Ljava/lang/String;"},
				{"getFragment", "()Ljava/lang/String;"}, {"getLocalVmId", "()I"},
				{"getURI", "()Ljava/net/URI;"}, {"hashCode", "()I"},
				{"equals", "(Ljava/lang/Object;)Z"}, {"toString", "()Ljava/lang/String;"},
			},
		},
		"sun/jvmstat/monitor/HostIdentifier": {
			Name: "sun/jvmstat/monitor/HostIdentifier", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "(Ljava/lang/String;)V"},
				{"<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V"},
				{"<init>", "(Lsun/jvmstat/monitor/VmIdentifier;)V"},
				{"resolve", "(Lsun/jvmstat/monitor/VmIdentifier;)Lsun/jvmstat/monitor/VmIdentifier;"},
				{"getScheme", "()Ljava/lang/String;"},
				{"getSchemeSpecificPart", "()Ljava/lang/String;"},
				{"getUserInfo", "()Ljava/lang/String;"}, {"getHost", "()Ljava/lang/String;"},
				{"getPort", "()I"}, {"getPath", "()Ljava/lang/String;"},
				{"getQuery", "()Ljava/lang/String;"}, {"getFragment", "()Ljava/lang/String;"},
				{"getURI", "()Ljava/net/URI;"}, {"hashCode", "()I"},
				{"equals", "(Ljava/lang/Object;)Z"}, {"toString", "()Ljava/lang/String;"},
			},
		},
		"sun/jvmstat/monitor/MonitoredHost": {
			Name: "sun/jvmstat/monitor/MonitoredHost", Super: "java/lang/Object", Size: 32,
			Methods: [][2]string{
				{"<init>", "()V"},
				{"getMonitoredHost", "(Ljava/lang/String;)Lsun/jvmstat/monitor/MonitoredHost;"},
				{"getMonitoredHost", "(Lsun/jvmstat/monitor/VmIdentifier;)Lsun/jvmstat/monitor/MonitoredHost;"},
				{"getMonitoredHost", "(Lsun/jvmstat/monitor/HostIdentifier;)Lsun/jvmstat/monitor/MonitoredHost;"},
				{"resolveHostId", "(Lsun/jvmstat/monitor/HostIdentifier;)Lsun/jvmstat/monitor/HostIdentifier;"},
				{"getHostIdentifier", "()Lsun/jvmstat/monitor/HostIdentifier;"},
				{"setInterval", "(I)V"}, {"getInterval", "()I"},
				{"setLastException", "(Ljava/lang/Exception;)V"},
				{"getLastException", "()Ljava/lang/Exception;"},
				{"clearLastException", "()V"}, {"isErrored", "()Z"},
				{"getMonitoredVm", "(Lsun/jvmstat/monitor/VmIdentifier;)Lsun/jvmstat/monitor/MonitoredVm;"},
				{"getMonitoredVm", "(Lsun/jvmstat/monitor/VmIdentifier;I)Lsun/jvmstat/monitor/MonitoredVm;"},
				{"detach", "(Lsun/jvmstat/monitor/MonitoredVm;)V"},
				{"addHostListener", "(Lsun/jvmstat/monitor/event/HostListener;)V"},
				{"removeHostListener", "(Lsun/jvmstat/monitor/event/HostListener;)V"},
				{"activeVms", "()Ljava/util/Set;"},
			},
		},
		"sun/jvmstat/monitor/MonitoredVm": {
			Name: "sun/jvmstat/monitor/MonitoredVm", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getVmIdentifier", "()Lsun/jvmstat/monitor/VmIdentifier;"},
				{"findByName", "(Ljava/lang/String;)Lsun/jvmstat/monitor/Monitor;"},
				{"findByPattern", "(Ljava/lang/String;)Ljava/util/List;"},
				{"detach", "()V"}, {"setInterval", "(I)V"}, {"getInterval", "()I"},
				{"setLastException", "(Ljava/lang/Exception;)V"},
				{"getLastException", "()Ljava/lang/Exception;"},
				{"clearLastException", "()V"}, {"isErrored", "()Z"},
				{"addVmListener", "(Lsun/jvmstat/monitor/event/VmListener;)V"},
				{"removeVmListener", "(Lsun/jvmstat/monitor/event/VmListener;)V"},
			},
		},
		"jc/JvmstatMonitoredVm": {
			Name: "jc/JvmstatMonitoredVm", Super: "java/lang/Object", Size: 24,
		},
		"sun/jvmstat/monitor/MonitoredHostService": {
			Name: "sun/jvmstat/monitor/MonitoredHostService", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getMonitoredHost", "(Lsun/jvmstat/monitor/HostIdentifier;)Lsun/jvmstat/monitor/MonitoredHost;"},
				{"getScheme", "()Ljava/lang/String;"},
			},
		},
		"sun/jvmstat/monitor/MonitoredVmUtil": {
			Name: "sun/jvmstat/monitor/MonitoredVmUtil", Super: "java/lang/Object", Size: 8,
			Methods: [][2]string{
				{"vmVersion", "(Lsun/jvmstat/monitor/MonitoredVm;)Ljava/lang/String;"},
				{"commandLine", "(Lsun/jvmstat/monitor/MonitoredVm;)Ljava/lang/String;"},
				{"mainArgs", "(Lsun/jvmstat/monitor/MonitoredVm;)Ljava/lang/String;"},
				{"mainClass", "(Lsun/jvmstat/monitor/MonitoredVm;Z)Ljava/lang/String;"},
				{"jvmArgs", "(Lsun/jvmstat/monitor/MonitoredVm;)Ljava/lang/String;"},
				{"jvmFlags", "(Lsun/jvmstat/monitor/MonitoredVm;)Ljava/lang/String;"},
				{"isAttachable", "(Lsun/jvmstat/monitor/MonitoredVm;)Z"},
			},
		},
		"sun/jvmstat/monitor/event/VmEvent": {
			Name: "sun/jvmstat/monitor/event/VmEvent", Super: "java/util/EventObject", Size: 16,
			Methods: [][2]string{
				{"<init>", "(Lsun/jvmstat/monitor/MonitoredVm;)V"},
				{"getMonitoredVm", "()Lsun/jvmstat/monitor/MonitoredVm;"},
			},
		},
		"sun/jvmstat/monitor/event/HostEvent": {
			Name: "sun/jvmstat/monitor/event/HostEvent", Super: "java/util/EventObject", Size: 16,
			Methods: [][2]string{
				{"<init>", "(Lsun/jvmstat/monitor/MonitoredHost;)V"},
				{"getMonitoredHost", "()Lsun/jvmstat/monitor/MonitoredHost;"},
			},
		},
		"sun/jvmstat/monitor/event/MonitorStatusChangeEvent": {
			Name: "sun/jvmstat/monitor/event/MonitorStatusChangeEvent", Super: "sun/jvmstat/monitor/event/VmEvent", Size: 32,
			Fields: map[string]int{
				"insertedLjava/util/List;": 16, "removedLjava/util/List;": 24,
			},
			Methods: [][2]string{
				{"<init>", "(Lsun/jvmstat/monitor/MonitoredVm;Ljava/util/List;Ljava/util/List;)V"},
				{"getInserted", "()Ljava/util/List;"}, {"getRemoved", "()Ljava/util/List;"},
			},
		},
		"sun/jvmstat/monitor/event/VmStatusChangeEvent": {
			Name: "sun/jvmstat/monitor/event/VmStatusChangeEvent", Super: "sun/jvmstat/monitor/event/HostEvent", Size: 40,
			Fields: map[string]int{
				"activeLjava/util/Set;": 16, "startedLjava/util/Set;": 24, "terminatedLjava/util/Set;": 32,
			},
			Methods: [][2]string{
				{"<init>", "(Lsun/jvmstat/monitor/MonitoredHost;Ljava/util/Set;Ljava/util/Set;Ljava/util/Set;)V"},
				{"getActive", "()Ljava/util/Set;"}, {"getStarted", "()Ljava/util/Set;"},
				{"getTerminated", "()Ljava/util/Set;"},
			},
		},
		"sun/jvmstat/monitor/event/VmListener": {
			Name: "sun/jvmstat/monitor/event/VmListener", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"monitorStatusChanged", "(Lsun/jvmstat/monitor/event/MonitorStatusChangeEvent;)V"},
				{"monitorsUpdated", "(Lsun/jvmstat/monitor/event/VmEvent;)V"},
				{"disconnected", "(Lsun/jvmstat/monitor/event/VmEvent;)V"},
			},
		},
		"sun/jvmstat/monitor/event/HostListener": {
			Name: "sun/jvmstat/monitor/event/HostListener", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"vmStatusChanged", "(Lsun/jvmstat/monitor/event/VmStatusChangeEvent;)V"},
				{"disconnected", "(Lsun/jvmstat/monitor/event/HostEvent;)V"},
			},
		},
	} {
		builtinDefs[name] = def
	}
	builtinIfaces["sun/jvmstat/monitor/StringMonitor"] = []string{"sun/jvmstat/monitor/Monitor"}
	builtinIfaces["sun/jvmstat/monitor/AbstractMonitor"] = []string{"sun/jvmstat/monitor/Monitor"}
	builtinIfaces["jc/JvmstatMonitor"] = []string{"sun/jvmstat/monitor/Monitor", "sun/jvmstat/monitor/StringMonitor", "sun/jvmstat/monitor/LongMonitor", "sun/jvmstat/monitor/IntegerMonitor"}
	builtinIfaces["sun/jvmstat/monitor/LongMonitor"] = []string{"sun/jvmstat/monitor/Monitor"}
	builtinIfaces["sun/jvmstat/monitor/IntegerMonitor"] = []string{"sun/jvmstat/monitor/Monitor"}
	builtinIfaces["jc/JvmstatMonitoredVm"] = []string{"sun/jvmstat/monitor/MonitoredVm"}
	builtinIfaces["sun/jvmstat/monitor/event/VmListener"] = []string{"java/util/EventListener"}
	builtinIfaces["sun/jvmstat/monitor/event/HostListener"] = []string{"java/util/EventListener"}
	builtinIfaces["sun/jvmstat/monitor/Units"] = []string{"java/io/Serializable"}
	builtinIfaces["sun/jvmstat/monitor/Variability"] = []string{"java/io/Serializable"}

	for i, n := range []string{"INVALID", "NONE", "BYTES", "TICKS", "EVENTS", "STRING", "HERTZ"} {
		staticKinds["sun/jvmstat/monitor/Units."+n] = "jstat_units_" + strconvIt(i)
	}
	for i, n := range []string{"INVALID", "CONSTANT", "MONOTONIC", "VARIABLE"} {
		staticKinds["sun/jvmstat/monitor/Variability."+n] = "jstat_var_" + strconvIt(i)
	}

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if len(in.Requires) == 0 {
			in.Requires = jvmstatReq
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

	units := "sun/jvmstat/monitor/Units"
	inst(units, "toString", "()Ljava/lang/String;", "jc_jvmstat_units_toString", "i64")
	inst(units, "intValue", "()I", "jc_jvmstat_units_intValue", "i32")
	stat(units, "toUnits", "(I)Lsun/jvmstat/monitor/Units;", "jc_jvmstat_units_const", "i64", "i32")
	varCls := "sun/jvmstat/monitor/Variability"
	inst(varCls, "toString", "()Ljava/lang/String;", "jc_jvmstat_variability_toString", "i64")
	inst(varCls, "intValue", "()I", "jc_jvmstat_variability_intValue", "i32")
	stat(varCls, "toVariability", "(I)Lsun/jvmstat/monitor/Variability;", "jc_jvmstat_variability_const", "i64", "i32")

	mon := "sun/jvmstat/monitor/Monitor"
	for _, m := range [][3]string{
		{"getName", "()Ljava/lang/String;", "jc_jvmstat_mon_name"},
		{"getBaseName", "()Ljava/lang/String;", "jc_jvmstat_mon_baseName"},
		{"getUnits", "()Lsun/jvmstat/monitor/Units;", "jc_jvmstat_mon_units"},
		{"getVariability", "()Lsun/jvmstat/monitor/Variability;", "jc_jvmstat_mon_variability"},
		{"getValue", "()Ljava/lang/Object;", "jc_jvmstat_mon_value"},
	} {
		inst(mon, m[0], m[1], m[2], "i64")
	}
	inst(mon, "isVector", "()Z", "jc_jvmstat_mon_isVector", "i32")
	inst(mon, "getVectorLength", "()I", "jc_jvmstat_mon_vectorLength", "i32")
	inst(mon, "isSupported", "()Z", "jc_jvmstat_mon_isSupported", "i32")
	inst("sun/jvmstat/monitor/StringMonitor", "stringValue", "()Ljava/lang/String;", "jc_jvmstat_mon_stringValue", "i64")
	inst("sun/jvmstat/monitor/LongMonitor", "longValue", "()J", "jc_jvmstat_mon_longValue", "i64")
	inst("sun/jvmstat/monitor/IntegerMonitor", "intValue", "()I", "jc_jvmstat_mon_intValue", "i32")

	am := "sun/jvmstat/monitor/AbstractMonitor"
	inst(am, "<init>", "(Ljava/lang/String;Lsun/jvmstat/monitor/Units;Lsun/jvmstat/monitor/Variability;ZI)V", "jc_jvmstat_am_init", "void", "i64", "i64", "i64", "i32", "i32")
	inst(am, "<init>", "(Ljava/lang/String;Lsun/jvmstat/monitor/Units;Lsun/jvmstat/monitor/Variability;Z)V", "jc_jvmstat_am_init_default", "void", "i64", "i64", "i64", "i32")
	for _, m := range [][3]string{
		{"getName", "()Ljava/lang/String;", "jc_jvmstat_am_name"},
		{"getBaseName", "()Ljava/lang/String;", "jc_jvmstat_am_baseName"},
		{"getUnits", "()Lsun/jvmstat/monitor/Units;", "jc_jvmstat_am_units"},
		{"getVariability", "()Lsun/jvmstat/monitor/Variability;", "jc_jvmstat_am_variability"},
	} {
		inst(am, m[0], m[1], m[2], "i64")
	}
	inst(am, "isVector", "()Z", "jc_jvmstat_am_isVector", "i32")
	inst(am, "getVectorLength", "()I", "jc_jvmstat_am_vectorLength", "i32")
	inst(am, "isSupported", "()Z", "jc_jvmstat_am_isSupported", "i32")

	ex := "sun/jvmstat/monitor/MonitorException"
	inst(ex, "<init>", "()V", "jc_tools_ex_init0", "void")
	inst(ex, "<init>", "(Ljava/lang/String;)V", "jc_tools_ex_init", "void", "i64")
	inst(ex, "<init>", "(Ljava/lang/String;Ljava/lang/Throwable;)V", "jc_tools_ex_init_cause", "void", "i64", "i64")
	inst(ex, "<init>", "(Ljava/lang/Throwable;)V", "jc_tools_ex_init_cause_only", "void", "i64")

	vmID := "sun/jvmstat/monitor/VmIdentifier"
	inst(vmID, "<init>", "(Ljava/lang/String;)V", "jc_jvmstat_vmid_init_str", "void", "i64")
	inst(vmID, "<init>", "(Ljava/net/URI;)V", "jc_jvmstat_vmid_init_uri", "void", "i64")
	for _, m := range [][3]string{
		{"getHostIdentifier", "()Lsun/jvmstat/monitor/HostIdentifier;", "jc_jvmstat_vmid_hostId"},
		{"getScheme", "()Ljava/lang/String;", "jc_jvmstat_id_scheme"},
		{"getSchemeSpecificPart", "()Ljava/lang/String;", "jc_jvmstat_id_ssp"},
		{"getUserInfo", "()Ljava/lang/String;", "jc_jvmstat_id_userInfo"},
		{"getHost", "()Ljava/lang/String;", "jc_jvmstat_id_host"},
		{"getAuthority", "()Ljava/lang/String;", "jc_jvmstat_id_authority"},
		{"getPath", "()Ljava/lang/String;", "jc_jvmstat_id_path"},
		{"getQuery", "()Ljava/lang/String;", "jc_jvmstat_id_query"},
		{"getFragment", "()Ljava/lang/String;", "jc_jvmstat_id_fragment"},
		{"getURI", "()Ljava/net/URI;", "jc_jvmstat_id_uri"},
		{"toString", "()Ljava/lang/String;", "jc_jvmstat_id_toString"},
	} {
		inst(vmID, m[0], m[1], m[2], "i64")
	}
	inst(vmID, "getPort", "()I", "jc_jvmstat_id_port", "i32")
	inst(vmID, "getLocalVmId", "()I", "jc_jvmstat_vmid_localId", "i32")
	inst(vmID, "hashCode", "()I", "jc_jvmstat_id_hashCode", "i32")
	inst(vmID, "equals", "(Ljava/lang/Object;)Z", "jc_jvmstat_id_equals", "i32", "i64")

	hostID := "sun/jvmstat/monitor/HostIdentifier"
	inst(hostID, "<init>", "(Ljava/lang/String;)V", "jc_jvmstat_hostid_init_str", "void", "i64")
	inst(hostID, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", "jc_jvmstat_hostid_init5", "void", "i64", "i64", "i64", "i64", "i64")
	inst(hostID, "<init>", "(Lsun/jvmstat/monitor/VmIdentifier;)V", "jc_jvmstat_hostid_init_vm", "void", "i64")
	inst(hostID, "resolve", "(Lsun/jvmstat/monitor/VmIdentifier;)Lsun/jvmstat/monitor/VmIdentifier;", "jc_jvmstat_hostid_resolve", "i64", "i64")
	for _, m := range [][3]string{
		{"getScheme", "()Ljava/lang/String;", "jc_jvmstat_id_scheme"},
		{"getSchemeSpecificPart", "()Ljava/lang/String;", "jc_jvmstat_id_ssp"},
		{"getUserInfo", "()Ljava/lang/String;", "jc_jvmstat_id_userInfo"},
		{"getHost", "()Ljava/lang/String;", "jc_jvmstat_id_host"},
		{"getPath", "()Ljava/lang/String;", "jc_jvmstat_id_path"},
		{"getQuery", "()Ljava/lang/String;", "jc_jvmstat_id_query"},
		{"getFragment", "()Ljava/lang/String;", "jc_jvmstat_id_fragment"},
		{"getURI", "()Ljava/net/URI;", "jc_jvmstat_id_uri"},
		{"toString", "()Ljava/lang/String;", "jc_jvmstat_id_toString"},
	} {
		inst(hostID, m[0], m[1], m[2], "i64")
	}
	inst(hostID, "getPort", "()I", "jc_jvmstat_id_port", "i32")
	inst(hostID, "hashCode", "()I", "jc_jvmstat_id_hashCode", "i32")
	inst(hostID, "equals", "(Ljava/lang/Object;)Z", "jc_jvmstat_id_equals", "i32", "i64")

	mh := "sun/jvmstat/monitor/MonitoredHost"
	inst(mh, "<init>", "()V", "jc_jvmstat_mh_init", "void")
	stat(mh, "getMonitoredHost", "(Ljava/lang/String;)Lsun/jvmstat/monitor/MonitoredHost;", "jc_jvmstat_mh_get_str", "i64", "i64")
	stat(mh, "getMonitoredHost", "(Lsun/jvmstat/monitor/VmIdentifier;)Lsun/jvmstat/monitor/MonitoredHost;", "jc_jvmstat_mh_get_vm", "i64", "i64")
	stat(mh, "getMonitoredHost", "(Lsun/jvmstat/monitor/HostIdentifier;)Lsun/jvmstat/monitor/MonitoredHost;", "jc_jvmstat_mh_get_host", "i64", "i64")
	stat(mh, "resolveHostId", "(Lsun/jvmstat/monitor/HostIdentifier;)Lsun/jvmstat/monitor/HostIdentifier;", "jc_jvmstat_mh_resolveHostId", "i64", "i64")
	inst(mh, "getHostIdentifier", "()Lsun/jvmstat/monitor/HostIdentifier;", "jc_jvmstat_mh_hostId", "i64")
	inst(mh, "setInterval", "(I)V", "jc_jvmstat_mh_setInterval", "void", "i32")
	inst(mh, "getInterval", "()I", "jc_jvmstat_mh_getInterval", "i32")
	inst(mh, "setLastException", "(Ljava/lang/Exception;)V", "jc_jvmstat_mh_setLastException", "void", "i64")
	inst(mh, "getLastException", "()Ljava/lang/Exception;", "jc_jvmstat_mh_getLastException", "i64")
	inst(mh, "clearLastException", "()V", "jc_jvmstat_mh_clearLastException", "void")
	inst(mh, "isErrored", "()Z", "jc_jvmstat_mh_isErrored", "i32")
	inst(mh, "getMonitoredVm", "(Lsun/jvmstat/monitor/VmIdentifier;)Lsun/jvmstat/monitor/MonitoredVm;", "jc_jvmstat_mh_getVm", "i64", "i64")
	inst(mh, "getMonitoredVm", "(Lsun/jvmstat/monitor/VmIdentifier;I)Lsun/jvmstat/monitor/MonitoredVm;", "jc_jvmstat_mh_getVm_int", "i64", "i64", "i32")
	inst(mh, "detach", "(Lsun/jvmstat/monitor/MonitoredVm;)V", "jc_jvmstat_mh_detach", "void", "i64")
	inst(mh, "addHostListener", "(Lsun/jvmstat/monitor/event/HostListener;)V", "jc_jvmstat_mh_addListener", "void", "i64")
	inst(mh, "removeHostListener", "(Lsun/jvmstat/monitor/event/HostListener;)V", "jc_jvmstat_mh_removeListener", "void", "i64")
	inst(mh, "activeVms", "()Ljava/util/Set;", "jc_jvmstat_mh_activeVms", "i64")

	mvm := "sun/jvmstat/monitor/MonitoredVm"
	inst(mvm, "getVmIdentifier", "()Lsun/jvmstat/monitor/VmIdentifier;", "jc_jvmstat_mvm_vmId", "i64")
	inst(mvm, "findByName", "(Ljava/lang/String;)Lsun/jvmstat/monitor/Monitor;", "jc_jvmstat_mvm_findByName", "i64", "i64")
	inst(mvm, "findByPattern", "(Ljava/lang/String;)Ljava/util/List;", "jc_jvmstat_mvm_findByPattern", "i64", "i64")
	inst(mvm, "detach", "()V", "jc_jvmstat_mvm_detach", "void")
	inst(mvm, "setInterval", "(I)V", "jc_jvmstat_mvm_setInterval", "void", "i32")
	inst(mvm, "getInterval", "()I", "jc_jvmstat_mvm_getInterval", "i32")
	inst(mvm, "setLastException", "(Ljava/lang/Exception;)V", "jc_jvmstat_mvm_setLastException", "void", "i64")
	inst(mvm, "getLastException", "()Ljava/lang/Exception;", "jc_jvmstat_mvm_getLastException", "i64")
	inst(mvm, "clearLastException", "()V", "jc_jvmstat_mvm_clearLastException", "void")
	inst(mvm, "isErrored", "()Z", "jc_jvmstat_mvm_isErrored", "i32")
	inst(mvm, "addVmListener", "(Lsun/jvmstat/monitor/event/VmListener;)V", "jc_jvmstat_mvm_addListener", "void", "i64")
	inst(mvm, "removeVmListener", "(Lsun/jvmstat/monitor/event/VmListener;)V", "jc_jvmstat_mvm_removeListener", "void", "i64")

	svc := "sun/jvmstat/monitor/MonitoredHostService"
	inst(svc, "getMonitoredHost", "(Lsun/jvmstat/monitor/HostIdentifier;)Lsun/jvmstat/monitor/MonitoredHost;", "jc_jvmstat_mh_get_host", "i64", "i64")
	inst(svc, "getScheme", "()Ljava/lang/String;", "jc_jvmstat_service_scheme", "i64")

	util := "sun/jvmstat/monitor/MonitoredVmUtil"
	stat(util, "vmVersion", "(Lsun/jvmstat/monitor/MonitoredVm;)Ljava/lang/String;", "jc_jvmstat_util_vmVersion", "i64", "i64")
	stat(util, "commandLine", "(Lsun/jvmstat/monitor/MonitoredVm;)Ljava/lang/String;", "jc_jvmstat_util_commandLine", "i64", "i64")
	stat(util, "mainArgs", "(Lsun/jvmstat/monitor/MonitoredVm;)Ljava/lang/String;", "jc_jvmstat_util_mainArgs", "i64", "i64")
	stat(util, "mainClass", "(Lsun/jvmstat/monitor/MonitoredVm;Z)Ljava/lang/String;", "jc_jvmstat_util_mainClass", "i64", "i64", "i32")
	stat(util, "jvmArgs", "(Lsun/jvmstat/monitor/MonitoredVm;)Ljava/lang/String;", "jc_jvmstat_util_jvmArgs", "i64", "i64")
	stat(util, "jvmFlags", "(Lsun/jvmstat/monitor/MonitoredVm;)Ljava/lang/String;", "jc_jvmstat_util_jvmFlags", "i64", "i64")
	stat(util, "isAttachable", "(Lsun/jvmstat/monitor/MonitoredVm;)Z", "jc_jvmstat_util_isAttachable", "i32", "i64")

	ve := "sun/jvmstat/monitor/event/VmEvent"
	inst(ve, "<init>", "(Lsun/jvmstat/monitor/MonitoredVm;)V", "jc_jvmstat_vmevent_init", "void", "i64")
	inst(ve, "getMonitoredVm", "()Lsun/jvmstat/monitor/MonitoredVm;", "jc_jvmstat_vmevent_getVm", "i64")
	he := "sun/jvmstat/monitor/event/HostEvent"
	inst(he, "<init>", "(Lsun/jvmstat/monitor/MonitoredHost;)V", "jc_jvmstat_hostevent_init", "void", "i64")
	inst(he, "getMonitoredHost", "()Lsun/jvmstat/monitor/MonitoredHost;", "jc_jvmstat_hostevent_getHost", "i64")
	mse := "sun/jvmstat/monitor/event/MonitorStatusChangeEvent"
	inst(mse, "<init>", "(Lsun/jvmstat/monitor/MonitoredVm;Ljava/util/List;Ljava/util/List;)V", "jc_jvmstat_msce_init", "void", "i64", "i64", "i64")
	inst(mse, "getInserted", "()Ljava/util/List;", "jc_jvmstat_msce_inserted", "i64")
	inst(mse, "getRemoved", "()Ljava/util/List;", "jc_jvmstat_msce_removed", "i64")
	vse := "sun/jvmstat/monitor/event/VmStatusChangeEvent"
	inst(vse, "<init>", "(Lsun/jvmstat/monitor/MonitoredHost;Ljava/util/Set;Ljava/util/Set;Ljava/util/Set;)V", "jc_jvmstat_vsce_init", "void", "i64", "i64", "i64", "i64")
	inst(vse, "getActive", "()Ljava/util/Set;", "jc_jvmstat_vsce_active", "i64")
	inst(vse, "getStarted", "()Ljava/util/Set;", "jc_jvmstat_vsce_started", "i64")
	inst(vse, "getTerminated", "()Ljava/util/Set;", "jc_jvmstat_vsce_terminated", "i64")

	addExtraRuntimeDecl("jc_jvmstat_units_const", "i64", "i32")
	addExtraRuntimeDecl("jc_jvmstat_variability_const", "i64", "i32")
}
