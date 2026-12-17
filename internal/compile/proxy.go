package compile

import (
	"fmt"
	"sort"
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
	"github.com/h4kbas/jc/internal/llvm"
)

// proxyMethod is one interface method implemented by the generated proxy
// class. Proxy.newProxyInstance is resolved at compile time to a class that
// implements every interface in the world.
type proxyMethod struct {
	iface  *ClassInfo
	name   string
	desc   string
	sym    string
	sig    classfile.MethodSig
	access uint16
	pcount int
	index  int
	// Reflection metadata passed to the InvocationHandler. For a covariant
	// generic bridge, javac declares both descriptors on the interface but
	// Class.getMethod(name, parameterTypes) resolves the most specific return
	// type, so both proxy methods expose the same reflective Method.
	metaIface  *ClassInfo
	metaDesc   string
	metaAccess uint16
}

type proxyCandidate struct {
	iface  *ClassInfo
	name   string
	desc   string
	access uint16
}

// buildProxyClass creates jc/Proxy when the world contains any interface with
// methods. Its methods dispatch to the InvocationHandler in field 0.
func (w *World) buildProxyClass() {
	seen := map[string]bool{}
	var ifaces []*ClassInfo
	var methods []*proxyMethod
	var candidates []proxyCandidate
	for _, name := range w.Order {
		ci := w.Classes[name]
		if !ci.IsIface {
			continue
		}
		var declared []struct {
			name, desc string
			access     uint16
		}
		if ci.CF != nil {
			for _, m := range ci.CF.Methods {
				if m.AccessFlags&(classfile.AccStatic) != 0 || m.Name == "<clinit>" || m.Name == "<init>" {
					continue
				}
				declared = append(declared, struct {
					name, desc string
					access     uint16
				}{m.Name, m.Descriptor, m.AccessFlags})
				candidates = append(candidates, proxyCandidate{iface: ci, name: m.Name, desc: m.Descriptor, access: m.AccessFlags})
			}
		} else {
			keys := make([]string, 0, len(ci.Methods))
			for key := range ci.Methods {
				keys = append(keys, key)
			}
			sort.Strings(keys)
			for _, key := range keys {
				declared = append(declared, struct {
					name, desc string
					access     uint16
				}{ci.Methods[key].Name, ci.Methods[key].Desc, classfile.AccPublic | classfile.AccAbstract})
				candidates = append(candidates, proxyCandidate{iface: ci, name: ci.Methods[key].Name,
					desc: ci.Methods[key].Desc, access: classfile.AccPublic | classfile.AccAbstract})
			}
		}
		if len(declared) == 0 {
			continue
		}
		ifaces = append(ifaces, ci)
		for _, m := range declared {
			key := m.name + m.desc
			if seen[key] {
				continue
			}
			sig, err := classfile.ParseMethodSig(m.desc)
			if err != nil {
				continue
			}
			seen[key] = true
			methods = append(methods, &proxyMethod{
				iface: ci, name: m.name, desc: m.desc, sig: sig,
				access: m.access, pcount: len(sig.Params), index: len(methods),
				metaIface: ci, metaDesc: m.desc, metaAccess: m.access,
			})
		}
	}
	if len(ifaces) == 0 {
		return
	}
	for _, pm := range methods {
		w.resolveProxyMethodMeta(pm, candidates)
	}
	obj := w.mustClass("java/lang/Object")
	// Proxy dispatch also covers the Object methods, matching the JDK proxy
	// contract (toString/hashCode/equals are forwarded to the handler).
	for _, om := range [][2]string{
		{"toString", "()Ljava/lang/String;"},
		{"hashCode", "()I"},
		{"equals", "(Ljava/lang/Object;)Z"},
	} {
		key := om[0] + om[1]
		if seen[key] {
			continue
		}
		sig, err := classfile.ParseMethodSig(om[1])
		if err != nil {
			continue
		}
		seen[key] = true
		methods = append(methods, &proxyMethod{
			iface: obj, name: om[0], desc: om[1], sig: sig,
			access: classfile.AccPublic, pcount: len(sig.Params), index: len(methods),
		})
	}
	pc := &ClassInfo{
		Name: "jc/Proxy", Synthetic: true, Sup: obj, Ifaces: ifaces,
		SynFields: []SynField{{Name: "handler", Desc: "J"}},
		Fields:    map[string]int{"handler J": objectHeaderSize},
		Statics:   map[string]*StaticField{},
		Methods:   map[string]*MethodInfo{},
		Slots:     map[string]int{},
		Size:      objectHeaderSize + 8,
	}
	for i, pm := range methods {
		pm.sym = fmt.Sprintf("PXM_%d", i)
		pc.Methods[pm.name+pm.desc] = &MethodInfo{
			Owner: pc, Name: pm.name, Desc: pm.desc, Sig: pm.sig, Sym: pm.sym,
		}
	}
	w.Classes["jc/Proxy"] = pc
	w.Order = append(w.Order, "jc/Proxy")
	w.mustClass("[Ljava/lang/Object;")
	w.ProxyClass = pc
	w.ProxyMethods = methods
}

