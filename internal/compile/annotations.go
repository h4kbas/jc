package compile

import (
	"encoding/binary"
	"fmt"
	"math"
	"sort"
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
	"github.com/h4kbas/jc/internal/llvm"
)

// annoVal is one annotation element value (only the constant subset).
type annoVal struct {
	kind byte   // B C S I J F D Z s c e
	str  string // for 's' and 'c'/'e' names
	i    int64  // primitives (bits for float/double)
}

// annotation is one parsed @Annotation with its element values.
type annotation struct {
	Type  string // internal annotation class name
	Elems map[string]annoVal
}

// annoEntity is one annotated class/method/field occurrence.
type annoEntity struct {
	kind   int32 // 0 class, 1 method/ctor, 2 field
	owner  *ClassInfo
	member string // "" for class-level
	annos  []annotation
}

// annoInstance is one synthetic annotation class plus its element layout.
type annoInstance struct {
	Iface  *ClassInfo
	Class  *ClassInfo
	Elems  []annoElem
	Sym    int // base index for method symbols
	Method []*MethodInfo
}

type annoElem struct {
	name string
	desc string
	typ  classfile.Type
	off  int
}

func (w *World) annoInstanceFor(iface *ClassInfo) *annoInstance {
	if ai, ok := w.annoClasses[iface.Name]; ok {
		return ai
	}
	ai := &annoInstance{Iface: iface}
	ifaceClass := w.mustClass("java/lang/annotation/Annotation")
	ci := &ClassInfo{
		Name: "jc/Anno$" + mangle(iface.Name), Synthetic: true, Sup: w.mustClass("java/lang/Object"),
		Fields:  map[string]int{},
		Statics: map[string]*StaticField{},
		Methods: map[string]*MethodInfo{},
		Slots:   map[string]int{},
	}
	if ifaceClass != nil {
		ci.Ifaces = append(ci.Ifaces, ifaceClass)
	}
	ci.Ifaces = append(ci.Ifaces, iface)
	off := objectHeaderSize
	idx := 0
	for _, m := range iface.CF.Methods {
		sig, err := classfile.ParseMethodSig(m.Descriptor)
		if err != nil || len(sig.Params) != 0 || sig.Return.Kind == classfile.Void {
			continue
		}
		ai.Elems = append(ai.Elems, annoElem{name: m.Name, desc: m.Descriptor, typ: sig.Return, off: off})
		ci.Fields[m.Name+m.Descriptor] = off
		ci.SynFields = append(ci.SynFields, SynField{Name: m.Name, Desc: m.Descriptor})
		mi := &MethodInfo{Owner: ci, Name: m.Name, Desc: m.Descriptor, Sig: sig,
			Sym: fmt.Sprintf("ANM_%s_%d", mangle(iface.Name), idx)}
		ci.Methods[m.Name+m.Descriptor] = mi
		ai.Method = append(ai.Method, mi)
		off += 8
		idx++
	}
	// annotationType() returns the annotation interface class.
	if ifaceClass != nil {
		sig, _ := classfile.ParseMethodSig("()Ljava/lang/Class;")
		mi := &MethodInfo{Owner: ci, Name: "annotationType", Desc: "()Ljava/lang/Class;", Sig: sig,
			Sym: fmt.Sprintf("ANM_%s_type", mangle(iface.Name))}
		ci.Methods["annotationType()Ljava/lang/Class;"] = mi
		ai.Method = append(ai.Method, mi)
	}
	ci.Size = off
	w.Classes[ci.Name] = ci
	w.Order = append(w.Order, ci.Name)
	ai.Class = ci
	w.annoClasses[iface.Name] = ai
	return ai
}

// parseAnnotations decodes RuntimeVisibleAnnotations attribute data.
func parseAnnotations(data []byte, pool classfile.Pool) []annotation {
	if len(data) < 2 {
		return nil
	}
	n := int(binary.BigEndian.Uint16(data))
	p := 2
	var out []annotation
	for i := 0; i < n && p+2 <= len(data); i++ {
		var ok bool
		var a annotation
		a, p, ok = parseAnnotation(data, p, pool)
		if !ok {
			break
		}
		out = append(out, a)
	}
	return out
}

func parseAnnotation(data []byte, p int, pool classfile.Pool) (annotation, int, bool) {
	a := annotation{Elems: map[string]annoVal{}}
	if p+2 > len(data) {
		return a, p, false
	}
	typeIdx := binary.BigEndian.Uint16(data[p:])
	p += 2
	// The annotation type is a field descriptor such as "Lpkg/Anno;".
	a.Type = strings.TrimSuffix(strings.TrimPrefix(pool.UTF8(typeIdx), "L"), ";")
	if p+2 > len(data) {
		return a, p, false
	}
	n := int(binary.BigEndian.Uint16(data[p:]))
	p += 2
	for i := 0; i < n; i++ {
		if p+2 > len(data) {
			return a, p, false
		}
		nameIdx := binary.BigEndian.Uint16(data[p:])
		p += 2
		name := pool.UTF8(nameIdx)
		var v annoVal
		var ok bool
		v, p, ok = parseElementValue(data, p, pool)
		if !ok {
			return a, p, false
		}
		a.Elems[name] = v
	}
	return a, p, true
}

