package compile

import (
	"fmt"
	"sort"
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
	"github.com/h4kbas/jc/internal/llvm"
)

// proxyMethod is one concrete method implementation of the generated proxy
// template class. Proxy.newProxyInstance resolves to a runtime class that
// shares these bodies while implementing only the requested interfaces.
type proxyMethod struct {
	iface  *ClassInfo
	name   string
	desc   string
	sym    string
	sig    classfile.MethodSig
	access uint16
	pcount int
	index  int
}

// proxyMethodDecl is one Method declaration visible through a proxy interface
// (or java.lang.Object). The runtime uses these entries to choose the Method
// passed to the invocation handler and to forward annotations.
type proxyMethodDecl struct {
	owner      *ClassInfo
	name       string
	desc       string
	access     uint16
	pcount     int
	exceptions []string
}

// proxyIfaceMethods lists the effective public methods of one interface in
// declaration/resolution order. indices refer to World.ProxyDecls.
type proxyIfaceMethods struct {
	iface    *ClassInfo
	indices  []int
	resolved []int
}

func interfaceDeclaredMethods(ci *ClassInfo) []proxyMethodDecl {
	var out []proxyMethodDecl
	if ci == nil {
		return out
	}
	if ci.CF != nil {
		for _, m := range ci.CF.Methods {
			if m.AccessFlags&(classfile.AccStatic|classfile.AccPrivate) != 0 {
				continue
			}
			if m.Name == "<clinit>" || m.Name == "<init>" {
				continue
			}
			sig, err := classfile.ParseMethodSig(m.Descriptor)
			if err != nil {
				continue
			}
			out = append(out, proxyMethodDecl{owner: ci, name: m.Name, desc: m.Descriptor,
				access: m.AccessFlags, pcount: 1 + len(sig.Params),
				exceptions: append([]string(nil), m.Exceptions...)})
		}
		return out
	}
	keys := make([]string, 0, len(ci.Methods))
	for key := range ci.Methods {
		keys = append(keys, key)
	}
	sort.Strings(keys)
	for _, key := range keys {
		m := ci.Methods[key]
		if m == nil || m.Static || m.Name == "<clinit>" || m.Name == "<init>" {
			continue
		}
		if m.Desc == "" || !ci.IsIface {
			continue
		}
		sig, err := classfile.ParseMethodSig(m.Desc)
		if err != nil {
			continue
		}
		out = append(out, proxyMethodDecl{owner: ci, name: m.Name, desc: m.Desc,
			access: classfile.AccPublic | classfile.AccAbstract, pcount: 1 + len(sig.Params),
			exceptions: append([]string(nil), m.Exceptions...)})
	}
	return out
}

