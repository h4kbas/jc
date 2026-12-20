package compile

import (
	"fmt"
	"strings"
)

// Java JDBC (java.sql / javax.sql) runtime surface. The API contracts are
// builtin interfaces backed by driver implementations; DriverManager, the
// SQL exception hierarchy, JDBC value types and the JDBCType enum live in
// runtime/jc_jdbc.c.

var jdbcDMReq = []string{
	"java/sql/DriverManager", "java/sql/Driver", "java/sql/DriverAction",
	"java/sql/Connection", "java/sql/SQLException", "java/sql/DriverPropertyInfo",
	"java/lang/String", "java/lang/Object", "java/lang/Throwable",
	"java/lang/NullPointerException", "java/lang/IllegalArgumentException",
	"java/util/Properties", "java/util/ArrayList", "java/util/Enumeration",
	"java/util/Iterator", "java/util/ServiceLoader", "java/util/stream/Stream", "jc/EntryEnum",
	"java/io/PrintWriter", "java/io/PrintStream",
}

var jdbcExcReq = []string{
	"java/sql/SQLException", "java/sql/SQLWarning", "java/lang/Throwable",
	"java/lang/String", "java/lang/Object", "java/lang/IllegalArgumentException",
	"java/util/ArrayList", "java/util/Iterator", "java/util/NoSuchElementException",
}

var jdbcBatchReq = append(append([]string{}, jdbcExcReq...), "[I", "[J")

var jdbcDateReq = []string{
	"java/sql/Date", "java/sql/Time", "java/sql/Timestamp",
	"java/util/Date", "java/util/TimeZone", "java/time/LocalDate", "java/time/LocalTime",
	"java/time/LocalDateTime", "java/time/Instant",
	"java/lang/String", "java/lang/IllegalArgumentException",
	"java/lang/UnsupportedOperationException", "java/lang/Integer",
}

var jdbcEnumReq = []string{
	"java/sql/JDBCType", "java/sql/RowIdLifetime", "java/sql/ClientInfoStatus",
	"java/sql/PseudoColumnUsage", "java/sql/SQLType", "java/lang/Enum",
	"java/lang/String", "java/lang/Integer", "java/lang/IllegalArgumentException",
	"[Ljava/sql/JDBCType;", "[Ljava/sql/RowIdLifetime;",
	"[Ljava/sql/ClientInfoStatus;", "[Ljava/sql/PseudoColumnUsage;",
}

