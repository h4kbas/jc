package compile

import (
	"fmt"
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
	"github.com/h4kbas/jc/internal/llvm"
)

// genericCondySite is a CONSTANT_Dynamic entry whose bootstrap method is an
// ordinary static method (other than java.lang.invoke.ConstantBootstraps,
// which is lowered directly at compile time).
type genericCondySite struct {
	Owner      string
	BsmName    string
	BsmDesc    string
	SiteName   string
	SiteDesc   string
	SiteType   classfile.Type
	BsmSig     classfile.MethodSig
	BsmReturn  classfile.Type
	BsmVarargs bool
	Args       []uint16
}

func parseGenericCondySite(cf *classfile.Class, idx uint16) (*genericCondySite, error) {
	if cf.Pool.Tag(idx) != classfile.TagDynamic {
		return nil, fmt.Errorf("constant #%d: not a dynamic constant", idx)
	}
	bsmIdx, siteName, siteDesc := cf.Pool.Dynamic(idx)
	ft, err := classfile.ParseFieldType(siteDesc)
	if err != nil {
		return nil, fmt.Errorf("dynamic constant %s%s: %w", siteName, siteDesc, err)
	}
	if ft.Kind == classfile.Void {
		return nil, fmt.Errorf("dynamic constant %s cannot have type void", siteName)
	}
	bsm := cf.Bootstrap(bsmIdx)
	if bsm == nil {
		return nil, fmt.Errorf("dynamic constant %s%s: bootstrap method #%d is missing", siteName, siteDesc, bsmIdx)
	}
	kind, owner, bsmName, bsmDesc := cf.Pool.MethodHandle(bsm.MethodHandle)
	if owner == "" || bsmName == "" || bsmDesc == "" {
		return nil, fmt.Errorf("dynamic constant %s%s: malformed bootstrap method handle", siteName, siteDesc)
	}
	if kind != 6 {
		return nil, fmt.Errorf("dynamic constant %s%s: bootstrap handle %s.%s must be a static method", siteName, siteDesc, owner, bsmName)
	}
	bsmSig, err := classfile.ParseMethodSig(bsmDesc)
	if err != nil {
		return nil, fmt.Errorf("dynamic constant %s%s: bad bootstrap descriptor %s: %w", siteName, siteDesc, bsmDesc, err)
	}
	if len(bsmSig.Params) < 3 {
		return nil, fmt.Errorf("dynamic constant %s%s: bootstrap %s.%s%s has fewer than three leading parameters",
			siteName, siteDesc, owner, bsmName, bsmDesc)
	}
	if bsmSig.Return.Kind == classfile.Void {
		return nil, fmt.Errorf("dynamic constant %s%s: bootstrap %s.%s%s returns void", siteName, siteDesc, owner, bsmName, bsmDesc)
	}
	return &genericCondySite{
		Owner: owner, BsmName: bsmName, BsmDesc: bsmDesc,
		SiteName: siteName, SiteDesc: siteDesc, SiteType: ft,
		BsmSig: bsmSig, BsmReturn: bsmSig.Return,
		Args: append([]uint16(nil), bsm.Args...),
	}, nil
}

func (w *World) lookupGenericCondyBootstrap(site *genericCondySite) (*MethodInfo, error) {
	mi, err := w.lookupMethod(site.Owner, site.BsmName, site.BsmDesc)
	if err != nil {
		return nil, fmt.Errorf("unsupported bootstrap %s.%s: %w", site.Owner, site.BsmName, err)
	}
	if !mi.Static {
		return nil, fmt.Errorf("bootstrap %s.%s%s is not static", site.Owner, site.BsmName, site.BsmDesc)
	}
	if mi.M == nil || (mi.M.Code == nil && !mi.Native) {
		return nil, fmt.Errorf("bootstrap %s.%s%s has no implementation", site.Owner, site.BsmName, site.BsmDesc)
	}
	site.BsmVarargs = methodIsVarargs(mi, site.BsmSig)
	if err := checkBootstrapArgCount("dynamic constant", site.SiteName+site.SiteDesc,
		site.Owner, site.BsmName, site.BsmDesc, site.BsmSig, site.BsmVarargs, len(site.Args)); err != nil {
		return nil, err
	}
	return mi, nil
}