func parseElementValue(data []byte, p int, pool classfile.Pool) (annoVal, int, bool) {
	if p >= len(data) {
		return annoVal{}, p, false
	}
	tag := data[p]
	p++
	idx := func() (uint16, bool) {
		if p+2 > len(data) {
			return 0, false
		}
		v := binary.BigEndian.Uint16(data[p:])
		p += 2
		return v, true
	}
	switch tag {
	case 'Z', 'B', 'C', 'S', 'I':
		i, ok := idx()
		if !ok {
			return annoVal{}, p, false
		}
		return annoVal{kind: tag, i: int64(pool.IntConst(i))}, p, true
	case 'J':
		i, ok := idx()
		if !ok {
			return annoVal{}, p, false
		}
		return annoVal{kind: tag, i: pool.LongConst(i)}, p, true
	case 'F':
		i, ok := idx()
		if !ok {
			return annoVal{}, p, false
		}
		return annoVal{kind: tag, i: int64(math.Float32bits(pool.FloatConst(i)))}, p, true
	case 'D':
		i, ok := idx()
		if !ok {
			return annoVal{}, p, false
		}
		return annoVal{kind: tag, i: int64(math.Float64bits(pool.DoubleConst(i)))}, p, true
	case 's':
		i, ok := idx()
		if !ok {
			return annoVal{}, p, false
		}
		return annoVal{kind: tag, str: pool.UTF8(i)}, p, true
	case 'c':
		i, ok := idx()
		if !ok {
			return annoVal{}, p, false
		}
		return annoVal{kind: tag, str: pool.UTF8(i)}, p, true
	case 'e':
		t, ok := idx()
		if !ok {
			return annoVal{}, p, false
		}
		name, ok := idx()
		if !ok {
			return annoVal{}, p, false
		}
		return annoVal{kind: tag, str: pool.UTF8(t) + "." + pool.UTF8(name)}, p, true
	case '@':
		_, np, _ := parseAnnotation(data, p, pool)
		return annoVal{kind: tag}, np, true
	case '[':
		if p+2 > len(data) {
			return annoVal{}, p, false
		}
		n := int(binary.BigEndian.Uint16(data[p:]))
		p += 2
		for i := 0; i < n; i++ {
			var ok bool
			_, p, ok = parseElementValue(data, p, pool)
			if !ok {
				break
			}
		}
		return annoVal{kind: tag}, p, true
	}
	return annoVal{}, p, false
}

// collectAnnotations scans every loaded class for RuntimeVisibleAnnotations.
func (w *World) collectAnnotations() {
	var entities []*annoEntity
	for _, name := range w.Order {
		ci := w.Classes[name]
		if ci.CF == nil {
			continue
		}
		if data, ok := ci.CF.Attr("RuntimeVisibleAnnotations"); ok {
			if annos := parseAnnotations(data, ci.CF.Pool); len(annos) > 0 {
				entities = append(entities, &annoEntity{kind: 0, owner: ci, annos: annos})
			}
		}
		for _, m := range ci.CF.Methods {
			data, ok := findAttrBytes(m.Attributes, "RuntimeVisibleAnnotations")
			if !ok {
				continue
			}
			if annos := parseAnnotations(data, ci.CF.Pool); len(annos) > 0 {
				entities = append(entities, &annoEntity{kind: 1, owner: ci, member: m.Name, annos: annos})
			}
		}
		for _, f := range ci.CF.Fields {
			data, ok := findAttrBytes(f.Attributes, "RuntimeVisibleAnnotations")
			if !ok {
				continue
			}
			if annos := parseAnnotations(data, ci.CF.Pool); len(annos) > 0 {
				entities = append(entities, &annoEntity{kind: 2, owner: ci, member: f.Name, annos: annos})
			}
		}
	}
	if len(entities) == 0 {
		return
	}
	for _, ent := range entities {
		for i := range ent.annos {
			a := &ent.annos[i]
			iface := w.mustClass(a.Type)
			if iface == nil || iface.CF == nil || !iface.CF.IsInterface() {
				continue
			}
			if a.Elems == nil {
				a.Elems = map[string]annoVal{}
			}
			w.annoInstanceFor(iface)
			for _, v := range a.Elems {
				if v.kind == 'c' && strings.HasPrefix(v.str, "L") && strings.HasSuffix(v.str, ";") {
					w.mustClass(strings.TrimSuffix(strings.TrimPrefix(v.str, "L"), ";"))
				}
			}
		}
	}
	w.annoEntities = entities
	w.hasAnnotations = true
}

