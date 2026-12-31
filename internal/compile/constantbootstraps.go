package compile

import (
	"fmt"
	"math"
	"strconv"
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
	"github.com/h4kbas/jc/internal/llvm"
)

// constantBootstrapSite is one invokedynamic or dynamic-constant call site
// whose bootstrap method belongs to java.lang.invoke.ConstantBootstraps.
type constantBootstrapSite struct {
	Tag      uint8 // TagDynamic or TagInvokeDynamic
	Name     string
	Desc     string
	Type     classfile.Type
	BsmName  string
	BsmArgs  []uint16
	Indirect bool
}

// constantBootstrapPlan is the compile-time resolution of a ConstantBootstraps
// call site.
type constantBootstrapPlan struct {
	Site *constantBootstrapSite
	Kind string
	// primitiveClass
	PrimClass string
	// enumConstant / getStaticFinal
	Owner      string
	Name       string
	Desc       string
	StaticKind string
	// VarHandle constants: ClassA is the declaring/array class and ClassB
	// is the field type class for fieldVarHandle.
	ClassA string
	ClassB string
	// explicitCast / invoke static arguments
	Args       []uint16
	HandleKind uint8
	HandleOwn  string
	HandleName string
	HandleDesc string
}

func parseConstantBootstrapSite(cf *classfile.Class, idx uint16) (*constantBootstrapSite, error) {
	tag := cf.Pool.Tag(idx)
	if tag != classfile.TagDynamic && tag != classfile.TagInvokeDynamic {
		return nil, fmt.Errorf("constant #%d: not a dynamic constant or invokedynamic", idx)
	}
	bsmIdx, name, desc := cf.Pool.InvokeDynamic(idx)
	bsm := cf.Bootstrap(bsmIdx)
	if bsm == nil {
		return nil, fmt.Errorf("dynamic call site %s%s: bootstrap method #%d is missing", name, desc, bsmIdx)
	}
	_, owner, bsmName, _ := cf.Pool.MethodHandle(bsm.MethodHandle)
	if owner != "java/lang/invoke/ConstantBootstraps" {
		return nil, fmt.Errorf("unsupported bootstrap %s.%s", owner, bsmName)
	}
	site := &constantBootstrapSite{
		Tag: tag, Name: name, Desc: desc, BsmName: bsmName,
		BsmArgs: append([]uint16(nil), bsm.Args...), Indirect: tag == classfile.TagInvokeDynamic,
	}
	if tag == classfile.TagDynamic {
		t, err := classfile.ParseFieldType(desc)
		if err != nil {
			return nil, fmt.Errorf("dynamic constant %s: %w", name, err)
		}
		site.Type = t
	} else {
		sig, err := classfile.ParseMethodSig(desc)
		if err != nil {
			return nil, fmt.Errorf("invokedynamic %s: %w", name, err)
		}
		site.Type = sig.Return
	}
	return site, nil
}

func fieldDescOfType(t classfile.Type) string {
	switch t.Kind {
	case classfile.Boolean:
		return "Z"
	case classfile.Byte:
		return "B"
	case classfile.Char:
		return "C"
	case classfile.Short:
		return "S"
	case classfile.Int:
		return "I"
	case classfile.Long:
		return "J"
	case classfile.Float:
		return "F"
	case classfile.Double:
		return "D"
	case classfile.Void:
		return "V"
	case classfile.Array:
		return t.Name
	case classfile.Object:
		return "L" + t.Name + ";"
	}
	return ""
}

func primitiveClassFromName(name string) (string, bool) {
	switch name {
	case "Z", "boolean":
		return "boolean", true
	case "B", "byte":
		return "byte", true
	case "C", "char":
		return "char", true
	case "S", "short":
		return "short", true
	case "I", "int":
		return "int", true
	case "J", "long":
		return "long", true
	case "F", "float":
		return "float", true
	case "D", "double":
		return "double", true
	case "V", "void":
		return "void", true
	}
	return "", false
}

func (w *World) findStaticFinalField(owner, name, desc string) (string, error) {
	ci := w.mustClass(owner)
	if ci == nil {
		return "", fmt.Errorf("unknown class %s", owner)
	}
	for c := ci; c != nil; c = c.Sup {
		if c.CF == nil {
			continue
		}
		for _, f := range c.CF.Fields {
			if f.Name != name || f.Descriptor != desc {
				continue
			}
			if f.AccessFlags&classfile.AccStatic == 0 || f.AccessFlags&classfile.AccFinal == 0 {
				return "", fmt.Errorf("field %s.%s:%s is not static final", c.Name, name, desc)
			}
			return c.Name, nil
		}
	}
	return "", fmt.Errorf("no static final field %s.%s:%s", owner, name, desc)
}

// bootstrapClassConstName maps a CONSTANT_Class name from a bootstrap argument
// to the compiler's class-table key (primitive Class constants use one-letter
// descriptors such as "I").
func bootstrapClassConstName(name string) string {
	switch name {
	case "Z":
		return "boolean"
	case "B":
		return "byte"
	case "C":
		return "char"
	case "S":
		return "short"
	case "I":
		return "int"
	case "J":
		return "long"
	case "F":
		return "float"
	case "D":
		return "double"
	case "V":
		return "void"
	}
	return name
}

