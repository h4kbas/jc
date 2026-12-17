package compile

import (
	"fmt"
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
	"github.com/h4kbas/jc/internal/llvm"
)

// genericIndySite is an invokedynamic call site whose bootstrap method is an
// ordinary static method in the compiled world (rather than one of the
// specialised factory bootstraps lowered directly by the compiler).
type genericIndySite struct {
	Owner    string
	BsmName  string
	BsmDesc  string
	SiteName string
	SiteDesc string
	SiteSig  classfile.MethodSig
	BsmSig   classfile.MethodSig
	Args     []uint16
}

// parseGenericIndySite decodes an invokedynamic entry and validates its basic
// shape. The bootstrap method itself is resolved separately because reachability
// may run before every class has been loaded.
func parseGenericIndySite(cf *classfile.Class, idx uint16) (*genericIndySite, error) {
	bsmIdx, siteName, siteDesc := cf.Pool.InvokeDynamic(idx)
	if siteDesc == "" {
		return nil, fmt.Errorf("invokedynamic #%d: missing call site descriptor", idx)
	}
	bsm := cf.Bootstrap(bsmIdx)
	if bsm == nil {
		return nil, fmt.Errorf("invokedynamic %s%s: bootstrap method #%d is missing", siteName, siteDesc, bsmIdx)
	}
	kind, owner, bsmName, bsmDesc := cf.Pool.MethodHandle(bsm.MethodHandle)
	if owner == "" || bsmName == "" || bsmDesc == "" {
		return nil, fmt.Errorf("invokedynamic %s%s: malformed bootstrap method handle", siteName, siteDesc)
	}
	if kind != 6 {
		return nil, fmt.Errorf("invokedynamic %s%s: bootstrap handle %s.%s must be a static method", siteName, siteDesc, owner, bsmName)
	}
	bsmSig, err := classfile.ParseMethodSig(bsmDesc)
	if err != nil {
		return nil, fmt.Errorf("invokedynamic %s%s: bad bootstrap descriptor %s: %w", siteName, siteDesc, bsmDesc, err)
	}
	siteSig, err := classfile.ParseMethodSig(siteDesc)
	if err != nil {
		return nil, fmt.Errorf("invokedynamic %s%s: bad call site descriptor: %w", siteName, siteDesc, err)
	}
	if len(bsmSig.Params) < 3 {
		return nil, fmt.Errorf("invokedynamic %s%s: bootstrap %s.%s%s has fewer than three leading parameters",
			siteName, siteDesc, owner, bsmName, bsmDesc)
	}
	fixed := len(bsmSig.Params) - 3
	last := bsmSig.Params[len(bsmSig.Params)-1]
	lastArray := last.Kind == classfile.Array || (last.Kind == classfile.Object && strings.HasPrefix(last.Name, "["))
	if lastArray {
		if len(bsm.Args) < fixed-1 {
			return nil, fmt.Errorf("invokedynamic %s%s: bootstrap %s.%s%s takes at least %d static arguments, site supplies %d",
				siteName, siteDesc, owner, bsmName, bsmDesc, fixed-1, len(bsm.Args))
		}
	} else if len(bsm.Args) != fixed {
		return nil, fmt.Errorf("invokedynamic %s%s: bootstrap %s.%s%s takes %d static arguments, site supplies %d",
			siteName, siteDesc, owner, bsmName, bsmDesc, fixed, len(bsm.Args))
	}
	if bsmSig.Return.Kind != classfile.Object {
		return nil, fmt.Errorf("invokedynamic %s%s: bootstrap %s.%s%s must return CallSite", siteName, siteDesc, owner, bsmName, bsmDesc)
	}
	return &genericIndySite{
		Owner: owner, BsmName: bsmName, BsmDesc: bsmDesc,
		SiteName: siteName, SiteDesc: siteDesc,
		SiteSig: siteSig, BsmSig: bsmSig,
		Args: append([]uint16(nil), bsm.Args...),
	}, nil
}

// lookupGenericIndyBootstrap verifies that a generic bootstrap resolves to a
// static method with a body.
func (w *World) lookupGenericIndyBootstrap(site *genericIndySite) (*MethodInfo, error) {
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
	return mi, nil
}

