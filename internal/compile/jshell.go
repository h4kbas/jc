package compile

import "strconv"

// jdk.jshell API surface. Native implementation lives in runtime/jc_jshell.c
// and evaluates snippets through the host JDK toolchain.

var jshellReq = []string{
	"java/lang/Object", "java/lang/Class", "java/lang/String", "java/lang/Enum",
	"java/lang/Boolean", "java/lang/Integer", "java/lang/Throwable", "java/lang/Exception",
	"java/lang/IllegalStateException", "java/lang/IllegalArgumentException",
	"java/lang/NullPointerException", "java/io/InputStream", "java/io/PrintStream",
	"java/io/PrintWriter", "java/io/Reader", "java/util/List", "java/util/ArrayList",
	"java/util/Collection", "java/util/Locale", "java/util/stream/Stream",
	"java/util/function/Consumer", "java/util/function/Supplier",
	"java/util/function/BiFunction", "java/util/function/Function",
	"java/io/Closeable", "java/lang/AutoCloseable",
	"jdk/jshell/JShell", "jdk/jshell/JShell$Builder", "jdk/jshell/JShell$Subscription",
	"jdk/jshell/Snippet", "jdk/jshell/DeclarationSnippet", "jdk/jshell/PersistentSnippet",
	"jdk/jshell/VarSnippet", "jdk/jshell/MethodSnippet", "jdk/jshell/TypeDeclSnippet",
	"jdk/jshell/ImportSnippet", "jdk/jshell/ExpressionSnippet", "jdk/jshell/StatementSnippet",
	"jdk/jshell/ErroneousSnippet", "jdk/jshell/SnippetEvent", "jdk/jshell/Snippet$Status",
	"jdk/jshell/Snippet$Kind", "jdk/jshell/Snippet$SubKind", "jdk/jshell/SourceCodeAnalysis",
	"jdk/jshell/SourceCodeAnalysis$Completeness", "jdk/jshell/SourceCodeAnalysis$CompletionInfo",
	"jdk/jshell/SourceCodeAnalysis$Suggestion", "jdk/jshell/SourceCodeAnalysis$Documentation",
	"jdk/jshell/SourceCodeAnalysis$SnippetWrapper", "jdk/jshell/SourceCodeAnalysis$QualifiedNames",
	"jc/JshCompletionInfo", "jdk/jshell/JShellException", "jdk/jshell/Diag",
	"jdk/jshell/JShellConsole", "jdk/jshell/spi/ExecutionControlProvider",
	"[Ljava/lang/String;", "[Ljdk/jshell/Snippet;", "[Ljdk/jshell/Snippet$Status;",
	"[Ljdk/jshell/VarSnippet;", "[Ljdk/jshell/MethodSnippet;",
	"[Ljdk/jshell/TypeDeclSnippet;", "[Ljdk/jshell/ImportSnippet;",
	"[Ljdk/jshell/SourceCodeAnalysis$Completeness;",
}

