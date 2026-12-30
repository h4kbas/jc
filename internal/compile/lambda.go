package compile

import (
	"fmt"

	"github.com/h4kbas/jc/internal/classfile"
	"github.com/h4kbas/jc/internal/llvm"
)

// lambdaCallSite is one invokedynamic call site whose bootstrap is
// LambdaMetafactory.metafactory (or altMetafactory).
type lambdaCallSite struct {
	SamName   string
	SamDesc   string
	Factory   classfile.MethodSig
	InstDesc  string
	ImplKind  uint8
	ImplOwner string
	ImplName  string
	ImplDesc  string
	ImplSig   classfile.MethodSig
	SamSig    classfile.MethodSig
}

// parseLambdaSite decodes an invokedynamic entry into its LambdaMetafactory
// parts. Other bootstraps are reported to the caller.
func parseLambdaSite(cf *classfile.Class, idx uint16) (*lambdaCallSite, error) {
	bsmIdx, samName, factoryDesc := cf.Pool.InvokeDynamic(idx)
	if factoryDesc == "" {
		return nil, fmt.Errorf("invokedynamic #%d: missing call site descriptor", idx)
	}
	bsm := cf.Bootstrap(bsmIdx)
	if bsm == nil {
		return nil, fmt.Errorf("invokedynamic %s%s: bootstrap method #%d is missing", samName, factoryDesc, bsmIdx)
	}
	_, bsmOwner, bsmName, _ := cf.Pool.MethodHandle(bsm.MethodHandle)
	if bsmOwner != "java/lang/invoke/LambdaMetafactory" || (bsmName != "metafactory" && bsmName != "altMetafactory") {
		return nil, fmt.Errorf("invokedynamic %s%s: unsupported bootstrap %s.%s", samName, factoryDesc, bsmOwner, bsmName)
	}
	if len(bsm.Args) < 3 {
		return nil, fmt.Errorf("invokedynamic %s%s: bootstrap has %d arguments", samName, factoryDesc, len(bsm.Args))
	}
	site := &lambdaCallSite{SamName: samName}
	site.SamDesc = cf.Pool.MethodType(bsm.Args[0])
	site.InstDesc = cf.Pool.MethodType(bsm.Args[2])
	kind, owner, name, desc := cf.Pool.MethodHandle(bsm.Args[1])
	if site.SamDesc == "" || desc == "" {
		return nil, fmt.Errorf("invokedynamic %s%s: malformed bootstrap arguments", samName, factoryDesc)
	}
	site.ImplKind = kind
	site.ImplOwner = owner
	site.ImplName = name
	site.ImplDesc = desc
	var err error
	if site.Factory, err = classfile.ParseMethodSig(factoryDesc); err != nil {
		return nil, fmt.Errorf("invokedynamic %s%s: %w", samName, factoryDesc, err)
	}
	if site.ImplSig, err = classfile.ParseMethodSig(desc); err != nil {
		return nil, fmt.Errorf("invokedynamic %s: bad implementation descriptor: %w", name, err)
	}
	if site.SamSig, err = classfile.ParseMethodSig(site.SamDesc); err != nil {
		return nil, fmt.Errorf("invokedynamic %s: bad SAM descriptor %s: %w", samName, site.SamDesc, err)
	}
	return site, nil
}

// lambdaClassName names the synthetic closure class of one call site. The
// containing method is part of the name because different methods in the same
// class can have invokedynamic instructions at the same bytecode offset.
func lambdaClassName(owner, methodName, methodDesc string, pc int) string {
	return "jc/Lambda$" + mangle(owner) + "$" + mangle(methodName+methodDesc) + "$" + fmt.Sprint(pc)
}

func samSymFor(className string) string {
	return "LAM_" + mangle(className)
}

