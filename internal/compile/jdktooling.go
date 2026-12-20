package compile

import (
	"fmt"
	"strconv"
	"strings"
)

// Shared helpers and generated enum/string surfaces for the remaining JDK
// tooling modules: jdk.internal.jvmstat, jdk.internal.vm.ci, jdk.internal.le,
// jdk.jconsole and jdk.hotspot.agent. Native implementations live in
// runtime/jc_jdktools.c.

const (
	toolEnumInputFlag = iota
	toolEnumOutputFlag
	toolEnumControlFlag
	toolEnumLocalFlag
	toolEnumControlChar
	toolEnumTerminalSignal
	toolEnumMouseTracking
	toolEnumLineReaderOption
	toolEnumRegionType
	toolEnumSuggestionType
	toolEnumInfoCmpCapability
	toolEnumJavaKind
	toolEnumDeoptAction
	toolEnumDeoptReason
	toolEnumTriState
	toolEnumConnectionState
	toolEnumParseContext
)

var jdkToolStringKinds = func() map[string]string {
	m := make(map[string]string, len(jdkToolStringsData))
	for i, e := range jdkToolStringsData {
		m[e.Key] = "tm_str_" + strconv.Itoa(i)
	}
	return m
}()

func toolStrKind(key string) string {
	if k, ok := jdkToolStringKinds[key]; ok {
		return k
	}
	panic("missing tool string constant: " + key)
}

func toolEnumKind(group int, name string) string {
	for i, n := range jdkToolEnums[group].Names {
		if n == name {
			return fmt.Sprintf("tm_enum_%d_%d", group, i)
		}
	}
	panic("missing tool enum constant")
}

func addToolIntrinsics(owner string, methods map[string][3]string) {
	// placeholder to keep helper signatures close to module init functions
	_ = owner
	_ = methods
}

func init() {
	for gi, e := range jdkToolEnums {
		owner := e.ClassName
		arrayOwner := "[L" + owner + ";"
		methods := [][2]string{
			{"values", "()" + arrayOwner},
			{"valueOf", "(Ljava/lang/String;)" + "L" + owner + ";"},
			{"name", "()Ljava/lang/String;"},
			{"toString", "()Ljava/lang/String;"},
			{"ordinal", "()I"},
			{"compareTo", "(Ljava/lang/Enum;)I"},
		}
		builtinDefs[owner] = builtinDef{
			Name: owner, Super: "java/lang/Enum", Size: 24,
			Methods: methods,
		}
		req := []string{owner, arrayOwner, "java/lang/String", "java/lang/Enum",
			"java/lang/IllegalArgumentException", "java/lang/Class"}
		add := func(owner, name, desc string, in *Intrinsic) {
			if in.Instance && len(in.Params) > 0 {
				in.Recv = true
			}
			if len(in.Requires) == 0 {
				in.Requires = req
			}
			registerRuntimeDecl(in)
			intrinsics[intKey(owner, name, desc)] = in
		}
		for i, n := range e.Names {
			staticKinds[owner+"."+n] = fmt.Sprintf("tm_enum_%d_%d", gi, i)
		}
		g := strconv.Itoa(gi)
		add(owner, "values", "()"+arrayOwner,
			&Intrinsic{Sym: "jc_tools_enum_values", Ret: "i64", Params: []string{"i32"}, Extra: []string{"i32 " + g}})
		add(owner, "valueOf", "(Ljava/lang/String;)L"+owner+";",
			&Intrinsic{Sym: "jc_tools_enum_valueOf", Ret: "i64", Params: []string{"i64"}, Extra: []string{"i32 " + g}})
		add(owner, "name", "()Ljava/lang/String;",
			&Intrinsic{Sym: "jc_enum_name", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(owner, "toString", "()Ljava/lang/String;",
			&Intrinsic{Sym: "jc_enum_name", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(owner, "ordinal", "()I",
			&Intrinsic{Sym: "jc_enum_ordinal", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(owner, "compareTo", "(Ljava/lang/Enum;)I",
			&Intrinsic{Sym: "jc_enum_compareTo", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	}
	for i, e := range jdkToolStringsData {
		staticKinds[e.Key] = "tm_str_" + strconv.Itoa(i)
	}
	addExtraRuntimeDecl("jc_tools_enum_const", "i64", "i32", "i32")
	addExtraRuntimeDecl("jc_tools_enum_values", "i64", "i32")
	addExtraRuntimeDecl("jc_tools_enum_valueOf", "i64", "i64", "i32")
	addExtraRuntimeDecl("jc_tools_const_string", "i64", "i32")
	addExtraRuntimeDecl("jc_tools_const_obj", "i64", "i32")
}

// helper to append methods to a builtin definition without clobbering enum defs
func addBuiltinMethods(owner string, methods ...[2]string) {
	d := builtinDefs[owner]
	d.Methods = append(d.Methods, methods...)
	builtinDefs[owner] = d
}

func toolClassForGroup(group int) string { return jdkToolEnums[group].ClassName }

func toolStringConstant(owner, field string) string {
	return toolStrKind(owner + "." + field)
}

func toolEnumField(owner, field string) string {
	for gi, e := range jdkToolEnums {
		if e.ClassName == owner {
			return toolEnumKind(gi, field)
		}
	}
	panic("unknown tool enum " + owner)
}

func strconvIt(i int) string { return strconv.Itoa(i) }

func trimToolPath(s string) string { return strings.TrimSpace(s) }
