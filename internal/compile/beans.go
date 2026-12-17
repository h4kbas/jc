package compile

import "fmt"

// JavaBeans, event model and javax.accessibility runtime surface. The native
// implementation lives in runtime/jc_beans.c.

type extraRuntimeDecl struct {
	Name   string
	Ret    string
	Params []string
}

var extraRuntimeDecls []extraRuntimeDecl

func registerRuntimeDecl(in *Intrinsic) {
	if in == nil || in.Sym == "" {
		return
	}
	ps := append([]string(nil), in.Params...)
	for _, e := range in.Extra {
		if i := indexByteSpace(e); i >= 0 {
			ps = append(ps, e[:i])
		} else if e != "" {
			ps = append(ps, e)
		}
	}
	if in.StaticClass != "" || in.CallerArg {
		ps = append(ps, "ptr")
	}
	addOne := func(name string) {
		if name == "" {
			return
		}
		for _, d := range extraRuntimeDecls {
			if d.Name == name {
				return
			}
		}
		extraRuntimeDecls = append(extraRuntimeDecls, extraRuntimeDecl{Name: name, Ret: in.Ret, Params: ps})
	}
	addOne(in.Sym)
	addOne(in.Dispatch)
}

func indexByteSpace(s string) int {
	for i := 0; i < len(s); i++ {
		if s[i] == ' ' {
			return i
		}
	}
	return -1
}

func addExtraRuntimeDecl(name, ret string, params ...string) {
	for _, d := range extraRuntimeDecls {
		if d.Name == name {
			return
		}
	}
	extraRuntimeDecls = append(extraRuntimeDecls, extraRuntimeDecl{Name: name, Ret: ret, Params: params})
}

var beansReq = []string{
	"java/util/EventObject", "java/util/EventListener", "java/util/EventListenerProxy",
	"java/util/ArrayList", "java/util/HashMap", "java/util/List", "java/util/Map",
	"java/util/Set", "java/util/Collection", "java/util/Enumeration", "jc/EntryEnum",
	"java/util/Locale", "java/util/Properties",
	"java/lang/Class", "java/lang/Object", "java/lang/String", "java/lang/StringBuilder",
	"java/lang/Boolean", "java/lang/Byte", "java/lang/Character", "java/lang/Short",
	"java/lang/Integer", "java/lang/Long", "java/lang/Float", "java/lang/Double",
	"java/lang/Number", "java/lang/Throwable", "java/lang/Exception",
	"java/lang/RuntimeException", "java/lang/IllegalArgumentException",
	"java/lang/IllegalStateException", "java/lang/NullPointerException",
	"java/lang/UnsupportedOperationException", "java/lang/ClassCastException",
	"java/lang/IndexOutOfBoundsException", "java/lang/ArrayIndexOutOfBoundsException",
	"java/lang/reflect/Method", "java/lang/reflect/Field", "java/lang/reflect/Constructor",
	"java/lang/reflect/AccessibleObject", "java/lang/reflect/Array", "java/lang/reflect/Modifier",
	"java/lang/reflect/Proxy", "java/lang/reflect/InvocationHandler",
	"java/io/OutputStream", "java/io/InputStream", "java/io/ByteArrayOutputStream",
	"java/io/ByteArrayInputStream", "java/io/IOException", "java/io/StringReader",
	"org/xml/sax/InputSource", "org/xml/sax/helpers/DefaultHandler",
	"java/beans/Beans", "java/beans/BeanDescriptor", "java/beans/BeanInfo",
	"java/beans/SimpleBeanInfo", "java/beans/GenericBeanInfo", "java/beans/Customizer",
	"java/beans/DesignMode", "java/beans/Visibility", "java/beans/PropertyChangeEvent",
	"java/beans/IndexedPropertyChangeEvent", "java/beans/PropertyChangeListener",
	"java/beans/VetoableChangeListener", "java/beans/PropertyChangeSupport",
	"java/beans/VetoableChangeSupport", "java/beans/PropertyChangeListenerProxy",
	"java/beans/VetoableChangeListenerProxy", "java/beans/PropertyVetoException",
	"java/beans/PropertyDescriptor", "java/beans/IndexedPropertyDescriptor",
	"java/beans/FeatureDescriptor", "java/beans/MethodDescriptor",
	"java/beans/ParameterDescriptor", "java/beans/EventSetDescriptor",
	"java/beans/Introspector", "java/beans/IntrospectionException",
	"java/beans/PropertyEditor", "java/beans/PropertyEditorSupport",
	"java/beans/PropertyEditorManager", "java/beans/ExceptionListener",
	"java/beans/PersistenceDelegate", "java/beans/DefaultPersistenceDelegate",
	"java/beans/Encoder", "java/beans/Statement", "java/beans/Expression",
	"java/beans/XMLEncoder", "java/beans/XMLDecoder",
	"java/beans/EventHandler", "java/beans/BeanProperty",
	"java/beans/ConstructorProperties", "java/beans/Transient", "java/beans/JavaBean",
	"java/beans/beancontext/BeanContext", "java/beans/beancontext/BeanContextChild",
	"java/beans/beancontext/BeanContextServices", "java/beans/beancontext/BeanContextSupport",
	"javax/accessibility/Accessible", "javax/accessibility/AccessibleContext",
	"javax/accessibility/AccessibleAction", "javax/accessibility/AccessibleBundle",
	"javax/accessibility/AccessibleRole", "javax/accessibility/AccessibleState",
	"javax/accessibility/AccessibleStateSet", "javax/accessibility/AccessibleRelation",
	"javax/accessibility/AccessibleRelationSet", "javax/accessibility/AccessibleComponent",
	"javax/accessibility/AccessibleEditableText", "javax/accessibility/AccessibleExtendedComponent",
	"javax/accessibility/AccessibleExtendedTable", "javax/accessibility/AccessibleExtendedText",
	"javax/accessibility/AccessibleHyperlink", "javax/accessibility/AccessibleHypertext",
	"javax/accessibility/AccessibleIcon", "javax/accessibility/AccessibleKeyBinding",
	"javax/accessibility/AccessibleSelection", "javax/accessibility/AccessibleStreamable",
	"javax/accessibility/AccessibleTable", "javax/accessibility/AccessibleTableModelChange",
	"javax/accessibility/AccessibleText", "javax/accessibility/AccessibleTextSequence",
	"javax/accessibility/AccessibleAttributeSequence", "javax/accessibility/AccessibleValue",
	"javax/accessibility/AccessibilityProvider", "javax/accessibility/AccessibleResourceBundle",
	"[Ljava/lang/Object;", "[Ljava/lang/String;", "[Ljava/lang/Class;",
	"[Ljava/lang/reflect/Method;", "[Ljava/beans/PropertyDescriptor;",
	"[Ljava/beans/EventSetDescriptor;", "[Ljava/beans/MethodDescriptor;",
	"[Ljava/beans/ParameterDescriptor;", "[Ljava/beans/BeanInfo;",
	"[Ljava/beans/PropertyChangeListener;", "[Ljava/beans/VetoableChangeListener;",
	"[Ljavax/accessibility/AccessibleState;", "[Ljavax/accessibility/AccessibleRelation;",
	"[Ljavax/accessibility/AccessibleIcon;", "[Ljavax/accessibility/AccessibleTextSequence;",
}