// buildProxyClass creates the shared jc/Proxy template class used for runtime
// proxy variants. Its methods dispatch to the InvocationHandler in field 0.
func (w *World) buildProxyClass() {
	obj := w.mustClass("java/lang/Object")
	proxyBase := w.mustClass("java/lang/reflect/Proxy")
	if proxyBase == nil {
		proxyBase = obj
	}
	w.mustClass("java/lang/reflect/InvocationHandler")
	w.mustClass("java/lang/reflect/Method")
	w.mustClass("[Ljava/lang/Object;")
	w.mustClass("java/lang/reflect/UndeclaredThrowableException")

	var ifaces []*ClassInfo
	for _, name := range w.Order {
		ci := w.Classes[name]
		if ci == nil || !ci.IsIface || ci.IsArray {
			continue
		}
		ifaces = append(ifaces, ci)
	}

	// Object methods precede all interface methods, matching JDK Proxy.
	decls := []proxyMethodDecl{
		{owner: obj, name: "hashCode", desc: "()I", access: classfile.AccPublic | classfile.AccNative, pcount: 1},
		{owner: obj, name: "equals", desc: "(Ljava/lang/Object;)Z", access: classfile.AccPublic, pcount: 2},
		{owner: obj, name: "toString", desc: "()Ljava/lang/String;", access: classfile.AccPublic, pcount: 1},
	}
	declIndex := map[string]int{}
	addDecl := func(owner *ClassInfo, m proxyMethodDecl) int {
		key := owner.Name + "|" + m.name + m.desc
		if idx, ok := declIndex[key]; ok {
			return idx
		}
		idx := len(decls)
		m.owner = owner
		decls = append(decls, m)
		declIndex[key] = idx
		return idx
	}
	for i, m := range decls {
		declIndex[m.owner.Name+"|"+m.name+m.desc] = i
	}

	var methods []*proxyMethod
	implIndex := map[string]int{}
	addImpl := func(owner *ClassInfo, name, desc string, access uint16) *proxyMethod {
		key := name + "|" + desc
		if idx, ok := implIndex[key]; ok {
			return methods[idx]
		}
		sig, err := classfile.ParseMethodSig(desc)
		if err != nil {
			return nil
		}
		pm := &proxyMethod{iface: owner, name: name, desc: desc, sig: sig,
			access: access, pcount: len(sig.Params), index: len(methods)}
		methods = append(methods, pm)
		implIndex[key] = pm.index
		return pm
	}
	addImpl(obj, "hashCode", "()I", classfile.AccPublic|classfile.AccNative)
	addImpl(obj, "equals", "(Ljava/lang/Object;)Z", classfile.AccPublic)
	addImpl(obj, "toString", "()Ljava/lang/String;", classfile.AccPublic)

	// Record every declared interface method (for duplicate-resolution and
	// annotation forwarding) and create one shared body per signature.
	declaredByIface := map[*ClassInfo][]proxyMethodDecl{}
	for _, ci := range ifaces {
		declared := interfaceDeclaredMethods(ci)
		declaredByIface[ci] = declared
		for _, m := range declared {
			addDecl(ci, m)
			addImpl(ci, m.name, m.desc, m.access)
		}
	}

	// Build each interface's effective public method list. Subinterface
	// declarations shadow inherited declarations with the same descriptor.
	var pifaces []proxyIfaceMethods
	for _, ci := range ifaces {
		seenIface := map[string]bool{}
		seenSig := map[string]bool{}
		var idxs []int
		var walk func(*ClassInfo)
		walk = func(c *ClassInfo) {
			if c == nil || seenIface[c.Name] {
				return
			}
			seenIface[c.Name] = true
			for _, m := range declaredByIface[c] {
				key := m.name + m.desc
				if seenSig[key] {
					continue
				}
				seenSig[key] = true
				idxs = append(idxs, addDecl(c, m))
			}
			for _, in := range c.Ifaces {
				walk(in)
			}
		}
		walk(ci)
		pifaces = append(pifaces, proxyIfaceMethods{iface: ci, indices: idxs})
	}
	// Index declarations by short signature once so method resolution only
	// examines declarations with the same name and parameter list.
	declsByShort := map[string][]int{}
	for i := range decls {
		key := proxyShortSignature(decls[i].name, decls[i].desc)
		declsByShort[key] = append(declsByShort[key], i)
	}
	for i := range pifaces {
		pi := &pifaces[i]
		depths := ifaceDepths(pi.iface)
		pi.resolved = make([]int, len(pi.indices))
		for j, di := range pi.indices {
			m := decls[di]
			key := proxyShortSignature(m.name, m.desc)
			r := w.resolveIfaceGetMethod(decls, declsByShort[key], depths)
			if r < 0 {
				r = di
			}
			pi.resolved[j] = r
		}
	}
	for _, d := range decls {
		for _, ex := range d.exceptions {
			w.mustClass(ex)
		}
	}
	pc := &ClassInfo{
		Name: "jc/Proxy", Synthetic: true, Sup: proxyBase, Ifaces: ifaces,
		SynFields: []SynField{{Name: "handler", Desc: "J"}},
		Fields:    map[string]int{"handler J": objectHeaderSize},
		Statics:   map[string]*StaticField{},
		Methods:   map[string]*MethodInfo{},
		Slots:     map[string]int{},
		Size:      objectHeaderSize + 8,
	}
	for _, pm := range methods {
		pm.sym = fmt.Sprintf("PXM_%d", pm.index)
		pc.Methods[pm.name+pm.desc] = &MethodInfo{
			Owner: pc, Name: pm.name, Desc: pm.desc, Sig: pm.sig, Sym: pm.sym,
		}
	}
	if _, exists := w.Classes["jc/Proxy"]; !exists {
		w.Order = append(w.Order, "jc/Proxy")
	}
	w.Classes["jc/Proxy"] = pc
	w.ProxyClass = pc
	w.ProxyMethods = methods
	w.ProxyDecls = decls
	w.ProxyIfaces = pifaces
}

