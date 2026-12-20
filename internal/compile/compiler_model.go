package compile

import "fmt"

// javax.lang.model and annotation-processing compile/run stubs. The host
// javac executes real processors; these definitions let native binaries that
// also contain processor classes lower and link against the full javax.lang.model
// and javax.annotation.processing surface.
func init() {
	for name, def := range map[string]builtinDef{
		"javax/lang/model/AnnotatedConstruct": {Name: "javax/lang/model/AnnotatedConstruct", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;"},
				{"getAnnotations", "()[Ljava/lang/annotation/Annotation;"},
				{"getAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;"},
			}},
		"javax/lang/model/element/Parameterizable":        {Name: "javax/lang/model/element/Parameterizable", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/element/QualifiedNameable":      {Name: "javax/lang/model/element/QualifiedNameable", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/element/ModuleElement":          {Name: "javax/lang/model/element/ModuleElement", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/element/RecordComponentElement": {Name: "javax/lang/model/element/RecordComponentElement", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/element/ElementVisitor":         {Name: "javax/lang/model/element/ElementVisitor", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/type/TypeVisitor":               {Name: "javax/lang/model/type/TypeVisitor", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/element/AnnotationValueVisitor": {Name: "javax/lang/model/element/AnnotationValueVisitor", Super: "java/lang/Object", IsIface: true, Size: 8},
		"jc/NameImpl": {Name: "jc/NameImpl", Super: "java/lang/Object", Size: 24,
			Fields: map[string]int{"valueLjava/lang/String;": 8}},
		"jc/TypeMirrorImpl": {Name: "jc/TypeMirrorImpl", Super: "java/lang/Object", Size: 24,
			Fields: map[string]int{"nameLjava/lang/String;": 8, "kindI": 16}},
		"jc/ElementImpl": {Name: "jc/ElementImpl", Super: "java/lang/Object", Size: 96,
			Fields: map[string]int{"simpleLjava/lang/String;": 8, "qualifiedLjava/lang/String;": 16, "kindI": 24}},
		"jc/CompletionImpl": {Name: "jc/CompletionImpl", Super: "java/lang/Object", Size: 24,
			Fields: map[string]int{"valueLjava/lang/String;": 8, "messageLjava/lang/String;": 16}},
		"javax/lang/model/type/PrimitiveType":  {Name: "javax/lang/model/type/PrimitiveType", Super: "java/lang/Object", IsIface: true, Size: 8},
		"javax/lang/model/element/ElementKind": {Name: "javax/lang/model/element/ElementKind", Super: "java/lang/Enum", Size: 24},
		"javax/lang/model/type/TypeKind":       {Name: "javax/lang/model/type/TypeKind", Super: "java/lang/Enum", Size: 24},
	} {
		builtinDefs[name] = def
	}
	builtinIfaces["javax/lang/model/element/Element"] = []string{"javax/lang/model/AnnotatedConstruct"}
	builtinIfaces["javax/lang/model/type/TypeMirror"] = []string{"javax/lang/model/AnnotatedConstruct"}
	builtinIfaces["javax/lang/model/element/TypeElement"] = []string{"javax/lang/model/element/Element", "javax/lang/model/element/Parameterizable", "javax/lang/model/element/QualifiedNameable"}
	builtinIfaces["javax/lang/model/element/ExecutableElement"] = []string{"javax/lang/model/element/Element", "javax/lang/model/element/Parameterizable"}
	builtinIfaces["javax/lang/model/element/VariableElement"] = []string{"javax/lang/model/element/Element"}
	builtinIfaces["javax/lang/model/element/PackageElement"] = []string{"javax/lang/model/element/Element", "javax/lang/model/element/QualifiedNameable"}
	builtinIfaces["javax/lang/model/type/DeclaredType"] = []string{"javax/lang/model/type/ReferenceType"}
	builtinIfaces["javax/lang/model/type/ArrayType"] = []string{"javax/lang/model/type/ReferenceType"}
	builtinIfaces["javax/lang/model/type/TypeVariable"] = []string{"javax/lang/model/type/ReferenceType"}
	builtinIfaces["javax/lang/model/type/WildcardType"] = []string{"javax/lang/model/type/ReferenceType"}
	builtinIfaces["javax/lang/model/type/ErrorType"] = []string{"javax/lang/model/type/DeclaredType"}
	builtinIfaces["javax/lang/model/type/PrimitiveType"] = []string{"javax/lang/model/type/TypeMirror"}
	builtinIfaces["javax/annotation/processing/Completion"] = []string{}
	builtinIfaces["jc/CompletionImpl"] = []string{"javax/annotation/processing/Completion"}
	builtinIfaces["jc/NameImpl"] = []string{"javax/lang/model/element/Name", "java/lang/CharSequence"}
	builtinIfaces["jc/TypeMirrorImpl"] = []string{
		"javax/lang/model/type/TypeMirror", "javax/lang/model/type/ReferenceType",
		"javax/lang/model/type/DeclaredType", "javax/lang/model/type/ArrayType",
		"javax/lang/model/type/PrimitiveType", "javax/lang/model/type/TypeVariable",
		"javax/lang/model/type/WildcardType", "javax/lang/model/type/NoType",
		"javax/lang/model/type/ErrorType", "javax/lang/model/type/ExecutableType",
		"javax/lang/model/type/IntersectionType", "javax/lang/model/type/UnionType",
		"javax/lang/model/type/NullType",
	}
	builtinIfaces["jc/ElementImpl"] = []string{
		"javax/lang/model/element/Element", "javax/lang/model/element/TypeElement",
		"javax/lang/model/element/ExecutableElement", "javax/lang/model/element/VariableElement",
		"javax/lang/model/element/PackageElement", "javax/lang/model/element/TypeParameterElement",
		"javax/lang/model/element/Parameterizable", "javax/lang/model/element/QualifiedNameable",
	}

	// ElementKind and TypeKind enum constants.
	elemKinds := []string{"PACKAGE", "ENUM", "CLASS", "ANNOTATION_TYPE", "INTERFACE",
		"ENUM_CONSTANT", "FIELD", "PARAMETER", "LOCAL_VARIABLE", "EXCEPTION_PARAMETER",
		"METHOD", "CONSTRUCTOR", "STATIC_INIT", "INSTANCE_INIT", "TYPE_PARAMETER",
		"OTHER", "RESOURCE_VARIABLE", "MODULE", "RECORD", "RECORD_COMPONENT", "BINDING_VARIABLE"}
	for i, n := range elemKinds {
		staticKinds["javax/lang/model/element/ElementKind."+n] = fmt.Sprintf("elemkind_%d", i)
	}
	builtinEnumNames["javax/lang/model/element/ElementKind"] = elemKinds
	typeKinds := []string{"BOOLEAN", "BYTE", "SHORT", "INT", "LONG", "CHAR", "FLOAT", "DOUBLE",
		"VOID", "NONE", "NULL", "ARRAY", "DECLARED", "ERROR", "TYPEVAR", "WILDCARD",
		"PACKAGE", "EXECUTABLE", "OTHER", "UNION", "INTERSECTION", "MODULE"}
	for i, n := range typeKinds {
		staticKinds["javax/lang/model/type/TypeKind."+n] = fmt.Sprintf("typekind_%d", i)
	}
	builtinEnumNames["javax/lang/model/type/TypeKind"] = typeKinds

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		intrinsics[intKey(owner, name, desc)] = in
	}
	reg := func(owner, name, desc, sym, ret string, instance bool, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, Instance: instance})
	}
	modelReq := []string{
		"jc/NameImpl", "jc/TypeMirrorImpl", "jc/ElementImpl", "jc/CompletionImpl",
		"javax/lang/model/element/ElementKind", "javax/lang/model/type/TypeKind",
		"javax/lang/model/SourceVersion", "javax/lang/model/element/Modifier",
		"javax/lang/model/element/NestingKind", "java/util/ArrayList",
		"java/util/HashMap", "java/util/LinkedHashSet", "java/util/Map",
		"java/util/List", "java/util/Set", "java/util/Locale",
		"javax/annotation/processing/Messager", "javax/annotation/processing/Filer",
		"javax/lang/model/util/Elements", "javax/lang/model/util/Types",
		"javax/annotation/processing/Completion", "javax/tools/JavaFileObject",
		"javax/tools/FileObject", "javax/tools/JavaFileManager$Location",
		"javax/tools/JavaFileManager", "java/lang/CharSequence", "java/lang/Class",
		"[Ljava/lang/annotation/Annotation;", "[Ljava/lang/Object;",
		"javax/lang/model/element/ModuleElement", "javax/lang/model/element/RecordComponentElement",
		"com/sun/source/util/TreePath", "com/sun/source/tree/Tree", "com/sun/source/util/Scope",
	}
	regReq := func(owner, name, desc, sym, ret string, instance bool, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, Instance: instance, Requires: modelReq})
	}

	// Common Element / TypeElement / ExecutableElement / VariableElement methods.
	elemOwners := []string{"javax/lang/model/element/Element", "javax/lang/model/element/TypeElement",
		"javax/lang/model/element/ExecutableElement", "javax/lang/model/element/VariableElement",
		"javax/lang/model/element/PackageElement", "javax/lang/model/element/TypeParameterElement",
		"jc/ElementImpl"}
	for _, own := range elemOwners {
		regReq(own, "asType", "()Ljavax/lang/model/type/TypeMirror;", "jc_model_element_asType", "i64", true, "i64")
		regReq(own, "getKind", "()Ljavax/lang/model/element/ElementKind;", "jc_model_element_getKind", "i64", true, "i64")
		regReq(own, "getModifiers", "()Ljava/util/Set;", "jc_model_empty_set", "i64", true, "i64")
		regReq(own, "getSimpleName", "()Ljavax/lang/model/element/Name;", "jc_model_element_simpleName", "i64", true, "i64")
		regReq(own, "getEnclosingElement", "()Ljavax/lang/model/element/Element;", "jc_model_new_element", "i64", true, "i64")
		regReq(own, "getEnclosedElements", "()Ljava/util/List;", "jc_model_empty_list", "i64", true, "i64")
		regReq(own, "getAnnotationMirrors", "()Ljava/util/List;", "jc_model_empty_list", "i64", true, "i64")
		regReq(own, "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", "jc_model_null", "i64", true, "i64", "i64")
		regReq(own, "getAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", "jc_model_empty_anno_array", "i64", true, "i64", "i64")
		regReq(own, "getAnnotations", "()[Ljava/lang/annotation/Annotation;", "jc_model_empty_anno_array", "i64", true, "i64")
		regReq(own, "accept", "(Ljavax/lang/model/element/ElementVisitor;Ljava/lang/Object;)Ljava/lang/Object;", "jc_model_null2", "i64", true, "i64", "i64", "i64")
		regReq(own, "equals", "(Ljava/lang/Object;)Z", "jc_model_equals", "i32", true, "i64", "i64")
		regReq(own, "hashCode", "()I", "jc_model_hashCode", "i32", true, "i64")
		regReq(own, "toString", "()Ljava/lang/String;", "jc_model_toString", "i64", true, "i64")
	}
	// Add the generic getSimpleName etc for ExecutableElement/VariableElement via their interface owners
	for _, own := range []string{"javax/lang/model/element/TypeElement", "javax/lang/model/element/PackageElement", "javax/lang/model/element/QualifiedNameable"} {
		regReq(own, "getQualifiedName", "()Ljavax/lang/model/element/Name;", "jc_model_qualifiedName", "i64", true, "i64")
	}
	for _, own := range []string{"javax/lang/model/element/TypeElement", "jc/ElementImpl"} {
		regReq(own, "getNestingKind", "()Ljavax/lang/model/element/NestingKind;", "jc_model_null", "i64", true, "i64")
		regReq(own, "getSuperclass", "()Ljavax/lang/model/type/TypeMirror;", "jc_model_new_type", "i64", true, "i64")
		regReq(own, "getInterfaces", "()Ljava/util/List;", "jc_model_empty_list", "i64", true, "i64")
		regReq(own, "getTypeParameters", "()Ljava/util/List;", "jc_model_empty_list", "i64", true, "i64")
		regReq(own, "getRecordComponents", "()Ljava/util/List;", "jc_model_empty_list", "i64", true, "i64")
		regReq(own, "getPermittedSubclasses", "()Ljava/util/List;", "jc_model_empty_list", "i64", true, "i64")
	}
	regReq("javax/lang/model/element/ExecutableElement", "getReturnType", "()Ljavax/lang/model/type/TypeMirror;", "jc_model_get_return_type", "i64", true, "i64")
	regReq("javax/lang/model/element/ExecutableElement", "getParameters", "()Ljava/util/List;", "jc_model_empty_list", "i64", true, "i64")
	regReq("javax/lang/model/element/ExecutableElement", "getReceiverType", "()Ljavax/lang/model/type/TypeMirror;", "jc_model_get_return_type", "i64", true, "i64")
	regReq("javax/lang/model/element/ExecutableElement", "isVarArgs", "()Z", "jc_model_zero", "i32", true, "i64")
	regReq("javax/lang/model/element/ExecutableElement", "isDefault", "()Z", "jc_model_zero", "i32", true, "i64")
	regReq("javax/lang/model/element/ExecutableElement", "getThrownTypes", "()Ljava/util/List;", "jc_model_empty_list", "i64", true, "i64")
	regReq("javax/lang/model/element/ExecutableElement", "getDefaultValue", "()Ljavax/lang/model/element/AnnotationValue;", "jc_model_null", "i64", true, "i64")
	regReq("javax/lang/model/element/ExecutableElement", "getTypeParameters", "()Ljava/util/List;", "jc_model_empty_list", "i64", true, "i64")
	regReq("javax/lang/model/element/VariableElement", "getConstantValue", "()Ljava/lang/Object;", "jc_model_null", "i64", true, "i64")
	regReq("javax/lang/model/element/VariableElement", "isUnnamed", "()Z", "jc_model_zero", "i32", true, "i64")
	regReq("javax/lang/model/element/PackageElement", "isUnnamed", "()Z", "jc_model_zero", "i32", true, "i64")
	regReq("javax/lang/model/element/TypeElement", "isUnnamed", "()Z", "jc_model_zero", "i32", true, "i64")

	// AnnotationMirror / AnnotationValue.
	for _, own := range []string{"javax/lang/model/element/AnnotationMirror", "javax/lang/model/element/AnnotationValue"} {
		regReq(own, "getAnnotationType", "()Ljavax/lang/model/type/DeclaredType;", "jc_model_new_type", "i64", true, "i64")
		regReq(own, "getElementValues", "()Ljava/util/Map;", "jc_model_empty_map", "i64", true, "i64")
		regReq(own, "getValue", "()Ljava/lang/Object;", "jc_model_null", "i64", true, "i64")
		regReq(own, "toString", "()Ljava/lang/String;", "jc_model_toString", "i64", true, "i64")
		regReq(own, "accept", "(Ljavax/lang/model/element/AnnotationValueVisitor;Ljava/lang/Object;)Ljava/lang/Object;", "jc_model_null2", "i64", true, "i64", "i64", "i64")
	}

	// Name implementation.
	for _, own := range []string{"javax/lang/model/element/Name", "jc/NameImpl"} {
		regReq(own, "toString", "()Ljava/lang/String;", "jc_model_name_toString", "i64", true, "i64")
		regReq(own, "length", "()I", "jc_model_name_length", "i32", true, "i64")
		regReq(own, "charAt", "(I)C", "jc_model_name_charAt", "i32", true, "i64", "i32")
		regReq(own, "subSequence", "(II)Ljava/lang/CharSequence;", "jc_model_name_subSequence", "i64", true, "i64", "i32", "i32")
		regReq(own, "contentEquals", "(Ljava/lang/CharSequence;)Z", "jc_model_name_contentEquals", "i32", true, "i64", "i64")
		regReq(own, "equals", "(Ljava/lang/Object;)Z", "jc_model_name_contentEquals", "i32", true, "i64", "i64")
		regReq(own, "hashCode", "()I", "jc_model_name_hashCode", "i32", true, "i64")
	}

	// TypeMirror graph.
	typeOwners := []string{"javax/lang/model/type/TypeMirror", "javax/lang/model/type/DeclaredType",
		"javax/lang/model/type/ArrayType", "javax/lang/model/type/PrimitiveType",
		"javax/lang/model/type/TypeVariable", "javax/lang/model/type/WildcardType",
		"javax/lang/model/type/NoType", "javax/lang/model/type/ErrorType",
		"javax/lang/model/type/IntersectionType", "javax/lang/model/type/UnionType",
		"javax/lang/model/type/ExecutableType", "javax/lang/model/type/ReferenceType",
		"javax/lang/model/type/NullType", "jc/TypeMirrorImpl"}
	for _, own := range typeOwners {
		regReq(own, "getKind", "()Ljavax/lang/model/type/TypeKind;", "jc_model_type_getKind", "i64", true, "i64")
		regReq(own, "toString", "()Ljava/lang/String;", "jc_model_toString", "i64", true, "i64")
		regReq(own, "equals", "(Ljava/lang/Object;)Z", "jc_model_equals", "i32", true, "i64", "i64")
		regReq(own, "hashCode", "()I", "jc_model_hashCode", "i32", true, "i64")
		regReq(own, "getAnnotationMirrors", "()Ljava/util/List;", "jc_model_empty_list", "i64", true, "i64")
		regReq(own, "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", "jc_model_null", "i64", true, "i64", "i64")
		regReq(own, "getAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", "jc_model_empty_anno_array", "i64", true, "i64", "i64")
		regReq(own, "accept", "(Ljavax/lang/model/type/TypeVisitor;Ljava/lang/Object;)Ljava/lang/Object;", "jc_model_null2", "i64", true, "i64", "i64", "i64")
		regReq(own, "asElement", "()Ljavax/lang/model/element/Element;", "jc_model_new_element", "i64", true, "i64")
		regReq(own, "getEnclosingType", "()Ljavax/lang/model/type/TypeMirror;", "jc_model_new_type", "i64", true, "i64")
		regReq(own, "getTypeArguments", "()Ljava/util/List;", "jc_model_empty_list", "i64", true, "i64")
		regReq(own, "getComponentType", "()Ljavax/lang/model/type/TypeMirror;", "jc_model_new_type", "i64", true, "i64")
		regReq(own, "getUpperBound", "()Ljavax/lang/model/type/TypeMirror;", "jc_model_new_type", "i64", true, "i64")
		regReq(own, "getLowerBound", "()Ljavax/lang/model/type/TypeMirror;", "jc_model_new_type", "i64", true, "i64")
		regReq(own, "getTypeVariables", "()Ljava/util/List;", "jc_model_empty_list", "i64", true, "i64")
		regReq(own, "getReturnType", "()Ljavax/lang/model/type/TypeMirror;", "jc_model_new_type", "i64", true, "i64")
		regReq(own, "getParameterTypes", "()Ljava/util/List;", "jc_model_empty_list", "i64", true, "i64")
		regReq(own, "getReceiverType", "()Ljavax/lang/model/type/TypeMirror;", "jc_model_new_type", "i64", true, "i64")
		regReq(own, "getThrownTypes", "()Ljava/util/List;", "jc_model_empty_list", "i64", true, "i64")
	}

	// AnnotatedConstruct methods.
	for _, own := range []string{"javax/lang/model/AnnotatedConstruct"} {
		regReq(own, "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", "jc_model_null", "i64", true, "i64", "i64")
		regReq(own, "getAnnotations", "()[Ljava/lang/annotation/Annotation;", "jc_model_empty_anno_array", "i64", true, "i64")
		regReq(own, "getAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", "jc_model_empty_anno_array", "i64", true, "i64", "i64")
	}

	// ProcessingEnvironment / RoundEnvironment / Messager / Filer.
	regReq("javax/annotation/processing/ProcessingEnvironment", "getOptions", "()Ljava/util/Map;", "jc_model_empty_map", "i64", true, "i64")
	regReq("javax/annotation/processing/ProcessingEnvironment", "getMessager", "()Ljavax/annotation/processing/Messager;", "jc_model_new_messager", "i64", true, "i64")
	regReq("javax/annotation/processing/ProcessingEnvironment", "getFiler", "()Ljavax/annotation/processing/Filer;", "jc_model_new_filer", "i64", true, "i64")
	regReq("javax/annotation/processing/ProcessingEnvironment", "getElementUtils", "()Ljavax/lang/model/util/Elements;", "jc_model_new_elements", "i64", true, "i64")
	regReq("javax/annotation/processing/ProcessingEnvironment", "getTypeUtils", "()Ljavax/lang/model/util/Types;", "jc_model_new_types", "i64", true, "i64")
	regReq("javax/annotation/processing/ProcessingEnvironment", "getSourceVersion", "()Ljavax/lang/model/SourceVersion;", "jc_model_sourceversion_latest", "i64", true, "i64")
	regReq("javax/annotation/processing/ProcessingEnvironment", "getLocale", "()Ljava/util/Locale;", "jc_model_locale_default", "i64", true, "i64")
	regReq("javax/annotation/processing/ProcessingEnvironment", "isPreviewEnabled", "()Z", "jc_model_zero", "i32", true, "i64")

	for _, own := range []string{"javax/annotation/processing/RoundEnvironment"} {
		regReq(own, "processingOver", "()Z", "jc_model_zero", "i32", true, "i64")
		regReq(own, "errorRaised", "()Z", "jc_model_zero", "i32", true, "i64")
		regReq(own, "getRootElements", "()Ljava/util/Set;", "jc_model_empty_set", "i64", true, "i64")
		regReq(own, "getElementsAnnotatedWith", "(Ljavax/lang/model/element/TypeElement;)Ljava/util/Set;", "jc_model_empty_set", "i64", true, "i64", "i64")
		regReq(own, "getElementsAnnotatedWith", "(Ljava/lang/Class;)Ljava/util/Set;", "jc_model_empty_set", "i64", true, "i64", "i64")
		regReq(own, "getElementsAnnotatedWithAny", "([Ljavax/lang/model/element/TypeElement;)Ljava/util/Set;", "jc_model_empty_set", "i64", true, "i64", "i64")
		regReq(own, "getElementsAnnotatedWithAny", "(Ljava/util/Set;)Ljava/util/Set;", "jc_model_empty_set", "i64", true, "i64", "i64")
	}
	regReq("javax/annotation/processing/Messager", "printMessage", "(Ljavax/tools/Diagnostic$Kind;Ljava/lang/CharSequence;)V", "jc_model_noop2", "void", true, "i64", "i64", "i64")
	regReq("javax/annotation/processing/Messager", "printMessage", "(Ljavax/tools/Diagnostic$Kind;Ljava/lang/CharSequence;Ljavax/lang/model/element/Element;)V", "jc_model_noop3", "void", true, "i64", "i64", "i64", "i64")
	regReq("javax/annotation/processing/Messager", "printMessage", "(Ljavax/tools/Diagnostic$Kind;Ljava/lang/CharSequence;Ljavax/lang/model/element/Element;Ljavax/lang/model/element/AnnotationMirror;)V", "jc_model_noop4", "void", true, "i64", "i64", "i64", "i64", "i64")
	regReq("javax/annotation/processing/Messager", "printMessage", "(Ljavax/tools/Diagnostic$Kind;Ljava/lang/CharSequence;Ljavax/lang/model/element/Element;Ljavax/lang/model/element/AnnotationMirror;Ljavax/lang/model/element/AnnotationValue;)V", "jc_model_noop5", "void", true, "i64", "i64", "i64", "i64", "i64", "i64")
	for _, sig := range []string{"(Ljava/lang/CharSequence;)V", "(Ljava/lang/CharSequence;Ljavax/lang/model/element/Element;)V"} {
		for _, nm := range []string{"printError", "printWarning", "printNote"} {
			if sig == "(Ljava/lang/CharSequence;)V" {
				regReq("javax/annotation/processing/Messager", nm, sig, "jc_model_noop2", "void", true, "i64", "i64")
			} else {
				regReq("javax/annotation/processing/Messager", nm, sig, "jc_model_noop3", "void", true, "i64", "i64", "i64")
			}
		}
	}
	for _, m := range [][2]string{
		{"createSourceFile", "(Ljava/lang/CharSequence;[Ljavax/lang/model/element/Element;)Ljavax/tools/JavaFileObject;"},
		{"createClassFile", "(Ljava/lang/CharSequence;[Ljavax/lang/model/element/Element;)Ljavax/tools/JavaFileObject;"},
	} {
		regReq("javax/annotation/processing/Filer", m[0], m[1], "jc_model_null", "i64", true, "i64", "i64", "i64")
	}
	regReq("javax/annotation/processing/Filer", "createResource", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/CharSequence;Ljava/lang/CharSequence;[Ljavax/lang/model/element/Element;)Ljavax/tools/FileObject;", "jc_model_null", "i64", true, "i64", "i64", "i64", "i64", "i64")
	regReq("javax/annotation/processing/Filer", "getResource", "(Ljavax/tools/JavaFileManager$Location;Ljava/lang/CharSequence;Ljava/lang/CharSequence;)Ljavax/tools/FileObject;", "jc_model_null", "i64", true, "i64", "i64", "i64", "i64")

	// Completion / Completions.
	for _, own := range []string{"javax/annotation/processing/Completion", "jc/CompletionImpl"} {
		regReq(own, "getValue", "()Ljava/lang/String;", "jc_model_completion_value", "i64", true, "i64")
		regReq(own, "getMessage", "()Ljava/lang/String;", "jc_model_completion_message", "i64", true, "i64")
	}
	reg("javax/annotation/processing/Completions", "of", "(Ljava/lang/String;Ljava/lang/String;)Ljavax/annotation/processing/Completion;", "jc_model_completion_of2", "i64", false, "i64", "i64")
	reg("javax/annotation/processing/Completions", "of", "(Ljava/lang/String;)Ljavax/annotation/processing/Completion;", "jc_model_completion_of1", "i64", false, "i64")

	// Elements / Types.
	elementsReq := modelReq
	for _, m := range [][2]string{
		{"getPackageElement", "(Ljava/lang/CharSequence;)Ljavax/lang/model/element/PackageElement;"},
		{"getTypeElement", "(Ljava/lang/CharSequence;)Ljavax/lang/model/element/TypeElement;"},
		{"getModuleElement", "(Ljava/lang/CharSequence;)Ljavax/lang/model/element/ModuleElement;"},
		{"getPackageOf", "(Ljavax/lang/model/element/Element;)Ljavax/lang/model/element/PackageElement;"},
		{"getModuleOf", "(Ljavax/lang/model/element/Element;)Ljavax/lang/model/element/ModuleElement;"},
		{"getOutermostTypeElement", "(Ljavax/lang/model/element/Element;)Ljavax/lang/model/element/TypeElement;"},
		{"getFileObjectOf", "(Ljavax/lang/model/element/Element;)Ljavax/tools/JavaFileObject;"},
	} {
		params := []string{"i64"}
		if m[1][1] == 'L' || m[1][1] == '[' {
			params = append(params, "i64")
		}
		add("javax/lang/model/util/Elements", m[0], m[1], &Intrinsic{Sym: "jc_model_new_element", Ret: "i64", Params: params, Instance: true, Requires: elementsReq})
	}
	add("javax/lang/model/util/Elements", "getElementValuesWithDefaults", "(Ljavax/lang/model/element/AnnotationMirror;)Ljava/util/Map;", &Intrinsic{Sym: "jc_model_empty_map", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: elementsReq})
	add("javax/lang/model/util/Elements", "getDocComment", "(Ljavax/lang/model/element/Element;)Ljava/lang/String;", &Intrinsic{Sym: "jc_model_null", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: elementsReq})
	add("javax/lang/model/util/Elements", "isDeprecated", "(Ljavax/lang/model/element/Element;)Z", &Intrinsic{Sym: "jc_model_zero", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: elementsReq})
	add("javax/lang/model/util/Elements", "getBinaryName", "(Ljavax/lang/model/element/TypeElement;)Ljavax/lang/model/element/Name;", &Intrinsic{Sym: "jc_model_element_simpleName", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: elementsReq})
	add("javax/lang/model/util/Elements", "getAllMembers", "(Ljavax/lang/model/element/TypeElement;)Ljava/util/List;", &Intrinsic{Sym: "jc_model_empty_list", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: elementsReq})
	add("javax/lang/model/util/Elements", "getAllAnnotationMirrors", "(Ljavax/lang/model/element/Element;)Ljava/util/List;", &Intrinsic{Sym: "jc_model_empty_list", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: elementsReq})
	add("javax/lang/model/util/Elements", "hides", "(Ljavax/lang/model/element/Element;Ljavax/lang/model/element/Element;)Z", &Intrinsic{Sym: "jc_model_zero2", Ret: "i32", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: elementsReq})
	add("javax/lang/model/util/Elements", "overrides", "(Ljavax/lang/model/element/ExecutableElement;Ljavax/lang/model/element/ExecutableElement;Ljavax/lang/model/element/TypeElement;)Z", &Intrinsic{Sym: "jc_model_zero3", Ret: "i32", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true, Requires: elementsReq})
	add("javax/lang/model/util/Elements", "getConstantExpression", "(Ljava/lang/Object;)Ljava/lang/String;", &Intrinsic{Sym: "jc_model_toString", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: elementsReq})
	add("javax/lang/model/util/Elements", "printElements", "(Ljava/io/Writer;[Ljavax/lang/model/element/Element;)V", &Intrinsic{Sym: "jc_model_noop2", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: append(elementsReq, "java/io/Writer")})
	add("javax/lang/model/util/Elements", "getName", "(Ljava/lang/CharSequence;)Ljavax/lang/model/element/Name;", &Intrinsic{Sym: "jc_model_new_name", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: elementsReq})
	add("javax/lang/model/util/Elements", "isFunctionalInterface", "(Ljavax/lang/model/element/TypeElement;)Z", &Intrinsic{Sym: "jc_model_zero", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: elementsReq})

	for _, m := range [][2]string{
		{"asElement", "(Ljavax/lang/model/type/TypeMirror;)Ljavax/lang/model/element/Element;"},
		{"isSameType", "(Ljavax/lang/model/type/TypeMirror;Ljavax/lang/model/type/TypeMirror;)Z"},
		{"isSubtype", "(Ljavax/lang/model/type/TypeMirror;Ljavax/lang/model/type/TypeMirror;)Z"},
		{"isAssignable", "(Ljavax/lang/model/type/TypeMirror;Ljavax/lang/model/type/TypeMirror;)Z"},
		{"contains", "(Ljavax/lang/model/type/TypeMirror;Ljavax/lang/model/type/TypeMirror;)Z"},
		{"isSubsignature", "(Ljavax/lang/model/type/ExecutableType;Ljavax/lang/model/type/ExecutableType;)Z"},
	} {
		ret := "i32"
		sym := "jc_model_zero2"
		if m[0] == "asElement" {
			ret = "i64"
			sym = "jc_model_new_element"
		}
		params := []string{"i64"}
		for i := 1; i < len(m[1]); i++ {
			if m[1][i] == 'L' || m[1][i] == '[' {
				params = append(params, "i64")
			}
		}
		add("javax/lang/model/util/Types", m[0], m[1], &Intrinsic{Sym: sym, Ret: ret, Params: params, Instance: true, Requires: elementsReq})
	}
	for _, m := range [][2]string{
		{"directSupertypes", "(Ljavax/lang/model/type/TypeMirror;)Ljava/util/List;"},
		{"erasure", "(Ljavax/lang/model/type/TypeMirror;)Ljavax/lang/model/type/TypeMirror;"},
		{"capture", "(Ljavax/lang/model/type/TypeMirror;)Ljavax/lang/model/type/TypeMirror;"},
		{"boxedClass", "(Ljavax/lang/model/type/PrimitiveType;)Ljavax/lang/model/element/TypeElement;"},
		{"unboxedType", "(Ljavax/lang/model/type/TypeMirror;)Ljavax/lang/model/type/PrimitiveType;"},
		{"getPrimitiveType", "(Ljavax/lang/model/type/TypeKind;)Ljavax/lang/model/type/PrimitiveType;"},
		{"getNullType", "()Ljavax/lang/model/type/NullType;"},
		{"getNoType", "(Ljavax/lang/model/type/TypeKind;)Ljavax/lang/model/type/NoType;"},
		{"getArrayType", "(Ljavax/lang/model/type/TypeMirror;)Ljavax/lang/model/type/ArrayType;"},
		{"getWildcardType", "(Ljavax/lang/model/type/TypeMirror;Ljavax/lang/model/type/TypeMirror;)Ljavax/lang/model/type/WildcardType;"},
		{"getDeclaredType", "(Ljavax/lang/model/element/TypeElement;[Ljavax/lang/model/type/TypeMirror;)Ljavax/lang/model/type/DeclaredType;"},
		{"getDeclaredType", "(Ljavax/lang/model/type/DeclaredType;Ljavax/lang/model/element/TypeElement;[Ljavax/lang/model/type/TypeMirror;)Ljavax/lang/model/type/DeclaredType;"},
		{"asMemberOf", "(Ljavax/lang/model/type/DeclaredType;Ljavax/lang/model/element/Element;)Ljavax/lang/model/type/TypeMirror;"},
	} {
		ret := "i64"
		sym := "jc_model_new_type"
		if m[0] == "directSupertypes" {
			sym = "jc_model_empty_list"
		}
		if m[0] == "boxedClass" {
			sym = "jc_model_new_element"
		}
		params := []string{"i64"}
		for i := 1; i < len(m[1]); i++ {
			if m[1][i] == 'L' || m[1][i] == '[' {
				params = append(params, "i64")
			}
		}
		add("javax/lang/model/util/Types", m[0], m[1], &Intrinsic{Sym: sym, Ret: ret, Params: params, Instance: true, Requires: elementsReq})
	}

	// ElementFilter static helpers.
	for _, m := range [][2]string{
		{"fieldsIn", "(Ljava/lang/Iterable;)Ljava/util/List;"}, {"fieldsIn", "(Ljava/util/Set;)Ljava/util/Set;"},
		{"recordComponentsIn", "(Ljava/lang/Iterable;)Ljava/util/List;"}, {"recordComponentsIn", "(Ljava/util/Set;)Ljava/util/Set;"},
		{"constructorsIn", "(Ljava/lang/Iterable;)Ljava/util/List;"}, {"constructorsIn", "(Ljava/util/Set;)Ljava/util/Set;"},
		{"methodsIn", "(Ljava/lang/Iterable;)Ljava/util/List;"}, {"methodsIn", "(Ljava/util/Set;)Ljava/util/Set;"},
		{"typesIn", "(Ljava/lang/Iterable;)Ljava/util/List;"}, {"typesIn", "(Ljava/util/Set;)Ljava/util/Set;"},
		{"packagesIn", "(Ljava/lang/Iterable;)Ljava/util/List;"}, {"packagesIn", "(Ljava/util/Set;)Ljava/util/Set;"},
		{"modulesIn", "(Ljava/lang/Iterable;)Ljava/util/List;"}, {"modulesIn", "(Ljava/util/Set;)Ljava/util/Set;"},
	} {
		ret := "i64"
		sym := "jc_model_empty_list"
		if len(m[1]) > 9 && m[1][1] == 'L' && m[1][2] == 'j' && m[1][3] == 'a' && containsSub(m[1], "java/util/Set") {
			sym = "jc_model_empty_set"
		}
		_ = ret
		add("javax/lang/model/util/ElementFilter", m[0], m[1], &Intrinsic{Sym: sym, Ret: "i64", Params: []string{"i64"}, Instance: false, Requires: modelReq})
	}

	// ElementKind / TypeKind enum methods.
	for _, pref := range []struct{ owner, prefix string }{
		{"javax/lang/model/element/ElementKind", "jc_model_elemkind"},
		{"javax/lang/model/type/TypeKind", "jc_model_typekind"},
	} {
		reg(pref.owner, "name", "()Ljava/lang/String;", "jc_enum_name", "i64", true, "i64")
		reg(pref.owner, "toString", "()Ljava/lang/String;", "jc_enum_name", "i64", true, "i64")
		reg(pref.owner, "ordinal", "()I", "jc_enum_ordinal", "i32", true, "i64")
		reg(pref.owner, "compareTo", "(Ljava/lang/Enum;)I", "jc_enum_compareTo", "i32", true, "i64", "i64")
		reg(pref.owner, "values", "()[L"+pref.owner+";", pref.prefix+"_values", "i64", false)
		reg(pref.owner, "valueOf", "(Ljava/lang/String;)L"+pref.owner+";", pref.prefix+"_valueOf", "i64", false, "i64")
	}
	reg("javax/lang/model/element/ElementKind", "isClass", "()Z", "jc_model_elemkind_isClass", "i32", true, "i64")
	reg("javax/lang/model/element/ElementKind", "isInterface", "()Z", "jc_model_elemkind_isInterface", "i32", true, "i64")
	reg("javax/lang/model/element/ElementKind", "isDeclaredType", "()Z", "jc_model_elemkind_isDeclared", "i32", true, "i64")
	reg("javax/lang/model/element/ElementKind", "isField", "()Z", "jc_model_elemkind_isField", "i32", true, "i64")
	reg("javax/lang/model/element/ElementKind", "isExecutable", "()Z", "jc_model_elemkind_isExec", "i32", true, "i64")
	reg("javax/lang/model/element/ElementKind", "isInitializer", "()Z", "jc_model_elemkind_isInit", "i32", true, "i64")
	reg("javax/lang/model/element/ElementKind", "isVariable", "()Z", "jc_model_elemkind_isVar", "i32", true, "i64")
	reg("javax/lang/model/type/TypeKind", "isPrimitive", "()Z", "jc_model_typekind_isPrimitive", "i32", true, "i64")

	// Trees stubs.
	for _, sig := range [][2]string{
		{"getTree", "(Ljavax/lang/model/element/Element;)Lcom/sun/source/tree/Tree;"},
		{"getElement", "(Lcom/sun/source/tree/Tree;)Ljavax/lang/model/element/Element;"},
		{"getTypeMirror", "(Lcom/sun/source/util/TreePath;)Ljavax/lang/model/type/TypeMirror;"},
		{"getPath", "(Ljavax/lang/model/element/Element;)Lcom/sun/source/util/TreePath;"},
		{"getPath", "(Lcom/sun/source/tree/Tree;)Lcom/sun/source/util/TreePath;"},
		{"getScope", "(Lcom/sun/source/util/TreePath;)Lcom/sun/source/util/Scope;"},
	} {
		if stringsHas(sig[0], "getElement") {
			add("com/sun/source/util/Trees", sig[0], sig[1], &Intrinsic{Sym: "jc_model_new_element", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: modelReq})
		} else if stringsHas(sig[0], "getTypeMirror") {
			add("com/sun/source/util/Trees", sig[0], sig[1], &Intrinsic{Sym: "jc_model_new_type", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: modelReq})
		} else {
			add("com/sun/source/util/Trees", sig[0], sig[1], &Intrinsic{Sym: "jc_model_null", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: modelReq})
		}
	}
	// Ensure models' constructors no-op.
	for _, c := range []string{"jc/NameImpl", "jc/TypeMirrorImpl", "jc/ElementImpl", "jc/CompletionImpl"} {
		reg(c, "<init>", "()V", "jc_tool_noop", "void", true, "i64")
	}
	// Generic model stubs are shared across method families with different
	// arities; pick an arity-suffixed C entry point.
	arityBases := map[string]bool{
		"jc_model_null": true, "jc_model_empty_list": true, "jc_model_empty_set": true,
		"jc_model_empty_map": true, "jc_model_new_type": true, "jc_model_new_element": true,
		"jc_model_toString": true, "jc_model_zero": true, "jc_model_new_name": true,
		"jc_model_element_simpleName": true, "jc_model_empty_anno_array": true,
	}
	for _, in := range intrinsics {
		if arityBases[in.Sym] {
			in.Sym = fmt.Sprintf("%s_%d", in.Sym, len(in.Params))
		}
	}
}

func containsSub(s, sub string) bool {
	for i := 0; i+len(sub) <= len(s); i++ {
		if s[i:i+len(sub)] == sub {
			return true
		}
	}
	return false
}

func stringsHas(s, sub string) bool { return containsSub(s, sub) }