func findAttrBytes(attrs []classfile.Attribute, name string) ([]byte, bool) {
	for _, a := range attrs {
		if a.Name == name {
			return a.Data, true
		}
	}
	return nil, false
}

// annoDefault reads an annotation interface method's default value.
func annoDefault(iface *classfile.Class, method *classfile.Method) (annoVal, bool) {
	data, ok := findAttrBytes(method.Attributes, "AnnotationDefault")
	if !ok || len(data) == 0 {
		return annoVal{}, false
	}
	v, _, ok := parseElementValue(data, 0, iface.Pool)
	return v, ok
}

// EmitAnnoBodies emits field-returning accessors and one factory per annotation
// occurrence, then the lookup table.
func (w *World) EmitAnnoBodies(m *llvm.Module) error {
	keys := make([]string, 0, len(w.annoClasses))
	for k := range w.annoClasses {
		keys = append(keys, k)
	}
	sort.Strings(keys)
	for _, key := range keys {
		ai := w.annoClasses[key]
		for _, mi := range ai.Method {
			ret := "i64"
			fn := m.Function(mi.Sym, ret, []llvm.Arg{{Type: "i64"}})
			b := fn.Cur()
			if mi.Name == "annotationType" {
				b.Ret("i64", b.Cast("ptrtoint", "ptr", "i64", "@"+classSym(ai.Iface.Name)))
				continue
			}
			off := ai.Class.Fields[mi.Name+mi.Desc]
			p := b.GEP1("i8", b.Cast("inttoptr", "i64", "ptr", "%a0"), fmt.Sprint(off))
			b.Ret("i64", b.Load("i64", p))
		}
	}
	return nil
}

// EmitAnnoTable emits the annotation lookup table and its factories.
func (w *World) EmitAnnoTable(m *llvm.Module) (string, int) {
	if !w.hasAnnotations {
		return "", 0
	}
	type entry struct {
		ent *annoEntity
		ai  *annoInstance
		fn  string
	}
	var entries []entry
	for _, ent := range w.annoEntities {
		for _, a := range ent.annos {
			ai := w.annoClasses[a.Type]
			if ai == nil {
				continue
			}
			fnName := fmt.Sprintf("ANNF_%d", len(entries))
			entries = append(entries, entry{ent: ent, ai: ai, fn: fnName})
			defaults := map[string]annoVal{}
			for _, mref := range ai.Iface.CF.Methods {
				if v, ok := annoDefault(ai.Iface.CF, mref); ok {
					defaults[mref.Name] = v
				}
			}
			fn := m.Function(fnName, "i64", nil)
			b := fn.Cur()
			alloc := b.Call("ptr", "@jc_alloc", llvm.Arg{Type: "ptr", Val: "@" + classSym(ai.Class.Name)})
			obj := b.Cast("ptrtoint", "ptr", "i64", alloc)
			for _, el := range ai.Elems {
				v, ok := a.Elems[el.name]
				if !ok {
					v, ok = defaults[el.name]
				}
				val := "0"
				if ok {
					val = w.annoValueIR(b, v)
				}
				p := b.GEP1("i8", alloc, fmt.Sprint(el.off))
				b.Store("i64", val, p)
			}
			b.Ret("i64", obj)
		}
	}
	if len(entries) == 0 {
		return "", 0
	}
	var sb strings.Builder
	fmt.Fprintf(&sb, "@jc_annotations = internal global [%d x %%jc_annotation] [", len(entries))
	for i, e := range entries {
		if i > 0 {
			sb.WriteString(", ")
		}
		member := "ptr null"
		if e.ent.member != "" {
			member = fmt.Sprintf("ptr @raw.%d", w.RawID(e.ent.member))
		}
		fmt.Fprintf(&sb, "%%jc_annotation { ptr @%s, %s, i32 %d, ptr @%s, ptr @%s }",
			classSym(e.ent.owner.Name), member, e.ent.kind,
			classSym(e.ai.Iface.Name), e.fn)
	}
	sb.WriteString("]")
	m.AddGlobal(sb.String())
	return "@jc_annotations", len(entries)
}

// annoValueIR materialises one element value as an i64 SSA value.
func (w *World) annoValueIR(b *llvm.Block, v annoVal) string {
	switch v.kind {
	case 's':
		id := w.StrID(v.str)
		return b.Load("i64", fmt.Sprintf("@str.%d", id))
	case 'c':
		desc := v.str
		name := desc
		if strings.HasPrefix(desc, "L") && strings.HasSuffix(desc, ";") {
			name = desc[1 : len(desc)-1]
		} else if strings.HasPrefix(desc, "[") {
			name = desc
		}
		if ci := w.mustClass(name); ci != nil {
			return b.Cast("ptrtoint", "ptr", "i64", "@"+classSym(ci.Name))
		}
		return "0"
	}
	return fmt.Sprint(v.i)
}
