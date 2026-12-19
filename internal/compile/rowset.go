package compile

// java.sql.rowset provider surface: RowSetProvider/RowSetFactory and the
// CachedRowSet/WebRowSet/JdbcRowSet implementations backed by runtime/jc_rowset.c.

var rowsetReq = []string{
	"com/sun/rowset/CachedRowSetImpl", "com/sun/rowset/WebRowSetImpl",
	"com/sun/rowset/JdbcRowSetImpl", "com/sun/rowset/FilteredRowSetImpl",
	"com/sun/rowset/JoinRowSetImpl", "com/sun/rowset/RowSetFactoryImpl",
	"com/sun/rowset/providers/RIOptimisticProvider",
	"javax/sql/rowset/BaseRowSet", "javax/sql/rowset/CachedRowSet",
	"javax/sql/rowset/WebRowSet", "javax/sql/rowset/JdbcRowSet",
	"javax/sql/rowset/FilteredRowSet", "javax/sql/rowset/JoinRowSet",
	"javax/sql/rowset/Joinable", "javax/sql/rowset/Predicate",
	"javax/sql/rowset/RowSetFactory", "javax/sql/rowset/RowSetMetaDataImpl",
	"javax/sql/rowset/RowSetWarning", "javax/sql/rowset/spi/SyncProvider",
	"javax/sql/rowset/spi/SyncProviderException", "javax/sql/rowset/spi/SyncFactoryException",
	"javax/sql/RowSet", "javax/sql/RowSetListener", "javax/sql/RowSetEvent",
	"javax/sql/RowSetInternal", "javax/sql/RowSetMetaData",
	"java/sql/ResultSetMetaData", "java.sql.SQLWarning", "java/sql/SQLException",
	"java/io/StringWriter", "java/io/StringReader",
	"java/io/ByteArrayOutputStream", "java/io/ByteArrayInputStream",
	"java/io/Writer", "java/io/Reader", "java/io/OutputStream", "java/io/InputStream",
	"java/util/ArrayList", "java/util/Collection",
	"java/lang/String", "java/lang/Object", "java/lang/Integer", "java/lang/Long",
	"java/lang/Short", "java/lang/Byte", "java/lang/Boolean", "java/lang/Double",
	"java/lang/Float", "java/lang/Number", "java/math/BigDecimal",
	"java/sql/Date", "java/sql/Time", "java/sql/Timestamp",
	"[B", "[I", "[Ljava/lang/String;", "[Ljava/lang/Object;", "[Ljava/sql/RowSet;",
	"java/lang/IllegalArgumentException", "java/lang/UnsupportedOperationException",
	"java/lang/NullPointerException", "java/lang/ClassCastException",
}

