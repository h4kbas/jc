package compile

import "strconv"

// Java Flight Recorder (jdk.jfr) and the FlightRecorderMXBean
// (jdk.management.jfr). Native implementation lives in runtime/jc_jfr.c.

var jfrReq = []string{
	"java/lang/Object", "java/lang/Class", "java/lang/String", "java/lang/Class",
	"java/lang/Enum", "java/lang/Boolean", "java/lang/Integer", "java/lang/Long",
	"java/lang/Double", "java/lang/Number", "java/lang/Throwable", "java/lang/Exception",
	"java/lang/IllegalArgumentException", "java/lang/IllegalStateException",
	"java/lang/UnsupportedOperationException", "java/lang/NullPointerException",
	"java/lang/SecurityException", "java/io/IOException", "java/lang/AutoCloseable",
	"java/io/Closeable", "java/io/InputStream", "java/io/ByteArrayInputStream",
	"java/nio/file/Path", "java/nio/file/Paths",
	"java/time/Instant", "java/time/Duration",
	"java/util/List", "java/util/ArrayList", "java/util/Map", "java/util/HashMap",
	"java/util/Collection", "java/util/Set", "java/util/HashSet",
	"java/lang/management/ManagementFactory", "java/lang/management/PlatformManagedObject",
	"javax/management/ObjectName",
	"jdk/jfr/Event", "jdk/jfr/Recording", "jdk/jfr/RecordingState", "jdk/jfr/EventSettings",
	"jdk/jfr/EventType", "jdk/jfr/ValueDescriptor", "jdk/jfr/AnnotationElement",
	"jdk/jfr/SettingDescriptor", "jdk/jfr/Configuration", "jdk/jfr/FlightRecorder",
	"jdk/jfr/FlightRecorderListener", "jdk/jfr/EventFactory",
	"jdk/jfr/consumer/RecordingFile", "jdk/jfr/consumer/RecordedObject",
	"jdk/jfr/consumer/RecordedEvent", "jdk/jfr/consumer/RecordedClass",
	"jdk/jfr/consumer/RecordedThread", "jdk/jfr/consumer/RecordedStackTrace",
	"jdk/management/jfr/FlightRecorderMXBean", "jdk/management/jfr/FlightRecorderMXBeanImpl",
	"jdk/management/jfr/RecordingInfo", "jdk/management/jfr/ConfigurationInfo",
	"jdk/management/jfr/EventTypeInfo", "jdk/management/jfr/SettingDescriptorInfo",
	"[Ljava/lang/Object;", "[Ljava/lang/String;", "[Ljdk/jfr/Recording;",
	"[Ljdk/jfr/EventType;", "[Ljdk/jfr/ValueDescriptor;", "[Ljdk/jfr/RecordingState;",
}