// lambdaClass declares the synthetic class implementing the functional
// interface of one call site.
func (w *World) lambdaClass(site *lambdaCallSite, name string, ifaceName string, capTypes []classfile.Type) (*ClassInfo, error) {
	if ci, ok := w.Classes[name]; ok {
		if ci.Synthetic {
			if _, ok := ci.Methods[site.SamName+site.SamDesc]; ok {
				return ci, nil
			}
		}
		return nil, fmt.Errorf("lambda: synthetic class %s already exists for another call site", name)
	}
	iface := w.mustClass(ifaceName)
	if iface == nil {
		return nil, fmt.Errorf("lambda: unknown interface %s", ifaceName)
	}
	obj := w.mustClass("java/lang/Object")
	ci := &ClassInfo{
		Name: name, Synthetic: true, Sup: obj,
		Ifaces:  []*ClassInfo{iface},
		Fields:  map[string]int{},
		Statics: map[string]*StaticField{},
		Methods: map[string]*MethodInfo{},
		Slots:   map[string]int{},
	}
	ci.Size = objectHeaderSize
	off := objectHeaderSize
	for i, t := range capTypes {
		key := fmt.Sprintf("cap%d %s", i, t.String())
		ci.SynFields = append(ci.SynFields, SynField{Name: fmt.Sprintf("cap%d", i), Desc: t.String()})
		ci.Fields[key] = off
		off += 8
	}
	ci.Size = off
	sam := &MethodInfo{Owner: ci, Name: site.SamName, Desc: site.SamDesc, Sig: site.SamSig, Sym: samSymFor(name)}
	ci.Methods[site.SamName+site.SamDesc] = sam
	w.Classes[name] = ci
	w.Order = append(w.Order, name)
	w.Reached[sam.Sym] = true
	w.virtualTargetCache = nil
	return ci, nil
}

// LambdaSite records everything needed to emit one synthetic SAM method.
type LambdaSite struct {
	Class      *ClassInfo
	Sam        *MethodInfo
	SamSig     classfile.MethodSig
	ImplKind   uint8
	ImplOwner  string
	ImplName   string
	ImplDesc   string
	ImplSig    classfile.MethodSig
	CapTypes   []classfile.Type
	SamParams  []classfile.Type
	ImplParams []classfile.Type
}