func init() {
	metaMethods := [][2]string{
		{"getCatalogName", "(I)Ljava/lang/String;"},
		{"getColumnClassName", "(I)Ljava/lang/String;"},
		{"getColumnCount", "()I"},
		{"getColumnDisplaySize", "(I)I"},
		{"getColumnLabel", "(I)Ljava/lang/String;"},
		{"getColumnName", "(I)Ljava/lang/String;"},
		{"getColumnType", "(I)I"},
		{"getColumnTypeName", "(I)Ljava/lang/String;"},
		{"getPrecision", "(I)I"},
		{"getScale", "(I)I"},
		{"getSchemaName", "(I)Ljava/lang/String;"},
		{"getTableName", "(I)Ljava/lang/String;"},
		{"isAutoIncrement", "(I)Z"},
		{"isCaseSensitive", "(I)Z"},
		{"isCurrency", "(I)Z"},
		{"isDefinitelyWritable", "(I)Z"},
		{"isNullable", "(I)I"},
		{"isReadOnly", "(I)Z"},
		{"isSearchable", "(I)Z"},
		{"isSigned", "(I)Z"},
		{"isWritable", "(I)Z"},
	}
	metaSetMethods := [][2]string{
		{"setAutoIncrement", "(IZ)V"},
		{"setCaseSensitive", "(IZ)V"},
		{"setCatalogName", "(ILjava/lang/String;)V"},
		{"setColumnCount", "(I)V"},
		{"setColumnDisplaySize", "(II)V"},
		{"setColumnLabel", "(ILjava/lang/String;)V"},
		{"setColumnName", "(ILjava/lang/String;)V"},
		{"setColumnType", "(II)V"},
		{"setColumnTypeName", "(ILjava/lang/String;)V"},
		{"setCurrency", "(IZ)V"},
		{"setNullable", "(II)V"},
		{"setPrecision", "(II)V"},
		{"setScale", "(II)V"},
		{"setSchemaName", "(ILjava/lang/String;)V"},
		{"setSearchable", "(IZ)V"},
		{"setSigned", "(IZ)V"},
		{"setTableName", "(ILjava/lang/String;)V"},
	}
	// Extend metadata interfaces with the full getter/setter surface.
	for _, owner := range []string{"java/sql/ResultSetMetaData", "javax/sql/RowSetMetaData", "javax/sql/rowset/RowSetMetaDataImpl"} {
		if def, ok := builtinDefs[owner]; ok {
			seen := map[string]bool{}
			for _, m := range def.Methods {
				seen[m[0]+m[1]] = true
			}
			for _, m := range metaMethods {
				if !seen[m[0]+m[1]] {
					def.Methods = append(def.Methods, m)
				}
			}
			if owner != "java/sql/ResultSetMetaData" {
				for _, m := range metaSetMethods {
					if !seen[m[0]+m[1]] {
						def.Methods = append(def.Methods, m)
					}
				}
			}
			builtinDefs[owner] = def
		}
	}

	// Provider implementations and SPI value types.
	for name, def := range map[string]builtinDef{
		"com/sun/rowset/CachedRowSetImpl":               {Name: "com/sun/rowset/CachedRowSetImpl", Super: "javax/sql/rowset/BaseRowSet", Size: 16},
		"com/sun/rowset/WebRowSetImpl":                  {Name: "com/sun/rowset/WebRowSetImpl", Super: "com/sun/rowset/CachedRowSetImpl", Size: 16},
		"com/sun/rowset/JdbcRowSetImpl":                 {Name: "com/sun/rowset/JdbcRowSetImpl", Super: "javax/sql/rowset/BaseRowSet", Size: 16},
		"com/sun/rowset/FilteredRowSetImpl":             {Name: "com/sun/rowset/FilteredRowSetImpl", Super: "com/sun/rowset/WebRowSetImpl", Size: 16},
		"com/sun/rowset/JoinRowSetImpl":                 {Name: "com/sun/rowset/JoinRowSetImpl", Super: "com/sun/rowset/WebRowSetImpl", Size: 16},
		"com/sun/rowset/RowSetFactoryImpl":              {Name: "com/sun/rowset/RowSetFactoryImpl", Super: "java/lang/Object", Size: 16},
		"com/sun/rowset/providers/RIOptimisticProvider": {Name: "com/sun/rowset/providers/RIOptimisticProvider", Super: "javax/sql/rowset/spi/SyncProvider", Size: 16},
		"javax/sql/rowset/spi/SyncProvider": {Name: "javax/sql/rowset/spi/SyncProvider", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"getDataSourceLock", "()I"},
				{"getProviderGrade", "()I"},
				{"getProviderID", "()Ljava/lang/String;"},
				{"getRowSetReader", "()Ljavax/sql/RowSetReader;"},
				{"getRowSetWriter", "()Ljavax/sql/RowSetWriter;"},
				{"getVendor", "()Ljava/lang/String;"},
				{"getVersion", "()Ljava/lang/String;"},
				{"setDataSourceLock", "(I)V"},
				{"supportsUpdatableView", "()I"},
			}},
		"javax/sql/rowset/spi/SyncProviderException": {Name: "javax/sql/rowset/spi/SyncProviderException", Super: "java/sql/SQLException", Size: 64},
		"javax/sql/rowset/spi/SyncFactoryException":  {Name: "javax/sql/rowset/spi/SyncFactoryException", Super: "java/sql/SQLException", Size: 64},
	} {
		builtinDefs[name] = def
	}
	rowsetBaseIfaces := []string{
		"javax/sql/RowSet", "java/sql/ResultSet", "java/sql/Wrapper",
		"java/lang/AutoCloseable", "java/io/Serializable", "java/lang/Cloneable",
	}
	cachedIfaces := append(append([]string{
		"javax/sql/rowset/CachedRowSet", "javax/sql/rowset/Joinable",
		"javax/sql/RowSetInternal",
	}, rowsetBaseIfaces...))
	webIfaces := append([]string{"javax/sql/rowset/WebRowSet"}, cachedIfaces...)
	builtinIfaces["com/sun/rowset/CachedRowSetImpl"] = cachedIfaces
	builtinIfaces["com/sun/rowset/WebRowSetImpl"] = webIfaces
	builtinIfaces["com/sun/rowset/JdbcRowSetImpl"] = append([]string{
		"javax/sql/rowset/JdbcRowSet", "javax/sql/rowset/Joinable",
	}, rowsetBaseIfaces...)
	builtinIfaces["com/sun/rowset/FilteredRowSetImpl"] = append([]string{"javax/sql/rowset/FilteredRowSet"}, webIfaces...)
	builtinIfaces["com/sun/rowset/JoinRowSetImpl"] = append([]string{"javax/sql/rowset/JoinRowSet"}, webIfaces...)
	builtinIfaces["com/sun/rowset/RowSetFactoryImpl"] = []string{"javax/sql/rowset/RowSetFactory"}
	builtinIfaces["javax/sql/rowset/RowSetMetaDataImpl"] = []string{
		"javax/sql/RowSetMetaData", "java/sql/ResultSetMetaData", "java/sql/Wrapper", "java/io/Serializable",
	}
	builtinIfaces["javax/sql/rowset/spi/SyncProviderException"] = []string{"java/io/Serializable", "java/lang/Iterable"}
	builtinIfaces["javax/sql/rowset/spi/SyncFactoryException"] = []string{"java/io/Serializable", "java/lang/Iterable"}

	// XAException exposes its public errorCode field at offset 40.
	if def, ok := builtinDefs["javax/transaction/xa/XAException"]; ok {
		def.Fields = map[string]int{"errorCodeI": 40}
		builtinDefs["javax/transaction/xa/XAException"] = def
	}

	add := func(owner, name, desc, sym, ret string, instance bool, params ...string) {
		in := &Intrinsic{Sym: sym, Ret: ret, Params: params, Instance: instance, Requires: rowsetReq}
		if instance && len(params) > 0 {
			in.Recv = true
		}
		intrinsics[intKey(owner, name, desc)] = in
	}
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, sym, ret, true, append([]string{"i64"}, params...)...)
	}
	stat := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, sym, ret, false, params...)
	}

	const rowset = "javax/sql/RowSet"
	// RowSet + ResultSet common surface (registered under RowSet and copied to
	// all rowset interfaces because the compiler resolves intrinsics by the
	// static receiver type).
	inst(rowset, "getObject", "(I)Ljava/lang/Object;", "jc_rowset_getObject", "i64", "i32")
	inst(rowset, "getObject", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_rowset_getObject_name", "i64", "i64")
	inst(rowset, "getString", "(I)Ljava/lang/String;", "jc_rowset_getString", "i64", "i32")
	inst(rowset, "getString", "(Ljava/lang/String;)Ljava/lang/String;", "jc_rowset_getString_name", "i64", "i64")
	inst(rowset, "getNString", "(I)Ljava/lang/String;", "jc_rowset_getString", "i64", "i32")
	inst(rowset, "getNString", "(Ljava/lang/String;)Ljava/lang/String;", "jc_rowset_getString_name", "i64", "i64")
	inst(rowset, "getInt", "(I)I", "jc_rowset_getInt", "i32", "i32")
	inst(rowset, "getInt", "(Ljava/lang/String;)I", "jc_rowset_getInt_name", "i32", "i64")
	inst(rowset, "getLong", "(I)J", "jc_rowset_getLong", "i64", "i32")
	inst(rowset, "getLong", "(Ljava/lang/String;)J", "jc_rowset_getLong_name", "i64", "i64")
	inst(rowset, "getShort", "(I)S", "jc_rowset_getShort", "i32", "i32")
	inst(rowset, "getShort", "(Ljava/lang/String;)S", "jc_rowset_getShort_name", "i32", "i64")
	inst(rowset, "getByte", "(I)B", "jc_rowset_getByte", "i32", "i32")
	inst(rowset, "getByte", "(Ljava/lang/String;)B", "jc_rowset_getByte_name", "i32", "i64")
	inst(rowset, "getBoolean", "(I)Z", "jc_rowset_getBoolean", "i32", "i32")
	inst(rowset, "getBoolean", "(Ljava/lang/String;)Z", "jc_rowset_getBoolean_name", "i32", "i64")
	inst(rowset, "getDouble", "(I)D", "jc_rowset_getDouble", "i64", "i32")
	inst(rowset, "getDouble", "(Ljava/lang/String;)D", "jc_rowset_getDouble_name", "i64", "i64")
	inst(rowset, "getFloat", "(I)F", "jc_rowset_getFloat", "i64", "i32")
	inst(rowset, "getFloat", "(Ljava/lang/String;)F", "jc_rowset_getFloat_name", "i64", "i64")
	inst(rowset, "getBigDecimal", "(I)Ljava/math/BigDecimal;", "jc_rowset_getBigDecimal", "i64", "i32")
	inst(rowset, "getBigDecimal", "(Ljava/lang/String;)Ljava/math/BigDecimal;", "jc_rowset_getBigDecimal_name", "i64", "i64")
	inst(rowset, "getBytes", "(I)[B", "jc_rowset_getBytes", "i64", "i32")
	inst(rowset, "getBytes", "(Ljava/lang/String;)[B", "jc_rowset_getBytes_name", "i64", "i64")
	inst(rowset, "getDate", "(I)Ljava/sql/Date;", "jc_rowset_getDate", "i64", "i32")
	inst(rowset, "getDate", "(Ljava/lang/String;)Ljava/sql/Date;", "jc_rowset_getDate_name", "i64", "i64")
	inst(rowset, "getTime", "(I)Ljava/sql/Time;", "jc_rowset_getTime", "i64", "i32")
	inst(rowset, "getTime", "(Ljava/lang/String;)Ljava/sql/Time;", "jc_rowset_getTime_name", "i64", "i64")
	inst(rowset, "getTimestamp", "(I)Ljava/sql/Timestamp;", "jc_rowset_getTimestamp", "i64", "i32")
	inst(rowset, "getTimestamp", "(Ljava/lang/String;)Ljava/sql/Timestamp;", "jc_rowset_getTimestamp_name", "i64", "i64")
	inst(rowset, "wasNull", "()Z", "jc_rowset_wasNull", "i32")
	inst(rowset, "findColumn", "(Ljava/lang/String;)I", "jc_rowset_findColumn", "i32", "i64")
	inst(rowset, "getMetaData", "()Ljava/sql/ResultSetMetaData;", "jc_rowset_getMetaData", "i64")
	inst(rowset, "getRow", "()I", "jc_rowset_getRow", "i32")
	inst(rowset, "getWarnings", "()Ljava/sql/SQLWarning;", "jc_rowset_getWarnings", "i64")
	inst(rowset, "clearWarnings", "()V", "jc_rowset_clearWarnings", "void")
	inst(rowset, "next", "()Z", "jc_rowset_next", "i32")
	inst(rowset, "previous", "()Z", "jc_rowset_previous", "i32")
	inst(rowset, "first", "()Z", "jc_rowset_first", "i32")
	inst(rowset, "last", "()Z", "jc_rowset_last", "i32")
	inst(rowset, "absolute", "(I)Z", "jc_rowset_absolute", "i32", "i32")
	inst(rowset, "relative", "(I)Z", "jc_rowset_relative", "i32", "i32")
	inst(rowset, "beforeFirst", "()V", "jc_rowset_beforeFirst", "void")
	inst(rowset, "afterLast", "()V", "jc_rowset_afterLast", "void")
	inst(rowset, "isBeforeFirst", "()Z", "jc_rowset_isBeforeFirst", "i32")
	inst(rowset, "isAfterLast", "()Z", "jc_rowset_isAfterLast", "i32")
	inst(rowset, "isFirst", "()Z", "jc_rowset_isFirst", "i32")
	inst(rowset, "isLast", "()Z", "jc_rowset_isLast", "i32")
	inst(rowset, "close", "()V", "jc_rowset_close", "void")
	inst(rowset, "isClosed", "()Z", "jc_rowset_isClosed", "i32")
	inst(rowset, "updateNull", "(I)V", "jc_rowset_updateNull", "void", "i32")
	inst(rowset, "updateNull", "(Ljava/lang/String;)V", "jc_rowset_updateNull_name", "void", "i64")
	inst(rowset, "updateBoolean", "(IZ)V", "jc_rowset_updateBoolean", "void", "i32", "i32")
	inst(rowset, "updateBoolean", "(Ljava/lang/String;Z)V", "jc_rowset_updateBoolean_name", "void", "i64", "i32")
	inst(rowset, "updateByte", "(IB)V", "jc_rowset_updateByte", "void", "i32", "i32")
	inst(rowset, "updateByte", "(Ljava/lang/String;B)V", "jc_rowset_updateByte_name", "void", "i64", "i32")
	inst(rowset, "updateShort", "(IS)V", "jc_rowset_updateShort", "void", "i32", "i32")
	inst(rowset, "updateShort", "(Ljava/lang/String;S)V", "jc_rowset_updateShort_name", "void", "i64", "i32")
	inst(rowset, "updateInt", "(II)V", "jc_rowset_updateInt", "void", "i32", "i32")
	inst(rowset, "updateInt", "(Ljava/lang/String;I)V", "jc_rowset_updateInt_name", "void", "i64", "i32")
	inst(rowset, "updateLong", "(IJ)V", "jc_rowset_updateLong", "void", "i32", "i64")
	inst(rowset, "updateLong", "(Ljava/lang/String;J)V", "jc_rowset_updateLong_name", "void", "i64", "i64")
	inst(rowset, "updateFloat", "(IF)V", "jc_rowset_updateFloat", "void", "i32", "i64")
	inst(rowset, "updateFloat", "(Ljava/lang/String;F)V", "jc_rowset_updateFloat_name", "void", "i64", "i64")
	inst(rowset, "updateDouble", "(ID)V", "jc_rowset_updateDouble", "void", "i32", "i64")
	inst(rowset, "updateDouble", "(Ljava/lang/String;D)V", "jc_rowset_updateDouble_name", "void", "i64", "i64")
	inst(rowset, "updateString", "(ILjava/lang/String;)V", "jc_rowset_updateString", "void", "i32", "i64")
	inst(rowset, "updateString", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_rowset_updateString_name", "void", "i64", "i64")
	inst(rowset, "updateObject", "(ILjava/lang/Object;)V", "jc_rowset_updateObject", "void", "i32", "i64")
	inst(rowset, "updateObject", "(ILjava/lang/Object;I)V", "jc_rowset_updateObject_scale", "void", "i32", "i64", "i32")
	inst(rowset, "updateObject", "(Ljava/lang/String;Ljava/lang/Object;)V", "jc_rowset_updateObject_name", "void", "i64", "i64")
	inst(rowset, "updateBytes", "(I[B)V", "jc_rowset_updateBytes", "void", "i32", "i64")
	inst(rowset, "updateBytes", "(Ljava/lang/String;[B)V", "jc_rowset_updateBytes_name", "void", "i64", "i64")
	inst(rowset, "updateDate", "(ILjava/sql/Date;)V", "jc_rowset_updateObject", "void", "i32", "i64")
	inst(rowset, "updateTime", "(ILjava/sql/Time;)V", "jc_rowset_updateObject", "void", "i32", "i64")
	inst(rowset, "updateTimestamp", "(ILjava/sql/Timestamp;)V", "jc_rowset_updateObject", "void", "i32", "i64")
	inst(rowset, "updateRow", "()V", "jc_rowset_updateRow", "void")
	inst(rowset, "insertRow", "()V", "jc_rowset_insertRow", "void")
	inst(rowset, "deleteRow", "()V", "jc_rowset_deleteRow", "void")
	inst(rowset, "moveToInsertRow", "()V", "jc_rowset_moveToInsertRow", "void")
	inst(rowset, "moveToCurrentRow", "()V", "jc_rowset_moveToCurrentRow", "void")
	inst(rowset, "cancelRowUpdates", "()V", "jc_rowset_cancelRowUpdates", "void")
	inst(rowset, "refreshRow", "()V", "jc_rowset_refreshRow", "void")
	inst(rowset, "rowDeleted", "()Z", "jc_rowset_rowDeleted", "i32")
	inst(rowset, "rowInserted", "()Z", "jc_rowset_rowInserted", "i32")
	inst(rowset, "rowUpdated", "()Z", "jc_rowset_rowUpdated", "i32")
	inst(rowset, "isReadOnly", "()Z", "jc_rowset_isReadOnly", "i32")
	inst(rowset, "isWritable", "(I)Z", "jc_rowset_isWritable", "i32", "i32")
	inst(rowset, "isDefinitelyWritable", "(I)Z", "jc_rowset_isDefinitelyWritable", "i32", "i32")
	inst(rowset, "getType", "()I", "jc_rowset_getType", "i32")
	inst(rowset, "getConcurrency", "()I", "jc_rowset_getConcurrency", "i32")
	inst(rowset, "getFetchDirection", "()I", "jc_rowset_getFetchDirection", "i32")
	inst(rowset, "getFetchSize", "()I", "jc_rowset_getFetchSize", "i32")
	inst(rowset, "setFetchDirection", "(I)V", "jc_rowset_setFetchDirection", "void", "i32")
	inst(rowset, "setFetchSize", "(I)V", "jc_rowset_setFetchSize", "void", "i32")
	inst(rowset, "setCommand", "(Ljava/lang/String;)V", "jc_rowset_setCommand", "void", "i64")
	inst(rowset, "getCommand", "()Ljava/lang/String;", "jc_rowset_getCommand", "i64")
	inst(rowset, "setUrl", "(Ljava/lang/String;)V", "jc_rowset_setUrl", "void", "i64")
	inst(rowset, "getUrl", "()Ljava/lang/String;", "jc_rowset_getUrl", "i64")
	inst(rowset, "setDataSourceName", "(Ljava/lang/String;)V", "jc_rowset_setDataSourceName", "void", "i64")
	inst(rowset, "getDataSourceName", "()Ljava/lang/String;", "jc_rowset_getDataSourceName", "i64")
	inst(rowset, "setUsername", "(Ljava/lang/String;)V", "jc_rowset_setUsername", "void", "i64")
	inst(rowset, "getUsername", "()Ljava/lang/String;", "jc_rowset_getUsername", "i64")
	inst(rowset, "setPassword", "(Ljava/lang/String;)V", "jc_rowset_setPassword", "void", "i64")
	inst(rowset, "getPassword", "()Ljava/lang/String;", "jc_rowset_getPassword", "i64")
	inst(rowset, "setTransactionIsolation", "(I)V", "jc_rowset_setTransactionIsolation", "void", "i32")
	inst(rowset, "getTransactionIsolation", "()I", "jc_rowset_getTransactionIsolation", "i32")
	inst(rowset, "setType", "(I)V", "jc_rowset_setType", "void", "i32")
	inst(rowset, "setConcurrency", "(I)V", "jc_rowset_setConcurrency", "void", "i32")
	inst(rowset, "setReadOnly", "(Z)V", "jc_rowset_setReadOnly", "void", "i32")
	inst(rowset, "setEscapeProcessing", "(Z)V", "jc_rowset_setEscapeProcessing", "void", "i32")
	inst(rowset, "getEscapeProcessing", "()Z", "jc_rowset_getEscapeProcessing", "i32")
	inst(rowset, "setMaxFieldSize", "(I)V", "jc_rowset_setMaxFieldSize", "void", "i32")
	inst(rowset, "getMaxFieldSize", "()I", "jc_rowset_getMaxFieldSize", "i32")
	inst(rowset, "setMaxRows", "(I)V", "jc_rowset_setMaxRows", "void", "i32")
	inst(rowset, "getMaxRows", "()I", "jc_rowset_getMaxRows", "i32")
	inst(rowset, "setQueryTimeout", "(I)V", "jc_rowset_setQueryTimeout", "void", "i32")
	inst(rowset, "getQueryTimeout", "()I", "jc_rowset_getQueryTimeout", "i32")
	inst(rowset, "setShowDeleted", "(Z)V", "jc_rowset_setShowDeleted", "void", "i32")
	inst(rowset, "getShowDeleted", "()Z", "jc_rowset_getShowDeleted", "i32")
	inst(rowset, "setTypeMap", "(Ljava/util/Map;)V", "jc_rowset_setTypeMap", "void", "i64")
	inst(rowset, "getTypeMap", "()Ljava/util/Map;", "jc_rowset_getTypeMap", "i64")
	inst(rowset, "addRowSetListener", "(Ljavax/sql/RowSetListener;)V", "jc_rowset_addListener", "void", "i64")
	inst(rowset, "removeRowSetListener", "(Ljavax/sql/RowSetListener;)V", "jc_rowset_removeListener", "void", "i64")
	inst(rowset, "clearParameters", "()V", "jc_rowset_clearParameters", "void")
	inst(rowset, "setNull", "(II)V", "jc_rowset_setNull", "void", "i32", "i32")
	inst(rowset, "setNull", "(Ljava/lang/String;I)V", "jc_rowset_setNull_name", "void", "i64", "i32")
	inst(rowset, "setBoolean", "(IZ)V", "jc_rowset_setBoolean", "void", "i32", "i32")
	inst(rowset, "setByte", "(IB)V", "jc_rowset_setByte", "void", "i32", "i32")
	inst(rowset, "setShort", "(IS)V", "jc_rowset_setShort", "void", "i32", "i32")
	inst(rowset, "setInt", "(II)V", "jc_rowset_setInt", "void", "i32", "i32")
	inst(rowset, "setLong", "(IJ)V", "jc_rowset_setLong", "void", "i32", "i64")
	inst(rowset, "setFloat", "(IF)V", "jc_rowset_setFloat", "void", "i32", "i64")
	inst(rowset, "setDouble", "(ID)V", "jc_rowset_setDouble", "void", "i32", "i64")
	inst(rowset, "setString", "(ILjava/lang/String;)V", "jc_rowset_setString", "void", "i32", "i64")
	inst(rowset, "setString", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_rowset_setString_name", "void", "i64", "i64")
	inst(rowset, "setObject", "(ILjava/lang/Object;)V", "jc_rowset_setObject", "void", "i32", "i64")
	inst(rowset, "setObject", "(ILjava/lang/Object;I)V", "jc_rowset_setObject_type", "void", "i32", "i64", "i32")
	inst(rowset, "setBytes", "(I[B)V", "jc_rowset_setObject", "void", "i32", "i64")
	inst(rowset, "setDate", "(ILjava/sql/Date;)V", "jc_rowset_setObject", "void", "i32", "i64")
	inst(rowset, "setTime", "(ILjava/sql/Time;)V", "jc_rowset_setObject", "void", "i32", "i64")
	inst(rowset, "setTimestamp", "(ILjava/sql/Timestamp;)V", "jc_rowset_setObject", "void", "i32", "i64")
	inst(rowset, "execute", "()V", "jc_rowset_execute", "void")
	inst(rowset, "getStatement", "()Ljava/sql/Statement;", "jc_rowset_getStatement", "i64")

	// CachedRowSet methods (on CachedRowSet and inherited provider interfaces).
	const cached = "javax/sql/rowset/CachedRowSet"
	inst(cached, "populate", "(Ljava/sql/ResultSet;)V", "jc_rowset_populate", "void", "i64")
	inst(cached, "populate", "(Ljava/sql/ResultSet;I)V", "jc_rowset_populate_start", "void", "i64", "i32")
	inst(cached, "execute", "(Ljava/sql/Connection;)V", "jc_rowset_execute_conn", "void", "i64")
	inst(cached, "acceptChanges", "()V", "jc_rowset_acceptChanges", "void")
	inst(cached, "acceptChanges", "(Ljava/sql/Connection;)V", "jc_rowset_acceptChanges_conn", "void", "i64")
	inst(cached, "restoreOriginal", "()V", "jc_rowset_restoreOriginal", "void")
	inst(cached, "release", "()V", "jc_rowset_close", "void")
	inst(cached, "undoDelete", "()V", "jc_rowset_undoDelete", "void")
	inst(cached, "undoInsert", "()V", "jc_rowset_undoInsert", "void")
	inst(cached, "undoUpdate", "()V", "jc_rowset_undoUpdate", "void")
	inst(cached, "columnUpdated", "(I)Z", "jc_rowset_columnUpdated", "i32", "i32")
	inst(cached, "columnUpdated", "(Ljava/lang/String;)Z", "jc_rowset_columnUpdated_name", "i32", "i64")
	inst(cached, "toCollection", "()Ljava/util/Collection;", "jc_rowset_toCollection", "i64")
	inst(cached, "toCollection", "(I)Ljava/util/Collection;", "jc_rowset_toCollection_col", "i64", "i32")
	inst(cached, "toCollection", "(Ljava/lang/String;)Ljava/util/Collection;", "jc_rowset_toCollection_name", "i64", "i64")
	inst(cached, "getSyncProvider", "()Ljavax/sql/rowset/spi/SyncProvider;", "jc_rowset_getSyncProvider", "i64")
	inst(cached, "setSyncProvider", "(Ljava/lang/String;)V", "jc_rowset_setSyncProvider", "void", "i64")
	inst(cached, "size", "()I", "jc_rowset_size", "i32")
	inst(cached, "setMetaData", "(Ljavax/sql/RowSetMetaData;)V", "jc_rowset_setMetaData", "void", "i64")
	inst(cached, "getOriginal", "()Ljava/sql/ResultSet;", "jc_rowset_getOriginal", "i64")
	inst(cached, "getOriginalRow", "()Ljava/sql/ResultSet;", "jc_rowset_getOriginalRow", "i64")
	inst(cached, "setOriginalRow", "()V", "jc_rowset_setOriginalRow", "void")
	inst(cached, "getTableName", "()Ljava/lang/String;", "jc_rowset_getTableName", "i64")
	inst(cached, "setTableName", "(Ljava/lang/String;)V", "jc_rowset_setTableName", "void", "i64")
	inst(cached, "getKeyColumns", "()[I", "jc_rowset_getKeyColumns", "i64")
	inst(cached, "setKeyColumns", "([I)V", "jc_rowset_setKeyColumns", "void", "i64")
	inst(cached, "createShared", "()Ljavax/sql/RowSet;", "jc_rowset_createShared", "i64")
	inst(cached, "createCopy", "()Ljavax/sql/rowset/CachedRowSet;", "jc_rowset_createCopy", "i64")
	inst(cached, "createCopySchema", "()Ljavax/sql/rowset/CachedRowSet;", "jc_rowset_createCopySchema", "i64")
	inst(cached, "createCopyNoConstraints", "()Ljavax/sql/rowset/CachedRowSet;", "jc_rowset_createCopyNoConstraints", "i64")
	inst(cached, "getRowSetWarnings", "()Ljavax/sql/rowset/RowSetWarning;", "jc_rowset_getWarnings", "i64")
	inst(cached, "commit", "()V", "jc_rowset_commit", "void")
	inst(cached, "rollback", "()V", "jc_rowset_rollback", "void")
	inst(cached, "rollback", "(Ljava/sql/Savepoint;)V", "jc_rowset_rollback_sp", "void", "i64")
	inst(cached, "rowSetPopulated", "(Ljavax/sql/RowSetEvent;I)V", "jc_rowset_rowSetPopulated", "void", "i64", "i32")
	inst(cached, "setPageSize", "(I)V", "jc_rowset_setPageSize", "void", "i32")
	inst(cached, "getPageSize", "()I", "jc_rowset_getPageSize", "i32")
	inst(cached, "nextPage", "()Z", "jc_rowset_nextPage", "i32")
	inst(cached, "previousPage", "()Z", "jc_rowset_previousPage", "i32")

	const joinable = "javax/sql/rowset/Joinable"
	for _, m := range []struct{ name, desc, sym string }{
		{"getMatchColumnIndexes", "()[I", "jc_rowset_getMatchColumnIndexes"},
		{"getMatchColumnNames", "()[Ljava/lang/String;", "jc_rowset_getMatchColumnNames"},
	} {
		inst(joinable, m.name, m.desc, m.sym, "i64")
	}
	inst(joinable, "setMatchColumn", "(I)V", "jc_rowset_setMatchColumn", "void", "i32")
	inst(joinable, "setMatchColumn", "(Ljava/lang/String;)V", "jc_rowset_setMatchColumn_name", "void", "i64")
	inst(joinable, "setMatchColumn", "([I)V", "jc_rowset_setMatchColumn_arr", "void", "i64")
	inst(joinable, "setMatchColumn", "([Ljava/lang/String;)V", "jc_rowset_setMatchColumn_names", "void", "i64")
	inst(joinable, "unsetMatchColumn", "(I)V", "jc_rowset_unsetMatchColumn", "void", "i32")
	inst(joinable, "unsetMatchColumn", "(Ljava/lang/String;)V", "jc_rowset_unsetMatchColumn_name", "void", "i64")
	inst(joinable, "unsetMatchColumn", "([I)V", "jc_rowset_unsetMatchColumn_arr", "void", "i64")
	inst(joinable, "unsetMatchColumn", "([Ljava/lang/String;)V", "jc_rowset_unsetMatchColumn_names", "void", "i64")

	// JdbcRowSet-specific methods.
	const jdbcrs = "javax/sql/rowset/JdbcRowSet"
	inst(jdbcrs, "getAutoCommit", "()Z", "jc_rowset_getAutoCommit", "i32")
	inst(jdbcrs, "setAutoCommit", "(Z)V", "jc_rowset_setAutoCommit", "void", "i32")
	inst(jdbcrs, "commit", "()V", "jc_rowset_commit", "void")
	inst(jdbcrs, "rollback", "()V", "jc_rowset_rollback", "void")
	inst(jdbcrs, "rollback", "(Ljava/sql/Savepoint;)V", "jc_rowset_rollback_sp", "void", "i64")
	inst(jdbcrs, "getRowSetWarnings", "()Ljavax/sql/rowset/RowSetWarning;", "jc_rowset_getWarnings", "i64")
	inst(jdbcrs, "getShowDeleted", "()Z", "jc_rowset_getShowDeleted", "i32")
	inst(jdbcrs, "setShowDeleted", "(Z)V", "jc_rowset_setShowDeleted", "void", "i32")
	inst(jdbcrs, "execute", "(Ljava/sql/Connection;)V", "jc_rowset_execute_conn", "void", "i64")

	// WebRowSet XML I/O.
	const web = "javax/sql/rowset/WebRowSet"
	inst(web, "readXml", "(Ljava/io/Reader;)V", "jc_rowset_readXml_reader", "void", "i64")
	inst(web, "readXml", "(Ljava/io/InputStream;)V", "jc_rowset_readXml_stream", "void", "i64")
	inst(web, "writeXml", "(Ljava/io/Writer;)V", "jc_rowset_writeXml_writer", "void", "i64")
	inst(web, "writeXml", "(Ljava/io/OutputStream;)V", "jc_rowset_writeXml_stream", "void", "i64")
	inst(web, "writeXml", "(Ljava/sql/ResultSet;Ljava/io/Writer;)V", "jc_rowset_writeXml_rs_writer", "void", "i64", "i64")
	inst(web, "writeXml", "(Ljava/sql/ResultSet;Ljava/io/OutputStream;)V", "jc_rowset_writeXml_rs_stream", "void", "i64", "i64")

	// FilteredRowSet / JoinRowSet provider surface.
	const filtered = "javax/sql/rowset/FilteredRowSet"
	inst(filtered, "getFilter", "()Ljavax/sql/rowset/Predicate;", "jc_rowset_getFilter", "i64")
	inst(filtered, "setFilter", "(Ljavax/sql/rowset/Predicate;)V", "jc_rowset_setFilter", "void", "i64")
	const joinrs = "javax/sql/rowset/JoinRowSet"
	inst(joinrs, "getJoinType", "()I", "jc_rowset_getJoinType", "i32")
	inst(joinrs, "setJoinType", "(I)V", "jc_rowset_setJoinType", "void", "i32")
	inst(joinrs, "supportsCrossJoin", "()Z", "jc_rowset_true", "i32")
	inst(joinrs, "supportsFullJoin", "()Z", "jc_rowset_true", "i32")
	inst(joinrs, "supportsInnerJoin", "()Z", "jc_rowset_true", "i32")
	inst(joinrs, "supportsLeftOuterJoin", "()Z", "jc_rowset_true", "i32")
	inst(joinrs, "supportsRightOuterJoin", "()Z", "jc_rowset_true", "i32")
	inst(joinrs, "getWhereClause", "()Ljava/lang/String;", "jc_rowset_getWhereClause", "i64")
	inst(joinrs, "getRowSetNames", "()[Ljava/lang/String;", "jc_rowset_getMatchColumnNames", "i64")
	inst(joinrs, "getRowSets", "()Ljava/util/Collection;", "jc_rowset_emptyCollection", "i64")
	inst(joinrs, "toCachedRowSet", "()Ljavax/sql/rowset/CachedRowSet;", "jc_rowset_createCopy", "i64")
	for _, m := range []struct{ desc, sym string }{
		{"(Ljavax/sql/RowSet;I)V", "jc_rowset_join_add"},
		{"(Ljavax/sql/RowSet;Ljava/lang/String;)V", "jc_rowset_join_add_name"},
		{"(Ljavax/sql/rowset/Joinable;)V", "jc_rowset_join_add_joinable"},
		{"([Ljavax/sql/RowSet;[I)V", "jc_rowset_join_add_many"},
		{"([Ljavax/sql/RowSet;[Ljava/lang/String;)V", "jc_rowset_join_add_many_names"},
	} {
		inst(joinrs, "addRowSet", m.desc, m.sym, "void", joinDescParams(m.desc)...)
	}

	// Factory and provider entry points.
	const factory = "javax/sql/rowset/RowSetFactory"
	inst(factory, "createCachedRowSet", "()Ljavax/sql/rowset/CachedRowSet;", "jc_rowset_factory_cached", "i64")
	inst(factory, "createWebRowSet", "()Ljavax/sql/rowset/WebRowSet;", "jc_rowset_factory_web", "i64")
	inst(factory, "createJdbcRowSet", "()Ljavax/sql/rowset/JdbcRowSet;", "jc_rowset_factory_jdbc", "i64")
	inst(factory, "createFilteredRowSet", "()Ljavax/sql/rowset/FilteredRowSet;", "jc_rowset_factory_filtered", "i64")
	inst(factory, "createJoinRowSet", "()Ljavax/sql/rowset/JoinRowSet;", "jc_rowset_factory_join", "i64")
	const provider = "javax/sql/rowset/RowSetProvider"
	stat(provider, "newFactory", "()Ljavax/sql/rowset/RowSetFactory;", "jc_rowset_provider_newFactory", "i64")
	stat(provider, "newFactory", "(Ljava/lang/ClassLoader;)Ljavax/sql/rowset/RowSetFactory;", "jc_rowset_provider_newFactory_loader", "i64", "i64")
	stat(provider, "newFactory", "(Ljava/lang/String;Ljava/lang/ClassLoader;)Ljavax/sql/rowset/RowSetFactory;", "jc_rowset_provider_newFactory_named", "i64", "i64", "i64")

	// Provider constructors.
	for _, cls := range []string{"com/sun/rowset/CachedRowSetImpl", "com/sun/rowset/WebRowSetImpl",
		"com/sun/rowset/JdbcRowSetImpl", "com/sun/rowset/FilteredRowSetImpl",
		"com/sun/rowset/JoinRowSetImpl", "com/sun/rowset/RowSetFactoryImpl",
		"javax/sql/rowset/RowSetMetaDataImpl", "com/sun/rowset/providers/RIOptimisticProvider"} {
		inst(cls, "<init>", "()V", "jc_rowset_init_obj", "void")
	}

	// RowSetMetaData getters/setters.
	metaSym := map[string]string{
		"getCatalogName": "jc_rowsetmeta_getCatalogName", "getColumnClassName": "jc_rowsetmeta_getColumnClassName",
		"getColumnCount": "jc_rowsetmeta_getColumnCount", "getColumnDisplaySize": "jc_rowsetmeta_getColumnDisplaySize",
		"getColumnLabel": "jc_rowsetmeta_getColumnLabel", "getColumnName": "jc_rowsetmeta_getColumnName",
		"getColumnType": "jc_rowsetmeta_getColumnType", "getColumnTypeName": "jc_rowsetmeta_getColumnTypeName",
		"getPrecision": "jc_rowsetmeta_getPrecision", "getScale": "jc_rowsetmeta_getScale",
		"getSchemaName": "jc_rowsetmeta_getSchemaName", "getTableName": "jc_rowsetmeta_getTableName",
		"isAutoIncrement": "jc_rowsetmeta_isAutoIncrement", "isCaseSensitive": "jc_rowsetmeta_isCaseSensitive",
		"isCurrency": "jc_rowsetmeta_isCurrency", "isDefinitelyWritable": "jc_rowsetmeta_isDefinitelyWritable",
		"isNullable": "jc_rowsetmeta_isNullable", "isReadOnly": "jc_rowsetmeta_isReadOnly",
		"isSearchable": "jc_rowsetmeta_isSearchable", "isSigned": "jc_rowsetmeta_isSigned",
		"isWritable": "jc_rowsetmeta_isWritable",
	}
	setSym := map[string]string{
		"setAutoIncrement": "jc_rowsetmeta_setAutoIncrement", "setCaseSensitive": "jc_rowsetmeta_setCaseSensitive",
		"setCatalogName": "jc_rowsetmeta_setCatalogName", "setColumnCount": "jc_rowsetmeta_setColumnCount",
		"setColumnDisplaySize": "jc_rowsetmeta_setColumnDisplaySize", "setColumnLabel": "jc_rowsetmeta_setColumnLabel",
		"setColumnName": "jc_rowsetmeta_setColumnName", "setColumnType": "jc_rowsetmeta_setColumnType",
		"setColumnTypeName": "jc_rowsetmeta_setColumnTypeName", "setCurrency": "jc_rowsetmeta_setCurrency",
		"setNullable": "jc_rowsetmeta_setNullable", "setPrecision": "jc_rowsetmeta_setPrecision",
		"setScale": "jc_rowsetmeta_setScale", "setSchemaName": "jc_rowsetmeta_setSchemaName",
		"setSearchable": "jc_rowsetmeta_setSearchable", "setSigned": "jc_rowsetmeta_setSigned",
		"setTableName": "jc_rowsetmeta_setTableName",
	}
	retOf := func(desc string) string {
		idx := len(desc) - 1
		for idx >= 0 && desc[idx] != ')' {
			idx--
		}
		if idx < 0 || idx+1 >= len(desc) {
			return "i64"
		}
		switch desc[idx+1] {
		case 'V':
			return "void"
		case 'I', 'Z', 'B', 'S':
			return "i32"
		}
		return "i64"
	}
	for owner, methods := range map[string][][2]string{
		"javax/sql/rowset/RowSetMetaDataImpl": append(append([][2]string{}, metaMethods...), metaSetMethods...),
	} {
		for _, m := range methods {
			sym := metaSym[m[0]]
			if sym == "" {
				sym = setSym[m[0]]
			}
			if sym == "" {
				continue
			}
			params := rowsetDescParams(m[1])
			ret := retOf(m[1])
			inst(owner, m[0], m[1], sym, ret, params...)
		}
	}

	// RowSetWarning constructors.
	warnReq := []string{"javax/sql/rowset/RowSetWarning", "java/sql/SQLException", "java/lang/String"}
	wconstruct := func(desc, sym string, params ...string) {
		intrinsics[intKey("javax/sql/rowset/RowSetWarning", "<init>", desc)] = &Intrinsic{
			Sym: sym, Ret: "void", Params: append([]string{"i64"}, params...), Instance: true, Recv: true, Requires: warnReq,
		}
	}
	wconstruct("()V", "jc_rowsetwarning_init0")
	wconstruct("(Ljava/lang/String;)V", "jc_rowsetwarning_init_reason", "i64")
	wconstruct("(Ljava/lang/String;Ljava/lang/String;)V", "jc_rowsetwarning_init_state", "i64", "i64")
	wconstruct("(Ljava/lang/String;Ljava/lang/String;I)V", "jc_rowsetwarning_init_full", "i64", "i64", "i32")

	// SyncProvider metadata surface.
	syncOwner := "javax/sql/rowset/spi/SyncProvider"
	inst(syncOwner, "getProviderID", "()Ljava/lang/String;", "jc_rowset_sync_getProviderID", "i64")
	inst(syncOwner, "getVendor", "()Ljava/lang/String;", "jc_rowset_sync_getVendor", "i64")
	inst(syncOwner, "getVersion", "()Ljava/lang/String;", "jc_rowset_sync_getVersion", "i64")
	inst(syncOwner, "getProviderGrade", "()I", "jc_rowset_sync_getProviderGrade", "i32")
	inst(syncOwner, "getDataSourceLock", "()I", "jc_rowset_sync_getDataSourceLock", "i32")
	inst(syncOwner, "setDataSourceLock", "(I)V", "jc_rowset_sync_setDataSourceLock", "void", "i32")
	inst(syncOwner, "supportsUpdatableView", "()I", "jc_rowset_sync_supportsUpdatableView", "i32")
	inst(syncOwner, "getRowSetReader", "()Ljavax/sql/RowSetReader;", "jc_rowset_void_obj", "i64")
	inst(syncOwner, "getRowSetWriter", "()Ljavax/sql/RowSetWriter;", "jc_rowset_void_obj", "i64")
	for _, cls := range []string{"com/sun/rowset/providers/RIOptimisticProvider"} {
		for key, in := range intrinsics {
			prefix := syncOwner + "|"
			if len(key) > len(prefix) && key[:len(prefix)] == prefix {
				intrinsics[cls+"|"+key[len(prefix):]] = in
			}
		}
	}

	// SyncProviderException/SyncFactoryException constructors.
	for _, cls := range []string{"javax/sql/rowset/spi/SyncProviderException", "javax/sql/rowset/spi/SyncFactoryException"} {
		for _, c := range []struct{ desc, sym string }{{"()V", "jc_rowsetwarning_init0"}, {"(Ljava/lang/String;)V", "jc_rowsetwarning_init_reason"}} {
			params := append([]string{"i64"}, rowsetDescParams(c.desc)...)
			intrinsics[intKey(cls, "<init>", c.desc)] = &Intrinsic{Sym: c.sym, Ret: "void",
				Params: params, Instance: true, Recv: true, Requires: rowsetReq}
		}
	}

	// Copy base RowSet intrinsics to all rowset interfaces and provider
	// classes; copy CachedRowSet intrinsics to subtypes.
	copyPrefix := func(dst, src string, skipInit bool) {
		prefix := src + "|"
		for key, in := range intrinsics {
			if len(key) <= len(prefix) || key[:len(prefix)] != prefix {
				continue
			}
			rest := key[len(prefix):]
			if skipInit && len(rest) >= 6 && rest[:6] == "<init>" {
				continue
			}
			dkey := dst + "|" + rest
			if _, exists := intrinsics[dkey]; !exists {
				intrinsics[dkey] = in
			}
		}
	}
	rowsetTypes := []string{
		"javax/sql/rowset/BaseRowSet", "javax/sql/rowset/CachedRowSet",
		"javax/sql/rowset/WebRowSet", "javax/sql/rowset/JdbcRowSet",
		"javax/sql/rowset/FilteredRowSet", "javax/sql/rowset/JoinRowSet",
		"com/sun/rowset/CachedRowSetImpl", "com/sun/rowset/WebRowSetImpl",
		"com/sun/rowset/JdbcRowSetImpl", "com/sun/rowset/FilteredRowSetImpl",
		"com/sun/rowset/JoinRowSetImpl",
	}
	for _, dst := range rowsetTypes {
		copyPrefix(dst, "javax/sql/RowSet", true)
	}
	for _, dst := range []string{
		"javax/sql/rowset/WebRowSet", "javax/sql/rowset/FilteredRowSet", "javax/sql/rowset/JoinRowSet",
		"com/sun/rowset/WebRowSetImpl", "com/sun/rowset/FilteredRowSetImpl", "com/sun/rowset/JoinRowSetImpl",
	} {
		copyPrefix(dst, "javax/sql/rowset/CachedRowSet", true)
		copyPrefix(dst, "javax/sql/rowset/Joinable", true)
	}
	for _, dst := range []string{
		"javax/sql/rowset/CachedRowSet", "com/sun/rowset/CachedRowSetImpl",
	} {
		copyPrefix(dst, "javax/sql/rowset/Joinable", true)
	}
	for _, dst := range []string{
		"javax/sql/rowset/JdbcRowSet", "com/sun/rowset/JdbcRowSetImpl",
	} {
		copyPrefix(dst, "javax/sql/rowset/Joinable", true)
	}
	for _, dst := range []string{"com/sun/rowset/RowSetFactoryImpl"} {
		copyPrefix(dst, "javax/sql/rowset/RowSetFactory", true)
	}
	// XAException: align with JDK constructors ((), (String), (int)) while
	// retaining the extended runtime forms.
	xaReq := []string{"javax/transaction/xa/XAException", "java/lang/Exception", "java/lang/String", "java/lang/Throwable"}
	for _, c := range []struct {
		desc, sym string
		params    []string
	}{
		{"()V", "jc_xaexc_init0", []string{"i64"}},
		{"(Ljava/lang/String;)V", "jc_xaexc_init_reason", []string{"i64", "i64"}},
		{"(I)V", "jc_xaexc_init_code", []string{"i64", "i32"}},
	} {
		intrinsics[intKey("javax/transaction/xa/XAException", "<init>", c.desc)] = &Intrinsic{
			Sym: c.sym, Ret: "void", Params: c.params, Instance: true, Recv: true, Requires: xaReq,
		}
	}
}

func rowsetDescParams(desc string) []string {
	var out []string
	i := 1
	for i < len(desc) && desc[i] != ')' {
		switch desc[i] {
		case 'Z', 'B', 'C', 'S', 'I':
			out = append(out, "i32")
			i++
		case 'J', 'D', 'F':
			out = append(out, "i64")
			i++
		case 'L':
			for i < len(desc) && desc[i] != ';' {
				i++
			}
			i++
			out = append(out, "i64")
		case '[':
			for i < len(desc) && desc[i] == '[' {
				i++
			}
			if i < len(desc) && desc[i] == 'L' {
				for i < len(desc) && desc[i] != ';' {
					i++
				}
			}
			i++
			out = append(out, "i64")
		default:
			i++
		}
	}
	return out
}

func joinDescParams(desc string) []string {
	// addRowSet arguments (receiver is prepended by inst()).
	return rowsetDescParams(desc)
}