func init() {
	for name, def := range map[string]builtinDef{
		"jdk/jshell/JShell": {
			Name: "jdk/jshell/JShell", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "(Ljdk/jshell/JShell$Builder;)V"},
				{"create", "()Ljdk/jshell/JShell;"},
				{"builder", "()Ljdk/jshell/JShell$Builder;"},
				{"sourceCodeAnalysis", "()Ljdk/jshell/SourceCodeAnalysis;"},
				{"eval", "(Ljava/lang/String;)Ljava/util/List;"},
				{"drop", "(Ljdk/jshell/Snippet;)Ljava/util/List;"},
				{"addToClasspath", "(Ljava/lang/String;)V"},
				{"stop", "()V"}, {"close", "()V"},
				{"snippets", "()Ljava/util/stream/Stream;"},
				{"variables", "()Ljava/util/stream/Stream;"},
				{"methods", "()Ljava/util/stream/Stream;"},
				{"types", "()Ljava/util/stream/Stream;"},
				{"imports", "()Ljava/util/stream/Stream;"},
				{"status", "(Ljdk/jshell/Snippet;)Ljdk/jshell/Snippet$Status;"},
				{"diagnostics", "(Ljdk/jshell/Snippet;)Ljava/util/stream/Stream;"},
				{"unresolvedDependencies", "(Ljdk/jshell/DeclarationSnippet;)Ljava/util/stream/Stream;"},
				{"varValue", "(Ljdk/jshell/VarSnippet;)Ljava/lang/String;"},
				{"onSnippetEvent", "(Ljava/util/function/Consumer;)Ljdk/jshell/JShell$Subscription;"},
				{"onShutdown", "(Ljava/util/function/Consumer;)Ljdk/jshell/JShell$Subscription;"},
				{"unsubscribe", "(Ljdk/jshell/JShell$Subscription;)V"},
				{"messageFormat", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/lang/String;"},
			},
		},
		"jdk/jshell/JShell$Builder": {
			Name: "jdk/jshell/JShell$Builder", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "()V"},
				{"in", "(Ljava/io/InputStream;)Ljdk/jshell/JShell$Builder;"},
				{"out", "(Ljava/io/PrintStream;)Ljdk/jshell/JShell$Builder;"},
				{"err", "(Ljava/io/PrintStream;)Ljdk/jshell/JShell$Builder;"},
				{"console", "(Ljdk/jshell/JShellConsole;)Ljdk/jshell/JShell$Builder;"},
				{"tempVariableNameGenerator", "(Ljava/util/function/Supplier;)Ljdk/jshell/JShell$Builder;"},
				{"idGenerator", "(Ljava/util/function/BiFunction;)Ljdk/jshell/JShell$Builder;"},
				{"remoteVMOptions", "([Ljava/lang/String;)Ljdk/jshell/JShell$Builder;"},
				{"compilerOptions", "([Ljava/lang/String;)Ljdk/jshell/JShell$Builder;"},
				{"executionEngine", "(Ljava/lang/String;)Ljdk/jshell/JShell$Builder;"},
				{"executionEngine", "(Ljdk/jshell/spi/ExecutionControlProvider;Ljava/util/Map;)Ljdk/jshell/JShell$Builder;"},
				{"fileManager", "(Ljava/util/function/Function;)Ljdk/jshell/JShell$Builder;"},
				{"build", "()Ljdk/jshell/JShell;"},
			},
		},
		"jdk/jshell/JShell$Subscription": {
			Name: "jdk/jshell/JShell$Subscription", Super: "java/lang/Object", Size: 16,
		},
		"jdk/jshell/Snippet": {
			Name: "jdk/jshell/Snippet", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"id", "()Ljava/lang/String;"}, {"kind", "()Ljdk/jshell/Snippet$Kind;"},
				{"subKind", "()Ljdk/jshell/Snippet$SubKind;"}, {"source", "()Ljava/lang/String;"},
				{"toString", "()Ljava/lang/String;"},
			},
		},
		"jdk/jshell/DeclarationSnippet": {
			Name: "jdk/jshell/DeclarationSnippet", Super: "jdk/jshell/PersistentSnippet", Size: 16,
		},
		"jdk/jshell/PersistentSnippet": {
			Name: "jdk/jshell/PersistentSnippet", Super: "jdk/jshell/Snippet", Size: 16,
			Methods: [][2]string{{"name", "()Ljava/lang/String;"}},
		},
		"jdk/jshell/VarSnippet": {
			Name: "jdk/jshell/VarSnippet", Super: "jdk/jshell/DeclarationSnippet", Size: 16,
			Methods: [][2]string{{"typeName", "()Ljava/lang/String;"}, {"name", "()Ljava/lang/String;"}},
		},
		"jdk/jshell/MethodSnippet": {
			Name: "jdk/jshell/MethodSnippet", Super: "jdk/jshell/DeclarationSnippet", Size: 16,
			Methods: [][2]string{{"parameterTypes", "()Ljava/lang/String;"}, {"signature", "()Ljava/lang/String;"}, {"name", "()Ljava/lang/String;"}},
		},
		"jdk/jshell/TypeDeclSnippet": {
			Name: "jdk/jshell/TypeDeclSnippet", Super: "jdk/jshell/DeclarationSnippet", Size: 16,
			Methods: [][2]string{{"name", "()Ljava/lang/String;"}},
		},
		"jdk/jshell/ImportSnippet": {
			Name: "jdk/jshell/ImportSnippet", Super: "jdk/jshell/PersistentSnippet", Size: 16,
			Methods: [][2]string{{"name", "()Ljava/lang/String;"}, {"fullname", "()Ljava/lang/String;"}, {"isStatic", "()Z"}},
		},
		"jdk/jshell/ExpressionSnippet": {
			Name: "jdk/jshell/ExpressionSnippet", Super: "jdk/jshell/Snippet", Size: 16,
			Methods: [][2]string{{"name", "()Ljava/lang/String;"}, {"typeName", "()Ljava/lang/String;"}},
		},
		"jdk/jshell/StatementSnippet": {
			Name: "jdk/jshell/StatementSnippet", Super: "jdk/jshell/Snippet", Size: 16,
		},
		"jdk/jshell/ErroneousSnippet": {
			Name: "jdk/jshell/ErroneousSnippet", Super: "jdk/jshell/Snippet", Size: 16,
			Methods: [][2]string{{"probableKind", "()Ljdk/jshell/Snippet$Kind;"}},
		},
		"jdk/jshell/SnippetEvent": {
			Name: "jdk/jshell/SnippetEvent", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"snippet", "()Ljdk/jshell/Snippet;"}, {"previousStatus", "()Ljdk/jshell/Snippet$Status;"},
				{"status", "()Ljdk/jshell/Snippet$Status;"}, {"isSignatureChange", "()Z"},
				{"causeSnippet", "()Ljdk/jshell/Snippet;"}, {"exception", "()Ljdk/jshell/JShellException;"},
				{"value", "()Ljava/lang/String;"}, {"toString", "()Ljava/lang/String;"},
			},
		},
		"jdk/jshell/Snippet$Status": {
			Name: "jdk/jshell/Snippet$Status", Super: "java/lang/Enum", Size: 24,
			Methods: [][2]string{
				{"values", "()[Ljdk/jshell/Snippet$Status;"},
				{"valueOf", "(Ljava/lang/String;)Ljdk/jshell/Snippet$Status;"},
				{"isActive", "()Z"}, {"isDefined", "()Z"},
				{"name", "()Ljava/lang/String;"}, {"toString", "()Ljava/lang/String;"}, {"ordinal", "()I"},
			},
		},
		"jdk/jshell/Snippet$Kind": {
			Name: "jdk/jshell/Snippet$Kind", Super: "java/lang/Enum", Size: 24,
			Methods: [][2]string{
				{"values", "()[Ljdk/jshell/Snippet$Kind;"},
				{"valueOf", "(Ljava/lang/String;)Ljdk/jshell/Snippet$Kind;"},
				{"isPersistent", "()Z"},
				{"name", "()Ljava/lang/String;"}, {"toString", "()Ljava/lang/String;"}, {"ordinal", "()I"},
			},
		},
		"jdk/jshell/Snippet$SubKind": {
			Name: "jdk/jshell/Snippet$SubKind", Super: "java/lang/Enum", Size: 24,
			Methods: [][2]string{
				{"values", "()[Ljdk/jshell/Snippet$SubKind;"},
				{"valueOf", "(Ljava/lang/String;)Ljdk/jshell/Snippet$SubKind;"},
				{"isExecutable", "()Z"}, {"hasValue", "()Z"},
				{"kind", "()Ljdk/jshell/Snippet$Kind;"},
				{"name", "()Ljava/lang/String;"}, {"toString", "()Ljava/lang/String;"}, {"ordinal", "()I"},
			},
		},
		"jdk/jshell/SourceCodeAnalysis": {
			Name: "jdk/jshell/SourceCodeAnalysis", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"analyzeCompletion", "(Ljava/lang/String;)Ljdk/jshell/SourceCodeAnalysis$CompletionInfo;"},
				{"completionSuggestions", "(Ljava/lang/String;I[I)Ljava/util/List;"},
				{"documentation", "(Ljava/lang/String;IZ)Ljava/util/List;"},
				{"analyzeType", "(Ljava/lang/String;I)Ljava/lang/String;"},
				{"listQualifiedNames", "(Ljava/lang/String;I)Ljdk/jshell/SourceCodeAnalysis$QualifiedNames;"},
				{"wrapper", "(Ljdk/jshell/Snippet;)Ljdk/jshell/SourceCodeAnalysis$SnippetWrapper;"},
				{"wrappers", "(Ljava/lang/String;)Ljava/util/List;"},
				{"sourceToSnippets", "(Ljava/lang/String;)Ljava/util/List;"},
				{"dependents", "(Ljdk/jshell/Snippet;)Ljava/util/Collection;"},
				{"highlights", "(Ljava/lang/String;)Ljava/util/List;"},
			},
		},
		"jdk/jshell/SourceCodeAnalysis$Completeness": {
			Name: "jdk/jshell/SourceCodeAnalysis$Completeness", Super: "java/lang/Enum", Size: 24,
			Methods: [][2]string{
				{"values", "()[Ljdk/jshell/SourceCodeAnalysis$Completeness;"},
				{"valueOf", "(Ljava/lang/String;)Ljdk/jshell/SourceCodeAnalysis$Completeness;"},
				{"isComplete", "()Z"},
				{"name", "()Ljava/lang/String;"}, {"toString", "()Ljava/lang/String;"}, {"ordinal", "()I"},
			},
		},
		"jdk/jshell/SourceCodeAnalysis$CompletionInfo": {
			Name: "jdk/jshell/SourceCodeAnalysis$CompletionInfo", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"completeness", "()Ljdk/jshell/SourceCodeAnalysis$Completeness;"},
				{"remaining", "()Ljava/lang/String;"}, {"source", "()Ljava/lang/String;"},
			},
		},
		"jdk/jshell/SourceCodeAnalysis$Suggestion": {
			Name: "jdk/jshell/SourceCodeAnalysis$Suggestion", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"continuation", "()Ljava/lang/String;"}, {"matchesType", "()Z"}},
		},
		"jdk/jshell/SourceCodeAnalysis$Documentation": {
			Name: "jdk/jshell/SourceCodeAnalysis$Documentation", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"signature", "()Ljava/lang/String;"}, {"javadoc", "()Ljava/lang/String;"}},
		},
		"jdk/jshell/SourceCodeAnalysis$SnippetWrapper": {
			Name: "jdk/jshell/SourceCodeAnalysis$SnippetWrapper", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"source", "()Ljava/lang/String;"}, {"wrapped", "()Ljava/lang/String;"},
				{"fullClassName", "()Ljava/lang/String;"}, {"kind", "()Ljdk/jshell/Snippet$Kind;"},
				{"sourceToWrappedPosition", "(I)I"}, {"wrappedToSourcePosition", "(I)I"},
			},
		},
		"jdk/jshell/SourceCodeAnalysis$QualifiedNames": {
			Name: "jdk/jshell/SourceCodeAnalysis$QualifiedNames", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"getNames", "()Ljava/util/List;"}, {"getSimpleNameLength", "()I"},
				{"isUpToDate", "()Z"}, {"isResolvable", "()Z"},
			},
		},
		"jc/JshCompletionInfo": {
			Name: "jc/JshCompletionInfo", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"completeness", "()Ljdk/jshell/SourceCodeAnalysis$Completeness;"},
				{"remaining", "()Ljava/lang/String;"}, {"source", "()Ljava/lang/String;"},
			},
		},
		"jdk/jshell/JShellException": {
			Name: "jdk/jshell/JShellException", Super: "java/lang/Exception", Size: 48,
			Fields:  map[string]int{},
			Methods: [][2]string{{"<init>", "(Ljava/lang/String;)V"}, {"<init>", "(Ljava/lang/String;Ljava/lang/Throwable;)V"}},
		},
		"jdk/jshell/Diag": {
			Name: "jdk/jshell/Diag", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"isError", "()Z"}, {"getPosition", "()J"}, {"getStartPosition", "()J"},
				{"getEndPosition", "()J"}, {"getCode", "()Ljava/lang/String;"},
				{"getMessage", "(Ljava/util/Locale;)Ljava/lang/String;"},
			},
		},
		"jdk/jshell/JShellConsole": {
			Name: "jdk/jshell/JShellConsole", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"writer", "()Ljava/io/PrintWriter;"}, {"reader", "()Ljava/io/Reader;"},
				{"readLine", "(Ljava/lang/String;)Ljava/lang/String;"},
				{"readPassword", "(Ljava/lang/String;)[C"}, {"flush", "()V"},
			},
		},
		"jdk/jshell/spi/ExecutionControlProvider": {
			Name: "jdk/jshell/spi/ExecutionControlProvider", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"name", "()Ljava/lang/String;"}},
		},
	} {
		builtinDefs[name] = def
	}
	builtinIfaces["jdk/jshell/TypeDeclSnippet"] = []string{"jdk/jshell/DeclarationSnippet", "jdk/jshell/PersistentSnippet"}
	builtinIfaces["jdk/jshell/VarSnippet"] = []string{"jdk/jshell/DeclarationSnippet", "jdk/jshell/PersistentSnippet"}
	builtinIfaces["jdk/jshell/MethodSnippet"] = []string{"jdk/jshell/DeclarationSnippet", "jdk/jshell/PersistentSnippet"}
	builtinIfaces["jdk/jshell/DeclarationSnippet"] = []string{"jdk/jshell/PersistentSnippet"}
	builtinIfaces["jdk/jshell/PersistentSnippet"] = []string{"jdk/jshell/Snippet"}
	builtinIfaces["jdk/jshell/ImportSnippet"] = []string{"jdk/jshell/PersistentSnippet", "jdk/jshell/Snippet"}
	builtinIfaces["jdk/jshell/ExpressionSnippet"] = []string{"jdk/jshell/Snippet"}
	builtinIfaces["jdk/jshell/StatementSnippet"] = []string{"jdk/jshell/Snippet"}
	builtinIfaces["jdk/jshell/ErroneousSnippet"] = []string{"jdk/jshell/Snippet"}
	builtinIfaces["jdk/jshell/JShell"] = []string{"java/lang/AutoCloseable"}
	builtinIfaces["jc/JshCompletionInfo"] = []string{"jdk/jshell/SourceCodeAnalysis$CompletionInfo"}

	// Enum static constants.
	statuses := []string{"VALID", "RECOVERABLE_DEFINED", "RECOVERABLE_NOT_DEFINED", "DROPPED", "OVERWRITTEN", "REJECTED", "NONEXISTENT"}
	for i, n := range statuses {
		staticKinds["jdk/jshell/Snippet$Status."+n] = "jsh_enum_0_" + strconv.Itoa(i)
	}
	kinds := []string{"IMPORT", "TYPE_DECL", "METHOD", "VAR", "EXPRESSION", "STATEMENT", "ERRONEOUS"}
	for i, n := range kinds {
		staticKinds["jdk/jshell/Snippet$Kind."+n] = "jsh_enum_1_" + strconv.Itoa(i)
	}
	subkinds := []string{"SINGLE_TYPE_IMPORT_SUBKIND", "TYPE_IMPORT_ON_DEMAND_SUBKIND",
		"SINGLE_STATIC_IMPORT_SUBKIND", "STATIC_IMPORT_ON_DEMAND_SUBKIND", "CLASS_SUBKIND",
		"INTERFACE_SUBKIND", "ENUM_SUBKIND", "RECORD_SUBKIND", "ANNOTATION_TYPE_SUBKIND",
		"METHOD_SUBKIND", "VAR_DECLARATION_SUBKIND", "VAR_DECLARATION_WITH_INITIALIZER_SUBKIND",
		"TEMP_VAR_EXPRESSION_SUBKIND", "VAR_VALUE_SUBKIND", "ASSIGNMENT_SUBKIND",
		"OTHER_EXPRESSION_SUBKIND", "STATEMENT_SUBKIND", "UNKNOWN_SUBKIND"}
	for i, n := range subkinds {
		staticKinds["jdk/jshell/Snippet$SubKind."+n] = "jsh_enum_2_" + strconv.Itoa(i)
	}
	comps := []string{"COMPLETE", "COMPLETE_WITH_SEMI", "DEFINITELY_INCOMPLETE", "CONSIDERED_INCOMPLETE", "EMPTY", "UNKNOWN"}
	for i, n := range comps {
		staticKinds["jdk/jshell/SourceCodeAnalysis$Completeness."+n] = "jsh_enum_3_" + strconv.Itoa(i)
	}

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if len(in.Requires) == 0 {
			in.Requires = jshellReq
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

	// JShell
	js := "jdk/jshell/JShell"
	inst(js, "sourceCodeAnalysis", "()Ljdk/jshell/SourceCodeAnalysis;", "jc_jsh_sourceAnalysis", "i64")
	inst(js, "eval", "(Ljava/lang/String;)Ljava/util/List;", "jc_jsh_eval", "i64", "i64")
	inst(js, "drop", "(Ljdk/jshell/Snippet;)Ljava/util/List;", "jc_jsh_drop", "i64", "i64")
	inst(js, "addToClasspath", "(Ljava/lang/String;)V", "jc_jsh_addToClasspath", "void", "i64")
	inst(js, "stop", "()V", "jc_jsh_stop", "void")
	inst(js, "close", "()V", "jc_jsh_close", "void")
	inst(js, "snippets", "()Ljava/util/stream/Stream;", "jc_jsh_snippets_all", "i64")
	inst(js, "variables", "()Ljava/util/stream/Stream;", "jc_jsh_snippets_var", "i64")
	inst(js, "methods", "()Ljava/util/stream/Stream;", "jc_jsh_snippets_method", "i64")
	inst(js, "types", "()Ljava/util/stream/Stream;", "jc_jsh_snippets_type", "i64")
	inst(js, "imports", "()Ljava/util/stream/Stream;", "jc_jsh_snippets_import", "i64")
	inst(js, "status", "(Ljdk/jshell/Snippet;)Ljdk/jshell/Snippet$Status;", "jc_jsh_snippet_status", "i64", "i64")
	inst(js, "diagnostics", "(Ljdk/jshell/Snippet;)Ljava/util/stream/Stream;", "jc_jsh_diagnostics", "i64", "i64")
	inst(js, "unresolvedDependencies", "(Ljdk/jshell/DeclarationSnippet;)Ljava/util/stream/Stream;", "jc_jsh_emptyStream", "i64")
	inst(js, "varValue", "(Ljdk/jshell/VarSnippet;)Ljava/lang/String;", "jc_jsh_varValue", "i64", "i64")
	inst(js, "onSnippetEvent", "(Ljava/util/function/Consumer;)Ljdk/jshell/JShell$Subscription;", "jc_jsh_subscription", "i64", "i64")
	inst(js, "onShutdown", "(Ljava/util/function/Consumer;)Ljdk/jshell/JShell$Subscription;", "jc_jsh_subscription", "i64", "i64")
	inst(js, "unsubscribe", "(Ljdk/jshell/JShell$Subscription;)V", "jc_jsh_noop2", "void", "i64")
	inst(js, "messageFormat", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/lang/String;", "jc_jsh_messageFormat", "i64", "i64")
	stat(js, "create", "()Ljdk/jshell/JShell;", "jc_jsh_create", "i64")
	stat(js, "builder", "()Ljdk/jshell/JShell$Builder;", "jc_jsh_builder", "i64")

	// Builder
	b := "jdk/jshell/JShell$Builder"
	inst(b, "<init>", "()V", "jc_jsh_builder_init", "void")
	inst(b, "in", "(Ljava/io/InputStream;)Ljdk/jshell/JShell$Builder;", "jc_jsh_builder_in", "i64", "i64")
	inst(b, "out", "(Ljava/io/PrintStream;)Ljdk/jshell/JShell$Builder;", "jc_jsh_builder_out", "i64", "i64")
	inst(b, "err", "(Ljava/io/PrintStream;)Ljdk/jshell/JShell$Builder;", "jc_jsh_builder_err", "i64", "i64")
	for _, m := range [][3]string{
		{"console", "(Ljdk/jshell/JShellConsole;)Ljdk/jshell/JShell$Builder;"},
		{"tempVariableNameGenerator", "(Ljava/util/function/Supplier;)Ljdk/jshell/JShell$Builder;"},
		{"idGenerator", "(Ljava/util/function/BiFunction;)Ljdk/jshell/JShell$Builder;"},
		{"remoteVMOptions", "([Ljava/lang/String;)Ljdk/jshell/JShell$Builder;"},
		{"compilerOptions", "([Ljava/lang/String;)Ljdk/jshell/JShell$Builder;"},
		{"executionEngine", "(Ljava/lang/String;)Ljdk/jshell/JShell$Builder;"},
		{"fileManager", "(Ljava/util/function/Function;)Ljdk/jshell/JShell$Builder;"},
	} {
		inst(b, m[0], m[1], "jc_jsh_builder_self", "i64", "i64")
	}
	inst(b, "executionEngine", "(Ljdk/jshell/spi/ExecutionControlProvider;Ljava/util/Map;)Ljdk/jshell/JShell$Builder;", "jc_jsh_builder_self2", "i64", "i64", "i64")
	inst(b, "build", "()Ljdk/jshell/JShell;", "jc_jsh_builder_build", "i64")
	inst("jdk/jshell/JShell", "<init>", "(Ljdk/jshell/JShell$Builder;)V", "jc_jsh_init_from_builder", "void", "i64")

	// Snippet hierarchy
	sn := "jdk/jshell/Snippet"
	inst(sn, "id", "()Ljava/lang/String;", "jc_jsh_sn_id", "i64")
	inst(sn, "kind", "()Ljdk/jshell/Snippet$Kind;", "jc_jsh_sn_kind", "i64")
	inst(sn, "subKind", "()Ljdk/jshell/Snippet$SubKind;", "jc_jsh_sn_subkind", "i64")
	inst(sn, "source", "()Ljava/lang/String;", "jc_jsh_sn_source", "i64")
	inst(sn, "toString", "()Ljava/lang/String;", "jc_jsh_sn_toString", "i64")
	inst("jdk/jshell/PersistentSnippet", "name", "()Ljava/lang/String;", "jc_jsh_sn_name", "i64")
	inst("jdk/jshell/VarSnippet", "name", "()Ljava/lang/String;", "jc_jsh_sn_name", "i64")
	inst("jdk/jshell/VarSnippet", "typeName", "()Ljava/lang/String;", "jc_jsh_sn_typeName", "i64")
	inst("jdk/jshell/MethodSnippet", "name", "()Ljava/lang/String;", "jc_jsh_sn_name", "i64")
	inst("jdk/jshell/MethodSnippet", "parameterTypes", "()Ljava/lang/String;", "jc_jsh_sn_typeName", "i64")
	inst("jdk/jshell/MethodSnippet", "signature", "()Ljava/lang/String;", "jc_jsh_sn_signature", "i64")
	inst("jdk/jshell/TypeDeclSnippet", "name", "()Ljava/lang/String;", "jc_jsh_sn_name", "i64")
	inst("jdk/jshell/ImportSnippet", "name", "()Ljava/lang/String;", "jc_jsh_sn_name", "i64")
	inst("jdk/jshell/ImportSnippet", "fullname", "()Ljava/lang/String;", "jc_jsh_sn_source", "i64")
	inst("jdk/jshell/ImportSnippet", "isStatic", "()Z", "jc_jsh_sn_isStatic", "i32")
	inst("jdk/jshell/ExpressionSnippet", "name", "()Ljava/lang/String;", "jc_jsh_sn_name", "i64")
	inst("jdk/jshell/ExpressionSnippet", "typeName", "()Ljava/lang/String;", "jc_jsh_sn_typeName", "i64")
	inst("jdk/jshell/ErroneousSnippet", "probableKind", "()Ljdk/jshell/Snippet$Kind;", "jc_jsh_sn_kind", "i64")

	// SnippetEvent
	se := "jdk/jshell/SnippetEvent"
	inst(se, "snippet", "()Ljdk/jshell/Snippet;", "jc_jsh_ev_snippet", "i64")
	inst(se, "previousStatus", "()Ljdk/jshell/Snippet$Status;", "jc_jsh_ev_prev", "i64")
	inst(se, "status", "()Ljdk/jshell/Snippet$Status;", "jc_jsh_ev_status", "i64")
	inst(se, "isSignatureChange", "()Z", "jc_jsh_ev_sig", "i32")
	inst(se, "causeSnippet", "()Ljdk/jshell/Snippet;", "jc_jsh_ev_cause", "i64")
	inst(se, "exception", "()Ljdk/jshell/JShellException;", "jc_jsh_ev_exc", "i64")
	inst(se, "value", "()Ljava/lang/String;", "jc_jsh_ev_value", "i64")
	inst(se, "toString", "()Ljava/lang/String;", "jc_jsh_ev_toString", "i64")

	// Enums
	status := "jdk/jshell/Snippet$Status"
	stat(status, "values", "()[Ljdk/jshell/Snippet$Status;", "jc_jsh_enum_values_0", "i64")
	stat(status, "valueOf", "(Ljava/lang/String;)Ljdk/jshell/Snippet$Status;", "jc_jsh_enum_valueOf_0", "i64", "i64")
	inst(status, "isActive", "()Z", "jc_jsh_enum_statusActive", "i32")
	inst(status, "isDefined", "()Z", "jc_jsh_enum_statusDefined", "i32")
	inst(status, "name", "()Ljava/lang/String;", "jc_enum_name", "i64")
	inst(status, "toString", "()Ljava/lang/String;", "jc_enum_name", "i64")
	inst(status, "ordinal", "()I", "jc_enum_ordinal", "i32")
	kind := "jdk/jshell/Snippet$Kind"
	stat(kind, "values", "()[Ljdk/jshell/Snippet$Kind;", "jc_jsh_enum_values_1", "i64")
	stat(kind, "valueOf", "(Ljava/lang/String;)Ljdk/jshell/Snippet$Kind;", "jc_jsh_enum_valueOf_1", "i64", "i64")
	inst(kind, "isPersistent", "()Z", "jc_jsh_enum_kindPersistent", "i32")
	inst(kind, "name", "()Ljava/lang/String;", "jc_enum_name", "i64")
	inst(kind, "toString", "()Ljava/lang/String;", "jc_enum_name", "i64")
	inst(kind, "ordinal", "()I", "jc_enum_ordinal", "i32")
	subkind := "jdk/jshell/Snippet$SubKind"
	stat(subkind, "values", "()[Ljdk/jshell/Snippet$SubKind;", "jc_jsh_enum_values_2", "i64")
	stat(subkind, "valueOf", "(Ljava/lang/String;)Ljdk/jshell/Snippet$SubKind;", "jc_jsh_enum_valueOf_2", "i64", "i64")
	inst(subkind, "isExecutable", "()Z", "jc_jsh_enum_subExec", "i32")
	inst(subkind, "hasValue", "()Z", "jc_jsh_enum_subValue", "i32")
	inst(subkind, "kind", "()Ljdk/jshell/Snippet$Kind;", "jc_jsh_enum_subKind", "i64")
	inst(subkind, "name", "()Ljava/lang/String;", "jc_enum_name", "i64")
	inst(subkind, "toString", "()Ljava/lang/String;", "jc_enum_name", "i64")
	inst(subkind, "ordinal", "()I", "jc_enum_ordinal", "i32")
	comp := "jdk/jshell/SourceCodeAnalysis$Completeness"
	stat(comp, "values", "()[Ljdk/jshell/SourceCodeAnalysis$Completeness;", "jc_jsh_enum_values_3", "i64")
	stat(comp, "valueOf", "(Ljava/lang/String;)Ljdk/jshell/SourceCodeAnalysis$Completeness;", "jc_jsh_enum_valueOf_3", "i64", "i64")
	inst(comp, "isComplete", "()Z", "jc_jsh_enum_compComplete", "i32")
	inst(comp, "name", "()Ljava/lang/String;", "jc_enum_name", "i64")
	inst(comp, "toString", "()Ljava/lang/String;", "jc_enum_name", "i64")
	inst(comp, "ordinal", "()I", "jc_enum_ordinal", "i32")

	// source analysis
	sa := "jdk/jshell/SourceCodeAnalysis"
	inst(sa, "analyzeCompletion", "(Ljava/lang/String;)Ljdk/jshell/SourceCodeAnalysis$CompletionInfo;", "jc_jsh_sa_analyzeCompletion", "i64", "i64")
	inst(sa, "completionSuggestions", "(Ljava/lang/String;I[I)Ljava/util/List;", "jc_jsh_emptyList4a", "i64", "i64", "i32", "i64")
	inst(sa, "documentation", "(Ljava/lang/String;IZ)Ljava/util/List;", "jc_jsh_emptyList4b", "i64", "i64", "i32", "i32")
	inst(sa, "analyzeType", "(Ljava/lang/String;I)Ljava/lang/String;", "jc_jsh_nullString", "i64", "i64", "i32")
	inst(sa, "listQualifiedNames", "(Ljava/lang/String;I)Ljdk/jshell/SourceCodeAnalysis$QualifiedNames;", "jc_jsh_sa_qualNames", "i64", "i64", "i32")
	inst(sa, "wrapper", "(Ljdk/jshell/Snippet;)Ljdk/jshell/SourceCodeAnalysis$SnippetWrapper;", "jc_jsh_null2", "i64", "i64")
	inst(sa, "wrappers", "(Ljava/lang/String;)Ljava/util/List;", "jc_jsh_emptyList2", "i64", "i64")
	inst(sa, "sourceToSnippets", "(Ljava/lang/String;)Ljava/util/List;", "jc_jsh_emptyList2", "i64", "i64")
	inst(sa, "dependents", "(Ljdk/jshell/Snippet;)Ljava/util/Collection;", "jc_jsh_emptyList2", "i64", "i64")
	inst(sa, "highlights", "(Ljava/lang/String;)Ljava/util/List;", "jc_jsh_emptyList2", "i64", "i64")
	ci := "jc/JshCompletionInfo"
	inst(ci, "completeness", "()Ljdk/jshell/SourceCodeAnalysis$Completeness;", "jc_jsh_ci_completeness", "i64")
	inst(ci, "remaining", "()Ljava/lang/String;", "jc_jsh_ci_remaining", "i64")
	inst(ci, "source", "()Ljava/lang/String;", "jc_jsh_ci_source", "i64")
	qn := "jdk/jshell/SourceCodeAnalysis$QualifiedNames"
	inst(qn, "getNames", "()Ljava/util/List;", "jc_jsh_emptyList1", "i64")
	inst(qn, "getSimpleNameLength", "()I", "jc_jsh_zero", "i32")
	inst(qn, "isUpToDate", "()Z", "jc_jsh_true", "i32")
	inst(qn, "isResolvable", "()Z", "jc_jsh_false", "i32")

	// exceptions/diag/console
	ex := "jdk/jshell/JShellException"
	add(ex, "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_throwable_init", Ret: "void", Params: []string{"i64"}, Instance: true})
	add(ex, "<init>", "(Ljava/lang/String;Ljava/lang/Throwable;)V", &Intrinsic{Sym: "jc_throwable_init_cause", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	inst(ex, "<init>", "(Ljava/lang/String;)V", "jc_throwable_init", "void", "i64")
	inst(ex, "<init>", "(Ljava/lang/String;Ljava/lang/Throwable;)V", "jc_throwable_init_cause", "void", "i64", "i64")
	dg := "jdk/jshell/Diag"
	inst(dg, "isError", "()Z", "jc_jsh_diag_isError", "i32")
	inst(dg, "getPosition", "()J", "jc_jsh_zeroLong", "i64")
	inst(dg, "getStartPosition", "()J", "jc_jsh_zeroLong", "i64")
	inst(dg, "getEndPosition", "()J", "jc_jsh_zeroLong", "i64")
	inst(dg, "getCode", "()Ljava/lang/String;", "jc_jsh_diag_code", "i64")
	inst(dg, "getMessage", "(Ljava/util/Locale;)Ljava/lang/String;", "jc_jsh_diag_message", "i64", "i64")

	addExtraRuntimeDecl("jc_jsh_enum_const", "i64", "i32", "i32")
	addExtraRuntimeDecl("jc_jsh_emptyStream", "i64", "i64")
	addExtraRuntimeDecl("jc_jsh_nullString", "i64", "i64", "i64", "i32")
	addExtraRuntimeDecl("jc_jsh_zero", "i32", "i64")
	addExtraRuntimeDecl("jc_jsh_zeroLong", "i64", "i64")
	addExtraRuntimeDecl("jc_jsh_true", "i32", "i64")
	addExtraRuntimeDecl("jc_jsh_false", "i32", "i64")
}