// methodIsVarargs reports whether a resolved bootstrap method uses JVM
// variable-arity invocation: ACC_VARARGS plus a trailing array parameter.
func methodIsVarargs(mi *MethodInfo, sig classfile.MethodSig) bool {
	if mi.M == nil || mi.M.AccessFlags&classfile.AccVarargs == 0 || len(sig.Params) < 3 {
		return false
	}
	last := sig.Params[len(sig.Params)-1]
	return last.Kind == classfile.Array || (last.Kind == classfile.Object && strings.HasPrefix(last.Name, "["))
}

func checkBootstrapArgCount(siteKind, siteName, owner, bsmName, bsmDesc string,
	sig classfile.MethodSig, varargs bool, nargs int) error {
	fixed := len(sig.Params) - 3
	if varargs {
		if nargs < fixed-1 {
			return fmt.Errorf("%s %s: bootstrap %s.%s%s takes at least %d static arguments, site supplies %d",
				siteKind, siteName, owner, bsmName, bsmDesc, fixed-1, nargs)
		}
	} else if nargs != fixed {
		return fmt.Errorf("%s %s: bootstrap %s.%s%s takes %d static arguments, site supplies %d",
			siteKind, siteName, owner, bsmName, bsmDesc, fixed, nargs)
	}
	return nil
}

func (w *World) markGenericCondy(cf *classfile.Class, site *genericCondySite, callee *MethodInfo, add func(*MethodInfo), addInit func(*ClassInfo)) {
	if callee != nil {
		add(callee)
		if callee.Owner != nil {
			addInit(callee.Owner)
		}
	}
	w.StrID(site.SiteName)
	w.StrID(site.SiteDesc)
	switch site.SiteType.Kind {
	case classfile.Object:
		w.mustClass(site.SiteType.Name)
	case classfile.Array:
		w.mustClass(site.SiteType.Name)
	case classfile.Boolean, classfile.Byte, classfile.Char, classfile.Short, classfile.Int,
		classfile.Long, classfile.Float, classfile.Double:
		w.mustClass(primitiveClassName(site.SiteType.Kind))
	}
	for _, c := range mhRuntimeClasses {
		w.mustClass(c)
	}
	w.reflection = true
	if n := len(site.BsmSig.Params); n > 0 {
		last := site.BsmSig.Params[n-1]
		if last.Kind == classfile.Array || (last.Kind == classfile.Object && strings.HasPrefix(last.Name, "[")) {
			w.mustClass(last.Name)
		}
	}
	for _, idx := range site.Args {
		switch cf.Pool.Tag(idx) {
		case classfile.TagString:
			w.StrID(cf.Pool.StringConst(idx))
		case classfile.TagClass:
			w.mustClass(bootstrapClassConstName(cf.Pool.ClassName(idx)))
		case classfile.TagMethodType:
			w.StrID(cf.Pool.MethodType(idx))
		case classfile.TagMethodHandle:
			_, owner, name, desc := cf.Pool.MethodHandle(idx)
			w.mustClass(owner)
			w.StrID(name)
			w.StrID(desc)
		}
	}
}

func primitiveClassName(k classfile.Kind) string {
	switch k {
	case classfile.Boolean:
		return "boolean"
	case classfile.Byte:
		return "byte"
	case classfile.Char:
		return "char"
	case classfile.Short:
		return "short"
	case classfile.Int:
		return "int"
	case classfile.Long:
		return "long"
	case classfile.Float:
		return "float"
	case classfile.Double:
		return "double"
	case classfile.Void:
		return "void"
	}
	return ""
}

func classNameForType(t classfile.Type) string {
	switch t.Kind {
	case classfile.Object, classfile.Array:
		return t.Name
	default:
		return primitiveClassName(t.Kind)
	}
}

func (l *lowerer) classValueForType(t classfile.Type) (string, error) {
	name := classNameForType(t)
	if name == "" {
		return "", fmt.Errorf("no class for type %s", t)
	}
	if l.w.ClassRef(name) == nil {
		return "", fmt.Errorf("class %s", name)
	}
	return l.fromPtr(l.b.GlobalAddr("%jc_class", classSym(name))), nil
}