// markGenericIndy records the classes, strings and method handles referenced by
// a generic invokedynamic site so reachability keeps them alive.
func (w *World) markGenericIndy(cf *classfile.Class, site *genericIndySite, callee *MethodInfo, add func(*MethodInfo), addInit func(*ClassInfo)) {
	if callee != nil {
		add(callee)
		if callee.Owner != nil {
			addInit(callee.Owner)
		}
	}
	w.StrID(site.SiteName)
	w.StrID(site.SiteDesc)
	for _, c := range mhRuntimeClasses {
		w.mustClass(c)
	}
	// The bootstrap and the linked CallSite target use the MethodHandles
	// runtime, which resolves methods through the reflection metadata table.
	w.reflection = true
	for _, idx := range site.Args {
		switch cf.Pool.Tag(idx) {
		case classfile.TagString:
			w.StrID(cf.Pool.StringConst(idx))
		case classfile.TagClass:
			w.mustClass(cf.Pool.ClassName(idx))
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

// emitGenericIndy lowers an arbitrary invokedynamic call site to a cached
// CallSite link plus MethodHandle invocation. The bootstrap runs once per call
// site; later calls read the current target so mutable/volatile call sites keep
// their normal semantics.
func (l *lowerer) emitGenericIndy(in classfile.Instr, before, after []byte) error {
	site, err := parseGenericIndySite(l.cf, in.Idx)
	if err != nil {
		return err
	}
	if _, err := l.w.lookupGenericIndyBootstrap(site); err != nil {
		return err
	}
	if len(site.SiteSig.Params) > mhMaxInvokeArgs {
		return fmt.Errorf("invokedynamic %s: call site has %d arguments (maximum %d)",
			site.SiteName, len(site.SiteSig.Params), mhMaxInvokeArgs)
	}
	vals := l.popN(before, len(site.SiteSig.Params))
	l.setPC(in.PC)

	global := "INDY_" + mangle(l.fn.Name) + "_" + fmt.Sprint(in.PC)
	if l.w.indyGlobals == nil {
		l.w.indyGlobals = map[string]bool{}
	}
	if !l.w.indyGlobals[global] {
		l.mod.AddGlobal("@" + global + " = internal global i64 0")
		l.w.indyGlobals[global] = true
	}
	linkLabel := fmt.Sprintf("IL%d", in.PC)
	doneLabel := fmt.Sprintf("ID%d", in.PC)
	cur := l.b
	curSite := l.b.Load("i64", "@"+global)
	unlinked := l.b.Icmp("eq", "i64", curSite, "0")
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
	mt := l.callRet("i64", "jc_mt_from_desc", llvm.Arg{Type: "i64", Val: descStr},
		llvm.Arg{Type: "i64", Val: "0"})

	bargs := []string{lookup, nameStr, mt}
	fixed := len(site.BsmSig.Params) - 3
	lastParam := site.BsmSig.Params[len(site.BsmSig.Params)-1]
	vararg := lastParam.Kind == classfile.Array || (lastParam.Kind == classfile.Object && strings.HasPrefix(lastParam.Name, "["))
	convertArg := func(i int, expected classfile.Type) (string, error) {
		v, t, err := l.emitBootstrapArg(site.Args[i])
		if err != nil {
			return "", fmt.Errorf("invokedynamic %s: bootstrap argument %d: %w", site.SiteName, i, err)
		}
		if t.Kind != expected.Kind || t.Name != expected.Name {
			v, err = l.convertValue(t, expected, v)
			if err != nil {
				return "", fmt.Errorf("invokedynamic %s: bootstrap argument %d: %w", site.SiteName, i, err)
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
		// Variable-arity bootstraps collect trailing static arguments into the
		// final array parameter. The JVM only allows reference-array parameters
		// here; Object[] is the usual shape.
		if lastParam.Kind != classfile.Array && !(lastParam.Kind == classfile.Object && lastParam.Name == "[Ljava/lang/Object;") {
			return fmt.Errorf("invokedynamic %s: unsupported varargs bootstrap parameter %s", site.SiteName, lastParam.String())
		}
		if !strings.HasPrefix(lastParam.Name, "[Ljava/lang/Object;") {
			return fmt.Errorf("invokedynamic %s: unsupported varargs bootstrap parameter %s", site.SiteName, lastParam.Name)
		}
		count := len(site.Args) - prefix
		arr := l.callRet("ptr", "jc_newarray",
			llvm.Arg{Type: "ptr", Val: "@" + classSym("[Ljava/lang/Object;")},
			llvm.Arg{Type: "i32", Val: fmt.Sprint(count)},
			llvm.Arg{Type: "i32", Val: "8"})
		for i := 0; i < count; i++ {
			v, err := convertArg(prefix+i, classfile.Type{Kind: classfile.Object, Name: "java/lang/Object"})
			if err != nil {
				return err
			}
			p := l.b.GEP1("i8", arr, fmt.Sprint(arrayHeaderSize+i*8))
			l.storeVal(p, v)
		}
		bargs = append(bargs, l.fromPtr(arr))
	}
	linkInstr := classfile.Instr{Op: classfile.OpInvokestatic, PC: in.PC}
	res, haveRes, err := l.callInvoke(linkInstr, site.Owner, site.BsmName, site.BsmDesc, site.BsmSig, false, "", bargs)
	if err != nil {
		return err
	}
	if !haveRes {
		return fmt.Errorf("invokedynamic %s: bootstrap %s.%s returned no CallSite", site.SiteName, site.Owner, site.BsmName)
	}
	l.b.Store("i64", res, "@"+global)
	l.b.Br(doneLabel)

	done := l.fn.Block(doneLabel)
	l.b = done
	linked := l.b.Load("i64", "@"+global)
	target := l.callRet("i64", "jc_callsite_get_target", llvm.Arg{Type: "i64", Val: linked})
	callArgs := []llvm.Arg{{Type: "i64", Val: target}}
	for _, v := range vals {
		callArgs = append(callArgs, llvm.Arg{Type: "i64", Val: v})
	}
	for len(callArgs) < 1+mhMaxInvokeArgs {
		callArgs = append(callArgs, llvm.Arg{Type: "i64", Val: "0"})
	}
	callArgs = append(callArgs,
		llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", l.w.RawID(site.SiteDesc))},
		llvm.Arg{Type: "i32", Val: "1"})
	out := l.callRet("i64", "jc_mh_invoke", callArgs...)
	if site.SiteSig.Return.Kind != classfile.Void {
		l.push(after, out)
	}
	return nil
}