// planConstantBootstrap validates a ConstantBootstraps site and resolves the
// class/field references it needs.
func (w *World) planConstantBootstrap(cf *classfile.Class, idx uint16) (*constantBootstrapPlan, error) {
	site, err := parseConstantBootstrapSite(cf, idx)
	if err != nil {
		return nil, err
	}
	plan := &constantBootstrapPlan{Site: site, Kind: site.BsmName, Args: site.BsmArgs}
	label := site.Name
	if site.Indirect {
		label += "(" + site.Desc + ")"
	}
	switch site.BsmName {
	case "nullConstant":
		if len(site.BsmArgs) != 0 {
			return nil, fmt.Errorf("ConstantBootstraps.%s %s: wrong number of bootstrap arguments", site.BsmName, label)
		}
		if site.Type.Kind != classfile.Object && site.Type.Kind != classfile.Array {
			return nil, fmt.Errorf("ConstantBootstraps.%s %s: %s is not a reference type", site.BsmName, label, site.Type)
		}
	case "primitiveClass":
		if len(site.BsmArgs) != 0 {
			return nil, fmt.Errorf("ConstantBootstraps.%s %s: wrong number of bootstrap arguments", site.BsmName, label)
		}
		if site.Type.Kind != classfile.Object || site.Type.Name != "java/lang/Class" {
			return nil, fmt.Errorf("ConstantBootstraps.%s %s: type must be java.lang.Class", site.BsmName, label)
		}
		prim, ok := primitiveClassFromName(site.Name)
		if !ok {
			return nil, fmt.Errorf("ConstantBootstraps.%s %s: not a primitive type name", site.BsmName, label)
		}
		plan.PrimClass = prim
	case "enumConstant":
		if len(site.BsmArgs) != 0 {
			return nil, fmt.Errorf("ConstantBootstraps.%s %s: wrong number of bootstrap arguments", site.BsmName, label)
		}
		if site.Type.Kind != classfile.Object {
			return nil, fmt.Errorf("ConstantBootstraps.%s %s: enum type required", site.BsmName, label)
		}
		if site.Name == "" {
			return nil, fmt.Errorf("ConstantBootstraps.%s %s: empty enum constant name", site.BsmName, label)
		}
		owner := site.Type.Name
		desc := "L" + owner + ";"
		resolved, err := w.findStaticFinalField(owner, site.Name, desc)
		if err != nil {
			return nil, fmt.Errorf("ConstantBootstraps.enumConstant %s: %w", label, err)
		}
		plan.Owner, plan.Name, plan.Desc = resolved, site.Name, desc
	case "getStaticFinal":
		fieldDesc := fieldDescOfType(site.Type)
		if fieldDesc == "" || fieldDesc == "V" {
			return nil, fmt.Errorf("ConstantBootstraps.getStaticFinal %s: invalid field type %s", label, site.Type)
		}
		var declaringClass string
		switch len(site.BsmArgs) {
		case 0:
			if box := boxClassFor(site.Type); box != "" {
				declaringClass = box
			} else if site.Type.Kind == classfile.Object {
				declaringClass = site.Type.Name
			} else {
				return nil, fmt.Errorf("ConstantBootstraps.getStaticFinal %s: unsupported type %s", label, site.Type)
			}
		case 1:
			if cf.Pool.Tag(site.BsmArgs[0]) != classfile.TagClass {
				return nil, fmt.Errorf("ConstantBootstraps.getStaticFinal %s: declaring class argument is not a class", label)
			}
			declaringClass = cf.Pool.ClassName(site.BsmArgs[0])
			if declaringClass == "" {
				return nil, fmt.Errorf("ConstantBootstraps.getStaticFinal %s: missing declaring class", label)
			}
		default:
			return nil, fmt.Errorf("ConstantBootstraps.getStaticFinal %s: wrong number of bootstrap arguments", label)
		}
		if kind, ok := staticFieldIntrinsic(declaringClass, site.Name); ok {
			plan.Owner, plan.Name, plan.Desc, plan.StaticKind = declaringClass, site.Name, fieldDesc, kind
			if w.mustClass(declaringClass) == nil {
				return nil, fmt.Errorf("ConstantBootstraps.getStaticFinal %s: unknown class %s", label, declaringClass)
			}
			break
		}
		resolved, err := w.findStaticFinalField(declaringClass, site.Name, fieldDesc)
		if err != nil {
			return nil, fmt.Errorf("ConstantBootstraps.getStaticFinal %s: %w", label, err)
		}
		plan.Owner, plan.Name, plan.Desc = resolved, site.Name, fieldDesc
	case "explicitCast":
		if len(site.BsmArgs) != 1 {
			return nil, fmt.Errorf("ConstantBootstraps.explicitCast %s: expected 1 bootstrap argument, got %d", label, len(site.BsmArgs))
		}
		if site.Type.Kind == classfile.Void {
			return nil, fmt.Errorf("ConstantBootstraps.explicitCast %s: cannot cast to void", label)
		}
	case "invoke":
		if len(site.BsmArgs) < 1 {
			return nil, fmt.Errorf("ConstantBootstraps.invoke %s: missing method handle", label)
		}
		kind, owner, name, desc := cf.Pool.MethodHandle(site.BsmArgs[0])
		if kind == 0 || desc == "" {
			return nil, fmt.Errorf("ConstantBootstraps.invoke %s: bootstrap argument is not a method handle", label)
		}
		switch kind {
		case 5, 6, 7, 8, 9:
		default:
			return nil, fmt.Errorf("ConstantBootstraps.invoke %s: unsupported method handle kind %d", label, kind)
		}
		plan.Args = site.BsmArgs[1:]
		plan.HandleKind, plan.HandleOwn, plan.HandleName, plan.HandleDesc = kind, owner, name, desc
	case "fieldVarHandle", "staticFieldVarHandle":
		if len(site.BsmArgs) != 2 {
			return nil, fmt.Errorf("ConstantBootstraps.%s %s: expected 2 bootstrap arguments, got %d", site.BsmName, label, len(site.BsmArgs))
		}
		if cf.Pool.Tag(site.BsmArgs[0]) != classfile.TagClass || cf.Pool.Tag(site.BsmArgs[1]) != classfile.TagClass {
			return nil, fmt.Errorf("ConstantBootstraps.%s %s: declaring class and field type must be class constants", site.BsmName, label)
		}
		if site.Type.Kind != classfile.Object || site.Type.Name != "java/lang/invoke/VarHandle" {
			return nil, fmt.Errorf("ConstantBootstraps.%s %s: type must be java.lang.invoke.VarHandle", site.BsmName, label)
		}
		if site.Name == "" {
			return nil, fmt.Errorf("ConstantBootstraps.%s %s: empty field name", site.BsmName, label)
		}
		plan.ClassA = bootstrapClassConstName(cf.Pool.ClassName(site.BsmArgs[0]))
		plan.ClassB = bootstrapClassConstName(cf.Pool.ClassName(site.BsmArgs[1]))
		if plan.ClassA == "" || plan.ClassB == "" {
			return nil, fmt.Errorf("ConstantBootstraps.%s %s: missing class bootstrap argument", site.BsmName, label)
		}
		w.mustClass(plan.ClassA)
		w.mustClass(plan.ClassB)
		w.mustClass("java/lang/invoke/VarHandle")
	case "arrayVarHandle":
		if len(site.BsmArgs) != 1 {
			return nil, fmt.Errorf("ConstantBootstraps.%s %s: expected 1 bootstrap argument, got %d", site.BsmName, label, len(site.BsmArgs))
		}
		if cf.Pool.Tag(site.BsmArgs[0]) != classfile.TagClass {
			return nil, fmt.Errorf("ConstantBootstraps.arrayVarHandle %s: array class argument is not a class", label)
		}
		if site.Type.Kind != classfile.Object || site.Type.Name != "java/lang/invoke/VarHandle" {
			return nil, fmt.Errorf("ConstantBootstraps.arrayVarHandle %s: type must be java.lang.invoke.VarHandle", label)
		}
		plan.ClassA = bootstrapClassConstName(cf.Pool.ClassName(site.BsmArgs[0]))
		if plan.ClassA == "" {
			return nil, fmt.Errorf("ConstantBootstraps.arrayVarHandle %s: missing array class", label)
		}
		w.mustClass(plan.ClassA)
		w.mustClass("java/lang/invoke/VarHandle")
	default:
		return nil, fmt.Errorf("unsupported ConstantBootstraps method %s", site.BsmName)
	}
	return plan, nil
}

