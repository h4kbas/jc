package compile

import "strings"

// jdk.internal.le (internal JLine terminal/reader) compatible surface. The
// dumb-terminal, attributes, history and line reader runtime lives in
// runtime/jc_jdktools.c.

var jlineReq = []string{
	"java/lang/Object", "java/lang/String", "java/lang/Class", "java/lang/Character",
	"java/lang/Integer", "java/lang/Boolean", "java/lang/Throwable", "java/lang/Exception",
	"java/lang/RuntimeException", "java/lang/IllegalArgumentException",
	"java/lang/IllegalStateException", "java/lang/NullPointerException",
	"java/lang/UnsupportedOperationException", "java/lang/CharSequence",
	"java/io/InputStream", "java/io/OutputStream", "java/io/Reader", "java/io/PrintWriter",
	"java/io/Closeable", "java/lang/AutoCloseable", "java/lang/Flushable",
	"java/nio/charset/Charset", "java/nio/charset/UnsupportedCharsetException",
	"java/time/Instant", "java/util/Map", "java/util/HashMap", "java/util/List",
	"java/util/ArrayList", "java/util/Collection", "java/util/Iterator",
	"java/util/EnumSet", "java/util/EnumMap", "java/util/Set", "java/util/HashSet",
	"java/util/function/Function", "java/util/function/IntConsumer",
	"java/util/function/IntSupplier",
	"jdk/internal/org/jline/terminal/Terminal",
	"jdk/internal/org/jline/terminal/Terminal$Signal",
	"jdk/internal/org/jline/terminal/Terminal$SignalHandler",
	"jdk/internal/org/jline/terminal/Terminal$MouseTracking",
	"jdk/internal/org/jline/terminal/TerminalBuilder",
	"jdk/internal/org/jline/terminal/Size",
	"jdk/internal/org/jline/terminal/Attributes",
	"jdk/internal/org/jline/terminal/Cursor",
	"jdk/internal/org/jline/terminal/MouseEvent",
	"jdk/internal/org/jline/utils/NonBlockingReader",
	"jdk/internal/org/jline/utils/InfoCmp",
	"jdk/internal/org/jline/utils/InfoCmp$Capability",
	"jdk/internal/org/jline/utils/AttributedString",
	"jdk/internal/org/jline/utils/AttributedCharSequence",
	"jdk/internal/org/jline/reader/LineReader",
	"jdk/internal/org/jline/reader/LineReader$Option",
	"jdk/internal/org/jline/reader/LineReader$RegionType",
	"jdk/internal/org/jline/reader/LineReader$SuggestionType",
	"jdk/internal/org/jline/reader/LineReaderBuilder",
	"jdk/internal/org/jline/reader/ParsedLine",
	"jdk/internal/org/jline/reader/CompletingParsedLine",
	"jdk/internal/org/jline/reader/Buffer",
	"jdk/internal/org/jline/reader/Candidate",
	"jdk/internal/org/jline/reader/Completer",
	"jdk/internal/org/jline/reader/CompletionMatcher",
	"jdk/internal/org/jline/reader/History",
	"jdk/internal/org/jline/reader/History$Entry",
	"jdk/internal/org/jline/reader/Parser",
	"jdk/internal/org/jline/reader/Parser$ParseContext",
	"jdk/internal/org/jline/reader/Highlighter",
	"jdk/internal/org/jline/reader/Expander",
	"jdk/internal/org/jline/reader/MaskingCallback",
	"jdk/internal/org/jline/reader/Binding",
	"jdk/internal/org/jline/reader/Widget",
	"jdk/internal/org/jline/reader/EndOfFileException",
	"jdk/internal/org/jline/reader/UserInterruptException",
	"jdk/internal/org/jline/reader/SyntaxError",
	"jdk/internal/org/jline/keymap/KeyMap",
	"jc/JLineTerminal", "jc/JLineReader", "jc/JLineLineReader", "jc/JLineHistory",
	"jc/JLineParsedLine", "jc/JLineBuffer",
}

