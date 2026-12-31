package compile

import "strings"

var fallbackBuiltins map[string]builtinDef

// H2 2.2.224 compatibility surface. H2 exercises java.time offsets/week
// fields, formatter builders, NIO channels, AWT geometry stubs pulled in by
// optional JTS support, and a handful of inherited JDK methods/fields.

func init() {
	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		intrinsics[intKey(owner, name, desc)] = in
	}
	inst := func(owner, name, desc, sym, ret string, args ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, args...), Instance: true})
	}
	stat := func(owner, name, desc, sym, ret string, args ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: args})
	}
	addDef := func(name string, def builtinDef) {
		if _, ok := builtinDefs[name]; !ok {
			builtinDefs[name] = def
		}
	}
	addField := func(owner, key string, off int) {
		d, ok := builtinDefs[owner]
		if !ok {
			return
		}
		if d.Fields == nil {
			d.Fields = map[string]int{}
		}
		d.Fields[key] = off
		builtinDefs[owner] = d
	}
	setSize := func(owner string, size int) {
		d, ok := builtinDefs[owner]
		if !ok {
			return
		}
		d.Size = size
		builtinDefs[owner] = d
	}

	// New java.time value classes and formatter builder.
	addDef("java/time/OffsetDateTime", builtinDef{Name: "java/time/OffsetDateTime", Super: "java/lang/Object", Size: 32})
	addDef("java/time/OffsetTime", builtinDef{Name: "java/time/OffsetTime", Super: "java/lang/Object", Size: 24})
	addDef("java/time/zone/ZoneRules", builtinDef{Name: "java/time/zone/ZoneRules", Super: "java/lang/Object", Size: 24})
	addDef("java/time/temporal/WeekFields", builtinDef{Name: "java/time/temporal/WeekFields", Super: "java/lang/Object", Size: 16})
	addDef("java/time/temporal/TemporalAccessor", builtinDef{Name: "java/time/temporal/TemporalAccessor", Super: "java/lang/Object", IsIface: true, Size: 8,
		Methods: [][2]string{{"query", "(Ljava/time/temporal/TemporalQuery;)Ljava/lang/Object;"}}})
	addDef("java/time/temporal/TemporalQuery", builtinDef{Name: "java/time/temporal/TemporalQuery", Super: "java/lang/Object", IsIface: true, Size: 8,
		Methods: [][2]string{{"queryFrom", "(Ljava/time/temporal/TemporalAccessor;)Ljava/lang/Object;"}}})
	addDef("java/time/temporal/TemporalQueries", builtinDef{Name: "java/time/temporal/TemporalQueries", Super: "java/lang/Object", Size: 8})
	addDef("java/time/format/DateTimeFormatterBuilder", builtinDef{Name: "java/time/format/DateTimeFormatterBuilder", Super: "java/lang/Object", Size: 16})
	addDef("java/nio/channels/AsynchronousFileChannel", builtinDef{Name: "java/nio/channels/AsynchronousFileChannel", Super: "java/lang/Object", Size: 16})
	addDef("java/awt/SystemColor", builtinDef{Name: "java/awt/SystemColor", Super: "java/awt/Color", Size: 16})
	addDef("java/awt/geom/GeneralPath", builtinDef{Name: "java/awt/geom/GeneralPath", Super: "java/lang/Object", Size: 16})
	addDef("java/awt/font/GlyphVector", builtinDef{Name: "java/awt/font/GlyphVector", Super: "java/lang/Object", Size: 16})
	addDef("java/awt/geom/PathIterator", builtinDef{Name: "java/awt/geom/PathIterator", Super: "java/lang/Object", IsIface: true, Size: 8})
	addDef("java/awt/geom/Ellipse2D", builtinDef{Name: "java/awt/geom/Ellipse2D", Super: "java/awt/geom/Rectangle2D", Size: 16})
	addField("java/io/FilterInputStream", "inLjava/io/InputStream;", 16)
	setSize("java/io/FilterInputStream", 24)
	addField("java/awt/geom/Rectangle2D$Double", "xD", 16)
	addField("java/awt/geom/Ellipse2D$Double", "xD", 16)
	addField("java/awt/geom/Ellipse2D$Double", "yD", 24)
	addField("java/awt/geom/Rectangle2D$Double", "yD", 24)
	addField("java/awt/GridBagConstraints", "gridxI", 16)
	addField("java/awt/GridBagConstraints", "gridyI", 20)
	addField("java/awt/GridBagConstraints", "gridwidthI", 24)
	addField("java/awt/GridBagConstraints", "gridheightI", 28)
	addField("java/awt/GridBagConstraints", "weightxD", 32)
	addField("java/awt/GridBagConstraints", "weightyD", 40)
	addField("java/awt/GridBagConstraints", "anchorI", 48)
	addField("java/awt/GridBagConstraints", "fillI", 52)
	addField("java/awt/GridBagConstraints", "insetsLjava/awt/Insets;", 56)
	addField("java/awt/GridBagConstraints", "ipadxI", 64)
	addField("java/awt/GridBagConstraints", "ipadyI", 68)
	setSize("java/awt/GridBagConstraints", 80)
	staticKinds["org/apache/lucene/document/TextField.TYPE_STORED"] = "null_obj"
	setSize("java/awt/geom/Rectangle2D$Double", 48)
	setSize("java/awt/geom/Ellipse2D$Double", 40)
	staticKinds["java/awt/SystemColor.control"] = "null_obj"
	staticKinds["java/time/LocalDateTime.MAX"] = "h2_ldt_max"
	staticKinds["java/time/LocalDateTime.MIN"] = "h2_ldt_min"
	addExtraRuntimeDecl("jc_doc_ldt_max", "i64")
	addExtraRuntimeDecl("jc_doc_ldt_min", "i64")

	// java.time offsets, zone rules, week fields and formatter builder.
	inst("java/time/LocalTime", "atOffset", "(Ljava/time/ZoneOffset;)Ljava/time/OffsetTime;", "jc_doc_localtime_atOffset", "i64", "i64")
	stat("java/time/OffsetDateTime", "now", "()Ljava/time/OffsetDateTime;", "jc_doc_offsetdatetime_now", "i64")
	stat("java/time/OffsetDateTime", "of", "(Ljava/time/LocalDateTime;Ljava/time/ZoneOffset;)Ljava/time/OffsetDateTime;", "jc_doc_offsetdatetime_of", "i64", "i64", "i64")
	inst("java/time/OffsetDateTime", "toLocalDateTime", "()Ljava/time/LocalDateTime;", "jc_doc_offsetdatetime_toLocalDateTime", "i64")
	inst("java/time/OffsetDateTime", "toEpochSecond", "()J", "jc_doc_offsetdatetime_toEpochSecond", "i64")
	inst("java/time/OffsetDateTime", "getOffset", "()Ljava/time/ZoneOffset;", "jc_doc_offsetdatetime_getOffset", "i64")
	stat("java/time/OffsetDateTime", "from", "(Ljava/time/temporal/TemporalAccessor;)Ljava/time/OffsetDateTime;", "jc_null_obj", "i64", "i64")
	stat("java/time/OffsetTime", "of", "(Ljava/time/LocalTime;Ljava/time/ZoneOffset;)Ljava/time/OffsetTime;", "jc_doc_offsettime_of", "i64", "i64", "i64")
	inst("java/time/OffsetTime", "toLocalTime", "()Ljava/time/LocalTime;", "jc_doc_offsettime_toLocalTime", "i64")
	inst("java/time/OffsetTime", "getOffset", "()Ljava/time/ZoneOffset;", "jc_doc_offsettime_getOffset", "i64")
	inst("java/time/OffsetTime", "withOffsetSameInstant", "(Ljava/time/ZoneOffset;)Ljava/time/OffsetTime;", "jc_doc_offsettime_withOffsetSameInstant", "i64", "i64")
	stat("java/time/Instant", "from", "(Ljava/time/temporal/TemporalAccessor;)Ljava/time/Instant;", "jc_null_obj", "i64", "i64")
	inst("java/time/Instant", "atOffset", "(Ljava/time/ZoneOffset;)Ljava/time/OffsetDateTime;", "jc_doc_instant_atOffset", "i64", "i64")
	stat("java/time/ZoneId", "of", "(Ljava/lang/String;Ljava/util/Map;)Ljava/time/ZoneId;", "jc_doc_zoneid_of2", "i64", "i64", "i64")
	inst("java/time/ZoneId", "getRules", "()Ljava/time/zone/ZoneRules;", "jc_doc_zoneid_getRules", "i64")
	stat("java/time/ZoneId", "ofOffset", "(Ljava/lang/String;Ljava/time/ZoneOffset;)Ljava/time/ZoneId;", "jc_doc_zoneid_ofOffset", "i64", "i64", "i64")
	inst("java/time/zone/ZoneRules", "getOffset", "(Ljava/time/Instant;)Ljava/time/ZoneOffset;", "jc_doc_zonerules_getOffset", "i64", "i64")
	inst("java/time/zone/ZoneRules", "isFixedOffset", "()Z", "jc_doc_zonerules_isFixedOffset", "i32")
	inst("java/time/ZonedDateTime", "toOffsetDateTime", "()Ljava/time/OffsetDateTime;", "jc_doc_zoned_toOffsetDateTime", "i64")
	inst("java/time/OffsetDateTime", "atZoneSameInstant", "(Ljava/time/ZoneId;)Ljava/time/ZonedDateTime;", "jc_doc_offsetdatetime_atZoneSameInstant", "i64", "i64")
	inst("java/time/ZonedDateTime", "format", "(Ljava/time/format/DateTimeFormatter;)Ljava/lang/String;", "jc_doc_zoned_format", "i64", "i64")
	inst("java/time/ZonedDateTime", "with", "(Ljava/time/temporal/TemporalAdjuster;)Ljava/time/ZonedDateTime;", "jc_noop", "i64", "i64")
	stat("java/time/ZonedDateTime", "now", "(Ljava/time/ZoneId;)Ljava/time/ZonedDateTime;", "jc_doc_zoned_now", "i64", "i64")
	stat("java/time/format/DateTimeFormatter", "ofPattern", "(Ljava/lang/String;Ljava/util/Locale;)Ljava/time/format/DateTimeFormatter;", "jc_doc_dtf_ofPattern_locale", "i64", "i64", "i64")
	inst("java/time/format/DateTimeFormatter", "parse", "(Ljava/lang/CharSequence;)Ljava/time/temporal/TemporalAccessor;", "jc_doc_dtf_parse", "i64", "i64")
	inst("java/time/format/DateTimeFormatterBuilder", "<init>", "()V", "jc_doc_dtfb_init", "void")
	inst("java/time/format/DateTimeFormatterBuilder", "append", "(Ljava/time/format/DateTimeFormatter;)Ljava/time/format/DateTimeFormatterBuilder;", "jc_doc_dtfb_append", "i64", "i64")
	inst("java/time/format/DateTimeFormatterBuilder", "appendPattern", "(Ljava/lang/String;)Ljava/time/format/DateTimeFormatterBuilder;", "jc_doc_dtfb_appendPattern", "i64", "i64")
	inst("java/time/format/DateTimeFormatterBuilder", "appendLiteral", "(C)Ljava/time/format/DateTimeFormatterBuilder;", "jc_doc_dtfb_appendLiteral", "i64", "i32")
	inst("java/time/format/DateTimeFormatterBuilder", "appendOffsetId", "()Ljava/time/format/DateTimeFormatterBuilder;", "jc_doc_dtfb_noop", "i64")
	inst("java/time/format/DateTimeFormatterBuilder", "appendFraction", "(Ljava/time/temporal/TemporalField;IIZ)Ljava/time/format/DateTimeFormatterBuilder;", "jc_doc_dtfb_appendFraction", "i64", "i64", "i32", "i32", "i32")
	inst("java/time/format/DateTimeFormatterBuilder", "appendValue", "(Ljava/time/temporal/TemporalField;I)Ljava/time/format/DateTimeFormatterBuilder;", "jc_doc_dtfb_appendValue", "i64", "i64", "i32")
	inst("java/time/format/DateTimeFormatterBuilder", "parseCaseInsensitive", "()Ljava/time/format/DateTimeFormatterBuilder;", "jc_doc_dtfb_noop", "i64")
	inst("java/time/format/DateTimeFormatterBuilder", "toFormatter", "(Ljava/util/Locale;)Ljava/time/format/DateTimeFormatter;", "jc_doc_dtfb_toFormatter", "i64", "i64")
	stat("java/time/temporal/WeekFields", "of", "(Ljava/util/Locale;)Ljava/time/temporal/WeekFields;", "jc_doc_weekfields_of", "i64", "i64")
	inst("java/time/temporal/WeekFields", "getFirstDayOfWeek", "()Ljava/time/DayOfWeek;", "jc_doc_weekfields_firstDay", "i64")
	inst("java/time/temporal/WeekFields", "getMinimalDaysInFirstWeek", "()I", "jc_doc_weekfields_minDays", "i32")
	stat("java/time/temporal/TemporalQueries", "localDate", "()Ljava/time/temporal/TemporalQuery;", "jc_null_obj", "i64")
	stat("java/time/temporal/TemporalQueries", "localTime", "()Ljava/time/temporal/TemporalQuery;", "jc_null_obj", "i64")
	stat("java/time/temporal/TemporalQueries", "zoneId", "()Ljava/time/temporal/TemporalQuery;", "jc_null_obj", "i64")

	// java.util collection / concurrent / calendar additions.
	addField("java/util/Calendar", "gregorianChangeLjava/util/Date;", 16)
	setSize("java/util/GregorianCalendar", 32)
	inst("java/util/GregorianCalendar", "setGregorianChange", "(Ljava/util/Date;)V", "jc_noop_i64", "void", "i64")
	inst("java/util/HashSet", "<init>", "(IF)V", "jc_doc_hashset_init_if", "void", "i32", "i64")
	inst("java/util/TreeMap", "floorEntry", "(Ljava/lang/Object;)Ljava/util/Map$Entry;", "jc_doc_tree_floorEntry", "i64", "i64")
	inst("java/util/TreeSet", "higher", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_doc_treeset_higher", "i64", "i64")
	inst("java/util/TreeSet", "lower", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_doc_treeset_lower", "i64", "i64")
	inst("java/util/concurrent/ConcurrentHashMap", "keySet", "()Ljava/util/concurrent/ConcurrentHashMap$KeySetView;", "jc_doc_chm_keySetView", "i64")
	inst("java/util/concurrent/ThreadLocalRandom", "nextBytes", "([B)V", "jc_doc_tlr_nextBytes", "void", "i64")
	add("java/util/concurrent/ThreadPoolExecutor", "<init>", "(IIJLjava/util/concurrent/TimeUnit;Ljava/util/concurrent/BlockingQueue;Ljava/util/concurrent/ThreadFactory;)V",
		&Intrinsic{Sym: "jc_doc_tpe_init", Ret: "void", Params: []string{"i64", "i32", "i32", "i64", "i64", "i64", "i64"}, Instance: true})
	inst("java/util/concurrent/ThreadPoolExecutor", "getQueue", "()Ljava/util/concurrent/BlockingQueue;", "jc_doc_tpe_getQueue", "i64")
	inst("java/util/concurrent/locks/ReentrantLock", "tryLock", "(JLjava/util/concurrent/TimeUnit;)Z", "jc_doc_lock_tryLock_timeout", "i32", "i64", "i64")
	inst("java/util/concurrent/locks/ReentrantReadWriteLock", "writeLock", "()Ljava/util/concurrent/locks/ReentrantReadWriteLock$WriteLock;", "jc_doc_rwlock_writeLock", "i64")
	inst("java/util/concurrent/locks/ReentrantReadWriteLock", "readLock", "()Ljava/util/concurrent/locks/ReentrantReadWriteLock$ReadLock;", "jc_doc_rwlock_readLock", "i64")
	stat("java/util/Comparator", "comparingLong", "(Ljava/util/function/ToLongFunction;)Ljava/util/Comparator;", "jc_doc_comparator_comparingLong", "i64", "i64")
	inst("java/util/regex/Matcher", "appendReplacement", "(Ljava/lang/StringBuffer;Ljava/lang/String;)Ljava/util/regex/Matcher;", "jc_doc_matcher_appendReplacement", "i64", "i64", "i64")
	inst("java/util/regex/Matcher", "appendTail", "(Ljava/lang/StringBuffer;)Ljava/lang/StringBuffer;", "jc_doc_matcher_appendTail", "i64", "i64")
	inst("java/util/Set", "removeIf", "(Ljava/util/function/Predicate;)Z", "jc_doc_set_removeIf", "i32", "i64")
	inst("java/util/Collection", "removeIf", "(Ljava/util/function/Predicate;)Z", "jc_doc_set_removeIf", "i32", "i64")
	add("java/util/Base64$Encoder", "withoutPadding", "()Ljava/util/Base64$Encoder;",
		&Intrinsic{Sym: "", Ret: "i64", Params: []string{"i64"}, Instance: true, Self: true})

	// java.nio channel/file helpers.
	stat("java/nio/channels/Channels", "newInputStream", "(Ljava/nio/channels/ReadableByteChannel;)Ljava/io/InputStream;", "jc_doc_channels_newInputStream", "i64", "i64")
	stat("java/nio/channels/Channels", "newOutputStream", "(Ljava/nio/channels/WritableByteChannel;)Ljava/io/OutputStream;", "jc_doc_channels_newOutputStream", "i64", "i64")
	add("java/nio/channels/FileLock", "<init>", "(Ljava/nio/channels/FileChannel;JJZ)V",
		&Intrinsic{Sym: "jc_doc_filelock_init", Ret: "void", Params: []string{"i64", "i64", "i64", "i64", "i32"}, Instance: true})
	stat("java/nio/channels/AsynchronousFileChannel", "open", "(Ljava/nio/file/Path;Ljava/util/Set;Ljava/util/concurrent/ExecutorService;[Ljava/nio/file/attribute/FileAttribute;)Ljava/nio/channels/AsynchronousFileChannel;",
		"jc_doc_afc_open", "i64", "i64", "i64", "i64", "i64")
	inst("java/nio/channels/AsynchronousFileChannel", "close", "()V", "jc_noop", "void")
	inst("java/nio/channels/AsynchronousFileChannel", "force", "(Z)V", "jc_noop_i64", "void", "i32")
	inst("java/nio/channels/AsynchronousFileChannel", "size", "()J", "jc_null_obj", "i64")
	inst("java/nio/channels/AsynchronousFileChannel", "read", "(Ljava/nio/ByteBuffer;J)Ljava/util/concurrent/Future;", "jc_null_obj", "i64", "i64", "i64")
	inst("java/nio/channels/AsynchronousFileChannel", "write", "(Ljava/nio/ByteBuffer;J)Ljava/util/concurrent/Future;", "jc_null_obj", "i64", "i64", "i64")
	inst("java/nio/channels/AsynchronousFileChannel", "truncate", "(J)Ljava/nio/channels/AsynchronousFileChannel;", "jc_doc_self", "i64", "i64")
	inst("java/nio/channels/AsynchronousFileChannel", "tryLock", "(JJZ)Ljava/nio/channels/FileLock;", "jc_null_obj", "i64", "i64", "i64", "i32")
	stat("java/nio/file/Files", "getFileStore", "(Ljava/nio/file/Path;)Ljava/nio/file/FileStore;", "jc_doc_files_getFileStore", "i64", "i64")
	inst("java/nio/file/FileStore", "supportsFileAttributeView", "(Ljava/lang/Class;)Z", "jc_false", "i32", "i64")

	// java.awt geometry stubs (optional JTS support compiled beside H2).
	inst("java/awt/geom/GeneralPath", "<init>", "()V", "jc_noop", "void")
	inst("java/awt/geom/GeneralPath", "<init>", "(I)V", "jc_noop_i64", "void", "i32")
	inst("java/awt/geom/GeneralPath", "<init>", "(II)V", "jc_doc_noop_2i", "void", "i32", "i32")
	inst("java/awt/geom/GeneralPath", "getBounds", "()Ljava/awt/Rectangle;", "jc_null_obj", "i64")
	inst("java/awt/geom/GeneralPath", "getBounds2D", "()Ljava/awt/geom/Rectangle2D;", "jc_null_obj", "i64")
	inst("java/awt/geom/GeneralPath", "getPathIterator", "(Ljava/awt/geom/AffineTransform;)Ljava/awt/geom/PathIterator;", "jc_null_obj", "i64", "i64")
	inst("java/awt/geom/GeneralPath", "getPathIterator", "(Ljava/awt/geom/AffineTransform;D)Ljava/awt/geom/PathIterator;", "jc_doc_null_i32", "i64", "i64", "i64")
	inst("java/awt/geom/GeneralPath", "append", "(Ljava/awt/Shape;Z)V", "jc_doc_noop_2b", "void", "i64", "i32")
	inst("java/awt/geom/GeneralPath", "closePath", "()V", "jc_noop", "void")
	inst("java/awt/geom/GeneralPath", "moveTo", "(FF)V", "jc_doc_noop_2f", "void", "i64", "i64")
	inst("java/awt/geom/GeneralPath", "lineTo", "(FF)V", "jc_doc_noop_2f", "void", "i64", "i64")
	inst("java/awt/geom/GeneralPath", "contains", "(DD)Z", "jc_false", "i32", "i64", "i64")
	inst("java/awt/geom/GeneralPath", "contains", "(DDDD)Z", "jc_false", "i32", "i64", "i64", "i64", "i64")
	inst("java/awt/geom/GeneralPath", "contains", "(Ljava/awt/geom/Point2D;)Z", "jc_false", "i32", "i64")
	inst("java/awt/geom/GeneralPath", "contains", "(Ljava/awt/geom/Rectangle2D;)Z", "jc_false", "i32", "i64")
	inst("java/awt/geom/GeneralPath", "intersects", "(DDDD)Z", "jc_false", "i32", "i64", "i64", "i64", "i64")
	inst("java/awt/geom/GeneralPath", "intersects", "(Ljava/awt/geom/Rectangle2D;)Z", "jc_false", "i32", "i64")
	inst("java/awt/geom/Rectangle2D", "add", "(Ljava/awt/geom/Rectangle2D;)V", "jc_noop_i64", "void", "i64")
	inst("java/awt/MenuItem", "setFont", "(Ljava/awt/Font;)V", "jc_noop_i64", "void", "i64")
	inst("java/awt/Frame", "setAlwaysOnTop", "(Z)V", "jc_noop_i64", "void", "i32")
	inst("java/awt/Font", "createGlyphVector", "(Ljava/awt/font/FontRenderContext;[C)Ljava/awt/font/GlyphVector;", "jc_null_obj", "i64", "i64", "i64")
	inst("java/awt/font/GlyphVector", "getGlyphOutline", "(I)Ljava/awt/Shape;", "jc_null_obj", "i64", "i32")
	inst("java/awt/font/GlyphVector", "getNumGlyphs", "()I", "jc_false", "i32")

	// JDK inherited / misc methods.
	add("java/security/MessageDigest", "<init>", "(Ljava/lang/String;)V",
		&Intrinsic{Sym: "jc_doc_md_init_alg", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/text/CollationKey", "<init>", "(Ljava/lang/String;)V",
		&Intrinsic{Sym: "jc_doc_ckey_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/lang/ClassLoader", "findSystemClass", "(Ljava/lang/String;)Ljava/lang/Class;",
		&Intrinsic{Sym: "jc_doc_classloader_findSystemClass", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/Properties", "load", "(Ljava/io/Reader;)V",
		&Intrinsic{Sym: "jc_doc_props_load_reader", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/net/URLStreamHandler", "parseURL", "(Ljava/net/URL;Ljava/lang/String;II)V",
		&Intrinsic{Sym: "jc_doc_urlhandler_parseURL", Ret: "void", Params: []string{"i64", "i64", "i64", "i32", "i32"}, Instance: true})
	add("javax/management/StandardMBean", "getDescription", "(Ljavax/management/MBeanAttributeInfo;)Ljava/lang/String;",
		&Intrinsic{Sym: "jc_null_obj", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("javax/management/StandardMBean", "getDescription", "(Ljavax/management/MBeanInfo;)Ljava/lang/String;",
		&Intrinsic{Sym: "jc_null_obj", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("javax/management/StandardMBean", "getDescription", "(Ljavax/management/MBeanOperationInfo;)Ljava/lang/String;",
		&Intrinsic{Sym: "jc_null_obj", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("javax/net/ServerSocketFactory", "createServerSocket", "(I)Ljava/net/ServerSocket;",
		&Intrinsic{Sym: "jc_sslssf_createServerSocket_port", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true})
	add("javax/net/ServerSocketFactory", "createServerSocket", "(IILjava/net/InetAddress;)Ljava/net/ServerSocket;",
		&Intrinsic{Sym: "jc_sslssf_createServerSocket_port_backlog_addr", Ret: "i64", Params: []string{"i64", "i32", "i32", "i64"}, Instance: true})
	add("javax/net/ssl/SSLSocketFactory", "createSocket", "()Ljava/net/Socket;",
		&Intrinsic{Sym: "jc_doc_sslsf_createSocket0", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("javax/xml/transform/sax/SAXSource", "<init>", "(Lorg/xml/sax/XMLReader;Lorg/xml/sax/InputSource;)V",
		&Intrinsic{Sym: "jc_doc_noop_3", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("javax/xml/transform/sax/SAXTransformerFactory", "newTransformerHandler", "()Ljavax/xml/transform/sax/TransformerHandler;",
		&Intrinsic{Sym: "jc_null_obj", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("org/xml/sax/helpers/AttributesImpl", "<init>", "(Lorg/xml/sax/Attributes;)V",
		&Intrinsic{Sym: "jc_noop_i64", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})

	// javax/jakarta servlet hooks used by H2's optional web console. Keep
	// these as fallbacks so real servlet API jars on the classpath win.
	declareFallback := func(name string, def builtinDef) {
		if fallbackBuiltins == nil {
			fallbackBuiltins = map[string]builtinDef{}
		}
		fallbackBuiltins[name] = def
	}
	for _, pkg := range []string{"javax/servlet", "jakarta/servlet"} {
		for _, n := range []string{"ServletOutputStream", "ServletInputStream", "ServletException", "ServletContextEvent", "ServletContextListener", "ServletContext", "ServletConfig", "ServletRequest", "ServletResponse", "RequestDispatcher"} {
			sup := "java/lang/Object"
			if n == "ServletOutputStream" {
				sup = "java/io/OutputStream"
			}
			if n == "ServletException" {
				sup = "java/lang/Exception"
			}
			declareFallback(pkg+"/"+n, builtinDef{Name: pkg + "/" + n, Super: sup, IsIface: n == "ServletContext" || n == "ServletConfig" || n == "ServletRequest" || n == "ServletResponse" || n == "ServletContextListener" || n == "RequestDispatcher", Size: 16})
		}
		declareFallback(pkg+"/GenericServlet", builtinDef{Name: pkg + "/GenericServlet", Super: "java/lang/Object", Size: 16})
		for _, n := range []string{"HttpServlet", "HttpServletRequest", "HttpServletResponse", "HttpSession", "HttpSessionEvent", "HttpSessionListener"} {
			sup := "java/lang/Object"
			if n == "HttpServlet" {
				sup = pkg + "/GenericServlet"
			}
			declareFallback(pkg+"/http/"+n, builtinDef{Name: pkg + "/http/" + n, Super: sup, IsIface: strings.HasPrefix(n, "HttpServletRequest") || strings.HasPrefix(n, "HttpServletResponse") || n == "HttpSession" || n == "HttpSessionListener", Size: 16})
		}
		inst(pkg+"/ServletOutputStream", "write", "([B)V", "jc_doc_noop_1", "void", "i64")
		inst(pkg+"/ServletContextEvent", "getServletContext", "()L"+pkg+"/ServletContext;", "jc_null_obj", "i64")
		inst(pkg+"/http/HttpServlet", "<init>", "()V", "jc_noop", "void")
		inst(pkg+"/http/HttpServlet", "getServletConfig", "()L"+pkg+"/ServletConfig;", "jc_null_obj", "i64")
		inst(pkg+"/http/HttpServlet", "getServletContext", "()L"+pkg+"/ServletContext;", "jc_null_obj", "i64")
	}

	// Override malformed Timer constructor entry with the proper 3-arg ABI.
	add("java/util/Timer", "<init>", "(Ljava/lang/String;Z)V",
		&Intrinsic{Sym: "jc_doc_timer_init_name", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true})
	add("org/h2/util/SortedProperties", "load", "(Ljava/io/Reader;)V", &Intrinsic{Sym: "jc_doc_props_load_reader", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("org/h2/util/SourceCompiler$1", "findSystemClass", "(Ljava/lang/String;)Ljava/lang/Class;", &Intrinsic{Sym: "jc_doc_classloader_findSystemClass", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("org/h2/server/web/WebServlet", "getServletConfig", "()Ljavax/servlet/ServletConfig;", &Intrinsic{Sym: "jc_null_obj", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("org/h2/server/web/JakartaWebServlet", "getServletConfig", "()Ljakarta/servlet/ServletConfig;", &Intrinsic{Sym: "jc_null_obj", Ret: "i64", Params: []string{"i64"}, Instance: true})
	// Optional dependencies absent from H2's core classpath: only used by the
	// non-tolerant build fallback, so real jars take precedence when present.
	for _, n := range []string{
		"org/apache/lucene/store/ByteBuffersDirectory",
		"org/apache/lucene/document/Document",
		"org/apache/lucene/index/Term",
	} {
		declareFallback(n, builtinDef{Name: n, Super: "java/lang/Object", Size: 16})
	}
	declareFallback("org/apache/lucene/index/IndexWriter", builtinDef{Name: "org/apache/lucene/index/IndexWriter", Super: "java/lang/Object", Size: 16,
		Methods: [][2]string{{"<init>", "(Lorg/apache/lucene/store/Directory;Lorg/apache/lucene/index/IndexWriterConfig;)V"}}})
	declareFallback("org/apache/lucene/index/DirectoryReader", builtinDef{Name: "org/apache/lucene/index/DirectoryReader", Super: "org/apache/lucene/index/IndexReader", Size: 16})
	declareFallback("org/apache/lucene/index/IndexReader", builtinDef{Name: "org/apache/lucene/index/IndexReader", Super: "java/lang/Object", Size: 16})
	declareFallback("org/apache/lucene/search/IndexSearcher", builtinDef{Name: "org/apache/lucene/search/IndexSearcher", Super: "java/lang/Object", Size: 16})
	declareFallback("org/apache/lucene/document/TextField", builtinDef{Name: "org/apache/lucene/document/TextField", Super: "org/apache/lucene/document/Field", Size: 16})
	declareFallback("org/apache/lucene/document/Field", builtinDef{Name: "org/apache/lucene/document/Field", Super: "java/lang/Object", Size: 16})
	declareFallback("org/apache/lucene/document/FieldType", builtinDef{Name: "org/apache/lucene/document/FieldType", Super: "java/lang/Object", Size: 16})
	declareFallback("org/apache/lucene/analysis/Analyzer", builtinDef{Name: "org/apache/lucene/analysis/Analyzer", Super: "java/lang/Object", Size: 16})
	declareFallback("org/slf4j/Logger", builtinDef{Name: "org/slf4j/Logger", Super: "java/lang/Object", IsIface: true, Size: 8})
	declareFallback("org/slf4j/LoggerFactory", builtinDef{Name: "org/slf4j/LoggerFactory", Super: "java/lang/Object", Size: 8})
	inst("org/apache/lucene/store/ByteBuffersDirectory", "<init>", "()V", "jc_noop", "void")
	inst("org/apache/lucene/document/Document", "<init>", "()V", "jc_noop", "void")
	inst("org/apache/lucene/index/Term", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_doc_noop_3", "void", "i64", "i64")
	inst("org/apache/lucene/index/IndexWriter", "<init>", "(Lorg/apache/lucene/store/Directory;Lorg/apache/lucene/index/IndexWriterConfig;)V", "jc_doc_noop_3", "void", "i64", "i64")
	inst("org/apache/lucene/index/IndexWriter", "close", "()V", "jc_noop", "void")
	inst("org/apache/lucene/index/IndexWriter", "commit", "()J", "jc_null_obj", "i64")
	inst("org/apache/lucene/index/IndexWriter", "getAnalyzer", "()Lorg/apache/lucene/analysis/Analyzer;", "jc_null_obj", "i64")
	stat("org/apache/lucene/index/DirectoryReader", "open", "(Lorg/apache/lucene/index/IndexWriter;)Lorg/apache/lucene/index/DirectoryReader;", "jc_null_obj", "i64", "i64")
	inst("org/apache/lucene/search/IndexSearcher", "getIndexReader", "()Lorg/apache/lucene/index/IndexReader;", "jc_null_obj", "i64")
	stat("org/slf4j/LoggerFactory", "getLogger", "(Ljava/lang/String;)Lorg/slf4j/Logger;", "jc_null_obj", "i64", "i64")
	for _, n := range []string{
		"org/apache/lucene/analysis/Analyzer",
		"org/apache/lucene/analysis/standard/StandardAnalyzer",
		"org/apache/lucene/document/DateTools",
		"org/apache/lucene/document/DateTools$Resolution",
		"org/apache/lucene/document/Document",
		"org/apache/lucene/document/Field",
		"org/apache/lucene/document/FieldType",
		"org/apache/lucene/document/TextField",
		"org/apache/lucene/index/DirectoryReader",
		"org/apache/lucene/index/IndexFormatTooOldException",
		"org/apache/lucene/index/IndexFormatTooNewException",
		"org/apache/lucene/index/IndexReader",
		"org/apache/lucene/index/IndexWriter",
		"org/apache/lucene/index/IndexWriterConfig",
		"org/apache/lucene/index/IndexWriterConfig$OpenMode",
		"org/apache/lucene/index/IndexableField",
		"org/apache/lucene/index/IndexableFieldType",
		"org/apache/lucene/index/Term",
		"org/apache/lucene/queryparser/flexible/standard/StandardQueryParser",
		"org/apache/lucene/search/IndexSearcher",
		"org/apache/lucene/search/Query",
		"org/apache/lucene/search/TopDocs",
		"org/apache/lucene/search/ScoreDoc",
		"org/apache/lucene/search/TotalHits",
		"org/apache/lucene/store/ByteBuffersDirectory",
		"org/apache/lucene/store/Directory",
		"org/apache/lucene/store/FSDirectory",
		"org/osgi/annotation/versioning/ConsumerType",
		"org/osgi/annotation/versioning/ProviderType",
		"org/osgi/annotation/versioning/Version",
		"org/osgi/service/jdbc/DataSourceFactory",
	} {
		declareFallback(n, builtinDef{Name: n, Super: "java/lang/Object", Size: 24})
	}
	declareFallback("org/apache/lucene/search/ScoreDoc", builtinDef{Name: "org/apache/lucene/search/ScoreDoc", Super: "java/lang/Object", Size: 24,
		Fields: map[string]int{"docI": 8, "scoreF": 12}})
	declareFallback("org/apache/lucene/search/TopDocs", builtinDef{Name: "org/apache/lucene/search/TopDocs", Super: "java/lang/Object", Size: 32,
		Fields: map[string]int{"totalHitsLorg/apache/lucene/search/TotalHits;": 8, "scoreDocs[Lorg/apache/lucene/search/ScoreDoc;": 16}})
	declareFallback("org/apache/lucene/search/TotalHits", builtinDef{Name: "org/apache/lucene/search/TotalHits", Super: "java/lang/Object", Size: 24,
		Fields: map[string]int{"valueJ": 8}})
	inst("org/apache/lucene/analysis/standard/StandardAnalyzer", "<init>", "()V", "jc_noop", "void")
	stat("org/apache/lucene/document/DateTools", "timeToString", "(JLorg/apache/lucene/document/DateTools$Resolution;)Ljava/lang/String;", "jc_null_obj", "i64", "i64", "i64")
	inst("org/apache/lucene/document/Document", "add", "(Lorg/apache/lucene/index/IndexableField;)V", "jc_noop_i64", "void", "i64")
	inst("org/apache/lucene/document/Document", "get", "(Ljava/lang/String;)Ljava/lang/String;", "jc_null_obj", "i64", "i64")
	inst("org/apache/lucene/document/Field", "<init>", "(Ljava/lang/String;Ljava/lang/CharSequence;Lorg/apache/lucene/index/IndexableFieldType;)V", "jc_doc_noop_4", "void", "i64", "i64", "i64")
	inst("org/apache/lucene/document/FieldType", "<init>", "(Lorg/apache/lucene/index/IndexableFieldType;)V", "jc_noop_i64", "void", "i64")
	inst("org/apache/lucene/document/FieldType", "freeze", "()V", "jc_noop", "void")
	inst("org/apache/lucene/document/FieldType", "setTokenized", "(Z)V", "jc_noop_i64", "void", "i32")
	inst("org/apache/lucene/index/IndexReader", "decRef", "()V", "jc_noop", "void")
	inst("org/apache/lucene/index/IndexReader", "tryIncRef", "()Z", "jc_false", "i32")
	inst("org/apache/lucene/index/IndexWriter", "addDocument", "(Ljava/lang/Iterable;)J", "jc_null_obj", "i64", "i64")
	inst("org/apache/lucene/index/IndexWriter", "deleteDocuments", "([Lorg/apache/lucene/index/Term;)J", "jc_null_obj", "i64", "i64")
	inst("org/apache/lucene/index/IndexWriterConfig", "<init>", "(Lorg/apache/lucene/analysis/Analyzer;)V", "jc_noop_i64", "void", "i64")
	inst("org/apache/lucene/index/IndexWriterConfig", "setOpenMode", "(Lorg/apache/lucene/index/IndexWriterConfig$OpenMode;)Lorg/apache/lucene/index/IndexWriterConfig;", "jc_doc_self", "i64", "i64")
	stat("org/apache/lucene/store/FSDirectory", "open", "(Ljava/nio/file/Path;)Lorg/apache/lucene/store/FSDirectory;", "jc_null_obj", "i64", "i64")
	inst("org/apache/lucene/queryparser/flexible/standard/StandardQueryParser", "<init>", "(Lorg/apache/lucene/analysis/Analyzer;)V", "jc_noop_i64", "void", "i64")
	inst("org/apache/lucene/queryparser/flexible/standard/StandardQueryParser", "parse", "(Ljava/lang/String;Ljava/lang/String;)Lorg/apache/lucene/search/Query;", "jc_null_obj", "i64", "i64", "i64")
	inst("org/apache/lucene/search/IndexSearcher", "<init>", "(Lorg/apache/lucene/index/IndexReader;)V", "jc_noop_i64", "void", "i64")
	inst("org/apache/lucene/search/IndexSearcher", "doc", "(I)Lorg/apache/lucene/document/Document;", "jc_null_obj", "i64", "i32")
	inst("org/apache/lucene/search/IndexSearcher", "search", "(Lorg/apache/lucene/search/Query;I)Lorg/apache/lucene/search/TopDocs;", "jc_null_obj", "i64", "i64", "i32")
	staticKinds["org/apache/lucene/document/TextField.TYPE_NOT_STORED"] = "null_obj"
	staticKinds["org/apache/lucene/document/DateTools$Resolution.SECOND"] = "null_obj"
	staticKinds["org/apache/lucene/index/IndexWriterConfig$OpenMode.CREATE_OR_APPEND"] = "null_obj"

}