func init() {
	// java.util event base types.
	for name, def := range map[string]builtinDef{
		"java/awt/event/ActionListener":           {Name: "java/awt/event/ActionListener", Super: "java/lang/Object", IsIface: true, Methods: [][2]string{{"actionPerformed", "(Ljava/awt/event/ActionEvent;)V"}}},
		"java/awt/event/ActionEvent":              {Name: "java/awt/event/ActionEvent", Super: "java/util/EventObject", Size: 24},
		"java/awt/Point":                          {Name: "java/awt/Point", Super: "java/lang/Object", Size: 24, Fields: map[string]int{"xI": 8, "yI": 16}},
		"java/awt/Dimension":                      {Name: "java/awt/Dimension", Super: "java/lang/Object", Size: 24, Fields: map[string]int{"widthI": 8, "heightI": 16}},
		"java/awt/Rectangle":                      {Name: "java/awt/Rectangle", Super: "java/lang/Object", Size: 40, Fields: map[string]int{"xI": 8, "yI": 16, "widthI": 24, "heightI": 32}},
		"java/awt/IllegalComponentStateException": {Name: "java/awt/IllegalComponentStateException", Super: "java/lang/IllegalStateException", Size: 24},
		"java/util/EventObject":                   {Name: "java/util/EventObject", Super: "java/lang/Object", Size: 16, Fields: map[string]int{"sourceLjava/lang/Object;": 8}},
		"java/util/EventListener":                 {Name: "java/util/EventListener", Super: "java/lang/Object", IsIface: true},
		"java/util/EventListenerProxy":            {Name: "java/util/EventListenerProxy", Super: "java/lang/Object", Size: 16},
	} {
		builtinDefs[name] = def
	}
	builtinIfaces["java/util/EventObject"] = []string{"java/io/Serializable"}
	builtinIfaces["java/util/EventListenerProxy"] = []string{"java/util/EventListener"}
	builtinIfaces["java/awt/event/ActionListener"] = []string{"java/util/EventListener"}

	// java.beans descriptors and event classes.
	eventIface := func(name, method, desc string) builtinDef {
		return builtinDef{Name: name, Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{method, desc}}}
	}
	for name, def := range map[string]builtinDef{
		"java/beans/BeanDescriptor":                       {Name: "java/beans/BeanDescriptor", Super: "java/beans/FeatureDescriptor", Size: 16},
		"java/beans/FeatureDescriptor":                    {Name: "java/beans/FeatureDescriptor", Super: "java/lang/Object", Size: 16},
		"java/beans/PropertyDescriptor":                   {Name: "java/beans/PropertyDescriptor", Super: "java/beans/FeatureDescriptor", Size: 16},
		"java/beans/IndexedPropertyDescriptor":            {Name: "java/beans/IndexedPropertyDescriptor", Super: "java/beans/PropertyDescriptor", Size: 16},
		"java/beans/MethodDescriptor":                     {Name: "java/beans/MethodDescriptor", Super: "java/beans/FeatureDescriptor", Size: 16},
		"java/beans/ParameterDescriptor":                  {Name: "java/beans/ParameterDescriptor", Super: "java/beans/FeatureDescriptor", Size: 16},
		"java/beans/EventSetDescriptor":                   {Name: "java/beans/EventSetDescriptor", Super: "java/beans/FeatureDescriptor", Size: 16},
		"java/beans/BeanInfo":                             {Name: "java/beans/BeanInfo", Super: "java/lang/Object", IsIface: true},
		"java/beans/SimpleBeanInfo":                       {Name: "java/beans/SimpleBeanInfo", Super: "java/lang/Object", Size: 16},
		"java/beans/GenericBeanInfo":                      {Name: "java/beans/GenericBeanInfo", Super: "java/lang/Object", Size: 16},
		"java/beans/IntrospectionException":               {Name: "java/beans/IntrospectionException", Super: "java/lang/Exception", Size: 24},
		"java/beans/PropertyChangeEvent":                  {Name: "java/beans/PropertyChangeEvent", Super: "java/util/EventObject", Size: 24},
		"java/beans/IndexedPropertyChangeEvent":           {Name: "java/beans/IndexedPropertyChangeEvent", Super: "java/beans/PropertyChangeEvent", Size: 24},
		"java/beans/PropertyVetoException":                {Name: "java/beans/PropertyVetoException", Super: "java/lang/Exception", Size: 48},
		"java/beans/PropertyChangeSupport":                {Name: "java/beans/PropertyChangeSupport", Super: "java/lang/Object", Size: 16},
		"java/beans/VetoableChangeSupport":                {Name: "java/beans/VetoableChangeSupport", Super: "java/lang/Object", Size: 16},
		"java/beans/PropertyChangeListenerProxy":          {Name: "java/beans/PropertyChangeListenerProxy", Super: "java/util/EventListenerProxy", Size: 16},
		"java/beans/VetoableChangeListenerProxy":          {Name: "java/beans/VetoableChangeListenerProxy", Super: "java/util/EventListenerProxy", Size: 16},
		"java/beans/PropertyChangeListener":               eventIface("java/beans/PropertyChangeListener", "propertyChange", "(Ljava/beans/PropertyChangeEvent;)V"),
		"java/beans/VetoableChangeListener":               eventIface("java/beans/VetoableChangeListener", "vetoableChange", "(Ljava/beans/PropertyChangeEvent;)V"),
		"java/beans/ExceptionListener":                    eventIface("java/beans/ExceptionListener", "exceptionThrown", "(Ljava/lang/Exception;)V"),
		"java/beans/Customizer":                           {Name: "java/beans/Customizer", Super: "java/lang/Object", IsIface: true, Methods: [][2]string{{"setObject", "(Ljava/lang/Object;)V"}, {"addPropertyChangeListener", "(Ljava/beans/PropertyChangeListener;)V"}, {"removePropertyChangeListener", "(Ljava/beans/PropertyChangeListener;)V"}}},
		"java/beans/DesignMode":                           {Name: "java/beans/DesignMode", Super: "java/lang/Object", IsIface: true, Methods: [][2]string{{"setDesignTime", "(Z)V"}, {"isDesignTime", "()Z"}}},
		"java/beans/Visibility":                           {Name: "java/beans/Visibility", Super: "java/lang/Object", IsIface: true, Methods: [][2]string{{"needsGui", "()Z"}, {"dontUseGui", "()V"}, {"okToUseGui", "()V"}, {"avoidingGui", "()Z"}}},
		"java/beans/PropertyEditor":                       {Name: "java/beans/PropertyEditor", Super: "java/lang/Object", IsIface: true, Methods: [][2]string{{"setValue", "(Ljava/lang/Object;)V"}, {"getValue", "()Ljava/lang/Object;"}, {"isPaintable", "()Z"}, {"paintValue", "(Ljava/awt/Graphics;Ljava/awt/Rectangle;)V"}, {"getJavaInitializationString", "()Ljava/lang/String;"}, {"getAsText", "()Ljava/lang/String;"}, {"setAsText", "(Ljava/lang/String;)V"}, {"getTags", "()[Ljava/lang/String;"}, {"getCustomEditor", "()Ljava/awt/Component;"}, {"supportsCustomEditor", "()Z"}, {"addPropertyChangeListener", "(Ljava/beans/PropertyChangeListener;)V"}, {"removePropertyChangeListener", "(Ljava/beans/PropertyChangeListener;)V"}}},
		"java/beans/PropertyEditorSupport":                {Name: "java/beans/PropertyEditorSupport", Super: "java/lang/Object", Size: 16},
		"java/beans/PropertyEditorManager":                {Name: "java/beans/PropertyEditorManager", Super: "java/lang/Object", Size: 8},
		"java/beans/Beans":                                {Name: "java/beans/Beans", Super: "java/lang/Object", Size: 8},
		"java/beans/Introspector":                         {Name: "java/beans/Introspector", Super: "java/lang/Object", Size: 8},
		"java/beans/EventHandler":                         {Name: "java/beans/EventHandler", Super: "java/lang/Object", Size: 16},
		"java/beans/Statement":                            {Name: "java/beans/Statement", Super: "java/lang/Object", Size: 16},
		"java/beans/Expression":                           {Name: "java/beans/Expression", Super: "java/beans/Statement", Size: 16},
		"java/beans/PersistenceDelegate":                  {Name: "java/beans/PersistenceDelegate", Super: "java/lang/Object", Size: 8},
		"java/beans/DefaultPersistenceDelegate":           {Name: "java/beans/DefaultPersistenceDelegate", Super: "java/beans/PersistenceDelegate", Size: 16},
		"java/beans/Encoder":                              {Name: "java/beans/Encoder", Super: "java/lang/Object", Size: 16},
		"java/beans/XMLEncoder":                           {Name: "java/beans/XMLEncoder", Super: "java/beans/Encoder", Size: 16},
		"java/beans/XMLDecoder":                           {Name: "java/beans/XMLDecoder", Super: "java/lang/Object", Size: 16},
		"java/beans/BeanProperty":                         {Name: "java/beans/BeanProperty", Super: "java/lang/Object", IsIface: true},
		"java/beans/ConstructorProperties":                {Name: "java/beans/ConstructorProperties", Super: "java/lang/Object", IsIface: true},
		"java/beans/Transient":                            {Name: "java/beans/Transient", Super: "java/lang/Object", IsIface: true},
		"java/beans/JavaBean":                             {Name: "java/beans/JavaBean", Super: "java/lang/Object", IsIface: true},
		"java/beans/beancontext/BeanContext":              {Name: "java/beans/beancontext/BeanContext", Super: "java/lang/Object", IsIface: true},
		"java/beans/beancontext/BeanContextChild":         {Name: "java/beans/beancontext/BeanContextChild", Super: "java/lang/Object", IsIface: true, Methods: [][2]string{{"setBeanContext", "(Ljava/beans/beancontext/BeanContext;)V"}, {"getBeanContext", "()Ljava/beans/beancontext/BeanContext;"}, {"addPropertyChangeListener", "(Ljava/beans/PropertyChangeListener;)V"}, {"removePropertyChangeListener", "(Ljava/beans/PropertyChangeListener;)V"}, {"addVetoableChangeListener", "(Ljava/beans/VetoableChangeListener;)V"}, {"removeVetoableChangeListener", "(Ljava/beans/VetoableChangeListener;)V"}}},
		"java/beans/beancontext/BeanContextServices":      {Name: "java/beans/beancontext/BeanContextServices", Super: "java/beans/beancontext/BeanContext", IsIface: true},
		"java/beans/beancontext/BeanContextSupport":       {Name: "java/beans/beancontext/BeanContextSupport", Super: "java/lang/Object", Size: 16},
		"javax/accessibility/Accessible":                  {Name: "javax/accessibility/Accessible", Super: "java/lang/Object", IsIface: true, Methods: [][2]string{{"getAccessibleContext", "()Ljavax/accessibility/AccessibleContext;"}}},
		"javax/accessibility/AccessibleBundle":            {Name: "javax/accessibility/AccessibleBundle", Super: "java/lang/Object", Size: 16},
		"javax/accessibility/AccessibleRole":              {Name: "javax/accessibility/AccessibleRole", Super: "javax/accessibility/AccessibleBundle", Size: 16},
		"javax/accessibility/AccessibleState":             {Name: "javax/accessibility/AccessibleState", Super: "javax/accessibility/AccessibleBundle", Size: 16},
		"javax/accessibility/AccessibleStateSet":          {Name: "javax/accessibility/AccessibleStateSet", Super: "java/lang/Object", Size: 16},
		"javax/accessibility/AccessibleRelation":          {Name: "javax/accessibility/AccessibleRelation", Super: "javax/accessibility/AccessibleBundle", Size: 16},
		"javax/accessibility/AccessibleRelationSet":       {Name: "javax/accessibility/AccessibleRelationSet", Super: "java/lang/Object", Size: 16},
		"javax/accessibility/AccessibleContext":           {Name: "javax/accessibility/AccessibleContext", Super: "java/lang/Object", Size: 16},
		"javax/accessibility/AccessibleAction":            {Name: "javax/accessibility/AccessibleAction", Super: "java/lang/Object", IsIface: true, Methods: [][2]string{{"getAccessibleActionCount", "()I"}, {"getAccessibleActionDescription", "(I)Ljava/lang/String;"}, {"doAccessibleAction", "(I)Z"}}},
		"javax/accessibility/AccessibleComponent":         {Name: "javax/accessibility/AccessibleComponent", Super: "java/lang/Object", IsIface: true, Methods: [][2]string{{"getBackground", "()Ljava/awt/Color;"}, {"setBackground", "(Ljava/awt/Color;)V"}, {"getForeground", "()Ljava/awt/Color;"}, {"setForeground", "(Ljava/awt/Color;)V"}, {"getCursor", "()Ljava/awt/Cursor;"}, {"setCursor", "(Ljava/awt/Cursor;)V"}, {"getFont", "()Ljava/awt/Font;"}, {"setFont", "(Ljava/awt/Font;)V"}, {"getFontMetrics", "(Ljava/awt/Font;)Ljava/awt/FontMetrics;"}, {"isEnabled", "()Z"}, {"setEnabled", "(Z)V"}, {"isVisible", "()Z"}, {"setVisible", "(Z)V"}, {"isShowing", "()Z"}, {"contains", "(Ljava/awt/Point;)Z"}, {"getLocationOnScreen", "()Ljava/awt/Point;"}, {"getLocation", "()Ljava/awt/Point;"}, {"setLocation", "(Ljava/awt/Point;)V"}, {"getBounds", "()Ljava/awt/Rectangle;"}, {"setBounds", "(Ljava/awt/Rectangle;)V"}, {"getSize", "()Ljava/awt/Dimension;"}, {"setSize", "(Ljava/awt/Dimension;)V"}, {"getAccessibleAt", "(Ljava/awt/Point;)Ljavax/accessibility/Accessible;"}, {"isFocusTraversable", "()Z"}, {"requestFocus", "()V"}, {"addFocusListener", "(Ljava/awt/event/FocusListener;)V"}, {"removeFocusListener", "(Ljava/awt/event/FocusListener;)V"}}},
		"javax/accessibility/AccessibleEditableText":      {Name: "javax/accessibility/AccessibleEditableText", Super: "javax/accessibility/AccessibleText", IsIface: true, Methods: [][2]string{{"setTextContents", "(Ljava/lang/String;)V"}, {"insertTextAtIndex", "(ILjava/lang/String;)V"}, {"getTextRange", "(II)Ljava/lang/String;"}, {"delete", "(II)V"}, {"cut", "(II)V"}, {"paste", "(I)V"}, {"replaceText", "(IILjava/lang/String;)V"}, {"selectText", "(II)V"}, {"setAttributes", "(IILjavax/swing/text/AttributeSet;)V"}}},
		"javax/accessibility/AccessibleExtendedComponent": {Name: "javax/accessibility/AccessibleExtendedComponent", Super: "javax/accessibility/AccessibleComponent", IsIface: true, Methods: [][2]string{{"getToolTipText", "()Ljava/lang/String;"}, {"getTitledBorderText", "()Ljava/lang/String;"}, {"getAccessibleKeyBinding", "()Ljavax/accessibility/AccessibleKeyBinding;"}}},
		"javax/accessibility/AccessibleTable":             {Name: "javax/accessibility/AccessibleTable", Super: "java/lang/Object", IsIface: true, Methods: [][2]string{{"getAccessibleCaption", "()Ljavax/accessibility/Accessible;"}, {"setAccessibleCaption", "(Ljavax/accessibility/Accessible;)V"}, {"getAccessibleSummary", "()Ljavax/accessibility/Accessible;"}, {"setAccessibleSummary", "(Ljavax/accessibility/Accessible;)V"}, {"getAccessibleRowCount", "()I"}, {"getAccessibleColumnCount", "()I"}, {"getAccessibleAt", "(II)Ljavax/accessibility/Accessible;"}, {"getAccessibleRowExtentAt", "(II)I"}, {"getAccessibleColumnExtentAt", "(II)I"}, {"getAccessibleRowHeader", "()Ljavax/accessibility/AccessibleTable;"}, {"setAccessibleRowHeader", "(Ljavax/accessibility/AccessibleTable;)V"}, {"getAccessibleColumnHeader", "()Ljavax/accessibility/AccessibleTable;"}, {"setAccessibleColumnHeader", "(Ljavax/accessibility/AccessibleTable;)V"}, {"getAccessibleRowDescription", "(I)Ljavax/accessibility/Accessible;"}, {"setAccessibleRowDescription", "(ILjavax/accessibility/Accessible;)V"}, {"getAccessibleColumnDescription", "(I)Ljavax/accessibility/Accessible;"}, {"setAccessibleColumnDescription", "(ILjavax/accessibility/Accessible;)V"}, {"isAccessibleSelected", "(II)Z"}, {"isAccessibleRowSelected", "(I)Z"}, {"isAccessibleColumnSelected", "(I)Z"}, {"getSelectedAccessibleRows", "()[I"}, {"getSelectedAccessibleColumns", "()[I"}}},
		"javax/accessibility/AccessibleExtendedTable":     {Name: "javax/accessibility/AccessibleExtendedTable", Super: "javax/accessibility/AccessibleTable", IsIface: true, Methods: [][2]string{{"getAccessibleRow", "(I)I"}, {"getAccessibleColumn", "(I)I"}, {"getAccessibleIndex", "(II)I"}}},
		"javax/accessibility/AccessibleText":              {Name: "javax/accessibility/AccessibleText", Super: "java/lang/Object", IsIface: true, Methods: [][2]string{{"getIndexAtPoint", "(Ljava/awt/Point;)I"}, {"getCharacterBounds", "(I)Ljava/awt/Rectangle;"}, {"getCharCount", "()I"}, {"getCaretPosition", "()I"}, {"getAtIndex", "(II)Ljava/lang/String;"}, {"getAfterIndex", "(II)Ljava/lang/String;"}, {"getBeforeIndex", "(II)Ljava/lang/String;"}, {"getCharacterAttribute", "(I)Ljavax/swing/text/AttributeSet;"}, {"getSelectionStart", "()I"}, {"getSelectionEnd", "()I"}, {"getSelectedText", "()Ljava/lang/String;"}}},
		"javax/accessibility/AccessibleExtendedText":      {Name: "javax/accessibility/AccessibleExtendedText", Super: "java/lang/Object", IsIface: true, Methods: [][2]string{{"getTextRange", "(II)Ljava/lang/String;"}, {"getTextSequenceAt", "(II)Ljavax/accessibility/AccessibleTextSequence;"}, {"getTextSequenceAfter", "(II)Ljavax/accessibility/AccessibleTextSequence;"}, {"getTextSequenceBefore", "(II)Ljavax/accessibility/AccessibleTextSequence;"}, {"getTextBounds", "(II)Ljava/awt/Rectangle;"}}},
		"javax/accessibility/AccessibleHypertext":         {Name: "javax/accessibility/AccessibleHypertext", Super: "javax/accessibility/AccessibleText", IsIface: true, Methods: [][2]string{{"getLinkCount", "()I"}, {"getLink", "(I)Ljavax/accessibility/AccessibleHyperlink;"}, {"getLinkIndex", "(I)I"}}},
		"javax/accessibility/AccessibleHyperlink":         {Name: "javax/accessibility/AccessibleHyperlink", Super: "java/lang/Object", Size: 16},
		"javax/accessibility/AccessibleValue":             {Name: "javax/accessibility/AccessibleValue", Super: "java/lang/Object", IsIface: true, Methods: [][2]string{{"getCurrentAccessibleValue", "()Ljava/lang/Number;"}, {"setCurrentAccessibleValue", "(Ljava/lang/Number;)Z"}, {"getMinimumAccessibleValue", "()Ljava/lang/Number;"}, {"getMaximumAccessibleValue", "()Ljava/lang/Number;"}}},
		"javax/accessibility/AccessibleSelection":         {Name: "javax/accessibility/AccessibleSelection", Super: "java/lang/Object", IsIface: true, Methods: [][2]string{{"getAccessibleSelectionCount", "()I"}, {"getAccessibleSelection", "(I)Ljavax/accessibility/Accessible;"}, {"isAccessibleChildSelected", "(I)Z"}, {"addAccessibleSelection", "(I)V"}, {"removeAccessibleSelection", "(I)V"}, {"clearAccessibleSelection", "()V"}, {"selectAllAccessibleSelection", "()V"}}},
		"javax/accessibility/AccessibleTableModelChange":  {Name: "javax/accessibility/AccessibleTableModelChange", Super: "java/lang/Object", IsIface: true, Methods: [][2]string{{"getType", "()I"}, {"getFirstRow", "()I"}, {"getLastRow", "()I"}, {"getFirstColumn", "()I"}, {"getLastColumn", "()I"}}},
		"javax/accessibility/AccessibleTextSequence":      {Name: "javax/accessibility/AccessibleTextSequence", Super: "java/lang/Object", Size: 32, Fields: map[string]int{"startIndexI": 8, "endIndexI": 16, "textLjava/lang/String;": 24}},
		"javax/accessibility/AccessibleAttributeSequence": {Name: "javax/accessibility/AccessibleAttributeSequence", Super: "java/lang/Object", Size: 32, Fields: map[string]int{"startIndexI": 8, "endIndexI": 16, "attributesLjavax/swing/text/AttributeSet;": 24}},
		"javax/accessibility/AccessibleKeyBinding":        {Name: "javax/accessibility/AccessibleKeyBinding", Super: "java/lang/Object", IsIface: true, Methods: [][2]string{{"getAccessibleKeyBindingCount", "()I"}, {"getAccessibleKeyBinding", "(I)Ljava/lang/Object;"}}},
		"javax/accessibility/AccessibleIcon":              {Name: "javax/accessibility/AccessibleIcon", Super: "java/lang/Object", IsIface: true, Methods: [][2]string{{"getAccessibleIconDescription", "()Ljava/lang/String;"}, {"setAccessibleIconDescription", "(Ljava/lang/String;)V"}, {"getAccessibleIconWidth", "()I"}, {"getAccessibleIconHeight", "()I"}}},
		"javax/accessibility/AccessibleStreamable":        {Name: "javax/accessibility/AccessibleStreamable", Super: "java/lang/Object", IsIface: true, Methods: [][2]string{{"getMimeTypes", "()[Ljava/awt/datatransfer/DataFlavor;"}, {"getStream", "(Ljava/awt/datatransfer/DataFlavor;)Ljava/io/InputStream;"}}},
		"javax/accessibility/AccessibilityProvider":       {Name: "javax/accessibility/AccessibilityProvider", Super: "java/lang/Object", Size: 16},
		"javax/accessibility/AccessibleResourceBundle":    {Name: "javax/accessibility/AccessibleResourceBundle", Super: "java/util/ListResourceBundle", Size: 16},
	} {
		builtinDefs[name] = def
	}
	builtinIfaces["java/beans/BeanInfo"] = []string{}
	builtinIfaces["java/beans/SimpleBeanInfo"] = []string{"java/beans/BeanInfo"}
	builtinIfaces["java/beans/GenericBeanInfo"] = []string{"java/beans/BeanInfo"}
	builtinIfaces["java/beans/PropertyChangeListener"] = []string{"java/util/EventListener"}
	builtinIfaces["java/beans/VetoableChangeListener"] = []string{"java/util/EventListener"}
	builtinIfaces["java/beans/PropertyChangeListenerProxy"] = []string{"java/beans/PropertyChangeListener"}
	builtinIfaces["java/beans/VetoableChangeListenerProxy"] = []string{"java/beans/VetoableChangeListener"}
	builtinIfaces["java/beans/EventHandler"] = []string{"java/lang/reflect/InvocationHandler"}
	builtinIfaces["java/beans/PropertyChangeSupport"] = []string{"java/io/Serializable"}
	builtinIfaces["java/beans/VetoableChangeSupport"] = []string{"java/io/Serializable"}
	builtinIfaces["javax/accessibility/AccessibleEditableText"] = []string{"javax/accessibility/AccessibleText"}
	builtinIfaces["javax/accessibility/AccessibleExtendedComponent"] = []string{"javax/accessibility/AccessibleComponent"}
	builtinIfaces["javax/accessibility/AccessibleExtendedTable"] = []string{"javax/accessibility/AccessibleTable"}
	builtinIfaces["javax/accessibility/AccessibleHypertext"] = []string{"javax/accessibility/AccessibleText"}
	builtinIfaces["javax/accessibility/AccessibleHyperlink"] = []string{"javax/accessibility/AccessibleAction"}
	builtinIfaces["javax/accessibility/AccessibleBean"] = nil

	// BeanInfo method metadata.
	biMethods := [][2]string{
		{"getBeanDescriptor", "()Ljava/beans/BeanDescriptor;"},
		{"getEventSetDescriptors", "()[Ljava/beans/EventSetDescriptor;"},
		{"getDefaultEventIndex", "()I"},
		{"getPropertyDescriptors", "()[Ljava/beans/PropertyDescriptor;"},
		{"getDefaultPropertyIndex", "()I"},
		{"getMethodDescriptors", "()[Ljava/beans/MethodDescriptor;"},
		{"getAdditionalBeanInfo", "()[Ljava/beans/BeanInfo;"},
		{"getIcon", "(I)Ljava/awt/Image;"},
	}
	// builtinDef is a value type, so update the map entry in place.
	for _, n := range []string{"java/beans/BeanInfo", "java/beans/SimpleBeanInfo", "java/beans/GenericBeanInfo"} {
		d := builtinDefs[n]
		d.Methods = append(d.Methods, biMethods...)
		builtinDefs[n] = d
	}

	registerJavaMethods()
}