func init() {
	for name, def := range map[string]builtinDef{
		"jdk/internal/org/jline/terminal/Terminal$SignalHandler": {
			Name: "jdk/internal/org/jline/terminal/Terminal$SignalHandler", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"handle", "(Ljdk/internal/org/jline/terminal/Terminal$Signal;)V"}},
		},
		"jdk/internal/org/jline/terminal/Terminal": {
			Name: "jdk/internal/org/jline/terminal/Terminal", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getName", "()Ljava/lang/String;"},
				{"handle", "(Ljdk/internal/org/jline/terminal/Terminal$Signal;Ljdk/internal/org/jline/terminal/Terminal$SignalHandler;)Ljdk/internal/org/jline/terminal/Terminal$SignalHandler;"},
				{"raise", "(Ljdk/internal/org/jline/terminal/Terminal$Signal;)V"},
				{"reader", "()Ljdk/internal/org/jline/utils/NonBlockingReader;"},
				{"writer", "()Ljava/io/PrintWriter;"},
				{"encoding", "()Ljava/nio/charset/Charset;"},
				{"input", "()Ljava/io/InputStream;"}, {"output", "()Ljava/io/OutputStream;"},
				{"canPauseResume", "()Z"}, {"pause", "()V"}, {"pause", "(Z)V"},
				{"resume", "()V"}, {"paused", "()Z"},
				{"enterRawMode", "()Ljdk/internal/org/jline/terminal/Attributes;"},
				{"echo", "()Z"}, {"echo", "(Z)Z"},
				{"getAttributes", "()Ljdk/internal/org/jline/terminal/Attributes;"},
				{"setAttributes", "(Ljdk/internal/org/jline/terminal/Attributes;)V"},
				{"getSize", "()Ljdk/internal/org/jline/terminal/Size;"},
				{"setSize", "(Ljdk/internal/org/jline/terminal/Size;)V"},
				{"getWidth", "()I"}, {"getHeight", "()I"},
				{"getBufferSize", "()Ljdk/internal/org/jline/terminal/Size;"},
				{"flush", "()V"}, {"close", "()V"}, {"getType", "()Ljava/lang/String;"},
				{"puts", "(Ljdk/internal/org/jline/utils/InfoCmp$Capability;[Ljava/lang/Object;)Z"},
				{"getBooleanCapability", "(Ljdk/internal/org/jline/utils/InfoCmp$Capability;)Z"},
				{"getNumericCapability", "(Ljdk/internal/org/jline/utils/InfoCmp$Capability;)Ljava/lang/Integer;"},
				{"getStringCapability", "(Ljdk/internal/org/jline/utils/InfoCmp$Capability;)Ljava/lang/String;"},
				{"getCursorPosition", "(Ljava/util/function/IntConsumer;)Ljdk/internal/org/jline/terminal/Cursor;"},
				{"hasMouseSupport", "()Z"},
				{"trackMouse", "(Ljdk/internal/org/jline/terminal/Terminal$MouseTracking;)Z"},
				{"readMouseEvent", "()Ljdk/internal/org/jline/terminal/MouseEvent;"},
				{"readMouseEvent", "(Ljava/util/function/IntSupplier;)Ljdk/internal/org/jline/terminal/MouseEvent;"},
				{"hasFocusSupport", "()Z"}, {"trackFocus", "(Z)Z"},
				{"getPalette", "()Ljdk/internal/org/jline/utils/ColorPalette;"},
			},
		},
		"jdk/internal/org/jline/utils/ColorPalette": {
			Name: "jdk/internal/org/jline/utils/ColorPalette", Super: "java/lang/Object", Size: 8,
		},
		"jdk/internal/org/jline/terminal/TerminalBuilder": {
			Name: "jdk/internal/org/jline/terminal/TerminalBuilder", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"terminal", "()Ljdk/internal/org/jline/terminal/Terminal;"},
				{"builder", "()Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
				{"name", "(Ljava/lang/String;)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
				{"streams", "(Ljava/io/InputStream;Ljava/io/OutputStream;)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
				{"system", "(Z)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
				{"provider", "(Ljava/lang/String;)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
				{"providers", "(Ljava/lang/String;)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
				{"jna", "(Z)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
				{"jansi", "(Z)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
				{"jni", "(Z)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
				{"exec", "(Z)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
				{"ffm", "(Z)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
				{"dumb", "(Z)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
				{"type", "(Ljava/lang/String;)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
				{"color", "(Z)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
				{"encoding", "(Ljava/lang/String;)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
				{"encoding", "(Ljava/nio/charset/Charset;)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
				{"codepage", "(I)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
				{"attributes", "(Ljdk/internal/org/jline/terminal/Attributes;)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
				{"size", "(Ljdk/internal/org/jline/terminal/Size;)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
				{"nativeSignals", "(Z)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
				{"signalHandler", "(Ljdk/internal/org/jline/terminal/Terminal$SignalHandler;)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
				{"inputStreamWrapper", "(Ljava/util/function/Function;)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
				{"paused", "(Z)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
				{"build", "()Ljdk/internal/org/jline/terminal/Terminal;"},
				{"setTerminalOverride", "(Ljdk/internal/org/jline/terminal/Terminal;)V"},
			},
		},
		"jdk/internal/org/jline/terminal/Size": {
			Name: "jdk/internal/org/jline/terminal/Size", Super: "java/lang/Object", Size: 24,
			Methods: [][2]string{
				{"<init>", "()V"}, {"<init>", "(II)V"}, {"getColumns", "()I"},
				{"setColumns", "(I)V"}, {"getRows", "()I"}, {"setRows", "(I)V"},
				{"cursorPos", "(II)I"}, {"copy", "(Ljdk/internal/org/jline/terminal/Size;)V"},
				{"equals", "(Ljava/lang/Object;)Z"}, {"hashCode", "()I"}, {"toString", "()Ljava/lang/String;"},
			},
		},
		"jdk/internal/org/jline/terminal/Attributes": {
			Name: "jdk/internal/org/jline/terminal/Attributes", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "()V"}, {"<init>", "(Ljdk/internal/org/jline/terminal/Attributes;)V"},
				{"getInputFlags", "()Ljava/util/EnumSet;"},
				{"setInputFlags", "(Ljava/util/EnumSet;)V"},
				{"getInputFlag", "(Ljdk/internal/org/jline/terminal/Attributes$InputFlag;)Z"},
				{"setInputFlags", "(Ljava/util/EnumSet;Z)V"},
				{"setInputFlag", "(Ljdk/internal/org/jline/terminal/Attributes$InputFlag;Z)V"},
				{"getOutputFlags", "()Ljava/util/EnumSet;"},
				{"setOutputFlags", "(Ljava/util/EnumSet;)V"},
				{"getOutputFlag", "(Ljdk/internal/org/jline/terminal/Attributes$OutputFlag;)Z"},
				{"setOutputFlags", "(Ljava/util/EnumSet;Z)V"},
				{"setOutputFlag", "(Ljdk/internal/org/jline/terminal/Attributes$OutputFlag;Z)V"},
				{"getControlFlags", "()Ljava/util/EnumSet;"},
				{"setControlFlags", "(Ljava/util/EnumSet;)V"},
				{"getControlFlag", "(Ljdk/internal/org/jline/terminal/Attributes$ControlFlag;)Z"},
				{"setControlFlags", "(Ljava/util/EnumSet;Z)V"},
				{"setControlFlag", "(Ljdk/internal/org/jline/terminal/Attributes$ControlFlag;Z)V"},
				{"getLocalFlags", "()Ljava/util/EnumSet;"},
				{"setLocalFlags", "(Ljava/util/EnumSet;)V"},
				{"getLocalFlag", "(Ljdk/internal/org/jline/terminal/Attributes$LocalFlag;)Z"},
				{"setLocalFlags", "(Ljava/util/EnumSet;Z)V"},
				{"setLocalFlag", "(Ljdk/internal/org/jline/terminal/Attributes$LocalFlag;Z)V"},
				{"getControlChars", "()Ljava/util/EnumMap;"},
				{"setControlChars", "(Ljava/util/EnumMap;)V"},
				{"getControlChar", "(Ljdk/internal/org/jline/terminal/Attributes$ControlChar;)I"},
				{"setControlChar", "(Ljdk/internal/org/jline/terminal/Attributes$ControlChar;I)V"},
				{"copy", "(Ljdk/internal/org/jline/terminal/Attributes;)V"},
				{"toString", "()Ljava/lang/String;"},
			},
		},
		"jdk/internal/org/jline/terminal/Cursor": {
			Name: "jdk/internal/org/jline/terminal/Cursor", Super: "java/lang/Object", Size: 24,
			Methods: [][2]string{{"<init>", "(II)V"}, {"getX", "()I"}, {"getY", "()I"},
				{"equals", "(Ljava/lang/Object;)Z"}, {"hashCode", "()I"}, {"toString", "()Ljava/lang/String;"}},
		},
		"jdk/internal/org/jline/terminal/MouseEvent": {
			Name: "jdk/internal/org/jline/terminal/MouseEvent", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{{"getX", "()I"}, {"getY", "()I"}, {"toString", "()Ljava/lang/String;"}},
		},
		"jdk/internal/org/jline/utils/NonBlockingReader": {
			Name: "jdk/internal/org/jline/utils/NonBlockingReader", Super: "java/io/Reader", Size: 16,
			Methods: [][2]string{
				{"<init>", "()V"}, {"shutdown", "()V"},
				{"read", "()I"}, {"peek", "(J)I"}, {"read", "(J)I"},
				{"read", "([CII)I"}, {"readBuffered", "([C)I"},
				{"readBuffered", "([CJ)I"}, {"readBuffered", "([CIIJ)I"},
				{"available", "()I"}, {"close", "()V"},
			},
		},
		"jc/JLineReader": {
			Name: "jc/JLineReader", Super: "jdk/internal/org/jline/utils/NonBlockingReader", Size: 16,
		},
		"jc/JLineTerminal": {
			Name: "jc/JLineTerminal", Super: "java/lang/Object", Size: 16,
		},
		"jdk/internal/org/jline/utils/InfoCmp": {
			Name: "jdk/internal/org/jline/utils/InfoCmp", Super: "java/lang/Object", Size: 8,
			Methods: [][2]string{
				{"getCapabilitiesByName", "()Ljava/util/Map;"},
				{"setDefaultInfoCmp", "(Ljava/lang/String;Ljava/lang/String;)V"},
				{"getInfoCmp", "(Ljava/lang/String;)Ljava/lang/String;"},
				{"getLoadedInfoCmp", "(Ljava/lang/String;)Ljava/lang/String;"},
				{"parseInfoCmp", "(Ljava/lang/String;Ljava/util/Set;Ljava/util/Map;Ljava/util/Map;)V"},
			},
		},
		"jdk/internal/org/jline/utils/AttributedStyle": {
			Name: "jdk/internal/org/jline/utils/AttributedStyle", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{{"<init>", "()V"}, {"toAnsi", "()Ljava/lang/String;"},
				{"equals", "(Ljava/lang/Object;)Z"}, {"hashCode", "()I"}, {"toString", "()Ljava/lang/String;"}},
		},
		"jdk/internal/org/jline/utils/AttributedCharSequence": {
			Name: "jdk/internal/org/jline/utils/AttributedCharSequence", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{{"<init>", "()V"}, {"toString", "()Ljava/lang/String;"},
				{"toAnsi", "()Ljava/lang/String;"}, {"length", "()I"}, {"charAt", "(I)C"},
				{"subSequence", "(II)Ljava/lang/CharSequence;"}},
		},
		"jdk/internal/org/jline/utils/AttributedString": {
			Name: "jdk/internal/org/jline/utils/AttributedString", Super: "jdk/internal/org/jline/utils/AttributedCharSequence", Size: 24,
			Methods: [][2]string{
				{"<init>", "(Ljava/lang/CharSequence;)V"},
				{"<init>", "(Ljava/lang/CharSequence;II)V"},
				{"<init>", "(Ljava/lang/CharSequence;Ljdk/internal/org/jline/utils/AttributedStyle;)V"},
				{"<init>", "(Ljava/lang/CharSequence;IILjdk/internal/org/jline/utils/AttributedStyle;)V"},
				{"fromAnsi", "(Ljava/lang/String;)Ljdk/internal/org/jline/utils/AttributedString;"},
				{"stripAnsi", "(Ljava/lang/String;)Ljava/lang/String;"},
				{"length", "()I"}, {"toString", "()Ljava/lang/String;"},
			},
		},
		"jdk/internal/org/jline/reader/Binding": {
			Name: "jdk/internal/org/jline/reader/Binding", Super: "java/lang/Object", IsIface: true, Size: 8,
		},
		"jdk/internal/org/jline/reader/Widget": {
			Name: "jdk/internal/org/jline/reader/Widget", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"apply", "()Z"}},
		},
		"jdk/internal/org/jline/keymap/KeyMap": {
			Name: "jdk/internal/org/jline/keymap/KeyMap", Super: "java/lang/Object", Size: 16,
		},
		"jdk/internal/org/jline/reader/ParsedLine": {
			Name: "jdk/internal/org/jline/reader/ParsedLine", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"word", "()Ljava/lang/String;"}, {"wordCursor", "()I"}, {"wordIndex", "()I"},
				{"words", "()Ljava/util/List;"}, {"line", "()Ljava/lang/String;"}, {"cursor", "()I"},
			},
		},
		"jdk/internal/org/jline/reader/CompletingParsedLine": {
			Name: "jdk/internal/org/jline/reader/CompletingParsedLine", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"escape", "(Ljava/lang/CharSequence;Z)Ljava/lang/CharSequence;"},
				{"rawWordCursor", "()I"}, {"rawWordLength", "()I"}},
		},
		"jdk/internal/org/jline/reader/Buffer": {
			Name: "jdk/internal/org/jline/reader/Buffer", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"cursor", "()I"}, {"atChar", "(I)I"}, {"length", "()I"}, {"currChar", "()I"},
				{"prevChar", "()I"}, {"nextChar", "()I"}, {"cursor", "(I)Z"},
				{"move", "(I)I"}, {"up", "()Z"}, {"down", "()Z"}, {"moveXY", "(II)Z"},
				{"clear", "()Z"}, {"currChar", "(I)Z"}, {"write", "(I)V"},
				{"write", "(IZ)V"}, {"write", "(Ljava/lang/CharSequence;)V"},
				{"write", "(Ljava/lang/CharSequence;Z)V"}, {"backspace", "()Z"},
				{"backspace", "(I)I"}, {"delete", "()Z"}, {"delete", "(I)I"},
				{"substring", "(I)Ljava/lang/String;"}, {"substring", "(II)Ljava/lang/String;"},
				{"upToCursor", "()Ljava/lang/String;"}, {"toString", "()Ljava/lang/String;"},
				{"copy", "()Ljdk/internal/org/jline/reader/Buffer;"},
				{"copyFrom", "(Ljdk/internal/org/jline/reader/Buffer;)V"}, {"zeroOut", "()V"},
			},
		},
		"jdk/internal/org/jline/reader/History$Entry": {
			Name: "jdk/internal/org/jline/reader/History$Entry", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"index", "()I"}, {"time", "()Ljava/time/Instant;"}, {"line", "()Ljava/lang/String;"}},
		},
		"jdk/internal/org/jline/reader/History": {
			Name: "jdk/internal/org/jline/reader/History", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"attach", "(Ljdk/internal/org/jline/reader/LineReader;)V"},
				{"load", "()V"}, {"save", "()V"}, {"write", "(Ljava/nio/file/Path;Z)V"},
				{"append", "(Ljava/nio/file/Path;Z)V"}, {"read", "(Ljava/nio/file/Path;Z)V"},
				{"purge", "()V"}, {"size", "()I"}, {"isEmpty", "()Z"},
				{"index", "()I"}, {"first", "()I"}, {"last", "()I"},
				{"get", "(I)Ljava/lang/String;"}, {"add", "(Ljava/lang/String;)V"},
				{"add", "(Ljava/time/Instant;Ljava/lang/String;)V"},
				{"current", "()Ljava/lang/String;"}, {"previous", "()Z"}, {"next", "()Z"},
				{"moveToFirst", "()Z"}, {"moveToLast", "()Z"}, {"moveTo", "(I)Z"},
				{"moveToEnd", "()V"}, {"resetIndex", "()V"},
				{"iterator", "()Ljava/util/Iterator;"},
				{"iterator", "(I)Ljava/util/ListIterator;"},
			},
		},
		"jc/JLineHistory": {
			Name: "jc/JLineHistory", Super: "java/lang/Object", Size: 16,
		},
		"jdk/internal/org/jline/reader/Parser$ParseContext": {
			Name: "jdk/internal/org/jline/reader/Parser$ParseContext", Super: "java/lang/Enum", Size: 24,
		},
		"jdk/internal/org/jline/reader/Parser": {
			Name: "jdk/internal/org/jline/reader/Parser", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"parse", "(Ljava/lang/String;ILjdk/internal/org/jline/reader/Parser$ParseContext;)Ljdk/internal/org/jline/reader/ParsedLine;"},
				{"parse", "(Ljava/lang/String;I)Ljdk/internal/org/jline/reader/ParsedLine;"},
				{"isEscapeChar", "(C)Z"}, {"validCommandName", "(Ljava/lang/String;)Z"},
				{"validVariableName", "(Ljava/lang/String;)Z"}, {"getCommand", "(Ljava/lang/String;)Ljava/lang/String;"},
				{"getVariable", "(Ljava/lang/String;)Ljava/lang/String;"},
			},
		},
		"jdk/internal/org/jline/reader/SyntaxError": {
			Name: "jdk/internal/org/jline/reader/SyntaxError", Super: "java/lang/RuntimeException", Size: 56,
			Fields: map[string]int{"columnI": 40, "lineI": 48},
			Methods: [][2]string{{"<init>", "(IILjava/lang/String;)V"},
				{"column", "()I"}, {"line", "()I"}},
		},
		"jdk/internal/org/jline/reader/Completer": {
			Name: "jdk/internal/org/jline/reader/Completer", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"complete", "(Ljdk/internal/org/jline/reader/LineReader;Ljdk/internal/org/jline/reader/ParsedLine;Ljava/util/List;)V"},
			},
		},
		"jdk/internal/org/jline/reader/CompletionMatcher": {
			Name: "jdk/internal/org/jline/reader/CompletionMatcher", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"compile", "(Ljava/util/Map;ZLjdk/internal/org/jline/reader/CompletingParsedLine;ZILjava/lang/String;)V"},
				{"matches", "(Ljava/util/List;)Ljava/util/List;"},
				{"exactMatch", "()Ljdk/internal/org/jline/reader/Candidate;"},
				{"getCommonPrefix", "()Ljava/lang/String;"},
			},
		},
		"jdk/internal/org/jline/reader/Highlighter": {
			Name: "jdk/internal/org/jline/reader/Highlighter", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"highlight", "(Ljdk/internal/org/jline/reader/LineReader;Ljava/lang/String;)Ljdk/internal/org/jline/utils/AttributedString;"},
				{"refresh", "(Ljdk/internal/org/jline/reader/LineReader;)V"},
				{"setErrorPattern", "(Ljava/util/regex/Pattern;)V"},
				{"setErrorIndex", "(I)V"},
			},
		},
		"jdk/internal/org/jline/reader/Expander": {
			Name: "jdk/internal/org/jline/reader/Expander", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"expandHistory", "(Ljdk/internal/org/jline/reader/History;Ljava/lang/String;)Ljava/lang/String;"},
				{"expandVar", "(Ljava/lang/String;)Ljava/lang/String;"},
			},
		},
		"jdk/internal/org/jline/reader/MaskingCallback": {
			Name: "jdk/internal/org/jline/reader/MaskingCallback", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"display", "(Ljava/lang/String;)Ljava/lang/String;"},
				{"history", "(Ljava/lang/String;)Ljava/lang/String;"}},
		},
		"jdk/internal/org/jline/reader/Candidate": {
			Name: "jdk/internal/org/jline/reader/Candidate", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"<init>", "(Ljava/lang/String;)V"},
				{"<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;ZI)V"},
				{"<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Z)V"},
				{"value", "()Ljava/lang/String;"}, {"displ", "()Ljava/lang/String;"},
				{"group", "()Ljava/lang/String;"}, {"descr", "()Ljava/lang/String;"},
				{"suffix", "()Ljava/lang/String;"}, {"key", "()Ljava/lang/String;"},
				{"complete", "()Z"}, {"sort", "()I"},
				{"compareTo", "(Ljdk/internal/org/jline/reader/Candidate;)I"},
				{"equals", "(Ljava/lang/Object;)Z"}, {"hashCode", "()I"}, {"toString", "()Ljava/lang/String;"},
			},
		},
		"jdk/internal/org/jline/reader/LineReader": {
			Name: "jdk/internal/org/jline/reader/LineReader", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"defaultKeyMaps", "()Ljava/util/Map;"},
				{"readLine", "()Ljava/lang/String;"},
				{"readLine", "(Ljava/lang/Character;)Ljava/lang/String;"},
				{"readLine", "(Ljava/lang/String;)Ljava/lang/String;"},
				{"readLine", "(Ljava/lang/String;Ljava/lang/Character;)Ljava/lang/String;"},
				{"readLine", "(Ljava/lang/String;Ljava/lang/Character;Ljava/lang/String;)Ljava/lang/String;"},
				{"readLine", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/Character;Ljava/lang/String;)Ljava/lang/String;"},
				{"readLine", "(Ljava/lang/String;Ljava/lang/String;Ljdk/internal/org/jline/reader/MaskingCallback;Ljava/lang/String;)Ljava/lang/String;"},
				{"printAbove", "(Ljava/lang/String;)V"},
				{"printAbove", "(Ljdk/internal/org/jline/utils/AttributedString;)V"},
				{"isReading", "()Z"},
				{"variable", "(Ljava/lang/String;Ljava/lang/Object;)Ljdk/internal/org/jline/reader/LineReader;"},
				{"option", "(Ljdk/internal/org/jline/reader/LineReader$Option;Z)Ljdk/internal/org/jline/reader/LineReader;"},
				{"callWidget", "(Ljava/lang/String;)V"},
				{"getVariables", "()Ljava/util/Map;"},
				{"getVariable", "(Ljava/lang/String;)Ljava/lang/Object;"},
				{"setVariable", "(Ljava/lang/String;Ljava/lang/Object;)V"},
				{"isSet", "(Ljdk/internal/org/jline/reader/LineReader$Option;)Z"},
				{"setOpt", "(Ljdk/internal/org/jline/reader/LineReader$Option;)V"},
				{"unsetOpt", "(Ljdk/internal/org/jline/reader/LineReader$Option;)V"},
				{"getTerminal", "()Ljdk/internal/org/jline/terminal/Terminal;"},
				{"getWidgets", "()Ljava/util/Map;"},
				{"getBuiltinWidgets", "()Ljava/util/Map;"},
				{"getBuffer", "()Ljdk/internal/org/jline/reader/Buffer;"},
				{"getAppName", "()Ljava/lang/String;"},
				{"runMacro", "(Ljava/lang/String;)V"},
				{"readMouseEvent", "()Ljdk/internal/org/jline/terminal/MouseEvent;"},
				{"getHistory", "()Ljdk/internal/org/jline/reader/History;"},
				{"getParser", "()Ljdk/internal/org/jline/reader/Parser;"},
				{"getHighlighter", "()Ljdk/internal/org/jline/reader/Highlighter;"},
				{"getExpander", "()Ljdk/internal/org/jline/reader/Expander;"},
				{"getKeyMaps", "()Ljava/util/Map;"},
				{"getKeyMap", "()Ljava/lang/String;"},
				{"setKeyMap", "(Ljava/lang/String;)Z"},
				{"getKeys", "()Ljdk/internal/org/jline/keymap/KeyMap;"},
				{"getParsedLine", "()Ljdk/internal/org/jline/reader/ParsedLine;"},
				{"getSearchTerm", "()Ljava/lang/String;"},
				{"getRegionActive", "()Ljdk/internal/org/jline/reader/LineReader$RegionType;"},
				{"getRegionMark", "()I"},
				{"addCommandsInBuffer", "(Ljava/util/Collection;)V"},
				{"editAndAddInBuffer", "(Ljava/nio/file/Path;)V"},
				{"getLastBinding", "()Ljava/lang/String;"},
				{"getTailTip", "()Ljava/lang/String;"},
				{"setTailTip", "(Ljava/lang/String;)V"},
				{"setAutosuggestion", "(Ljdk/internal/org/jline/reader/LineReader$SuggestionType;)V"},
				{"getAutosuggestion", "()Ljdk/internal/org/jline/reader/LineReader$SuggestionType;"},
				{"zeroOut", "()V"},
			},
		},
		"jc/JLineLineReader": {
			Name: "jc/JLineLineReader", Super: "java/lang/Object", Size: 16,
		},
		"jc/JLineParsedLine": {
			Name: "jc/JLineParsedLine", Super: "java/lang/Object", Size: 16,
		},
		"jc/JLineBuffer": {
			Name: "jc/JLineBuffer", Super: "java/lang/Object", Size: 16,
		},
		"jdk/internal/org/jline/reader/LineReaderBuilder": {
			Name: "jdk/internal/org/jline/reader/LineReaderBuilder", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"builder", "()Ljdk/internal/org/jline/reader/LineReaderBuilder;"},
				{"terminal", "(Ljdk/internal/org/jline/terminal/Terminal;)Ljdk/internal/org/jline/reader/LineReaderBuilder;"},
				{"appName", "(Ljava/lang/String;)Ljdk/internal/org/jline/reader/LineReaderBuilder;"},
				{"variables", "(Ljava/util/Map;)Ljdk/internal/org/jline/reader/LineReaderBuilder;"},
				{"variable", "(Ljava/lang/String;Ljava/lang/Object;)Ljdk/internal/org/jline/reader/LineReaderBuilder;"},
				{"option", "(Ljdk/internal/org/jline/reader/LineReader$Option;Z)Ljdk/internal/org/jline/reader/LineReaderBuilder;"},
				{"history", "(Ljdk/internal/org/jline/reader/History;)Ljdk/internal/org/jline/reader/LineReaderBuilder;"},
				{"completer", "(Ljdk/internal/org/jline/reader/Completer;)Ljdk/internal/org/jline/reader/LineReaderBuilder;"},
				{"highlighter", "(Ljdk/internal/org/jline/reader/Highlighter;)Ljdk/internal/org/jline/reader/LineReaderBuilder;"},
				{"parser", "(Ljdk/internal/org/jline/reader/Parser;)Ljdk/internal/org/jline/reader/LineReaderBuilder;"},
				{"expander", "(Ljdk/internal/org/jline/reader/Expander;)Ljdk/internal/org/jline/reader/LineReaderBuilder;"},
				{"completionMatcher", "(Ljdk/internal/org/jline/reader/CompletionMatcher;)Ljdk/internal/org/jline/reader/LineReaderBuilder;"},
				{"build", "()Ljdk/internal/org/jline/reader/LineReader;"},
			},
		},
		"jdk/internal/org/jline/reader/EndOfFileException": {
			Name: "jdk/internal/org/jline/reader/EndOfFileException", Super: "java/lang/RuntimeException", Size: 48,
			Fields: map[string]int{"partialLineLjava/lang/String;": 40},
			Methods: [][2]string{
				{"<init>", "()V"}, {"<init>", "(Ljava/lang/String;)V"},
				{"<init>", "(Ljava/lang/String;Ljava/lang/Throwable;)V"},
				{"<init>", "(Ljava/lang/Throwable;)V"},
				{"<init>", "(Ljava/lang/String;Ljava/lang/Throwable;ZZ)V"},
				{"partialLine", "(Ljava/lang/String;)Ljdk/internal/org/jline/reader/EndOfFileException;"},
				{"getPartialLine", "()Ljava/lang/String;"},
			},
		},
		"jdk/internal/org/jline/reader/UserInterruptException": {
			Name: "jdk/internal/org/jline/reader/UserInterruptException", Super: "java/lang/RuntimeException", Size: 48,
			Fields: map[string]int{"partialLineLjava/lang/String;": 40},
			Methods: [][2]string{
				{"<init>", "(Ljava/lang/Throwable;)V"}, {"<init>", "(Ljava/lang/String;)V"},
				{"getPartialLine", "()Ljava/lang/String;"},
			},
		},
	} {
		builtinDefs[name] = def
	}
	builtinIfaces["jdk/internal/org/jline/terminal/Terminal"] = []string{"java/io/Closeable", "java/lang/AutoCloseable", "java/lang/Flushable"}
	builtinIfaces["jc/JLineTerminal"] = []string{"jdk/internal/org/jline/terminal/Terminal", "java/io/Closeable", "java/lang/AutoCloseable", "java/lang/Flushable"}
	builtinIfaces["jdk/internal/org/jline/utils/NonBlockingReader"] = []string{"java/io/Closeable", "java/lang/AutoCloseable", "java/lang/Readable"}
	builtinIfaces["jc/JLineReader"] = []string{"jdk/internal/org/jline/utils/NonBlockingReader"}
	builtinIfaces["jc/JLineLineReader"] = []string{"jdk/internal/org/jline/reader/LineReader"}
	builtinIfaces["jc/JLineHistory"] = []string{"jdk/internal/org/jline/reader/History", "java/lang/Iterable"}
	builtinIfaces["jc/JLineParsedLine"] = []string{"jdk/internal/org/jline/reader/ParsedLine"}
	builtinIfaces["jc/JLineBuffer"] = []string{"jdk/internal/org/jline/reader/Buffer"}
	builtinIfaces["jdk/internal/org/jline/reader/CompletingParsedLine"] = []string{"jdk/internal/org/jline/reader/ParsedLine"}
	builtinIfaces["jdk/internal/org/jline/reader/Widget"] = []string{"jdk/internal/org/jline/reader/Binding"}
	builtinIfaces["jdk/internal/org/jline/utils/AttributedString"] = []string{"jdk/internal/org/jline/utils/AttributedCharSequence", "java/lang/CharSequence"}
	builtinIfaces["jdk/internal/org/jline/utils/AttributedCharSequence"] = []string{"java/lang/CharSequence"}
	builtinIfaces["jdk/internal/org/jline/reader/EndOfFileException"] = []string{"java/lang/RuntimeException"}
	builtinIfaces["jdk/internal/org/jline/reader/UserInterruptException"] = []string{"java/lang/RuntimeException"}
	builtinIfaces["jdk/internal/org/jline/reader/SyntaxError"] = []string{"java/lang/RuntimeException"}
	builtinIfaces["jdk/internal/org/jline/reader/Candidate"] = []string{"java/lang/Comparable"}

	staticKinds["jdk/internal/org/jline/utils/NonBlockingReader.EOF"] = "lit_-1"
	staticKinds["jdk/internal/org/jline/utils/NonBlockingReader.READ_EXPIRED"] = "lit_-2"

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if len(in.Requires) == 0 {
			in.Requires = jlineReq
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

	// Terminal.
	term := "jdk/internal/org/jline/terminal/Terminal"
	inst(term, "getName", "()Ljava/lang/String;", "jc_jline_term_name", "i64")
	inst(term, "handle", "(Ljdk/internal/org/jline/terminal/Terminal$Signal;Ljdk/internal/org/jline/terminal/Terminal$SignalHandler;)Ljdk/internal/org/jline/terminal/Terminal$SignalHandler;", "jc_jline_term_handle", "i64", "i64", "i64")
	inst(term, "raise", "(Ljdk/internal/org/jline/terminal/Terminal$Signal;)V", "jc_jline_term_raise", "void", "i64")
	inst(term, "reader", "()Ljdk/internal/org/jline/utils/NonBlockingReader;", "jc_jline_term_reader", "i64")
	inst(term, "writer", "()Ljava/io/PrintWriter;", "jc_jline_term_writer", "i64")
	inst(term, "encoding", "()Ljava/nio/charset/Charset;", "jc_jline_term_encoding", "i64")
	inst(term, "input", "()Ljava/io/InputStream;", "jc_jline_term_input", "i64")
	inst(term, "output", "()Ljava/io/OutputStream;", "jc_jline_term_output", "i64")
	inst(term, "canPauseResume", "()Z", "jc_jline_term_canPause", "i32")
	inst(term, "pause", "()V", "jc_jline_term_pause", "void")
	inst(term, "pause", "(Z)V", "jc_jline_term_pause_bool", "void", "i32")
	inst(term, "resume", "()V", "jc_jline_term_resume", "void")
	inst(term, "paused", "()Z", "jc_jline_term_paused", "i32")
	inst(term, "enterRawMode", "()Ljdk/internal/org/jline/terminal/Attributes;", "jc_jline_term_enterRawMode", "i64")
	inst(term, "echo", "()Z", "jc_jline_term_echo", "i32")
	inst(term, "echo", "(Z)Z", "jc_jline_term_echo_set", "i32", "i32")
	inst(term, "getAttributes", "()Ljdk/internal/org/jline/terminal/Attributes;", "jc_jline_term_getAttributes", "i64")
	inst(term, "setAttributes", "(Ljdk/internal/org/jline/terminal/Attributes;)V", "jc_jline_term_setAttributes", "void", "i64")
	inst(term, "getSize", "()Ljdk/internal/org/jline/terminal/Size;", "jc_jline_term_getSize", "i64")
	inst(term, "setSize", "(Ljdk/internal/org/jline/terminal/Size;)V", "jc_jline_term_setSize", "void", "i64")
	inst(term, "getWidth", "()I", "jc_jline_term_width", "i32")
	inst(term, "getHeight", "()I", "jc_jline_term_height", "i32")
	inst(term, "getBufferSize", "()Ljdk/internal/org/jline/terminal/Size;", "jc_jline_term_getSize", "i64")
	inst(term, "flush", "()V", "jc_jline_term_flush", "void")
	inst(term, "close", "()V", "jc_jline_term_close", "void")
	inst(term, "getType", "()Ljava/lang/String;", "jc_jline_term_type", "i64")
	inst(term, "puts", "(Ljdk/internal/org/jline/utils/InfoCmp$Capability;[Ljava/lang/Object;)Z", "jc_jline_puts", "i32", "i64", "i64")
	inst(term, "getBooleanCapability", "(Ljdk/internal/org/jline/utils/InfoCmp$Capability;)Z", "jc_jline_false1", "i32", "i64")
	inst(term, "getNumericCapability", "(Ljdk/internal/org/jline/utils/InfoCmp$Capability;)Ljava/lang/Integer;", "jc_jline_null1", "i64", "i64")
	inst(term, "getStringCapability", "(Ljdk/internal/org/jline/utils/InfoCmp$Capability;)Ljava/lang/String;", "jc_jline_null1", "i64", "i64")
	inst(term, "getCursorPosition", "(Ljava/util/function/IntConsumer;)Ljdk/internal/org/jline/terminal/Cursor;", "jc_jline_term_cursor", "i64", "i64")
	inst(term, "hasMouseSupport", "()Z", "jc_tools_false1", "i32")
	inst(term, "trackMouse", "(Ljdk/internal/org/jline/terminal/Terminal$MouseTracking;)Z", "jc_jline_false1", "i32", "i64")
	inst(term, "readMouseEvent", "()Ljdk/internal/org/jline/terminal/MouseEvent;", "jc_jline_noargNull", "i64")
	inst(term, "readMouseEvent", "(Ljava/util/function/IntSupplier;)Ljdk/internal/org/jline/terminal/MouseEvent;", "jc_jline_null1", "i64", "i64")
	inst(term, "hasFocusSupport", "()Z", "jc_tools_false1", "i32")
	inst(term, "trackFocus", "(Z)Z", "jc_jline_false1int", "i32", "i32")
	inst(term, "getPalette", "()Ljdk/internal/org/jline/utils/ColorPalette;", "jc_jline_noargNull", "i64")

	// TerminalBuilder.
	tb := "jdk/internal/org/jline/terminal/TerminalBuilder"
	stat(tb, "builder", "()Ljdk/internal/org/jline/terminal/TerminalBuilder;", "jc_jline_builder_new", "i64")
	stat(tb, "terminal", "()Ljdk/internal/org/jline/terminal/Terminal;", "jc_jline_builder_terminal", "i64")
	stat(tb, "setTerminalOverride", "(Ljdk/internal/org/jline/terminal/Terminal;)V", "jc_jline_setOverride", "void", "i64")
	for _, m := range [][2]string{
		{"name", "(Ljava/lang/String;)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
		{"streams", "(Ljava/io/InputStream;Ljava/io/OutputStream;)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
		{"system", "(Z)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
		{"provider", "(Ljava/lang/String;)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
		{"providers", "(Ljava/lang/String;)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
		{"jna", "(Z)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
		{"jansi", "(Z)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
		{"jni", "(Z)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
		{"exec", "(Z)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
		{"ffm", "(Z)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
		{"dumb", "(Z)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
		{"type", "(Ljava/lang/String;)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
		{"color", "(Z)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
		{"encoding", "(Ljava/nio/charset/Charset;)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
		{"codepage", "(I)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
		{"attributes", "(Ljdk/internal/org/jline/terminal/Attributes;)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
		{"size", "(Ljdk/internal/org/jline/terminal/Size;)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
		{"nativeSignals", "(Z)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
		{"signalHandler", "(Ljdk/internal/org/jline/terminal/Terminal$SignalHandler;)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
		{"inputStreamWrapper", "(Ljava/util/function/Function;)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
		{"paused", "(Z)Ljdk/internal/org/jline/terminal/TerminalBuilder;"},
	} {
		desc := m[1]
		params := descParams(desc)
		sym := "jc_jline_builder_self"
		if m[0] == "streams" {
			sym = "jc_jline_builder_streams"
		} else if m[0] == "name" {
			sym = "jc_jline_builder_name"
		} else if m[0] == "type" {
			sym = "jc_jline_builder_type"
		} else if m[0] == "encoding" {
			sym = "jc_jline_builder_encoding"
		} else if m[0] == "attributes" {
			sym = "jc_jline_builder_attributes"
		} else if m[0] == "size" {
			sym = "jc_jline_builder_size"
		} else if m[0] == "paused" {
			sym = "jc_jline_builder_paused"
		}
		inst(tb, m[0], desc, sym, "i64", params...)
	}
	inst(tb, "encoding", "(Ljava/lang/String;)Ljdk/internal/org/jline/terminal/TerminalBuilder;", "jc_jline_builder_encoding_str", "i64", "i64")
	inst(tb, "build", "()Ljdk/internal/org/jline/terminal/Terminal;", "jc_jline_builder_build", "i64")

	// Size/Attributes.
	sz := "jdk/internal/org/jline/terminal/Size"
	inst(sz, "<init>", "()V", "jc_jline_size_init0", "void")
	inst(sz, "<init>", "(II)V", "jc_jline_size_init", "void", "i32", "i32")
	inst(sz, "getColumns", "()I", "jc_jline_size_cols", "i32")
	inst(sz, "setColumns", "(I)V", "jc_jline_size_setCols", "void", "i32")
	inst(sz, "getRows", "()I", "jc_jline_size_rows", "i32")
	inst(sz, "setRows", "(I)V", "jc_jline_size_setRows", "void", "i32")
	inst(sz, "cursorPos", "(II)I", "jc_jline_size_cursorPos", "i32", "i32", "i32")
	inst(sz, "copy", "(Ljdk/internal/org/jline/terminal/Size;)V", "jc_jline_size_copy", "void", "i64")
	inst(sz, "equals", "(Ljava/lang/Object;)Z", "jc_jline_size_equals", "i32", "i64")
	inst(sz, "hashCode", "()I", "jc_jline_size_hash", "i32")
	inst(sz, "toString", "()Ljava/lang/String;", "jc_jline_size_toString", "i64")

	at := "jdk/internal/org/jline/terminal/Attributes"
	inst(at, "<init>", "()V", "jc_jline_attr_init", "void")
	inst(at, "<init>", "(Ljdk/internal/org/jline/terminal/Attributes;)V", "jc_jline_attr_init_copy", "void", "i64")
	for _, m := range [][3]string{
		{"getInputFlags", "()Ljava/util/EnumSet;", "jc_jline_attr_getInputFlags"},
		{"getOutputFlags", "()Ljava/util/EnumSet;", "jc_jline_attr_getOutputFlags"},
		{"getControlFlags", "()Ljava/util/EnumSet;", "jc_jline_attr_getControlFlags"},
		{"getLocalFlags", "()Ljava/util/EnumSet;", "jc_jline_attr_getLocalFlags"},
		{"getControlChars", "()Ljava/util/EnumMap;", "jc_jline_attr_getControlChars"},
		{"toString", "()Ljava/lang/String;", "jc_jline_attr_toString"},
	} {
		inst(at, m[0], m[1], m[2], "i64")
	}
	for _, m := range [][3]string{
		{"getInputFlag", "(Ljdk/internal/org/jline/terminal/Attributes$InputFlag;)Z", "jc_jline_attr_getInputFlag"},
		{"getOutputFlag", "(Ljdk/internal/org/jline/terminal/Attributes$OutputFlag;)Z", "jc_jline_attr_getOutputFlag"},
		{"getControlFlag", "(Ljdk/internal/org/jline/terminal/Attributes$ControlFlag;)Z", "jc_jline_attr_getControlFlag"},
		{"getLocalFlag", "(Ljdk/internal/org/jline/terminal/Attributes$LocalFlag;)Z", "jc_jline_attr_getLocalFlag"},
	} {
		inst(at, m[0], m[1], m[2], "i32", "i64")
	}
	for _, m := range [][3]string{
		{"setInputFlag", "(Ljdk/internal/org/jline/terminal/Attributes$InputFlag;Z)V", "jc_jline_attr_setInputFlag"},
		{"setOutputFlag", "(Ljdk/internal/org/jline/terminal/Attributes$OutputFlag;Z)V", "jc_jline_attr_setOutputFlag"},
		{"setControlFlag", "(Ljdk/internal/org/jline/terminal/Attributes$ControlFlag;Z)V", "jc_jline_attr_setControlFlag"},
		{"setLocalFlag", "(Ljdk/internal/org/jline/terminal/Attributes$LocalFlag;Z)V", "jc_jline_attr_setLocalFlag"},
	} {
		inst(at, m[0], m[1], m[2], "void", "i64", "i32")
	}
	for _, m := range [][3]string{
		{"setInputFlags", "(Ljava/util/EnumSet;)V", "jc_jline_attr_setInputFlags"},
		{"setOutputFlags", "(Ljava/util/EnumSet;)V", "jc_jline_attr_setOutputFlags"},
		{"setControlFlags", "(Ljava/util/EnumSet;)V", "jc_jline_attr_setControlFlags"},
		{"setLocalFlags", "(Ljava/util/EnumSet;)V", "jc_jline_attr_setLocalFlags"},
	} {
		inst(at, m[0], m[1], m[2], "void", "i64")
	}
	for _, m := range [][3]string{
		{"setInputFlags", "(Ljava/util/EnumSet;Z)V", "jc_jline_attr_setInputFlagsFlag"},
		{"setOutputFlags", "(Ljava/util/EnumSet;Z)V", "jc_jline_attr_setOutputFlagsFlag"},
		{"setControlFlags", "(Ljava/util/EnumSet;Z)V", "jc_jline_attr_setControlFlagsFlag"},
		{"setLocalFlags", "(Ljava/util/EnumSet;Z)V", "jc_jline_attr_setLocalFlagsFlag"},
	} {
		inst(at, m[0], m[1], m[2], "void", "i64", "i32")
	}
	inst(at, "getControlChar", "(Ljdk/internal/org/jline/terminal/Attributes$ControlChar;)I", "jc_jline_attr_getControlChar", "i32", "i64")
	inst(at, "setControlChar", "(Ljdk/internal/org/jline/terminal/Attributes$ControlChar;I)V", "jc_jline_attr_setControlChar", "void", "i64", "i32")
	inst(at, "setControlChars", "(Ljava/util/EnumMap;)V", "jc_jline_attr_setControlChars", "void", "i64")
	inst(at, "copy", "(Ljdk/internal/org/jline/terminal/Attributes;)V", "jc_jline_attr_copy", "void", "i64")
	// Cursor.
	cu := "jdk/internal/org/jline/terminal/Cursor"
	inst(cu, "<init>", "(II)V", "jc_jline_cursor_init", "void", "i32", "i32")
	inst(cu, "getX", "()I", "jc_jline_cursor_x", "i32")
	inst(cu, "getY", "()I", "jc_jline_cursor_y", "i32")
	inst(cu, "equals", "(Ljava/lang/Object;)Z", "jc_jvmci_obj_equals", "i32", "i64")
	inst(cu, "hashCode", "()I", "jc_tools_identity1", "i32")
	inst(cu, "toString", "()Ljava/lang/String;", "jc_jline_cursor_toString", "i64")
	// NonBlockingReader.
	nbr := "jdk/internal/org/jline/utils/NonBlockingReader"
	inst(nbr, "<init>", "()V", "jc_jline_reader_init", "void")
	inst(nbr, "shutdown", "()V", "jc_jline_reader_shutdown", "void")
	inst(nbr, "read", "()I", "jc_jline_nbr_read", "i32")
	inst(nbr, "read", "(J)I", "jc_jline_nbr_read_timeout", "i32", "i64")
	inst(nbr, "peek", "(J)I", "jc_jline_nbr_peek", "i32", "i64")
	inst(nbr, "read", "([CII)I", "jc_jline_nbr_read_arr", "i32", "i64", "i32", "i32")
	inst(nbr, "readBuffered", "([C)I", "jc_jline_nbr_readBuffered", "i32", "i64")
	inst(nbr, "readBuffered", "([CJ)I", "jc_jline_nbr_readBuffered_to", "i32", "i64", "i64")
	inst(nbr, "readBuffered", "([CIIJ)I", "jc_jline_nbr_readBuffered_range", "i32", "i64", "i32", "i32", "i64")
	inst(nbr, "available", "()I", "jc_jline_nbr_available", "i32")
	inst(nbr, "close", "()V", "jc_jline_reader_shutdown", "void")

	// InfoCmp / AttributedString.
	ic := "jdk/internal/org/jline/utils/InfoCmp"
	stat(ic, "getCapabilitiesByName", "()Ljava/util/Map;", "jc_jline_emptyMap", "i64")
	stat(ic, "setDefaultInfoCmp", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_tools_noop2", "void", "i64", "i64")
	stat(ic, "getInfoCmp", "(Ljava/lang/String;)Ljava/lang/String;", "jc_jline_infoCmp", "i64", "i64")
	stat(ic, "getLoadedInfoCmp", "(Ljava/lang/String;)Ljava/lang/String;", "jc_jline_infoCmp", "i64", "i64")
	stat(ic, "parseInfoCmp", "(Ljava/lang/String;Ljava/util/Set;Ljava/util/Map;Ljava/util/Map;)V", "jc_tools_noop4", "void", "i64", "i64", "i64", "i64")
	as := "jdk/internal/org/jline/utils/AttributedString"
	inst(as, "<init>", "(Ljava/lang/CharSequence;)V", "jc_jline_as_init", "void", "i64")
	inst(as, "<init>", "(Ljava/lang/CharSequence;II)V", "jc_jline_as_init_range", "void", "i64", "i32", "i32")
	inst(as, "<init>", "(Ljava/lang/CharSequence;Ljdk/internal/org/jline/utils/AttributedStyle;)V", "jc_jline_as_init_style", "void", "i64")
	inst(as, "<init>", "(Ljava/lang/CharSequence;IILjdk/internal/org/jline/utils/AttributedStyle;)V", "jc_jline_as_init_range_style", "void", "i64", "i32", "i32", "i64")
	stat(as, "fromAnsi", "(Ljava/lang/String;)Ljdk/internal/org/jline/utils/AttributedString;", "jc_jline_as_fromAnsi", "i64", "i64")
	stat(as, "stripAnsi", "(Ljava/lang/String;)Ljava/lang/String;", "jc_jline_as_stripAnsi", "i64", "i64")
	inst(as, "length", "()I", "jc_jline_as_length", "i32")
	inst(as, "toString", "()Ljava/lang/String;", "jc_jline_as_toString", "i64")
	inst(as, "toAnsi", "()Ljava/lang/String;", "jc_jline_as_toString", "i64")
	acs := "jdk/internal/org/jline/utils/AttributedCharSequence"
	inst(acs, "<init>", "()V", "jc_tools_noop1", "void")
	inst(acs, "toString", "()Ljava/lang/String;", "jc_jline_as_toString", "i64")
	inst(acs, "toAnsi", "()Ljava/lang/String;", "jc_jline_as_toString", "i64")
	inst(acs, "length", "()I", "jc_jline_as_length", "i32")
	inst(acs, "charAt", "(I)C", "jc_jline_as_charAt", "i32", "i32")
	inst(acs, "subSequence", "(II)Ljava/lang/CharSequence;", "jc_jline_as_subseq", "i64", "i32", "i32")
	sty := "jdk/internal/org/jline/utils/AttributedStyle"
	inst(sty, "<init>", "()V", "jc_tools_noop1", "void")
	inst(sty, "toAnsi", "()Ljava/lang/String;", "jc_jline_emptyString0", "i64")
	inst(sty, "equals", "(Ljava/lang/Object;)Z", "jc_jvmci_obj_equals", "i32", "i64")
	inst(sty, "hashCode", "()I", "jc_tools_zero1", "i32")
	inst(sty, "toString", "()Ljava/lang/String;", "jc_jline_emptyString0", "i64")

	// ParsedLine / Buffer / History methods on interfaces.
	pl := "jdk/internal/org/jline/reader/ParsedLine"
	for _, m := range [][3]string{
		{"word", "()Ljava/lang/String;", "jc_jline_pl_word"},
		{"wordCursor", "()I", "jc_jline_pl_wordCursor"},
		{"wordIndex", "()I", "jc_jline_pl_wordIndex"},
		{"words", "()Ljava/util/List;", "jc_jline_pl_words"},
		{"line", "()Ljava/lang/String;", "jc_jline_pl_line"},
		{"cursor", "()I", "jc_jline_pl_cursor"},
	} {
		ret := "i64"
		if strings.HasSuffix(m[1], ")I") {
			ret = "i32"
		}
		inst(pl, m[0], m[1], m[2], ret)
	}
	ist := "jc/JLineParsedLine"
	inst(ist, "<init>", "(Ljava/lang/String;I)V", "jc_jline_parsed_init", "void", "i64", "i32")
	buf := "jdk/internal/org/jline/reader/Buffer"
	for _, m := range [][3]string{
		{"cursor", "()I", "jc_jline_buf_cursor"},
		{"length", "()I", "jc_jline_buf_length"},
		{"atChar", "(I)I", "jc_jline_buf_atChar"},
		{"currChar", "()I", "jc_jline_buf_currChar"},
		{"prevChar", "()I", "jc_jline_buf_prevChar"},
		{"nextChar", "()I", "jc_jline_buf_nextChar"},
		{"cursor", "(I)Z", "jc_jline_buf_cursor_set"},
		{"move", "(I)I", "jc_jline_buf_move"},
		{"clear", "()Z", "jc_jline_buf_clear"},
		{"backspace", "()Z", "jc_jline_buf_backspace"},
		{"delete", "()Z", "jc_jline_buf_delete"},
		{"substring", "(I)Ljava/lang/String;", "jc_jline_buf_substring"},
		{"substring", "(II)Ljava/lang/String;", "jc_jline_buf_substring2"},
		{"upToCursor", "()Ljava/lang/String;", "jc_jline_buf_upToCursor"},
		{"toString", "()Ljava/lang/String;", "jc_jline_buf_line"},
		{"copy", "()Ljdk/internal/org/jline/reader/Buffer;", "jc_jline_buf_copy"},
		{"copyFrom", "(Ljdk/internal/org/jline/reader/Buffer;)V", "jc_jline_buf_copyFrom"},
		{"zeroOut", "()V", "jc_jline_buf_zeroOut"},
	} {
		ret := "i64"
		if strings.HasSuffix(m[1], ")I") {
			ret = "i32"
		} else if strings.HasSuffix(m[1], ")Z") {
			ret = "i32"
		} else if strings.HasSuffix(m[1], ")V") {
			ret = "void"
		}
		params := descParams(m[1])
		inst(buf, m[0], m[1], m[2], ret, params...)
	}
	ib := "jc/JLineBuffer"
	inst(ib, "<init>", "()V", "jc_jline_buffer_init", "void")
	inst(ib, "write", "(I)V", "jc_jline_buf_write", "void", "i32")
	inst(ib, "write", "(IZ)V", "jc_jline_buf_write", "void", "i32", "i32")
	inst(ib, "write", "(Ljava/lang/CharSequence;)V", "jc_jline_buf_write_seq", "void", "i64")
	inst(ib, "write", "(Ljava/lang/CharSequence;Z)V", "jc_jline_buf_write_seq", "void", "i64", "i32")
	inst(ib, "backspace", "(I)I", "jc_jline_buf_backspace_n", "i32", "i32")
	inst(ib, "delete", "(I)I", "jc_jline_buf_delete_n", "i32", "i32")
	inst(ib, "currChar", "(I)Z", "jc_jline_buf_currChar_set", "i32", "i32")
	inst(ib, "up", "()Z", "jc_jline_false0", "i32")
	inst(ib, "down", "()Z", "jc_jline_false0", "i32")
	inst(ib, "moveXY", "(II)Z", "jc_jline_false0", "i32")
	inst(ib, "substring", "(I)Ljava/lang/String;", "jc_jline_buf_substring", "i64", "i32")
	inst(ib, "substring", "(II)Ljava/lang/String;", "jc_jline_buf_substring2", "i64", "i32", "i32")
	inst(ib, "upToCursor", "()Ljava/lang/String;", "jc_jline_buf_upToCursor", "i64")
	inst(ib, "toString", "()Ljava/lang/String;", "jc_jline_buf_line", "i64")
	inst(ib, "copy", "()Ljdk/internal/org/jline/reader/Buffer;", "jc_jline_buf_copy", "i64")
	inst(ib, "copyFrom", "(Ljdk/internal/org/jline/reader/Buffer;)V", "jc_jline_buf_copyFrom", "void", "i64")
	inst(ib, "zeroOut", "()V", "jc_jline_buf_zeroOut", "void")
	inst(ib, "cursor", "()I", "jc_jline_buf_cursor", "i32")
	inst(ib, "length", "()I", "jc_jline_buf_length", "i32")

	hist := "jdk/internal/org/jline/reader/History"
	for _, m := range [][3]string{
		{"attach", "(Ljdk/internal/org/jline/reader/LineReader;)V", "jc_jline_hist_attach"},
		{"load", "()V", "jc_jline_hist_noop"},
		{"save", "()V", "jc_jline_hist_noop"},
		{"purge", "()V", "jc_jline_hist_noop"},
		{"size", "()I", "jc_jline_hist_size"},
		{"isEmpty", "()Z", "jc_jline_hist_empty"},
		{"index", "()I", "jc_jline_hist_index"},
		{"first", "()I", "jc_jline_hist_first"},
		{"last", "()I", "jc_jline_hist_last"},
		{"get", "(I)Ljava/lang/String;", "jc_jline_hist_get"},
		{"add", "(Ljava/lang/String;)V", "jc_jline_hist_add"},
		{"current", "()Ljava/lang/String;", "jc_jline_hist_current"},
		{"previous", "()Z", "jc_jline_hist_previous"},
		{"next", "()Z", "jc_jline_hist_next"},
		{"moveToFirst", "()Z", "jc_jline_hist_moveToFirst"},
		{"moveToLast", "()Z", "jc_jline_hist_moveToLast"},
		{"moveTo", "(I)Z", "jc_jline_hist_moveTo"},
		{"moveToEnd", "()V", "jc_jline_hist_moveToEnd"},
		{"resetIndex", "()V", "jc_jline_hist_reset"},
		{"iterator", "()Ljava/util/Iterator;", "jc_jline_hist_iterator"},
	} {
		ret := "i64"
		if strings.HasSuffix(m[1], ")I") {
			ret = "i32"
		} else if strings.HasSuffix(m[1], ")Z") {
			ret = "i32"
		} else if strings.HasSuffix(m[1], ")V") {
			ret = "void"
		}
		inst(hist, m[0], m[1], m[2], ret, descParams(m[1])...)
	}
	ih := "jc/JLineHistory"
	inst(ih, "<init>", "()V", "jc_jline_history_init", "void")
	// Some callers invoke add(Instant,String).
	inst(hist, "add", "(Ljava/time/Instant;Ljava/lang/String;)V", "jc_jline_hist_add_time", "void", "i64", "i64")

	// LineReaderBuilder.
	lrb := "jdk/internal/org/jline/reader/LineReaderBuilder"
	stat(lrb, "builder", "()Ljdk/internal/org/jline/reader/LineReaderBuilder;", "jc_jline_lrb_new", "i64")
	for _, m := range [][2]string{
		{"terminal", "(Ljdk/internal/org/jline/terminal/Terminal;)Ljdk/internal/org/jline/reader/LineReaderBuilder;"},
		{"appName", "(Ljava/lang/String;)Ljdk/internal/org/jline/reader/LineReaderBuilder;"},
		{"variables", "(Ljava/util/Map;)Ljdk/internal/org/jline/reader/LineReaderBuilder;"},
		{"variable", "(Ljava/lang/String;Ljava/lang/Object;)Ljdk/internal/org/jline/reader/LineReaderBuilder;"},
		{"option", "(Ljdk/internal/org/jline/reader/LineReader$Option;Z)Ljdk/internal/org/jline/reader/LineReaderBuilder;"},
		{"history", "(Ljdk/internal/org/jline/reader/History;)Ljdk/internal/org/jline/reader/LineReaderBuilder;"},
		{"completer", "(Ljdk/internal/org/jline/reader/Completer;)Ljdk/internal/org/jline/reader/LineReaderBuilder;"},
		{"highlighter", "(Ljdk/internal/org/jline/reader/Highlighter;)Ljdk/internal/org/jline/reader/LineReaderBuilder;"},
		{"parser", "(Ljdk/internal/org/jline/reader/Parser;)Ljdk/internal/org/jline/reader/LineReaderBuilder;"},
		{"expander", "(Ljdk/internal/org/jline/reader/Expander;)Ljdk/internal/org/jline/reader/LineReaderBuilder;"},
		{"completionMatcher", "(Ljdk/internal/org/jline/reader/CompletionMatcher;)Ljdk/internal/org/jline/reader/LineReaderBuilder;"},
	} {
		sym := "jc_jline_lrb_self"
		if m[0] == "terminal" {
			sym = "jc_jline_lrb_terminal"
		} else if m[0] == "appName" {
			sym = "jc_jline_lrb_appName"
		} else if m[0] == "variables" {
			sym = "jc_jline_lrb_variables"
		} else if m[0] == "history" {
			sym = "jc_jline_lrb_history"
		} else if m[0] == "variable" {
			sym = "jc_jline_lrb_variable"
		} else if m[0] == "option" {
			sym = "jc_jline_lrb_option"
		}
		inst(lrb, m[0], m[1], sym, "i64", descParams(m[1])...)
	}
	inst(lrb, "build", "()Ljdk/internal/org/jline/reader/LineReader;", "jc_jline_lrb_build", "i64")

	// LineReader.
	lr := "jdk/internal/org/jline/reader/LineReader"
	inst(lr, "defaultKeyMaps", "()Ljava/util/Map;", "jc_jline_emptyMap", "i64")
	inst(lr, "readLine", "()Ljava/lang/String;", "jc_jline_lr_readLine0", "i64")
	for _, desc := range []string{
		"(Ljava/lang/Character;)Ljava/lang/String;",
		"(Ljava/lang/String;)Ljava/lang/String;",
		"(Ljava/lang/String;Ljava/lang/Character;)Ljava/lang/String;",
		"(Ljava/lang/String;Ljava/lang/Character;Ljava/lang/String;)Ljava/lang/String;",
		"(Ljava/lang/String;Ljava/lang/String;Ljava/lang/Character;Ljava/lang/String;)Ljava/lang/String;",
		"(Ljava/lang/String;Ljava/lang/String;Ljdk/internal/org/jline/reader/MaskingCallback;Ljava/lang/String;)Ljava/lang/String;",
	} {
		sym := "jc_jline_lr_readLine_prompt"
		switch desc {
		case "(Ljava/lang/Character;)Ljava/lang/String;":
			sym = "jc_jline_lr_readLine_char"
		case "(Ljava/lang/String;Ljava/lang/Character;)Ljava/lang/String;":
			sym = "jc_jline_lr_readLine_prompt_char"
		case "(Ljava/lang/String;Ljava/lang/Character;Ljava/lang/String;)Ljava/lang/String;":
			sym = "jc_jline_lr_readLine_prompt_char_null"
		case "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/Character;Ljava/lang/String;)Ljava/lang/String;":
			sym = "jc_jline_lr_readLine_prompt2"
		case "(Ljava/lang/String;Ljava/lang/String;Ljdk/internal/org/jline/reader/MaskingCallback;Ljava/lang/String;)Ljava/lang/String;":
			sym = "jc_jline_lr_readLine_mask"
		}
		inst(lr, "readLine", desc, sym, "i64", descParams(desc)...)
	}
	inst(lr, "printAbove", "(Ljava/lang/String;)V", "jc_jline_lr_printAbove", "void", "i64")
	inst(lr, "printAbove", "(Ljdk/internal/org/jline/utils/AttributedString;)V", "jc_jline_lr_printAbove_attr", "void", "i64")
	inst(lr, "isReading", "()Z", "jc_tools_false1obj", "i32")
	inst(lr, "variable", "(Ljava/lang/String;Ljava/lang/Object;)Ljdk/internal/org/jline/reader/LineReader;", "jc_jline_lr_setVariable_self", "i64", "i64", "i64")
	inst(lr, "option", "(Ljdk/internal/org/jline/reader/LineReader$Option;Z)Ljdk/internal/org/jline/reader/LineReader;", "jc_jline_lr_option_self", "i64", "i64", "i32")
	inst(lr, "callWidget", "(Ljava/lang/String;)V", "jc_jline_noop1", "void", "i64")
	inst(lr, "getVariables", "()Ljava/util/Map;", "jc_jline_lr_variables", "i64")
	inst(lr, "getVariable", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_jline_lr_getVariable", "i64", "i64")
	inst(lr, "setVariable", "(Ljava/lang/String;Ljava/lang/Object;)V", "jc_jline_lr_setVariable", "void", "i64", "i64")
	inst(lr, "isSet", "(Ljdk/internal/org/jline/reader/LineReader$Option;)Z", "jc_jline_lr_isSet", "i32", "i64")
	inst(lr, "setOpt", "(Ljdk/internal/org/jline/reader/LineReader$Option;)V", "jc_jline_lr_setOpt", "void", "i64")
	inst(lr, "unsetOpt", "(Ljdk/internal/org/jline/reader/LineReader$Option;)V", "jc_jline_lr_unsetOpt", "void", "i64")
	inst(lr, "getTerminal", "()Ljdk/internal/org/jline/terminal/Terminal;", "jc_jline_lr_terminal", "i64")
	inst(lr, "getWidgets", "()Ljava/util/Map;", "jc_jline_emptyMap", "i64")
	inst(lr, "getBuiltinWidgets", "()Ljava/util/Map;", "jc_jline_emptyMap", "i64")
	inst(lr, "getBuffer", "()Ljdk/internal/org/jline/reader/Buffer;", "jc_jline_lr_buffer", "i64")
	inst(lr, "getAppName", "()Ljava/lang/String;", "jc_jline_lr_appName", "i64")
	inst(lr, "runMacro", "(Ljava/lang/String;)V", "jc_jline_noop1", "void", "i64")
	inst(lr, "readMouseEvent", "()Ljdk/internal/org/jline/terminal/MouseEvent;", "jc_jline_noargNull", "i64")
	inst(lr, "getHistory", "()Ljdk/internal/org/jline/reader/History;", "jc_jline_lr_history", "i64")
	inst(lr, "getParser", "()Ljdk/internal/org/jline/reader/Parser;", "jc_jline_noargNull", "i64")
	inst(lr, "getHighlighter", "()Ljdk/internal/org/jline/reader/Highlighter;", "jc_jline_noargNull", "i64")
	inst(lr, "getExpander", "()Ljdk/internal/org/jline/reader/Expander;", "jc_jline_noargNull", "i64")
	inst(lr, "getKeyMaps", "()Ljava/util/Map;", "jc_jline_emptyMap", "i64")
	inst(lr, "getKeyMap", "()Ljava/lang/String;", "jc_jline_lr_keyMap", "i64")
	inst(lr, "setKeyMap", "(Ljava/lang/String;)Z", "jc_jline_lr_setKeyMap", "i32", "i64")
	inst(lr, "getKeys", "()Ljdk/internal/org/jline/keymap/KeyMap;", "jc_jline_noargNull", "i64")
	inst(lr, "getParsedLine", "()Ljdk/internal/org/jline/reader/ParsedLine;", "jc_jline_lr_parsedLine", "i64")
	inst(lr, "getSearchTerm", "()Ljava/lang/String;", "jc_jline_null0", "i64")
	inst(lr, "getRegionActive", "()Ljdk/internal/org/jline/reader/LineReader$RegionType;", "jc_jline_lr_region", "i64")
	inst(lr, "getRegionMark", "()I", "jc_tools_zero1", "i32")
	inst(lr, "addCommandsInBuffer", "(Ljava/util/Collection;)V", "jc_jline_noop1", "void", "i64")
	inst(lr, "editAndAddInBuffer", "(Ljava/nio/file/Path;)V", "jc_jline_noop1", "void", "i64")
	inst(lr, "getLastBinding", "()Ljava/lang/String;", "jc_jline_null0", "i64")
	inst(lr, "getTailTip", "()Ljava/lang/String;", "jc_jline_null0", "i64")
	inst(lr, "setTailTip", "(Ljava/lang/String;)V", "jc_jline_noop1", "void", "i64")
	inst(lr, "setAutosuggestion", "(Ljdk/internal/org/jline/reader/LineReader$SuggestionType;)V", "jc_jline_noop1", "void", "i64")
	inst(lr, "getAutosuggestion", "()Ljdk/internal/org/jline/reader/LineReader$SuggestionType;", "jc_jline_lr_suggestion", "i64")
	inst(lr, "zeroOut", "()V", "jc_tools_noop1", "void")

	// Internal LineReader.
	ilr := "jc/JLineLineReader"
	inst(ilr, "<init>", "()V", "jc_jline_lr_init", "void")

	// Candidate.
	cand := "jdk/internal/org/jline/reader/Candidate"
	inst(cand, "<init>", "(Ljava/lang/String;)V", "jc_jline_cand_init1", "void", "i64")
	inst(cand, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Z)V", "jc_jline_cand_init7", "void", "i64", "i64", "i64", "i64", "i64", "i64", "i32")
	inst(cand, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;ZI)V", "jc_jline_cand_init8", "void", "i64", "i64", "i64", "i64", "i64", "i64", "i32", "i32")
	inst(cand, "value", "()Ljava/lang/String;", "jc_jline_cand_value", "i64")
	inst(cand, "displ", "()Ljava/lang/String;", "jc_jline_cand_displ", "i64")
	inst(cand, "group", "()Ljava/lang/String;", "jc_jline_cand_group", "i64")
	inst(cand, "descr", "()Ljava/lang/String;", "jc_jline_cand_descr", "i64")
	inst(cand, "suffix", "()Ljava/lang/String;", "jc_jline_cand_suffix", "i64")
	inst(cand, "key", "()Ljava/lang/String;", "jc_jline_cand_key", "i64")
	inst(cand, "complete", "()Z", "jc_jline_cand_complete", "i32")
	inst(cand, "sort", "()I", "jc_jline_cand_sort", "i32")
	inst(cand, "compareTo", "(Ljdk/internal/org/jline/reader/Candidate;)I", "jc_jline_cand_compare", "i32", "i64")
	inst(cand, "equals", "(Ljava/lang/Object;)Z", "jc_jline_cand_equals", "i32", "i64")
	inst(cand, "hashCode", "()I", "jc_jline_cand_hash", "i32")
	inst(cand, "toString", "()Ljava/lang/String;", "jc_jline_cand_toString", "i64")

	// Exceptions.
	eof := "jdk/internal/org/jline/reader/EndOfFileException"
	inst(eof, "<init>", "()V", "jc_jline_eof_init0", "void")
	inst(eof, "<init>", "(Ljava/lang/String;)V", "jc_jline_eof_init", "void", "i64")
	inst(eof, "<init>", "(Ljava/lang/String;Ljava/lang/Throwable;)V", "jc_jline_eof_init_cause", "void", "i64", "i64")
	inst(eof, "<init>", "(Ljava/lang/Throwable;)V", "jc_jline_eof_init_cause_only", "void", "i64")
	inst(eof, "<init>", "(Ljava/lang/String;Ljava/lang/Throwable;ZZ)V", "jc_jline_eof_init_full", "void", "i64", "i64", "i32", "i32")
	inst(eof, "partialLine", "(Ljava/lang/String;)Ljdk/internal/org/jline/reader/EndOfFileException;", "jc_jline_eof_partial", "i64", "i64")
	inst(eof, "getPartialLine", "()Ljava/lang/String;", "jc_jline_eof_getPartial", "i64")
	uie := "jdk/internal/org/jline/reader/UserInterruptException"
	inst(uie, "<init>", "(Ljava/lang/Throwable;)V", "jc_jline_uie_init_cause", "void", "i64")
	inst(uie, "<init>", "(Ljava/lang/String;)V", "jc_jline_uie_init", "void", "i64")
	inst(uie, "getPartialLine", "()Ljava/lang/String;", "jc_jline_uie_getPartial", "i64")
	se := "jdk/internal/org/jline/reader/SyntaxError"
	inst(se, "<init>", "(IILjava/lang/String;)V", "jc_jline_syntax_init", "void", "i32", "i32", "i64")
	inst(se, "column", "()I", "jc_tools_zero1", "i32")
	inst(se, "line", "()I", "jc_tools_zero1", "i32")

	// Parser parse method.
	parser := "jdk/internal/org/jline/reader/Parser"
	inst(parser, "parse", "(Ljava/lang/String;ILjdk/internal/org/jline/reader/Parser$ParseContext;)Ljdk/internal/org/jline/reader/ParsedLine;", "jc_jline_parser_parse", "i64", "i64", "i32", "i64")
	inst(parser, "parse", "(Ljava/lang/String;I)Ljdk/internal/org/jline/reader/ParsedLine;", "jc_jline_parser_parse2", "i64", "i64", "i32")

	// LineReader$Option extra methods.
	opt := "jdk/internal/org/jline/reader/LineReader$Option"
	inst(opt, "isSet", "(Ljava/util/Map;)Z", "jc_jline_option_isSet", "i32", "i64")
	inst(opt, "isDef", "()Z", "jc_jline_option_isDef", "i32")

	addExtraRuntimeDecl("jc_tools_noop4", "void", "i64", "i64", "i64", "i64")
	addExtraRuntimeDecl("jc_tools_false0", "i32")
	addExtraRuntimeDecl("jc_tools_false1", "i32", "i64")
	addExtraRuntimeDecl("jc_tools_false1obj", "i32", "i64")
	addExtraRuntimeDecl("jc_jline_false0", "i32")
	addExtraRuntimeDecl("jc_jline_false1", "i32", "i64")
	addExtraRuntimeDecl("jc_jline_false1int", "i32", "i32")
	addExtraRuntimeDecl("jc_jline_null0", "i64")
	addExtraRuntimeDecl("jc_jline_noargNull", "i64")
	addExtraRuntimeDecl("jc_jline_null1", "i64", "i64")
	addExtraRuntimeDecl("jc_jline_noop1", "void", "i64", "i64")
	addExtraRuntimeDecl("jc_jline_emptyMap", "i64")
	addExtraRuntimeDecl("jc_jline_emptyString0", "i64")
	addExtraRuntimeDecl("jc_jline_hist_noop", "void", "i64")
}

func descParams(desc string) []string {
	var out []string
	i := 1
	for i < len(desc) && desc[i] != ')' {
		switch desc[i] {
		case 'Z', 'B', 'C', 'S', 'I':
			out = append(out, "i32")
			i++
		case 'J', 'D':
			out = append(out, "i64")
			i++
		case 'F':
			out = append(out, "i64")
			i++
		case 'L':
			j := i
			for j < len(desc) && desc[j] != ';' {
				j++
			}
			out = append(out, "i64")
			i = j + 1
		case '[':
			j := i
			for j < len(desc) && desc[j] == '[' {
				j++
			}
			if j < len(desc) && desc[j] == 'L' {
				for j < len(desc) && desc[j] != ';' {
					j++
				}
				j++
			} else {
				j++
			}
			out = append(out, "i64")
			i = j
		default:
			i++
		}
	}
	return out
}
