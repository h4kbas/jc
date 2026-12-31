package compile

import "fmt"

// DocumentationTool, jdk.javadoc Doclet API, DocTrees and real model
// implementations. This file sorts after compiler.go/compiler_model.go so its
// intrinsics replace the lightweight stubs where a native documentation or
// processing run provides real parsed model objects.

func init() {
	defs := map[string]builtinDef{
		"com/sun/source/tree/CompilationUnitTree": {Name: "com/sun/source/tree/CompilationUnitTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getSourceFile", "()Ljavax/tools/JavaFileObject;"},
				{"getTypeDecls", "()Ljava/util/List;"},
				{"getPackageName", "()Lcom/sun/source/tree/ExpressionTree;"},
				{"getImports", "()Ljava/util/List;"},
				{"getPackageAnnotations", "()Ljava/util/List;"},
				{"getPackage", "()Lcom/sun/source/tree/PackageTree;"},
				{"getModule", "()Lcom/sun/source/tree/ModuleTree;"},
				{"getLineMap", "()Lcom/sun/source/tree/LineMap;"},
			}},
		"javax/tools/DocumentationTool": {Name: "javax/tools/DocumentationTool", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"run", "(Ljava/io/InputStream;Ljava/io/OutputStream;Ljava/io/OutputStream;[Ljava/lang/String;)I"},
				{"getTask", "(Ljava/io/Writer;Ljavax/tools/JavaFileManager;Ljavax/tools/DiagnosticListener;Ljava/lang/Class;Ljava/lang/Iterable;Ljava/lang/Iterable;)Ljavax/tools/DocumentationTool$DocumentationTask;"},
				{"getTask", "(Ljava/io/Writer;Ljavax/tools/JavaFileManager;Ljavax/tools/DiagnosticListener;Ljava/lang/Iterable;Ljava/lang/Iterable;Ljava/lang/Iterable;)Ljavax/tools/DocumentationTool$DocumentationTask;"},
				{"getStandardFileManager", "(Ljavax/tools/DiagnosticListener;Ljava/util/Locale;Ljava/nio/charset/Charset;)Ljavax/tools/StandardJavaFileManager;"},
				{"isSupportedOption", "(Ljava/lang/String;)I"},
				{"getSourceVersions", "()Ljava/util/Set;"},
				{"name", "()Ljava/lang/String;"},
			}},
		"jdk/javadoc/internal/api/JavadocTool": {Name: "jdk/javadoc/internal/api/JavadocTool", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"run", "(Ljava/io/InputStream;Ljava/io/OutputStream;Ljava/io/OutputStream;[Ljava/lang/String;)I"},
				{"getTask", "(Ljava/io/Writer;Ljavax/tools/JavaFileManager;Ljavax/tools/DiagnosticListener;Ljava/lang/Class;Ljava/lang/Iterable;Ljava/lang/Iterable;)Ljavax/tools/DocumentationTool$DocumentationTask;"},
				{"getTask", "(Ljava/io/Writer;Ljavax/tools/JavaFileManager;Ljavax/tools/DiagnosticListener;Ljava/lang/Iterable;Ljava/lang/Iterable;Ljava/lang/Iterable;)Ljavax/tools/DocumentationTool$DocumentationTask;"},
				{"getStandardFileManager", "(Ljavax/tools/DiagnosticListener;Ljava/util/Locale;Ljava/nio/charset/Charset;)Ljavax/tools/StandardJavaFileManager;"},
				{"isSupportedOption", "(Ljava/lang/String;)I"},
				{"getSourceVersions", "()Ljava/util/Set;"},
				{"name", "()Ljava/lang/String;"},
			}},
		// Concrete runtime-backed implementations use offset 8 for the C context.
		"jc/ElementsImpl":              {Name: "jc/ElementsImpl", Super: "java/lang/Object", Size: 16},
		"jc/TypesImpl":                 {Name: "jc/TypesImpl", Super: "java/lang/Object", Size: 16},
		"jc/ProcessingEnvironmentImpl": {Name: "jc/ProcessingEnvironmentImpl", Super: "java/lang/Object", Size: 24},
		"jc/RoundEnvironmentImpl":      {Name: "jc/RoundEnvironmentImpl", Super: "java/lang/Object", Size: 24},
		"jc/MessagerImpl":              {Name: "jc/MessagerImpl", Super: "java/lang/Object", Size: 16},
		"jc/FilerImpl":                 {Name: "jc/FilerImpl", Super: "java/lang/Object", Size: 16},
		"jc/ReporterImpl":              {Name: "jc/ReporterImpl", Super: "java/lang/Object", Size: 16},
		"jc/DocletEnvironmentImpl":     {Name: "jc/DocletEnvironmentImpl", Super: "java/lang/Object", Size: 24},
		"jc/DocTreeImpl":               {Name: "jc/DocTreeImpl", Super: "java/lang/Object", Size: 24},
		"jc/DocCommentTreeImpl":        {Name: "jc/DocCommentTreeImpl", Super: "jc/DocTreeImpl", Size: 24},
		"jc/CompilationUnitImpl":       {Name: "jc/CompilationUnitImpl", Super: "java/lang/Object", Size: 24},
		"jdk/javadoc/internal/api/JavadocTaskImpl": {Name: "jdk/javadoc/internal/api/JavadocTaskImpl", Super: "java/lang/Object", Size: 16,
			Methods: [][2]string{
				{"call", "()Ljava/lang/Boolean;"},
				{"addModules", "(Ljava/lang/Iterable;)V"},
				{"setLocale", "(Ljava/util/Locale;)V"},
			}},
		"com/sun/source/util/DocTrees": {Name: "com/sun/source/util/DocTrees", Super: "com/sun/source/util/Trees", Size: 16,
			Methods: [][2]string{
				{"instance", "(Ljavax/tools/JavaCompiler$CompilationTask;)Lcom/sun/source/util/DocTrees;"},
				{"instance", "(Ljavax/annotation/processing/ProcessingEnvironment;)Lcom/sun/source/util/DocTrees;"},
				{"getBreakIterator", "()Ljava/text/BreakIterator;"},
				{"getDocCommentTree", "(Lcom/sun/source/util/TreePath;)Lcom/sun/source/doctree/DocCommentTree;"},
				{"getDocCommentTree", "(Ljavax/lang/model/element/Element;)Lcom/sun/source/doctree/DocCommentTree;"},
				{"getDocCommentTree", "(Ljavax/tools/FileObject;)Lcom/sun/source/doctree/DocCommentTree;"},
				{"getDocCommentTree", "(Ljavax/lang/model/element/Element;Ljava/lang/String;)Lcom/sun/source/doctree/DocCommentTree;"},
				{"getDocTreePath", "(Ljavax/tools/FileObject;Ljavax/lang/model/element/PackageElement;)Lcom/sun/source/util/DocTreePath;"},
				{"getElement", "(Lcom/sun/source/util/DocTreePath;)Ljavax/lang/model/element/Element;"},
				{"getType", "(Lcom/sun/source/util/DocTreePath;)Ljavax/lang/model/type/TypeMirror;"},
				{"getFirstSentence", "(Ljava/util/List;)Ljava/util/List;"},
				{"getSourcePositions", "()Lcom/sun/source/util/DocSourcePositions;"},
				{"printMessage", "(Ljavax/tools/Diagnostic$Kind;Ljava/lang/CharSequence;Lcom/sun/source/doctree/DocTree;Lcom/sun/source/doctree/DocCommentTree;Lcom/sun/source/tree/CompilationUnitTree;)V"},
				{"setBreakIterator", "(Ljava/text/BreakIterator;)V"},
				{"getDocTreeFactory", "()Lcom/sun/source/util/DocTreeFactory;"},
				{"getCharacters", "(Lcom/sun/source/doctree/EntityTree;)Ljava/lang/String;"},
			}},
		"com/sun/source/util/DocTreeFactory": {Name: "com/sun/source/util/DocTreeFactory", Super: "java/lang/Object", IsIface: true, Size: 8},
		"com/sun/source/util/TreePath": {Name: "com/sun/source/util/TreePath", Super: "java/lang/Object", Size: 24,
			Methods: [][2]string{
				{"getPath", "(Lcom/sun/source/tree/CompilationUnitTree;Lcom/sun/source/tree/Tree;)Lcom/sun/source/util/TreePath;"},
				{"getPath", "(Lcom/sun/source/util/TreePath;Lcom/sun/source/tree/Tree;)Lcom/sun/source/util/TreePath;"},
				{"getCompilationUnit", "()Lcom/sun/source/tree/CompilationUnitTree;"},
				{"getLeaf", "()Lcom/sun/source/tree/Tree;"},
				{"getParentPath", "()Lcom/sun/source/util/TreePath;"},
				{"iterator", "()Ljava/util/Iterator;"},
			}},
		"com/sun/source/util/DocTreePath": {Name: "com/sun/source/util/DocTreePath", Super: "java/lang/Object", Size: 48,
			Fields: map[string]int{
				"treePathLcom/sun/source/util/TreePath;":            8,
				"docCommentLcom/sun/source/doctree/DocCommentTree;": 16,
				"leafLcom/sun/source/doctree/DocTree;":              24,
				"parentLcom/sun/source/util/DocTreePath;":           32,
			},
			Methods: [][2]string{
				{"getPath", "(Lcom/sun/source/util/TreePath;Lcom/sun/source/doctree/DocCommentTree;Lcom/sun/source/doctree/DocTree;)Lcom/sun/source/util/DocTreePath;"},
				{"getPath", "(Lcom/sun/source/util/DocTreePath;Lcom/sun/source/doctree/DocTree;)Lcom/sun/source/util/DocTreePath;"},
				{"getTreePath", "()Lcom/sun/source/util/TreePath;"},
				{"getDocComment", "()Lcom/sun/source/doctree/DocCommentTree;"},
				{"getLeaf", "()Lcom/sun/source/doctree/DocTree;"},
				{"getParentPath", "()Lcom/sun/source/util/DocTreePath;"},
				{"iterator", "()Ljava/util/Iterator;"},
			}},
		"com/sun/source/util/DocSourcePositions": {Name: "com/sun/source/util/DocSourcePositions", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getStartPosition", "(Lcom/sun/source/tree/CompilationUnitTree;Lcom/sun/source/doctree/DocCommentTree;Lcom/sun/source/doctree/DocTree;)J"},
				{"getEndPosition", "(Lcom/sun/source/tree/CompilationUnitTree;Lcom/sun/source/doctree/DocCommentTree;Lcom/sun/source/doctree/DocTree;)J"},
			}},
		"com/sun/source/util/DocTreeScanner": {Name: "com/sun/source/util/DocTreeScanner", Super: "java/lang/Object", Size: 8,
			Methods: [][2]string{
				{"scan", "(Lcom/sun/source/doctree/DocTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"scan", "(Ljava/lang/Iterable;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"reduce", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitOther", "(Lcom/sun/source/doctree/DocTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitText", "(Lcom/sun/source/doctree/TextTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitDocComment", "(Lcom/sun/source/doctree/DocCommentTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitBlockTag", "(Lcom/sun/source/doctree/BlockTagTree;Ljava/lang/Object;)Ljava/lang/Object;"},
			}},
		"com/sun/source/util/DocTreePathScanner": {Name: "com/sun/source/util/DocTreePathScanner", Super: "com/sun/source/util/DocTreeScanner", Size: 16,
			Methods: [][2]string{
				{"scan", "(Lcom/sun/source/util/DocTreePath;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"getCurrentPath", "()Lcom/sun/source/util/DocTreePath;"},
			}},
		"com/sun/source/doctree/DocTree": {Name: "com/sun/source/doctree/DocTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getKind", "()Lcom/sun/source/doctree/DocTree$Kind;"},
				{"accept", "(Lcom/sun/source/doctree/DocTreeVisitor;Ljava/lang/Object;)Ljava/lang/Object;"},
			}},
		"com/sun/source/doctree/DocCommentTree": {Name: "com/sun/source/doctree/DocCommentTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getFirstSentence", "()Ljava/util/List;"},
				{"getFullBody", "()Ljava/util/List;"},
				{"getBody", "()Ljava/util/List;"},
				{"getBlockTags", "()Ljava/util/List;"},
				{"getPreamble", "()Ljava/util/List;"},
				{"getPostamble", "()Ljava/util/List;"},
			}},
		"com/sun/source/doctree/TextTree": {Name: "com/sun/source/doctree/TextTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getBody", "()Ljava/lang/String;"}}},
		"com/sun/source/doctree/BlockTagTree": {Name: "com/sun/source/doctree/BlockTagTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getTagName", "()Ljava/lang/String;"}}},
		"com/sun/source/doctree/InlineTagTree": {Name: "com/sun/source/doctree/InlineTagTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getTagName", "()Ljava/lang/String;"}}},
		"com/sun/source/doctree/AuthorTree": {Name: "com/sun/source/doctree/AuthorTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getName", "()Ljava/util/List;"}, {"getTagName", "()Ljava/lang/String;"}}},
		"com/sun/source/doctree/ParamTree": {Name: "com/sun/source/doctree/ParamTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"isTypeParameter", "()Z"}, {"getName", "()Lcom/sun/source/doctree/IdentifierTree;"}, {"getDescription", "()Ljava/util/List;"}, {"getTagName", "()Ljava/lang/String;"}}},
		"com/sun/source/doctree/ReturnTree": {Name: "com/sun/source/doctree/ReturnTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"isInline", "()Z"}, {"getDescription", "()Ljava/util/List;"}, {"getTagName", "()Ljava/lang/String;"}}},
		"com/sun/source/doctree/ThrowsTree": {Name: "com/sun/source/doctree/ThrowsTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getExceptionName", "()Lcom/sun/source/doctree/ReferenceTree;"}, {"getDescription", "()Ljava/util/List;"}, {"getTagName", "()Ljava/lang/String;"}}},
		"com/sun/source/doctree/SeeTree": {Name: "com/sun/source/doctree/SeeTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getReference", "()Ljava/util/List;"}, {"getTagName", "()Ljava/lang/String;"}}},
		"com/sun/source/doctree/LinkTree": {Name: "com/sun/source/doctree/LinkTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getReference", "()Lcom/sun/source/doctree/ReferenceTree;"}, {"getLabel", "()Ljava/util/List;"}, {"getTagName", "()Ljava/lang/String;"}, {"isInline", "()Z"}}},
		"com/sun/source/doctree/LiteralTree": {Name: "com/sun/source/doctree/LiteralTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getBody", "()Lcom/sun/source/doctree/TextTree;"}, {"getTagName", "()Ljava/lang/String;"}, {"isInline", "()Z"}}},
		"com/sun/source/doctree/IdentifierTree": {Name: "com/sun/source/doctree/IdentifierTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getName", "()Ljavax/lang/model/element/Name;"}}},
		"com/sun/source/doctree/ReferenceTree": {Name: "com/sun/source/doctree/ReferenceTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getSignature", "()Ljava/lang/String;"}}},
		"com/sun/source/doctree/UnknownBlockTagTree": {Name: "com/sun/source/doctree/UnknownBlockTagTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getTagName", "()Ljava/lang/String;"}, {"getContent", "()Ljava/util/List;"}}},
		"com/sun/source/doctree/UnknownInlineTagTree": {Name: "com/sun/source/doctree/UnknownInlineTagTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getTagName", "()Ljava/lang/String;"}, {"getContent", "()Ljava/util/List;"}, {"isInline", "()Z"}}},
		"com/sun/source/doctree/SinceTree": {Name: "com/sun/source/doctree/SinceTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getBody", "()Ljava/util/List;"}, {"getTagName", "()Ljava/lang/String;"}}},
		"com/sun/source/doctree/VersionTree": {Name: "com/sun/source/doctree/VersionTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getBody", "()Ljava/util/List;"}, {"getTagName", "()Ljava/lang/String;"}}},
		"com/sun/source/doctree/DeprecatedTree": {Name: "com/sun/source/doctree/DeprecatedTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getBody", "()Ljava/util/List;"}, {"getTagName", "()Ljava/lang/String;"}}},
		"com/sun/source/doctree/DocTypeTree": {Name: "com/sun/source/doctree/DocTypeTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getText", "()Ljava/lang/String;"}}},
		"com/sun/source/doctree/EntityTree": {Name: "com/sun/source/doctree/EntityTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getName", "()Ljavax/lang/model/element/Name;"}}},
		"com/sun/source/doctree/CommentTree": {Name: "com/sun/source/doctree/CommentTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getBody", "()Ljava/lang/String;"}}},
		"com/sun/source/doctree/InheritDocTree": {Name: "com/sun/source/doctree/InheritDocTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getTagName", "()Ljava/lang/String;"}, {"isInline", "()Z"}}},
		"com/sun/source/doctree/ValueTree": {Name: "com/sun/source/doctree/ValueTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getReference", "()Lcom/sun/source/doctree/ReferenceTree;"}, {"getFormat", "()Lcom/sun/source/doctree/TextTree;"}, {"getTagName", "()Ljava/lang/String;"}, {"isInline", "()Z"}}},
		"com/sun/source/doctree/ErroneousTree": {Name: "com/sun/source/doctree/ErroneousTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getBody", "()Ljava/lang/String;"}, {"getDiagnostic", "()Ljavax/tools/Diagnostic;"}}},
		"com/sun/source/doctree/DocRootTree": {Name: "com/sun/source/doctree/DocRootTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getTagName", "()Ljava/lang/String;"}, {"isInline", "()Z"}}},
		"com/sun/source/doctree/StartElementTree": {Name: "com/sun/source/doctree/StartElementTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getName", "()Ljavax/lang/model/element/Name;"}, {"getAttributes", "()Ljava/util/List;"}, {"isSelfClosing", "()Z"}}},
		"com/sun/source/doctree/EndElementTree": {Name: "com/sun/source/doctree/EndElementTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getName", "()Ljavax/lang/model/element/Name;"}}},
		"com/sun/source/doctree/AttributeTree": {Name: "com/sun/source/doctree/AttributeTree", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"getName", "()Ljavax/lang/model/element/Name;"}, {"getValue", "()Ljava/util/List;"}, {"getValueKind", "()Lcom/sun/source/doctree/AttributeTree$ValueKind;"}}},
		"com/sun/source/doctree/AttributeTree$ValueKind": {Name: "com/sun/source/doctree/AttributeTree$ValueKind", Super: "java/lang/Enum", Size: 24},
		"com/sun/source/doctree/DocTree$Kind":            {Name: "com/sun/source/doctree/DocTree$Kind", Super: "java/lang/Enum", Size: 24},
		"com/sun/source/doctree/DocTreeVisitor": {Name: "com/sun/source/doctree/DocTreeVisitor", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"visitText", "(Lcom/sun/source/doctree/TextTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitDocComment", "(Lcom/sun/source/doctree/DocCommentTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitAuthor", "(Lcom/sun/source/doctree/AuthorTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitParam", "(Lcom/sun/source/doctree/ParamTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitReturn", "(Lcom/sun/source/doctree/ReturnTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitThrows", "(Lcom/sun/source/doctree/ThrowsTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitSee", "(Lcom/sun/source/doctree/SeeTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitLink", "(Lcom/sun/source/doctree/LinkTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitLiteral", "(Lcom/sun/source/doctree/LiteralTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitIdentifier", "(Lcom/sun/source/doctree/IdentifierTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitReference", "(Lcom/sun/source/doctree/ReferenceTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitUnknownBlockTag", "(Lcom/sun/source/doctree/UnknownBlockTagTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitUnknownInlineTag", "(Lcom/sun/source/doctree/UnknownInlineTagTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitSince", "(Lcom/sun/source/doctree/SinceTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitVersion", "(Lcom/sun/source/doctree/VersionTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitDeprecated", "(Lcom/sun/source/doctree/DeprecatedTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitDocRoot", "(Lcom/sun/source/doctree/DocRootTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitDocType", "(Lcom/sun/source/doctree/DocTypeTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitComment", "(Lcom/sun/source/doctree/CommentTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitEntity", "(Lcom/sun/source/doctree/EntityTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitInheritDoc", "(Lcom/sun/source/doctree/InheritDocTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitValue", "(Lcom/sun/source/doctree/ValueTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitErroneous", "(Lcom/sun/source/doctree/ErroneousTree;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"visitOther", "(Lcom/sun/source/doctree/DocTree;Ljava/lang/Object;)Ljava/lang/Object;"},
			}},
		"jdk/javadoc/doclet/Doclet": {Name: "jdk/javadoc/doclet/Doclet", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"init", "(Ljava/util/Locale;Ljdk/javadoc/doclet/Reporter;)V"},
				{"getName", "()Ljava/lang/String;"},
				{"getSupportedOptions", "()Ljava/util/Set;"},
				{"getSupportedSourceVersion", "()Ljavax/lang/model/SourceVersion;"},
				{"run", "(Ljdk/javadoc/doclet/DocletEnvironment;)Z"},
			}},
		"jdk/javadoc/doclet/Doclet$Option": {Name: "jdk/javadoc/doclet/Doclet$Option", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getArgumentCount", "()I"},
				{"getDescription", "()Ljava/lang/String;"},
				{"getKind", "()Ljdk/javadoc/doclet/Doclet$Option$Kind;"},
				{"getNames", "()Ljava/util/List;"},
				{"getParameters", "()Ljava/lang/String;"},
				{"process", "(Ljava/lang/String;Ljava/util/List;)Z"},
			}},
		"jdk/javadoc/doclet/Doclet$Option$Kind": {Name: "jdk/javadoc/doclet/Doclet$Option$Kind", Super: "java/lang/Enum", Size: 24},
		"jdk/javadoc/doclet/Reporter": {Name: "jdk/javadoc/doclet/Reporter", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"print", "(Ljavax/tools/Diagnostic$Kind;Ljava/lang/String;)V"},
				{"print", "(Ljavax/tools/Diagnostic$Kind;Lcom/sun/source/util/DocTreePath;Ljava/lang/String;)V"},
				{"print", "(Ljavax/tools/Diagnostic$Kind;Lcom/sun/source/util/DocTreePath;IIILjava/lang/String;)V"},
				{"print", "(Ljavax/tools/Diagnostic$Kind;Ljavax/lang/model/element/Element;Ljava/lang/String;)V"},
				{"print", "(Ljavax/tools/Diagnostic$Kind;Ljavax/tools/FileObject;IIILjava/lang/String;)V"},
				{"getStandardWriter", "()Ljava/io/PrintWriter;"},
				{"getDiagnosticWriter", "()Ljava/io/PrintWriter;"},
			}},
		"jdk/javadoc/doclet/DocletEnvironment": {Name: "jdk/javadoc/doclet/DocletEnvironment", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getSpecifiedElements", "()Ljava/util/Set;"},
				{"getIncludedElements", "()Ljava/util/Set;"},
				{"getDocTrees", "()Lcom/sun/source/util/DocTrees;"},
				{"getElementUtils", "()Ljavax/lang/model/util/Elements;"},
				{"getTypeUtils", "()Ljavax/lang/model/util/Types;"},
				{"isIncluded", "(Ljavax/lang/model/element/Element;)Z"},
				{"isSelected", "(Ljavax/lang/model/element/Element;)Z"},
				{"getJavaFileManager", "()Ljavax/tools/JavaFileManager;"},
				{"getSourceVersion", "()Ljavax/lang/model/SourceVersion;"},
				{"getModuleMode", "()Ljdk/javadoc/doclet/DocletEnvironment$ModuleMode;"},
				{"getFileKind", "(Ljavax/lang/model/element/TypeElement;)Ljavax/tools/JavaFileObject$Kind;"},
			}},
		"jdk/javadoc/doclet/DocletEnvironment$ModuleMode": {Name: "jdk/javadoc/doclet/DocletEnvironment$ModuleMode", Super: "java/lang/Enum", Size: 24},
	}
	for name, def := range defs {
		builtinDefs[name] = def
	}

	ifaces := map[string][]string{
		"jc/ElementsImpl":              {"javax/lang/model/util/Elements"},
		"jc/TypesImpl":                 {"javax/lang/model/util/Types"},
		"jc/ProcessingEnvironmentImpl": {"javax/annotation/processing/ProcessingEnvironment"},
		"jc/RoundEnvironmentImpl":      {"javax/annotation/processing/RoundEnvironment"},
		"jc/MessagerImpl":              {"javax/annotation/processing/Messager"},
		"jc/FilerImpl":                 {"javax/annotation/processing/Filer"},
		"jc/ReporterImpl":              {"jdk/javadoc/doclet/Reporter"},
		"jc/DocletEnvironmentImpl":     {"jdk/javadoc/doclet/DocletEnvironment"},
		"jc/DocTreeImpl": {
			"com/sun/source/doctree/DocTree", "com/sun/source/doctree/TextTree",
			"com/sun/source/doctree/BlockTagTree", "com/sun/source/doctree/InlineTagTree",
			"com/sun/source/doctree/AuthorTree", "com/sun/source/doctree/ParamTree",
			"com/sun/source/doctree/ReturnTree", "com/sun/source/doctree/ThrowsTree",
			"com/sun/source/doctree/SeeTree", "com/sun/source/doctree/LinkTree",
			"com/sun/source/doctree/LiteralTree", "com/sun/source/doctree/IdentifierTree",
			"com/sun/source/doctree/ReferenceTree", "com/sun/source/doctree/UnknownBlockTagTree",
			"com/sun/source/doctree/UnknownInlineTagTree", "com/sun/source/doctree/SinceTree",
			"com/sun/source/doctree/VersionTree", "com/sun/source/doctree/DeprecatedTree",
			"com/sun/source/doctree/DocTypeTree", "com/sun/source/doctree/EntityTree",
			"com/sun/source/doctree/CommentTree", "com/sun/source/doctree/InheritDocTree",
			"com/sun/source/doctree/ValueTree", "com/sun/source/doctree/ErroneousTree",
			"com/sun/source/doctree/DocRootTree", "com/sun/source/doctree/StartElementTree",
			"com/sun/source/doctree/EndElementTree", "com/sun/source/doctree/AttributeTree",
		},
		"jc/DocCommentTreeImpl":        {"com/sun/source/doctree/DocCommentTree", "com/sun/source/doctree/DocTree"},
		"jc/CompilationUnitImpl":       {"com/sun/source/tree/CompilationUnitTree", "com/sun/source/tree/Tree"},
		"com/sun/source/util/DocTrees": {"javax/tools/OptionChecker"},
		"com/sun/source/doctree/DocCommentTree": {
			"com/sun/source/doctree/DocTree",
		},
		"com/sun/source/doctree/TextTree":             {"com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/BlockTagTree":         {"com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/InlineTagTree":        {"com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/AuthorTree":           {"com/sun/source/doctree/BlockTagTree", "com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/ParamTree":            {"com/sun/source/doctree/BlockTagTree", "com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/ReturnTree":           {"com/sun/source/doctree/BlockTagTree", "com/sun/source/doctree/InlineTagTree", "com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/ThrowsTree":           {"com/sun/source/doctree/BlockTagTree", "com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/SeeTree":              {"com/sun/source/doctree/BlockTagTree", "com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/LinkTree":             {"com/sun/source/doctree/InlineTagTree", "com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/LiteralTree":          {"com/sun/source/doctree/InlineTagTree", "com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/IdentifierTree":       {"com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/ReferenceTree":        {"com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/UnknownBlockTagTree":  {"com/sun/source/doctree/BlockTagTree", "com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/UnknownInlineTagTree": {"com/sun/source/doctree/InlineTagTree", "com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/SinceTree":            {"com/sun/source/doctree/BlockTagTree", "com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/VersionTree":          {"com/sun/source/doctree/BlockTagTree", "com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/DeprecatedTree":       {"com/sun/source/doctree/BlockTagTree", "com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/DocTypeTree":          {"com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/EntityTree":           {"com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/CommentTree":          {"com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/InheritDocTree":       {"com/sun/source/doctree/InlineTagTree", "com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/ValueTree":            {"com/sun/source/doctree/InlineTagTree", "com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/ErroneousTree":        {"com/sun/source/doctree/TextTree", "com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/DocRootTree":          {"com/sun/source/doctree/InlineTagTree", "com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/StartElementTree":     {"com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/EndElementTree":       {"com/sun/source/doctree/DocTree"},
		"com/sun/source/doctree/AttributeTree":        {"com/sun/source/doctree/DocTree"},
		"com/sun/source/util/DocSourcePositions":      {"com/sun/source/util/SourcePositions"},
		"jdk/javadoc/internal/api/JavadocTool":        {"javax/tools/DocumentationTool", "javax/tools/Tool", "javax/tools/OptionChecker"},
		"jdk/javadoc/internal/api/JavadocTaskImpl":    {"javax/tools/DocumentationTool$DocumentationTask", "java/util/concurrent/Callable"},
	}
	for k, v := range ifaces {
		builtinIfaces[k] = v
	}

	// Enum constants.
	docTreeKinds := []string{
		"ATTRIBUTE", "AUTHOR", "CODE", "COMMENT", "DEPRECATED", "DOC_COMMENT",
		"DOC_ROOT", "DOC_TYPE", "END_ELEMENT", "ENTITY", "ERRONEOUS", "ESCAPE",
		"EXCEPTION", "HIDDEN", "IDENTIFIER", "INDEX", "INHERIT_DOC", "LINK",
		"LINK_PLAIN", "LITERAL", "PARAM", "PROVIDES", "REFERENCE", "RETURN",
		"SEE", "SERIAL", "SERIAL_DATA", "SERIAL_FIELD", "SINCE", "SNIPPET",
		"SPEC", "START_ELEMENT", "SYSTEM_PROPERTY", "SUMMARY", "TEXT", "THROWS",
		"UNKNOWN_BLOCK_TAG", "UNKNOWN_INLINE_TAG", "USES", "VALUE", "VERSION", "OTHER",
	}
	for i, n := range docTreeKinds {
		staticKinds["com/sun/source/doctree/DocTree$Kind."+n] = fmt.Sprintf("doctree_kind_%d", i)
	}
	builtinEnumNames["com/sun/source/doctree/DocTree$Kind"] = docTreeKinds
	optionKinds := []string{"EXTENDED", "STANDARD", "OTHER"}
	for i, n := range optionKinds {
		staticKinds["jdk/javadoc/doclet/Doclet$Option$Kind."+n] = fmt.Sprintf("docopt_kind_%d", i)
	}
	builtinEnumNames["jdk/javadoc/doclet/Doclet$Option$Kind"] = optionKinds
	moduleModes := []string{"API", "ALL"}
	for i, n := range moduleModes {
		staticKinds["jdk/javadoc/doclet/DocletEnvironment$ModuleMode."+n] = fmt.Sprintf("docmode_%d", i)
	}
	builtinEnumNames["jdk/javadoc/doclet/DocletEnvironment$ModuleMode"] = moduleModes
	attrKinds := []string{"EMPTY", "UNQUOTED", "SINGLE", "DOUBLE"}
	for i, n := range attrKinds {
		staticKinds["com/sun/source/doctree/AttributeTree$ValueKind."+n] = fmt.Sprintf("docattr_kind_%d", i)
	}
	builtinEnumNames["com/sun/source/doctree/AttributeTree$ValueKind"] = attrKinds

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

	docReq := []string{
		"javax/tools/DocumentationTool", "javax/tools/JavaFileManager",
		"javax/tools/JavaFileObject", "javax/tools/Diagnostic", "javax/tools/Diagnostic$Kind",
		"javax/tools/DiagnosticListener", "javax/tools/StandardLocation",
		"jdk/javadoc/doclet/Doclet", "jdk/javadoc/doclet/Reporter",
		"jdk/javadoc/doclet/DocletEnvironment", "jdk/javadoc/internal/api/JavadocTool",
		"jdk/javadoc/internal/api/JavadocTaskImpl", "java/util/ArrayList",
		"java/util/LinkedHashSet", "java/util/HashSet", "java/util/Map", "java/util/List",
		"java/util/Set", "java/lang/Boolean", "java/lang/Class",
		"javax/lang/model/element/Element", "javax/lang/model/element/TypeElement",
		"javax/lang/model/element/PackageElement", "javax/lang/model/element/ExecutableElement",
		"javax/lang/model/element/VariableElement", "javax/lang/model/element/ElementKind",
		"javax/lang/model/element/Modifier", "javax/lang/model/element/NestingKind",
		"javax/lang/model/element/Name", "javax/lang/model/type/TypeMirror",
		"javax/lang/model/type/TypeKind", "javax/lang/model/SourceVersion",
		"javax/lang/model/util/Elements", "javax/lang/model/util/Types",
		"com/sun/source/util/DocTrees", "com/sun/source/util/DocTreePath",
		"com/sun/source/util/TreePath", "com/sun/source/doctree/DocCommentTree",
		"com/sun/source/doctree/DocTree", "com/sun/source/doctree/DocTree$Kind",
		"com/sun/source/doctree/TextTree", "com/sun/source/doctree/BlockTagTree",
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
		"com/sun/source/doctree/ErroneousTree", "javax/tools/JavaFileObject$Kind",
		"java/io/PrintWriter", "java/nio/file/Path", "java/lang/CharSequence",
		"jc/NameImpl", "jc/ElementImpl", "jc/TypeMirrorImpl", "jc/ElementsImpl",
		"jc/TypesImpl", "jc/ReporterImpl", "jc/DocletEnvironmentImpl",
		"jc/DocTreeImpl", "jc/DocCommentTreeImpl",
	}
	req := func(in *Intrinsic) *Intrinsic { in.Requires = docReq; return in }

	// DocumentationTool / JavadocTool.
	for _, own := range []string{"javax/tools/DocumentationTool", "jdk/javadoc/internal/api/JavadocTool"} {
		add(own, "run", "(Ljava/io/InputStream;Ljava/io/OutputStream;Ljava/io/OutputStream;[Ljava/lang/String;)I",
			req(&Intrinsic{Sym: "jc_doc_run", Dispatch: "jc_doc_run", Ret: "i32", Params: []string{"i64", "i64", "i64", "i64", "i64"}, Instance: true}))
		disp(own, "getTask", "(Ljava/io/Writer;Ljavax/tools/JavaFileManager;Ljavax/tools/DiagnosticListener;Ljava/lang/Class;Ljava/lang/Iterable;Ljava/lang/Iterable;)Ljavax/tools/DocumentationTool$DocumentationTask;",
			"jc_doc_getTask", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64")
		disp(own, "getTask", "(Ljava/io/Writer;Ljavax/tools/JavaFileManager;Ljavax/tools/DiagnosticListener;Ljava/lang/Iterable;Ljava/lang/Iterable;Ljava/lang/Iterable;)Ljavax/tools/DocumentationTool$DocumentationTask;",
			"jc_doc_getTask_legacy", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64")
		disp(own, "getStandardFileManager", "(Ljavax/tools/DiagnosticListener;Ljava/util/Locale;Ljava/nio/charset/Charset;)Ljavax/tools/StandardJavaFileManager;",
			"jc_tool_compiler_getStandardFileManager", "i64", "i64", "i64", "i64", "i64")
		disp(own, "isSupportedOption", "(Ljava/lang/String;)I", "jc_doc_isSupportedOption", "i32", "i64", "i64")
		disp(own, "name", "()Ljava/lang/String;", "jc_doc_name", "i64", "i64")
		disp(own, "getSourceVersions", "()Ljava/util/Set;", "jc_tool_source_versions", "i64", "i64")
	}
	reg("jdk/javadoc/internal/api/JavadocTool", "<init>", "()V", "jc_tool_noop", "void", true, "i64")
	// DocumentationTask implementation.
	reg("jdk/javadoc/internal/api/JavadocTaskImpl", "<init>", "()V", "jc_tool_noop", "void", true, "i64")
	for _, own := range []string{"jdk/javadoc/internal/api/JavadocTaskImpl", "javax/tools/DocumentationTool$DocumentationTask"} {
		add(own, "call", "()Ljava/lang/Boolean;", req(&Intrinsic{Sym: "jc_doc_task_call", Ret: "i64", Params: []string{"i64"}, Instance: true}))
		add(own, "call", "()Ljava/lang/Object;", req(&Intrinsic{Sym: "jc_doc_task_call", Ret: "i64", Params: []string{"i64"}, Instance: true}))
		add(own, "addModules", "(Ljava/lang/Iterable;)V", req(&Intrinsic{Sym: "jc_doc_task_addModules", Ret: "void", Params: []string{"i64", "i64"}, Instance: true}))
		add(own, "setLocale", "(Ljava/util/Locale;)V", req(&Intrinsic{Sym: "jc_doc_task_setLocale", Ret: "void", Params: []string{"i64", "i64"}, Instance: true}))
	}

	// Reporter.
	repOwners := []string{"jdk/javadoc/doclet/Reporter", "jc/ReporterImpl"}
	for _, own := range repOwners {
		disp(own, "print", "(Ljavax/tools/Diagnostic$Kind;Ljava/lang/String;)V", "jc_doc_reporter_print2", "void", "i64", "i64", "i64")
		disp(own, "print", "(Ljavax/tools/Diagnostic$Kind;Lcom/sun/source/util/DocTreePath;Ljava/lang/String;)V", "jc_doc_reporter_print3p", "void", "i64", "i64", "i64", "i64")
		disp(own, "print", "(Ljavax/tools/Diagnostic$Kind;Ljavax/lang/model/element/Element;Ljava/lang/String;)V", "jc_doc_reporter_print3e", "void", "i64", "i64", "i64", "i64")
		disp(own, "print", "(Ljavax/tools/Diagnostic$Kind;Lcom/sun/source/util/DocTreePath;IIILjava/lang/String;)V", "jc_doc_reporter_print6", "void", "i64", "i64", "i64", "i32", "i32", "i32", "i64")
		disp(own, "print", "(Ljavax/tools/Diagnostic$Kind;Ljavax/tools/FileObject;IIILjava/lang/String;)V", "jc_doc_reporter_print6", "void", "i64", "i64", "i64", "i32", "i32", "i32", "i64")
		disp(own, "getStandardWriter", "()Ljava/io/PrintWriter;", "jc_doc_reporter_stdwriter", "i64", "i64")
		disp(own, "getDiagnosticWriter", "()Ljava/io/PrintWriter;", "jc_doc_reporter_diagwriter", "i64", "i64")
	}

	// DocletEnvironment.
	envOwners := []string{"jdk/javadoc/doclet/DocletEnvironment", "jc/DocletEnvironmentImpl"}
	for _, own := range envOwners {
		disp(own, "getSpecifiedElements", "()Ljava/util/Set;", "jc_doc_env_specified", "i64", "i64")
		disp(own, "getIncludedElements", "()Ljava/util/Set;", "jc_doc_env_included", "i64", "i64")
		disp(own, "getDocTrees", "()Lcom/sun/source/util/DocTrees;", "jc_doc_env_doctrees", "i64", "i64")
		disp(own, "getElementUtils", "()Ljavax/lang/model/util/Elements;", "jc_doc_env_elements", "i64", "i64")
		disp(own, "getTypeUtils", "()Ljavax/lang/model/util/Types;", "jc_doc_env_types", "i64", "i64")
		disp(own, "isIncluded", "(Ljavax/lang/model/element/Element;)Z", "jc_doc_env_isincluded", "i32", "i64", "i64")
		disp(own, "isSelected", "(Ljavax/lang/model/element/Element;)Z", "jc_doc_env_isselected", "i32", "i64", "i64")
		disp(own, "getJavaFileManager", "()Ljavax/tools/JavaFileManager;", "jc_doc_env_fm", "i64", "i64")
		disp(own, "getSourceVersion", "()Ljavax/lang/model/SourceVersion;", "jc_doc_env_sourceversion", "i64", "i64")
		disp(own, "getModuleMode", "()Ljdk/javadoc/doclet/DocletEnvironment$ModuleMode;", "jc_doc_env_modulemode", "i64", "i64")
		disp(own, "getFileKind", "(Ljavax/lang/model/element/TypeElement;)Ljavax/tools/JavaFileObject$Kind;", "jc_doc_env_filekind", "i64", "i64", "i64")
	}
	reg("jc/DocletEnvironmentImpl", "<init>", "()V", "jc_tool_noop", "void", true, "i64")

	// Doclet.Option (usually implemented by user classes).
	optOwners := []string{"jdk/javadoc/doclet/Doclet$Option"}
	for _, own := range optOwners {
		disp(own, "getArgumentCount", "()I", "jc_doc_opt_argcount", "i32", "i64")
		disp(own, "getDescription", "()Ljava/lang/String;", "jc_doc_opt_description", "i64", "i64")
		disp(own, "getKind", "()Ljdk/javadoc/doclet/Doclet$Option$Kind;", "jc_doc_opt_kind", "i64", "i64")
		disp(own, "getNames", "()Ljava/util/List;", "jc_doc_opt_names", "i64", "i64")
		disp(own, "getParameters", "()Ljava/lang/String;", "jc_doc_opt_parameters", "i64", "i64")
		disp(own, "process", "(Ljava/lang/String;Ljava/util/List;)Z", "jc_doc_opt_process", "i32", "i64", "i64", "i64")
	}

	// Element / TypeElement / ExecutableElement / VariableElement / PackageElement.
	elemOwners := []string{
		"javax/lang/model/element/Element", "javax/lang/model/element/TypeElement",
		"javax/lang/model/element/ExecutableElement", "javax/lang/model/element/VariableElement",
		"javax/lang/model/element/PackageElement", "javax/lang/model/element/TypeParameterElement",
		"jc/ElementImpl",
	}
	for _, own := range elemOwners {
		disp(own, "asType", "()Ljavax/lang/model/type/TypeMirror;", "jc_doc_elem_asType", "i64", "i64")
		disp(own, "getKind", "()Ljavax/lang/model/element/ElementKind;", "jc_doc_elem_getKind", "i64", "i64")
		disp(own, "getModifiers", "()Ljava/util/Set;", "jc_doc_elem_getModifiers", "i64", "i64")
		disp(own, "getSimpleName", "()Ljavax/lang/model/element/Name;", "jc_doc_elem_simpleName", "i64", "i64")
		disp(own, "getEnclosingElement", "()Ljavax/lang/model/element/Element;", "jc_doc_elem_enclosing", "i64", "i64")
		disp(own, "getEnclosedElements", "()Ljava/util/List;", "jc_doc_elem_enclosed", "i64", "i64")
		disp(own, "getAnnotationMirrors", "()Ljava/util/List;", "jc_doc_elem_annomirrors", "i64", "i64")
		disp(own, "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", "jc_model_null", "i64", "i64", "i64")
		disp(own, "getAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", "jc_model_empty_anno_array", "i64", "i64", "i64")
		disp(own, "getAnnotations", "()[Ljava/lang/annotation/Annotation;", "jc_model_empty_anno_array", "i64", "i64")
		disp(own, "accept", "(Ljavax/lang/model/element/ElementVisitor;Ljava/lang/Object;)Ljava/lang/Object;", "jc_model_null2", "i64", "i64", "i64", "i64")
		disp(own, "equals", "(Ljava/lang/Object;)Z", "jc_doc_elem_equals", "i32", "i64", "i64")
		disp(own, "hashCode", "()I", "jc_doc_elem_hashCode", "i32", "i64")
		disp(own, "toString", "()Ljava/lang/String;", "jc_doc_elem_toString", "i64", "i64")
	}
	for _, own := range []string{"javax/lang/model/element/TypeElement", "javax/lang/model/element/PackageElement", "javax/lang/model/element/QualifiedNameable", "jc/ElementImpl"} {
		disp(own, "getQualifiedName", "()Ljavax/lang/model/element/Name;", "jc_doc_elem_qualifiedName", "i64", "i64")
	}
	for _, own := range []string{"javax/lang/model/element/TypeElement", "jc/ElementImpl"} {
		disp(own, "getNestingKind", "()Ljavax/lang/model/element/NestingKind;", "jc_doc_elem_nesting", "i64", "i64")
		disp(own, "getSuperclass", "()Ljavax/lang/model/type/TypeMirror;", "jc_doc_elem_superclass", "i64", "i64")
		disp(own, "getInterfaces", "()Ljava/util/List;", "jc_doc_elem_interfaces", "i64", "i64")
		disp(own, "getTypeParameters", "()Ljava/util/List;", "jc_doc_elem_emptyList", "i64", "i64")
		disp(own, "getRecordComponents", "()Ljava/util/List;", "jc_doc_elem_emptyList", "i64", "i64")
		disp(own, "getPermittedSubclasses", "()Ljava/util/List;", "jc_doc_elem_emptyList", "i64", "i64")
		disp(own, "isUnnamed", "()Z", "jc_doc_elem_zero", "i32", "i64")
	}
	for _, own := range []string{"javax/lang/model/element/ExecutableElement", "jc/ElementImpl"} {
		disp(own, "getReturnType", "()Ljavax/lang/model/type/TypeMirror;", "jc_doc_elem_returnType", "i64", "i64")
		disp(own, "getParameters", "()Ljava/util/List;", "jc_doc_elem_parameters", "i64", "i64")
		disp(own, "getReceiverType", "()Ljavax/lang/model/type/TypeMirror;", "jc_doc_elem_returnType", "i64", "i64")
		disp(own, "isVarArgs", "()Z", "jc_doc_elem_zero", "i32", "i64")
		disp(own, "isDefault", "()Z", "jc_doc_elem_zero", "i32", "i64")
		disp(own, "getThrownTypes", "()Ljava/util/List;", "jc_doc_elem_thrownTypes", "i64", "i64")
		disp(own, "getDefaultValue", "()Ljavax/lang/model/element/AnnotationValue;", "jc_model_null", "i64", "i64")
	}
	for _, own := range []string{"javax/lang/model/element/VariableElement", "jc/ElementImpl"} {
		disp(own, "getConstantValue", "()Ljava/lang/Object;", "jc_model_null", "i64", "i64")
		disp(own, "isUnnamed", "()Z", "jc_doc_elem_zero", "i32", "i64")
	}
	reg("jc/ElementImpl", "<init>", "()V", "jc_tool_noop", "void", true, "i64")
	disp("jc/ElementImpl", "getParameters", "()Ljava/util/List;", "jc_doc_elem_parameters", "i64", "i64")
	disp("jc/ElementImpl", "getThrownTypes", "()Ljava/util/List;", "jc_doc_elem_thrownTypes", "i64", "i64")
	disp("jc/ElementImpl", "getDefaultValue", "()Ljavax/lang/model/element/AnnotationValue;", "jc_model_null", "i64", "i64")
	disp("jc/ElementImpl", "getConstantValue", "()Ljava/lang/Object;", "jc_model_null", "i64", "i64")

	// Elements implementation.
	elOwners := []string{"javax/lang/model/util/Elements", "jc/ElementsImpl"}
	for _, own := range elOwners {
		disp(own, "getPackageElement", "(Ljava/lang/CharSequence;)Ljavax/lang/model/element/PackageElement;", "jc_doc_getPackageElement", "i64", "i64", "i64")
		disp(own, "getTypeElement", "(Ljava/lang/CharSequence;)Ljavax/lang/model/element/TypeElement;", "jc_doc_getTypeElement", "i64", "i64", "i64")
		disp(own, "getPackageOf", "(Ljavax/lang/model/element/Element;)Ljavax/lang/model/element/PackageElement;", "jc_doc_getPackageOf", "i64", "i64", "i64")
		disp(own, "getBinaryName", "(Ljavax/lang/model/element/TypeElement;)Ljavax/lang/model/element/Name;", "jc_doc_getBinaryName", "i64", "i64", "i64")
		disp(own, "getAllMembers", "(Ljavax/lang/model/element/TypeElement;)Ljava/util/List;", "jc_doc_getAllMembers", "i64", "i64", "i64")
		disp(own, "getDocComment", "(Ljavax/lang/model/element/Element;)Ljava/lang/String;", "jc_doc_getDocComment", "i64", "i64", "i64")
		disp(own, "isDeprecated", "(Ljavax/lang/model/element/Element;)Z", "jc_doc_isDeprecated", "i32", "i64", "i64")
		disp(own, "getName", "(Ljava/lang/CharSequence;)Ljavax/lang/model/element/Name;", "jc_doc_getName", "i64", "i64", "i64")
		disp(own, "getOutermostTypeElement", "(Ljavax/lang/model/element/Element;)Ljavax/lang/model/element/TypeElement;", "jc_doc_getOutermost", "i64", "i64", "i64")
		disp(own, "getFileObjectOf", "(Ljavax/lang/model/element/Element;)Ljavax/tools/JavaFileObject;", "jc_doc_getFileObjectOf", "i64", "i64", "i64")
		disp(own, "getModuleElement", "(Ljava/lang/CharSequence;)Ljavax/lang/model/element/ModuleElement;", "jc_model_null", "i64", "i64", "i64")
		disp(own, "getElementValuesWithDefaults", "(Ljavax/lang/model/element/AnnotationMirror;)Ljava/util/Map;", "jc_model_empty_map", "i64", "i64", "i64")
		disp(own, "hides", "(Ljavax/lang/model/element/Element;Ljavax/lang/model/element/Element;)Z", "jc_model_zero2", "i32", "i64", "i64", "i64")
		disp(own, "overrides", "(Ljavax/lang/model/element/ExecutableElement;Ljavax/lang/model/element/ExecutableElement;Ljavax/lang/model/element/TypeElement;)Z", "jc_model_zero3", "i32", "i64", "i64", "i64", "i64")
		disp(own, "getConstantExpression", "(Ljava/lang/Object;)Ljava/lang/String;", "jc_model_toString", "i64", "i64", "i64")
		disp(own, "printElements", "(Ljava/io/Writer;[Ljavax/lang/model/element/Element;)V", "jc_model_noop2_3", "void", "i64", "i64", "i64")
		disp(own, "isFunctionalInterface", "(Ljavax/lang/model/element/TypeElement;)Z", "jc_doc_elem_zero2", "i32", "i64", "i64")
	}
	reg("jc/ElementsImpl", "<init>", "()V", "jc_tool_noop", "void", true, "i64")

	// Types implementation.
	tyOwners := []string{"javax/lang/model/util/Types", "jc/TypesImpl"}
	for _, own := range tyOwners {
		disp(own, "asElement", "(Ljavax/lang/model/type/TypeMirror;)Ljavax/lang/model/element/Element;", "jc_doc_types_asElement", "i64", "i64", "i64")
		disp(own, "isSameType", "(Ljavax/lang/model/type/TypeMirror;Ljavax/lang/model/type/TypeMirror;)Z", "jc_doc_types_same", "i32", "i64", "i64", "i64")
		disp(own, "isSubtype", "(Ljavax/lang/model/type/TypeMirror;Ljavax/lang/model/type/TypeMirror;)Z", "jc_doc_types_same", "i32", "i64", "i64", "i64")
		disp(own, "isAssignable", "(Ljavax/lang/model/type/TypeMirror;Ljavax/lang/model/type/TypeMirror;)Z", "jc_doc_types_same", "i32", "i64", "i64", "i64")
		disp(own, "contains", "(Ljavax/lang/model/type/TypeMirror;Ljavax/lang/model/type/TypeMirror;)Z", "jc_doc_types_same", "i32", "i64", "i64", "i64")
		disp(own, "erasure", "(Ljavax/lang/model/type/TypeMirror;)Ljavax/lang/model/type/TypeMirror;", "jc_doc_types_identity", "i64", "i64", "i64")
		disp(own, "capture", "(Ljavax/lang/model/type/TypeMirror;)Ljavax/lang/model/type/TypeMirror;", "jc_doc_types_identity", "i64", "i64", "i64")
		disp(own, "asMemberOf", "(Ljavax/lang/model/type/DeclaredType;Ljavax/lang/model/element/Element;)Ljavax/lang/model/type/TypeMirror;", "jc_doc_types_identity", "i64", "i64", "i64")
		disp(own, "directSupertypes", "(Ljavax/lang/model/type/TypeMirror;)Ljava/util/List;", "jc_doc_types_emptyList", "i64", "i64", "i64")
		disp(own, "isSubsignature", "(Ljavax/lang/model/type/ExecutableType;Ljavax/lang/model/type/ExecutableType;)Z", "jc_doc_types_same", "i32", "i64", "i64", "i64")
	}
	reg("jc/TypesImpl", "<init>", "()V", "jc_tool_noop", "void", true, "i64")

	// ProcessingEnvironment / RoundEnvironment / Messager / Filer used by
	// in-process annotation processing.
	for _, own := range []string{"javax/annotation/processing/ProcessingEnvironment", "jc/ProcessingEnvironmentImpl"} {
		disp(own, "getOptions", "()Ljava/util/Map;", "jc_proc_env_options", "i64", "i64")
		disp(own, "getMessager", "()Ljavax/annotation/processing/Messager;", "jc_proc_env_messager", "i64", "i64")
		disp(own, "getFiler", "()Ljavax/annotation/processing/Filer;", "jc_proc_env_filer", "i64", "i64")
		disp(own, "getElementUtils", "()Ljavax/lang/model/util/Elements;", "jc_doc_env_elements", "i64", "i64")
		disp(own, "getTypeUtils", "()Ljavax/lang/model/util/Types;", "jc_doc_env_types", "i64", "i64")
		disp(own, "getSourceVersion", "()Ljavax/lang/model/SourceVersion;", "jc_doc_env_sourceversion", "i64", "i64")
		disp(own, "getLocale", "()Ljava/util/Locale;", "jc_proc_env_locale", "i64", "i64")
		disp(own, "isPreviewEnabled", "()Z", "jc_doc_elem_zero", "i32", "i64")
	}
	reg("jc/ProcessingEnvironmentImpl", "<init>", "()V", "jc_tool_noop", "void", true, "i64")
	for _, own := range []string{"javax/annotation/processing/RoundEnvironment", "jc/RoundEnvironmentImpl"} {
		disp(own, "processingOver", "()Z", "jc_proc_round_over", "i32", "i64")
		disp(own, "errorRaised", "()Z", "jc_proc_round_error", "i32", "i64")
		disp(own, "getRootElements", "()Ljava/util/Set;", "jc_proc_round_roots", "i64", "i64")
		disp(own, "getElementsAnnotatedWith", "(Ljavax/lang/model/element/TypeElement;)Ljava/util/Set;", "jc_proc_round_annotated", "i64", "i64", "i64")
		disp(own, "getElementsAnnotatedWith", "(Ljava/lang/Class;)Ljava/util/Set;", "jc_proc_round_annotatedClass", "i64", "i64", "i64")
		disp(own, "getElementsAnnotatedWithAny", "([Ljavax/lang/model/element/TypeElement;)Ljava/util/Set;", "jc_proc_round_emptySet", "i64", "i64", "i64")
		disp(own, "getElementsAnnotatedWithAny", "(Ljava/util/Set;)Ljava/util/Set;", "jc_proc_round_emptySet", "i64", "i64", "i64")
	}
	reg("jc/RoundEnvironmentImpl", "<init>", "()V", "jc_tool_noop", "void", true, "i64")
	for _, own := range []string{"javax/annotation/processing/Messager", "jc/MessagerImpl"} {
		disp(own, "printMessage", "(Ljavax/tools/Diagnostic$Kind;Ljava/lang/CharSequence;)V", "jc_proc_msg2", "void", "i64", "i64", "i64")
		disp(own, "printMessage", "(Ljavax/tools/Diagnostic$Kind;Ljava/lang/CharSequence;Ljavax/lang/model/element/Element;)V", "jc_proc_msg3", "void", "i64", "i64", "i64", "i64")
		disp(own, "printMessage", "(Ljavax/tools/Diagnostic$Kind;Ljava/lang/CharSequence;Ljavax/lang/model/element/Element;Ljavax/lang/model/element/AnnotationMirror;)V", "jc_proc_msg4", "void", "i64", "i64", "i64", "i64", "i64")
		disp(own, "printMessage", "(Ljavax/tools/Diagnostic$Kind;Ljava/lang/CharSequence;Ljavax/lang/model/element/Element;Ljavax/lang/model/element/AnnotationMirror;Ljavax/lang/model/element/AnnotationValue;)V", "jc_proc_msg5", "void", "i64", "i64", "i64", "i64", "i64", "i64")
	}
	for _, nm := range []string{"printError", "printWarning", "printNote"} {
		disp("jc/MessagerImpl", nm, "(Ljava/lang/CharSequence;)V", "jc_proc_msg1_"+nm, "void", "i64", "i64")
		disp("jc/MessagerImpl", nm, "(Ljava/lang/CharSequence;Ljavax/lang/model/element/Element;)V", "jc_proc_msg2_"+nm, "void", "i64", "i64", "i64")
	}
	reg("jc/MessagerImpl", "<init>", "()V", "jc_tool_noop", "void", true, "i64")
	for _, own := range []string{"javax/annotation/processing/Filer", "jc/FilerImpl"} {
		disp(own, "createSourceFile", "(Ljava/lang/CharSequence;[Ljavax/lang/model/element/Element;)Ljavax/tools/JavaFileObject;", "jc_proc_filer_source", "i64", "i64", "i64", "i64")
		disp(own, "createClassFile", "(Ljava/lang/CharSequence;[Ljavax/lang/model/element/Element;)Ljavax/tools/JavaFileObject;", "jc_proc_filer_class", "i64", "i64", "i64", "i64")
		disp(own, "createResource", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/CharSequence;Ljava/lang/CharSequence;[Ljavax/lang/model/element/Element;)Ljavax/tools/FileObject;", "jc_proc_filer_resource", "i64", "i64", "i64", "i64", "i64", "i64")
		disp(own, "getResource", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/CharSequence;Ljava/lang/CharSequence;)Ljavax/tools/FileObject;", "jc_proc_filer_getresource", "i64", "i64", "i64", "i64", "i64")
	}
	reg("jc/FilerImpl", "<init>", "()V", "jc_tool_noop", "void", true, "i64")

	// DocTrees.
	dtOwners := []string{"com/sun/source/util/DocTrees", "jc/DocTreesImpl"}
	for _, own := range dtOwners {
		reg(own, "instance", "(Ljavax/tools/JavaCompiler$CompilationTask;)Lcom/sun/source/util/DocTrees;", "jc_doc_trees_instance", "i64", false, "i64")
		reg(own, "instance", "(Ljavax/annotation/processing/ProcessingEnvironment;)Lcom/sun/source/util/DocTrees;", "jc_doc_trees_instance", "i64", false, "i64")
	}
	for _, own := range []string{"com/sun/source/util/DocTrees", "com/sun/source/util/Trees", "jc/DocTreesImpl"} {
		disp(own, "getDocCommentTree", "(Lcom/sun/source/util/TreePath;)Lcom/sun/source/doctree/DocCommentTree;", "jc_doc_trees_get_treepath", "i64", "i64", "i64")
		disp(own, "getDocCommentTree", "(Ljavax/lang/model/element/Element;)Lcom/sun/source/doctree/DocCommentTree;", "jc_doc_trees_get_element", "i64", "i64", "i64")
		disp(own, "getDocCommentTree", "(Ljavax/tools/FileObject;)Lcom/sun/source/doctree/DocCommentTree;", "jc_doc_trees_get_file", "i64", "i64", "i64")
		disp(own, "getDocCommentTree", "(Ljavax/lang/model/element/Element;Ljava/lang/String;)Lcom/sun/source/doctree/DocCommentTree;", "jc_doc_trees_get_element", "i64", "i64", "i64")
		disp(own, "getDocTreePath", "(Ljavax/tools/FileObject;Ljavax/lang/model/element/PackageElement;)Lcom/sun/source/util/DocTreePath;", "jc_doc_trees_get_path", "i64", "i64", "i64", "i64")
		disp(own, "getElement", "(Lcom/sun/source/util/DocTreePath;)Ljavax/lang/model/element/Element;", "jc_doc_trees_getElement", "i64", "i64", "i64")
		disp(own, "getType", "(Lcom/sun/source/util/DocTreePath;)Ljavax/lang/model/type/TypeMirror;", "jc_doc_trees_getType", "i64", "i64", "i64")
		disp(own, "getFirstSentence", "(Ljava/util/List;)Ljava/util/List;", "jc_doc_trees_firstSentence", "i64", "i64", "i64")
		disp(own, "getBreakIterator", "()Ljava/text/BreakIterator;", "jc_doc_trees_break", "i64", "i64")
		disp(own, "setBreakIterator", "(Ljava/text/BreakIterator;)V", "jc_tool_noop", "void", "i64", "i64")
		disp(own, "getSourcePositions", "()Lcom/sun/source/util/DocSourcePositions;", "jc_doc_trees_positions", "i64", "i64")
		disp(own, "printMessage", "(Ljavax/tools/Diagnostic$Kind;Ljava/lang/CharSequence;Lcom/sun/source/doctree/DocTree;Lcom/sun/source/doctree/DocCommentTree;Lcom/sun/source/tree/CompilationUnitTree;)V", "jc_doc_trees_print", "void", "i64", "i64", "i64", "i64", "i64", "i64")
		disp(own, "getDocTreeFactory", "()Lcom/sun/source/util/DocTreeFactory;", "jc_model_null", "i64", "i64")
		disp(own, "getCharacters", "(Lcom/sun/source/doctree/EntityTree;)Ljava/lang/String;", "jc_doc_trees_chars", "i64", "i64", "i64")
	}
	reg("com/sun/source/util/DocTrees", "<init>", "()V", "jc_tool_noop", "void", true, "i64")
	// Trees static instance for JavaCompiler task (delegate to doc trees).
	reg("com/sun/source/util/Trees", "instance", "(Ljavax/tools/JavaCompiler$CompilationTask;)Lcom/sun/source/util/Trees;", "jc_doc_trees_instance", "i64", false, "i64")
	reg("com/sun/source/util/Trees", "instance", "(Ljavax/annotation/processing/ProcessingEnvironment;)Lcom/sun/source/util/Trees;", "jc_doc_trees_instance", "i64", false, "i64")

	// TreePath.
	reg("com/sun/source/util/TreePath", "<init>", "(Lcom/sun/source/tree/CompilationUnitTree;)V", "jc_doc_treepath_init", "void", true, "i64", "i64")
	reg("com/sun/source/util/TreePath", "<init>", "(Lcom/sun/source/util/TreePath;Lcom/sun/source/tree/Tree;)V", "jc_doc_treepath_init2", "void", true, "i64", "i64", "i64")
	reg("com/sun/source/util/TreePath", "getPath", "(Lcom/sun/source/tree/CompilationUnitTree;Lcom/sun/source/tree/Tree;)Lcom/sun/source/util/TreePath;", "jc_doc_treepath_getPath", "i64", false, "i64", "i64")
	reg("com/sun/source/util/TreePath", "getPath", "(Lcom/sun/source/util/TreePath;Lcom/sun/source/tree/Tree;)Lcom/sun/source/util/TreePath;", "jc_doc_treepath_getPath2", "i64", false, "i64", "i64")
	disp("com/sun/source/util/TreePath", "getCompilationUnit", "()Lcom/sun/source/tree/CompilationUnitTree;", "jc_doc_treepath_unit", "i64", "i64")
	disp("com/sun/source/util/TreePath", "getLeaf", "()Lcom/sun/source/tree/Tree;", "jc_doc_treepath_leaf", "i64", "i64")
	disp("com/sun/source/util/TreePath", "getParentPath", "()Lcom/sun/source/util/TreePath;", "jc_doc_treepath_parent", "i64", "i64")
	disp("com/sun/source/util/TreePath", "iterator", "()Ljava/util/Iterator;", "jc_doc_treepath_iterator", "i64", "i64")

	// DocTreePath.
	reg("com/sun/source/util/DocTreePath", "<init>", "(Lcom/sun/source/util/TreePath;Lcom/sun/source/doctree/DocCommentTree;)V", "jc_doc_dtpath_init", "void", true, "i64", "i64", "i64")
	reg("com/sun/source/util/DocTreePath", "<init>", "(Lcom/sun/source/util/DocTreePath;Lcom/sun/source/doctree/DocTree;)V", "jc_doc_dtpath_init2", "void", true, "i64", "i64", "i64")
	reg("com/sun/source/util/DocTreePath", "getPath", "(Lcom/sun/source/util/TreePath;Lcom/sun/source/doctree/DocCommentTree;Lcom/sun/source/doctree/DocTree;)Lcom/sun/source/util/DocTreePath;", "jc_doc_dtpath_getPath", "i64", false, "i64", "i64", "i64")
	reg("com/sun/source/util/DocTreePath", "getPath", "(Lcom/sun/source/util/DocTreePath;Lcom/sun/source/doctree/DocTree;)Lcom/sun/source/util/DocTreePath;", "jc_doc_dtpath_getPath2", "i64", false, "i64", "i64")
	disp("com/sun/source/util/DocTreePath", "getTreePath", "()Lcom/sun/source/util/TreePath;", "jc_doc_dtpath_treePath", "i64", "i64")
	disp("com/sun/source/util/DocTreePath", "getDocComment", "()Lcom/sun/source/doctree/DocCommentTree;", "jc_doc_dtpath_docComment", "i64", "i64")
	disp("com/sun/source/util/DocTreePath", "getLeaf", "()Lcom/sun/source/doctree/DocTree;", "jc_doc_dtpath_leaf", "i64", "i64")
	disp("com/sun/source/util/DocTreePath", "getParentPath", "()Lcom/sun/source/util/DocTreePath;", "jc_doc_dtpath_parent", "i64", "i64")
	disp("com/sun/source/util/DocTreePath", "iterator", "()Ljava/util/Iterator;", "jc_doc_dtpath_iterator", "i64", "i64")

	// DocTree implementations.
	treeOwners := []string{
		"com/sun/source/doctree/DocTree", "com/sun/source/doctree/TextTree",
		"com/sun/source/doctree/DocCommentTree", "com/sun/source/doctree/BlockTagTree",
		"com/sun/source/doctree/InlineTagTree", "com/sun/source/doctree/AuthorTree",
		"com/sun/source/doctree/ParamTree", "com/sun/source/doctree/ReturnTree",
		"com/sun/source/doctree/ThrowsTree", "com/sun/source/doctree/SeeTree",
		"com/sun/source/doctree/LinkTree", "com/sun/source/doctree/LiteralTree",
		"com/sun/source/doctree/IdentifierTree", "com/sun/source/doctree/ReferenceTree",
		"com/sun/source/doctree/UnknownBlockTagTree", "com/sun/source/doctree/UnknownInlineTagTree",
		"com/sun/source/doctree/SinceTree", "com/sun/source/doctree/VersionTree",
		"com/sun/source/doctree/DeprecatedTree", "com/sun/source/doctree/DocTypeTree",
		"com/sun/source/doctree/EntityTree", "com/sun/source/doctree/CommentTree",
		"com/sun/source/doctree/InheritDocTree", "com/sun/source/doctree/ValueTree",
		"com/sun/source/doctree/ErroneousTree", "com/sun/source/doctree/DocRootTree",
		"com/sun/source/doctree/StartElementTree", "com/sun/source/doctree/EndElementTree",
		"com/sun/source/doctree/AttributeTree",
		"jc/DocTreeImpl", "jc/DocCommentTreeImpl",
	}
	for _, own := range treeOwners {
		disp(own, "getKind", "()Lcom/sun/source/doctree/DocTree$Kind;", "jc_doc_tree_kind", "i64", "i64")
		disp(own, "accept", "(Lcom/sun/source/doctree/DocTreeVisitor;Ljava/lang/Object;)Ljava/lang/Object;", "jc_doc_tree_accept", "i64", "i64", "i64", "i64")
		disp(own, "toString", "()Ljava/lang/String;", "jc_doc_tree_body", "i64", "i64")
	}
	for _, own := range []string{"com/sun/source/doctree/TextTree", "com/sun/source/doctree/ErroneousTree", "jc/DocTreeImpl", "jc/DocCommentTreeImpl"} {
		disp(own, "getBody", "()Ljava/lang/String;", "jc_doc_tree_body", "i64", "i64")
	}
	for _, own := range []string{"com/sun/source/doctree/DocCommentTree", "jc/DocCommentTreeImpl"} {
		disp(own, "getFirstSentence", "()Ljava/util/List;", "jc_doc_comment_first", "i64", "i64")
		disp(own, "getFullBody", "()Ljava/util/List;", "jc_doc_comment_body", "i64", "i64")
		disp(own, "getBody", "()Ljava/util/List;", "jc_doc_comment_body", "i64", "i64")
		disp(own, "getBlockTags", "()Ljava/util/List;", "jc_doc_comment_tags", "i64", "i64")
		disp(own, "getPreamble", "()Ljava/util/List;", "jc_doc_comment_emptyList", "i64", "i64")
		disp(own, "getPostamble", "()Ljava/util/List;", "jc_doc_comment_emptyList", "i64", "i64")
	}
	// Shared tag tree methods on DocTreeImpl and interfaces.
	for _, own := range treeOwners {
		for _, m := range [][2]string{
			{"getTagName", "()Ljava/lang/String;"},
			{"getDescription", "()Ljava/util/List;"},
			{"getLabel", "()Ljava/util/List;"},
			{"getContent", "()Ljava/util/List;"},
			{"getBody", "()Ljava/util/List;"},
			{"getName", "()Lcom/sun/source/doctree/IdentifierTree;"},
			{"getName", "()Ljava/util/List;"},
			{"getReference", "()Lcom/sun/source/doctree/ReferenceTree;"},
			{"getReference", "()Ljava/util/List;"},
			{"getExceptionName", "()Lcom/sun/source/doctree/ReferenceTree;"},
			{"getSignature", "()Ljava/lang/String;"},
			{"isTypeParameter", "()Z"},
			{"isInline", "()Z"},
		} {
			switch m[0] {
			case "getTagName":
				disp(own, m[0], m[1], "jc_doc_tree_tag", "i64", "i64")
			case "getDescription", "getLabel", "getContent":
				disp(own, m[0], m[1], "jc_doc_tree_children", "i64", "i64")
			case "getBody":
				disp(own, m[0], m[1], "jc_doc_tree_children", "i64", "i64")
			case "getName":
				disp(own, m[0], m[1], "jc_doc_tree_name", "i64", "i64")
			case "getReference":
				disp(own, m[0], m[1], "jc_doc_tree_reference", "i64", "i64")
			case "getExceptionName":
				disp(own, m[0], m[1], "jc_doc_tree_reference", "i64", "i64")
			case "getSignature":
				disp(own, m[0], m[1], "jc_doc_tree_body", "i64", "i64")
			case "isTypeParameter", "isInline":
				disp(own, m[0], m[1], "jc_doc_elem_zero", "i32", "i64")
			}
		}
	}
	for _, own := range []string{"com/sun/source/doctree/LiteralTree", "jc/DocTreeImpl"} {
		disp(own, "getBody", "()Lcom/sun/source/doctree/TextTree;", "jc_doc_tree_child0", "i64", "i64")
	}
	for _, own := range []string{"com/sun/source/doctree/ValueTree", "jc/DocTreeImpl"} {
		disp(own, "getFormat", "()Lcom/sun/source/doctree/TextTree;", "jc_doc_tree_child0", "i64", "i64")
	}
	for _, own := range []string{"com/sun/source/doctree/IdentifierTree", "com/sun/source/doctree/EntityTree", "com/sun/source/doctree/StartElementTree", "com/sun/source/doctree/EndElementTree", "com/sun/source/doctree/AttributeTree", "jc/DocTreeImpl"} {
		disp(own, "getName", "()Ljavax/lang/model/element/Name;", "jc_doc_tree_ident_name", "i64", "i64")
	}
	for _, own := range []string{"com/sun/source/doctree/DocTypeTree", "jc/DocTreeImpl"} {
		disp(own, "getText", "()Ljava/lang/String;", "jc_doc_tree_body", "i64", "i64")
	}
	for _, own := range []string{"com/sun/source/doctree/ErroneousTree", "jc/DocTreeImpl"} {
		disp(own, "getDiagnostic", "()Ljavax/tools/Diagnostic;", "jc_model_null", "i64", "i64")
	}
	for _, own := range []string{"com/sun/source/doctree/StartElementTree", "jc/DocTreeImpl"} {
		disp(own, "getAttributes", "()Ljava/util/List;", "jc_doc_tree_children", "i64", "i64")
		disp(own, "isSelfClosing", "()Z", "jc_doc_elem_zero", "i32", "i64")
	}
	for _, own := range []string{"com/sun/source/doctree/AttributeTree", "jc/DocTreeImpl"} {
		disp(own, "getValue", "()Ljava/util/List;", "jc_doc_tree_children", "i64", "i64")
		disp(own, "getValueKind", "()Lcom/sun/source/doctree/AttributeTree$ValueKind;", "jc_doc_tree_attrkind", "i64", "i64")
	}

	// CompilationUnitTree accessors on parsed JavacTask units.
	for _, own := range []string{"com/sun/source/tree/CompilationUnitTree", "jc/CompilationUnitImpl"} {
		disp(own, "getSourceFile", "()Ljavax/tools/JavaFileObject;", "jc_doc_unit_source", "i64", "i64")
		disp(own, "getTypeDecls", "()Ljava/util/List;", "jc_doc_unit_types", "i64", "i64")
		disp(own, "getPackageName", "()Lcom/sun/source/tree/ExpressionTree;", "jc_model_null", "i64", "i64")
		disp(own, "getImports", "()Ljava/util/List;", "jc_doc_unit_empty", "i64", "i64")
		disp(own, "getPackageAnnotations", "()Ljava/util/List;", "jc_doc_unit_empty", "i64", "i64")
		disp(own, "getPackage", "()Lcom/sun/source/tree/PackageTree;", "jc_model_null", "i64", "i64")
		disp(own, "getModule", "()Lcom/sun/source/tree/ModuleTree;", "jc_model_null", "i64", "i64")
		disp(own, "getLineMap", "()Lcom/sun/source/tree/LineMap;", "jc_model_null", "i64", "i64")
	}
	// DocTreeScanner / PathScanner.
	reg("com/sun/source/util/DocTreeScanner", "<init>", "()V", "jc_tool_noop", "void", true, "i64")
	disp("com/sun/source/util/DocTreeScanner", "scan", "(Lcom/sun/source/doctree/DocTree;Ljava/lang/Object;)Ljava/lang/Object;", "jc_doc_scanner_scan", "i64", "i64", "i64", "i64")
	disp("com/sun/source/util/DocTreeScanner", "scan", "(Ljava/lang/Iterable;Ljava/lang/Object;)Ljava/lang/Object;", "jc_doc_scanner_scan_iter", "i64", "i64", "i64", "i64")
	disp("com/sun/source/util/DocTreeScanner", "reduce", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_doc_scanner_reduce", "i64", "i64", "i64", "i64")
	scannerVisits := map[string]string{
		"visitText": "TextTree", "visitDocComment": "DocCommentTree",
		"visitOther": "DocTree", "visitBlockTag": "BlockTagTree",
	}
	for name, tname := range scannerVisits {
		desc := "(Lcom/sun/source/doctree/" + tname + ";Ljava/lang/Object;)Ljava/lang/Object;"
		disp("com/sun/source/util/DocTreeScanner", name, desc, "jc_doc_scanner_"+name, "i64", "i64", "i64", "i64")
		disp("jc/DocTreeImpl", name, desc, "jc_doc_scanner_"+name, "i64", "i64", "i64", "i64")
	}
	reg("com/sun/source/util/DocTreePathScanner", "<init>", "()V", "jc_tool_noop", "void", true, "i64")
	disp("com/sun/source/util/DocTreePathScanner", "scan", "(Lcom/sun/source/util/DocTreePath;Ljava/lang/Object;)Ljava/lang/Object;", "jc_doc_pathscanner_scan", "i64", "i64", "i64", "i64")
	disp("com/sun/source/util/DocTreePathScanner", "getCurrentPath", "()Lcom/sun/source/util/DocTreePath;", "jc_doc_pathscanner_current", "i64", "i64")

	// Enums.
	for _, e := range []struct{ owner, prefix string }{
		{"com/sun/source/doctree/DocTree$Kind", "jc_doc_treekind"},
		{"jdk/javadoc/doclet/Doclet$Option$Kind", "jc_doc_optkind"},
		{"jdk/javadoc/doclet/DocletEnvironment$ModuleMode", "jc_doc_modemode"},
		{"com/sun/source/doctree/AttributeTree$ValueKind", "jc_doc_attrkind_enum"},
	} {
		reg(e.owner, "name", "()Ljava/lang/String;", "jc_enum_name", "i64", true, "i64")
		reg(e.owner, "toString", "()Ljava/lang/String;", "jc_enum_name", "i64", true, "i64")
		reg(e.owner, "ordinal", "()I", "jc_enum_ordinal", "i32", true, "i64")
		reg(e.owner, "values", "()[L"+e.owner+";", e.prefix+"_values", "i64", false)
		reg(e.owner, "valueOf", "(Ljava/lang/String;)L"+e.owner+";", e.prefix+"_valueOf", "i64", false, "i64")
	}

	// Doclet methods on user implementations are invoked from C reflection;
	// also expose dispatch intrinsics if Java code calls a Doclet reference.
	for _, own := range []string{"jdk/javadoc/doclet/Doclet"} {
		disp(own, "getName", "()Ljava/lang/String;", "jc_doc_doclet_getName", "i64", "i64")
		disp(own, "getSupportedOptions", "()Ljava/util/Set;", "jc_doc_doclet_getOptions", "i64", "i64")
		disp(own, "getSupportedSourceVersion", "()Ljavax/lang/model/SourceVersion;", "jc_doc_doclet_getVersion", "i64", "i64")
	}
}
