package compile

import "fmt"

// Formatter runtime support is registered in an init function so the full
// java.util.Formatter/Formattable surface stays isolated from the large JDK
// builtin tables. Package init runs after buildIntrinsics, which is fine
// because the compiler consults these maps after package initialization.
func init() {
	formatClasses := map[string]builtinDef{
		"java/util/Formatter": {Name: "java/util/Formatter", Super: "java/lang/Object", Size: 16},
		"java/util/Formattable": {Name: "java/util/Formattable", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"formatTo", "(Ljava/util/Formatter;III)V"}}},
		"java/util/FormattableFlags": {Name: "java/util/FormattableFlags", Super: "java/lang/Object", Size: 8},

		"java/util/IllegalFormatException":                 {Name: "java/util/IllegalFormatException", Super: "java/lang/IllegalArgumentException", Size: 24},
		"java/util/IllegalFormatFlagsException":            {Name: "java/util/IllegalFormatFlagsException", Super: "java/util/IllegalFormatException", Size: 24},
		"java/util/DuplicateFormatFlagsException":          {Name: "java/util/DuplicateFormatFlagsException", Super: "java/util/IllegalFormatException", Size: 24},
		"java/util/FormatFlagsConversionMismatchException": {Name: "java/util/FormatFlagsConversionMismatchException", Super: "java/util/IllegalFormatException", Size: 24},
		"java/util/IllegalFormatConversionException":       {Name: "java/util/IllegalFormatConversionException", Super: "java/util/IllegalFormatException", Size: 24},
		"java/util/IllegalFormatWidthException":            {Name: "java/util/IllegalFormatWidthException", Super: "java/util/IllegalFormatException", Size: 24},
		"java/util/IllegalFormatPrecisionException":        {Name: "java/util/IllegalFormatPrecisionException", Super: "java/util/IllegalFormatException", Size: 24},
		"java/util/IllegalFormatCodePointException":        {Name: "java/util/IllegalFormatCodePointException", Super: "java/util/IllegalFormatException", Size: 24},
		"java/util/MissingFormatArgumentException":         {Name: "java/util/MissingFormatArgumentException", Super: "java/util/IllegalFormatException", Size: 24},
		"java/util/MissingFormatWidthException":            {Name: "java/util/MissingFormatWidthException", Super: "java/util/IllegalFormatException", Size: 24},
		"java/util/UnknownFormatConversionException":       {Name: "java/util/UnknownFormatConversionException", Super: "java/util/IllegalFormatException", Size: 24},
		"java/util/UnknownFormatFlagsException":            {Name: "java/util/UnknownFormatFlagsException", Super: "java/util/IllegalFormatException", Size: 24},
		"java/util/IllegalFormatArgumentIndexException":    {Name: "java/util/IllegalFormatArgumentIndexException", Super: "java/util/IllegalFormatException", Size: 24},
		"java/util/FormatterClosedException":               {Name: "java/util/FormatterClosedException", Super: "java/lang/IllegalStateException", Size: 24},
	}
	for name, def := range formatClasses {
		builtinDefs[name] = def
	}
	builtinIfaces["java/util/Formatter"] = []string{"java/io/Closeable", "java/io/Flushable"}
	for _, n := range []string{
		"java/util/Formatter", "java/util/Formattable", "java/util/FormattableFlags",
		"java/util/IllegalFormatException", "java/util/IllegalFormatFlagsException",
		"java/util/DuplicateFormatFlagsException", "java/util/FormatFlagsConversionMismatchException",
		"java/util/IllegalFormatConversionException", "java/util/IllegalFormatWidthException",
		"java/util/IllegalFormatPrecisionException", "java/util/IllegalFormatCodePointException",
		"java/util/MissingFormatArgumentException", "java/util/MissingFormatWidthException",
		"java/util/UnknownFormatConversionException", "java/util/UnknownFormatFlagsException",
		"java/util/IllegalFormatArgumentIndexException", "java/util/FormatterClosedException",
	} {
		found := false
		for _, c := range coreClasses {
			if c == n {
				found = true
				break
			}
		}
		if !found {
			coreClasses = append(coreClasses, n)
		}
	}
	staticKinds["java/util/FormattableFlags.LEFT_JUSTIFY"] = "lit_1"
	staticKinds["java/util/FormattableFlags.UPPERCASE"] = "lit_2"
	staticKinds["java/util/FormattableFlags.ALTERNATE"] = "lit_4"

	fmtReq := []string{
		"java/util/Formatter", "java/util/Formattable", "java/util/FormattableFlags",
		"java/lang/Appendable", "java/lang/StringBuilder", "java/lang/StringBuffer",
		"java/lang/String", "java/lang/Integer", "java/lang/Long", "java/lang/Short",
		"java/lang/Byte", "java/lang/Character", "java/lang/Float", "java/lang/Double",
		"java/lang/Boolean", "java/util/Locale", "java/text/DecimalFormatSymbols",
		"java/io/Closeable", "java/io/Flushable",
		"java/math/BigInteger", "java/math/BigDecimal",
		"java/util/Date", "java/util/Calendar", "java/util/GregorianCalendar", "java/util/TimeZone",
	}
	fmtReq = append(fmtReq, []string{
		"java/io/File", "java/io/FileWriter", "java/io/OutputStreamWriter",
		"java/io/Writer", "java/io/PrintStream", "java/io/PrintWriter",
		"java/io/IOException", "java/io/FileNotFoundException", "java/io/UnsupportedEncodingException",
		"java/nio/charset/Charset", "[Ljava/lang/Object;",
	}...)

	// Existing String.format/printf paths route through the new engine and need
	// its runtime classes and callbacks available in the compiled world.
	mergeReq := func(owner, name, desc string) bool {
		in := intrinsics[intKey(owner, name, desc)]
		if in == nil {
			return false
		}
		for _, req := range fmtReq {
			have := false
			for _, r := range in.Requires {
				if r == req {
					have = true
					break
				}
			}
			if !have {
				in.Requires = append(in.Requires, req)
			}
		}
		return true
	}
	for _, t := range []struct{ owner, name, desc string }{
		{"java/lang/String", "format", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/lang/String;"},
		{"java/lang/String", "format", "(Ljava/util/Locale;Ljava/lang/String;[Ljava/lang/Object;)Ljava/lang/String;"},
		{"java/io/PrintStream", "printf", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintStream;"},
		{"java/io/PrintStream", "format", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintStream;"},
		{"java/io/PrintStream", "printf", "(Ljava/util/Locale;Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintStream;"},
		{"java/io/PrintStream", "format", "(Ljava/util/Locale;Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintStream;"},
		{"java/io/PrintWriter", "printf", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintWriter;"},
		{"java/io/PrintWriter", "format", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintWriter;"},
		{"java/io/PrintWriter", "printf", "(Ljava/util/Locale;Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintWriter;"},
		{"java/io/PrintWriter", "format", "(Ljava/util/Locale;Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintWriter;"},
		{"java/io/Console", "format", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/Console;"},
		{"java/io/Console", "printf", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/Console;"},
	} {
		if !mergeReq(t.owner, t.name, t.desc) {
			panic(fmt.Sprintf("formatter: missing intrinsic %s.%s%s", t.owner, t.name, t.desc))
		}
	}

	addFmt := func(owner, name, desc, sym, ret string, params ...string) {
		intrinsics[intKey(owner, name, desc)] = &Intrinsic{
			Sym: sym, Ret: ret, Params: params, Instance: true, Recv: true, Requires: append([]string(nil), fmtReq...),
		}
	}
	addFmtSelf := func(owner, name, desc, sym string, params ...string) {
		intrinsics[intKey(owner, name, desc)] = &Intrinsic{
			Sym: sym, Ret: "void", Params: params, Instance: true, Recv: true, Self: true, Requires: append([]string(nil), fmtReq...),
		}
	}

	owner := "java/util/Formatter"
	addFmt(owner, "<init>", "()V", "jc_jfmt_init", "void", "i64")
	addFmt(owner, "<init>", "(Ljava/lang/Appendable;)V", "jc_jfmt_init_out", "void", "i64", "i64")
	addFmt(owner, "<init>", "(Ljava/util/Locale;)V", "jc_jfmt_init_locale", "void", "i64", "i64")
	addFmt(owner, "<init>", "(Ljava/lang/Appendable;Ljava/util/Locale;)V", "jc_jfmt_init_out_locale", "void", "i64", "i64", "i64")
	addFmt(owner, "<init>", "(Ljava/lang/String;)V", "jc_jfmt_init_file", "void", "i64", "i64")
	addFmt(owner, "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_jfmt_init_file_name", "void", "i64", "i64", "i64")
	addFmt(owner, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/util/Locale;)V", "jc_jfmt_init_file_name_locale", "void", "i64", "i64", "i64", "i64")
	addFmt(owner, "<init>", "(Ljava/lang/String;Ljava/nio/charset/Charset;Ljava/util/Locale;)V", "jc_jfmt_init_file_cs_locale", "void", "i64", "i64", "i64", "i64")
	addFmt(owner, "<init>", "(Ljava/io/File;)V", "jc_jfmt_init_file_obj", "void", "i64", "i64")
	addFmt(owner, "<init>", "(Ljava/io/File;Ljava/lang/String;)V", "jc_jfmt_init_file_obj_name", "void", "i64", "i64", "i64")
	addFmt(owner, "<init>", "(Ljava/io/File;Ljava/lang/String;Ljava/util/Locale;)V", "jc_jfmt_init_file_obj_name_locale", "void", "i64", "i64", "i64", "i64")
	addFmt(owner, "<init>", "(Ljava/io/File;Ljava/nio/charset/Charset;Ljava/util/Locale;)V", "jc_jfmt_init_file_obj_cs_locale", "void", "i64", "i64", "i64", "i64")
	addFmt(owner, "<init>", "(Ljava/io/PrintStream;)V", "jc_jfmt_init_out", "void", "i64", "i64")
	addFmt(owner, "<init>", "(Ljava/io/OutputStream;)V", "jc_jfmt_init_stream", "void", "i64", "i64")
	addFmt(owner, "<init>", "(Ljava/io/OutputStream;Ljava/lang/String;)V", "jc_jfmt_init_stream_name", "void", "i64", "i64", "i64")
	addFmt(owner, "<init>", "(Ljava/io/OutputStream;Ljava/lang/String;Ljava/util/Locale;)V", "jc_jfmt_init_stream_name_locale", "void", "i64", "i64", "i64", "i64")
	addFmt(owner, "<init>", "(Ljava/io/OutputStream;Ljava/nio/charset/Charset;Ljava/util/Locale;)V", "jc_jfmt_init_stream_cs_locale", "void", "i64", "i64", "i64", "i64")
	addFmt(owner, "locale", "()Ljava/util/Locale;", "jc_jfmt_locale", "i64", "i64")
	addFmt(owner, "out", "()Ljava/lang/Appendable;", "jc_jfmt_out", "i64", "i64")
	addFmt(owner, "toString", "()Ljava/lang/String;", "jc_jfmt_toString", "i64", "i64")
	addFmt(owner, "flush", "()V", "jc_jfmt_flush", "void", "i64")
	addFmt(owner, "close", "()V", "jc_jfmt_close", "void", "i64")
	addFmt(owner, "ioException", "()Ljava/io/IOException;", "jc_jfmt_ioException", "i64", "i64")
	addFmtSelf(owner, "format", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/util/Formatter;", "jc_jfmt_format", "i64", "i64", "i64")
	addFmtSelf(owner, "format", "(Ljava/util/Locale;Ljava/lang/String;[Ljava/lang/Object;)Ljava/util/Formatter;", "jc_jfmt_format_locale", "i64", "i64", "i64", "i64")

}
