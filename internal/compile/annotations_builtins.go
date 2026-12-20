package compile

func init() {
	for name, def := range map[string]builtinDef{
		"java/lang/annotation/Annotation": {Name: "java/lang/annotation/Annotation", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/lang/annotation/Retention": {Name: "java/lang/annotation/Retention", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"value", "()Ljava/lang/annotation/RetentionPolicy;"}}},
		"java/lang/annotation/Repeatable": {Name: "java/lang/annotation/Repeatable", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"value", "()Ljava/lang/Class;"}}},
		"java/lang/annotation/Target": {Name: "java/lang/annotation/Target", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"value", "()[Ljava/lang/annotation/ElementType;"}}},
		"java/lang/annotation/Documented":              {Name: "java/lang/annotation/Documented", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/lang/annotation/Inherited":               {Name: "java/lang/annotation/Inherited", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/lang/annotation/RetentionPolicy":         {Name: "java/lang/annotation/RetentionPolicy", Super: "java/lang/Enum", Size: 24},
		"java/lang/annotation/ElementType":             {Name: "java/lang/annotation/ElementType", Super: "java/lang/Enum", Size: 24},
		"java/lang/reflect/AnnotatedElement":           {Name: "java/lang/reflect/AnnotatedElement", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/lang/reflect/AnnotatedType":              {Name: "java/lang/reflect/AnnotatedType", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/lang/reflect/AnnotatedArrayType":         {Name: "java/lang/reflect/AnnotatedArrayType", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/lang/reflect/AnnotatedParameterizedType": {Name: "java/lang/reflect/AnnotatedParameterizedType", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/lang/reflect/AnnotatedTypeVariable":      {Name: "java/lang/reflect/AnnotatedTypeVariable", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/lang/reflect/AnnotatedWildcardType":      {Name: "java/lang/reflect/AnnotatedWildcardType", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/lang/reflect/Type":                       {Name: "java/lang/reflect/Type", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/lang/reflect/ParameterizedType":          {Name: "java/lang/reflect/ParameterizedType", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/lang/reflect/GenericArrayType":           {Name: "java/lang/reflect/GenericArrayType", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/lang/reflect/WildcardType":               {Name: "java/lang/reflect/WildcardType", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/lang/reflect/TypeVariable":               {Name: "java/lang/reflect/TypeVariable", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/lang/reflect/GenericDeclaration":         {Name: "java/lang/reflect/GenericDeclaration", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/lang/reflect/Executable":                 {Name: "java/lang/reflect/Executable", Super: "java/lang/Object", Size: 16},
		"jc/AnnotatedTypeImpl":                         {Name: "jc/AnnotatedTypeImpl", Super: "java/lang/Object", Size: 64},
		"jc/AnnotatedArrayTypeImpl":                    {Name: "jc/AnnotatedArrayTypeImpl", Super: "java/lang/Object", Size: 64},
		"jc/AnnotatedParameterizedTypeImpl":            {Name: "jc/AnnotatedParameterizedTypeImpl", Super: "java/lang/Object", Size: 64},
		"jc/AnnotatedTypeVariableImpl":                 {Name: "jc/AnnotatedTypeVariableImpl", Super: "java/lang/Object", Size: 64},
		"jc/AnnotatedWildcardTypeImpl":                 {Name: "jc/AnnotatedWildcardTypeImpl", Super: "java/lang/Object", Size: 64},
		"jc/ParameterizedTypeImpl":                     {Name: "jc/ParameterizedTypeImpl", Super: "java/lang/Object", Size: 64},
		"jc/GenericArrayTypeImpl":                      {Name: "jc/GenericArrayTypeImpl", Super: "java/lang/Object", Size: 64},
		"jc/WildcardTypeImpl":                          {Name: "jc/WildcardTypeImpl", Super: "java/lang/Object", Size: 64},
		"jc/TypeVariableImpl":                          {Name: "jc/TypeVariableImpl", Super: "java/lang/Object", Size: 64},
		"java/lang/reflect/Parameter":                  {Name: "java/lang/reflect/Parameter", Super: "java/lang/Object", Size: 24},
		"java/lang/reflect/RecordComponent":            {Name: "java/lang/reflect/RecordComponent", Super: "java/lang/Object", Size: 40},
	} {
		builtinDefs[name] = def
	}
}