// emitGenericCondy lowers a CONSTANT_Dynamic entry with an arbitrary static
// bootstrap method. The bootstrap result is cached per constant-pool index.
func (l *lowerer) emitGenericCondy(in classfile.Instr, after []byte) error {
	site, err := parseGenericCondySite(l.cf, in.Idx)
	if err != nil {
		return err
	}
	if _, err := l.w.lookupGenericCondyBootstrap(site); err != nil {
		return err
	}
	l.setPC(in.PC)

	global := "CONDY_" + mangle(l.ci.Name) + "_" + fmt.Sprint(in.Idx)
	okGlobal := global + "_OK"
	if l.w.condyGlobals == nil {
		l.w.condyGlobals = map[string]bool{}
	}
	if !l.w.condyGlobals[global] {
		l.mod.AddGlobal("@" + global + " = internal global i64 0")
		l.mod.AddGlobal("@" + okGlobal + " = internal global i8 0")
		l.w.condyGlobals[global] = true
	}
	linkLabel := fmt.Sprintf("CL%d", in.PC)
	doneLabel := fmt.Sprintf("CD%d", in.PC)
	cur := l.b
	okVal := l.b.Load("i8", "@"+okGlobal)
	unlinked := l.b.Icmp("eq", "i8", okVal, "0")
	cur.CondBr(unlinked, linkLabel, doneLabel)

	l.b = l.fn.Block(linkLabel)
	caller := "null"
	if l.ci != nil && l.ci.Name != "" {
		caller = "@" + classSym(l.ci.Name)
	}
	lookup := l.callRet("i64", "jc_mh_lookup", llvm.Arg{Type: "ptr", Val: caller})
	nameID := l.w.StrID(site.SiteName)
	nameStr := l.b.Load("i64", fmt.Sprintf("@str.%d", nameID))
	descID := l.w.StrID(site.SiteDesc)
	descStr := l.b.Load("i64", fmt.Sprintf("@str.%d", descID))
	_ = descStr
	typeClass, err := l.classValueForType(site.SiteType)
	if err != nil {
		return err
	}
	bargs := []string{lookup, nameStr, typeClass}
	fixed := len(site.BsmSig.Params) - 3
	lastParam := site.BsmSig.Params[len(site.BsmSig.Params)-1]
	vararg := site.BsmVarargs
	convertArg := func(i int, expected classfile.Type) (string, error) {
		v, t, err := l.emitBootstrapArg(site.Args[i])
		if err != nil {
			return "", fmt.Errorf("dynamic constant %s: bootstrap argument %d: %w", site.SiteName, i, err)
		}
		if t.Kind != expected.Kind || t.Name != expected.Name {
			v, err = l.convertValue(t, expected, v)
			if err != nil {
				return "", fmt.Errorf("dynamic constant %s: bootstrap argument %d: %w", site.SiteName, i, err)
			}
		}
		return v, nil
	}
	if !vararg {
		for i := range site.Args {
			v, err := convertArg(i, site.BsmSig.Params[3+i])
			if err != nil {
				return err
			}
			bargs = append(bargs, v)
		}
	} else {
		prefix := fixed - 1
		for i := 0; i < prefix; i++ {
			v, err := convertArg(i, site.BsmSig.Params[3+i])
			if err != nil {
				return err
			}
			bargs = append(bargs, v)
		}
		if lastParam.Kind != classfile.Array || lastParam.Elem == nil {
			return fmt.Errorf("dynamic constant %s: unsupported varargs bootstrap parameter %s", site.SiteName, lastParam.String())
		}
		elem := *lastParam.Elem
		count := len(site.Args) - prefix
		arr, err := l.emitBootstrapVarargsArray("dynamic constant", site.SiteName, lastParam,
			count, func(i int) (string, error) {
				return convertArg(prefix+i, elem)
			})
		if err != nil {
			return err
		}
		bargs = append(bargs, arr)
	}
	linkInstr := classfile.Instr{Op: classfile.OpInvokestatic, PC: in.PC}
	res, haveRes, err := l.callInvoke(linkInstr, site.Owner, site.BsmName, site.BsmDesc, site.BsmSig, false, "", bargs)
	if err != nil {
		return err
	}
	if !haveRes {
		return fmt.Errorf("dynamic constant %s: bootstrap %s.%s returned no value", site.SiteName, site.Owner, site.BsmName)
	}
	if site.BsmReturn.Kind != site.SiteType.Kind || site.BsmReturn.Name != site.SiteType.Name {
		res, err = l.convertValue(site.BsmReturn, site.SiteType, res)
		if err != nil {
			return fmt.Errorf("dynamic constant %s: %w", site.SiteName, err)
		}
	}
	l.b.Store("i64", res, "@"+global)
	l.b.Store("i8", "1", "@"+okGlobal)
	l.b.Br(doneLabel)

	done := l.fn.Block(doneLabel)
	l.b = done
	linked := l.b.Load("i64", "@"+global)
	l.push(after, linked)
	return nil
}