// EmitLambdaBody generates the bridge method that calls the lambda body with
// the captured values and the SAM arguments.
func (w *World) EmitLambdaBody(mod *llvm.Module, site *LambdaSite) error {
	if site == nil || site.Class == nil || site.Sam == nil {
		return fmt.Errorf("lambda: missing synthetic class or SAM method")
	}
	retType := "i64"
	if site.SamSig.Return.Kind == classfile.Void {
		retType = "void"
	}
	params := []llvm.Arg{{Type: "i64"}}
	samParamCount := len(site.SamSig.Params)
	for i := 0; i < samParamCount; i++ {
		params = append(params, llvm.Arg{Type: "i64"})
	}
	fn := mod.Function(site.Sam.Sym, retType, params)
	b := fn.Cur()
	l := &lowerer{w: w, ci: site.Class, fn: fn, mod: mod, b: b}

	objp := b.Cast("inttoptr", "i64", "ptr", "%a0")
	vals := make([]string, 0, len(site.CapTypes)+samParamCount)
	for i := range site.CapTypes {
		p := b.GEP1("i8", objp, fmt.Sprint(objectHeaderSize+i*8))
		vals = append(vals, b.Load("i64", p))
	}
	for i := 0; i < samParamCount; i++ {
		vals = append(vals, fmt.Sprintf("%%a%d", i+1))
	}

	argTypes := append(append([]classfile.Type{}, site.CapTypes...), site.SamSig.Params...)
	instance := site.ImplKind != 6 && site.ImplKind != 8
	recv := ""
	args := vals
	fromTypes := argTypes
	if instance {
		if len(vals) == 0 {
			return fmt.Errorf("lambda %s: instance method reference %s.%s%s has no receiver",
				site.Class.Name, site.ImplOwner, site.ImplName, site.ImplDesc)
		}
		recv = vals[0]
		args = vals[1:]
		fromTypes = argTypes[1:]
	}
	if len(site.ImplSig.Params) != len(args) {
		return fmt.Errorf("lambda %s: implementation %s.%s%s takes %d arguments, call site provides %d",
			site.Class.Name, site.ImplOwner, site.ImplName, site.ImplDesc, len(site.ImplSig.Params), len(args))
	}
	for i, p := range site.ImplSig.Params {
		if i >= len(fromTypes) {
			break
		}
		from := fromTypes[i]
		if isPrimitiveType(p) && !isPrimitiveType(from) {
			args[i] = b.Call("i64", "@jc_unbox", llvm.Arg{Type: "i64", Val: args[i]})
		} else if !isPrimitiveType(p) && isPrimitiveType(from) {
			boxed, err := w.boxValue(l, from, args[i])
			if err != nil {
				return err
			}
			args[i] = boxed
		} else if isPrimitiveType(p) && isPrimitiveType(from) && p.Kind != from.Kind {
			converted, err := l.convertPrimitive(from.Kind, p.Kind, args[i])
			if err != nil {
				return err
			}
			args[i] = converted
		}
	}

	var res string
	var err error
	if site.ImplKind == 8 {
		res, err = l.constructLambdaValue(site, args)
		if err != nil {
			return err
		}
	} else {
		var haveRes bool
		res, haveRes, err = l.callInvoke(classfile.Instr{Op: lambdaOpcode(site.ImplKind)},
			site.ImplOwner, site.ImplName, site.ImplDesc, site.ImplSig,
			instance, recv, args)
		if err != nil {
			return err
		}
		if !haveRes {
			res = "0"
		}
	}
	// callInvoke may terminate the current block and switch l.b (for example
	// when it emits a loader-constraint slow path), so emit the return on the
	// live block rather than the stale entry block cached above.
	if site.SamSig.Return.Kind == classfile.Void {
		l.b.RetVoid()
		return nil
	}
	if isPrimitiveType(site.ImplSig.Return) && !isPrimitiveType(site.SamSig.Return) {
		boxed, boxErr := w.boxValue(l, site.ImplSig.Return, res)
		if boxErr != nil {
			return boxErr
		}
		res = boxed
	} else if !isPrimitiveType(site.ImplSig.Return) && isPrimitiveType(site.SamSig.Return) {
		res = l.b.Call("i64", "@jc_unbox", llvm.Arg{Type: "i64", Val: res})
	} else if isPrimitiveType(site.ImplSig.Return) && isPrimitiveType(site.SamSig.Return) &&
		site.ImplSig.Return.Kind != site.SamSig.Return.Kind {
		converted, convErr := l.convertPrimitive(site.ImplSig.Return.Kind, site.SamSig.Return.Kind, res)
		if convErr != nil {
			return convErr
		}
		res = converted
	}
	l.b.Ret("i64", res)
	return nil
}

// ctorDescOf turns a constructor method-ref descriptor such as
// "(I)LThing;" into the real constructor descriptor "(I)V".
func ctorDescOf(desc string) string {
	for i := 0; i < len(desc); i++ {
		if desc[i] == ')' {
			return desc[:i+1] + "V"
		}
	}
	return desc
}

// constructLambdaValue implements REF_newInvokeSpecial method references.
func (l *lowerer) constructLambdaValue(site *LambdaSite, args []string) (string, error) {
	ctorDesc := ctorDescOf(site.ImplDesc)
	sig, err := classfile.ParseMethodSig(ctorDesc)
	if err != nil {
		return "", fmt.Errorf("lambda %s: bad constructor descriptor %s: %w", site.Class.Name, ctorDesc, err)
	}
	alloc := l.callRet("ptr", "jc_alloc", llvm.Arg{Type: "ptr", Val: "@" + classSym(site.ImplOwner)})
	obj := l.fromPtr(alloc)
	if _, _, err := l.callInvoke(classfile.Instr{Op: classfile.OpInvokespecial}, site.ImplOwner,
		"<init>", ctorDesc, sig, true, obj, args); err != nil {
		return "", err
	}
	return obj, nil
}

