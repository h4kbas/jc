package compile

// jdk.jconsole (com.sun.tools.jconsole) plugin and context API.

var jconsoleReq = []string{
	"java/lang/Object", "java/lang/String", "java/lang/Class", "java/lang/Throwable",
	"java/lang/Exception", "java/lang/IllegalArgumentException", "java/lang/NullPointerException",
	"java/util/Map", "java/util/HashMap", "java/util/List", "java/util/ArrayList",
	"java/beans/PropertyChangeListener", "javax/management/MBeanServerConnection",
	"javax/swing/JPanel", "javax/swing/SwingWorker",
	"com/sun/tools/jconsole/JConsoleContext",
	"com/sun/tools/jconsole/JConsoleContext$ConnectionState",
	"com/sun/tools/jconsole/JConsolePlugin",
}

func init() {
	builtinDefs["com/sun/tools/jconsole/JConsoleContext"] = builtinDef{
		Name: "com/sun/tools/jconsole/JConsoleContext", Super: "java/lang/Object", IsIface: true, Size: 8,
		Methods: [][2]string{
			{"getMBeanServerConnection", "()Ljavax/management/MBeanServerConnection;"},
			{"getConnectionState", "()Lcom/sun/tools/jconsole/JConsoleContext$ConnectionState;"},
			{"addPropertyChangeListener", "(Ljava/beans/PropertyChangeListener;)V"},
			{"removePropertyChangeListener", "(Ljava/beans/PropertyChangeListener;)V"},
		},
	}
	builtinDefs["com/sun/tools/jconsole/JConsolePlugin"] = builtinDef{
		Name: "com/sun/tools/jconsole/JConsolePlugin", Super: "java/lang/Object", Size: 32,
		Methods: [][2]string{
			{"<init>", "()V"},
			{"setContext", "(Lcom/sun/tools/jconsole/JConsoleContext;)V"},
			{"getContext", "()Lcom/sun/tools/jconsole/JConsoleContext;"},
			{"getTabs", "()Ljava/util/Map;"},
			{"newSwingWorker", "()Ljavax/swing/SwingWorker;"},
			{"dispose", "()V"},
			{"addContextPropertyChangeListener", "(Ljava/beans/PropertyChangeListener;)V"},
			{"removeContextPropertyChangeListener", "(Ljava/beans/PropertyChangeListener;)V"},
		},
	}

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if len(in.Requires) == 0 {
			in.Requires = jconsoleReq
		}
		registerRuntimeDecl(in)
		intrinsics[intKey(owner, name, desc)] = in
	}
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: append([]string{"i64"}, params...), Instance: true})
	}
	plug := "com/sun/tools/jconsole/JConsolePlugin"
	inst(plug, "<init>", "()V", "jc_jcon_plugin_init", "void")
	inst(plug, "setContext", "(Lcom/sun/tools/jconsole/JConsoleContext;)V", "jc_jcon_plugin_setContext", "void", "i64")
	inst(plug, "getContext", "()Lcom/sun/tools/jconsole/JConsoleContext;", "jc_jcon_plugin_getContext", "i64")
	inst(plug, "dispose", "()V", "jc_jcon_plugin_dispose", "void")
	inst(plug, "addContextPropertyChangeListener", "(Ljava/beans/PropertyChangeListener;)V", "jc_jcon_plugin_addListener", "void", "i64")
	inst(plug, "removeContextPropertyChangeListener", "(Ljava/beans/PropertyChangeListener;)V", "jc_jcon_plugin_removeListener", "void", "i64")
}
