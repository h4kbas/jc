package compile

import (
	"fmt"
	"strings"
)

// Runtime-backed java.compiler (javax.tools, javax.annotation.processing,
// javax.lang.model and jdk.compiler) support. The heavy lifting lives in
// runtime/jc_javac.c, which shells out to the host javac for actual
// compilation/annotation processing and implements the surrounding tool APIs.

func init() {
	for name, def := range map[string]builtinDef{
		"javax/tools/Tool": {Name: "javax/tools/Tool", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/tools/OptionChecker": {Name: "javax/tools/OptionChecker", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"isSupportedOption", "(Ljava/lang/String;)I"}}},
		"javax/tools/JavaCompiler": {Name: "javax/tools/JavaCompiler", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"run", "(Ljava/io/InputStream;Ljava/io/OutputStream;Ljava/io/OutputStream;[Ljava/lang/String;)I"},
				{"getTask", "(Ljava/io/Writer;Ljavax/tools/JavaFileManager;Ljavax/tools/DiagnosticListener;Ljava/lang/Iterable;Ljava/lang/Iterable;Ljava/lang/Iterable;)Ljavax/tools/JavaCompiler$CompilationTask;"},
				{"getStandardFileManager", "(Ljavax/tools/DiagnosticListener;Ljava/util/Locale;Ljava/nio/charset/Charset;)Ljavax/tools/StandardJavaFileManager;"},
				{"isSupportedOption", "(Ljava/lang/String;)I"},
				{"getSourceVersions", "()Ljava/util/Set;"},
				{"name", "()Ljava/lang/String;"},
			}},
		"javax/tools/JavaCompiler$CompilationTask": {Name: "javax/tools/JavaCompiler$CompilationTask", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"call", "()Ljava/lang/Boolean;"},
				{"setProcessors", "(Ljava/lang/Iterable;)V"},
				{"addModules", "(Ljava/lang/Iterable;)V"},
				{"setLocale", "(Ljava/util/Locale;)V"},
			}},
		"javax/tools/DocumentationTool": {Name: "javax/tools/DocumentationTool", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"run", "(Ljava/io/InputStream;Ljava/io/OutputStream;Ljava/io/OutputStream;[Ljava/lang/String;)I"},
				{"getTask", "(Ljava/io/Writer;Ljavax/tools/JavaFileManager;Ljavax/tools/DiagnosticListener;Ljava/lang/Class;Ljava/lang/Iterable;Ljava/lang/Iterable;)Ljavax/tools/DocumentationTool$DocumentationTask;"},
				{"isSupportedOption", "(Ljava/lang/String;)I"}, {"getSourceVersions", "()Ljava/util/Set;"},
				{"name", "()Ljava/lang/String;"},
			}},
		"javax/tools/DocumentationTool$DocumentationTask": {Name: "javax/tools/DocumentationTool$DocumentationTask", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"call", "()Ljava/lang/Boolean;"}, {"setProcessors", "(Ljava/lang/Iterable;)V"}, {"setLocale", "(Ljava/util/Locale;)V"}}},
		"jdk/javadoc/internal/api/JavadocTool": {Name: "jdk/javadoc/internal/api/JavadocTool", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"run", "(Ljava/io/InputStream;Ljava/io/OutputStream;Ljava/io/OutputStream;[Ljava/lang/String;)I"},
				{"getTask", "(Ljava/io/Writer;Ljavax/tools/JavaFileManager;Ljavax/tools/DiagnosticListener;Ljava/lang/Class;Ljava/lang/Iterable;Ljava/lang/Iterable;)Ljavax/tools/DocumentationTool$DocumentationTask;"},
				{"isSupportedOption", "(Ljava/lang/String;)I"}, {"getSourceVersions", "()Ljava/util/Set;"},
				{"name", "()Ljava/lang/String;"},
			}},
		"com/sun/source/util/JavacTask": {Name: "com/sun/source/util/JavacTask", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"call", "()Ljava/lang/Boolean;"},
				{"setProcessors", "(Ljava/lang/Iterable;)V"},
				{"addModules", "(Ljava/lang/Iterable;)V"},
				{"setLocale", "(Ljava/util/Locale;)V"},
				{"parse", "()Ljava/lang/Iterable;"},
				{"analyze", "()Ljava/lang/Iterable;"},
				{"generate", "()Ljava/lang/Iterable;"},
				{"getElements", "()Ljavax/lang/model/util/Elements;"},
				{"getTypes", "()Ljavax/lang/model/util/Types;"},
				{"getTaskListeners", "()Ljava/lang/Iterable;"},
				{"addTaskListener", "(Lcom/sun/source/util/TaskListener;)V"},
			}},
		"com/sun/tools/javac/api/JavacTool": {Name: "com/sun/tools/javac/api/JavacTool", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"run", "(Ljava/io/InputStream;Ljava/io/OutputStream;Ljava/io/OutputStream;[Ljava/lang/String;)I"},
				{"getTask", "(Ljava/io/Writer;Ljavax/tools/JavaFileManager;Ljavax/tools/DiagnosticListener;Ljava/lang/Iterable;Ljava/lang/Iterable;Ljava/lang/Iterable;)Ljavax/tools/JavaCompiler$CompilationTask;"},
				{"getStandardFileManager", "(Ljavax/tools/DiagnosticListener;Ljava/util/Locale;Ljava/nio/charset/Charset;)Ljavax/tools/StandardJavaFileManager;"},
				{"isSupportedOption", "(Ljava/lang/String;)I"},
				{"getSourceVersions", "()Ljava/util/Set;"},
				{"name", "()Ljava/lang/String;"},
			}},
		"com/sun/tools/javac/api/JavacTaskImpl": {Name: "com/sun/tools/javac/api/JavacTaskImpl", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"call", "()Ljava/lang/Boolean;"},
				{"setProcessors", "(Ljava/lang/Iterable;)V"},
				{"addModules", "(Ljava/lang/Iterable;)V"},
				{"setLocale", "(Ljava/util/Locale;)V"},
				{"parse", "()Ljava/lang/Iterable;"},
				{"analyze", "()Ljava/lang/Iterable;"},
				{"generate", "()Ljava/lang/Iterable;"},
				{"getElements", "()Ljavax/lang/model/util/Elements;"},
				{"getTypes", "()Ljavax/lang/model/util/Types;"},
				{"getTaskListeners", "()Ljava/lang/Iterable;"},
				{"addTaskListener", "(Lcom/sun/source/util/TaskListener;)V"},
			}},
		"com/sun/tools/javac/file/JavacFileManager": {Name: "com/sun/tools/javac/file/JavacFileManager", Super: "java/lang/Object", Size: 16},
		"com/sun/tools/javac/Main":                  {Name: "com/sun/tools/javac/Main", Super: "java/lang/Object", Size: 8},
		"com/sun/tools/javac/api/JavacTool$1":       {Name: "com/sun/tools/javac/api/JavacTool$1", Super: "java/lang/Object", Size: 16},
		"com/sun/tools/javac/api/JavacTaskImpl$1":   {Name: "com/sun/tools/javac/api/JavacTaskImpl$1", Super: "java/lang/Object", Size: 16},

		"javax/tools/FileObject": {Name: "javax/tools/FileObject", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"toUri", "()Ljava/net/URI;"}, {"getName", "()Ljava/lang/String;"},
				{"openInputStream", "()Ljava/io/InputStream;"}, {"openOutputStream", "()Ljava/io/OutputStream;"},
				{"openReader", "(Z)Ljava/io/Reader;"}, {"getCharContent", "(Z)Ljava/lang/CharSequence;"},
				{"openWriter", "()Ljava/io/Writer;"}, {"getLastModified", "()J"}, {"delete", "()Z"},
			}},
		"javax/tools/JavaFileObject": {Name: "javax/tools/JavaFileObject", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"toUri", "()Ljava/net/URI;"}, {"getName", "()Ljava/lang/String;"},
				{"openInputStream", "()Ljava/io/InputStream;"}, {"openOutputStream", "()Ljava/io/OutputStream;"},
				{"openReader", "(Z)Ljava/io/Reader;"}, {"getCharContent", "(Z)Ljava/lang/CharSequence;"},
				{"openWriter", "()Ljava/io/Writer;"}, {"getLastModified", "()J"}, {"delete", "()Z"},
				{"getKind", "()Ljavax/tools/JavaFileObject$Kind;"},
				{"isNameCompatible", "(Ljava/lang/String;Ljavax/tools/JavaFileObject$Kind;)Z"},
				{"getNestingKind", "()Ljavax/lang/model/element/NestingKind;"},
				{"getAccessLevel", "()Ljavax/lang/model/element/Modifier;"},
			}},
		"javax/tools/SimpleJavaFileObject": {Name: "javax/tools/SimpleJavaFileObject", Super: "java/lang/Object", Size: 24,
			Fields: map[string]int{
				"uriLjava/net/URI;":                     8,
				"kindLjavax/tools/JavaFileObject$Kind;": 16,
			},
			Methods: [][2]string{
				{"toUri", "()Ljava/net/URI;"}, {"getName", "()Ljava/lang/String;"},
				{"openInputStream", "()Ljava/io/InputStream;"}, {"openOutputStream", "()Ljava/io/OutputStream;"},
				{"openReader", "(Z)Ljava/io/Reader;"}, {"getCharContent", "(Z)Ljava/lang/CharSequence;"},
				{"openWriter", "()Ljava/io/Writer;"}, {"getLastModified", "()J"}, {"delete", "()Z"},
				{"getKind", "()Ljavax/tools/JavaFileObject$Kind;"},
				{"isNameCompatible", "(Ljava/lang/String;Ljavax/tools/JavaFileObject$Kind;)Z"},
				{"getNestingKind", "()Ljavax/lang/model/element/NestingKind;"},
				{"getAccessLevel", "()Ljavax/lang/model/element/Modifier;"},
			}},
		"javax/tools/ForwardingFileObject": {Name: "javax/tools/ForwardingFileObject", Super: "java/lang/Object", Size: 16,
			Fields: map[string]int{"fileObjectLjavax/tools/FileObject;": 8}},
		"com/sun/tools/javac/file/RegularFileObject": {Name: "com/sun/tools/javac/file/RegularFileObject", Super: "javax/tools/SimpleJavaFileObject", Size: 24},
		"javax/tools/ForwardingJavaFileObject":       {Name: "javax/tools/ForwardingJavaFileObject", Super: "javax/tools/ForwardingFileObject", Size: 16},
		"javax/tools/JavaFileObject$Kind": {Name: "javax/tools/JavaFileObject$Kind", Super: "java/lang/Enum", Size: 32,
			Fields: map[string]int{"extensionLjava/lang/String;": 24}},
		"javax/tools/JavaFileManager": {Name: "javax/tools/JavaFileManager", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getClassLoader", "(Ljavax/tools/JavaFileManager$Location;)Ljava/lang/ClassLoader;"},
				{"list", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljava/util/Set;Z)Ljava/lang/Iterable;"},
				{"inferBinaryName", "(Ljavax/tools/JavaFileManager$Location;Ljavax/tools/JavaFileObject;)Ljava/lang/String;"},
				{"isSameFile", "(Ljavax/tools/FileObject;Ljavax/tools/FileObject;)Z"},
				{"handleOption", "(Ljava/lang/String;Ljava/util/Iterator;)Z"},
				{"hasLocation", "(Ljavax/tools/JavaFileManager$Location;)Z"},
				{"getJavaFileForInput", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljavax/tools/JavaFileObject$Kind;)Ljavax/tools/JavaFileObject;"},
				{"getJavaFileForOutput", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljavax/tools/JavaFileObject$Kind;Ljavax/tools/FileObject;)Ljavax/tools/JavaFileObject;"},
				{"getFileForInput", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljava/lang/String;)Ljavax/tools/FileObject;"},
				{"getFileForOutput", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljava/lang/String;Ljavax/tools/FileObject;)Ljavax/tools/FileObject;"},
				{"flush", "()V"}, {"close", "()V"},
				{"isSupportedOption", "(Ljava/lang/String;)I"},
				{"contains", "(Ljavax/tools/JavaFileManager$Location;Ljavax/tools/FileObject;)Z"},
			}},
		"javax/tools/JavaFileManager$Location": {Name: "javax/tools/JavaFileManager$Location", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getName", "()Ljava/lang/String;"}, {"isOutputLocation", "()Z"}}},
		"javax/tools/StandardJavaFileManager": {Name: "javax/tools/StandardJavaFileManager", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"isSameFile", "(Ljavax/tools/FileObject;Ljavax/tools/FileObject;)Z"},
				{"getJavaFileObjectsFromFiles", "(Ljava/lang/Iterable;)Ljava/lang/Iterable;"},
				{"getJavaFileObjectsFromPaths", "(Ljava/util/Collection;)Ljava/lang/Iterable;"},
				{"getJavaFileObjectsFromPaths", "(Ljava/lang/Iterable;)Ljava/lang/Iterable;"},
				{"getJavaFileObjects", "([Ljava/io/File;)Ljava/lang/Iterable;"},
				{"getJavaFileObjects", "([Ljava/nio/file/Path;)Ljava/lang/Iterable;"},
				{"getJavaFileObjectsFromStrings", "(Ljava/lang/Iterable;)Ljava/lang/Iterable;"},
				{"getJavaFileObjects", "([Ljava/lang/String;)Ljava/lang/Iterable;"},
				{"setLocation", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/Iterable;)V"},
				{"setLocationFromPaths", "(Ljavax/tools/JavaFileManager$Location;Ljava/util/Collection;)V"},
				{"getLocation", "(Ljavax/tools/JavaFileManager$Location;)Ljava/lang/Iterable;"},
				{"getLocationAsPaths", "(Ljavax/tools/JavaFileManager$Location;)Ljava/lang/Iterable;"},
				{"getClassLoader", "(Ljavax/tools/JavaFileManager$Location;)Ljava/lang/ClassLoader;"},
				{"list", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljava/util/Set;Z)Ljava/lang/Iterable;"},
				{"inferBinaryName", "(Ljavax/tools/JavaFileManager$Location;Ljavax/tools/JavaFileObject;)Ljava/lang/String;"},
				{"handleOption", "(Ljava/lang/String;Ljava/util/Iterator;)Z"},
				{"hasLocation", "(Ljavax/tools/JavaFileManager$Location;)Z"},
				{"getJavaFileForInput", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljavax/tools/JavaFileObject$Kind;)Ljavax/tools/JavaFileObject;"},
				{"getJavaFileForOutput", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljavax/tools/JavaFileObject$Kind;Ljavax/tools/FileObject;)Ljavax/tools/JavaFileObject;"},
				{"getFileForInput", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljava/lang/String;)Ljavax/tools/FileObject;"},
				{"getFileForOutput", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljava/lang/String;Ljavax/tools/FileObject;)Ljavax/tools/FileObject;"},
				{"flush", "()V"}, {"close", "()V"},
				{"isSupportedOption", "(Ljava/lang/String;)I"},
			}},
		"javax/tools/ForwardingJavaFileManager": {Name: "javax/tools/ForwardingJavaFileManager", Super: "java/lang/Object", Size: 16,
			Fields: map[string]int{"fileManagerLjavax/tools/JavaFileManager;": 8}},
		"javax/tools/StandardLocation": {Name: "javax/tools/StandardLocation", Super: "java/lang/Enum", Size: 24},
		"javax/tools/Diagnostic": {Name: "javax/tools/Diagnostic", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getKind", "()Ljavax/tools/Diagnostic$Kind;"}, {"getSource", "()Ljava/lang/Object;"},
				{"getPosition", "()J"}, {"getStartPosition", "()J"}, {"getEndPosition", "()J"},
				{"getLineNumber", "()J"}, {"getColumnNumber", "()J"},
				{"getCode", "()Ljava/lang/String;"},
				{"getMessage", "(Ljava/util/Locale;)Ljava/lang/String;"},
			}},
		"javax/tools/Diagnostic$Kind": {Name: "javax/tools/Diagnostic$Kind", Super: "java/lang/Enum", Size: 24},
		"javax/tools/DiagnosticListener": {Name: "javax/tools/DiagnosticListener", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"report", "(Ljavax/tools/Diagnostic;)V"}}},
		"javax/tools/DiagnosticCollector":      {Name: "javax/tools/DiagnosticCollector", Super: "java/lang/Object", Size: 16},
		"jc/CompilerDiagnostic":                {Name: "jc/CompilerDiagnostic", Super: "java/lang/Object", Size: 16},
		"javax/lang/model/SourceVersion":       {Name: "javax/lang/model/SourceVersion", Super: "java/lang/Enum", Size: 24},
		"javax/lang/model/element/NestingKind": {Name: "javax/lang/model/element/NestingKind", Super: "java/lang/Enum", Size: 24},
		"javax/lang/model/element/Modifier":    {Name: "javax/lang/model/element/Modifier", Super: "java/lang/Enum", Size: 24},

		// javax.annotation.processing
		"javax/annotation/processing/Processor": {Name: "javax/annotation/processing/Processor", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getSupportedOptions", "()Ljava/util/Set;"},
				{"getSupportedAnnotationTypes", "()Ljava/util/Set;"},
				{"getSupportedSourceVersion", "()Ljavax/lang/model/SourceVersion;"},
				{"init", "(Ljavax/annotation/processing/ProcessingEnvironment;)V"},
				{"process", "(Ljava/util/Set;Ljavax/annotation/processing/RoundEnvironment;)Z"},
				{"getCompletions", "(Ljavax/lang/model/element/Element;Ljavax/lang/model/element/AnnotationMirror;Ljavax/lang/model/element/ExecutableElement;Ljava/lang/String;)Ljava/lang/Iterable;"},
			}},
		"javax/annotation/processing/AbstractProcessor": {Name: "javax/annotation/processing/AbstractProcessor", Super: "java/lang/Object", Size: 16,
			Fields: map[string]int{"processingEnvLjavax/annotation/processing/ProcessingEnvironment;": 8},
			Methods: [][2]string{
				{"getSupportedOptions", "()Ljava/util/Set;"},
				{"getSupportedAnnotationTypes", "()Ljava/util/Set;"},
				{"getSupportedSourceVersion", "()Ljavax/lang/model/SourceVersion;"},
				{"init", "(Ljavax/annotation/processing/ProcessingEnvironment;)V"},
				{"process", "(Ljava/util/Set;Ljavax/annotation/processing/RoundEnvironment;)Z"},
				{"getCompletions", "(Ljavax/lang/model/element/Element;Ljavax/lang/model/element/AnnotationMirror;Ljavax/lang/model/element/ExecutableElement;Ljava/lang/String;)Ljava/lang/Iterable;"},
				{"isInitialized", "()Z"},
			}},
		"javax/annotation/processing/ProcessingEnvironment": {Name: "javax/annotation/processing/ProcessingEnvironment", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/annotation/processing/RoundEnvironment":      {Name: "javax/annotation/processing/RoundEnvironment", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/annotation/processing/Messager":              {Name: "javax/annotation/processing/Messager", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/annotation/processing/Filer":                 {Name: "javax/annotation/processing/Filer", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/annotation/processing/FilerException":        {Name: "javax/annotation/processing/FilerException", Super: "java/io/IOException", Size: 24},
		"javax/annotation/processing/Completion":            {Name: "javax/annotation/processing/Completion", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/annotation/processing/Completions":           {Name: "javax/annotation/processing/Completions", Super: "java/lang/Object", Size: 8},
		"javax/annotation/processing/SupportedAnnotationTypes": {Name: "javax/annotation/processing/SupportedAnnotationTypes", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"value", "()[Ljava/lang/String;"}}},
		"javax/annotation/processing/SupportedOptions": {Name: "javax/annotation/processing/SupportedOptions", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"value", "()[Ljava/lang/String;"}}},
		"javax/annotation/processing/SupportedSourceVersion": {Name: "javax/annotation/processing/SupportedSourceVersion", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"value", "()Ljavax/lang/model/SourceVersion;"}}},

		// javax.lang.model essentials (annotation processor compile surface)
		"javax/lang/model/element/Element":              {Name: "javax/lang/model/element/Element", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/element/TypeElement":          {Name: "javax/lang/model/element/TypeElement", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/element/ExecutableElement":    {Name: "javax/lang/model/element/ExecutableElement", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/element/VariableElement":      {Name: "javax/lang/model/element/VariableElement", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/element/PackageElement":       {Name: "javax/lang/model/element/PackageElement", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/element/TypeParameterElement": {Name: "javax/lang/model/element/TypeParameterElement", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/element/AnnotationMirror":     {Name: "javax/lang/model/element/AnnotationMirror", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/element/AnnotationValue":      {Name: "javax/lang/model/element/AnnotationValue", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/element/ElementKind":          {Name: "javax/lang/model/element/ElementKind", Super: "java/lang/Enum", Size: 24},
		"javax/lang/model/element/Name":                 {Name: "javax/lang/model/element/Name", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/type/TypeMirror":              {Name: "javax/lang/model/type/TypeMirror", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/type/TypeKind":                {Name: "javax/lang/model/type/TypeKind", Super: "java/lang/Enum", Size: 24},
		"javax/lang/model/type/DeclaredType":            {Name: "javax/lang/model/type/DeclaredType", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/type/ArrayType":               {Name: "javax/lang/model/type/ArrayType", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/type/PrimitiveType":           {Name: "javax/lang/model/type/PrimitiveType", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/type/TypeVariable":            {Name: "javax/lang/model/type/TypeVariable", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/type/WildcardType":            {Name: "javax/lang/model/type/WildcardType", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/type/NoType":                  {Name: "javax/lang/model/type/NoType", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/type/ErrorType":               {Name: "javax/lang/model/type/ErrorType", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/type/IntersectionType":        {Name: "javax/lang/model/type/IntersectionType", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/type/UnionType":               {Name: "javax/lang/model/type/UnionType", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/type/ExecutableType":          {Name: "javax/lang/model/type/ExecutableType", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/type/ReferenceType":           {Name: "javax/lang/model/type/ReferenceType", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/type/NullType":                {Name: "javax/lang/model/type/NullType", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/util/Elements":                {Name: "javax/lang/model/util/Elements", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/util/Types":                   {Name: "javax/lang/model/util/Types", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/util/ElementFilter":           {Name: "javax/lang/model/util/ElementFilter", Super: "java/lang/Object", Size: 8},
		"com/sun/source/util/Trees":                     {Name: "com/sun/source/util/Trees", Super: "java/lang/Object", Size: 16},
		"com/sun/source/util/TaskListener": {Name: "com/sun/source/util/TaskListener", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"started", "(Lcom/sun/source/util/TaskEvent;)V"}, {"finished", "(Lcom/sun/source/util/TaskEvent;)V"}}},
		"com/sun/source/util/TaskEvent":                             {Name: "com/sun/source/util/TaskEvent", Super: "java/lang/Object", Size: 16},
		"com/sun/source/tree/Tree":                                  {Name: "com/sun/source/tree/Tree", Super: "java/lang/Object", IsIface: true, Size: 8},
		"com/sun/source/tree/CompilationUnitTree":                   {Name: "com/sun/source/tree/CompilationUnitTree", Super: "java/lang/Object", IsIface: true, Size: 8},
		"com/sun/source/tree/ClassTree":                             {Name: "com/sun/source/tree/ClassTree", Super: "java/lang/Object", IsIface: true, Size: 8},
		"com/sun/source/tree/MethodTree":                            {Name: "com/sun/source/tree/MethodTree", Super: "java/lang/Object", IsIface: true, Size: 8},
		"com/sun/source/tree/VariableTree":                          {Name: "com/sun/source/tree/VariableTree", Super: "java/lang/Object", IsIface: true, Size: 8},
		"com/sun/source/tree/ExpressionTree":                        {Name: "com/sun/source/tree/ExpressionTree", Super: "java/lang/Object", IsIface: true, Size: 8},
		"com/sun/source/tree/StatementTree":                         {Name: "com/sun/source/tree/StatementTree", Super: "java/lang/Object", IsIface: true, Size: 8},
		"com/sun/tools/javac/processing/JavacProcessingEnvironment": {Name: "com/sun/tools/javac/processing/JavacProcessingEnvironment", Super: "java/lang/Object", Size: 16},
		"com/sun/tools/javac/util/Context":                          {Name: "com/sun/tools/javac/util/Context", Super: "java/lang/Object", Size: 16},
		"com/sun/tools/javac/util/Log":                              {Name: "com/sun/tools/javac/util/Log", Super: "java/lang/Object", Size: 16},
	} {
		builtinDefs[name] = def
	}

	// Interface inheritance for the tool surface.
	builtinIfaces["javax/tools/JavaCompiler"] = []string{"javax/tools/Tool", "javax/tools/OptionChecker"}
	builtinIfaces["javax/tools/JavaCompiler$CompilationTask"] = []string{"java/util/concurrent/Callable"}
	builtinIfaces["javax/tools/DocumentationTool"] = []string{"javax/tools/Tool", "javax/tools/OptionChecker"}
	builtinIfaces["javax/tools/DocumentationTool$DocumentationTask"] = []string{"javax/tools/JavaCompiler$CompilationTask", "java/util/concurrent/Callable"}
	builtinIfaces["jdk/javadoc/internal/api/JavadocTool"] = []string{"javax/tools/DocumentationTool", "javax/tools/Tool", "javax/tools/OptionChecker"}
	builtinIfaces["com/sun/source/util/JavacTask"] = []string{"javax/tools/JavaCompiler$CompilationTask"}
	builtinIfaces["com/sun/tools/javac/api/JavacTool"] = []string{"javax/tools/JavaCompiler", "javax/tools/OptionChecker", "javax/tools/Tool"}
	builtinIfaces["com/sun/tools/javac/api/JavacTaskImpl"] = []string{"javax/tools/JavaCompiler$CompilationTask", "javax/tools/DocumentationTool$DocumentationTask", "com/sun/source/util/JavacTask", "java/util/concurrent/Callable"}
	builtinIfaces["com/sun/tools/javac/file/JavacFileManager"] = []string{"javax/tools/StandardJavaFileManager", "javax/tools/JavaFileManager", "java/io/Closeable", "java/io/Flushable", "javax/tools/OptionChecker"}
	builtinIfaces["javax/tools/StandardJavaFileManager"] = []string{"javax/tools/JavaFileManager", "java/io/Closeable", "java/io/Flushable", "javax/tools/OptionChecker"}
	builtinIfaces["javax/tools/ForwardingJavaFileManager"] = []string{"javax/tools/JavaFileManager", "java/io/Closeable", "java/io/Flushable", "javax/tools/OptionChecker"}
	builtinIfaces["javax/tools/JavaFileManager"] = []string{"java/io/Closeable", "java/io/Flushable", "javax/tools/OptionChecker"}
	builtinIfaces["javax/tools/JavaFileObject"] = []string{"javax/tools/FileObject"}
	builtinIfaces["javax/tools/SimpleJavaFileObject"] = []string{"javax/tools/JavaFileObject", "javax/tools/FileObject"}
	builtinIfaces["javax/tools/ForwardingJavaFileObject"] = []string{"javax/tools/JavaFileObject", "javax/tools/FileObject"}
	builtinIfaces["com/sun/tools/javac/file/RegularFileObject"] = []string{"javax/tools/JavaFileObject", "javax/tools/FileObject"}
	builtinIfaces["javax/tools/StandardLocation"] = []string{"javax/tools/JavaFileManager$Location"}
	builtinIfaces["javax/tools/DiagnosticCollector"] = []string{"javax/tools/DiagnosticListener"}
	builtinIfaces["jc/CompilerDiagnostic"] = []string{"javax/tools/Diagnostic"}
	builtinIfaces["javax/annotation/processing/AbstractProcessor"] = []string{"javax/annotation/processing/Processor"}
	builtinIfaces["javax/lang/model/element/TypeElement"] = []string{"javax/lang/model/element/Element"}
	builtinIfaces["javax/lang/model/element/ExecutableElement"] = []string{"javax/lang/model/element/Element"}
	builtinIfaces["javax/lang/model/element/VariableElement"] = []string{"javax/lang/model/element/Element"}
	builtinIfaces["javax/lang/model/element/PackageElement"] = []string{"javax/lang/model/element/Element"}
	builtinIfaces["javax/lang/model/element/TypeParameterElement"] = []string{"javax/lang/model/element/Element"}
	builtinIfaces["javax/lang/model/element/Name"] = []string{"java/lang/CharSequence"}
	builtinIfaces["javax/lang/model/type/DeclaredType"] = []string{"javax/lang/model/type/TypeMirror"}
	builtinIfaces["javax/lang/model/type/ArrayType"] = []string{"javax/lang/model/type/TypeMirror"}
	builtinIfaces["javax/lang/model/type/PrimitiveType"] = []string{"javax/lang/model/type/TypeMirror"}
	builtinIfaces["javax/lang/model/type/TypeVariable"] = []string{"javax/lang/model/type/TypeMirror"}
	builtinIfaces["javax/lang/model/type/WildcardType"] = []string{"javax/lang/model/type/TypeMirror"}
	builtinIfaces["javax/lang/model/type/NoType"] = []string{"javax/lang/model/type/TypeMirror"}
	builtinIfaces["javax/lang/model/type/ErrorType"] = []string{"javax/lang/model/type/DeclaredType"}
	builtinIfaces["javax/lang/model/type/IntersectionType"] = []string{"javax/lang/model/type/TypeMirror"}
	builtinIfaces["javax/lang/model/type/UnionType"] = []string{"javax/lang/model/type/TypeMirror"}
	builtinIfaces["javax/lang/model/type/ExecutableType"] = []string{"javax/lang/model/type/TypeMirror"}
	builtinIfaces["javax/lang/model/type/ReferenceType"] = []string{"javax/lang/model/type/TypeMirror"}
	builtinIfaces["javax/lang/model/type/NullType"] = []string{"javax/lang/model/type/TypeMirror"}

	// Annotation metadata for processor annotations.
	builtinAnnoTypes["javax/annotation/processing/SupportedAnnotationTypes"] = builtinAnnoType{
		retention: retentionRuntime,
		elems:     []builtinAnnoElem{{"value", "[Ljava/lang/String;"}}}
	builtinAnnoTypes["javax/annotation/processing/SupportedOptions"] = builtinAnnoType{
		retention: retentionRuntime,
		elems:     []builtinAnnoElem{{"value", "[Ljava/lang/String;"}}}
	builtinAnnoTypes["javax/annotation/processing/SupportedSourceVersion"] = builtinAnnoType{
		retention: retentionRuntime,
		elems:     []builtinAnnoElem{{"value", "Ljavax/lang/model/SourceVersion;"}}}

	// Enum constants exposed as intrinsic-backed static fields.
	for i, n := range []string{
		"CLASS_OUTPUT", "SOURCE_OUTPUT", "CLASS_PATH", "SOURCE_PATH",
		"ANNOTATION_PROCESSOR_PATH", "ANNOTATION_PROCESSOR_MODULE_PATH",
		"PLATFORM_CLASS_PATH", "NATIVE_HEADER_OUTPUT", "MODULE_SOURCE_PATH",
		"UPGRADE_MODULE_PATH", "SYSTEM_MODULES", "MODULE_PATH", "PATCH_MODULE_PATH",
	} {
		staticKinds["javax/tools/StandardLocation."+n] = fmt.Sprintf("stdloc_%d", i)
	}
	for i, n := range []string{"SOURCE", "CLASS", "HTML", "OTHER"} {
		staticKinds["javax/tools/JavaFileObject$Kind."+n] = fmt.Sprintf("jfo_kind_%d", i)
	}
	for i, n := range []string{"ERROR", "WARNING", "MANDATORY_WARNING", "NOTE", "OTHER"} {
		staticKinds["javax/tools/Diagnostic$Kind."+n] = fmt.Sprintf("diag_kind_%d", i)
	}
	for i := 0; i <= 21; i++ {
		staticKinds[fmt.Sprintf("javax/lang/model/SourceVersion.RELEASE_%d", i)] = fmt.Sprintf("srcver_%d", i)
	}
	builtinEnumNames["javax/lang/model/SourceVersion"] = func() []string {
		out := make([]string, 22)
		for i := range out {
			out[i] = fmt.Sprintf("RELEASE_%d", i)
		}
		return out
	}()
	for i, n := range []string{
		"PUBLIC", "PROTECTED", "PRIVATE", "ABSTRACT", "STATIC", "FINAL",
		"TRANSIENT", "VOLATILE", "SYNCHRONIZED", "NATIVE", "STRICTFP",
		"DEFAULT", "SEALED", "NON_SEALED",
	} {
		staticKinds["javax/lang/model/element/Modifier."+n] = fmt.Sprintf("modifier_%d", i)
	}
	for i, n := range []string{"TOP_LEVEL", "MEMBER", "LOCAL", "ANONYMOUS"} {
		staticKinds["javax/lang/model/element/NestingKind."+n] = fmt.Sprintf("nesting_%d", i)
	}

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		intrinsics[intKey(owner, name, desc)] = in
	}
	reg := func(owner, name, desc, sym, ret string, instance bool, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, Instance: instance})
	}
	disp := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Dispatch: sym, Ret: ret, Params: params, Instance: true})
	}

	// ToolProvider / JavacTool / javac Main.
	compilerReq := []string{
		"javax/tools/JavaCompiler", "javax/tools/JavaCompiler$CompilationTask",
		"javax/tools/StandardJavaFileManager", "javax/tools/JavaFileObject",
		"javax/tools/JavaFileManager", "javax/tools/Diagnostic",
		"javax/tools/Diagnostic$Kind", "javax/tools/DiagnosticListener",
		"javax/tools/DiagnosticCollector", "javax/tools/StandardLocation",
		"javax/tools/JavaFileObject$Kind", "javax/tools/SimpleJavaFileObject",
		"javax/tools/ForwardingFileObject", "javax/tools/ForwardingJavaFileObject",
		"javax/tools/ForwardingJavaFileManager", "jc/CompilerDiagnostic",
		"javax/lang/model/SourceVersion", "javax/lang/model/element/NestingKind",
		"javax/lang/model/element/Modifier", "java/net/URI", "java/io/File",
		"java/util/ArrayList", "java/util/LinkedHashSet", "java/util/HashMap",
		"java/util/Arrays", "java/util/Map", "java/lang/Boolean", "java/lang/Integer",
		"java/nio/charset/Charset", "java/util/Set",
		"com/sun/tools/javac/api/JavacTool", "com/sun/tools/javac/api/JavacTaskImpl",
		"com/sun/tools/javac/file/RegularFileObject",
		"jdk/javadoc/internal/api/JavadocTool", "javax/tools/DocumentationTool",
		"javax/tools/DocumentationTool$DocumentationTask",
		"com/sun/tools/javac/file/JavacFileManager",
		"com/sun/source/util/JavacTask", "com/sun/source/util/Trees",
		"javax/lang/model/util/Elements", "javax/lang/model/util/Types",
		"java/io/ByteArrayInputStream", "java/io/StringReader", "java/io/FileReader",
		"java/io/FileWriter", "java/io/FileOutputStream", "java/lang/Boolean",
		"java/nio/file/Path", "java/util/Iterator", "java/lang/Iterable",
		"jc/NameImpl", "jc/TypeMirrorImpl", "jc/ElementImpl", "jc/CompletionImpl",
		"jc/ElementsImpl", "jc/TypesImpl", "jc/ProcessingEnvironmentImpl",
		"jc/RoundEnvironmentImpl", "jc/MessagerImpl", "jc/FilerImpl",
		"jc/ReporterImpl", "jc/DocletEnvironmentImpl", "jc/DocTreeImpl",
		"jc/DocCommentTreeImpl", "jc/CompilationUnitImpl",
		"jdk/javadoc/internal/api/JavadocTaskImpl",
		"jdk/javadoc/doclet/Doclet", "jdk/javadoc/doclet/Doclet$Option",
		"jdk/javadoc/doclet/Doclet$Option$Kind", "jdk/javadoc/doclet/Reporter",
		"jdk/javadoc/doclet/DocletEnvironment",
		"jdk/javadoc/doclet/DocletEnvironment$ModuleMode",
		"com/sun/source/util/DocTrees", "com/sun/source/util/DocTreePath",
		"com/sun/source/util/TreePath", "com/sun/source/util/DocSourcePositions",
		"com/sun/source/util/DocTreeScanner", "com/sun/source/util/DocTreePathScanner",
		"com/sun/source/doctree/DocTree", "com/sun/source/doctree/DocTree$Kind",
		"com/sun/source/doctree/DocCommentTree", "com/sun/source/doctree/TextTree",
		"com/sun/source/doctree/BlockTagTree", "com/sun/source/doctree/InlineTagTree",
		"com/sun/source/doctree/AuthorTree", "com/sun/source/doctree/ParamTree",
		"com/sun/source/doctree/ReturnTree", "com/sun/source/doctree/ThrowsTree",
		"com/sun/source/doctree/SeeTree", "com/sun/source/doctree/LinkTree",
		"com/sun/source/doctree/LiteralTree", "com/sun/source/doctree/IdentifierTree",
		"com/sun/source/doctree/ReferenceTree", "com/sun/source/doctree/UnknownBlockTagTree",
		"com/sun/source/doctree/UnknownInlineTagTree", "com/sun/source/doctree/SinceTree",
		"com/sun/source/doctree/VersionTree", "com/sun/source/doctree/DeprecatedTree",
		"com/sun/source/doctree/DocRootTree", "com/sun/source/doctree/DocTypeTree",
		"com/sun/source/doctree/EntityTree", "com/sun/source/doctree/CommentTree",
		"com/sun/source/doctree/InheritDocTree", "com/sun/source/doctree/ValueTree",
		"com/sun/source/doctree/ErroneousTree", "com/sun/source/doctree/StartElementTree",
		"com/sun/source/doctree/EndElementTree", "com/sun/source/doctree/AttributeTree",
		"com/sun/source/doctree/AttributeTree$ValueKind",
		"com/sun/source/doctree/DocTreeVisitor",
	}
	add("javax/tools/ToolProvider", "getSystemJavaCompiler", "()Ljavax/tools/JavaCompiler;",
		&Intrinsic{Sym: "jc_tool_get_system_compiler", Ret: "i64", Requires: compilerReq})
	add("javax/tools/ToolProvider", "getSystemToolClassLoader", "()Ljava/lang/ClassLoader;",
		&Intrinsic{Sym: "jc_tool_get_tool_loader", Ret: "i64"})
	add("javax/tools/ToolProvider", "getSystemDocumentationTool", "()Ljavax/tools/DocumentationTool;",
		&Intrinsic{Sym: "jc_tool_get_system_doc_tool", Ret: "i64", Requires: compilerReq})
	add("com/sun/tools/javac/api/JavacTool", "create", "()Lcom/sun/tools/javac/api/JavacTool;",
		&Intrinsic{Sym: "jc_tool_new_compiler", Ret: "i64", Requires: compilerReq})
	reg("com/sun/tools/javac/api/JavacTool", "<init>", "()V", "jc_tool_noop", "void", true, "i64")
	reg("jdk/javadoc/internal/api/JavadocTool", "<init>", "()V", "jc_tool_noop", "void", true, "i64")
	for _, own := range []string{"javax/tools/DocumentationTool", "jdk/javadoc/internal/api/JavadocTool"} {
		add(own, "run", "(Ljava/io/InputStream;Ljava/io/OutputStream;Ljava/io/OutputStream;[Ljava/lang/String;)I",
			&Intrinsic{Sym: "jc_tool_compiler_run", Ret: "i32",
				Params: []string{"i64", "i64", "i64", "i64", "i64"}, Instance: true, Requires: compilerReq})
		disp(own, "getTask", "(Ljava/io/Writer;Ljavax/tools/JavaFileManager;Ljavax/tools/DiagnosticListener;Ljava/lang/Class;Ljava/lang/Iterable;Ljava/lang/Iterable;)Ljavax/tools/DocumentationTool$DocumentationTask;",
			"jc_tool_compiler_getTask", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64")
		disp(own, "isSupportedOption", "(Ljava/lang/String;)I", "jc_tool_isSupportedOption", "i32", "i64", "i64")
		disp(own, "getSourceVersions", "()Ljava/util/Set;", "jc_tool_source_versions", "i64", "i64")
		disp(own, "name", "()Ljava/lang/String;", "jc_tool_compiler_name", "i64", "i64")
	}
	reg("com/sun/tools/javac/api/JavacTaskImpl", "<init>", "()V", "jc_tool_noop", "void", true, "i64")
	for _, own := range []string{"javax/tools/JavaCompiler", "com/sun/tools/javac/api/JavacTool"} {
		add(own, "run", "(Ljava/io/InputStream;Ljava/io/OutputStream;Ljava/io/OutputStream;[Ljava/lang/String;)I",
			&Intrinsic{Sym: "jc_tool_compiler_run", Dispatch: "jc_tool_compiler_run", Ret: "i32",
				Params: []string{"i64", "i64", "i64", "i64", "i64"}, Instance: true, Requires: compilerReq})
		disp(own, "getTask", "(Ljava/io/Writer;Ljavax/tools/JavaFileManager;Ljavax/tools/DiagnosticListener;Ljava/lang/Iterable;Ljava/lang/Iterable;Ljava/lang/Iterable;)Ljavax/tools/JavaCompiler$CompilationTask;",
			"jc_tool_compiler_getTask", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64")
		disp(own, "getStandardFileManager", "(Ljavax/tools/DiagnosticListener;Ljava/util/Locale;Ljava/nio/charset/Charset;)Ljavax/tools/StandardJavaFileManager;",
			"jc_tool_compiler_getStandardFileManager", "i64", "i64", "i64", "i64", "i64")
		disp(own, "isSupportedOption", "(Ljava/lang/String;)I", "jc_tool_isSupportedOption", "i32", "i64", "i64")
		disp(own, "getSourceVersions", "()Ljava/util/Set;", "jc_tool_source_versions", "i64", "i64")
		disp(own, "name", "()Ljava/lang/String;", "jc_tool_compiler_name", "i64", "i64")
	}
	reg("com/sun/tools/javac/Main", "compile", "([Ljava/lang/String;)I", "jc_tool_main_compile", "i32", false, "i64")
	reg("com/sun/tools/javac/Main", "compile", "([Ljava/lang/String;Ljava/io/PrintWriter;)I", "jc_tool_main_compile_pw", "i32", false, "i64", "i64")
	reg("com/sun/tools/javac/Main", "compile", "([Ljava/lang/String;Ljava/io/PrintWriter;Ljava/io/PrintWriter;)I", "jc_tool_main_compile_pw2", "i32", false, "i64", "i64", "i64")
	reg("com/sun/tools/javac/Main", "main", "([Ljava/lang/String;)V", "jc_tool_main_main", "void", false, "i64")

	// Compiler tasks.
	taskReq := append(append([]string{}, compilerReq...), "java/util/Collection", "java/lang/Boolean")
	for _, own := range []string{"javax/tools/JavaCompiler$CompilationTask", "com/sun/source/util/JavacTask", "com/sun/tools/javac/api/JavacTaskImpl"} {
		disp(own, "call", "()Ljava/lang/Boolean;", "jc_tool_task_call", "i64", "i64")
		disp(own, "call", "()Ljava/lang/Object;", "jc_tool_task_call", "i64", "i64")
		disp(own, "setProcessors", "(Ljava/lang/Iterable;)V", "jc_tool_task_setProcessors", "void", "i64", "i64")
		disp(own, "addModules", "(Ljava/lang/Iterable;)V", "jc_tool_task_addModules", "void", "i64", "i64")
		disp(own, "setLocale", "(Ljava/util/Locale;)V", "jc_tool_task_setLocale", "void", "i64", "i64")
	}
	for _, own := range []string{"com/sun/source/util/JavacTask", "com/sun/tools/javac/api/JavacTaskImpl"} {
		disp(own, "parse", "()Ljava/lang/Iterable;", "jc_tool_task_parse", "i64", "i64")
		disp(own, "analyze", "()Ljava/lang/Iterable;", "jc_tool_task_analyze", "i64", "i64")
		disp(own, "generate", "()Ljava/lang/Iterable;", "jc_tool_task_generate", "i64", "i64")
		disp(own, "getElements", "()Ljavax/lang/model/util/Elements;", "jc_tool_task_getElements", "i64", "i64")
		disp(own, "getTypes", "()Ljavax/lang/model/util/Types;", "jc_tool_task_getTypes", "i64", "i64")
		disp(own, "getTaskListeners", "()Ljava/lang/Iterable;", "jc_tool_task_getTaskListeners", "i64", "i64")
		disp(own, "addTaskListener", "(Lcom/sun/source/util/TaskListener;)V", "jc_tool_task_addTaskListener", "void", "i64", "i64")
	}
	// Ensure task intrinsic requires are attached.
	for key, in := range intrinsics {
		if stringsHasTaskPrefix(key) {
			in.Requires = taskReq
		}
	}

	// File objects.
	foReq := []string{"javax/tools/FileObject", "javax/tools/JavaFileObject", "javax/tools/JavaFileObject$Kind",
		"javax/tools/SimpleJavaFileObject", "javax/tools/ForwardingJavaFileObject",
		"javax/tools/ForwardingFileObject", "javax/lang/model/element/NestingKind",
		"javax/lang/model/element/Modifier", "java/net/URI", "java/io/InputStream",
		"java/io/OutputStream", "java/io/Reader", "java/io/Writer", "java/io/ByteArrayInputStream",
		"java/io/StringReader", "java/lang/CharSequence", "java/lang/UnsupportedOperationException",
		"java/io/FileNotFoundException", "java/nio/file/NoSuchFileException",
	}
	foOwners := []string{"javax/tools/FileObject", "javax/tools/JavaFileObject", "javax/tools/SimpleJavaFileObject",
		"javax/tools/ForwardingFileObject", "javax/tools/ForwardingJavaFileObject"}
	for _, own := range foOwners {
		disp(own, "toUri", "()Ljava/net/URI;", "jc_tool_fo_toUri", "i64", "i64")
		disp(own, "getName", "()Ljava/lang/String;", "jc_tool_fo_getName", "i64", "i64")
		disp(own, "openInputStream", "()Ljava/io/InputStream;", "jc_tool_fo_openInputStream", "i64", "i64")
		disp(own, "openOutputStream", "()Ljava/io/OutputStream;", "jc_tool_fo_openOutputStream", "i64", "i64")
		disp(own, "openReader", "(Z)Ljava/io/Reader;", "jc_tool_fo_openReader", "i64", "i64", "i64")
		disp(own, "getCharContent", "(Z)Ljava/lang/CharSequence;", "jc_tool_fo_getCharContent", "i64", "i64", "i64")
		disp(own, "openWriter", "()Ljava/io/Writer;", "jc_tool_fo_openWriter", "i64", "i64")
		disp(own, "getLastModified", "()J", "jc_tool_fo_getLastModified", "i64", "i64")
		disp(own, "delete", "()Z", "jc_tool_fo_delete", "i32", "i64")
		disp(own, "getKind", "()Ljavax/tools/JavaFileObject$Kind;", "jc_tool_jfo_getKind", "i64", "i64")
		disp(own, "isNameCompatible", "(Ljava/lang/String;Ljavax/tools/JavaFileObject$Kind;)Z", "jc_tool_jfo_isNameCompatible", "i32", "i64", "i64", "i64")
		disp(own, "getNestingKind", "()Ljavax/lang/model/element/NestingKind;", "jc_tool_jfo_getNestingKind", "i64", "i64")
		disp(own, "getAccessLevel", "()Ljavax/lang/model/element/Modifier;", "jc_tool_jfo_getAccessLevel", "i64", "i64")
		disp(own, "toString", "()Ljava/lang/String;", "jc_tool_fo_toString", "i64", "i64")
	}
	for _, in := range intrinsics {
		if in.Sym != "" && len(in.Sym) > 8 && in.Sym[:8] == "jc_tool_" &&
			(in.Sym == "jc_tool_fo_toUri" || in.Sym == "jc_tool_fo_getName" ||
				in.Sym == "jc_tool_fo_openInputStream" || in.Sym == "jc_tool_fo_openOutputStream" ||
				in.Sym == "jc_tool_fo_openReader" || in.Sym == "jc_tool_fo_getCharContent" ||
				in.Sym == "jc_tool_fo_openWriter" || in.Sym == "jc_tool_fo_getLastModified" ||
				in.Sym == "jc_tool_fo_delete" || in.Sym == "jc_tool_jfo_getKind" ||
				in.Sym == "jc_tool_jfo_isNameCompatible" || in.Sym == "jc_tool_jfo_getNestingKind" ||
				in.Sym == "jc_tool_jfo_getAccessLevel" || in.Sym == "jc_tool_fo_toString") {
			in.Requires = foReq
		}
	}
	reg("javax/tools/SimpleJavaFileObject", "<init>", "(Ljava/net/URI;Ljavax/tools/JavaFileObject$Kind;)V", "jc_tool_sjfo_init", "void", true, "i64", "i64", "i64")
	reg("javax/tools/ForwardingFileObject", "<init>", "(Ljavax/tools/FileObject;)V", "jc_tool_ffo_init", "void", true, "i64", "i64")
	reg("javax/tools/ForwardingJavaFileObject", "<init>", "(Ljavax/tools/JavaFileObject;)V", "jc_tool_ffo_init", "void", true, "i64", "i64")

	// File managers.
	fmReq := append(append([]string{}, compilerReq...), "javax/tools/StandardJavaFileManager",
		"javax/tools/StandardLocation", "javax/tools/JavaFileManager$Location",
		"javax/tools/ForwardingJavaFileManager", "com/sun/tools/javac/file/JavacFileManager",
		"java/util/ArrayList", "java/util/Collections", "java/util/Iterator", "java/lang/Iterable")
	fmOwners := []string{"javax/tools/JavaFileManager", "javax/tools/StandardJavaFileManager",
		"javax/tools/ForwardingJavaFileManager", "com/sun/tools/javac/file/JavacFileManager"}
	for _, own := range fmOwners {
		disp(own, "getClassLoader", "(Ljavax/tools/JavaFileManager$Location;)Ljava/lang/ClassLoader;", "jc_tool_fm_getClassLoader", "i64", "i64", "i64")
		disp(own, "list", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljava/util/Set;Z)Ljava/lang/Iterable;", "jc_tool_fm_list", "i64", "i64", "i64", "i64", "i64", "i64")
		disp(own, "inferBinaryName", "(Ljavax/tools/JavaFileManager$Location;Ljavax/tools/JavaFileObject;)Ljava/lang/String;", "jc_tool_fm_inferBinaryName", "i64", "i64", "i64", "i64")
		disp(own, "isSameFile", "(Ljavax/tools/FileObject;Ljavax/tools/FileObject;)Z", "jc_tool_fm_isSameFile", "i32", "i64", "i64", "i64")
		disp(own, "handleOption", "(Ljava/lang/String;Ljava/util/Iterator;)Z", "jc_tool_fm_handleOption", "i32", "i64", "i64", "i64")
		disp(own, "hasLocation", "(Ljavax/tools/JavaFileManager$Location;)Z", "jc_tool_fm_hasLocation", "i32", "i64", "i64")
		disp(own, "getJavaFileForInput", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljavax/tools/JavaFileObject$Kind;)Ljavax/tools/JavaFileObject;", "jc_tool_fm_getJavaFileForInput", "i64", "i64", "i64", "i64", "i64")
		disp(own, "getJavaFileForOutput", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljavax/tools/JavaFileObject$Kind;Ljavax/tools/FileObject;)Ljavax/tools/JavaFileObject;", "jc_tool_fm_getJavaFileForOutput", "i64", "i64", "i64", "i64", "i64", "i64")
		disp(own, "getFileForInput", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljava/lang/String;)Ljavax/tools/FileObject;", "jc_tool_fm_getFileForInput", "i64", "i64", "i64", "i64", "i64")
		disp(own, "getFileForOutput", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/String;Ljava/lang/String;Ljavax/tools/FileObject;)Ljavax/tools/FileObject;", "jc_tool_fm_getFileForOutput", "i64", "i64", "i64", "i64", "i64", "i64")
		disp(own, "flush", "()V", "jc_tool_fm_flush", "void", "i64")
		disp(own, "close", "()V", "jc_tool_fm_close", "void", "i64")
		disp(own, "isSupportedOption", "(Ljava/lang/String;)I", "jc_tool_isSupportedOption", "i32", "i64", "i64")
	}
	for _, own := range []string{"javax/tools/StandardJavaFileManager", "com/sun/tools/javac/file/JavacFileManager"} {
		disp(own, "getJavaFileObjectsFromFiles", "(Ljava/lang/Iterable;)Ljava/lang/Iterable;", "jc_tool_sfm_getJavaFileObjectsFromFiles", "i64", "i64", "i64")
		disp(own, "getJavaFileObjects", "([Ljava/io/File;)Ljava/lang/Iterable;", "jc_tool_sfm_getJavaFileObjects_files", "i64", "i64", "i64")
		disp(own, "getJavaFileObjectsFromStrings", "(Ljava/lang/Iterable;)Ljava/lang/Iterable;", "jc_tool_sfm_getJavaFileObjectsFromStrings", "i64", "i64", "i64")
		disp(own, "getJavaFileObjects", "([Ljava/lang/String;)Ljava/lang/Iterable;", "jc_tool_sfm_getJavaFileObjects_strings", "i64", "i64", "i64")
		disp(own, "getJavaFileObjectsFromPaths", "(Ljava/util/Collection;)Ljava/lang/Iterable;", "jc_tool_sfm_getJavaFileObjectsFromPaths", "i64", "i64", "i64")
		disp(own, "getJavaFileObjectsFromPaths", "(Ljava/lang/Iterable;)Ljava/lang/Iterable;", "jc_tool_sfm_getJavaFileObjectsFromPaths", "i64", "i64", "i64")
		disp(own, "getJavaFileObjects", "([Ljava/nio/file/Path;)Ljava/lang/Iterable;", "jc_tool_sfm_getJavaFileObjects_pathArr", "i64", "i64", "i64")
		disp(own, "setLocation", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/Iterable;)V", "jc_tool_sfm_setLocation", "void", "i64", "i64", "i64")
		disp(own, "setLocationFromPaths", "(Ljavax/tools/JavaFileManager$Location;Ljava/util/Collection;)V", "jc_tool_sfm_setLocationFromPaths", "void", "i64", "i64", "i64")
		disp(own, "getLocation", "(Ljavax/tools/JavaFileManager$Location;)Ljava/lang/Iterable;", "jc_tool_sfm_getLocation", "i64", "i64", "i64")
		disp(own, "getLocationAsPaths", "(Ljavax/tools/JavaFileManager$Location;)Ljava/lang/Iterable;", "jc_tool_sfm_getLocationAsPaths", "i64", "i64", "i64")
	}
	for key, in := range intrinsics {
		if stringsHasFM(key) {
			in.Requires = fmReq
		}
	}
	reg("javax/tools/ForwardingJavaFileManager", "<init>", "(Ljavax/tools/JavaFileManager;)V", "jc_tool_ffm_init", "void", true, "i64", "i64")
	reg("com/sun/tools/javac/file/JavacFileManager", "<init>", "()V", "jc_tool_noop", "void", true, "i64")

	// Enum methods.
	enumSpecs := []struct{ owner, symPrefix string }{
		{"javax/tools/StandardLocation", "jc_tool_stdloc"},
		{"javax/tools/JavaFileObject$Kind", "jc_tool_jfo_kind"},
		{"javax/tools/Diagnostic$Kind", "jc_tool_diag_kind"},
		{"javax/lang/model/SourceVersion", "jc_sourceversion"},
		{"javax/lang/model/element/Modifier", "jc_tool_modifier"},
		{"javax/lang/model/element/NestingKind", "jc_tool_nesting"},
	}
	for _, es := range enumSpecs {
		reg(es.owner, "name", "()Ljava/lang/String;", "jc_enum_name", "i64", true, "i64")
		reg(es.owner, "toString", "()Ljava/lang/String;", "jc_enum_name", "i64", true, "i64")
		reg(es.owner, "ordinal", "()I", "jc_enum_ordinal", "i32", true, "i64")
		reg(es.owner, "compareTo", "(Ljava/lang/Enum;)I", "jc_enum_compareTo", "i32", true, "i64", "i64")
		reg(es.owner, "values", "()[L"+es.owner+";", es.symPrefix+"_values", "i64", false)
		reg(es.owner, "valueOf", "(Ljava/lang/String;)L"+es.owner+";", es.symPrefix+"_valueOf", "i64", false, "i64")
	}
	disp("javax/tools/StandardLocation", "getName", "()Ljava/lang/String;", "jc_tool_stdloc_getName", "i64", "i64")
	disp("javax/tools/StandardLocation", "isOutputLocation", "()Z", "jc_tool_stdloc_isOutput", "i32", "i64")
	disp("javax/tools/StandardLocation", "isModuleOrientedLocation", "()Z", "jc_tool_stdloc_isModule", "i32", "i64")
	reg("javax/tools/StandardLocation", "locationFor", "(Ljava/lang/String;)Ljavax/tools/JavaFileManager$Location;", "jc_tool_stdloc_locationFor", "i64", false, "i64")
	disp("javax/tools/JavaFileManager$Location", "getName", "()Ljava/lang/String;", "jc_tool_loc_getName", "i64", "i64")
	disp("javax/tools/JavaFileManager$Location", "isOutputLocation", "()Z", "jc_tool_loc_isOutput", "i32", "i64")
	reg("javax/lang/model/SourceVersion", "latest", "()Ljavax/lang/model/SourceVersion;", "jc_sourceversion_latest", "i64", false)
	reg("javax/lang/model/SourceVersion", "latestSupported", "()Ljavax/lang/model/SourceVersion;", "jc_sourceversion_latest", "i64", false)
	reg("javax/lang/model/SourceVersion", "isIdentifier", "(Ljava/lang/CharSequence;)Z", "jc_sourceversion_isIdentifier", "i32", false, "i64")
	reg("javax/lang/model/SourceVersion", "isName", "(Ljava/lang/CharSequence;)Z", "jc_sourceversion_isName", "i32", false, "i64")
	reg("javax/lang/model/SourceVersion", "isName", "(Ljava/lang/CharSequence;Ljavax/lang/model/SourceVersion;)Z", "jc_sourceversion_isName2", "i32", false, "i64", "i64")
	reg("javax/lang/model/SourceVersion", "isKeyword", "(Ljava/lang/CharSequence;)Z", "jc_sourceversion_isKeyword", "i32", false, "i64")
	reg("javax/lang/model/SourceVersion", "isKeyword", "(Ljava/lang/CharSequence;Ljavax/lang/model/SourceVersion;)Z", "jc_sourceversion_isKeyword2", "i32", false, "i64", "i64")

	// Diagnostics.
	diagReq := append(append([]string{}, compilerReq...), "java/util/List")
	for _, own := range []string{"javax/tools/Diagnostic", "jc/CompilerDiagnostic"} {
		add(own, "getKind", "()Ljavax/tools/Diagnostic$Kind;", &Intrinsic{Sym: "jc_tool_diag_getKind", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: diagReq})
		add(own, "getSource", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_tool_diag_getSource", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: diagReq})
		add(own, "getPosition", "()J", &Intrinsic{Sym: "jc_tool_diag_getPosition", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: diagReq})
		add(own, "getStartPosition", "()J", &Intrinsic{Sym: "jc_tool_diag_getPosition", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: diagReq})
		add(own, "getEndPosition", "()J", &Intrinsic{Sym: "jc_tool_diag_getEndPosition", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: diagReq})
		add(own, "getLineNumber", "()J", &Intrinsic{Sym: "jc_tool_diag_getLine", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: diagReq})
		add(own, "getColumnNumber", "()J", &Intrinsic{Sym: "jc_tool_diag_getColumn", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: diagReq})
		add(own, "getCode", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_tool_diag_getCode", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: diagReq})
		add(own, "getMessage", "(Ljava/util/Locale;)Ljava/lang/String;", &Intrinsic{Sym: "jc_tool_diag_getMessage", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: diagReq})
	}
	reg("javax/tools/DiagnosticCollector", "<init>", "()V", "jc_tool_diagcollector_init", "void", true, "i64")
	add("javax/tools/DiagnosticCollector", "report", "(Ljavax/tools/Diagnostic;)V",
		&Intrinsic{Sym: "jc_tool_diagcollector_report", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: diagReq})
	add("javax/tools/DiagnosticCollector", "getDiagnostics", "()Ljava/util/List;",
		&Intrinsic{Sym: "jc_tool_diagcollector_getDiagnostics", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: diagReq})
	disp("javax/tools/DiagnosticListener", "report", "(Ljavax/tools/Diagnostic;)V", "jc_tool_dl_report", "void", "i64", "i64")

	// Annotation processing essentials.
	procReq := []string{
		"javax/annotation/processing/AbstractProcessor", "javax/annotation/processing/Processor",
		"javax/annotation/processing/SupportedAnnotationTypes",
		"javax/annotation/processing/SupportedOptions",
		"javax/annotation/processing/SupportedSourceVersion",
		"javax/lang/model/SourceVersion", "java/util/LinkedHashSet",
		"java/util/ArrayList", "java/util/HashMap", "java/util/Map",
		"java/lang/Boolean", "java/lang/Integer", "java/lang/CharSequence",
		"java/lang/IllegalArgumentException",
	}
	add("javax/annotation/processing/AbstractProcessor", "<init>", "()V", &Intrinsic{Sym: "jc_tool_noop", Ret: "void", Params: []string{"i64"}, Instance: true})
	for _, own := range []string{"javax/annotation/processing/AbstractProcessor", "javax/annotation/processing/Processor"} {
		disp(own, "getSupportedOptions", "()Ljava/util/Set;", "jc_tool_processor_supportedOptions", "i64", "i64")
		disp(own, "getSupportedAnnotationTypes", "()Ljava/util/Set;", "jc_tool_processor_supportedTypes", "i64", "i64")
		disp(own, "getSupportedSourceVersion", "()Ljavax/lang/model/SourceVersion;", "jc_tool_processor_supportedSourceVersion", "i64", "i64")
		disp(own, "init", "(Ljavax/annotation/processing/ProcessingEnvironment;)V", "jc_tool_processor_init", "void", "i64", "i64")
		disp(own, "process", "(Ljava/util/Set;Ljavax/annotation/processing/RoundEnvironment;)Z", "jc_tool_processor_process", "i32", "i64", "i64", "i64")
		disp(own, "getCompletions", "(Ljavax/lang/model/element/Element;Ljavax/lang/model/element/AnnotationMirror;Ljavax/lang/model/element/ExecutableElement;Ljava/lang/String;)Ljava/lang/Iterable;", "jc_tool_processor_completions", "i64", "i64", "i64", "i64", "i64", "i64")
	}
	disp("javax/annotation/processing/AbstractProcessor", "isInitialized", "()Z", "jc_tool_processor_isInitialized", "i32", "i64")
	reg("com/sun/source/util/Trees", "instance", "(Ljavax/annotation/processing/ProcessingEnvironment;)Lcom/sun/source/util/Trees;", "jc_tool_trees_instance", "i64", false, "i64")
	// Concrete runtime classes can be subclassed and call super; give those
	// owners a base entry point for invokespecial and keep the dispatching
	// entry point for invokevirtual/interface calls.
	baseOwners := map[string]bool{
		"javax/tools/SimpleJavaFileObject": true, "javax/tools/ForwardingFileObject": true,
		"javax/tools/ForwardingJavaFileObject": true, "javax/tools/ForwardingJavaFileManager": true,
		"com/sun/tools/javac/file/JavacFileManager":     true,
		"javax/annotation/processing/AbstractProcessor": true,
	}
	for key, in := range intrinsics {
		pipe := strings.IndexByte(key, '|')
		if pipe < 0 || !baseOwners[key[:pipe]] || in.Dispatch == "" || in.Sym != in.Dispatch {
			continue
		}
		in.Sym = in.Sym + "_base"
	}
	reg("javax/lang/model/element/Modifier", "toString", "()Ljava/lang/String;", "jc_tool_modifier_toString", "i64", true, "i64")
	for key, in := range intrinsics {
		if stringsHasProc(key) {
			in.Requires = procReq
		}
	}
}

func stringsHasTaskPrefix(key string) bool {
	for _, p := range []string{"javax/tools/JavaCompiler$CompilationTask|", "com/sun/source/util/JavacTask|", "com/sun/tools/javac/api/JavacTaskImpl|"} {
		if len(key) >= len(p) && key[:len(p)] == p {
			return true
		}
	}
	return false
}

func stringsHasFM(key string) bool {
	for _, p := range []string{"javax/tools/JavaFileManager|", "javax/tools/StandardJavaFileManager|", "javax/tools/ForwardingJavaFileManager|", "com/sun/tools/javac/file/JavacFileManager|"} {
		if len(key) >= len(p) && key[:len(p)] == p {
			return true
		}
	}
	return false
}

func stringsHasProc(key string) bool {
	for _, p := range []string{"javax/annotation/processing/AbstractProcessor|", "javax/annotation/processing/Processor|"} {
		if len(key) >= len(p) && key[:len(p)] == p {
			return true
		}
	}
	return false
}