func lambdaOpcode(kind uint8) byte {
	switch kind {
	case 5:
		return classfile.OpInvokevirtual
	case 7:
		return classfile.OpInvokespecial
	case 9:
		return classfile.OpInvokeinterface
	}
	return classfile.OpInvokestatic
}

func (w *World) boxValue(l *lowerer, t classfile.Type, val string) (string, error) {
	box := boxClassFor(t)
	if box == "" {
		return val, nil
	}
	if w.mustClass(box) == nil {
		return "", fmt.Errorf("lambda: unknown box class %s", box)
	}
	return l.callRet("i64", "jc_box", llvm.Arg{Type: "ptr", Val: "@" + classSym(box)},
		llvm.Arg{Type: "i64", Val: val}), nil
}

func boxClassFor(t classfile.Type) string {
	switch t.Kind {
	case classfile.Boolean:
		return "java/lang/Boolean"
	case classfile.Byte:
		return "java/lang/Byte"
	case classfile.Char:
		return "java/lang/Character"
	case classfile.Short:
		return "java/lang/Short"
	case classfile.Int:
		return "java/lang/Integer"
	case classfile.Long:
		return "java/lang/Long"
	case classfile.Float:
		return "java/lang/Float"
	case classfile.Double:
		return "java/lang/Double"
	}
	return ""
}

func isPrimitiveType(t classfile.Type) bool {
	switch t.Kind {
	case classfile.Object, classfile.Array, classfile.Void:
		return false
	}
	return true
}

// emitInvokedynamic lowers a LambdaMetafactory call site to an allocation of
// the synthetic closure class plus stores of the captured values.
func (l *lowerer) emitInvokedynamic(in classfile.Instr, before, after []byte) error {
	site, err := parseLambdaSite(l.cf, in.Idx)
	if err != nil {
		return err
	}
	if site.Factory.Return.Kind != classfile.Object {
		return fmt.Errorf("invokedynamic %s: call site does not return an interface", site.SamName)
	}
	ifaceName := site.Factory.Return.Name
	capTypes := site.Factory.Params
	name := lambdaClassName(l.ci.Name, l.mi.Name, l.mi.Desc, in.PC)
	ci, err := l.w.lambdaClass(site, name, ifaceName, capTypes)
	if err != nil {
		return err
	}
	vals := l.popN(before, len(capTypes))
	l.setPC(in.PC)
	objp := l.callRet("ptr", "jc_alloc", llvm.Arg{Type: "ptr", Val: "@" + classSym(ci.Name)})
	for i := range vals {
		p := l.b.GEP1("i8", objp, fmt.Sprint(objectHeaderSize+i*8))
		l.storeVal(p, vals[i])
	}
	l.push(after, l.fromPtr(objp))
	sam := ci.Methods[site.SamName+site.SamDesc]
	if sam == nil {
		return fmt.Errorf("lambda: synthetic class %s has no SAM method %s%s", name, site.SamName, site.SamDesc)
	}
	l.w.addLambdaSite(&LambdaSite{
		Class: ci, Sam: sam,
		SamSig: site.SamSig, ImplKind: site.ImplKind, ImplOwner: site.ImplOwner,
		ImplName: site.ImplName, ImplDesc: site.ImplDesc, ImplSig: site.ImplSig,
		CapTypes: capTypes, SamParams: site.SamSig.Params, ImplParams: site.ImplSig.Params,
	})
	l.w.syntheticDirty = true
	return nil
}

// addLambdaSite registers a synthetic lambda body once. Specialized clones
// re-lower the same call site, which must reuse the existing class and body.
func (w *World) addLambdaSite(site *LambdaSite) {
	for _, existing := range w.LambdaSites {
		if existing.Class == site.Class && existing.Sam != nil && site.Sam != nil &&
			existing.Sam.Sym == site.Sam.Sym {
			return
		}
	}
	w.LambdaSites = append(w.LambdaSites, site)
}