func init() {
	// Supporting Java base types used by javax.sql events.
	builtinDefs["java/util/EventObject"] = builtinDef{
		Name: "java/util/EventObject", Super: "java/lang/Object", Size: 16,
		Fields: map[string]int{"sourceLjava/lang/Object;": 8},
	}
	builtinDefs["java/util/EventListener"] = builtinDef{
		Name: "java/util/EventListener", Super: "java/lang/Object", IsIface: true,
	}

	for name, def := range jdbcBuiltinDefs {
		if def.IsIface && strings.HasPrefix(name, "java/sql/") && len(def.Methods) > 0 {
			if def.MethodExceptions == nil {
				def.MethodExceptions = map[string][]string{}
			}
			for _, sig := range def.Methods {
				if name == "java/sql/Driver" && (sig[0] == "getMajorVersion" ||
					sig[0] == "getMinorVersion" || sig[0] == "jdbcCompliant") {
					continue
				}
				def.MethodExceptions[sig[0]+sig[1]] = []string{"java/sql/SQLException"}
			}
		}
		builtinDefs[name] = def
	}
	// DriverPropertyInfo exposes public fields directly.
	if def, ok := builtinDefs["java/sql/DriverPropertyInfo"]; ok {
		def.Fields = map[string]int{
			"nameLjava/lang/String;":        8,
			"descriptionLjava/lang/String;": 16,
			"requiredZ":                     24,
			"valueLjava/lang/String;":       32,
			"choices[Ljava/lang/String;":    40,
		}
		builtinDefs["java/sql/DriverPropertyInfo"] = def
	}

	for cls, ifaces := range jdbcBuiltinIfaces {
		existing := builtinIfaces[cls]
		seen := map[string]bool{}
		for _, in := range existing {
			seen[in] = true
		}
		for _, in := range ifaces {
			if !seen[in] {
				existing = append(existing, in)
				seen[in] = true
			}
		}
		builtinIfaces[cls] = existing
	}
	// SQLException is Iterable over its next/cause chain.
	addIface := func(cls, iface string) {
		for _, in := range builtinIfaces[cls] {
			if in == iface {
				return
			}
		}
		builtinIfaces[cls] = append(builtinIfaces[cls], iface)
	}
	addIface("java/sql/SQLException", "java/lang/Iterable")
	addIface("java/sql/NClob", "java/sql/Clob")
	addIface("java/sql/JDBCType", "java/sql/SQLType")

	// Enum constants backed by the runtime.
	enumFields := map[string][]string{
		"java/sql/JDBCType": {
			"BIT", "TINYINT", "SMALLINT", "INTEGER", "BIGINT", "FLOAT", "REAL",
			"DOUBLE", "NUMERIC", "DECIMAL", "CHAR", "VARCHAR", "LONGVARCHAR",
			"DATE", "TIME", "TIMESTAMP", "BINARY", "VARBINARY", "LONGVARBINARY",
			"NULL", "OTHER", "JAVA_OBJECT", "DISTINCT", "STRUCT", "ARRAY",
			"BLOB", "CLOB", "REF", "DATALINK", "BOOLEAN", "ROWID", "NCHAR",
			"NVARCHAR", "LONGNVARCHAR", "NCLOB", "SQLXML", "REF_CURSOR",
			"TIME_WITH_TIMEZONE", "TIMESTAMP_WITH_TIMEZONE",
		},
		"java/sql/RowIdLifetime": {
			"ROWID_UNSUPPORTED", "ROWID_VALID_OTHER", "ROWID_VALID_SESSION",
			"ROWID_VALID_TRANSACTION", "ROWID_VALID_FOREVER",
		},
		"java/sql/ClientInfoStatus": {
			"REASON_UNKNOWN", "REASON_UNKNOWN_PROPERTY", "REASON_VALUE_INVALID",
			"REASON_VALUE_TRUNCATED",
		},
		"java/sql/PseudoColumnUsage": {
			"SELECT_LIST_ONLY", "WHERE_CLAUSE_ONLY", "NO_USAGE_RESTRICTIONS",
			"USAGE_UNKNOWN",
		},
	}
	kindPrefix := map[string]string{
		"java/sql/JDBCType":          "jdbc_jdbctype_",
		"java/sql/RowIdLifetime":     "jdbc_rowid_",
		"java/sql/ClientInfoStatus":  "jdbc_clientinfo_",
		"java/sql/PseudoColumnUsage": "jdbc_pseudocolumn_",
	}
	for cls, names := range enumFields {
		for i, name := range names {
			staticKinds[cls+"."+name] = fmt.Sprintf("%s%d", kindPrefix[cls], i)
		}
	}

	m := intrinsics
	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		m[intKey(owner, name, desc)] = in
	}
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true,
			Requires: jdbcDateReq})
	}
	stat := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: params, Requires: jdbcDateReq})
	}

	// DriverManager.
	dm := func(name, desc, sym, ret string, params ...string) {
		add("java/sql/DriverManager", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: params, Requires: jdbcDMReq})
	}
	dm("getConnection", "(Ljava/lang/String;)Ljava/sql/Connection;", "jc_drivermanager_getConnection", "i64", "i64")
	dm("getConnection", "(Ljava/lang/String;Ljava/util/Properties;)Ljava/sql/Connection;", "jc_drivermanager_getConnection_props", "i64", "i64", "i64")
	dm("getConnection", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)Ljava/sql/Connection;", "jc_drivermanager_getConnection_userpass", "i64", "i64", "i64", "i64")
	dm("getDriver", "(Ljava/lang/String;)Ljava/sql/Driver;", "jc_drivermanager_getDriver", "i64", "i64")
	dm("registerDriver", "(Ljava/sql/Driver;)V", "jc_drivermanager_registerDriver", "void", "i64")
	dm("registerDriver", "(Ljava/sql/Driver;Ljava/sql/DriverAction;)V", "jc_drivermanager_registerDriver_action", "void", "i64", "i64")
	dm("deregisterDriver", "(Ljava/sql/Driver;)V", "jc_drivermanager_deregisterDriver", "void", "i64")
	dm("getDrivers", "()Ljava/util/Enumeration;", "jc_drivermanager_getDrivers", "i64")
	dm("drivers", "()Ljava/util/stream/Stream;", "jc_drivermanager_drivers", "i64")
	dm("getLoginTimeout", "()I", "jc_drivermanager_getLoginTimeout", "i32")
	dm("setLoginTimeout", "(I)V", "jc_drivermanager_setLoginTimeout", "void", "i32")
	dm("getLogWriter", "()Ljava/io/PrintWriter;", "jc_drivermanager_getLogWriter", "i64")
	dm("setLogWriter", "(Ljava/io/PrintWriter;)V", "jc_drivermanager_setLogWriter", "void", "i64")
	dm("getLogStream", "()Ljava/io/PrintStream;", "jc_drivermanager_getLogStream", "i64")
	dm("setLogStream", "(Ljava/io/PrintStream;)V", "jc_drivermanager_setLogStream", "void", "i64")

	// SQLException and friends.
	exc := func(owner, name, desc, sym, ret string, params ...string) {
		req := jdbcExcReq
		if owner == "java/sql/BatchUpdateException" {
			req = jdbcBatchReq
		}
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: req})
	}
	exc("java/sql/SQLException", "<init>", "()V", "jc_sqlexc_init0", "void")
	exc("java/sql/SQLException", "<init>", "(Ljava/lang/String;)V", "jc_sqlexc_init_reason", "void", "i64")
	exc("java/sql/SQLException", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_sqlexc_init_state", "void", "i64", "i64")
	exc("java/sql/SQLException", "<init>", "(Ljava/lang/String;Ljava/lang/String;I)V", "jc_sqlexc_init_full", "void", "i64", "i64", "i32")
	exc("java/sql/SQLException", "<init>", "(Ljava/lang/Throwable;)V", "jc_sqlexc_init_cause", "void", "i64")
	exc("java/sql/SQLException", "<init>", "(Ljava/lang/String;Ljava/lang/Throwable;)V", "jc_sqlexc_init_reason_cause", "void", "i64", "i64")
	exc("java/sql/SQLException", "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/Throwable;)V", "jc_sqlexc_init_state_cause", "void", "i64", "i64", "i64")
	exc("java/sql/SQLException", "<init>", "(Ljava/lang/String;Ljava/lang/String;ILjava/lang/Throwable;)V", "jc_sqlexc_init_full_cause", "void", "i64", "i64", "i32", "i64")
	exc("java/sql/SQLException", "getSQLState", "()Ljava/lang/String;", "jc_sqlexc_getSQLState", "i64")
	exc("java/sql/SQLException", "getErrorCode", "()I", "jc_sqlexc_getErrorCode", "i32")
	exc("java/sql/SQLException", "getNextException", "()Ljava/sql/SQLException;", "jc_sqlexc_getNextException", "i64")
	exc("java/sql/SQLException", "setNextException", "(Ljava/sql/SQLException;)V", "jc_sqlexc_setNextException", "void", "i64")
	exc("java/sql/SQLException", "iterator", "()Ljava/util/Iterator;", "jc_sqlexc_iterator", "i64")
	exc("java/sql/SQLWarning", "getNextWarning", "()Ljava/sql/SQLWarning;", "jc_sqlwarning_getNextWarning", "i64")
	exc("java/sql/SQLWarning", "setNextWarning", "(Ljava/sql/SQLWarning;)V", "jc_sqlwarning_setNextWarning", "void", "i64")

	// SQLClientInfoException.
	ci := func(desc, sym string, params ...string) {
		exc("java/sql/SQLClientInfoException", "<init>", desc, sym, "void", params...)
	}
	ci("()V", "jc_sqlclientinfo_init0")
	ci("(Ljava/util/Map;)V", "jc_sqlclientinfo_init_map", "i64")
	ci("(Ljava/util/Map;Ljava/lang/Throwable;)V", "jc_sqlclientinfo_init_map_cause", "i64", "i64")
	ci("(Ljava/lang/String;Ljava/util/Map;)V", "jc_sqlclientinfo_init_reason_map", "i64", "i64")
	ci("(Ljava/lang/String;Ljava/util/Map;Ljava/lang/Throwable;)V", "jc_sqlclientinfo_init_reason_map_cause", "i64", "i64", "i64")
	ci("(Ljava/lang/String;Ljava/lang/String;Ljava/util/Map;)V", "jc_sqlclientinfo_init_state_map", "i64", "i64", "i64")
	ci("(Ljava/lang/String;Ljava/lang/String;Ljava/util/Map;Ljava/lang/Throwable;)V", "jc_sqlclientinfo_init_state_map_cause", "i64", "i64", "i64", "i64")
	ci("(Ljava/lang/String;Ljava/lang/String;ILjava/util/Map;)V", "jc_sqlclientinfo_init_full_map", "i64", "i64", "i32", "i64")
	ci("(Ljava/lang/String;Ljava/lang/String;ILjava/util/Map;Ljava/lang/Throwable;)V", "jc_sqlclientinfo_init_full_map_cause", "i64", "i64", "i32", "i64", "i64")
	exc("java/sql/SQLClientInfoException", "getFailedProperties", "()Ljava/util/Map;", "jc_sqlclientinfo_getFailedProperties", "i64")

	// BatchUpdateException.
	bu := func(desc, sym string, params ...string) {
		exc("java/sql/BatchUpdateException", "<init>", desc, sym, "void", params...)
	}
	bu("()V", "jc_batchupd_init0")
	bu("(Ljava/lang/Throwable;)V", "jc_batchupd_init_cause", "i64")
	bu("([I)V", "jc_batchupd_init_counts", "i64")
	bu("([ILjava/lang/Throwable;)V", "jc_batchupd_init_counts_cause", "i64", "i64")
	bu("(Ljava/lang/String;Ljava/lang/String;I[I)V", "jc_batchupd_init_full_counts", "i64", "i64", "i32", "i64")
	bu("(Ljava/lang/String;Ljava/lang/String;[I)V", "jc_batchupd_init_state_counts", "i64", "i64", "i64")
	bu("(Ljava/lang/String;[I)V", "jc_batchupd_init_reason_counts", "i64", "i64")
	bu("(Ljava/lang/String;[ILjava/lang/Throwable;)V", "jc_batchupd_init_reason_counts_cause", "i64", "i64", "i64")
	bu("(Ljava/lang/String;Ljava/lang/String;[ILjava/lang/Throwable;)V", "jc_batchupd_init_state_counts_cause", "i64", "i64", "i64", "i64")
	bu("(Ljava/lang/String;Ljava/lang/String;I[ILjava/lang/Throwable;)V", "jc_batchupd_init_full_counts_cause", "i64", "i64", "i32", "i64", "i64")
	bu("(Ljava/lang/String;Ljava/lang/String;I[JLjava/lang/Throwable;)V", "jc_batchupd_init_full_longcounts_cause", "i64", "i64", "i32", "i64", "i64")
	exc("java/sql/BatchUpdateException", "getUpdateCounts", "()[I", "jc_batchupd_getUpdateCounts", "i64")
	exc("java/sql/BatchUpdateException", "getLargeUpdateCounts", "()[J", "jc_batchupd_getLargeUpdateCounts", "i64")

	// DataTruncation.
	dt := func(desc, sym string, params ...string) {
		exc("java/sql/DataTruncation", "<init>", desc, sym, "void", params...)
	}
	dt("(IZZII)V", "jc_datatrunc_init", "i32", "i32", "i32", "i32", "i32")
	dt("(IZZIILjava/lang/Throwable;)V", "jc_datatrunc_init_cause", "i32", "i32", "i32", "i32", "i32", "i64")
	exc("java/sql/DataTruncation", "getIndex", "()I", "jc_datatrunc_getIndex", "i32")
	exc("java/sql/DataTruncation", "getParameter", "()Z", "jc_datatrunc_getParameter", "i32")
	exc("java/sql/DataTruncation", "getRead", "()Z", "jc_datatrunc_getRead", "i32")
	exc("java/sql/DataTruncation", "getDataSize", "()I", "jc_datatrunc_getDataSize", "i32")
	exc("java/sql/DataTruncation", "getTransferSize", "()I", "jc_datatrunc_getTransferSize", "i32")

	// java.sql.Date / Time / Timestamp.
	inst("java/sql/Date", "<init>", "(III)V", "jc_sqldate_init_ymd", "void", "i32", "i32", "i32")
	inst("java/sql/Date", "setTime", "(J)V", "jc_sqldate_setTime", "void", "i64")
	stat("java/sql/Date", "valueOf", "(Ljava/lang/String;)Ljava/sql/Date;", "jc_sqldate_valueOf", "i64", "i64")
	inst("java/sql/Date", "toString", "()Ljava/lang/String;", "jc_sqldate_toString", "i64")
	inst("java/sql/Date", "getHours", "()I", "jc_sql_date_no_time", "i32")
	inst("java/sql/Date", "getMinutes", "()I", "jc_sql_date_no_time", "i32")
	inst("java/sql/Date", "getSeconds", "()I", "jc_sql_date_no_time", "i32")
	inst("java/sql/Date", "setHours", "(I)V", "jc_sql_date_no_time_void", "void", "i32")
	inst("java/sql/Date", "setMinutes", "(I)V", "jc_sql_date_no_time_void", "void", "i32")
	inst("java/sql/Date", "setSeconds", "(I)V", "jc_sql_date_no_time_void", "void", "i32")
	stat("java/sql/Date", "valueOf", "(Ljava/time/LocalDate;)Ljava/sql/Date;", "jc_sqldate_valueOf_localdate", "i64", "i64")
	inst("java/sql/Date", "toLocalDate", "()Ljava/time/LocalDate;", "jc_sqldate_toLocalDate", "i64")
	inst("java/sql/Date", "toInstant", "()Ljava/time/Instant;", "jc_sql_unsupported", "i64")

	inst("java/sql/Time", "<init>", "(III)V", "jc_sqltime_init_hms", "void", "i32", "i32", "i32")
	inst("java/sql/Time", "setTime", "(J)V", "jc_sqldate_setTime", "void", "i64")
	stat("java/sql/Time", "valueOf", "(Ljava/lang/String;)Ljava/sql/Time;", "jc_sqltime_valueOf", "i64", "i64")
	inst("java/sql/Time", "toString", "()Ljava/lang/String;", "jc_sqltime_toString", "i64")
	inst("java/sql/Time", "getYear", "()I", "jc_sql_date_no_time", "i32")
	inst("java/sql/Time", "getMonth", "()I", "jc_sql_date_no_time", "i32")
	inst("java/sql/Time", "getDay", "()I", "jc_sql_date_no_time", "i32")
	inst("java/sql/Time", "getDate", "()I", "jc_sql_date_no_time", "i32")
	inst("java/sql/Time", "setYear", "(I)V", "jc_sql_date_no_time_void", "void", "i32")
	inst("java/sql/Time", "setMonth", "(I)V", "jc_sql_date_no_time_void", "void", "i32")
	inst("java/sql/Time", "setDate", "(I)V", "jc_sql_date_no_time_void", "void", "i32")
	stat("java/sql/Time", "valueOf", "(Ljava/time/LocalTime;)Ljava/sql/Time;", "jc_sqltime_valueOf_localtime", "i64", "i64")
	inst("java/sql/Time", "toLocalTime", "()Ljava/time/LocalTime;", "jc_sqltime_toLocalTime", "i64")
	inst("java/sql/Time", "toInstant", "()Ljava/time/Instant;", "jc_sql_unsupported", "i64")

	inst("java/sql/Timestamp", "<init>", "(J)V", "jc_sqlts_init_long", "void", "i64")
	inst("java/sql/Timestamp", "<init>", "(IIIIIII)V", "jc_sqlts_init_ymdhmsn", "void", "i32", "i32", "i32", "i32", "i32", "i32", "i32")
	inst("java/sql/Timestamp", "setTime", "(J)V", "jc_sqlts_setTime", "void", "i64")
	inst("java/sql/Timestamp", "getTime", "()J", "jc_sqlts_getTime", "i64")
	stat("java/sql/Timestamp", "valueOf", "(Ljava/lang/String;)Ljava/sql/Timestamp;", "jc_sqlts_valueOf", "i64", "i64")
	inst("java/sql/Timestamp", "toString", "()Ljava/lang/String;", "jc_sqlts_toString", "i64")
	inst("java/sql/Timestamp", "getNanos", "()I", "jc_sqlts_getNanos", "i32")
	inst("java/sql/Timestamp", "setNanos", "(I)V", "jc_sqlts_setNanos", "void", "i32")
	inst("java/sql/Timestamp", "equals", "(Ljava/sql/Timestamp;)Z", "jc_sqlts_equals_ts", "i32", "i64")
	inst("java/sql/Timestamp", "equals", "(Ljava/lang/Object;)Z", "jc_sqlts_equals_obj", "i32", "i64")
	inst("java/sql/Timestamp", "before", "(Ljava/sql/Timestamp;)Z", "jc_sqlts_before", "i32", "i64")
	inst("java/sql/Timestamp", "after", "(Ljava/sql/Timestamp;)Z", "jc_sqlts_after", "i32", "i64")
	inst("java/sql/Timestamp", "compareTo", "(Ljava/sql/Timestamp;)I", "jc_sqlts_compareTo_ts", "i32", "i64")
	inst("java/sql/Timestamp", "compareTo", "(Ljava/util/Date;)I", "jc_sqlts_compareTo_date", "i32", "i64")
	inst("java/sql/Timestamp", "compareTo", "(Ljava/lang/Object;)I", "jc_sqlts_compareTo_obj", "i32", "i64")
	inst("java/sql/Timestamp", "hashCode", "()I", "jc_sqlts_hashCode", "i32")
	stat("java/sql/Timestamp", "valueOf", "(Ljava/time/LocalDateTime;)Ljava/sql/Timestamp;", "jc_sqlts_valueOf_ldt", "i64", "i64")
	inst("java/sql/Timestamp", "toLocalDateTime", "()Ljava/time/LocalDateTime;", "jc_sqlts_toLocalDateTime", "i64")
	stat("java/sql/Timestamp", "from", "(Ljava/time/Instant;)Ljava/sql/Timestamp;", "jc_sqlts_from_instant", "i64", "i64")
	inst("java/sql/Timestamp", "toInstant", "()Ljava/time/Instant;", "jc_sqlts_toInstant", "i64")

	// DriverPropertyInfo.
	inst("java/sql/DriverPropertyInfo", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_dpi_init", "void", "i64", "i64")

	// JDBCType and the other JDBC enums.
	en := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: params, Requires: jdbcEnumReq})
	}
	en("java/sql/JDBCType", "values", "()[Ljava/sql/JDBCType;", "jc_jdbctype_values", "i64")
	en("java/sql/JDBCType", "valueOf", "(Ljava/lang/String;)Ljava/sql/JDBCType;", "jc_jdbctype_valueOf_name", "i64", "i64")
	en("java/sql/JDBCType", "valueOf", "(I)Ljava/sql/JDBCType;", "jc_jdbctype_valueOf_int", "i64", "i32")
	eni := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: jdbcEnumReq})
	}
	eni("java/sql/JDBCType", "getName", "()Ljava/lang/String;", "jc_jdbctype_getName", "i64")
	eni("java/sql/JDBCType", "getVendor", "()Ljava/lang/String;", "jc_jdbctype_getVendor", "i64")
	eni("java/sql/JDBCType", "getVendorTypeNumber", "()Ljava/lang/Integer;", "jc_jdbctype_getVendorTypeNumber", "i64")
	en("java/sql/RowIdLifetime", "values", "()[Ljava/sql/RowIdLifetime;", "jc_rowid_values", "i64")
	en("java/sql/RowIdLifetime", "valueOf", "(Ljava/lang/String;)Ljava/sql/RowIdLifetime;", "jc_rowid_valueOf_name", "i64", "i64")
	en("java/sql/ClientInfoStatus", "values", "()[Ljava/sql/ClientInfoStatus;", "jc_clientinfo_values", "i64")
	en("java/sql/ClientInfoStatus", "valueOf", "(Ljava/lang/String;)Ljava/sql/ClientInfoStatus;", "jc_clientinfo_valueOf_name", "i64", "i64")
	en("java/sql/PseudoColumnUsage", "values", "()[Ljava/sql/PseudoColumnUsage;", "jc_pseudocolumn_values", "i64")
	en("java/sql/PseudoColumnUsage", "valueOf", "(Ljava/lang/String;)Ljava/sql/PseudoColumnUsage;", "jc_pseudocolumn_valueOf_name", "i64", "i64")

	// javax.sql event types.
	evReq := []string{"java/util/EventObject", "java/util/EventListener",
		"javax/sql/ConnectionEvent", "javax/sql/StatementEvent",
		"javax/sql/PooledConnection", "java/sql/SQLException",
		"java/sql/PreparedStatement", "java/lang/IllegalArgumentException"}
	ev := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: evReq})
	}
	ev("java/util/EventObject", "<init>", "(Ljava/lang/Object;)V", "jc_eventobject_init", "void", "i64")
	ev("java/util/EventObject", "getSource", "()Ljava/lang/Object;", "jc_eventobject_getSource", "i64")
	ev("javax/sql/ConnectionEvent", "<init>", "(Ljavax/sql/PooledConnection;)V", "jc_connectionevent_init", "void", "i64")
	ev("javax/sql/ConnectionEvent", "<init>", "(Ljavax/sql/PooledConnection;Ljava/sql/SQLException;)V", "jc_connectionevent_init_ex", "void", "i64", "i64")
	ev("javax/sql/ConnectionEvent", "getSQLException", "()Ljava/sql/SQLException;", "jc_connectionevent_getSQLException", "i64")
	ev("javax/sql/StatementEvent", "<init>", "(Ljavax/sql/PooledConnection;Ljava/sql/PreparedStatement;)V", "jc_statementevent_init", "void", "i64", "i64")
	ev("javax/sql/StatementEvent", "<init>", "(Ljavax/sql/PooledConnection;Ljava/sql/PreparedStatement;Ljava/sql/SQLException;)V", "jc_statementevent_init_ex", "void", "i64", "i64", "i64")
	ev("javax/sql/StatementEvent", "getStatement", "()Ljava/sql/PreparedStatement;", "jc_statementevent_getStatement", "i64")
	ev("javax/sql/StatementEvent", "getSQLException", "()Ljava/sql/SQLException;", "jc_statementevent_getSQLException", "i64")
	ev("javax/sql/RowSetEvent", "<init>", "(Ljavax/sql/RowSet;)V", "jc_rowsetevent_init", "void", "i64")

	// javax.transaction.xa support used by XADataSource/XAConnection.
	xaReq := []string{"javax/transaction/xa/XAException", "java/lang/Exception",
		"java/lang/String", "java/lang/Throwable"}
	xam := func(name, desc, sym, ret string, params ...string) {
		add("javax/transaction/xa/XAException", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: params, Instance: true, Requires: xaReq})
	}
	xam("<init>", "(I)V", "jc_xaexc_init_code", "void", "i64", "i32")
	xam("<init>", "(ILjava/lang/String;)V", "jc_xaexc_init_code_reason", "void", "i64", "i32", "i64")
	xam("<init>", "(ILjava/lang/Throwable;)V", "jc_xaexc_init_code_cause", "void", "i64", "i32", "i64")
	xam("<init>", "(ILjava/lang/String;Ljava/lang/Throwable;)V", "jc_xaexc_init_code_reason_cause", "void", "i64", "i32", "i64", "i64")
	xam("getErrorCode", "()I", "jc_xaexc_getErrorCode", "i32", "i64")

	add("javax/sql/rowset/RowSetWarning", "getNextWarning", "()Ljavax/sql/rowset/RowSetWarning;", &Intrinsic{Sym: "jc_rowsetwarning_getNextWarning", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"javax/sql/rowset/RowSetWarning", "java/sql/SQLException"}})
	add("javax/sql/rowset/RowSetWarning", "setNextWarning", "(Ljavax/sql/rowset/RowSetWarning;)V", &Intrinsic{Sym: "jc_rowsetwarning_setNextWarning", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"javax/sql/rowset/RowSetWarning", "java/sql/SQLException"}})
}