// emitStaticIntrinsic emits an intrinsic-backed static field read and returns
// its stack value.
func (l *lowerer) emitStaticIntrinsic(kind string) (string, error) {
	if strings.HasPrefix(kind, "vec_species_") {
		l.w.loadVectorRuntime()
		rest := strings.TrimPrefix(kind, "vec_species_")
		parts := strings.SplitN(rest, "_", 2)
		if len(parts) == 2 {
			return l.callRet("i64", "jc_vector_species_const", llvm.Arg{Type: "i32", Val: parts[0]},
				llvm.Arg{Type: "i32", Val: parts[1]}), nil
		}
	}
	if strings.HasPrefix(kind, "vec_shape_") {
		l.w.loadVectorRuntime()
		return l.callRet("i64", "jc_vector_shape_const", llvm.Arg{Type: "i32", Val: strings.TrimPrefix(kind, "vec_shape_")}), nil
	}
	if strings.HasPrefix(kind, "vec_op_") {
		l.w.loadVectorRuntime()
		name := strings.TrimPrefix(kind, "vec_op_")
		id := l.w.RawID(name)
		return l.callRet("i64", "jc_vector_op_const", llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", id)}), nil
	}
	if strings.HasPrefix(kind, "ffm_layout_") {
		return l.callRet("i64", "jc_ffm_layout_const", llvm.Arg{Type: "i32", Val: kind[11:]}), nil
	}
	if kind == "ffm_null" {
		return l.callRet("i64", "jc_ffm_null_segment"), nil
	}
	if strings.HasPrefix(kind, "lit_") {
		return kind[4:], nil
	}
	if strings.HasPrefix(kind, "stdloc_") {
		return l.callRet("i64", "jc_tool_stdloc_const", llvm.Arg{Type: "i32", Val: kind[7:]}), nil
	}
	if strings.HasPrefix(kind, "jfo_kind_") {
		return l.callRet("i64", "jc_tool_jfo_kind_const", llvm.Arg{Type: "i32", Val: kind[9:]}), nil
	}
	if strings.HasPrefix(kind, "diag_kind_") {
		return l.callRet("i64", "jc_tool_diag_kind_const", llvm.Arg{Type: "i32", Val: kind[10:]}), nil
	}
	if strings.HasPrefix(kind, "srcver_") {
		return l.callRet("i64", "jc_sourceversion_const", llvm.Arg{Type: "i32", Val: kind[7:]}), nil
	}
	if strings.HasPrefix(kind, "modifier_") {
		return l.callRet("i64", "jc_tool_modifier_const", llvm.Arg{Type: "i32", Val: kind[9:]}), nil
	}
	if strings.HasPrefix(kind, "nesting_") {
		return l.callRet("i64", "jc_tool_nesting_const", llvm.Arg{Type: "i32", Val: kind[8:]}), nil
	}
	if strings.HasPrefix(kind, "elemkind_") {
		return l.callRet("i64", "jc_model_elemkind_const", llvm.Arg{Type: "i32", Val: kind[9:]}), nil
	}
	if strings.HasPrefix(kind, "typekind_") {
		return l.callRet("i64", "jc_model_typekind_const", llvm.Arg{Type: "i32", Val: kind[9:]}), nil
	}
	if strings.HasPrefix(kind, "doctree_kind_") {
		return l.callRet("i64", "jc_doc_treekind_const", llvm.Arg{Type: "i32", Val: kind[13:]}), nil
	}
	if strings.HasPrefix(kind, "docopt_kind_") {
		return l.callRet("i64", "jc_doc_optkind_const", llvm.Arg{Type: "i32", Val: kind[12:]}), nil
	}
	if strings.HasPrefix(kind, "docmode_") {
		return l.callRet("i64", "jc_doc_modemode_const", llvm.Arg{Type: "i32", Val: kind[8:]}), nil
	}
	if strings.HasPrefix(kind, "docattr_kind_") {
		return l.callRet("i64", "jc_doc_attrkind_const", llvm.Arg{Type: "i32", Val: kind[13:]}), nil
	}
	if strings.HasPrefix(kind, "xml_str_") {
		return l.callRet("i64", "jc_xml_const_string", llvm.Arg{Type: "i32", Val: kind[8:]}), nil
	}
	if strings.HasPrefix(kind, "naming_str_") {
		return l.callRet("i64", "jc_naming_const_string", llvm.Arg{Type: "i32", Val: kind[11:]}), nil
	}
	if strings.HasPrefix(kind, "rmi_str_") {
		return l.callRet("i64", "jc_rmi_const_string", llvm.Arg{Type: "i32", Val: kind[8:]}), nil
	}
	if strings.HasPrefix(kind, "xml_qname_") {
		return l.callRet("i64", "jc_xml_qname_const", llvm.Arg{Type: "i32", Val: kind[10:]}), nil
	}
	if strings.HasPrefix(kind, "xml_qname_") {
		return l.callRet("i64", "jc_xml_qname_const", llvm.Arg{Type: "i32", Val: kind[10:]}), nil
	}
	if strings.HasPrefix(kind, "an_") {
		return l.callRet("i64", "jc_jattr_name_const", llvm.Arg{Type: "i32", Val: kind[3:]}), nil
	}
	if strings.HasPrefix(kind, "anno_enum_") {
		parts := strings.Split(kind, "_")
		if len(parts) == 4 {
			if parts[2] == "0" {
				l.w.mustClass("java/lang/annotation/RetentionPolicy")
			} else {
				l.w.mustClass("java/lang/annotation/ElementType")
			}
			return l.callRet("i64", "jc_anno_enum_of", llvm.Arg{Type: "i32", Val: parts[2]},
				llvm.Arg{Type: "i32", Val: parts[3]}), nil
		}
	}
	if strings.HasPrefix(kind, "ser_const_") {
		return kind[len("ser_const_"):], nil
	}
	if strings.HasPrefix(kind, "awtobj_") {
		return l.callRet("i64", "jc_awt_static_obj", llvm.Arg{Type: "i32", Val: kind[7:]}), nil
	}
	if strings.HasPrefix(kind, "awtstr_") {
		return l.callRet("i64", "jc_awt_static_str", llvm.Arg{Type: "i32", Val: kind[7:]}), nil
	}
	if strings.HasPrefix(kind, "psobj_") {
		return l.callRet("i64", "jc_ps_static_obj", llvm.Arg{Type: "i32", Val: kind[6:]}), nil
	}
	if strings.HasPrefix(kind, "psstr_") {
		return l.callRet("i64", "jc_ps_static_str", llvm.Arg{Type: "i32", Val: kind[6:]}), nil
	}
	if strings.HasPrefix(kind, "fxobj_") {
		return l.callRet("i64", "jc_fx_static_obj", llvm.Arg{Type: "i32", Val: kind[6:]}), nil
	}
	if strings.HasPrefix(kind, "fxevt_") {
		return l.callRet("i64", "jc_fx_static_obj", llvm.Arg{Type: "i32", Val: kind[6:]}), nil
	}
	if strings.HasPrefix(kind, "fxstr_") {
		return l.callRet("i64", "jc_fx_static_str", llvm.Arg{Type: "i32", Val: kind[6:]}), nil
	}
	if strings.HasPrefix(kind, "acc_role_") {
		return l.callRet("i64", "jc_acc_role_of", llvm.Arg{Type: "i32", Val: kind[9:]}), nil
	}
	if strings.HasPrefix(kind, "acc_state_") {
		return l.callRet("i64", "jc_acc_state_of", llvm.Arg{Type: "i32", Val: kind[10:]}), nil
	}
	if strings.HasPrefix(kind, "acc_relstr_") {
		return l.callRet("i64", "jc_acc_relstr", llvm.Arg{Type: "i32", Val: kind[11:]}), nil
	}
	if strings.HasPrefix(kind, "acc_ctxstr_") {
		return l.callRet("i64", "jc_acc_ctxstr", llvm.Arg{Type: "i32", Val: kind[11:]}), nil
	}
	if strings.HasPrefix(kind, "acc_actstr_") {
		return l.callRet("i64", "jc_acc_actstr", llvm.Arg{Type: "i32", Val: kind[11:]}), nil
	}
	if strings.HasPrefix(kind, "attr_") {
		return l.callRet("i64", "jc_attr_const", llvm.Arg{Type: "i32", Val: kind[5:]}), nil
	}
	if strings.HasPrefix(kind, "locale_") {
		return l.callRet("i64", "jc_locale_const", llvm.Arg{Type: "i32", Val: kind[7:]}), nil
	}
	if strings.HasPrefix(kind, "category_") {
		return l.callRet("i64", "jc_locale_category", llvm.Arg{Type: "i32", Val: kind[9:]}), nil
	}
	if strings.HasPrefix(kind, "xml_str_") {
		return l.callRet("i64", "jc_xml_const_string", llvm.Arg{Type: "i32", Val: kind[8:]}), nil
	}
	if kind == "rb_fmt_class" {
		return l.callRet("i64", "jc_rb_format_class"), nil
	}
	if kind == "rb_fmt_properties" {
		return l.callRet("i64", "jc_rb_format_properties"), nil
	}
	if kind == "rb_fmt_default" {
		return l.callRet("i64", "jc_rb_format_default"), nil
	}
	if strings.HasPrefix(kind, "month_") {
		return l.callRet("i64", "jc_month_of", llvm.Arg{Type: "i32", Val: kind[6:]}), nil
	}
	if strings.HasPrefix(kind, "dow_") {
		return l.callRet("i64", "jc_dow_of", llvm.Arg{Type: "i32", Val: kind[4:]}), nil
	}
	if strings.HasPrefix(kind, "log4j_level_") {
		return l.callRet("i64", "jc_mc_log4j_level_const", llvm.Arg{Type: "i32", Val: kind[len("log4j_level_"):]}), nil
	}
	if strings.HasPrefix(kind, "level_") {
		return l.callRet("i64", "jc_level_const", llvm.Arg{Type: "i32", Val: kind[6:]}), nil
	}
	if strings.HasPrefix(kind, "cf_") {
		return l.callRet("i64", "jc_chronofield_of", llvm.Arg{Type: "i32", Val: kind[3:]}), nil
	}
	if strings.HasPrefix(kind, "cu_") {
		return l.callRet("i64", "jc_chronounit_of", llvm.Arg{Type: "i32", Val: kind[3:]}), nil
	}
	switch kind {
	case "zone_utc":
		return l.callRet("i64", "jc_zoneoffset_utc"), nil
	case "period_zero":
		return l.callRet("i64", "jc_period_zero"), nil
	case "mgf_sha1", "mgf_sha224", "mgf_sha256", "mgf_sha384", "mgf_sha512":
		id := map[string]string{"mgf_sha1": "0", "mgf_sha224": "1", "mgf_sha256": "2", "mgf_sha384": "3", "mgf_sha512": "4"}[kind]
		return l.callRet("i64", "jc_mgf1spec_const", llvm.Arg{Type: "i32", Val: id}), nil
	case "file_sep":
		return l.callRet("i64", "jc_fs_separator"), nil
	case "file_sep_char":
		return l.b.Cast("sext", "i32", "i64", l.callRet("i32", "jc_fs_separator_char")), nil
	case "file_pathsep":
		return l.callRet("i64", "jc_fs_path_separator"), nil
	case "file_pathsep_char":
		return l.b.Cast("sext", "i32", "i64", l.callRet("i32", "jc_fs_path_separator_char")), nil
	case "out":
		return l.callRet("i64", "jc_system_out"), nil
	case "in":
		return l.callRet("i64", "jc_system_in"), nil
	case "err":
		return l.callRet("i64", "jc_system_err"), nil
	case "fd_in":
		return l.callRet("i64", "jc_fd_in"), nil
	case "fd_out":
		return l.callRet("i64", "jc_fd_out"), nil
	case "fd_err":
		return l.callRet("i64", "jc_fd_err"), nil
	case "st_eof":
		return "-1", nil
	case "st_eol":
		return "10", nil
	case "st_number":
		return "-2", nil
	case "st_word":
		return "-3", nil
	case "int_max":
		return "2147483647", nil
	case "int_min":
		return "-2147483648", nil
	case "long_max":
		return "9223372036854775807", nil
	case "long_min":
		return "-9223372036854775808", nil
	case "bool_true":
		return l.callRet("i64", "jc_box_true"), nil
	case "bool_false":
		return l.callRet("i64", "jc_box_false"), nil
	case "null_obj":
		return "0", nil
	case "proxy_no":
		return l.callRet("i64", "jc_proxy_no_proxy"), nil
	case "bigint_zero":
		return l.callRet("i64", "jc_bigint_zero"), nil
	case "bigint_one":
		return l.callRet("i64", "jc_bigint_one"), nil
	case "bigint_ten":
		return l.callRet("i64", "jc_bigint_ten"), nil
	case "bigdec_zero":
		return l.callRet("i64", "jc_bigdec_zero"), nil
	case "bigdec_one":
		return l.callRet("i64", "jc_bigdec_one"), nil
	case "bigdec_ten":
		return l.callRet("i64", "jc_bigdec_ten"), nil
	case "locale_root":
		return l.callRet("i64", "jc_locale_root"), nil
	case "rm0", "rm1", "rm2", "rm3", "rm4", "rm5", "rm6", "rm7":
		return kind[2:], nil
	case "rmobj0", "rmobj1", "rmobj2", "rmobj3", "rmobj4", "rmobj5", "rmobj6", "rmobj7":
		return l.callRet("i64", "jc_roundingmode_of", llvm.Arg{Type: "i32", Val: kind[5:]}), nil
	case "mc_0", "mc_1", "mc_2", "mc_3":
		return l.callRet("i64", "jc_mathcontext_const", llvm.Arg{Type: "i32", Val: kind[3:]}), nil
	case "bigint_two":
		return l.callRet("i64", "jc_bigint_two"), nil
	case "cs_0", "cs_1", "cs_2", "cs_3", "cs_4", "cs_5":
		return l.callRet("i64", "jc_charset", llvm.Arg{Type: "i32", Val: kind[3:]}), nil
	case "cr_underflow":
		return l.callRet("i64", "jc_coder_result_underflow"), nil
	case "cr_overflow":
		return l.callRet("i64", "jc_coder_result_overflow"), nil
	case "cea_0", "cea_1", "cea_2":
		return l.callRet("i64", "jc_coding_action", llvm.Arg{Type: "i32", Val: kind[4:]}), nil
	case "bo_0", "bo_1":
		return l.callRet("i64", "jc_byteorder_const", llvm.Arg{Type: "i32", Val: kind[3:]}), nil
	case "mapmode_0", "mapmode_1", "mapmode_2":
		return l.callRet("i64", "jc_mapmode_const", llvm.Arg{Type: "i32", Val: kind[8:]}), nil
	case "sig_dfl":
		return l.callRet("i64", "jc_sun_signal_dfl"), nil
	case "sig_ign":
		return l.callRet("i64", "jc_sun_signal_ign"), nil
	case "tu_0", "tu_1", "tu_2", "tu_3", "tu_4", "tu_5", "tu_6":
		return l.callRet("i64", "jc_timeunit_of", llvm.Arg{Type: "i32", Val: kind[3:]}), nil
	case "dtf_date":
		return l.callRet("i64", "jc_dtf_iso_local_date"), nil
	case "dtf_time":
		return l.callRet("i64", "jc_dtf_iso_local_time"), nil
	case "dtf_datetime":
		return l.callRet("i64", "jc_dtf_iso_local_date_time"), nil
	case "dtf_instant":
		return l.callRet("i64", "jc_dtf_iso_instant"), nil
	case "duration_zero":
		return l.callRet("i64", "jc_duration_ofSeconds", llvm.Arg{Type: "i64", Val: "0"}), nil
	case "instant_epoch":
		return l.callRet("i64", "jc_instant_ofEpochSecond", llvm.Arg{Type: "i64", Val: "0"}), nil
	case "logger_global":
		return l.callRet("i64", "jc_logger_getGlobal"), nil
	case "logger_global_name":
		return l.callRet("i64", "jc_log_global_name"), nil
	case "log_mxbean_name":
		return l.callRet("i64", "jc_log_mxbean_name"), nil
	case "ld_min":
		return l.callRet("i64", "jc_localdate_of_epoch", llvm.Arg{Type: "i64", Val: "-365243219162"}), nil
	case "ld_max":
		return l.callRet("i64", "jc_localdate_of_epoch", llvm.Arg{Type: "i64", Val: "365241780471"}), nil
	case "inst_min":
		return l.callRet("i64", "jc_instant_ofEpochSecond", llvm.Arg{Type: "i64", Val: "-31557014167219200"}), nil
	case "inst_max":
		return l.callRet("i64", "jc_instant_ofEpochSecondNano",
			llvm.Arg{Type: "i64", Val: "31556889864403199"}, llvm.Arg{Type: "i64", Val: "999999999"}), nil
	case "zone_short_ids":
		return l.callRet("i64", "jc_zone_short_ids"), nil
	case "h2_ldt_max":
		return l.callRet("i64", "jc_doc_ldt_max"), nil
	case "h2_ldt_min":
		return l.callRet("i64", "jc_doc_ldt_min"), nil
	}
	if strings.HasPrefix(kind, "level_") {
		return l.callRet("i64", "jc_level_const", llvm.Arg{Type: "i32", Val: kind[6:]}), nil
	}
	if kind == "str_ci_cmp" {
		if l.w.ClassRef("java/lang/String$CaseInsensitiveComparator") == nil {
			l.w.mustClass("java/lang/String$CaseInsensitiveComparator")
		}
		return l.callRet("i64", "jc_string_ci_comparator"), nil
	}
	if strings.HasPrefix(kind, "proc_redir_") {
		if l.w.ClassRef("java/lang/ProcessBuilder$Redirect") == nil {
			l.w.mustClass("java/lang/ProcessBuilder$Redirect")
		}
		return l.callRet("i64", "jc_process_redirect_const", llvm.Arg{Type: "i32", Val: kind[len("proc_redir_"):]}), nil
	}
	if strings.HasPrefix(kind, "proc_rtype_") {
		if l.w.ClassRef("java/lang/ProcessBuilder$Redirect$Type") == nil {
			l.w.mustClass("java/lang/ProcessBuilder$Redirect$Type")
		}
		return l.callRet("i64", "jc_process_rtype", llvm.Arg{Type: "i32", Val: kind[len("proc_rtype_"):]}), nil
	}
	if strings.HasPrefix(kind, "script_str_") {
		return l.callRet("i64", "jc_script_const_string", llvm.Arg{Type: "i32", Val: kind[len("script_str_"):]}), nil
	}
	if strings.HasPrefix(kind, "dl_str_") {
		return l.callRet("i64", "jc_dynalink_const_string", llvm.Arg{Type: "i32", Val: kind[len("dl_str_"):]}), nil
	}
	if strings.HasPrefix(kind, "dl_stdop_") {
		return l.callRet("i64", "jc_dynalink_stdop_of", llvm.Arg{Type: "i32", Val: kind[len("dl_stdop_"):]}), nil
	}
	if strings.HasPrefix(kind, "dl_stdns_") {
		return l.callRet("i64", "jc_dynalink_stdns_of", llvm.Arg{Type: "i32", Val: kind[len("dl_stdns_"):]}), nil
	}
	if strings.HasPrefix(kind, "dl_cmp_") {
		return l.callRet("i64", "jc_dynalink_cmp_of", llvm.Arg{Type: "i32", Val: kind[len("dl_cmp_"):]}), nil
	}
	if strings.HasPrefix(kind, "normform_") {
		if l.w.ClassRef("java/text/Normalizer$Form") == nil {
			l.w.mustClass("java/text/Normalizer$Form")
		}
		return l.callRet("i64", "jc_normalizer_form", llvm.Arg{Type: "i32", Val: kind[9:]}), nil
	}
	if strings.HasPrefix(kind, "ser_status_") {
		return l.callRet("i64", "jc_ser_filter_status", llvm.Arg{Type: "i32", Val: kind[11:]}), nil
	}
	if strings.HasPrefix(kind, "jfr_enum_") {
		parts := strings.Split(kind[len("jfr_enum_"):], "_")
		if len(parts) == 2 {
			if parts[0] == "0" {
				l.w.mustClass("jdk/jfr/RecordingState")
			}
			return l.callRet("i64", "jc_jfr_enum_const", llvm.Arg{Type: "i32", Val: parts[0]},
				llvm.Arg{Type: "i32", Val: parts[1]}), nil
		}
	}
	if strings.HasPrefix(kind, "jfr_const_") {
		return l.callRet("i64", "jc_jfr_const", llvm.Arg{Type: "i32", Val: kind[len("jfr_const_"):]}), nil
	}
	if strings.HasPrefix(kind, "tm_enum_") {
		parts := strings.Split(kind[len("tm_enum_"):], "_")
		if len(parts) == 2 {
			gi, _ := strconv.Atoi(parts[0])
			if gi >= 0 && gi < len(jdkToolEnums) {
				l.w.mustClass(toolClassForGroup(gi))
			}
			return l.callRet("i64", "jc_tools_enum_const", llvm.Arg{Type: "i32", Val: parts[0]},
				llvm.Arg{Type: "i32", Val: parts[1]}), nil
		}
	}
	if strings.HasPrefix(kind, "tm_str_") {
		return l.callRet("i64", "jc_tools_const_string", llvm.Arg{Type: "i32", Val: kind[len("tm_str_"):]}), nil
	}
	if strings.HasPrefix(kind, "jstat_units_") {
		l.w.mustClass("sun/jvmstat/monitor/Units")
		return l.callRet("i64", "jc_jvmstat_units_const", llvm.Arg{Type: "i32", Val: kind[len("jstat_units_"):]}), nil
	}
	if strings.HasPrefix(kind, "jstat_var_") {
		l.w.mustClass("sun/jvmstat/monitor/Variability")
		return l.callRet("i64", "jc_jvmstat_variability_const", llvm.Arg{Type: "i32", Val: kind[len("jstat_var_"):]}), nil
	}
	if strings.HasPrefix(kind, "jvmci_const_") {
		l.w.mustClass("jdk/vm/ci/meta/JavaConstant")
		l.w.mustClass("jdk/vm/ci/meta/PrimitiveConstant")
		return l.callRet("i64", "jc_jvmci_java_const", llvm.Arg{Type: "i32", Val: kind[len("jvmci_const_"):]}), nil
	}
	if strings.HasPrefix(kind, "jsh_enum_") {
		parts := strings.Split(kind[len("jsh_enum_"):], "_")
		if len(parts) == 2 {
			cls := map[string]string{
				"0": "jdk/jshell/Snippet$Status",
				"1": "jdk/jshell/Snippet$Kind",
				"2": "jdk/jshell/Snippet$SubKind",
				"3": "jdk/jshell/SourceCodeAnalysis$Completeness",
			}[parts[0]]
			if cls != "" {
				l.w.mustClass(cls)
			}
			return l.callRet("i64", "jc_jsh_enum_const", llvm.Arg{Type: "i32", Val: parts[0]},
				llvm.Arg{Type: "i32", Val: parts[1]}), nil
		}
	}
	if strings.HasPrefix(kind, "hc_enum_") {
		parts := strings.Split(kind[len("hc_enum_"):], "_")
		if len(parts) == 2 {
			l.w.mustClass("java/net/http/HttpClient$Redirect")
			l.w.mustClass("java/net/http/HttpClient$Version")
			return l.callRet("i64", "jc_hc_enum_const", llvm.Arg{Type: "i32", Val: parts[0]},
				llvm.Arg{Type: "i32", Val: parts[1]}), nil
		}
	}
	if kind == "hc_no_proxy" {
		l.w.mustClass("jc/NoProxySelector")
		return l.callRet("i64", "jc_hc_no_proxy_selector"), nil
	}
	if strings.HasPrefix(kind, "ssl_enum_") {
		parts := strings.Split(kind[len("ssl_enum_"):], "_")
		if len(parts) == 2 {
			return l.callRet("i64", "jc_ssl_enum_const", llvm.Arg{Type: "i32", Val: parts[0]},
				llvm.Arg{Type: "i32", Val: parts[1]}), nil
		}
	}
	if strings.HasPrefix(kind, "fsenum_") {
		return l.callRet("i64", "jc_fs_enum", llvm.Arg{Type: "i32", Val: kind[7:]}), nil
	}
	if strings.HasPrefix(kind, "secenum_") {
		l.w.mustClass("javax/security/auth/login/AppConfigurationEntry$LoginModuleControlFlag")
		return l.callRet("i64", "jc_security_enum_const", llvm.Arg{Type: "i32", Val: kind[8:]}), nil
	}
	if strings.HasPrefix(kind, "gss_oid_") {
		l.w.mustClass("org/ietf/jgss/Oid")
		return l.callRet("i64", "jc_gss_oid_const", llvm.Arg{Type: "i32", Val: kind[8:]}), nil
	}
	if strings.HasPrefix(kind, "gssinq_") {
		l.w.mustClass("com/sun/security/jgss/InquireType")
		return l.callRet("i64", "jc_gss_inquire_const", llvm.Arg{Type: "i32", Val: kind[7:]}), nil
	}
	if strings.HasPrefix(kind, "secstr_") {
		return l.callRet("i64", "jc_security_str_const", llvm.Arg{Type: "i32", Val: kind[7:]}), nil
	}
	if strings.HasPrefix(kind, "varhandle_am_") {
		return l.callRet("i64", "jc_varhandle_access_mode", llvm.Arg{Type: "i32", Val: strings.TrimPrefix(kind, "varhandle_am_")}), nil
	}
	if strings.HasPrefix(kind, "classoption_") {
		return l.callRet("i64", "jc_lookup_class_option", llvm.Arg{Type: "i32", Val: strings.TrimPrefix(kind, "classoption_")}), nil
	}
	if strings.HasPrefix(kind, "mgmt_memtype_") {
		return l.callRet("i64", "jc_mgmt_memory_type", llvm.Arg{Type: "i32", Val: strings.TrimPrefix(kind, "mgmt_memtype_")}), nil
	}
	if strings.HasPrefix(kind, "mgmt_threadstate_") {
		return l.callRet("i64", "jc_mgmt_thread_state", llvm.Arg{Type: "i32", Val: strings.TrimPrefix(kind, "mgmt_threadstate_")}), nil
	}
	if strings.HasPrefix(kind, "mgmt_const_") {
		return l.callRet("i64", "jc_mgmt_const", llvm.Arg{Type: "i32", Val: strings.TrimPrefix(kind, "mgmt_const_")}), nil
	}
	if strings.HasPrefix(kind, "subtask_state_") {
		if l.w.ClassRef("java/util/concurrent/StructuredTaskScope$Subtask$State") == nil {
			l.w.mustClass("java/util/concurrent/StructuredTaskScope$Subtask$State")
		}
		return l.callRet("i64", "jc_subtask_state_of", llvm.Arg{Type: "i32", Val: kind[14:]}), nil
	}
	if strings.HasPrefix(kind, "collector_char_") {
		return l.callRet("i64", "jc_collector_characteristic", llvm.Arg{Type: "i32", Val: kind[len("collector_char_"):]}), nil
	}
	if strings.HasPrefix(kind, "swopt_") {
		if l.w.ClassRef("java/lang/StackWalker$Option") == nil {
			l.w.mustClass("java/lang/StackWalker$Option")
		}
		return l.callRet("i64", "jc_stackwalker_option_const", llvm.Arg{Type: "i32", Val: kind[len("swopt_"):]}), nil
	}
	if strings.HasPrefix(kind, "fvr_") {
		if l.w.ClassRef("java/nio/file/FileVisitResult") == nil {
			return "", fmt.Errorf("class java/nio/file/FileVisitResult")
		}
		return l.callRet("i64", "jc_fvr", llvm.Arg{Type: "i32", Val: kind[4:]}), nil
	}
	if strings.HasPrefix(kind, "proxy_type_") {
		if l.w.ClassRef("java/net/Proxy$Type") == nil {
			l.w.mustClass("java/net/Proxy$Type")
		}
		return l.callRet("i64", "jc_proxy_type", llvm.Arg{Type: "i32", Val: kind[11:]}), nil
	}
	if strings.HasPrefix(kind, "auth_type_") {
		if l.w.ClassRef("java/net/Authenticator$RequestorType") == nil {
			l.w.mustClass("java/net/Authenticator$RequestorType")
		}
		return l.callRet("i64", "jc_auth_type", llvm.Arg{Type: "i32", Val: kind[10:]}), nil
	}
	if strings.HasPrefix(kind, "cookie_policy_") {
		return l.callRet("i64", "jc_cookie_policy", llvm.Arg{Type: "i32", Val: kind[14:]}), nil
	}
	if strings.HasPrefix(kind, "sso_") {
		if l.w.ClassRef("java/net/StdSocketOption") == nil {
			l.w.mustClass("java/net/StdSocketOption")
			l.w.mustClass("java/net/SocketOption")
			l.w.mustClass("java/net/StandardSocketOptions")
		}
		return l.callRet("i64", "jc_sockopt", llvm.Arg{Type: "i32", Val: kind[4:]}), nil
	}
	if strings.HasPrefix(kind, "sc_state_") {
		l.w.mustClass("javax/smartcardio/CardTerminals$State")
		return l.callRet("i64", "jc_sc_state", llvm.Arg{Type: "i32", Val: kind[len("sc_state_"):]}), nil
	}
	if strings.HasPrefix(kind, "sctp_opt_") {
		l.w.mustClass("com/sun/nio/sctp/SctpStandardSocketOptions")
		l.w.mustClass("com/sun/nio/sctp/SctpStdSocketOption")
		l.w.mustClass("com/sun/nio/sctp/SctpSocketOption")
		return l.callRet("i64", "jc_sctp_option", llvm.Arg{Type: "i32", Val: kind[len("sctp_opt_"):]}), nil
	}
	if strings.HasPrefix(kind, "sctp_enum_") {
		parts := strings.Split(kind[len("sctp_enum_"):], "_")
		if len(parts) == 2 {
			l.w.mustClass("com/sun/nio/sctp/HandlerResult")
			l.w.mustClass("com/sun/nio/sctp/AssociationChangeNotification$AssocChangeEvent")
			l.w.mustClass("com/sun/nio/sctp/PeerAddressChangeNotification$AddressChangeEvent")
			return l.callRet("i64", "jc_sctp_enum", llvm.Arg{Type: "i32", Val: parts[0]},
				llvm.Arg{Type: "i32", Val: parts[1]}), nil
		}
	}
	if strings.HasPrefix(kind, "pf_") {
		if l.w.ClassRef("java/net/StandardProtocolFamily") == nil {
			l.w.mustClass("java/net/StandardProtocolFamily")
			l.w.mustClass("java/net/ProtocolFamily")
		}
		return l.callRet("i64", "jc_protocol_family", llvm.Arg{Type: "i32", Val: kind[3:]}), nil
	}
	if strings.HasPrefix(kind, "jdbc_jdbctype_") {
		l.w.mustClass("java/sql/JDBCType")
		return l.callRet("i64", "jc_jdbctype_const", llvm.Arg{Type: "i32", Val: kind[14:]}), nil
	}
	if strings.HasPrefix(kind, "jdbc_rowid_") {
		l.w.mustClass("java/sql/RowIdLifetime")
		return l.callRet("i64", "jc_rowid_const", llvm.Arg{Type: "i32", Val: kind[11:]}), nil
	}
	if strings.HasPrefix(kind, "jdbc_clientinfo_") {
		l.w.mustClass("java/sql/ClientInfoStatus")
		return l.callRet("i64", "jc_clientinfo_const", llvm.Arg{Type: "i32", Val: kind[16:]}), nil
	}
	if strings.HasPrefix(kind, "jdbc_pseudocolumn_") {
		l.w.mustClass("java/sql/PseudoColumnUsage")
		return l.callRet("i64", "jc_pseudocolumn_const", llvm.Arg{Type: "i32", Val: kind[18:]}), nil
	}
	for _, e := range []struct {
		prefix string
		kind   string
		cls    string
	}{
		{"mdmod_", "0", "java/lang/module/ModuleDescriptor$Modifier"},
		{"mdreq_", "1", "java/lang/module/ModuleDescriptor$Requires$Modifier"},
		{"mdexp_", "2", "java/lang/module/ModuleDescriptor$Exports$Modifier"},
		{"mdopen_", "3", "java/lang/module/ModuleDescriptor$Opens$Modifier"},
	} {
		if strings.HasPrefix(kind, e.prefix) {
			l.w.mustClass(e.cls)
			return l.callRet("i64", "jc_module_mod_enum",
				llvm.Arg{Type: "i32", Val: e.kind},
				llvm.Arg{Type: "i32", Val: kind[len(e.prefix):]}), nil
		}
	}
	if strings.HasPrefix(kind, "chronofield_") {
		return l.callRet("i64", "jc_chronofield_of", llvm.Arg{Type: "i32", Val: kind[len("chronofield_"):]}), nil
	}
	if strings.HasPrefix(kind, "chronounit_") {
		return l.callRet("i64", "jc_chronounit_of", llvm.Arg{Type: "i32", Val: kind[len("chronounit_"):]}), nil
	}
	switch kind {
	case "localdate_min":
		return l.callRet("i64", "jc_localdate_min"), nil
	case "localdate_max":
		return l.callRet("i64", "jc_localdate_max"), nil
	case "localtime_min":
		return l.callRet("i64", "jc_localtime_min"), nil
	case "localtime_max":
		return l.callRet("i64", "jc_localtime_max"), nil
	case "instant_min":
		return l.callRet("i64", "jc_instant_min"), nil
	case "instant_max":
		return l.callRet("i64", "jc_instant_max"), nil
	case "zone_short_ids":
		return l.callRet("i64", "jc_zone_short_ids"), nil
	case "str_case_insensitive_order":
		return l.callRet("i64", "jc_string_case_insensitive_order"), nil
	}
	return "", fmt.Errorf("unknown static field intrinsic %q", kind)
}

func (l *lowerer) emitStaticRead(owner, name, desc, staticKind string) (string, error) {
	if staticKind != "" {
		return l.emitStaticIntrinsic(staticKind)
	}
	if kind, ok := staticFieldIntrinsic(owner, name); ok {
		return l.emitStaticIntrinsic(kind)
	}
	sf, err := l.w.StaticField(owner, name, desc)
	if err != nil {
		return "", err
	}
	l.ensureInit(owner)
	self := "0"
	if !l.mi.Static {
		self = l.loadVal(l.localPtr(0))
	}
	getSym := "jc_static_get"
	if isRefDescriptor(desc) {
		getSym = "jc_static_get_ref"
	}
	if sf.Access&classfile.AccVolatile != 0 {
		if isRefDescriptor(desc) {
			getSym = "jc_static_get_ref_ordered"
		} else {
			getSym = "jc_static_get_ordered"
		}
	}
	return l.callRet("i64", getSym,
		llvm.Arg{Type: "ptr", Val: "@" + classSym(owner)},
		llvm.Arg{Type: "i64", Val: self},
		llvm.Arg{Type: "ptr", Val: "@" + sf.Sym}), nil
}

// emitBootstrapArg loads one constant-pool static bootstrap argument as a
// stack value and reports its compile-time type.
func (l *lowerer) emitBootstrapArg(idx uint16) (string, classfile.Type, error) {
	pool := l.cf.Pool
	switch pool.Tag(idx) {
	case classfile.TagInteger:
		return fmt.Sprint(int64(pool.IntConst(idx))), classfile.Type{Kind: classfile.Int}, nil
	case classfile.TagLong:
		return fmt.Sprint(pool.LongConst(idx)), classfile.Type{Kind: classfile.Long}, nil
	case classfile.TagFloat:
		return fmt.Sprint(int64(math.Float32bits(pool.FloatConst(idx)))), classfile.Type{Kind: classfile.Float}, nil
	case classfile.TagDouble:
		return fmt.Sprint(int64(math.Float64bits(pool.DoubleConst(idx)))), classfile.Type{Kind: classfile.Double}, nil
	case classfile.TagString:
		id := l.w.StrID(pool.StringConst(idx))
		return l.b.Load("i64", fmt.Sprintf("@str.%d", id)), classfile.Type{Kind: classfile.Object, Name: "java/lang/String"}, nil
	case classfile.TagClass:
		name := bootstrapClassConstName(pool.ClassName(idx))
		if l.w.ClassRef(name) == nil {
			return "", classfile.Type{}, fmt.Errorf("class %s", name)
		}
		return l.fromPtr(l.b.GlobalAddr("%jc_class", classSym(name))), classfile.Type{Kind: classfile.Object, Name: "java/lang/Class"}, nil
	case classfile.TagMethodType:
		mtDesc := pool.MethodType(idx)
		sid := l.w.StrID(mtDesc)
		str := l.b.Load("i64", fmt.Sprintf("@str.%d", sid))
		v := l.callRet("i64", "jc_mt_from_desc", llvm.Arg{Type: "i64", Val: str},
			llvm.Arg{Type: "i64", Val: "0"})
		return v, classfile.Type{Kind: classfile.Object, Name: "java/lang/invoke/MethodType"}, nil
	case classfile.TagMethodHandle:
		kind, owner, name, desc := pool.MethodHandle(idx)
		if l.w.ClassRef(owner) == nil {
			return "", classfile.Type{}, fmt.Errorf("class %s", owner)
		}
		caller := "null"
		if l.ci != nil && l.ci.Name != "" {
			caller = "@" + classSym(l.ci.Name)
		}
		nid := l.w.StrID(name)
		did := l.w.StrID(desc)
		v := l.callRet("i64", "jc_mh_link_const",
			llvm.Arg{Type: "i32", Val: fmt.Sprint(kind)},
			llvm.Arg{Type: "i64", Val: l.fromPtr(l.b.GlobalAddr("%jc_class", classSym(owner)))},
			llvm.Arg{Type: "i64", Val: l.b.Load("i64", fmt.Sprintf("@str.%d", nid))},
			llvm.Arg{Type: "i64", Val: l.b.Load("i64", fmt.Sprintf("@str.%d", did))},
			llvm.Arg{Type: "ptr", Val: caller})
		return v, classfile.Type{Kind: classfile.Object, Name: "java/lang/invoke/MethodHandle"}, nil
	default:
		return "", classfile.Type{}, fmt.Errorf("unsupported bootstrap argument tag %d", pool.Tag(idx))
	}
}

func (l *lowerer) boxValueForCast(t classfile.Type, val string) (string, error) {
	box := boxClassFor(t)
	if box == "" {
		return val, nil
	}
	if l.w.ClassRef(box) == nil {
		return "", fmt.Errorf("class %s", box)
	}
	return l.callRet("i64", "jc_box", llvm.Arg{Type: "ptr", Val: "@" + classSym(box)}, llvm.Arg{Type: "i64", Val: val}), nil
}

// convertValue applies Java-style conversion from one value type to another.
// It is used for ConstantBootstraps.explicitCast and MethodHandle argument and
// return conversions for ConstantBootstraps.invoke.
func (l *lowerer) convertValue(from, to classfile.Type, val string) (string, error) {
	fromPrim := isPrimitiveType(from)
	toPrim := isPrimitiveType(to)
	if to.Kind == classfile.Void {
		return "", fmt.Errorf("cannot convert to void")
	}
	if to.Kind == classfile.Object && to.Name == "java/lang/Object" {
		if fromPrim {
			return l.boxValueForCast(from, val)
		}
		return val, nil
	}
	if toPrim {
		if fromPrim {
			return l.convertPrimitive(from.Kind, to.Kind, val)
		}
		// Reference to primitive: unbox at runtime, then adjust width/format.
		if k, ok := wrapperPrimitiveKind(from); ok {
			unboxed := l.callRet("i64", "jc_unbox", llvm.Arg{Type: "i64", Val: val})
			return l.convertPrimitiveKind(k, to.Kind, unboxed)
		}
		desc := fieldDescOfType(to)
		if desc == "" || desc == "V" {
			return "", fmt.Errorf("cannot convert %s to %s", from, to)
		}
		id := l.w.StrID(desc)
		str := l.b.Load("i64", fmt.Sprintf("@str.%d", id))
		return l.callRet("i64", "jc_mh_unbox_to_desc", llvm.Arg{Type: "i64", Val: val},
			llvm.Arg{Type: "i64", Val: str}), nil
	}
	// Target is a reference.
	if fromPrim {
		boxed, err := l.boxValueForCast(from, val)
		if err != nil {
			return "", err
		}
		box := boxClassFor(from)
		if to.Kind == classfile.Object && to.Name == box {
			return boxed, nil
		}
		if to.Kind != classfile.Object {
			return "", fmt.Errorf("cannot cast primitive to %s", to)
		}
		if l.w.ClassRef(to.Name) == nil {
			return "", fmt.Errorf("class %s", to.Name)
		}
		return l.callRet("i64", "jc_checkcast", llvm.Arg{Type: "i64", Val: boxed},
			llvm.Arg{Type: "ptr", Val: "@" + classSym(to.Name)}), nil
	}
	if to.Kind == classfile.Object && from.Kind == classfile.Object && (to.Name == from.Name || to.Name == "java/lang/Object") {
		return val, nil
	}
	if to.Kind != classfile.Object && to.Kind != classfile.Array {
		return "", fmt.Errorf("cannot convert %s to %s", from, to)
	}
	name := to.Name
	if l.w.ClassRef(name) == nil {
		return "", fmt.Errorf("class %s", name)
	}
	return l.callRet("i64", "jc_checkcast", llvm.Arg{Type: "i64", Val: val},
		llvm.Arg{Type: "ptr", Val: "@" + classSym(name)}), nil
}

func wrapperPrimitiveKind(t classfile.Type) (classfile.Kind, bool) {
	if t.Kind != classfile.Object {
		return 0, false
	}
	switch t.Name {
	case "java/lang/Boolean":
		return classfile.Boolean, true
	case "java/lang/Byte":
		return classfile.Byte, true
	case "java/lang/Character":
		return classfile.Char, true
	case "java/lang/Short":
		return classfile.Short, true
	case "java/lang/Integer":
		return classfile.Int, true
	case "java/lang/Long":
		return classfile.Long, true
	case "java/lang/Float":
		return classfile.Float, true
	case "java/lang/Double":
		return classfile.Double, true
	}
	return 0, false
}

func normalizedPrimitive(k classfile.Kind) classfile.Kind {
	switch k {
	case classfile.Boolean, classfile.Byte, classfile.Char, classfile.Short:
		return classfile.Int
	}
	return k
}

func (l *lowerer) convertPrimitive(from, to classfile.Kind, val string) (string, error) {
	from = normalizedPrimitive(from)
	to = normalizedPrimitive(to)
	toInt := func(v string) string { return l.sext32(l.trunc32(v)) }
	switch to {
	case classfile.Int:
		switch from {
		case classfile.Int:
			return toInt(val), nil
		case classfile.Long:
			return toInt(val), nil
		case classfile.Float:
			return l.callRet("i64", "jc_f2i", llvm.Arg{Type: "i64", Val: val}), nil
		case classfile.Double:
			return l.callRet("i64", "jc_d2i", llvm.Arg{Type: "i64", Val: val}), nil
		}
	case classfile.Long:
		switch from {
		case classfile.Int:
			return toInt(val), nil
		case classfile.Long:
			return val, nil
		case classfile.Float:
			return l.callRet("i64", "jc_f2l", llvm.Arg{Type: "i64", Val: val}), nil
		case classfile.Double:
			return l.callRet("i64", "jc_d2l", llvm.Arg{Type: "i64", Val: val}), nil
		}
	case classfile.Float:
		switch from {
		case classfile.Int:
			return l.f32bits(l.b.Cast("sitofp", "i32", "float", l.trunc32(val))), nil
		case classfile.Long:
			return l.f32bits(l.b.Cast("sitofp", "i64", "float", val)), nil
		case classfile.Float:
			return val, nil
		case classfile.Double:
			return l.f32bits(l.b.Cast("fptrunc", "double", "float", l.f64(val))), nil
		}
	case classfile.Double:
		switch from {
		case classfile.Int:
			return l.f64bits(l.b.Cast("sitofp", "i32", "double", l.trunc32(val))), nil
		case classfile.Long:
			return l.f64bits(l.b.Cast("sitofp", "i64", "double", val)), nil
		case classfile.Float:
			return l.f64bits(l.b.Cast("fpext", "float", "double", l.f32(val))), nil
		case classfile.Double:
			return val, nil
		}
	}
	// Byte/Char/Short/Boolean targets narrow through int.
	if to == classfile.Int {
		return toInt(val), nil
	}
	return "", fmt.Errorf("unsupported primitive conversion %s -> %s", from, to)
}

func (l *lowerer) convertPrimitiveKind(fromKind, toKind classfile.Kind, val string) (string, error) {
	if toKind == classfile.Boolean {
		switch normalizedPrimitive(fromKind) {
		case classfile.Int:
			cond := l.b.Icmp("ne", "i32", l.trunc32(val), "0")
			return l.b.Select(cond, "i64", "1", "0"), nil
		}
	}
	v, err := l.convertPrimitive(fromKind, toKind, val)
	if err != nil {
		return "", err
	}
	switch toKind {
	case classfile.Byte:
		return l.sext32(l.b.Cast("sext", "i8", "i32", l.b.Cast("trunc", "i32", "i8", l.trunc32(v)))), nil
	case classfile.Char:
		return l.sext32(l.b.Cast("zext", "i16", "i32", l.b.Cast("trunc", "i32", "i16", l.trunc32(v)))), nil
	case classfile.Short:
		return l.sext32(l.b.Cast("sext", "i16", "i32", l.b.Cast("trunc", "i32", "i16", l.trunc32(v)))), nil
	}
	return v, nil
}

func (l *lowerer) convertValueExact(from, to classfile.Type, val string) (string, error) {
	if normalizedPrimitive(from.Kind) == classfile.Int && isPrimitiveType(from) && isPrimitiveType(to) {
		return l.convertPrimitiveKind(from.Kind, to.Kind, val)
	}
	if isPrimitiveType(from) && isPrimitiveType(to) {
		return l.convertPrimitiveKind(from.Kind, to.Kind, val)
	}
	return l.convertValue(from, to, val)
}

func (l *lowerer) emitBootstrapInvoke(plan *constantBootstrapPlan) (string, error) {
	sig, err := classfile.ParseMethodSig(plan.HandleDesc)
	if err != nil {
		return "", fmt.Errorf("ConstantBootstraps.invoke: bad method handle descriptor %s: %w", plan.HandleDesc, err)
	}
	// Emit every static argument once, preserving its compile-time type.
	vals := make([]string, len(plan.Args))
	types := make([]classfile.Type, len(plan.Args))
	for i, idx := range plan.Args {
		v, t, err := l.emitBootstrapArg(idx)
		if err != nil {
			return "", fmt.Errorf("ConstantBootstraps.invoke: argument %d: %w", i, err)
		}
		vals[i], types[i] = v, t
	}
	var res string
	if plan.HandleKind == 8 {
		ctorDesc := ctorDescOf(plan.HandleDesc)
		ctorSig, err := classfile.ParseMethodSig(ctorDesc)
		if err != nil {
			return "", err
		}
		if len(vals) != len(ctorSig.Params) {
			return "", fmt.Errorf("ConstantBootstraps.invoke: constructor takes %d arguments, bootstrap has %d", len(ctorSig.Params), len(vals))
		}
		for i := range vals {
			vals[i], err = l.convertValueExact(types[i], ctorSig.Params[i], vals[i])
			if err != nil {
				return "", err
			}
		}
		l.ensureInit(plan.HandleOwn)
		alloc := l.callRet("ptr", "jc_alloc", llvm.Arg{Type: "ptr", Val: "@" + classSym(plan.HandleOwn)})
		obj := l.fromPtr(alloc)
		if _, _, err := l.callInvoke(classfile.Instr{Op: classfile.OpInvokespecial, PC: l.curPC}, plan.HandleOwn,
			"<init>", ctorDesc, ctorSig, true, obj, vals); err != nil {
			return "", err
		}
		res = obj
	} else {
		instance := plan.HandleKind != 6
		want := len(sig.Params) + btoi(instance)
		if len(vals) != want {
			return "", fmt.Errorf("ConstantBootstraps.invoke: method %s.%s%s expects %d arguments, bootstrap has %d",
				plan.HandleOwn, plan.HandleName, plan.HandleDesc, want, len(vals))
		}
		var recv string
		args := vals
		argTypes := types
		if instance {
			recv = vals[0]
			args = vals[1:]
			argTypes = types[1:]
		}
		for i := range args {
			args[i], err = l.convertValueExact(argTypes[i], sig.Params[i], args[i])
			if err != nil {
				return "", err
			}
		}
		op := classfile.OpInvokestatic
		switch plan.HandleKind {
		case 5:
			op = classfile.OpInvokevirtual
		case 7:
			op = classfile.OpInvokespecial
		case 9:
			op = classfile.OpInvokeinterface
		}
		var haveRes bool
		res, haveRes, err = l.callInvoke(classfile.Instr{Op: byte(op), PC: l.curPC}, plan.HandleOwn, plan.HandleName,
			plan.HandleDesc, sig, instance, recv, args)
		if err != nil {
			return "", err
		}
		if !haveRes {
			res = "0"
		}
	}
	if sig.Return.Kind == classfile.Void {
		return res, nil
	}
	return l.convertValueExact(sig.Return, plan.Site.Type, res)
}

// emitIndyConstantBootstrap lowers an invokedynamic call site whose bootstrap
// is java.lang.invoke.ConstantBootstraps. ConstantBootstraps methods return a
// value rather than a CallSite, but treating a constant-returning call site as
// a value covers hand-built and experimental class files.
func (l *lowerer) emitIndyConstantBootstrap(in classfile.Instr, before, after []byte) error {
	plan, err := l.w.planConstantBootstrap(l.cf, in.Idx)
	if err != nil {
		return err
	}
	_, _, desc := l.cf.Pool.InvokeDynamic(in.Idx)
	sig, err := classfile.ParseMethodSig(desc)
	if err != nil {
		return err
	}
	if len(sig.Params) > 0 {
		l.popN(before, len(sig.Params))
	}
	l.setPC(in.PC)
	v, err := l.emitConstantBootstrap(plan)
	if err != nil {
		return err
	}
	l.push(after, v)
	return nil
}

// emitConstantBootstrap lowers one ConstantBootstraps call site to a stack
// value. The caller is responsible for pushing the result.
func (l *lowerer) emitConstantBootstrap(plan *constantBootstrapPlan) (string, error) {
	site := plan.Site
	switch site.BsmName {
	case "nullConstant":
		return "0", nil
	case "primitiveClass":
		if l.w.ClassRef(plan.PrimClass) == nil {
			return "", fmt.Errorf("class %s", plan.PrimClass)
		}
		return l.fromPtr(l.b.GlobalAddr("%jc_class", classSym(plan.PrimClass))), nil
	case "enumConstant", "getStaticFinal":
		return l.emitStaticRead(plan.Owner, plan.Name, plan.Desc, plan.StaticKind)
	case "explicitCast":
		val, typ, err := l.emitBootstrapArg(plan.Args[0])
		if err != nil {
			return "", fmt.Errorf("ConstantBootstraps.explicitCast: %w", err)
		}
		return l.convertValueExact(typ, site.Type, val)
	case "invoke":
		return l.emitBootstrapInvoke(plan)
	case "fieldVarHandle", "staticFieldVarHandle":
		if l.w.ClassRef(plan.ClassA) == nil {
			return "", fmt.Errorf("class %s", plan.ClassA)
		}
		if l.w.ClassRef(plan.ClassB) == nil {
			return "", fmt.Errorf("class %s", plan.ClassB)
		}
		id := l.w.StrID(site.Name)
		name := l.b.Load("i64", fmt.Sprintf("@str.%d", id))
		isStatic := "0"
		if site.BsmName == "staticFieldVarHandle" {
			isStatic = "1"
		}
		return l.callRet("i64", "jc_varhandle_new_field",
			llvm.Arg{Type: "i64", Val: "0"},
			llvm.Arg{Type: "i64", Val: l.fromPtr(l.b.GlobalAddr("%jc_class", classSym(plan.ClassA)))},
			llvm.Arg{Type: "i64", Val: name},
			llvm.Arg{Type: "i64", Val: l.fromPtr(l.b.GlobalAddr("%jc_class", classSym(plan.ClassB)))},
			llvm.Arg{Type: "i32", Val: isStatic}), nil
	case "arrayVarHandle":
		if l.w.ClassRef(plan.ClassA) == nil {
			return "", fmt.Errorf("class %s", plan.ClassA)
		}
		return l.callRet("i64", "jc_varhandle_new_array",
			llvm.Arg{Type: "i64", Val: l.fromPtr(l.b.GlobalAddr("%jc_class", classSym(plan.ClassA)))}), nil
	}
	return "", fmt.Errorf("unsupported ConstantBootstraps method %s", site.BsmName)
}