// resolveProxyMethodMeta mirrors Class.getMethod(name, parameterTypes) on the
// proxied interfaces: parameter descriptors identify candidates and the most
// specific return type/declaring interface supplies the reflective Method.
func (w *World) resolveProxyMethodMeta(pm *proxyMethod, candidates []proxyCandidate) {
	paramDesc := func(desc string) string {
		ps, _ := splitDescriptorMethod(desc)
		out := "("
		for _, p := range ps {
			out += p
		}
		return out + ")"
	}
	wantParams := paramDesc(pm.desc)
	var best *proxyCandidate
	bestRet := ""
	for i := range candidates {
		c := &candidates[i]
		if c.name != pm.name || paramDesc(c.desc) != wantParams {
			continue
		}
		_, ret := splitDescriptorMethod(c.desc)
		if best == nil {
			best, bestRet = c, ret
			continue
		}
		if w.descSubtype(ret, bestRet) {
			best, bestRet = c, ret
			continue
		}
		if ret == bestRet {
			moreSpecific := c.iface.Name == best.iface.Name || ifaceExtends(c.iface, best.iface)
			lessSpecific := best.iface.Name == c.iface.Name || ifaceExtends(best.iface, c.iface)
			if moreSpecific && !lessSpecific {
				best, bestRet = c, ret
			}
		}
	}
	if best != nil {
		pm.metaIface = best.iface
		pm.metaDesc = best.desc
		pm.metaAccess = best.access
	}
}

// descSubtype reports whether descriptor a is a subtype of descriptor b for
// reference return types. Primitive and unmatched shapes are never subtypes.
func (w *World) descSubtype(a, b string) bool {
	if a == b {
		return false
	}
	if strings.HasPrefix(a, "L") && strings.HasPrefix(b, "L") {
		ca := w.mustClass(strings.TrimSuffix(strings.TrimPrefix(a, "L"), ";"))
		cb := w.mustClass(strings.TrimSuffix(strings.TrimPrefix(b, "L"), ";"))
		return w.classAssignable(ca, cb)
	}
	if strings.HasPrefix(a, "[") && strings.HasPrefix(b, "[") {
		return w.descSubtype(a[1:], b[1:])
	}
	return false
}

func (w *World) classAssignable(sub, sup *ClassInfo) bool {
	if sub == nil || sup == nil {
		return false
	}
	if sub.Name == sup.Name {
		return true
	}
	seen := map[string]bool{}
	var walk func(*ClassInfo) bool
	walk = func(c *ClassInfo) bool {
		if c == nil || seen[c.Name] {
			return false
		}
		seen[c.Name] = true
		if c.Name == sup.Name {
			return true
		}
		for _, in := range c.Ifaces {
			if walk(in) {
				return true
			}
		}
		return walk(c.Sup)
	}
	return walk(sub.Sup) || func() bool {
		for _, in := range sub.Ifaces {
			if walk(in) {
				return true
			}
		}
		return false
	}()
}

// EmitProxyBodies emits one method per proxied interface method.
func (w *World) EmitProxyBodies(m *llvm.Module) error {
	for _, pm := range w.ProxyMethods {
		if err := w.emitProxyBody(m, pm); err != nil {
			return err
		}
	}
	return nil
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
	meth := l.callRet("i64", "jc_proxy_method_at", llvm.Arg{Type: "i32", Val: fmt.Sprint(pm.index)})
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
	result := b.CallFrom("i64", invoke, "",
		llvm.Arg{Type: "i64", Val: h}, llvm.Arg{Type: "i64", Val: "%a0"},
		llvm.Arg{Type: "i64", Val: meth}, llvm.Arg{Type: "i64", Val: l.fromPtr(argsArr)})
	if pm.sig.Return.Kind == classfile.Void {
		b.RetVoid()
		return nil
	}
	if isPrimitiveType(pm.sig.Return) {
		result = l.callRet("i64", "jc_unbox", llvm.Arg{Type: "i64", Val: result})
	}
	b.Ret("i64", result)
	return nil
}

// EmitProxyTable emits the Method metadata for the proxy class.
func (w *World) EmitProxyTable(m *llvm.Module) (string, int) {
	if len(w.ProxyMethods) == 0 {
		return "", 0
	}
	var sb strings.Builder
	fmt.Fprintf(&sb, "@jc_proxy_methods = internal global [%d x %%jc_proxy_method] [", len(w.ProxyMethods))
	for i, pm := range w.ProxyMethods {
		if i > 0 {
			sb.WriteString(", ")
		}
		iface := pm.metaIface
		if iface == nil {
			iface = pm.iface
		}
		desc := pm.metaDesc
		if desc == "" {
			desc = pm.desc
		}
		access := pm.metaAccess
		if access == 0 {
			access = pm.access
		}
		fmt.Fprintf(&sb, "%%jc_proxy_method { ptr @%s, ptr @raw.%d, ptr @raw.%d, i32 %d, i32 %d }",
			classSym(iface.Name), w.RawID(pm.name), w.RawID(desc), access|classfile.AccPublic, pm.pcount+1)
	}
	sb.WriteString("]")
	m.AddGlobal(sb.String())
	return "@jc_proxy_methods", len(w.ProxyMethods)
}
