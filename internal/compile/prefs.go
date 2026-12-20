package compile

// java.util.prefs: runtime-backed preference trees, event classes and listeners.
// The implementation lives in runtime/jc_prefs.c.

var prefsReq = []string{
	"java/util/prefs/Preferences", "java/util/prefs/AbstractPreferences",
	"java/util/prefs/PreferenceChangeEvent", "java/util/prefs/NodeChangeEvent",
	"java/util/prefs/PreferenceChangeListener", "java/util/prefs/NodeChangeListener",
	"java/util/prefs/BackingStoreException", "java/util/prefs/InvalidPreferencesFormatException",
	"java/util/EventObject", "java/util/EventListener",
	"java/lang/Object", "java/lang/String", "java/lang/Class",
	"java/lang/Throwable", "java/lang/IllegalArgumentException", "java/lang/IllegalStateException",
	"java/lang/NullPointerException", "java/lang/UnsupportedOperationException",
	"java/io/InputStream", "java/io/OutputStream",
	"[Ljava/lang/String;", "[B",
}

func init() {
	for name, def := range map[string]builtinDef{
		"java/util/prefs/Preferences": {
			Name: "java/util/prefs/Preferences", Super: "java/lang/Object", Size: 16,
		},
		"java/util/prefs/AbstractPreferences": {
			Name: "java/util/prefs/AbstractPreferences", Super: "java/util/prefs/Preferences", Size: 16,
		},
		"java/util/prefs/PreferenceChangeEvent": {
			Name: "java/util/prefs/PreferenceChangeEvent", Super: "java/util/EventObject", Size: 32,
			Fields: map[string]int{
				"keyLjava/lang/String;":      16,
				"newValueLjava/lang/String;": 24,
			},
		},
		"java/util/prefs/NodeChangeEvent": {
			Name: "java/util/prefs/NodeChangeEvent", Super: "java/util/EventObject", Size: 24,
			Fields: map[string]int{"childLjava/util/prefs/Preferences;": 16},
		},
		"java/util/prefs/PreferenceChangeListener": {
			Name: "java/util/prefs/PreferenceChangeListener", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"preferenceChange", "(Ljava/util/prefs/PreferenceChangeEvent;)V"}},
		},
		"java/util/prefs/NodeChangeListener": {
			Name: "java/util/prefs/NodeChangeListener", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{
				{"childAdded", "(Ljava/util/prefs/NodeChangeEvent;)V"},
				{"childRemoved", "(Ljava/util/prefs/NodeChangeEvent;)V"},
			},
		},
		"java/util/prefs/PreferencesFactory": {
			Name: "java/util/prefs/PreferencesFactory", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{
				{"userRoot", "()Ljava/util/prefs/Preferences;"},
				{"systemRoot", "()Ljava/util/prefs/Preferences;"},
			},
		},
		"java/util/prefs/BackingStoreException": {
			Name: "java/util/prefs/BackingStoreException", Super: "java/lang/Exception", Size: 24,
		},
		"java/util/prefs/InvalidPreferencesFormatException": {
			Name: "java/util/prefs/InvalidPreferencesFormatException", Super: "java/lang/Exception", Size: 24,
		},
	} {
		builtinDefs[name] = def
	}
	builtinIfaces["java/util/prefs/PreferenceChangeListener"] = []string{"java/util/EventListener"}
	builtinIfaces["java/util/prefs/NodeChangeListener"] = []string{"java/util/EventListener"}
	builtinIfaces["java/util/prefs/BackingStoreException"] = []string{"java/io/Serializable"}
	builtinIfaces["java/util/prefs/InvalidPreferencesFormatException"] = []string{"java/io/Serializable"}

	for _, owner := range []string{"java/util/prefs/Preferences", "java/util/prefs/AbstractPreferences"} {
		for _, name := range []string{"MAX_KEY_LENGTH", "MAX_NAME_LENGTH", "MAX_VALUE_LENGTH"} {
			v := "80"
			if name == "MAX_VALUE_LENGTH" {
				v = "8192"
			}
			staticKinds[owner+"."+name] = "lit_" + v
		}
	}

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if len(in.Requires) == 0 {
			in.Requires = prefsReq
		}
		registerRuntimeDecl(in)
		intrinsics[intKey(owner, name, desc)] = in
	}
	pstat := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params})
	}
	pinst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true})
	}

	pref := "java/util/prefs/Preferences"
	abs := "java/util/prefs/AbstractPreferences"
	for _, owner := range []string{pref, abs} {
		pinst(owner, "<init>", "()V", "jc_prefs_noop", "void")
		pstat(owner, "userRoot", "()Ljava/util/prefs/Preferences;", "jc_prefs_userRoot", "i64")
		pstat(owner, "systemRoot", "()Ljava/util/prefs/Preferences;", "jc_prefs_systemRoot", "i64")
		add(owner, "userNodeForPackage", "(Ljava/lang/Class;)Ljava/util/prefs/Preferences;",
			&Intrinsic{Sym: "jc_prefs_nodeForPackage", Ret: "i64", Params: []string{"i64"}, Extra: []string{"i32 0"}})
		add(owner, "systemNodeForPackage", "(Ljava/lang/Class;)Ljava/util/prefs/Preferences;",
			&Intrinsic{Sym: "jc_prefs_nodeForPackage", Ret: "i64", Params: []string{"i64"}, Extra: []string{"i32 1"}})
		pstat(owner, "importPreferences", "(Ljava/io/InputStream;)V", "jc_prefs_import", "void", "i64")

		pinst(owner, "node", "(Ljava/lang/String;)Ljava/util/prefs/Preferences;", "jc_prefs_node", "i64", "i64")
		pinst(owner, "nodeExists", "(Ljava/lang/String;)Z", "jc_prefs_nodeExists", "i32", "i64")
		pinst(owner, "removeNode", "()V", "jc_prefs_removeNode", "void")
		pinst(owner, "name", "()Ljava/lang/String;", "jc_prefs_name", "i64")
		pinst(owner, "absolutePath", "()Ljava/lang/String;", "jc_prefs_absolutePath", "i64")
		pinst(owner, "parent", "()Ljava/util/prefs/Preferences;", "jc_prefs_parent", "i64")
		pinst(owner, "childrenNames", "()[Ljava/lang/String;", "jc_prefs_childrenNames", "i64")
		pinst(owner, "keys", "()[Ljava/lang/String;", "jc_prefs_keys", "i64")
		pinst(owner, "get", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", "jc_prefs_get", "i64", "i64", "i64")
		pinst(owner, "put", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_prefs_put", "void", "i64", "i64")
		pinst(owner, "remove", "(Ljava/lang/String;)V", "jc_prefs_remove", "void", "i64")
		pinst(owner, "clear", "()V", "jc_prefs_clear", "void")
		pinst(owner, "flush", "()V", "jc_prefs_flush", "void")
		pinst(owner, "sync", "()V", "jc_prefs_sync", "void")
		pinst(owner, "toString", "()Ljava/lang/String;", "jc_prefs_toString", "i64")
		pinst(owner, "isUserNode", "()Z", "jc_prefs_isUserNode", "i32")
		pinst(owner, "addPreferenceChangeListener", "(Ljava/util/prefs/PreferenceChangeListener;)V", "jc_prefs_addPreferenceChangeListener", "void", "i64")
		pinst(owner, "removePreferenceChangeListener", "(Ljava/util/prefs/PreferenceChangeListener;)V", "jc_prefs_removePreferenceChangeListener", "void", "i64")
		pinst(owner, "addNodeChangeListener", "(Ljava/util/prefs/NodeChangeListener;)V", "jc_prefs_addNodeChangeListener", "void", "i64")
		pinst(owner, "removeNodeChangeListener", "(Ljava/util/prefs/NodeChangeListener;)V", "jc_prefs_removeNodeChangeListener", "void", "i64")
		pinst(owner, "getBoolean", "(Ljava/lang/String;Z)Z", "jc_prefs_getBoolean", "i32", "i64", "i32")
		pinst(owner, "getInt", "(Ljava/lang/String;I)I", "jc_prefs_getInt", "i32", "i64", "i32")
		pinst(owner, "getLong", "(Ljava/lang/String;J)J", "jc_prefs_getLong", "i64", "i64", "i64")
		pinst(owner, "getFloat", "(Ljava/lang/String;F)F", "jc_prefs_getFloat", "i64", "i64", "i64")
		pinst(owner, "getDouble", "(Ljava/lang/String;D)D", "jc_prefs_getDouble", "i64", "i64", "i64")
		pinst(owner, "getByteArray", "(Ljava/lang/String;[B)[B", "jc_prefs_getByteArray", "i64", "i64", "i64")
		pinst(owner, "putBoolean", "(Ljava/lang/String;Z)V", "jc_prefs_putBoolean", "void", "i64", "i32")
		pinst(owner, "putInt", "(Ljava/lang/String;I)V", "jc_prefs_putInt", "void", "i64", "i32")
		pinst(owner, "putLong", "(Ljava/lang/String;J)V", "jc_prefs_putLong", "void", "i64", "i64")
		pinst(owner, "putFloat", "(Ljava/lang/String;F)V", "jc_prefs_putFloat", "void", "i64", "i64")
		pinst(owner, "putDouble", "(Ljava/lang/String;D)V", "jc_prefs_putDouble", "void", "i64", "i64")
		pinst(owner, "putByteArray", "(Ljava/lang/String;[B)V", "jc_prefs_putByteArray", "void", "i64", "i64")
		pinst(owner, "exportNode", "(Ljava/io/OutputStream;)V", "jc_prefs_exportNode", "void", "i64")
		pinst(owner, "exportSubtree", "(Ljava/io/OutputStream;)V", "jc_prefs_exportSubtree", "void", "i64")
	}

	// AbstractPreferences(Preferences parent, String name)
	pinst(abs, "<init>", "(Ljava/util/prefs/Preferences;Ljava/lang/String;)V", "jc_prefs_noop3", "void", "i64", "i64")

	pce := "java/util/prefs/PreferenceChangeEvent"
	pinst(pce, "<init>", "(Ljava/util/prefs/Preferences;Ljava/lang/String;Ljava/lang/String;)V",
		"jc_prefs_pce_init", "void", "i64", "i64", "i64")
	pinst(pce, "getNode", "()Ljava/util/prefs/Preferences;", "jc_prefs_pce_getNode", "i64")
	pinst(pce, "getKey", "()Ljava/lang/String;", "jc_prefs_pce_getKey", "i64")
	pinst(pce, "getNewValue", "()Ljava/lang/String;", "jc_prefs_pce_getNewValue", "i64")

	nce := "java/util/prefs/NodeChangeEvent"
	pinst(nce, "<init>", "(Ljava/util/prefs/Preferences;Ljava/util/prefs/Preferences;)V",
		"jc_prefs_nce_init", "void", "i64", "i64")
	pinst(nce, "getParent", "()Ljava/util/prefs/Preferences;", "jc_prefs_nce_getParent", "i64")
	pinst(nce, "getChild", "()Ljava/util/prefs/Preferences;", "jc_prefs_nce_getChild", "i64")
}