func init() {
	for name, def := range map[string]builtinDef{
		"jdk/jfr/Event": {
			Name: "jdk/jfr/Event", Super: "java/lang/Object", Size: 64,
			Methods: [][2]string{
				{"<init>", "()V"}, {"begin", "()V"}, {"end", "()V"}, {"commit", "()V"},
				{"isEnabled", "()Z"}, {"shouldCommit", "()Z"}, {"set", "(ILjava/lang/Object;)V"},
			},
		},
		"jdk/jfr/Recording": {
			Name: "jdk/jfr/Recording", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "()V"}, {"<init>", "(Ljava/util/Map;)V"}, {"<init>", "(Ljdk/jfr/Configuration;)V"},
				{"start", "()V"}, {"scheduleStart", "(Ljava/time/Duration;)V"}, {"stop", "()Z"},
				{"getSettings", "()Ljava/util/Map;"}, {"setSettings", "(Ljava/util/Map;)V"},
				{"getSize", "()J"}, {"getStartTime", "()Ljava/time/Instant;"},
				{"getStopTime", "()Ljava/time/Instant;"}, {"getMaxSize", "()J"}, {"setMaxSize", "(J)V"},
				{"getMaxAge", "()Ljava/time/Duration;"}, {"setMaxAge", "(Ljava/time/Duration;)V"},
				{"getDuration", "()Ljava/time/Duration;"}, {"setDuration", "(Ljava/time/Duration;)V"},
				{"getName", "()Ljava/lang/String;"}, {"setName", "(Ljava/lang/String;)V"},
				{"getState", "()Ljdk/jfr/RecordingState;"}, {"close", "()V"},
				{"copy", "(Z)Ljdk/jfr/Recording;"}, {"dump", "(Ljava/nio/file/Path;)V"},
				{"isToDisk", "()Z"}, {"setToDisk", "(Z)V"},
				{"setDestination", "(Ljava/nio/file/Path;)V"},
				{"getDestination", "()Ljava/nio/file/Path;"},
				{"setDumpOnExit", "(Z)V"}, {"getDumpOnExit", "()Z"},
				{"getId", "()J"}, {"getStream", "(Ljava/time/Instant;Ljava/time/Instant;)Ljava/io/InputStream;"},
				{"enable", "(Ljava/lang/String;)Ljdk/jfr/EventSettings;"},
				{"disable", "(Ljava/lang/String;)Ljdk/jfr/EventSettings;"},
				{"enable", "(Ljava/lang/Class;)Ljdk/jfr/EventSettings;"},
				{"disable", "(Ljava/lang/Class;)Ljdk/jfr/EventSettings;"},
			},
		},
		"jdk/jfr/RecordingState": {
			Name: "jdk/jfr/RecordingState", Super: "java/lang/Enum", Size: 24,
			Methods: [][2]string{
				{"values", "()[Ljdk/jfr/RecordingState;"},
				{"valueOf", "(Ljava/lang/String;)Ljdk/jfr/RecordingState;"},
				{"name", "()Ljava/lang/String;"}, {"toString", "()Ljava/lang/String;"},
				{"ordinal", "()I"},
			},
		},
		"jdk/jfr/EventSettings": {
			Name: "jdk/jfr/EventSettings", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"with", "(Ljava/lang/String;Ljava/lang/String;)Ljdk/jfr/EventSettings;"},
				{"withThreshold", "(Ljava/time/Duration;)Ljdk/jfr/EventSettings;"},
				{"withoutThreshold", "()Ljdk/jfr/EventSettings;"},
				{"withPeriod", "(Ljava/time/Duration;)Ljdk/jfr/EventSettings;"},
				{"withStackTrace", "()Ljdk/jfr/EventSettings;"},
				{"withoutStackTrace", "()Ljdk/jfr/EventSettings;"},
			},
		},
		"jdk/jfr/EventType": {
			Name: "jdk/jfr/EventType", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"getFields", "()Ljava/util/List;"}, {"getField", "(Ljava/lang/String;)Ljdk/jfr/ValueDescriptor;"},
				{"getName", "()Ljava/lang/String;"}, {"getLabel", "()Ljava/lang/String;"},
				{"getDescription", "()Ljava/lang/String;"}, {"getId", "()J"},
				{"getCategoryNames", "()Ljava/util/List;"}, {"isEnabled", "()Z"},
				{"getAnnotationElements", "()Ljava/util/List;"},
				{"getSettingDescriptors", "()Ljava/util/List;"},
				{"getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;"},
				{"getEventType", "(Ljava/lang/Class;)Ljdk/jfr/EventType;"},
			},
		},
		"jdk/jfr/ValueDescriptor": {
			Name: "jdk/jfr/ValueDescriptor", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "(Ljava/lang/Class;Ljava/lang/String;)V"},
				{"<init>", "(Ljava/lang/Class;Ljava/lang/String;Ljava/util/List;)V"},
				{"getLabel", "()Ljava/lang/String;"}, {"getName", "()Ljava/lang/String;"},
				{"getDescription", "()Ljava/lang/String;"}, {"getContentType", "()Ljava/lang/String;"},
				{"getTypeName", "()Ljava/lang/String;"}, {"getTypeId", "()J"},
				{"isArray", "()Z"}, {"getFields", "()Ljava/util/List;"},
				{"getAnnotationElements", "()Ljava/util/List;"},
				{"getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;"},
			},
		},
		"jdk/jfr/AnnotationElement": {
			Name: "jdk/jfr/AnnotationElement", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "(Ljava/lang/Class;)V"},
				{"<init>", "(Ljava/lang/Class;Ljava/lang/Object;)V"},
				{"<init>", "(Ljava/lang/Class;Ljava/util/Map;)V"},
				{"getValues", "()Ljava/util/List;"}, {"getValueDescriptors", "()Ljava/util/List;"},
				{"getAnnotationElements", "()Ljava/util/List;"}, {"getTypeName", "()Ljava/lang/String;"},
				{"getValue", "(Ljava/lang/String;)Ljava/lang/Object;"}, {"hasValue", "(Ljava/lang/String;)Z"},
				{"getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;"},
				{"getTypeId", "()J"},
			},
		},
		"jdk/jfr/SettingDescriptor": {
			Name: "jdk/jfr/SettingDescriptor", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"getName", "()Ljava/lang/String;"}, {"getLabel", "()Ljava/lang/String;"},
				{"getDescription", "()Ljava/lang/String;"}, {"getContentType", "()Ljava/lang/String;"},
				{"getTypeName", "()Ljava/lang/String;"}, {"getTypeId", "()J"},
				{"getDefaultValue", "()Ljava/lang/String;"},
				{"getAnnotationElements", "()Ljava/util/List;"},
				{"getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;"},
			},
		},
		"jdk/jfr/Configuration": {
			Name: "jdk/jfr/Configuration", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"getSettings", "()Ljava/util/Map;"}, {"getName", "()Ljava/lang/String;"},
				{"getLabel", "()Ljava/lang/String;"}, {"getDescription", "()Ljava/lang/String;"},
				{"getProvider", "()Ljava/lang/String;"}, {"getContents", "()Ljava/lang/String;"},
				{"create", "(Ljava/nio/file/Path;)Ljdk/jfr/Configuration;"},
				{"create", "(Ljava/io/Reader;)Ljdk/jfr/Configuration;"},
				{"getConfiguration", "(Ljava/lang/String;)Ljdk/jfr/Configuration;"},
				{"getConfigurations", "()Ljava/util/List;"},
			},
		},
		"jdk/jfr/FlightRecorder": {
			Name: "jdk/jfr/FlightRecorder", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"getFlightRecorder", "()Ljdk/jfr/FlightRecorder;"},
				{"getRecordings", "()Ljava/util/List;"},
				{"takeSnapshot", "()Ljdk/jfr/Recording;"},
				{"register", "(Ljava/lang/Class;)V"}, {"unregister", "(Ljava/lang/Class;)V"},
				{"addPeriodicEvent", "(Ljava/lang/Class;Ljava/lang/Runnable;)V"},
				{"removePeriodicEvent", "(Ljava/lang/Runnable;)Z"},
				{"getEventTypes", "()Ljava/util/List;"},
				{"addListener", "(Ljdk/jfr/FlightRecorderListener;)V"},
				{"removeListener", "(Ljdk/jfr/FlightRecorderListener;)Z"},
				{"isAvailable", "()Z"}, {"isInitialized", "()Z"},
			},
		},
		"jdk/jfr/FlightRecorderListener": {
			Name: "jdk/jfr/FlightRecorderListener", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"recorderInitialized", "(Ljdk/jfr/FlightRecorder;)V"},
				{"recordingStateChanged", "(Ljdk/jfr/Recording;)V"},
			},
		},
		"jdk/jfr/EventFactory": {
			Name: "jdk/jfr/EventFactory", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"create", "(Ljava/util/List;Ljava/util/List;)Ljdk/jfr/EventFactory;"},
				{"newEvent", "()Ljdk/jfr/Event;"}, {"getEventType", "()Ljdk/jfr/EventType;"},
				{"register", "()V"}, {"unregister", "()V"},
			},
		},
		"jdk/jfr/Name": {
			Name: "jdk/jfr/Name", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"value", "()Ljava/lang/String;"}},
		},
		"jdk/jfr/Label": {
			Name: "jdk/jfr/Label", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"value", "()Ljava/lang/String;"}},
		},
		"jdk/jfr/Description": {
			Name: "jdk/jfr/Description", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"value", "()Ljava/lang/String;"}},
		},
		"jdk/jfr/Category": {
			Name: "jdk/jfr/Category", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"value", "()[Ljava/lang/String;"}},
		},
		"jdk/jfr/Enabled": {
			Name: "jdk/jfr/Enabled", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"value", "()Z"}},
		},
		"jdk/jfr/StackTrace": {
			Name: "jdk/jfr/StackTrace", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"value", "()Z"}},
		},
		"jdk/jfr/Threshold": {
			Name: "jdk/jfr/Threshold", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"value", "()Ljava/lang/String;"}},
		},
		"jdk/jfr/Period": {
			Name: "jdk/jfr/Period", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"value", "()Ljava/lang/String;"}},
		},
		"jdk/jfr/ContentType": {
			Name: "jdk/jfr/ContentType", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"value", "()Ljava/lang/String;"}},
		},
		"jdk/jfr/Timestamp": {
			Name: "jdk/jfr/Timestamp", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"value", "()Ljava/lang/String;"}},
		},
		"jdk/jfr/consumer/RecordingFile": {
			Name: "jdk/jfr/consumer/RecordingFile", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "(Ljava/nio/file/Path;)V"},
				{"readEvent", "()Ljdk/jfr/consumer/RecordedEvent;"},
				{"hasMoreEvents", "()Z"},
				{"readEventTypes", "()Ljava/util/List;"},
				{"close", "()V"},
				{"readAllEvents", "(Ljava/nio/file/Path;)Ljava/util/List;"},
			},
		},
		"jdk/jfr/consumer/RecordedObject": {
			Name: "jdk/jfr/consumer/RecordedObject", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"hasField", "(Ljava/lang/String;)Z"},
				{"getFields", "()Ljava/util/List;"},
				{"getValue", "(Ljava/lang/String;)Ljava/lang/Object;"},
				{"getBoolean", "(Ljava/lang/String;)Z"}, {"getByte", "(Ljava/lang/String;)B"},
				{"getChar", "(Ljava/lang/String;)C"}, {"getShort", "(Ljava/lang/String;)S"},
				{"getInt", "(Ljava/lang/String;)I"}, {"getFloat", "(Ljava/lang/String;)F"},
				{"getLong", "(Ljava/lang/String;)J"}, {"getDouble", "(Ljava/lang/String;)D"},
				{"getString", "(Ljava/lang/String;)Ljava/lang/String;"},
				{"getDuration", "(Ljava/lang/String;)Ljava/time/Duration;"},
				{"getInstant", "(Ljava/lang/String;)Ljava/time/Instant;"},
				{"getClass", "(Ljava/lang/String;)Ljdk/jfr/consumer/RecordedClass;"},
				{"getThread", "(Ljava/lang/String;)Ljdk/jfr/consumer/RecordedThread;"},
				{"toString", "()Ljava/lang/String;"},
			},
		},
		"jdk/jfr/consumer/RecordedEvent": {
			Name: "jdk/jfr/consumer/RecordedEvent", Super: "jdk/jfr/consumer/RecordedObject", Size: 16,
			Methods: [][2]string{
				{"getStartTime", "()Ljava/time/Instant;"},
				{"getEndTime", "()Ljava/time/Instant;"},
				{"getDuration", "()Ljava/time/Duration;"},
				{"getEventType", "()Ljdk/jfr/EventType;"},
				{"getFields", "()Ljava/util/List;"},
			},
		},
		"jdk/jfr/consumer/RecordedClass": {
			Name: "jdk/jfr/consumer/RecordedClass", Super: "jdk/jfr/consumer/RecordedObject", Size: 16,
			Methods: [][2]string{
				{"getName", "()Ljava/lang/String;"}, {"getId", "()J"},
				{"getModifiers", "()I"},
			},
		},
		"jdk/jfr/consumer/RecordedThread": {
			Name: "jdk/jfr/consumer/RecordedThread", Super: "jdk/jfr/consumer/RecordedObject", Size: 16,
			Methods: [][2]string{
				{"getJavaName", "()Ljava/lang/String;"}, {"getOSName", "()Ljava/lang/String;"},
				{"getId", "()J"}, {"getJavaThreadId", "()J"},
			},
		},
		"jdk/jfr/consumer/RecordedStackTrace": {
			Name: "jdk/jfr/consumer/RecordedStackTrace", Super: "jdk/jfr/consumer/RecordedObject", Size: 16,
			Methods: [][2]string{{"getFrames", "()Ljava/util/List;"}},
		},
		"jdk/management/jfr/FlightRecorderMXBean": {
			Name: "jdk/management/jfr/FlightRecorderMXBean", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"newRecording", "()J"}, {"takeSnapshot", "()J"}, {"cloneRecording", "(JZ)J"},
				{"startRecording", "(J)V"}, {"stopRecording", "(J)Z"}, {"closeRecording", "(J)V"},
				{"openStream", "(JLjava/util/Map;)J"}, {"closeStream", "(J)V"}, {"readStream", "(J)[B"},
				{"getRecordingOptions", "(J)Ljava/util/Map;"}, {"getRecordingSettings", "(J)Ljava/util/Map;"},
				{"setConfiguration", "(JLjava/lang/String;)V"},
				{"setPredefinedConfiguration", "(JLjava/lang/String;)V"},
				{"setRecordingSettings", "(JLjava/util/Map;)V"},
				{"setRecordingOptions", "(JLjava/util/Map;)V"},
				{"getRecordings", "()Ljava/util/List;"}, {"getConfigurations", "()Ljava/util/List;"},
				{"getEventTypes", "()Ljava/util/List;"}, {"copyTo", "(JLjava/lang/String;)V"},
				{"getObjectName", "()Ljavax/management/ObjectName;"},
			},
		},
		"jdk/management/jfr/FlightRecorderMXBeanImpl": {
			Name: "jdk/management/jfr/FlightRecorderMXBeanImpl", Super: "java/lang/Object", Size: 16,
		},
		"jdk/management/jfr/RecordingInfo": {
			Name: "jdk/management/jfr/RecordingInfo", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"getName", "()Ljava/lang/String;"}, {"getId", "()J"},
				{"getDumpOnExit", "()Z"}, {"getMaxAge", "()J"}, {"getMaxSize", "()J"},
				{"getState", "()Ljava/lang/String;"}, {"getStartTime", "()J"},
				{"getStopTime", "()J"}, {"getSettings", "()Ljava/util/Map;"},
				{"getDestination", "()Ljava/lang/String;"}, {"getSize", "()J"},
				{"isToDisk", "()Z"}, {"getDuration", "()J"}, {"toString", "()Ljava/lang/String;"},
			},
		},
		"jdk/management/jfr/ConfigurationInfo": {
			Name: "jdk/management/jfr/ConfigurationInfo", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"getName", "()Ljava/lang/String;"}, {"getLabel", "()Ljava/lang/String;"},
				{"getDescription", "()Ljava/lang/String;"}, {"getProvider", "()Ljava/lang/String;"},
				{"getSettings", "()Ljava/util/Map;"}, {"toString", "()Ljava/lang/String;"},
			},
		},
		"jdk/management/jfr/EventTypeInfo": {
			Name: "jdk/management/jfr/EventTypeInfo", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"getLabel", "()Ljava/lang/String;"}, {"getCategoryNames", "()Ljava/util/List;"},
				{"getId", "()J"}, {"getName", "()Ljava/lang/String;"},
				{"getDescription", "()Ljava/lang/String;"},
				{"getSettingDescriptors", "()Ljava/util/List;"}, {"toString", "()Ljava/lang/String;"},
			},
		},
		"jdk/management/jfr/SettingDescriptorInfo": {
			Name: "jdk/management/jfr/SettingDescriptorInfo", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"getName", "()Ljava/lang/String;"}, {"getLabel", "()Ljava/lang/String;"},
				{"getDescription", "()Ljava/lang/String;"}, {"getTypeName", "()Ljava/lang/String;"},
				{"getDefaultValue", "()Ljava/lang/String;"}, {"toString", "()Ljava/lang/String;"},
			},
		},
	} {
		builtinDefs[name] = def
	}
	builtinIfaces["jdk/jfr/consumer/RecordedEvent"] = []string{}
	builtinIfaces["jdk/jfr/consumer/RecordedClass"] = []string{}
	builtinIfaces["jdk/jfr/consumer/RecordedThread"] = []string{}
	builtinIfaces["jdk/management/jfr/FlightRecorderMXBeanImpl"] = []string{"jdk/management/jfr/FlightRecorderMXBean", "java/lang/management/PlatformManagedObject"}

	// Enum constants.
	for i, n := range []string{"NEW", "DELAYED", "RUNNING", "STOPPED", "CLOSED"} {
		staticKinds["jdk/jfr/RecordingState."+n] = fmtInt("jfr_enum_0_", i)
	}
	staticKinds["jdk/management/jfr/FlightRecorderMXBean.MXBEAN_NAME"] = "jfr_const_0"

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if len(in.Requires) == 0 {
			in.Requires = jfrReq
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

	// Event
	ev := "jdk/jfr/Event"
	inst(ev, "<init>", "()V", "jc_jfr_event_init", "void")
	inst(ev, "begin", "()V", "jc_jfr_event_begin", "void")
	inst(ev, "end", "()V", "jc_jfr_event_end", "void")
	inst(ev, "commit", "()V", "jc_jfr_event_commit", "void")
	inst(ev, "isEnabled", "()Z", "jc_jfr_event_isEnabled", "i32")
	inst(ev, "shouldCommit", "()Z", "jc_jfr_event_shouldCommit", "i32")
	inst(ev, "set", "(ILjava/lang/Object;)V", "jc_jfr_event_set", "void", "i32", "i64")

	// Recording
	rec := "jdk/jfr/Recording"
	inst(rec, "<init>", "()V", "jc_jfr_rec_init", "void")
	inst(rec, "<init>", "(Ljava/util/Map;)V", "jc_jfr_rec_init_map", "void", "i64")
	inst(rec, "<init>", "(Ljdk/jfr/Configuration;)V", "jc_jfr_rec_init_conf", "void", "i64")
	inst(rec, "start", "()V", "jc_jfr_rec_start", "void")
	inst(rec, "scheduleStart", "(Ljava/time/Duration;)V", "jc_jfr_rec_start", "void", "i64")
	inst(rec, "stop", "()Z", "jc_jfr_rec_stop", "i32")
	inst(rec, "getSettings", "()Ljava/util/Map;", "jc_jfr_rec_getSettings", "i64")
	inst(rec, "setSettings", "(Ljava/util/Map;)V", "jc_jfr_rec_setSettings", "void", "i64")
	inst(rec, "getSize", "()J", "jc_jfr_rec_getSize", "i64")
	inst(rec, "getStartTime", "()Ljava/time/Instant;", "jc_jfr_rec_getStartTime", "i64")
	inst(rec, "getStopTime", "()Ljava/time/Instant;", "jc_jfr_rec_getStopTime", "i64")
	inst(rec, "getMaxSize", "()J", "jc_jfr_rec_getMaxSize", "i64")
	inst(rec, "setMaxSize", "(J)V", "jc_jfr_rec_setMaxSize", "void", "i64")
	inst(rec, "getMaxAge", "()Ljava/time/Duration;", "jc_jfr_rec_getMaxAge", "i64")
	inst(rec, "setMaxAge", "(Ljava/time/Duration;)V", "jc_jfr_rec_setMaxAge", "void", "i64")
	inst(rec, "getDuration", "()Ljava/time/Duration;", "jc_jfr_rec_getDuration", "i64")
	inst(rec, "setDuration", "(Ljava/time/Duration;)V", "jc_jfr_rec_setDuration", "void", "i64")
	inst(rec, "getName", "()Ljava/lang/String;", "jc_jfr_rec_getName", "i64")
	inst(rec, "setName", "(Ljava/lang/String;)V", "jc_jfr_rec_setName", "void", "i64")
	inst(rec, "getState", "()Ljdk/jfr/RecordingState;", "jc_jfr_rec_getState", "i64")
	inst(rec, "close", "()V", "jc_jfr_rec_close", "void")
	inst(rec, "copy", "(Z)Ljdk/jfr/Recording;", "jc_jfr_rec_copy", "i64", "i32")
	inst(rec, "dump", "(Ljava/nio/file/Path;)V", "jc_jfr_rec_dump", "void", "i64")
	inst(rec, "isToDisk", "()Z", "jc_jfr_rec_isToDisk", "i32")
	inst(rec, "setToDisk", "(Z)V", "jc_jfr_rec_setToDisk", "void", "i32")
	inst(rec, "setDestination", "(Ljava/nio/file/Path;)V", "jc_jfr_rec_setDestination", "void", "i64")
	inst(rec, "getDestination", "()Ljava/nio/file/Path;", "jc_jfr_rec_getDestination", "i64")
	inst(rec, "setDumpOnExit", "(Z)V", "jc_jfr_rec_setDumpOnExit", "void", "i32")
	inst(rec, "getDumpOnExit", "()Z", "jc_jfr_rec_getDumpOnExit", "i32")
	inst(rec, "getId", "()J", "jc_jfr_rec_getId", "i64")
	inst(rec, "getStream", "(Ljava/time/Instant;Ljava/time/Instant;)Ljava/io/InputStream;", "jc_jfr_rec_getStream", "i64", "i64", "i64")
	inst(rec, "enable", "(Ljava/lang/String;)Ljdk/jfr/EventSettings;", "jc_jfr_rec_enableName", "i64", "i64")
	inst(rec, "disable", "(Ljava/lang/String;)Ljdk/jfr/EventSettings;", "jc_jfr_rec_disableName", "i64", "i64")
	inst(rec, "enable", "(Ljava/lang/Class;)Ljdk/jfr/EventSettings;", "jc_jfr_rec_enableClass", "i64", "i64")
	inst(rec, "disable", "(Ljava/lang/Class;)Ljdk/jfr/EventSettings;", "jc_jfr_rec_disableClass", "i64", "i64")

	// EventSettings
	es := "jdk/jfr/EventSettings"
	inst(es, "with", "(Ljava/lang/String;Ljava/lang/String;)Ljdk/jfr/EventSettings;", "jc_jfr_es_with", "i64", "i64", "i64")
	inst(es, "withThreshold", "(Ljava/time/Duration;)Ljdk/jfr/EventSettings;", "jc_jfr_es_withDur", "i64", "i64")
	inst(es, "withoutThreshold", "()Ljdk/jfr/EventSettings;", "jc_jfr_es_withoutThreshold", "i64")
	inst(es, "withPeriod", "(Ljava/time/Duration;)Ljdk/jfr/EventSettings;", "jc_jfr_es_withDur", "i64", "i64")
	inst(es, "withStackTrace", "()Ljdk/jfr/EventSettings;", "jc_jfr_es_withStack", "i64")
	inst(es, "withoutStackTrace", "()Ljdk/jfr/EventSettings;", "jc_jfr_es_withoutStack", "i64")

	// RecordingState enum
	rs := "jdk/jfr/RecordingState"
	stat(rs, "values", "()[Ljdk/jfr/RecordingState;", "jc_jfr_enum_values", "i64")
	stat(rs, "valueOf", "(Ljava/lang/String;)Ljdk/jfr/RecordingState;", "jc_jfr_enum_valueOf", "i64", "i64")
	for _, m := range [][3]string{{"name", "()Ljava/lang/String;", "jc_enum_name"}, {"toString", "()Ljava/lang/String;", "jc_enum_name"}, {"ordinal", "()I", "jc_enum_ordinal"}} {
		if m[2] == "jc_enum_ordinal" {
			inst(rs, m[0], m[1], m[2], "i32")
		} else {
			inst(rs, m[0], m[1], m[2], "i64")
		}
	}

	// EventType
	et := "jdk/jfr/EventType"
	inst(et, "getFields", "()Ljava/util/List;", "jc_jfr_et_getFields", "i64")
	inst(et, "getField", "(Ljava/lang/String;)Ljdk/jfr/ValueDescriptor;", "jc_jfr_et_getField", "i64", "i64")
	inst(et, "getName", "()Ljava/lang/String;", "jc_jfr_et_getName", "i64")
	inst(et, "getLabel", "()Ljava/lang/String;", "jc_jfr_et_getLabel", "i64")
	inst(et, "getDescription", "()Ljava/lang/String;", "jc_jfr_et_getDescription", "i64")
	inst(et, "getId", "()J", "jc_jfr_et_getId", "i64")
	inst(et, "getCategoryNames", "()Ljava/util/List;", "jc_jfr_et_getCategories", "i64")
	inst(et, "isEnabled", "()Z", "jc_jfr_et_isEnabled", "i32")
	inst(et, "getAnnotationElements", "()Ljava/util/List;", "jc_jfr_empty_list", "i64")
	inst(et, "getSettingDescriptors", "()Ljava/util/List;", "jc_jfr_empty_list", "i64")
	inst(et, "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", "jc_jfr_null", "i64", "i64")
	stat(et, "getEventType", "(Ljava/lang/Class;)Ljdk/jfr/EventType;", "jc_jfr_et_forClass", "i64", "i64")
	for _, m := range [][2]string{
		{"getLabel", "jc_jfr_vd_getLabel"}, {"getName", "jc_jfr_vd_getName"},
		{"getDescription", "jc_jfr_vd_getDescription"}, {"getContentType", "jc_jfr_vd_getContentType"},
		{"getTypeName", "jc_jfr_vd_getTypeName"},
	} {
		inst("jdk/jfr/ValueDescriptor", m[0], "()Ljava/lang/String;", m[1], "i64")
	}
	inst("jdk/jfr/ValueDescriptor", "<init>", "(Ljava/lang/Class;Ljava/lang/String;)V", "jc_jfr_vd_init", "void", "i64", "i64")
	inst("jdk/jfr/ValueDescriptor", "<init>", "(Ljava/lang/Class;Ljava/lang/String;Ljava/util/List;)V", "jc_jfr_vd_init", "void", "i64", "i64")
	inst("jdk/jfr/ValueDescriptor", "getTypeId", "()J", "jc_jfr_vd_getTypeId", "i64")
	inst("jdk/jfr/ValueDescriptor", "isArray", "()Z", "jc_jfr_vd_isArray", "i32")
	inst("jdk/jfr/ValueDescriptor", "getFields", "()Ljava/util/List;", "jc_jfr_empty_list", "i64")
	inst("jdk/jfr/ValueDescriptor", "getAnnotationElements", "()Ljava/util/List;", "jc_jfr_empty_list", "i64")
	inst("jdk/jfr/ValueDescriptor", "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", "jc_jfr_null", "i64", "i64")

	// AnnotationElement / SettingDescriptor minimal
	ae := "jdk/jfr/AnnotationElement"
	inst(ae, "<init>", "(Ljava/lang/Class;)V", "jc_jfr_ae_init", "void", "i64")
	inst(ae, "<init>", "(Ljava/lang/Class;Ljava/lang/Object;)V", "jc_jfr_ae_init", "void", "i64", "i64")
	inst(ae, "<init>", "(Ljava/lang/Class;Ljava/util/Map;)V", "jc_jfr_ae_init", "void", "i64", "i64")
	inst(ae, "getValues", "()Ljava/util/List;", "jc_jfr_empty_list", "i64")
	inst(ae, "getValueDescriptors", "()Ljava/util/List;", "jc_jfr_empty_list", "i64")
	inst(ae, "getAnnotationElements", "()Ljava/util/List;", "jc_jfr_empty_list", "i64")
	inst(ae, "getTypeName", "()Ljava/lang/String;", "jc_jfr_ae_getTypeName", "i64")
	inst(ae, "getValue", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_jfr_null", "i64", "i64")
	inst(ae, "hasValue", "(Ljava/lang/String;)Z", "jc_jfr_false", "i32", "i64")
	inst(ae, "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", "jc_jfr_null", "i64", "i64")
	inst(ae, "getTypeId", "()J", "jc_jfr_zero", "i64")
	sd := "jdk/jfr/SettingDescriptor"
	for _, m := range [][2]string{
		{"getName", "jc_jfr_sd_getName"}, {"getLabel", "jc_jfr_sd_getLabel"},
		{"getDescription", "jc_jfr_sd_getDescription"}, {"getContentType", "jc_jfr_sd_getContentType"},
		{"getTypeName", "jc_jfr_sd_getTypeName"}, {"getDefaultValue", "jc_jfr_sd_getDefault"},
	} {
		inst(sd, m[0], "()Ljava/lang/String;", m[1], "i64")
	}
	inst(sd, "getTypeId", "()J", "jc_jfr_zero", "i64")
	inst(sd, "getAnnotationElements", "()Ljava/util/List;", "jc_jfr_empty_list", "i64")
	inst(sd, "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", "jc_jfr_null", "i64", "i64")

	// Configuration
	cfg := "jdk/jfr/Configuration"
	inst(cfg, "getSettings", "()Ljava/util/Map;", "jc_jfr_conf_getSettings", "i64")
	inst(cfg, "getName", "()Ljava/lang/String;", "jc_jfr_conf_getName", "i64")
	inst(cfg, "getLabel", "()Ljava/lang/String;", "jc_jfr_conf_getLabel", "i64")
	inst(cfg, "getDescription", "()Ljava/lang/String;", "jc_jfr_conf_getDescription", "i64")
	inst(cfg, "getProvider", "()Ljava/lang/String;", "jc_jfr_conf_getProvider", "i64")
	inst(cfg, "getContents", "()Ljava/lang/String;", "jc_jfr_conf_getContents", "i64")
	stat(cfg, "create", "(Ljava/nio/file/Path;)Ljdk/jfr/Configuration;", "jc_jfr_conf_create_path", "i64", "i64")
	stat(cfg, "create", "(Ljava/io/Reader;)Ljdk/jfr/Configuration;", "jc_jfr_conf_create_reader", "i64", "i64")
	stat(cfg, "getConfiguration", "(Ljava/lang/String;)Ljdk/jfr/Configuration;", "jc_jfr_conf_get", "i64", "i64")
	stat(cfg, "getConfigurations", "()Ljava/util/List;", "jc_jfr_conf_list", "i64")

	// FlightRecorder
	fr := "jdk/jfr/FlightRecorder"
	stat(fr, "getFlightRecorder", "()Ljdk/jfr/FlightRecorder;", "jc_jfr_fr_get", "i64")
	inst(fr, "getRecordings", "()Ljava/util/List;", "jc_jfr_fr_recordings", "i64")
	inst(fr, "takeSnapshot", "()Ljdk/jfr/Recording;", "jc_jfr_fr_snapshot", "i64")
	stat(fr, "register", "(Ljava/lang/Class;)V", "jc_jfr_fr_register", "void", "i64")
	stat(fr, "unregister", "(Ljava/lang/Class;)V", "jc_jfr_fr_unregister", "void", "i64")
	stat(fr, "addPeriodicEvent", "(Ljava/lang/Class;Ljava/lang/Runnable;)V", "jc_jfr_fr_noop2", "void", "i64", "i64")
	stat(fr, "removePeriodicEvent", "(Ljava/lang/Runnable;)Z", "jc_jfr_fr_false1", "i32", "i64")
	inst(fr, "getEventTypes", "()Ljava/util/List;", "jc_jfr_fr_eventTypes", "i64")
	stat(fr, "addListener", "(Ljdk/jfr/FlightRecorderListener;)V", "jc_jfr_fr_addListener", "void", "i64")
	stat(fr, "removeListener", "(Ljdk/jfr/FlightRecorderListener;)Z", "jc_jfr_fr_removeListener", "i32", "i64")
	stat(fr, "isAvailable", "()Z", "jc_jfr_true", "i32")
	stat(fr, "isInitialized", "()Z", "jc_jfr_true", "i32")

	// EventFactory
	ef := "jdk/jfr/EventFactory"
	stat(ef, "create", "(Ljava/util/List;Ljava/util/List;)Ljdk/jfr/EventFactory;", "jc_jfr_ef_create", "i64", "i64", "i64")
	inst(ef, "newEvent", "()Ljdk/jfr/Event;", "jc_jfr_ef_newEvent", "i64")
	inst(ef, "getEventType", "()Ljdk/jfr/EventType;", "jc_jfr_ef_eventType", "i64")
	inst(ef, "register", "()V", "jc_jfr_ef_register", "void")
	inst(ef, "unregister", "()V", "jc_jfr_ef_unregister", "void")

	// consumer RecordingFile
	rf := "jdk/jfr/consumer/RecordingFile"
	inst(rf, "<init>", "(Ljava/nio/file/Path;)V", "jc_jfr_rf_init", "void", "i64")
	inst(rf, "readEvent", "()Ljdk/jfr/consumer/RecordedEvent;", "jc_jfr_rf_readEvent", "i64")
	inst(rf, "hasMoreEvents", "()Z", "jc_jfr_rf_hasMore", "i32")
	inst(rf, "readEventTypes", "()Ljava/util/List;", "jc_jfr_rf_eventTypes", "i64")
	inst(rf, "close", "()V", "jc_jfr_rf_close", "void")
	stat(rf, "readAllEvents", "(Ljava/nio/file/Path;)Ljava/util/List;", "jc_jfr_readAllEvents", "i64", "i64")
	ro := "jdk/jfr/consumer/RecordedObject"
	inst(ro, "hasField", "(Ljava/lang/String;)Z", "jc_jfr_re_hasField", "i32", "i64")
	inst(ro, "getFields", "()Ljava/util/List;", "jc_jfr_re_getFields", "i64")
	inst(ro, "getValue", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_jfr_re_getValue", "i64", "i64")
	for _, m := range []struct{ owner, name, desc, sym, ret string }{
		{ro, "getBoolean", "(Ljava/lang/String;)Z", "jc_jfr_re_getBoolean", "i32"},
		{ro, "getByte", "(Ljava/lang/String;)B", "jc_jfr_re_getByte", "i32"},
		{ro, "getChar", "(Ljava/lang/String;)C", "jc_jfr_re_getChar", "i32"},
		{ro, "getShort", "(Ljava/lang/String;)S", "jc_jfr_re_getShort", "i32"},
		{ro, "getInt", "(Ljava/lang/String;)I", "jc_jfr_re_getInt", "i32"},
		{ro, "getFloat", "(Ljava/lang/String;)F", "jc_jfr_re_getFloat", "i64"},
		{ro, "getLong", "(Ljava/lang/String;)J", "jc_jfr_re_getLong", "i64"},
		{ro, "getDouble", "(Ljava/lang/String;)D", "jc_jfr_re_getDouble", "i64"},
		{ro, "getString", "(Ljava/lang/String;)Ljava/lang/String;", "jc_jfr_re_getString", "i64"},
		{ro, "getDuration", "(Ljava/lang/String;)Ljava/time/Duration;", "jc_jfr_re_getDuration", "i64"},
		{ro, "getInstant", "(Ljava/lang/String;)Ljava/time/Instant;", "jc_jfr_re_getInstant", "i64"},
		{ro, "getClass", "(Ljava/lang/String;)Ljdk/jfr/consumer/RecordedClass;", "jc_jfr_re_getClass", "i64"},
		{ro, "getThread", "(Ljava/lang/String;)Ljdk/jfr/consumer/RecordedThread;", "jc_jfr_re_getThread", "i64"},
	} {
		inst(m.owner, m.name, m.desc, m.sym, m.ret, "i64")
	}
	inst(ro, "toString", "()Ljava/lang/String;", "jc_jfr_re_toString", "i64")
	re := "jdk/jfr/consumer/RecordedEvent"
	inst(re, "getStartTime", "()Ljava/time/Instant;", "jc_jfr_re_getStartTime", "i64")
	inst(re, "getEndTime", "()Ljava/time/Instant;", "jc_jfr_re_getEndTime", "i64")
	inst(re, "getDuration", "()Ljava/time/Duration;", "jc_jfr_re_getDurationAll", "i64")
	inst(re, "getEventType", "()Ljdk/jfr/EventType;", "jc_jfr_re_getEventType", "i64")
	inst(re, "getFields", "()Ljava/util/List;", "jc_jfr_re_getFields", "i64")
	rc := "jdk/jfr/consumer/RecordedClass"
	inst(rc, "getName", "()Ljava/lang/String;", "jc_jfr_rc_getName", "i64")
	inst(rc, "getId", "()J", "jc_jfr_rc_getId", "i64")
	inst(rc, "getModifiers", "()I", "jc_jfr_rc_getModifiers", "i32")
	rt := "jdk/jfr/consumer/RecordedThread"
	inst(rt, "getJavaName", "()Ljava/lang/String;", "jc_jfr_re_getString", "i64", "i64")
	inst(rt, "getOSName", "()Ljava/lang/String;", "jc_jfr_re_getString", "i64", "i64")
	inst(rt, "getId", "()J", "jc_jfr_re_getLong", "i64", "i64")
	inst(rt, "getJavaThreadId", "()J", "jc_jfr_re_getLong", "i64", "i64")
	inst("jdk/jfr/consumer/RecordedStackTrace", "getFrames", "()Ljava/util/List;", "jc_jfr_empty_list", "i64")

	// management JFR MXBean / info objects.
	mx := "jdk/management/jfr/FlightRecorderMXBean"
	mxi := "jdk/management/jfr/FlightRecorderMXBeanImpl"
	for _, o := range []string{mx, mxi} {
		inst(o, "newRecording", "()J", "jc_jfr_mx_newRecording", "i64")
		inst(o, "takeSnapshot", "()J", "jc_jfr_mx_takeSnapshot", "i64")
		inst(o, "cloneRecording", "(JZ)J", "jc_jfr_mx_clone", "i64", "i64", "i32")
		inst(o, "startRecording", "(J)V", "jc_jfr_mx_start", "void", "i64")
		inst(o, "stopRecording", "(J)Z", "jc_jfr_mx_stop", "i32", "i64")
		inst(o, "closeRecording", "(J)V", "jc_jfr_mx_close", "void", "i64")
		inst(o, "openStream", "(JLjava/util/Map;)J", "jc_jfr_mx_openStream", "i64", "i64", "i64")
		inst(o, "closeStream", "(J)V", "jc_jfr_mx_closeStream", "void", "i64")
		inst(o, "readStream", "(J)[B", "jc_jfr_mx_readStream", "i64", "i64")
		inst(o, "getRecordingOptions", "(J)Ljava/util/Map;", "jc_jfr_mx_options", "i64", "i64")
		inst(o, "getRecordingSettings", "(J)Ljava/util/Map;", "jc_jfr_mx_settings", "i64", "i64")
		inst(o, "setConfiguration", "(JLjava/lang/String;)V", "jc_jfr_mx_setConf", "void", "i64", "i64")
		inst(o, "setPredefinedConfiguration", "(JLjava/lang/String;)V", "jc_jfr_mx_setConf", "void", "i64", "i64")
		inst(o, "setRecordingSettings", "(JLjava/util/Map;)V", "jc_jfr_mx_setSettings", "void", "i64", "i64")
		inst(o, "setRecordingOptions", "(JLjava/util/Map;)V", "jc_jfr_mx_setOptions", "void", "i64", "i64")
		inst(o, "getRecordings", "()Ljava/util/List;", "jc_jfr_mx_recordings", "i64")
		inst(o, "getConfigurations", "()Ljava/util/List;", "jc_jfr_conf_list", "i64")
		inst(o, "getEventTypes", "()Ljava/util/List;", "jc_jfr_fr_eventTypes", "i64")
		inst(o, "copyTo", "(JLjava/lang/String;)V", "jc_jfr_mx_copyTo", "void", "i64", "i64")
		inst(o, "getObjectName", "()Ljavax/management/ObjectName;", "jc_jfr_mx_objectName", "i64")
	}
	inst(mxi, "<init>", "()V", "jc_jfr_mx_init", "void")

	ri := "jdk/management/jfr/RecordingInfo"
	inst(ri, "getName", "()Ljava/lang/String;", "jc_jfr_ri_getName", "i64")
	inst(ri, "getId", "()J", "jc_jfr_ri_getId", "i64")
	inst(ri, "getDumpOnExit", "()Z", "jc_jfr_ri_getDumpOnExit", "i32")
	inst(ri, "getMaxAge", "()J", "jc_jfr_ri_getMaxAge", "i64")
	inst(ri, "getMaxSize", "()J", "jc_jfr_ri_getMaxSize", "i64")
	inst(ri, "getState", "()Ljava/lang/String;", "jc_jfr_ri_getState", "i64")
	inst(ri, "getStartTime", "()J", "jc_jfr_ri_getStartTime", "i64")
	inst(ri, "getStopTime", "()J", "jc_jfr_ri_getStopTime", "i64")
	inst(ri, "getSettings", "()Ljava/util/Map;", "jc_jfr_ri_getSettings", "i64")
	inst(ri, "getDestination", "()Ljava/lang/String;", "jc_jfr_ri_getDestination", "i64")
	inst(ri, "getSize", "()J", "jc_jfr_ri_getSize", "i64")
	inst(ri, "isToDisk", "()Z", "jc_jfr_ri_isToDisk", "i32")
	inst(ri, "getDuration", "()J", "jc_jfr_ri_getDuration", "i64")
	inst(ri, "toString", "()Ljava/lang/String;", "jc_jfr_ri_toString", "i64")
	ci := "jdk/management/jfr/ConfigurationInfo"
	inst(ci, "getName", "()Ljava/lang/String;", "jc_jfr_conf_getName", "i64")
	inst(ci, "getLabel", "()Ljava/lang/String;", "jc_jfr_conf_getLabel", "i64")
	inst(ci, "getDescription", "()Ljava/lang/String;", "jc_jfr_conf_getDescription", "i64")
	inst(ci, "getProvider", "()Ljava/lang/String;", "jc_jfr_conf_getProvider", "i64")
	inst(ci, "getSettings", "()Ljava/util/Map;", "jc_jfr_conf_getSettings", "i64")
	inst(ci, "toString", "()Ljava/lang/String;", "jc_jfr_conf_getName", "i64")
	ei := "jdk/management/jfr/EventTypeInfo"
	for _, m := range [][2]string{
		{"getLabel", "jc_jfr_et_getLabel"}, {"getCategoryNames", "jc_jfr_et_getCategories"},
		{"getName", "jc_jfr_et_getName"}, {"getDescription", "jc_jfr_et_getDescription"},
		{"toString", "jc_jfr_et_getName"},
	} {
		inst(ei, m[0], "()Ljava/lang/String;", m[1], "i64")
	}
	inst(ei, "getId", "()J", "jc_jfr_et_getId", "i64")
	inst(ei, "getSettingDescriptors", "()Ljava/util/List;", "jc_jfr_empty_list", "i64")
	si := "jdk/management/jfr/SettingDescriptorInfo"
	for _, m := range [][2]string{
		{"getName", "jc_jfr_sd_getName"}, {"getLabel", "jc_jfr_sd_getLabel"},
		{"getDescription", "jc_jfr_sd_getDescription"}, {"getTypeName", "jc_jfr_sd_getTypeName"},
		{"getDefaultValue", "jc_jfr_sd_getDefault"}, {"toString", "jc_jfr_sd_getName"},
	} {
		inst(si, m[0], "()Ljava/lang/String;", m[1], "i64")
	}

	// Helper uncorrelated declarations.
	addExtraRuntimeDecl("jc_jfr_empty_list", "i64", "i64")
	addExtraRuntimeDecl("jc_jfr_null", "i64", "i64", "i64")
	addExtraRuntimeDecl("jc_jfr_false", "i32", "i64", "i64")
	addExtraRuntimeDecl("jc_jfr_true", "i32")
	addExtraRuntimeDecl("jc_jfr_zero", "i64", "i64")
	addExtraRuntimeDecl("jc_jfr_const", "i64", "i32")
	addExtraRuntimeDecl("jc_jfr_enum_const", "i64", "i32", "i32")
	addExtraRuntimeDecl("jc_jfr_mxbean", "i64")
	addExtraRuntimeDecl("jc_jfr_thread_sleep", "void", "i64", "i64")
	addExtraRuntimeDecl("jc_jfr_on_thread_sleep", "void", "i64", "i64")
	addExtraRuntimeDecl("jc_jfr_clock_ns", "i64")
}

func fmtInt(prefix string, i int) string {
	return prefix + strconv.Itoa(i)
}
