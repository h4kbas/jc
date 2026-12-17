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
			})
		}
	}
	if len(ifaces) == 0 {
		return
	}
	w.ProxyCandidates = append([]proxyCandidate(nil), candidates...)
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
		SynFields: []SynField{{Name: "handler", Desc: "J"}, {Name: "ifaces", Desc: "J"}},
		Fields:    map[string]int{"handler J": objectHeaderSize, "ifaces J": objectHeaderSize + 8},
		Statics:   map[string]*StaticField{},
		Methods:   map[string]*MethodInfo{},
		Slots:     map[string]int{},
		Size:      objectHeaderSize + 16,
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
	self := l.asObj("%a0")
	meth := l.callRet("i64", "jc_proxy_method_at", llvm.Arg{Type: "i64", Val: "%a0"},
		llvm.Arg{Type: "i32", Val: fmt.Sprint(pm.index)})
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
		fmt.Fprintf(&sb, "%%jc_proxy_method { ptr @%s, ptr @raw.%d, ptr @raw.%d, i32 %d, i32 %d }",
			classSym(pm.iface.Name), w.RawID(pm.name), w.RawID(pm.desc), pm.access|classfile.AccPublic, pm.pcount+1)
	}
	sb.WriteString("]")
	m.AddGlobal(sb.String())
	return "@jc_proxy_methods", len(w.ProxyMethods)
}

// EmitProxyCandidates emits metadata for every interface method declaration in
// the world. The runtime selects the reflective Method from the interfaces
// actually requested by Proxy.newProxyInstance.
func (w *World) EmitProxyCandidates(m *llvm.Module) (string, int) {
	if len(w.ProxyCandidates) == 0 {
		return "", 0
	}
	var sb strings.Builder
	fmt.Fprintf(&sb, "@jc_proxy_candidates = internal global [%d x %%jc_proxy_method] [", len(w.ProxyCandidates))
	for i, c := range w.ProxyCandidates {
		if i > 0 {
			sb.WriteString(", ")
		}
		ps, _ := splitDescriptorMethod(c.desc)
		fmt.Fprintf(&sb, "%%jc_proxy_method { ptr @%s, ptr @raw.%d, ptr @raw.%d, i32 %d, i32 %d }",
			classSym(c.iface.Name), w.RawID(c.name), w.RawID(c.desc), c.access|classfile.AccPublic, len(ps)+1)
	}
	sb.WriteString("]")
	m.AddGlobal(sb.String())
	return "@jc_proxy_candidates", len(w.ProxyCandidates)
}