func registerJavaMethods() {
	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if len(in.Requires) == 0 {
			in.Requires = beansReq
		}
		registerRuntimeDecl(in)
		intrinsics[intKey(owner, name, desc)] = in
	}
	m := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true})
	}
	s := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params})
	}
	md := func(owner, name, desc, sym, disp, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Dispatch: disp, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true})
	}

	// Minimal java.awt event/geometry support used by beans and accessibility.
	aeCls := "java/awt/event/ActionEvent"
	m(aeCls, "<init>", "(Ljava/lang/Object;ILjava/lang/String;)V", "jc_ae_init", "void", "i64", "i32", "i64")
	m(aeCls, "<init>", "(Ljava/lang/Object;ILjava/lang/String;JI)V", "jc_ae_init_full", "void", "i64", "i32", "i64", "i64", "i32")
	m(aeCls, "getID", "()I", "jc_ae_getID", "i32")
	m(aeCls, "getActionCommand", "()Ljava/lang/String;", "jc_ae_getActionCommand", "i64")
	m(aeCls, "getWhen", "()J", "jc_ae_getWhen", "i64")
	m(aeCls, "getModifiers", "()I", "jc_ae_getModifiers", "i32")
	pt := "java/awt/Point"
	m(pt, "<init>", "()V", "jc_pt_init0", "void")
	m(pt, "<init>", "(II)V", "jc_pt_init", "void", "i32", "i32")
	m(pt, "getX", "()D", "jc_pt_getX", "i64")
	m(pt, "getY", "()D", "jc_pt_getY", "i64")
	m(pt, "setLocation", "(DD)V", "jc_pt_setLocationDD", "void", "i64", "i64")
	m(pt, "setLocation", "(II)V", "jc_pt_setLocationII", "void", "i32", "i32")
	m(pt, "toString", "()Ljava/lang/String;", "jc_pt_toString", "i64")
	dmCls := "java/awt/Dimension"
	m(dmCls, "<init>", "()V", "jc_dim_init0", "void")
	m(dmCls, "<init>", "(II)V", "jc_dim_init", "void", "i32", "i32")
	m(dmCls, "getWidth", "()D", "jc_dim_getWidth", "i64")
	m(dmCls, "getHeight", "()D", "jc_dim_getHeight", "i64")
	m(dmCls, "toString", "()Ljava/lang/String;", "jc_dim_toString", "i64")
	rt := "java/awt/Rectangle"
	m(rt, "<init>", "()V", "jc_rect_init0", "void")
	m(rt, "<init>", "(IIII)V", "jc_rect_init", "void", "i32", "i32", "i32", "i32")
	m(rt, "getX", "()D", "jc_rect_getX", "i64")
	m(rt, "getY", "()D", "jc_rect_getY", "i64")
	m(rt, "getWidth", "()D", "jc_rect_getWidth", "i64")
	m(rt, "getHeight", "()D", "jc_rect_getHeight", "i64")
	m(rt, "toString", "()Ljava/lang/String;", "jc_rect_toString", "i64")

	// java.util.EventObject
	m("java/util/EventObject", "<init>", "(Ljava/lang/Object;)V", "jc_evt_init", "void", "i64")
	m("java/util/EventObject", "getSource", "()Ljava/lang/Object;", "jc_evt_getSource", "i64")
	m("java/util/EventObject", "toString", "()Ljava/lang/String;", "jc_evt_toString", "i64")
	m("java/util/EventListenerProxy", "<init>", "(Ljava/util/EventListener;)V", "jc_elp_init", "void", "i64")
	m("java/util/EventListenerProxy", "getListener", "()Ljava/util/EventListener;", "jc_elp_getListener", "i64")

	// PropertyChangeEvent / IndexedPropertyChangeEvent / PropertyVetoException
	pce := "java/beans/PropertyChangeEvent"
	m(pce, "<init>", "(Ljava/lang/Object;Ljava/lang/String;Ljava/lang/Object;Ljava/lang/Object;)V", "jc_pce_init", "void", "i64", "i64", "i64", "i64")
	m(pce, "getPropertyName", "()Ljava/lang/String;", "jc_pce_getPropertyName", "i64")
	m(pce, "getNewValue", "()Ljava/lang/Object;", "jc_pce_getNewValue", "i64")
	m(pce, "getOldValue", "()Ljava/lang/Object;", "jc_pce_getOldValue", "i64")
	m(pce, "setPropagationId", "(Ljava/lang/Object;)V", "jc_pce_setPropagationId", "void", "i64")
	m(pce, "getPropagationId", "()Ljava/lang/Object;", "jc_pce_getPropagationId", "i64")
	m(pce, "toString", "()Ljava/lang/String;", "jc_pce_toString", "i64")
	ipce := "java/beans/IndexedPropertyChangeEvent"
	m(ipce, "<init>", "(Ljava/lang/Object;Ljava/lang/String;Ljava/lang/Object;Ljava/lang/Object;I)V", "jc_ipce_init", "void", "i64", "i64", "i64", "i64", "i32")
	m(ipce, "getIndex", "()I", "jc_ipce_getIndex", "i32")
	pve := "java/beans/PropertyVetoException"
	m(pve, "<init>", "(Ljava/lang/String;Ljava/beans/PropertyChangeEvent;)V", "jc_pve_init", "void", "i64", "i64")
	m(pve, "getPropertyChangeEvent", "()Ljava/beans/PropertyChangeEvent;", "jc_pve_getEvent", "i64")

	// PropertyChangeSupport / VetoableChangeSupport
	pcs := "java/beans/PropertyChangeSupport"
	m(pcs, "<init>", "(Ljava/lang/Object;)V", "jc_pcs_init", "void", "i64")
	m(pcs, "addPropertyChangeListener", "(Ljava/beans/PropertyChangeListener;)V", "jc_pcs_add", "void", "i64")
	m(pcs, "removePropertyChangeListener", "(Ljava/beans/PropertyChangeListener;)V", "jc_pcs_remove", "void", "i64")
	m(pcs, "getPropertyChangeListeners", "()[Ljava/beans/PropertyChangeListener;", "jc_pcs_listeners", "i64")
	m(pcs, "addPropertyChangeListener", "(Ljava/lang/String;Ljava/beans/PropertyChangeListener;)V", "jc_pcs_add_prop", "void", "i64", "i64")
	m(pcs, "removePropertyChangeListener", "(Ljava/lang/String;Ljava/beans/PropertyChangeListener;)V", "jc_pcs_remove_prop", "void", "i64", "i64")
	m(pcs, "getPropertyChangeListeners", "(Ljava/lang/String;)[Ljava/beans/PropertyChangeListener;", "jc_pcs_listeners_prop", "i64", "i64")
	m(pcs, "firePropertyChange", "(Ljava/lang/String;Ljava/lang/Object;Ljava/lang/Object;)V", "jc_pcs_fire_obj", "void", "i64", "i64", "i64")
	m(pcs, "firePropertyChange", "(Ljava/lang/String;II)V", "jc_pcs_fire_int", "void", "i64", "i32", "i32")
	m(pcs, "firePropertyChange", "(Ljava/lang/String;ZZ)V", "jc_pcs_fire_bool", "void", "i64", "i32", "i32")
	m(pcs, "firePropertyChange", "(Ljava/beans/PropertyChangeEvent;)V", "jc_pcs_fire_evt", "void", "i64")
	m(pcs, "fireIndexedPropertyChange", "(Ljava/lang/String;ILjava/lang/Object;Ljava/lang/Object;)V", "jc_pcs_fire_idx_obj", "void", "i64", "i32", "i64", "i64")
	m(pcs, "fireIndexedPropertyChange", "(Ljava/lang/String;III)V", "jc_pcs_fire_idx_int", "void", "i64", "i32", "i32", "i32")
	m(pcs, "fireIndexedPropertyChange", "(Ljava/lang/String;IZZ)V", "jc_pcs_fire_idx_bool", "void", "i64", "i32", "i32", "i32")
	m(pcs, "hasListeners", "(Ljava/lang/String;)Z", "jc_pcs_hasListeners", "i32", "i64")
	vcs := "java/beans/VetoableChangeSupport"
	m(vcs, "<init>", "(Ljava/lang/Object;)V", "jc_vcs_init", "void", "i64")
	m(vcs, "addVetoableChangeListener", "(Ljava/beans/VetoableChangeListener;)V", "jc_vcs_add", "void", "i64")
	m(vcs, "removeVetoableChangeListener", "(Ljava/beans/VetoableChangeListener;)V", "jc_vcs_remove", "void", "i64")
	m(vcs, "getVetoableChangeListeners", "()[Ljava/beans/VetoableChangeListener;", "jc_vcs_listeners", "i64")
	m(vcs, "addVetoableChangeListener", "(Ljava/lang/String;Ljava/beans/VetoableChangeListener;)V", "jc_vcs_add_prop", "void", "i64", "i64")
	m(vcs, "removeVetoableChangeListener", "(Ljava/lang/String;Ljava/beans/VetoableChangeListener;)V", "jc_vcs_remove_prop", "void", "i64", "i64")
	m(vcs, "getVetoableChangeListeners", "(Ljava/lang/String;)[Ljava/beans/VetoableChangeListener;", "jc_vcs_listeners_prop", "i64", "i64")
	m(vcs, "fireVetoableChange", "(Ljava/lang/String;Ljava/lang/Object;Ljava/lang/Object;)V", "jc_vcs_fire_obj", "void", "i64", "i64", "i64")
	m(vcs, "fireVetoableChange", "(Ljava/lang/String;II)V", "jc_vcs_fire_int", "void", "i64", "i32", "i32")
	m(vcs, "fireVetoableChange", "(Ljava/lang/String;ZZ)V", "jc_vcs_fire_bool", "void", "i64", "i32", "i32")
	m(vcs, "fireVetoableChange", "(Ljava/beans/PropertyChangeEvent;)V", "jc_vcs_fire_evt", "void", "i64")
	m(vcs, "hasListeners", "(Ljava/lang/String;)Z", "jc_vcs_hasListeners", "i32", "i64")

	pclp := "java/beans/PropertyChangeListenerProxy"
	m(pclp, "<init>", "(Ljava/lang/String;Ljava/beans/PropertyChangeListener;)V", "jc_pclp_init", "void", "i64", "i64")
	m(pclp, "propertyChange", "(Ljava/beans/PropertyChangeEvent;)V", "jc_pclp_propertyChange", "void", "i64")
	m(pclp, "getPropertyName", "()Ljava/lang/String;", "jc_pclp_getPropertyName", "i64")
	vclp := "java/beans/VetoableChangeListenerProxy"
	m(vclp, "<init>", "(Ljava/lang/String;Ljava/beans/VetoableChangeListener;)V", "jc_vclp_init", "void", "i64", "i64")
	m(vclp, "vetoableChange", "(Ljava/beans/PropertyChangeEvent;)V", "jc_vclp_vetoableChange", "void", "i64")
	m(vclp, "getPropertyName", "()Ljava/lang/String;", "jc_vclp_getPropertyName", "i64")

	// FeatureDescriptor and family.
	fd := "java/beans/FeatureDescriptor"
	m(fd, "<init>", "()V", "jc_feat_init", "void")
	m(fd, "getName", "()Ljava/lang/String;", "jc_fd_getName", "i64")
	m(fd, "setName", "(Ljava/lang/String;)V", "jc_fd_setName", "void", "i64")
	m(fd, "getDisplayName", "()Ljava/lang/String;", "jc_fd_getDisplayName", "i64")
	m(fd, "setDisplayName", "(Ljava/lang/String;)V", "jc_fd_setDisplayName", "void", "i64")
	m(fd, "isExpert", "()Z", "jc_fd_isExpert", "i32")
	m(fd, "setExpert", "(Z)V", "jc_fd_setExpert", "void", "i32")
	m(fd, "isHidden", "()Z", "jc_fd_isHidden", "i32")
	m(fd, "setHidden", "(Z)V", "jc_fd_setHidden", "void", "i32")
	m(fd, "isPreferred", "()Z", "jc_fd_isPreferred", "i32")
	m(fd, "setPreferred", "(Z)V", "jc_fd_setPreferred", "void", "i32")
	m(fd, "getShortDescription", "()Ljava/lang/String;", "jc_fd_getShortDescription", "i64")
	m(fd, "setShortDescription", "(Ljava/lang/String;)V", "jc_fd_setShortDescription", "void", "i64")
	m(fd, "setValue", "(Ljava/lang/String;Ljava/lang/Object;)V", "jc_fd_setValue", "void", "i64", "i64")
	m(fd, "getValue", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_fd_getValue", "i64", "i64")
	m(fd, "attributeNames", "()Ljava/util/Enumeration;", "jc_fd_attributeNames", "i64")
	m(fd, "toString", "()Ljava/lang/String;", "jc_fd_toString", "i64")

	bd := "java/beans/BeanDescriptor"
	m(bd, "<init>", "(Ljava/lang/Class;)V", "jc_bd_init", "void", "i64")
	m(bd, "<init>", "(Ljava/lang/Class;Ljava/lang/Class;)V", "jc_bd_init_custom", "void", "i64", "i64")
	m(bd, "getBeanClass", "()Ljava/lang/Class;", "jc_bd_getBeanClass", "i64")
	m(bd, "getCustomizerClass", "()Ljava/lang/Class;", "jc_bd_getCustomizerClass", "i64")

	pd := "java/beans/PropertyDescriptor"
	m(pd, "<init>", "(Ljava/lang/String;Ljava/lang/Class;)V", "jc_pd_init_bean", "void", "i64", "i64")
	m(pd, "<init>", "(Ljava/lang/String;Ljava/lang/Class;Ljava/lang/String;Ljava/lang/String;)V", "jc_pd_init_names", "void", "i64", "i64", "i64", "i64")
	m(pd, "<init>", "(Ljava/lang/String;Ljava/lang/reflect/Method;Ljava/lang/reflect/Method;)V", "jc_pd_init_methods", "void", "i64", "i64", "i64")
	m(pd, "getPropertyType", "()Ljava/lang/Class;", "jc_pd_getPropertyType", "i64")
	m(pd, "getReadMethod", "()Ljava/lang/reflect/Method;", "jc_pd_getReadMethod", "i64")
	m(pd, "setReadMethod", "(Ljava/lang/reflect/Method;)V", "jc_pd_setReadMethod", "void", "i64")
	m(pd, "getWriteMethod", "()Ljava/lang/reflect/Method;", "jc_pd_getWriteMethod", "i64")
	m(pd, "setWriteMethod", "(Ljava/lang/reflect/Method;)V", "jc_pd_setWriteMethod", "void", "i64")
	m(pd, "isBound", "()Z", "jc_pd_isBound", "i32")
	m(pd, "setBound", "(Z)V", "jc_pd_setBound", "void", "i32")
	m(pd, "isConstrained", "()Z", "jc_pd_isConstrained", "i32")
	m(pd, "setConstrained", "(Z)V", "jc_pd_setConstrained", "void", "i32")
	m(pd, "setPropertyEditorClass", "(Ljava/lang/Class;)V", "jc_pd_setPropertyEditorClass", "void", "i64")
	m(pd, "getPropertyEditorClass", "()Ljava/lang/Class;", "jc_pd_getPropertyEditorClass", "i64")
	m(pd, "createPropertyEditor", "(Ljava/lang/Object;)Ljava/beans/PropertyEditor;", "jc_pd_createPropertyEditor", "i64", "i64")
	m(pd, "equals", "(Ljava/lang/Object;)Z", "jc_pd_equals", "i32", "i64")
	m(pd, "hashCode", "()I", "jc_pd_hashCode", "i32")
	ipd := "java/beans/IndexedPropertyDescriptor"
	m(ipd, "<init>", "(Ljava/lang/String;Ljava/lang/Class;)V", "jc_ipd_init_bean", "void", "i64", "i64")
	m(ipd, "<init>", "(Ljava/lang/String;Ljava/lang/Class;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", "jc_ipd_init_names", "void", "i64", "i64", "i64", "i64", "i64", "i64")
	m(ipd, "<init>", "(Ljava/lang/String;Ljava/lang/reflect/Method;Ljava/lang/reflect/Method;Ljava/lang/reflect/Method;Ljava/lang/reflect/Method;)V", "jc_ipd_init_methods", "void", "i64", "i64", "i64", "i64", "i64")
	m(ipd, "getIndexedReadMethod", "()Ljava/lang/reflect/Method;", "jc_ipd_getIndexedReadMethod", "i64")
	m(ipd, "setIndexedReadMethod", "(Ljava/lang/reflect/Method;)V", "jc_ipd_setIndexedReadMethod", "void", "i64")
	m(ipd, "getIndexedWriteMethod", "()Ljava/lang/reflect/Method;", "jc_ipd_getIndexedWriteMethod", "i64")
	m(ipd, "setIndexedWriteMethod", "(Ljava/lang/reflect/Method;)V", "jc_ipd_setIndexedWriteMethod", "void", "i64")
	m(ipd, "getIndexedPropertyType", "()Ljava/lang/Class;", "jc_ipd_getIndexedPropertyType", "i64")
	m(ipd, "equals", "(Ljava/lang/Object;)Z", "jc_ipd_equals", "i32", "i64")
	m(ipd, "hashCode", "()I", "jc_ipd_hashCode", "i32")
	mdsc := "java/beans/MethodDescriptor"
	m(mdsc, "<init>", "(Ljava/lang/reflect/Method;)V", "jc_md_init", "void", "i64")
	m(mdsc, "<init>", "(Ljava/lang/reflect/Method;[Ljava/beans/ParameterDescriptor;)V", "jc_md_init_params", "void", "i64", "i64")
	m(mdsc, "getMethod", "()Ljava/lang/reflect/Method;", "jc_md_getMethod", "i64")
	m(mdsc, "getParameterDescriptors", "()[Ljava/beans/ParameterDescriptor;", "jc_md_getParameterDescriptors", "i64")
	for _, n := range []string{"java/beans/ParameterDescriptor"} {
		m(n, "<init>", "()V", "jc_feat_init", "void")
	}
	esd := "java/beans/EventSetDescriptor"
	m(esd, "<init>", "(Ljava/lang/Class;Ljava/lang/String;Ljava/lang/Class;Ljava/lang/String;)V", "jc_esd_init4", "void", "i64", "i64", "i64", "i64")
	m(esd, "<init>", "(Ljava/lang/Class;Ljava/lang/String;Ljava/lang/Class;[Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", "jc_esd_init6", "void", "i64", "i64", "i64", "i64", "i64", "i64")
	m(esd, "<init>", "(Ljava/lang/Class;Ljava/lang/String;Ljava/lang/Class;[Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", "jc_esd_init7", "void", "i64", "i64", "i64", "i64", "i64", "i64", "i64")
	m(esd, "<init>", "(Ljava/lang/String;Ljava/lang/Class;[Ljava/lang/reflect/Method;Ljava/lang/reflect/Method;Ljava/lang/reflect/Method;)V", "jc_esd_init5", "void", "i64", "i64", "i64", "i64", "i64")
	m(esd, "<init>", "(Ljava/lang/String;Ljava/lang/Class;[Ljava/lang/reflect/Method;Ljava/lang/reflect/Method;Ljava/lang/reflect/Method;Ljava/lang/reflect/Method;)V", "jc_esd_init6m", "void", "i64", "i64", "i64", "i64", "i64", "i64")
	m(esd, "<init>", "(Ljava/lang/String;Ljava/lang/Class;[Ljava/beans/MethodDescriptor;Ljava/lang/reflect/Method;Ljava/lang/reflect/Method;)V", "jc_esd_init_md", "void", "i64", "i64", "i64", "i64", "i64")
	m(esd, "getListenerType", "()Ljava/lang/Class;", "jc_esd_getListenerType", "i64")
	m(esd, "getListenerMethods", "()[Ljava/lang/reflect/Method;", "jc_esd_getListenerMethods", "i64")
	m(esd, "getListenerMethodDescriptors", "()[Ljava/beans/MethodDescriptor;", "jc_esd_getListenerMethodDescriptors", "i64")
	m(esd, "getAddListenerMethod", "()Ljava/lang/reflect/Method;", "jc_esd_getAddListenerMethod", "i64")
	m(esd, "getRemoveListenerMethod", "()Ljava/lang/reflect/Method;", "jc_esd_getRemoveListenerMethod", "i64")
	m(esd, "getGetListenerMethod", "()Ljava/lang/reflect/Method;", "jc_esd_getGetListenerMethod", "i64")
	m(esd, "setUnicast", "(Z)V", "jc_esd_setUnicast", "void", "i32")
	m(esd, "isUnicast", "()Z", "jc_esd_isUnicast", "i32")
	m(esd, "setInDefaultEventSet", "(Z)V", "jc_esd_setInDefaultEventSet", "void", "i32")
	m(esd, "isInDefaultEventSet", "()Z", "jc_esd_isInDefaultEventSet", "i32")

	// BeanInfo defaults and Introspector.
	simple := "java/beans/SimpleBeanInfo"
	m(simple, "<init>", "()V", "jc_bi_default_init", "void")
	m(simple, "getBeanDescriptor", "()Ljava/beans/BeanDescriptor;", "jc_bi_default_nil0", "i64")
	m(simple, "getPropertyDescriptors", "()[Ljava/beans/PropertyDescriptor;", "jc_bi_default_nil0", "i64")
	m(simple, "getDefaultPropertyIndex", "()I", "jc_bi_default_neg1", "i32")
	m(simple, "getEventSetDescriptors", "()[Ljava/beans/EventSetDescriptor;", "jc_bi_default_nil0", "i64")
	m(simple, "getDefaultEventIndex", "()I", "jc_bi_default_neg1", "i32")
	m(simple, "getMethodDescriptors", "()[Ljava/beans/MethodDescriptor;", "jc_bi_default_nil0", "i64")
	m(simple, "getAdditionalBeanInfo", "()[Ljava/beans/BeanInfo;", "jc_bi_default_nil0", "i64")
	m(simple, "getIcon", "(I)Ljava/awt/Image;", "jc_bi_default_nil", "i64", "i32")
	m(simple, "loadImage", "(Ljava/lang/String;)Ljava/awt/Image;", "jc_bi_default_nil", "i64", "i64")
	m("java/beans/GenericBeanInfo", "getBeanDescriptor", "()Ljava/beans/BeanDescriptor;", "jc_bi_getBeanDescriptor", "i64")
	m("java/beans/GenericBeanInfo", "getPropertyDescriptors", "()[Ljava/beans/PropertyDescriptor;", "jc_bi_getPropertyDescriptors", "i64")
	m("java/beans/GenericBeanInfo", "getDefaultPropertyIndex", "()I", "jc_bi_getDefaultPropertyIndex", "i32")
	m("java/beans/GenericBeanInfo", "getEventSetDescriptors", "()[Ljava/beans/EventSetDescriptor;", "jc_bi_getEventSetDescriptors", "i64")
	m("java/beans/GenericBeanInfo", "getDefaultEventIndex", "()I", "jc_bi_getDefaultEventIndex", "i32")
	m("java/beans/GenericBeanInfo", "getMethodDescriptors", "()[Ljava/beans/MethodDescriptor;", "jc_bi_getMethodDescriptors", "i64")
	m("java/beans/GenericBeanInfo", "getAdditionalBeanInfo", "()[Ljava/beans/BeanInfo;", "jc_bi_getAdditionalBeanInfo", "i64")
	m("java/beans/GenericBeanInfo", "getIcon", "(I)Ljava/awt/Image;", "jc_bi_getIcon", "i64", "i32")

	intro := "java/beans/Introspector"
	s(intro, "getBeanInfo", "(Ljava/lang/Class;)Ljava/beans/BeanInfo;", "jc_intro_getBeanInfo", "i64", "i64")
	s(intro, "getBeanInfo", "(Ljava/lang/Class;I)Ljava/beans/BeanInfo;", "jc_intro_getBeanInfo_mode", "i64", "i64", "i32")
	s(intro, "getBeanInfo", "(Ljava/lang/Class;Ljava/lang/Class;)Ljava/beans/BeanInfo;", "jc_intro_getBeanInfo_stop", "i64", "i64", "i64")
	s(intro, "getBeanInfo", "(Ljava/lang/Class;Ljava/lang/Class;I)Ljava/beans/BeanInfo;", "jc_intro_getBeanInfo_stop_mode", "i64", "i64", "i64", "i32")
	s(intro, "decapitalize", "(Ljava/lang/String;)Ljava/lang/String;", "jc_intro_decapitalize", "i64", "i64")
	s(intro, "getBeanInfoSearchPath", "()[Ljava/lang/String;", "jc_intro_getSearchPath", "i64")
	s(intro, "setBeanInfoSearchPath", "([Ljava/lang/String;)V", "jc_intro_setSearchPath", "void", "i64")
	s(intro, "flushCaches", "()V", "jc_intro_flushCaches", "void")
	s(intro, "flushFromCaches", "(Ljava/lang/Class;)V", "jc_intro_flushFromCaches", "void", "i64")

	// Property editors.
	pes := "java/beans/PropertyEditorSupport"
	m(pes, "<init>", "()V", "jc_pes_init", "void")
	m(pes, "<init>", "(Ljava/lang/Object;)V", "jc_pes_init_source", "void", "i64")
	m(pes, "getSource", "()Ljava/lang/Object;", "jc_pes_getSource", "i64")
	m(pes, "setSource", "(Ljava/lang/Object;)V", "jc_pes_setSource", "void", "i64")
	m(pes, "setValue", "(Ljava/lang/Object;)V", "jc_pes_setValue", "void", "i64")
	m(pes, "getValue", "()Ljava/lang/Object;", "jc_pes_getValue", "i64")
	m(pes, "isPaintable", "()Z", "jc_pes_isPaintable", "i32")
	m(pes, "paintValue", "(Ljava/awt/Graphics;Ljava/awt/Rectangle;)V", "jc_pes_paintValue", "void", "i64", "i64")
	m(pes, "getJavaInitializationString", "()Ljava/lang/String;", "jc_pes_getJavaInitializationString", "i64")
	m(pes, "getAsText", "()Ljava/lang/String;", "jc_pes_getAsText", "i64")
	m(pes, "setAsText", "(Ljava/lang/String;)V", "jc_pes_setAsText", "void", "i64")
	m(pes, "getTags", "()[Ljava/lang/String;", "jc_pes_getTags", "i64")
	m(pes, "getCustomEditor", "()Ljava/awt/Component;", "jc_pes_getCustomEditor", "i64")
	m(pes, "supportsCustomEditor", "()Z", "jc_pes_supportsCustomEditor", "i32")
	m(pes, "addPropertyChangeListener", "(Ljava/beans/PropertyChangeListener;)V", "jc_pes_addListener", "void", "i64")
	m(pes, "removePropertyChangeListener", "(Ljava/beans/PropertyChangeListener;)V", "jc_pes_removeListener", "void", "i64")
	m(pes, "firePropertyChange", "()V", "jc_pes_firePropertyChange", "void")
	pem := "java/beans/PropertyEditorManager"
	s(pem, "registerEditor", "(Ljava/lang/Class;Ljava/lang/Class;)V", "jc_pem_registerEditor", "void", "i64", "i64")
	s(pem, "findEditor", "(Ljava/lang/Class;)Ljava/beans/PropertyEditor;", "jc_pem_findEditor", "i64", "i64")
	s(pem, "getEditorSearchPath", "()[Ljava/lang/String;", "jc_pem_getEditorSearchPath", "i64")
	s(pem, "setEditorSearchPath", "([Ljava/lang/String;)V", "jc_pem_setEditorSearchPath", "void", "i64")
	m(pem, "<init>", "()V", "jc_pem_init", "void")

	beansCls := "java/beans/Beans"
	m(beansCls, "<init>", "()V", "jc_beans_init", "void")
	s(beansCls, "instantiate", "(Ljava/lang/ClassLoader;Ljava/lang/String;)Ljava/lang/Object;", "jc_beans_instantiate", "i64", "i64", "i64")
	s(beansCls, "instantiate", "(Ljava/lang/ClassLoader;Ljava/lang/String;Ljava/beans/beancontext/BeanContext;)Ljava/lang/Object;", "jc_beans_instantiate_ctx", "i64", "i64", "i64", "i64")
	s(beansCls, "getInstanceOf", "(Ljava/lang/Object;Ljava/lang/Class;)Ljava/lang/Object;", "jc_beans_getInstanceOf", "i64", "i64", "i64")
	s(beansCls, "isInstanceOf", "(Ljava/lang/Object;Ljava/lang/Class;)Z", "jc_beans_isInstanceOf", "i32", "i64", "i64")
	s(beansCls, "isDesignTime", "()Z", "jc_beans_isDesignTime", "i32")
	s(beansCls, "isGuiAvailable", "()Z", "jc_beans_isGuiAvailable", "i32")
	s(beansCls, "setDesignTime", "(Z)V", "jc_beans_setDesignTime", "void", "i32")
	s(beansCls, "setGuiAvailable", "(Z)V", "jc_beans_setGuiAvailable", "void", "i32")

	// EventHandler.
	eh := "java/beans/EventHandler"
	m(eh, "<init>", "(Ljava/lang/Object;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", "jc_eventh_init", "void", "i64", "i64", "i64", "i64")
	m(eh, "getTarget", "()Ljava/lang/Object;", "jc_eventh_getTarget", "i64")
	m(eh, "getAction", "()Ljava/lang/String;", "jc_eventh_getAction", "i64")
	m(eh, "getEventPropertyName", "()Ljava/lang/String;", "jc_eventh_getEventPropertyName", "i64")
	m(eh, "getListenerMethodName", "()Ljava/lang/String;", "jc_eventh_getListenerMethodName", "i64")
	m(eh, "invoke", "(Ljava/lang/Object;Ljava/lang/reflect/Method;[Ljava/lang/Object;)Ljava/lang/Object;", "jc_eventh_invoke", "i64", "i64", "i64")
	s(eh, "create", "(Ljava/lang/Class;Ljava/lang/Object;Ljava/lang/String;)Ljava/lang/Object;", "jc_eventh_create3", "i64", "i64", "i64", "i64")
	s(eh, "create", "(Ljava/lang/Class;Ljava/lang/Object;Ljava/lang/String;Ljava/lang/String;)Ljava/lang/Object;", "jc_eventh_create4", "i64", "i64", "i64", "i64", "i64")
	s(eh, "create", "(Ljava/lang/Class;Ljava/lang/Object;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)Ljava/lang/Object;", "jc_eventh_create5", "i64", "i64", "i64", "i64", "i64", "i64")

	// Persistence / Statement / Expression / Encoder / XMLEncoder / XMLDecoder.
	st := "java/beans/Statement"
	m(st, "<init>", "(Ljava/lang/Object;Ljava/lang/String;[Ljava/lang/Object;)V", "jc_stmt_init", "void", "i64", "i64", "i64")
	m(st, "getTarget", "()Ljava/lang/Object;", "jc_stmt_getTarget", "i64")
	m(st, "getMethodName", "()Ljava/lang/String;", "jc_stmt_getMethodName", "i64")
	m(st, "getArguments", "()[Ljava/lang/Object;", "jc_stmt_getArguments", "i64")
	m(st, "execute", "()V", "jc_stmt_execute", "void")
	m(st, "toString", "()Ljava/lang/String;", "jc_stmt_toString", "i64")
	ex := "java/beans/Expression"
	m(ex, "<init>", "(Ljava/lang/Object;Ljava/lang/String;[Ljava/lang/Object;)V", "jc_expr_init", "void", "i64", "i64", "i64")
	m(ex, "<init>", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/lang/String;[Ljava/lang/Object;)V", "jc_expr_init4", "void", "i64", "i64", "i64", "i64")
	m(ex, "execute", "()V", "jc_expr_execute", "void")
	m(ex, "getValue", "()Ljava/lang/Object;", "jc_expr_getValue", "i64")
	m(ex, "setValue", "(Ljava/lang/Object;)V", "jc_expr_setValue", "void", "i64")
	m(ex, "toString", "()Ljava/lang/String;", "jc_expr_toString", "i64")
	pdleg := "java/beans/PersistenceDelegate"
	md(pdleg, "writeObject", "(Ljava/lang/Object;Ljava/beans/Encoder;)V", "jc_pdleg_write_base", "jc_pdleg_dispatch_write", "void", "i64", "i64")
	s(pdleg, "initialize", "(Ljava/lang/Class;Ljava/lang/Object;Ljava/lang/Object;Ljava/beans/Encoder;)V", "jc_pdleg_initialize", "void", "i64", "i64", "i64", "i64")
	s(pdleg, "mutatesTo", "(Ljava/lang/Object;Ljava/lang/Object;)Z", "jc_pdleg_mutatesTo", "i32", "i64", "i64")
	dpd := "java/beans/DefaultPersistenceDelegate"
	m(dpd, "<init>", "()V", "jc_dpd_init", "void")
	m(dpd, "<init>", "([Ljava/lang/String;)V", "jc_dpd_init_props", "void", "i64")
	md(dpd, "writeObject", "(Ljava/lang/Object;Ljava/beans/Encoder;)V", "jc_dpd_write", "jc_pdleg_dispatch_write", "void", "i64", "i64")
	enc := "java/beans/Encoder"
	m(enc, "<init>", "()V", "jc_enc_init", "void")
	m(enc, "setExceptionListener", "(Ljava/beans/ExceptionListener;)V", "jc_enc_setExceptionListener", "void", "i64")
	m(enc, "getExceptionListener", "()Ljava/beans/ExceptionListener;", "jc_enc_getExceptionListener", "i64")
	m(enc, "getPersistenceDelegate", "(Ljava/lang/Class;)Ljava/beans/PersistenceDelegate;", "jc_enc_getPersistenceDelegate", "i64", "i64")
	m(enc, "setPersistenceDelegate", "(Ljava/lang/Class;Ljava/beans/PersistenceDelegate;)V", "jc_enc_setPersistenceDelegate", "void", "i64", "i64")
	m(enc, "remove", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_enc_remove", "i64", "i64")
	m(enc, "get", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_enc_get", "i64", "i64")
	m(enc, "writeObject", "(Ljava/lang/Object;)V", "jc_enc_writeObject", "void", "i64")
	m(enc, "writeStatement", "(Ljava/beans/Statement;)V", "jc_enc_writeStatement", "void", "i64")
	m(enc, "writeExpression", "(Ljava/beans/Expression;)V", "jc_enc_writeExpression", "void", "i64")
	xe := "java/beans/XMLEncoder"
	m(xe, "<init>", "(Ljava/io/OutputStream;)V", "jc_xenc_init", "void", "i64")
	m(xe, "<init>", "(Ljava/io/OutputStream;Ljava/lang/String;ZI)V", "jc_xenc_init_full", "void", "i64", "i64", "i32", "i32")
	m(xe, "setOwner", "(Ljava/lang/Object;)V", "jc_xenc_setOwner", "void", "i64")
	m(xe, "getOwner", "()Ljava/lang/Object;", "jc_xenc_getOwner", "i64")
	m(xe, "writeObject", "(Ljava/lang/Object;)V", "jc_xenc_writeObject", "void", "i64")
	m(xe, "writeStatement", "(Ljava/beans/Statement;)V", "jc_xenc_writeStatement", "void", "i64")
	m(xe, "writeExpression", "(Ljava/beans/Expression;)V", "jc_xenc_writeExpression", "void", "i64")
	m(xe, "flush", "()V", "jc_xenc_flush", "void")
	m(xe, "close", "()V", "jc_xenc_close", "void")
	xd := "java/beans/XMLDecoder"
	m(xd, "<init>", "(Ljava/io/InputStream;)V", "jc_xdec_init_stream", "void", "i64")
	m(xd, "<init>", "(Ljava/io/InputStream;Ljava/lang/Object;)V", "jc_xdec_init_stream_owner", "void", "i64", "i64")
	m(xd, "<init>", "(Ljava/io/InputStream;Ljava/lang/Object;Ljava/beans/ExceptionListener;)V", "jc_xdec_init_stream_owner_listener", "void", "i64", "i64", "i64")
	m(xd, "<init>", "(Ljava/io/InputStream;Ljava/lang/Object;Ljava/beans/ExceptionListener;Ljava/lang/ClassLoader;)V", "jc_xdec_init_stream_full", "void", "i64", "i64", "i64", "i64")
	m(xd, "<init>", "(Lorg/xml/sax/InputSource;)V", "jc_xdec_init_source", "void", "i64")
	m(xd, "close", "()V", "jc_xdec_close", "void")
	m(xd, "setExceptionListener", "(Ljava/beans/ExceptionListener;)V", "jc_xdec_setExceptionListener", "void", "i64")
	m(xd, "getExceptionListener", "()Ljava/beans/ExceptionListener;", "jc_xdec_getExceptionListener", "i64")
	m(xd, "readObject", "()Ljava/lang/Object;", "jc_xdec_readObject", "i64")
	m(xd, "setOwner", "(Ljava/lang/Object;)V", "jc_xdec_setOwner", "void", "i64")
	m(xd, "getOwner", "()Ljava/lang/Object;", "jc_xdec_getOwner", "i64")
	s(xd, "createHandler", "(Ljava/lang/Object;Ljava/beans/ExceptionListener;Ljava/lang/ClassLoader;)Lorg/xml/sax/helpers/DefaultHandler;", "jc_xdec_createHandler", "i64", "i64", "i64", "i64")

	// Accessibility.
	ab := "javax/accessibility/AccessibleBundle"
	m(ab, "<init>", "()V", "jc_acc_bundle_init", "void")
	m(ab, "<init>", "(Ljava/lang/String;)V", "jc_acc_bundle_init_key", "void", "i64")
	m(ab, "toDisplayString", "(Ljava/util/Locale;)Ljava/lang/String;", "jc_acc_bundle_toDisplayString_locale", "i64", "i64")
	m(ab, "toDisplayString", "()Ljava/lang/String;", "jc_acc_bundle_toDisplayString", "i64")
	m(ab, "toString", "()Ljava/lang/String;", "jc_acc_bundle_toString", "i64")
	for _, n := range []string{"javax/accessibility/AccessibleRole", "javax/accessibility/AccessibleState"} {
		m(n, "<init>", "(Ljava/lang/String;)V", "jc_acc_bundle_init_key", "void", "i64")
	}
	ar := "javax/accessibility/AccessibleRelation"
	m(ar, "<init>", "(Ljava/lang/String;)V", "jc_acc_relation_init_key", "void", "i64")
	m(ar, "<init>", "(Ljava/lang/String;Ljava/lang/Object;)V", "jc_acc_relation_init_obj", "void", "i64", "i64")
	m(ar, "<init>", "(Ljava/lang/String;[Ljava/lang/Object;)V", "jc_acc_relation_init_arr", "void", "i64", "i64")
	m(ar, "getKey", "()Ljava/lang/String;", "jc_acc_relation_getKey", "i64")
	m(ar, "getTarget", "()[Ljava/lang/Object;", "jc_acc_relation_getTarget", "i64")
	m(ar, "setTarget", "(Ljava/lang/Object;)V", "jc_acc_relation_setTarget_obj", "void", "i64")
	m(ar, "setTarget", "([Ljava/lang/Object;)V", "jc_acc_relation_setTarget_arr", "void", "i64")
	ars := "javax/accessibility/AccessibleRelationSet"
	m(ars, "<init>", "()V", "jc_acc_rels_init", "void")
	m(ars, "<init>", "([Ljavax/accessibility/AccessibleRelation;)V", "jc_acc_rels_init_arr", "void", "i64")
	m(ars, "add", "(Ljavax/accessibility/AccessibleRelation;)Z", "jc_acc_rels_add", "i32", "i64")
	m(ars, "addAll", "([Ljavax/accessibility/AccessibleRelation;)V", "jc_acc_rels_addAll", "void", "i64")
	m(ars, "remove", "(Ljavax/accessibility/AccessibleRelation;)Z", "jc_acc_rels_remove", "i32", "i64")
	m(ars, "clear", "()V", "jc_acc_rels_clear", "void")
	m(ars, "size", "()I", "jc_acc_rels_size", "i32")
	m(ars, "contains", "(Ljava/lang/String;)Z", "jc_acc_rels_contains", "i32", "i64")
	m(ars, "get", "(Ljava/lang/String;)Ljavax/accessibility/AccessibleRelation;", "jc_acc_rels_get", "i64", "i64")
	m(ars, "toArray", "()[Ljavax/accessibility/AccessibleRelation;", "jc_acc_rels_toArray", "i64")
	m(ars, "toString", "()Ljava/lang/String;", "jc_acc_rels_toString", "i64")
	ss := "javax/accessibility/AccessibleStateSet"
	m(ss, "<init>", "()V", "jc_acc_states_init", "void")
	m(ss, "<init>", "([Ljavax/accessibility/AccessibleState;)V", "jc_acc_states_init_arr", "void", "i64")
	m(ss, "add", "(Ljavax/accessibility/AccessibleState;)Z", "jc_acc_states_add", "i32", "i64")
	m(ss, "addAll", "([Ljavax/accessibility/AccessibleState;)V", "jc_acc_states_addAll", "void", "i64")
	m(ss, "remove", "(Ljavax/accessibility/AccessibleState;)Z", "jc_acc_states_remove", "i32", "i64")
	m(ss, "clear", "()V", "jc_acc_states_clear", "void")
	m(ss, "contains", "(Ljavax/accessibility/AccessibleState;)Z", "jc_acc_states_contains", "i32", "i64")
	m(ss, "toArray", "()[Ljavax/accessibility/AccessibleState;", "jc_acc_states_toArray", "i64")
	m(ss, "toString", "()Ljava/lang/String;", "jc_acc_states_toString", "i64")
	ac := "javax/accessibility/AccessibleContext"
	m(ac, "<init>", "()V", "jc_acc_ctx_init", "void")
	m(ac, "getAccessibleName", "()Ljava/lang/String;", "jc_acc_ctx_getName", "i64")
	m(ac, "setAccessibleName", "(Ljava/lang/String;)V", "jc_acc_ctx_setName", "void", "i64")
	m(ac, "getAccessibleDescription", "()Ljava/lang/String;", "jc_acc_ctx_getDescription", "i64")
	m(ac, "setAccessibleDescription", "(Ljava/lang/String;)V", "jc_acc_ctx_setDescription", "void", "i64")
	md(ac, "getAccessibleRole", "()Ljavax/accessibility/AccessibleRole;", "jc_acc_ctx_getRole_base", "jc_acc_ctx_dispatch_getRole", "i64")
	md(ac, "getAccessibleStateSet", "()Ljavax/accessibility/AccessibleStateSet;", "jc_acc_ctx_getStateSet_base", "jc_acc_ctx_dispatch_getStateSet", "i64")
	md(ac, "getAccessibleIndexInParent", "()I", "jc_acc_ctx_getIndexInParent_base", "jc_acc_ctx_dispatch_getIndexInParent", "i32")
	m(ac, "getAccessibleParent", "()Ljavax/accessibility/Accessible;", "jc_acc_ctx_getParent", "i64")
	m(ac, "setAccessibleParent", "(Ljavax/accessibility/Accessible;)V", "jc_acc_ctx_setParent", "void", "i64")
	md(ac, "getAccessibleChildrenCount", "()I", "jc_acc_ctx_getChildrenCount_base", "jc_acc_ctx_dispatch_getChildrenCount", "i32")
	md(ac, "getAccessibleChild", "(I)Ljavax/accessibility/Accessible;", "jc_acc_ctx_getChild_base", "jc_acc_ctx_dispatch_getChild", "i64", "i32")
	md(ac, "getLocale", "()Ljava/util/Locale;", "jc_acc_ctx_getLocale_base", "jc_acc_ctx_dispatch_getLocale", "i64")
	m(ac, "addPropertyChangeListener", "(Ljava/beans/PropertyChangeListener;)V", "jc_acc_ctx_addListener", "void", "i64")
	m(ac, "removePropertyChangeListener", "(Ljava/beans/PropertyChangeListener;)V", "jc_acc_ctx_removeListener", "void", "i64")
	m(ac, "getAccessibleAction", "()Ljavax/accessibility/AccessibleAction;", "jc_acc_ctx_getAction", "i64")
	m(ac, "getAccessibleComponent", "()Ljavax/accessibility/AccessibleComponent;", "jc_acc_ctx_getComponent", "i64")
	m(ac, "getAccessibleSelection", "()Ljavax/accessibility/AccessibleSelection;", "jc_acc_ctx_getSelection", "i64")
	m(ac, "getAccessibleText", "()Ljavax/accessibility/AccessibleText;", "jc_acc_ctx_getText", "i64")
	m(ac, "getAccessibleEditableText", "()Ljavax/accessibility/AccessibleEditableText;", "jc_acc_ctx_getEditableText", "i64")
	m(ac, "getAccessibleValue", "()Ljavax/accessibility/AccessibleValue;", "jc_acc_ctx_getValue", "i64")
	m(ac, "getAccessibleIcon", "()[Ljavax/accessibility/AccessibleIcon;", "jc_acc_ctx_getIcon", "i64")
	m(ac, "getAccessibleRelationSet", "()Ljavax/accessibility/AccessibleRelationSet;", "jc_acc_ctx_getRelationSet", "i64")
	m(ac, "getAccessibleTable", "()Ljavax/accessibility/AccessibleTable;", "jc_acc_ctx_getTable", "i64")
	m(ac, "firePropertyChange", "(Ljava/lang/String;Ljava/lang/Object;Ljava/lang/Object;)V", "jc_acc_ctx_firePropertyChange", "void", "i64", "i64", "i64")

	ah := "javax/accessibility/AccessibleHyperlink"
	md(ah, "<init>", "()V", "jc_acc_hyperlink_init", "jc_acc_hyperlink_dispatch_init", "void")
	md(ah, "isValid", "()Z", "jc_acc_hyperlink_isValid_base", "jc_acc_hyperlink_dispatch_isValid", "i32")
	md(ah, "getAccessibleActionCount", "()I", "jc_acc_hyperlink_count_base", "jc_acc_hyperlink_dispatch_count", "i32")
	md(ah, "doAccessibleAction", "(I)Z", "jc_acc_hyperlink_do_base", "jc_acc_hyperlink_dispatch_do", "i32", "i32")
	md(ah, "getAccessibleActionDescription", "(I)Ljava/lang/String;", "jc_acc_hyperlink_desc_base", "jc_acc_hyperlink_dispatch_desc", "i64", "i32")
	md(ah, "getAccessibleActionObject", "(I)Ljava/lang/Object;", "jc_acc_hyperlink_obj_base", "jc_acc_hyperlink_dispatch_obj", "i64", "i32")
	md(ah, "getAccessibleActionAnchor", "(I)Ljava/lang/Object;", "jc_acc_hyperlink_anchor_base", "jc_acc_hyperlink_dispatch_anchor", "i64", "i32")
	md(ah, "getStartIndex", "()I", "jc_acc_hyperlink_start_base", "jc_acc_hyperlink_dispatch_start", "i32")
	md(ah, "getEndIndex", "()I", "jc_acc_hyperlink_end_base", "jc_acc_hyperlink_dispatch_end", "i32")
	seq := "javax/accessibility/AccessibleTextSequence"
	m(seq, "<init>", "(IILjava/lang/String;)V", "jc_acc_textseq_init", "void", "i32", "i32", "i64")
	aseq := "javax/accessibility/AccessibleAttributeSequence"
	m(aseq, "<init>", "(IILjavax/swing/text/AttributeSet;)V", "jc_acc_attrseq_init", "void", "i32", "i32", "i64")
	ap := "javax/accessibility/AccessibilityProvider"
	m(ap, "<init>", "()V", "jc_noop", "void")

	registerStaticFields()
}

func registerStaticFields() {
	// BeanInfo icon constants and Introspector modes.
	for i, n := range []string{"ICON_COLOR_16x16", "ICON_COLOR_32x32", "ICON_MONO_16x16", "ICON_MONO_32x32"} {
		staticKinds["java/beans/BeanInfo."+n] = fmt.Sprintf("lit_%d", i+1)
	}
	staticKinds["java/beans/Introspector.USE_ALL_BEANINFO"] = "lit_1"
	staticKinds["java/beans/Introspector.IGNORE_IMMEDIATE_BEANINFO"] = "lit_2"
	staticKinds["java/beans/Introspector.IGNORE_ALL_BEANINFO"] = "lit_3"
	staticKinds["java/beans/DesignMode.PROPERTYNAME"] = "acc_str_0"

	// AccessibleContext property constants.
	contextConsts := []string{
		"ACCESSIBLE_NAME_PROPERTY", "ACCESSIBLE_DESCRIPTION_PROPERTY", "ACCESSIBLE_STATE_PROPERTY",
		"ACCESSIBLE_VALUE_PROPERTY", "ACCESSIBLE_SELECTION_PROPERTY", "ACCESSIBLE_CARET_PROPERTY",
		"ACCESSIBLE_VISIBLE_DATA_PROPERTY", "ACCESSIBLE_CHILD_PROPERTY",
		"ACCESSIBLE_ACTIVE_DESCENDANT_PROPERTY", "ACCESSIBLE_TABLE_CAPTION_CHANGED",
		"ACCESSIBLE_TABLE_SUMMARY_CHANGED", "ACCESSIBLE_TABLE_MODEL_CHANGED",
		"ACCESSIBLE_TABLE_ROW_HEADER_CHANGED", "ACCESSIBLE_TABLE_ROW_DESCRIPTION_CHANGED",
		"ACCESSIBLE_TABLE_COLUMN_HEADER_CHANGED", "ACCESSIBLE_TABLE_COLUMN_DESCRIPTION_CHANGED",
		"ACCESSIBLE_ACTION_PROPERTY", "ACCESSIBLE_HYPERTEXT_OFFSET", "ACCESSIBLE_TEXT_PROPERTY",
		"ACCESSIBLE_INVALIDATE_CHILDREN", "ACCESSIBLE_TEXT_ATTRIBUTES_CHANGED",
		"ACCESSIBLE_COMPONENT_BOUNDS_CHANGED",
	}
	for i, n := range contextConsts {
		staticKinds["javax/accessibility/AccessibleContext."+n] = fmt.Sprintf("acc_ctxstr_%d", i)
	}
	actionConsts := []string{"TOGGLE_EXPAND", "INCREMENT", "DECREMENT", "CLICK", "TOGGLE_POPUP"}
	for i, n := range actionConsts {
		staticKinds["javax/accessibility/AccessibleAction."+n] = fmt.Sprintf("acc_actstr_%d", i)
	}
	for n, v := range map[string]int{"CHARACTER": 1, "WORD": 2, "SENTENCE": 3} {
		staticKinds["javax/accessibility/AccessibleText."+n] = fmt.Sprintf("lit_%d", v)
	}
	for n, v := range map[string]int{"LINE": 4, "ATTRIBUTE_RUN": 5} {
		staticKinds["javax/accessibility/AccessibleExtendedText."+n] = fmt.Sprintf("lit_%d", v)
	}
	for n, v := range map[string]int{"INSERT": 1, "UPDATE": 0, "DELETE": -1} {
		staticKinds["javax/accessibility/AccessibleTableModelChange."+n] = fmt.Sprintf("lit_%d", v)
	}
	// AccessibleBundle keys for relations (String constants).
	relNames := []string{
		"LABEL_FOR", "LABELED_BY", "MEMBER_OF", "CONTROLLER_FOR", "CONTROLLED_BY",
		"FLOWS_TO", "FLOWS_FROM", "SUBWINDOW_OF", "PARENT_WINDOW_OF", "EMBEDS",
		"EMBEDDED_BY", "CHILD_NODE_OF", "LABEL_FOR_PROPERTY", "LABELED_BY_PROPERTY",
		"MEMBER_OF_PROPERTY", "CONTROLLER_FOR_PROPERTY", "CONTROLLED_BY_PROPERTY",
		"FLOWS_TO_PROPERTY", "FLOWS_FROM_PROPERTY", "SUBWINDOW_OF_PROPERTY",
		"PARENT_WINDOW_OF_PROPERTY", "EMBEDS_PROPERTY", "EMBEDDED_BY_PROPERTY",
		"CHILD_NODE_OF_PROPERTY",
	}
	for i, n := range relNames {
		staticKinds["javax/accessibility/AccessibleRelation."+n] = fmt.Sprintf("acc_relstr_%d", i)
	}
	roleNames := []string{
		"ALERT", "COLUMN_HEADER", "CANVAS", "COMBO_BOX", "DESKTOP_ICON", "HTML_CONTAINER",
		"INTERNAL_FRAME", "DESKTOP_PANE", "OPTION_PANE", "WINDOW", "FRAME", "DIALOG",
		"COLOR_CHOOSER", "DIRECTORY_PANE", "FILE_CHOOSER", "FILLER", "HYPERLINK", "ICON",
		"LABEL", "ROOT_PANE", "GLASS_PANE", "LAYERED_PANE", "LIST", "LIST_ITEM", "MENU_BAR",
		"POPUP_MENU", "MENU", "MENU_ITEM", "SEPARATOR", "PAGE_TAB_LIST", "PAGE_TAB", "PANEL",
		"PROGRESS_BAR", "PASSWORD_TEXT", "PUSH_BUTTON", "TOGGLE_BUTTON", "CHECK_BOX",
		"RADIO_BUTTON", "ROW_HEADER", "SCROLL_PANE", "SCROLL_BAR", "VIEWPORT", "SLIDER",
		"SPLIT_PANE", "TABLE", "TEXT", "TREE", "TOOL_BAR", "TOOL_TIP", "AWT_COMPONENT",
		"SWING_COMPONENT", "UNKNOWN", "STATUS_BAR", "DATE_EDITOR", "SPIN_BOX",
		"FONT_CHOOSER", "GROUP_BOX", "HEADER", "FOOTER", "PARAGRAPH", "RULER", "EDITBAR",
		"PROGRESS_MONITOR",
	}
	for i, n := range roleNames {
		staticKinds["javax/accessibility/AccessibleRole."+n] = fmt.Sprintf("acc_role_%d", i)
	}
	stateNames := []string{
		"ACTIVE", "PRESSED", "ARMED", "BUSY", "CHECKED", "EDITABLE", "EXPANDABLE",
		"COLLAPSED", "EXPANDED", "ENABLED", "FOCUSABLE", "FOCUSED", "ICONIFIED", "MODAL",
		"OPAQUE", "RESIZABLE", "MULTISELECTABLE", "SELECTABLE", "SELECTED", "SHOWING",
		"VISIBLE", "VERTICAL", "HORIZONTAL", "SINGLE_LINE", "MULTI_LINE", "TRANSIENT",
		"MANAGES_DESCENDANTS", "INDETERMINATE", "TRUNCATED",
	}
	for i, n := range stateNames {
		staticKinds["javax/accessibility/AccessibleState."+n] = fmt.Sprintf("acc_state_%d", i)
	}
	addExtraRuntimeDecl("jc_acc_role_of", "i64", "i32")
	addExtraRuntimeDecl("jc_acc_state_of", "i64", "i32")
	addExtraRuntimeDecl("jc_acc_relstr", "i64", "i32")
	addExtraRuntimeDecl("jc_acc_ctxstr", "i64", "i32")
	addExtraRuntimeDecl("jc_acc_actstr", "i64", "i32")
}