// EmitProxyBodies emits one method per proxied method signature.
func (w *World) EmitProxyBodies(m *llvm.Module) error {
	for _, pm := range w.ProxyMethods {
		if err := w.emitProxyBody(m, pm); err != nil {
			return err
		}
	}
	return nil
}

func proxyPrimitiveKind(desc string) int32 {
	if desc == "" {
		return 0
	}
	switch desc[0] {
	case 'Z':
		return 1
	case 'B':
		return 2
	case 'C':
		return 3
	case 'S':
		return 4
	case 'I':
		return 5
	case 'J':
		return 6
	case 'F':
		return 7
	case 'D':
		return 8
	}
	return 0
}

func (w *World) emitProxyBody(m *llvm.Module, pm *proxyMethod) error {
	ret := "i64"
	if pm.sig.Return.Kind == classfile.Void {
		ret = "void"
	}
	params := []llvm.Arg{{Type: "i64"}}
	for range pm.sig.Params {
		params = append(params, llvm.Arg{Type: "i64"})
	}
	fn := m.Function(pm.sym, ret, params)
	b := fn.Cur()
	l := &lowerer{w: w, ci: w.ProxyClass, fn: fn, mod: m, b: b}

	argsVal := llvm.Arg{Type: "i64", Val: "0"}
	if len(pm.sig.Params) > 0 {
		objClass := w.mustClass("[Ljava/lang/Object;")
		if objClass == nil {
			return fmt.Errorf("proxy: [Ljava/lang/Object; is not loaded")
		}
		argsArr := l.callRet("ptr", "jc_newarray", llvm.Arg{Type: "ptr", Val: "@" + classSym("[Ljava/lang/Object;")},
			llvm.Arg{Type: "i32", Val: fmt.Sprint(len(pm.sig.Params))}, llvm.Arg{Type: "i32", Val: "8"})
		for i, t := range pm.sig.Params {
			v := fmt.Sprintf("%%a%d", i+1)
			if isPrimitiveType(t) {
				boxed, err := w.boxValue(l, t, v)
				if err != nil {
					return err
				}
				v = boxed
			}
			p := b.GEP1("i8", argsArr, fmt.Sprint(arrayHeaderSize+i*8))
			l.storeVal(p, v)
		}
		argsVal = llvm.Arg{Type: "i64", Val: l.fromPtr(argsArr)}
	}
	meth := l.callRet("i64", "jc_proxy_method_for",
		llvm.Arg{Type: "i64", Val: "%a0"},
		llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", w.RawID(pm.name))},
		llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", w.RawID(pm.desc))})
	self := l.asObj("%a0")
	h := l.loadVal(b.GEP1("i8", self, "8"))
	hclass := b.Load("ptr", l.asObj(h))
	iface := w.mustClass("java/lang/reflect/InvocationHandler")
	if iface == nil {
		return fmt.Errorf("proxy: InvocationHandler is not loaded")
	}
	invoke := l.callRet("ptr", "jc_itab_lookup", llvm.Arg{Type: "ptr", Val: hclass},
		llvm.Arg{Type: "ptr", Val: "@" + classSym(iface.Name)},
		llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", w.RawID("invoke"))},
		llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", w.RawID("(Ljava/lang/Object;Ljava/lang/reflect/Method;[Ljava/lang/Object;)Ljava/lang/Object;"))})
	result := l.callRet("i64", "jc_proxy_invoke_handler",
		llvm.Arg{Type: "i64", Val: h}, llvm.Arg{Type: "i64", Val: "%a0"},
		llvm.Arg{Type: "i64", Val: meth}, argsVal,
		llvm.Arg{Type: "ptr", Val: invoke},
		llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", w.RawID(pm.name))},
		llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", w.RawID(pm.desc))})
	if pm.sig.Return.Kind == classfile.Void {
		b.RetVoid()
		return nil
	}
	retDesc := ""
	if i := strings.IndexByte(pm.desc, ')'); i >= 0 {
		retDesc = pm.desc[i+1:]
	}
	if isPrimitiveType(pm.sig.Return) {
		result = l.callRet("i64", "jc_proxy_return_unbox",
			llvm.Arg{Type: "i64", Val: result},
			llvm.Arg{Type: "i32", Val: fmt.Sprint(proxyPrimitiveKind(retDesc))})
	} else if ci := w.classForDesc(retDesc); ci != nil {
		result = l.callRet("i64", "jc_checkcast",
			llvm.Arg{Type: "i64", Val: result},
			llvm.Arg{Type: "ptr", Val: "@" + classSym(ci.Name)})
	}
	b.Ret("i64", result)
	return nil
}

// EmitProxyTable emits Method metadata, per-interface effective method lists
// and the implementation lookup table used by runtime proxy classes.
func (w *World) EmitProxyTable(m *llvm.Module) (methodsSym string, methodsCount int,
	ifacesSym string, ifacesCount int, implsSym string, implsCount int) {
	if len(w.ProxyDecls) == 0 {
		return "", 0, "", 0, "", 0
	}
	var sb strings.Builder
	fmt.Fprintf(&sb, "@jc_proxy_methods = internal global [%d x %%jc_proxy_method] [", len(w.ProxyDecls))
	for i, pm := range w.ProxyDecls {
		if i > 0 {
			sb.WriteString(", ")
		}
		excPtr, excCount := "ptr null", 0
		if len(pm.exceptions) > 0 {
			var eb strings.Builder
			fmt.Fprintf(&eb, "@PXE_%d = internal global [%d x ptr] [", i, len(pm.exceptions))
			for j, ex := range pm.exceptions {
				if j > 0 {
					eb.WriteString(", ")
				}
				fmt.Fprintf(&eb, "ptr @%s", classSym(ex))
			}
			eb.WriteString("]")
			m.AddGlobal(eb.String())
			excPtr = fmt.Sprintf("ptr @PXE_%d", i)
			excCount = len(pm.exceptions)
		}
		fmt.Fprintf(&sb, "%%jc_proxy_method { ptr @%s, ptr @raw.%d, ptr @raw.%d, i32 %d, i32 %d, %s, i32 %d, i32 0 }",
			classSym(pm.owner.Name), w.RawID(pm.name), w.RawID(pm.desc),
			pm.access|classfile.AccPublic, pm.pcount, excPtr, excCount)
	}
	sb.WriteString("]")
	m.AddGlobal(sb.String())

	if len(w.ProxyIfaces) > 0 {
		var ib strings.Builder
		fmt.Fprintf(&ib, "@jc_proxy_ifaces = internal global [%d x %%jc_proxy_iface] [", len(w.ProxyIfaces))
		for i, pi := range w.ProxyIfaces {
			if i > 0 {
				ib.WriteString(", ")
			}
			idxSym := "ptr null"
			resSym := "ptr null"
			if len(pi.indices) > 0 {
				idxSym = fmt.Sprintf("ptr @PXI_%d", i)
				var ab strings.Builder
				fmt.Fprintf(&ab, "@PXI_%d = internal global [%d x i32] [", i, len(pi.indices))
				for j, idx := range pi.indices {
					if j > 0 {
						ab.WriteString(", ")
					}
					fmt.Fprintf(&ab, "i32 %d", idx)
				}
				ab.WriteString("]")
				m.AddGlobal(ab.String())
				if len(pi.resolved) == len(pi.indices) {
					resSym = fmt.Sprintf("ptr @PXR_%d", i)
					var rb strings.Builder
					fmt.Fprintf(&rb, "@PXR_%d = internal global [%d x i32] [", i, len(pi.resolved))
					for j, idx := range pi.resolved {
						if j > 0 {
							rb.WriteString(", ")
						}
						fmt.Fprintf(&rb, "i32 %d", idx)
					}
					rb.WriteString("]")
					m.AddGlobal(rb.String())
				}
			}
			fmt.Fprintf(&ib, "%%jc_proxy_iface { ptr @%s, %s, i32 %d, i32 0, %s }",
				classSym(pi.iface.Name), idxSym, len(pi.indices), resSym)
		}
		ib.WriteString("]")
		m.AddGlobal(ib.String())
		ifacesSym = "@jc_proxy_ifaces"
		ifacesCount = len(w.ProxyIfaces)
	}

	if len(w.ProxyMethods) > 0 {
		var mb strings.Builder
		fmt.Fprintf(&mb, "@jc_proxy_impls = internal global [%d x %%jc_proxy_impl] [", len(w.ProxyMethods))
		for i, pm := range w.ProxyMethods {
			if i > 0 {
				mb.WriteString(", ")
			}
			fmt.Fprintf(&mb, "%%jc_proxy_impl { ptr @raw.%d, ptr @raw.%d, ptr @%s }",
				w.RawID(pm.name), w.RawID(pm.desc), pm.sym)
		}
		mb.WriteString("]")
		m.AddGlobal(mb.String())
		implsSym = "@jc_proxy_impls"
		implsCount = len(w.ProxyMethods)
	}
	return "@jc_proxy_methods", len(w.ProxyDecls), ifacesSym, ifacesCount, implsSym, implsCount
}

func proxyShortSignature(name, desc string) string {
	if i := strings.IndexByte(desc, ')'); i >= 0 {
		return name + desc[:i+1]
	}
	return name + desc
}

func proxyReturnDesc(desc string) string {
	if i := strings.IndexByte(desc, ')'); i >= 0 {
		return desc[i+1:]
	}
	return desc
}

func proxyReturnClassName(desc string) string {
	if strings.HasPrefix(desc, "L") && strings.HasSuffix(desc, ";") {
		return desc[1 : len(desc)-1]
	}
	return desc
}

func ifaceDepths(iface *ClassInfo) map[string]int {
	depths := map[string]int{}
	queue := []*ClassInfo{iface}
	depths[iface.Name] = 0
	for len(queue) > 0 {
		c := queue[0]
		queue = queue[1:]
		d := depths[c.Name]
		for _, in := range c.Ifaces {
			if in == nil {
				continue
			}
			if _, ok := depths[in.Name]; ok {
				continue
			}
			depths[in.Name] = d + 1
			queue = append(queue, in)
		}
	}
	return depths
}

// resolveIfaceGetMethod finds the declaration that Class.getMethod(name,
// parameterTypes) returns for iface: the most specific method with the same
// name and parameters in the interface hierarchy, breaking covariant bridges
// toward the narrowest return type. candidates contains declaration indices
// with matching name and parameter list.
func (w *World) resolveIfaceGetMethod(decls []proxyMethodDecl, candidates []int, depths map[string]int) int {
	best := -1
	bestDepth := 1 << 30
	bestRet := ""
	for _, i := range candidates {
		d := &decls[i]
		dep, ok := depths[d.owner.Name]
		if !ok {
			continue
		}
		ret := proxyReturnDesc(d.desc)
		choose := false
		if best < 0 || dep < bestDepth {
			choose = true
		} else if dep == bestDepth {
			cn, bn := proxyReturnClassName(ret), proxyReturnClassName(bestRet)
			if w.assignableName(cn, bn) && !w.assignableName(bn, cn) {
				choose = true
			}
		}
		if choose {
			best = i
			bestDepth = dep
			bestRet = ret
		}
	}
	return best
}
