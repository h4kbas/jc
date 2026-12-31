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

// Annotation retention values match java.lang.annotation.RetentionPolicy
// ordinals and the runtime metadata table.
const (
	retentionSource  = 0
	retentionClass   = 1
	retentionRuntime = 2
)

// recordComponentContext is an internal AnnotatedType context distinct from
// the struct-field target (0x13), because a record component and its backing
// field carry separate annotation attributes in the class file.
const recordComponentContext = 0x30

type builtinAnnoElem struct {
	name string
	desc string
}

type builtinAnnoType struct {
	elems     []builtinAnnoElem
	retention int
	container string
	inherited bool
}

var builtinAnnoTypes = map[string]builtinAnnoType{
	"java/lang/annotation/Annotation": {retention: retentionRuntime},
	"java/lang/annotation/Retention": {retention: retentionRuntime, elems: []builtinAnnoElem{
		{"value", "Ljava/lang/annotation/RetentionPolicy;"}}},
	"java/lang/annotation/Repeatable": {retention: retentionRuntime, elems: []builtinAnnoElem{
		{"value", "Ljava/lang/Class;"}}},
	"java/lang/annotation/Target": {retention: retentionRuntime, elems: []builtinAnnoElem{
		{"value", "[Ljava/lang/annotation/ElementType;"}}},
	"java/lang/annotation/Documented": {retention: retentionRuntime},
	"java/lang/annotation/Inherited":  {retention: retentionRuntime},
}

var builtinEnumNames = map[string][]string{
	"java/lang/annotation/RetentionPolicy": {"SOURCE", "CLASS", "RUNTIME"},
	"java/lang/annotation/ElementType": {
		"TYPE", "FIELD", "METHOD", "PARAMETER", "CONSTRUCTOR", "LOCAL_VARIABLE",
		"ANNOTATION_TYPE", "PACKAGE", "TYPE_PARAMETER", "TYPE_USE", "MODULE", "RECORD_COMPONENT",
	},
}

func isAnnoInterfaceName(name string) bool {
	if _, ok := builtinAnnoTypes[name]; ok {
		return true
	}
	return false
}

func builtinAnnoRetention(name string) (int, bool) {
	if def, ok := builtinAnnoTypes[name]; ok {
		return def.retention, true
	}
	return 0, false
}

func builtinAnnoRetentionExists(name string) bool {
	_, ok := builtinAnnoTypes[name]
	return ok
}

// annoVal is one annotation element value.
type annoVal struct {
	kind     byte   // B C S I J F D Z s c e @ [
	str      string // text for 's', descriptor for 'c'/'e'
	enumName string // enum constant name for 'e'
	i        int64  // primitives (bits for float/double)
	nested   *annotation
	arr      []annoVal
}

// annotation is one parsed @Annotation with its element values.
type annotation struct {
	Type  string // internal annotation class name
	Elems map[string]annoVal
}

type annoRecord struct {
	anno      annotation
	retention int
}

// annoEntity is one annotated class/method/field/record-component/parameter
// occurrence. index is the parameter index for kind 4.
type annoEntity struct {
	kind   int32 // 0 class, 1 method/ctor, 2 field, 3 record component, 4 parameter
	owner  *ClassInfo
	member string // "" for class-level
	desc   string // member descriptor, empty for class-level
	index  int32
	annos  []annoRecord
}

// typeAnnoEntity is one type-use annotation occurrence. target is the JVMS
// target_type and index is the target_info index (supertype/parameter/throws
// index, etc). path is the raw type_path entry sequence.
type typeAnnoEntity struct {
	kind      int32
	owner     *ClassInfo
	member    string
	desc      string
	target    int32
	index     int32
	path      []byte
	anno      annotation
	retention int
}

// annoInstance is one synthetic annotation class plus its element layout.
type annoInstance struct {
	Iface         *ClassInfo
	Class         *ClassInfo
	Elems         []annoElem
	Sym           int
	Method        []*MethodInfo
	Retention     int
	Container     string // repeatable container annotation internal name
	ContainerElem string
	Inherited     bool
}

type annoElem struct {
	name    string
	desc    string
	retDesc string
	typ     classfile.Type
	off     int
}

func (w *World) annoInstanceFor(iface *ClassInfo) *annoInstance {
	if ai, ok := w.annoClasses[iface.Name]; ok {
		return ai
	}
	ai := &annoInstance{Iface: iface, Retention: retentionClass}
	if iface.CF != nil {
		ai.Retention, ai.Container = annotationTypeMeta(iface.CF)
		ai.Inherited = annotationTypeInherited(iface.CF)
	} else if def, ok := builtinAnnoTypes[iface.Name]; ok {
		ai.Retention, ai.Container, ai.Inherited = def.retention, def.container, def.inherited
	}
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
	type annoMethod struct{ name, desc string }
	var methods []annoMethod
	if iface.CF != nil {
		for _, m := range iface.CF.Methods {
			methods = append(methods, annoMethod{m.Name, m.Descriptor})
		}
	} else if def, ok := builtinAnnoTypes[iface.Name]; ok {
		for _, el := range def.elems {
			methods = append(methods, annoMethod{el.name, "()" + el.desc})
		}
	}
	for _, m := range methods {
		sig, err := classfile.ParseMethodSig(m.desc)
		if err != nil || len(sig.Params) != 0 || sig.Return.Kind == classfile.Void {
			continue
		}
		retDesc := m.desc
		if i := strings.IndexByte(retDesc, ')'); i >= 0 {
			retDesc = retDesc[i+1:]
		}
		ai.Elems = append(ai.Elems, annoElem{name: m.name, desc: m.desc, retDesc: retDesc, typ: sig.Return, off: off})
		ci.Fields[m.name+m.desc] = off
		ci.SynFields = append(ci.SynFields, SynField{Name: m.name, Desc: m.desc})
		mi := &MethodInfo{Owner: ci, Name: m.name, Desc: m.desc, Sig: sig,
			Sym: fmt.Sprintf("ANM_%s_%d", mangle(iface.Name), idx)}
		ci.Methods[m.name+m.desc] = mi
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

// annotationTypeMeta reads @Retention and @Repeatable from an annotation
// interface class file. The default retention is CLASS, per the JLS.
func annotationTypeMeta(cf *classfile.Class) (retention int, container string) {
	retention = retentionClass
	data, ok := findAttrBytes(cf.Attributes, "RuntimeVisibleAnnotations")
	if !ok {
		return retention, ""
	}
	for _, a := range parseAnnotations(data, cf.Pool) {
		switch a.Type {
		case "java/lang/annotation/Retention":
			if v, ok := a.Elems["value"]; ok && v.kind == 'e' {
				switch v.enumName {
				case "RUNTIME":
					retention = retentionRuntime
				case "CLASS":
					retention = retentionClass
				case "SOURCE":
					retention = retentionSource
				}
			}
		case "java/lang/annotation/Repeatable":
			if v, ok := a.Elems["value"]; ok && v.kind == 'c' {
				container = descClassName(v.str)
			}
		}
	}
	return retention, container
}

// annotationTypeInherited reports whether an annotation interface is marked
// @Inherited (which is only meaningful for class declarations).
func annotationTypeInherited(cf *classfile.Class) bool {
	data, ok := findAttrBytes(cf.Attributes, "RuntimeVisibleAnnotations")
	if !ok {
		return false
	}
	for _, a := range parseAnnotations(data, cf.Pool) {
		if a.Type == "java/lang/annotation/Inherited" {
			return true
		}
	}
	return false
}

func descClassName(desc string) string {
	if strings.HasPrefix(desc, "L") && strings.HasSuffix(desc, ";") {
		return desc[1 : len(desc)-1]
	}
	return ""
}

// parseAnnotations decodes an annotations attribute (declaration or type).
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

// parseParameterAnnotations decodes Runtime[In]VisibleParameterAnnotations into
// one annotation slice per descriptor parameter.
func parseParameterAnnotations(data []byte, pool classfile.Pool) [][]annotation {
	if len(data) < 1 {
		return nil
	}
	n := int(data[0])
	p := 1
	out := make([][]annotation, n)
	for i := 0; i < n; i++ {
		if p+2 > len(data) {
			break
		}
		cnt := int(binary.BigEndian.Uint16(data[p:]))
		p += 2
		for j := 0; j < cnt && p+2 <= len(data); j++ {
			a, np, ok := parseAnnotation(data, p, pool)
			if !ok {
				break
			}
			p = np
			out[i] = append(out[i], a)
		}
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
		return annoVal{kind: tag, str: pool.UTF8(t), enumName: pool.UTF8(name)}, p, true
	case '@':
		nested, np, ok := parseAnnotation(data, p, pool)
		if !ok {
			return annoVal{}, np, false
		}
		return annoVal{kind: tag, nested: &nested}, np, true
	case '[':
		if p+2 > len(data) {
			return annoVal{}, p, false
		}
		n := int(binary.BigEndian.Uint16(data[p:]))
		p += 2
		arr := make([]annoVal, 0, n)
		for i := 0; i < n; i++ {
			v, np, ok := parseElementValue(data, p, pool)
			if !ok {
				return annoVal{}, np, false
			}
			arr = append(arr, v)
			p = np
		}
		return annoVal{kind: tag, arr: arr}, p, true
	}
	return annoVal{}, p, false
}

// parseTypeAnnotations decodes Runtime[In]VisibleTypeAnnotations.
func parseTypeAnnotations(data []byte, pool classfile.Pool) []typeAnnoEntity {
	if len(data) < 2 {
		return nil
	}
	n := int(binary.BigEndian.Uint16(data))
	p := 2
	var out []typeAnnoEntity
	for i := 0; i < n && p < len(data); i++ {
		target := data[p]
		p++
		var index int32
		switch target {
		case 0x00, 0x01: // class/method type parameter
			if p+1 > len(data) {
				return out
			}
			index = int32(data[p])
			p++
		case 0x10: // class extends / implements
			if p+2 > len(data) {
				return out
			}
			index = int32(binary.BigEndian.Uint16(data[p:]))
			p += 2
		case 0x11, 0x12: // type parameter bound
			if p+2 > len(data) {
				return out
			}
			index = int32(data[p])<<8 | int32(data[p+1])
			p += 2
		case 0x13, 0x14, 0x15: // field, method return, receiver
			// empty_target
		case 0x16: // formal parameter
			if p+1 > len(data) {
				return out
			}
			index = int32(data[p])
			p++
		case 0x17: // throws
			if p+2 > len(data) {
				return out
			}
			index = int32(binary.BigEndian.Uint16(data[p:]))
			p += 2
		case 0x40, 0x41, 0x42: // local variable, resource, exception parameter
			if p+2 > len(data) {
				return out
			}
			cnt := int(binary.BigEndian.Uint16(data[p:]))
			p += 2
			if p+cnt*6 > len(data) {
				return out
			}
			if cnt > 0 {
				index = int32(binary.BigEndian.Uint16(data[p+4:]))
			}
			p += cnt * 6
		case 0x43, 0x44, 0x45, 0x46, 0x47: // offset targets
			if p+2 > len(data) {
				return out
			}
			p += 2
		case 0x48, 0x49, 0x4A, 0x4B: // type argument targets
			if p+3 > len(data) {
				return out
			}
			index = int32(data[p+2])
			p += 3
		default:
			return out
		}
		if p+1 > len(data) {
			return out
		}
		plen := int(data[p])
		p++
		if p+plen*2 > len(data) {
			return out
		}
		path := append([]byte(nil), data[p:p+plen*2]...)
		p += plen * 2
		a, np, ok := parseAnnotation(data, p, pool)
		if !ok {
			return out
		}
		p = np
		out = append(out, typeAnnoEntity{target: int32(target), index: index, path: path, anno: a})
	}
	return out
}

// collectAnnotations scans every loaded class for declaration and type-use
// annotations. Both RuntimeVisible and RuntimeInvisible attributes are kept so
// retention is represented in metadata; reflection filters to RUNTIME.
func (w *World) collectAnnotations() {
	type rawDecl struct {
		kind          int32
		owner         *ClassInfo
		member, desc  string
		index         int32
		annos         []annotation
		attrRetention int
	}
	var declRaw []rawDecl
	var typeRaw []typeAnnoEntity

	order := append([]string(nil), w.Order...)
	for _, name := range order {
		ci := w.Classes[name]
		if ci == nil || ci.CF == nil {
			continue
		}
		addDeclIdx := func(kind int32, member, desc string, idx int32, attrs []classfile.Attribute) {
			for _, pair := range []struct {
				attr string
				ret  int
			}{{"RuntimeVisibleAnnotations", retentionRuntime}, {"RuntimeInvisibleAnnotations", retentionClass}} {
				data, ok := findAttrBytes(attrs, pair.attr)
				if !ok {
					continue
				}
				for _, a := range parseAnnotations(data, ci.CF.Pool) {
					declRaw = append(declRaw, rawDecl{
						kind: kind, owner: ci, member: member, desc: desc, index: idx,
						annos: []annotation{a}, attrRetention: pair.ret,
					})
				}
			}
		}
		addDecl := func(kind int32, member, desc string, attrs []classfile.Attribute) {
			addDeclIdx(kind, member, desc, 0, attrs)
		}
		addType := func(kind int32, member, desc string, attrs []classfile.Attribute, forcedTarget int32) {
			for _, pair := range []struct {
				attr string
				ret  int
			}{{"RuntimeVisibleTypeAnnotations", retentionRuntime}, {"RuntimeInvisibleTypeAnnotations", retentionClass}} {
				data, ok := findAttrBytes(attrs, pair.attr)
				if !ok {
					continue
				}
				for _, te := range parseTypeAnnotations(data, ci.CF.Pool) {
					te.kind = kind
					te.owner = ci
					te.member = member
					te.desc = desc
					if forcedTarget != 0 {
						te.target = forcedTarget
						te.index = 0
					}
					te.retention = pair.ret
					typeRaw = append(typeRaw, te)
				}
			}
		}
		addDecl(0, "", "", ci.CF.Attributes)
		addType(0, "", "", ci.CF.Attributes, 0)
		for _, m := range ci.CF.Methods {
			addDecl(1, m.Name, m.Descriptor, m.Attributes)
			addType(1, m.Name, m.Descriptor, m.Attributes, 0)
			for _, pair := range []struct {
				attr string
				ret  int
			}{{"RuntimeVisibleParameterAnnotations", retentionRuntime}, {"RuntimeInvisibleParameterAnnotations", retentionClass}} {
				data, ok := findAttrBytes(m.Attributes, pair.attr)
				if !ok {
					continue
				}
				for pi, list := range parseParameterAnnotations(data, ci.CF.Pool) {
					for _, a := range list {
						declRaw = append(declRaw, rawDecl{
							kind: 4, owner: ci, member: m.Name, desc: m.Descriptor,
							index: int32(pi), annos: []annotation{a}, attrRetention: pair.ret,
						})
					}
				}
			}
		}
		for _, f := range ci.CF.Fields {
			addDecl(2, f.Name, f.Descriptor, f.Attributes)
			addType(2, f.Name, f.Descriptor, f.Attributes, 0)
		}
		for _, rc := range ci.CF.RecordComponents {
			addDecl(3, rc.Name, rc.Descriptor, rc.Attributes)
			addType(3, rc.Name, rc.Descriptor, rc.Attributes, recordComponentContext)
		}
	}

	// Build a retention cache by reading each annotation interface class file.
	retCache := map[string]int{}
	var registerValueTypes func(ifaceName string, a annotation, seen map[string]bool)
	registerValueTypes = func(ifaceName string, a annotation, seen map[string]bool) {
		ci := w.mustClass(ifaceName)
		if ci == nil || !(isAnnoInterfaceName(ifaceName) || (ci.CF != nil && ci.CF.IsInterface())) {
			return
		}
		ai := w.annoInstanceFor(ci)
		// Ensure the annotation array class used by getAnnotationsByType exists.
		w.mustClass("[L" + ci.Name + ";")
		if seen[ifaceName] {
			return
		}
		seen[ifaceName] = true
		var walkVal func(v annoVal)
		walkVal = func(v annoVal) {
			switch v.kind {
			case 'c':
				if name := descClassName(v.str); name != "" {
					w.mustClass(name)
				} else if strings.HasPrefix(v.str, "[") {
					w.mustClass(v.str)
				}
			case 'e':
				if name := descClassName(v.str); name != "" {
					w.mustClass(name)
					if en := w.Classes[name]; en != nil {
						w.annoEnumClasses = appendUniqueClass(w.annoEnumClasses, en)
					}
				}
			case '@':
				if v.nested != nil {
					registerValueTypes(v.nested.Type, *v.nested, seen)
				}
			case '[':
				for _, item := range v.arr {
					walkVal(item)
				}
			}
		}
		for _, el := range ai.Elems {
			if v, ok := a.Elems[el.name]; ok {
				walkVal(v)
			}
			if ci.CF != nil {
				if mref := ci.CF.Method(el.name, el.desc); mref != nil {
					if d, ok := annoDefault(ci.CF, mref); ok {
						walkVal(d)
					}
				}
			}
		}
	}

	var entities []*annoEntity
	effectiveRetention := func(ifaceName string, attrRet int) (int, bool) {
		if ret, ok := builtinAnnoRetention(ifaceName); ok {
			ci := w.mustClass(ifaceName)
			if ci == nil {
				return 0, false
			}
			return ret, true
		}
		ci := w.mustClass(ifaceName)
		if ci == nil || ci.CF == nil || !ci.CF.IsInterface() {
			return 0, false
		}
		ret, cached := retCache[ifaceName]
		if !cached {
			ret, _ = annotationTypeMeta(ci.CF)
			retCache[ifaceName] = ret
		}
		return ret, true
	}

	for _, raw := range declRaw {
		a := raw.annos[0]
		ret, ok := effectiveRetention(a.Type, raw.attrRetention)
		if !ok || ret == retentionSource {
			continue
		}
		// A visible attribute is required for runtime retention; metadata still
		// records CLASS-retained annotations with their CLASS classification.
		if ret == retentionRuntime && raw.attrRetention != retentionRuntime {
			ret = retentionClass
		}
		registerValueTypes(a.Type, a, map[string]bool{})
		entities = append(entities, &annoEntity{kind: raw.kind, owner: raw.owner,
			member: raw.member, desc: raw.desc, index: raw.index,
			annos: []annoRecord{{anno: a, retention: ret}}})
	}
	// Merge declaration occurrences belonging to the same element so lookup
	// lists preserve metadata grouping per element.
	merged := map[string]*annoEntity{}
	var mergedOrder []*annoEntity
	for _, ent := range entities {
		key := fmt.Sprintf("%d|%s|%s|%s|%d", ent.kind, ent.owner.Name, ent.member, ent.desc, ent.index)
		if old, ok := merged[key]; ok {
			old.annos = append(old.annos, ent.annos...)
			continue
		}
		merged[key] = ent
		mergedOrder = append(mergedOrder, ent)
	}
	entities = mergedOrder

	var typeEntities []typeAnnoEntity
	for _, te := range typeRaw {
		ret, ok := effectiveRetention(te.anno.Type, te.retention)
		if !ok || ret == retentionSource {
			continue
		}
		if ret == retentionRuntime && te.retention != retentionRuntime {
			ret = retentionClass
		}
		registerValueTypes(te.anno.Type, te.anno, map[string]bool{})
		te.retention = ret
		typeEntities = append(typeEntities, te)
	}
	w.annoEntities = entities
	w.typeAnnoEntities = typeEntities
	w.hasAnnotations = len(entities) > 0 || len(typeEntities) > 0
}

func appendUniqueClass(list []*ClassInfo, ci *ClassInfo) []*ClassInfo {
	for _, have := range list {
		if have == ci || have.Name == ci.Name {
			return list
		}
	}
	return append(list, ci)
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

// EmitAnnoBodies emits field-returning accessors for annotation instances.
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

// EmitAnnoTable emits the annotation lookup table, annotation type metadata
// and one factory per annotation occurrence.
func (w *World) EmitAnnoTable(m *llvm.Module) (annoSym string, annoCount int, typeSym string, typeCount int) {
	type entry struct {
		kind      int32
		owner     *ClassInfo
		member    string
		desc      string
		target    int32
		index     int32
		path      []byte
		retention int
		ai        *annoInstance
		fn        string
	}
	var entries []entry
	addFactory := func(kind int32, owner *ClassInfo, member, desc string, target, index int32, path []byte, ret int, a annotation) string {
		ai := w.annoClasses[a.Type]
		if ai == nil {
			return ""
		}
		fnName := fmt.Sprintf("ANNF_%d", len(entries))
		fn := m.Function(fnName, "i64", nil)
		b := fn.Cur()
		obj := w.emitAnnoObject(b, ai, a, map[*annoInstance]bool{})
		b.Ret("i64", obj)
		entries = append(entries, entry{kind: kind, owner: owner, member: member, desc: desc,
			target: target, index: index, path: path, retention: ret, ai: ai, fn: fnName})
		return fnName
	}
	for _, ent := range w.annoEntities {
		for _, rec := range ent.annos {
			if w.annoClasses[rec.anno.Type] == nil {
				continue
			}
			addFactory(ent.kind, ent.owner, ent.member, ent.desc, -1, ent.index, nil, rec.retention, rec.anno)
		}
	}
	for _, te := range w.typeAnnoEntities {
		if w.annoClasses[te.anno.Type] == nil {
			continue
		}
		addFactory(te.kind, te.owner, te.member, te.desc, te.target, te.index, te.path, te.retention, te.anno)
	}
	if len(entries) == 0 && len(w.annoClasses) == 0 {
		return "", 0, "", 0
	}
	if len(entries) > 0 {
		var sb strings.Builder
		fmt.Fprintf(&sb, "@jc_annotations = internal global [%d x %%jc_annotation] [", len(entries))
		for i, e := range entries {
			if i > 0 {
				sb.WriteString(", ")
			}
			member := "ptr null"
			if e.member != "" {
				member = fmt.Sprintf("ptr @raw.%d", w.RawID(e.member))
			}
			desc := "ptr null"
			if e.desc != "" {
				desc = fmt.Sprintf("ptr @raw.%d", w.RawID(e.desc))
			}
			path := "ptr null"
			if len(e.path) > 0 {
				path = fmt.Sprintf("ptr @raw.%d", w.RawID(string(e.path)))
			}
			fmt.Fprintf(&sb, "%%jc_annotation { ptr @%s, %s, %s, i32 %d, i32 %d, i32 %d, i32 %d, %s, i32 %d, ptr @%s, ptr @%s }",
				classSym(e.owner.Name), member, desc, e.kind, e.target, e.index, e.retention,
				path, len(e.path), classSym(e.ai.Iface.Name), e.fn)
		}
		sb.WriteString("]")
		m.AddGlobal(sb.String())
		annoSym, annoCount = "@jc_annotations", len(entries)
	}

	// Emit metadata for every synthetic annotation interface (retention,
	// repeatable container and element layout for runtime unwrapping).
	keys := make([]string, 0, len(w.annoClasses))
	for k := range w.annoClasses {
		keys = append(keys, k)
	}
	sort.Strings(keys)
	var tb strings.Builder
	fmt.Fprintf(&tb, "@jc_anno_types = internal global [%d x %%jc_anno_type] [", len(keys))
	for i, key := range keys {
		ai := w.annoClasses[key]
		if i > 0 {
			tb.WriteString(", ")
		}
		elemsSym := "ptr null"
		if len(ai.Elems) > 0 {
			elemsSym = "ptr @" + annoElemsSym(key)
			var eb strings.Builder
			fmt.Fprintf(&eb, "@%s = internal global [%d x %%jc_anno_elem] [", annoElemsSym(key), len(ai.Elems))
			for j, el := range ai.Elems {
				if j > 0 {
					eb.WriteString(", ")
				}
				fmt.Fprintf(&eb, "%%jc_anno_elem { ptr @raw.%d, ptr @raw.%d, i32 %d, i32 0 }",
					w.RawID(el.name), w.RawID(el.retDesc), el.off)
			}
			eb.WriteString("]")
			m.AddGlobal(eb.String())
		}
		container := "ptr null"
		if ai.Container != "" {
			if ci := w.Classes[ai.Container]; ci != nil && ci.CF != nil {
				container = "ptr @" + classSym(ci.Name)
			}
		}
		flags := 0
		if ai.Inherited {
			flags |= 1
		}
		fmt.Fprintf(&tb, "%%jc_anno_type { ptr @%s, ptr @%s, %s, i32 %d, i32 %d, i32 %d, i32 0, %s }",
			classSym(ai.Iface.Name), classSym(ai.Class.Name), container, ai.Retention, flags, len(ai.Elems), elemsSym)
	}
	tb.WriteString("]")
	m.AddGlobal(tb.String())
	return annoSym, annoCount, "@jc_anno_types", len(keys)
}

func annoElemsSym(name string) string { return "ANE_" + mangle(name) }

// emitAnnoObject emits code constructing one synthetic annotation instance and
// recursively materialises nested annotations, arrays, enums and classes.
func (w *World) emitAnnoObject(b *llvm.Block, ai *annoInstance, a annotation, visiting map[*annoInstance]bool) string {
	alloc := b.Call("ptr", "@jc_alloc", llvm.Arg{Type: "ptr", Val: "@" + classSym(ai.Class.Name)})
	obj := b.Cast("ptrtoint", "ptr", "i64", alloc)
	defaults := map[string]annoVal{}
	if ai.Iface.CF != nil {
		for _, mref := range ai.Iface.CF.Methods {
			if v, ok := annoDefault(ai.Iface.CF, mref); ok {
				defaults[mref.Name] = v
			}
		}
	}
	for _, el := range ai.Elems {
		v, ok := a.Elems[el.name]
		if !ok {
			v, ok = defaults[el.name]
		}
		val := "0"
		if ok {
			val = w.emitAnnoValue(b, el.retDesc, v, visiting)
		}
		p := b.GEP1("i8", alloc, fmt.Sprint(el.off))
		b.Store("i64", val, p)
	}
	return obj
}

func (w *World) emitAnnoValue(b *llvm.Block, desc string, v annoVal, visiting map[*annoInstance]bool) string {
	switch v.kind {
	case 's':
		id := w.StrID(v.str)
		return b.Load("i64", fmt.Sprintf("@str.%d", id))
	case 'c':
		desc := v.str
		if ci := w.classForDesc(desc); ci != nil {
			return b.Cast("ptrtoint", "ptr", "i64", "@"+classSym(ci.Name))
		}
		return "0"
	case 'e':
		owner := descClassName(v.str)
		ci := w.mustClass(owner)
		if ci == nil {
			return "0"
		}
		if names, ok := builtinEnumNames[owner]; ok {
			ord := 0
			for i, n := range names {
				if n == v.enumName {
					ord = i
					break
				}
			}
			if owner == "javax/lang/model/SourceVersion" {
				return b.Call("i64", "@jc_sourceversion_const", llvm.Arg{Type: "i32", Val: fmt.Sprint(ord)})
			}
			which := 0
			if owner == "java/lang/annotation/ElementType" {
				which = 1
			}
			return b.Call("i64", "@jc_anno_enum_of", llvm.Arg{Type: "i32", Val: fmt.Sprint(which)},
				llvm.Arg{Type: "i32", Val: fmt.Sprint(ord)})
		}
		key := v.enumName + v.str
		sf := ci.Statics[key]
		if sf == nil {
			return "0"
		}
		if ci.CF != nil {
			b.CallVoid("@jc_ensure_class", llvm.Arg{Type: "ptr", Val: "@" + classSym(ci.Name)})
		}
		return b.Call("i64", "@jc_static_get_ref",
			llvm.Arg{Type: "ptr", Val: "@" + classSym(ci.Name)},
			llvm.Arg{Type: "i64", Val: "0"},
			llvm.Arg{Type: "ptr", Val: "@" + sf.Sym})
	case '@':
		if v.nested == nil {
			return "0"
		}
		nestedIface := w.mustClass(v.nested.Type)
		if nestedIface == nil || nestedIface.CF == nil {
			return "0"
		}
		ai := w.annoInstanceFor(nestedIface)
		if visiting[ai] {
			return "0"
		}
		visiting[ai] = true
		defer delete(visiting, ai)
		return w.emitAnnoObject(b, ai, *v.nested, visiting)
	case '[':
		elemDesc := strings.TrimPrefix(desc, "[")
		arrayDesc := desc
		if !strings.HasPrefix(arrayDesc, "[") {
			arrayDesc = "[" + elemDesc
		}
		ci := w.classForDesc(arrayDesc)
		if ci == nil {
			return "0"
		}
		elemSize := 8
		kind := int64(5) // JC_EL_REF
		switch elemDesc {
		case "Z":
			elemSize, kind = 1, 8
		case "B":
			elemSize, kind = 1, 0
		case "C":
			elemSize, kind = 2, 1
		case "S":
			elemSize, kind = 2, 2
		case "I":
			elemSize, kind = 4, 3
		case "J":
			elemSize, kind = 8, 4
		case "F":
			elemSize, kind = 4, 6
		case "D":
			elemSize, kind = 8, 7
		}
		arrPtr := b.Call("ptr", "@jc_newarray", llvm.Arg{Type: "ptr", Val: "@" + classSym(ci.Name)},
			llvm.Arg{Type: "i32", Val: fmt.Sprint(len(v.arr))}, llvm.Arg{Type: "i32", Val: fmt.Sprint(elemSize)})
		for i, item := range v.arr {
			val := w.emitAnnoValue(b, elemDesc, item, visiting)
			b.CallVoid("@jc_arr_store", llvm.Arg{Type: "ptr", Val: arrPtr},
				llvm.Arg{Type: "i32", Val: fmt.Sprint(i)}, llvm.Arg{Type: "i64", Val: val},
				llvm.Arg{Type: "i32", Val: fmt.Sprint(kind)})
		}
		return b.Cast("ptrtoint", "ptr", "i64", arrPtr)
	}
	return fmt.Sprint(v.i)
}

func (w *World) classForDesc(desc string) *ClassInfo {
	if strings.HasPrefix(desc, "L") && strings.HasSuffix(desc, ";") {
		return w.mustClass(desc[1 : len(desc)-1])
	}
	if strings.HasPrefix(desc, "[") {
		return w.mustClass(desc)
	}
	switch desc {
	case "Z":
		return w.mustClass("boolean")
	case "B":
		return w.mustClass("byte")
	case "C":
		return w.mustClass("char")
	case "S":
		return w.mustClass("short")
	case "I":
		return w.mustClass("int")
	case "J":
		return w.mustClass("long")
	case "F":
		return w.mustClass("float")
	case "D":
		return w.mustClass("double")
	case "V":
		return w.mustClass("void")
	}
	return nil
}

// nestedClassOwner resolves the lexical owner of a member class and whether
// the link is a non-static inner-class link (which contributes an INNER_TYPE
// step to JVMS type annotation paths). Top-level classes and classes without
// InnerClasses metadata return ok=false.
func (w *World) nestedClassOwner(name string) (outer string, inner bool, ok bool) {
	ci := w.Classes[name]
	if ci == nil {
		ci = w.mustClass(name)
	}
	if ci != nil && ci.CF != nil {
		if ic := ci.CF.InnerClass(name); ic != nil && ic.Outer != "" {
			return ic.Outer, ic.AccessFlags&classfile.AccStatic == 0, true
		}
		if ci.CF.EnclosingClass != "" && ci.CF.EnclosingClass != name {
			return ci.CF.EnclosingClass, true, true
		}
		return "", false, false
	}
	// Built-in/opaque JDK classes have no decoded class file; nested names
	// conventionally join their enclosing class with '$'.
	if i := strings.LastIndexByte(name, '$'); i > 0 {
		return name[:i], false, true
	}
	return "", false, false
}

// attachNestedOwners expands class nodes into explicit owner chains using
// class-file metadata. Descriptor-derived type trees (fields/arrays/records
// without a Signature attribute) otherwise lose nested-class ownership.
func (w *World) attachNestedOwners(n *typeNode) {
	w.attachNestedOwnersSeen(n, map[*typeNode]bool{})
}

// lexicalOwnerExists reports whether a '$'-derived enclosing class name is a
// real class (or a builtin/platform class) rather than a synthetic suffix.
func (w *World) lexicalOwnerExists(name string) bool {
	if name == "" {
		return false
	}
	if ci := w.Classes[name]; ci != nil && (ci.CF != nil || ci.IsBuiltin) {
		return true
	}
	if _, ok := builtinClass(name); ok {
		return true
	}
	if isJdkPlatformClass(name) {
		return true
	}
	if w.Loader == nil {
		return false
	}
	_, err := w.Loader.Resolve(name)
	return err == nil
}

func (w *World) attachNestedOwnersSeen(n *typeNode, seen map[*typeNode]bool) {
	if n == nil || seen[n] {
		return
	}
	seen[n] = true
	switch n.Kind {
	case typeNodeClass:
		if n.LexicalOwner != nil && !w.lexicalOwnerExists(n.LexicalOwner.Name) {
			// Generic signatures split nested names on every '$', but anonymous
			// or local classes add synthetic suffixes such as
			// Outer$method$1 whose apparent owner does not exist. Drop that
			// inferred owner and let class-file EnclosingClass metadata win.
			n.LexicalOwner = nil
		}
		if n.Owner == nil && n.LexicalOwner == nil && n.Name != "" {
			if outer, inner, ok := w.nestedClassOwner(n.Name); ok {
				owner := &typeNode{Kind: typeNodeClass, Name: outer, Desc: "L" + outer + ";"}
				w.attachNestedOwnersSeen(owner, seen)
				if inner {
					n.Owner = owner
				} else {
					n.LexicalOwner = owner
				}
			}
		}
		w.attachNestedOwnersSeen(n.Owner, seen)
		w.attachNestedOwnersSeen(n.LexicalOwner, seen)
	case typeNodeArray:
		w.attachNestedOwnersSeen(n.Elem, seen)
	case typeNodeParam:
		w.attachNestedOwnersSeen(n.Owner, seen)
		w.attachNestedOwnersSeen(n.LexicalOwner, seen)
		for _, a := range n.Args {
			w.attachNestedOwnersSeen(a, seen)
		}
	case typeNodeVar, typeNodeWildcard:
		for _, b := range n.Bounds {
			w.attachNestedOwnersSeen(b, seen)
		}
	}
}

// emitTypeTree emits one root type tree as LLVM globals and returns the node
// table symbol. Edges are stored as a flat i32 index array referenced by each
// node.
func (w *World) emitTypeTree(m *llvm.Module, root *typeNode, seq int) string {
	if root == nil {
		root = &typeNode{Kind: typeNodeClass, Name: "java/lang/Object", Desc: "Ljava/lang/Object;"}
	}
	w.attachNestedOwners(root)
	var nodes []*typeNode
	seen := map[*typeNode]int{}
	var add func(*typeNode) int
	add = func(n *typeNode) int {
		if n == nil {
			return -1
		}
		if idx, ok := seen[n]; ok {
			return idx
		}
		idx := len(nodes)
		seen[n] = idx
		nodes = append(nodes, n)
		switch n.Kind {
		case typeNodeClass:
			add(n.Owner)
			add(n.LexicalOwner)
		case typeNodeArray:
			add(n.Elem)
		case typeNodeParam:
			add(n.Owner)
			add(n.LexicalOwner)
			for _, a := range n.Args {
				add(a)
			}
		case typeNodeVar:
			for _, b := range n.Bounds {
				add(b)
			}
		case typeNodeWildcard:
			for _, b := range n.Bounds {
				add(b)
			}
		}
		return idx
	}
	add(root)
	// Build edges grouped per node: type args then bounds. Node stores starts.
	argStart := make([]int, len(nodes))
	argCount := make([]int, len(nodes))
	boundStart := make([]int, len(nodes))
	boundCount := make([]int, len(nodes))
	var edges []int
	for i, n := range nodes {
		argStart[i] = len(edges)
		if n.Kind == typeNodeParam {
			for _, a := range n.Args {
				edges = append(edges, seen[a])
				argCount[i]++
			}
		}
		boundStart[i] = len(edges)
		if n.Kind == typeNodeVar || n.Kind == typeNodeWildcard {
			for _, b := range n.Bounds {
				edges = append(edges, seen[b])
				boundCount[i]++
			}
		}
	}
	edgesSym := "ptr null"
	if len(edges) > 0 {
		edgesSym = fmt.Sprintf("ptr @jc_tedges.%d", seq)
		var eb strings.Builder
		fmt.Fprintf(&eb, "@jc_tedges.%d = internal global [%d x i32] [", seq, len(edges))
		for i, e := range edges {
			if i > 0 {
				eb.WriteString(", ")
			}
			fmt.Fprintf(&eb, "i32 %d", e)
		}
		eb.WriteString("]")
		m.AddGlobal(eb.String())
	}
	var sb strings.Builder
	fmt.Fprintf(&sb, "@jc_tnodes.%d = internal global [%d x %%jc_type_node] [", seq, len(nodes))
	for i, n := range nodes {
		if i > 0 {
			sb.WriteString(", ")
		}
		flags := 0
		if n.Kind == typeNodeWildcard && n.Lower {
			flags = 1
		} else if n.Kind == typeNodeVar {
			flags = n.BoundOffset
		}
		name := "ptr null"
		if n.Name != "" {
			name = fmt.Sprintf("ptr @raw.%d", w.RawID(n.Name))
		}
		desc := "ptr null"
		if n.Desc != "" {
			desc = fmt.Sprintf("ptr @raw.%d", w.RawID(n.Desc))
		}
		owner, comp := -1, -1
		if n.Kind == typeNodeVar {
			owner = n.ParamKind
			comp = n.ParamIndex
		} else {
			if n.Owner != nil {
				owner = seen[n.Owner]
			}
			if n.Elem != nil {
				comp = seen[n.Elem]
			} else if n.LexicalOwner != nil {
				comp = seen[n.LexicalOwner]
			}
		}
		fmt.Fprintf(&sb, "%%jc_type_node { i32 %d, i32 %d, %s, %s, %s, i32 %d, i32 %d, i32 %d, i32 %d, i32 %d, i32 %d }",
			n.Kind, flags, name, desc, edgesSym, owner, comp, argStart[i], argCount[i], boundStart[i], boundCount[i])
	}
	sb.WriteString("]")
	m.AddGlobal(sb.String())
	return fmt.Sprintf("@jc_tnodes.%d", seq)
}

// ensureAnnotatedTypeClasses loads every class referenced by the generic type
// trees so reflection can materialize Type mirrors for their metadata.
func (w *World) ensureAnnotatedTypeClasses() {
	visited := map[*typeNode]bool{}
	var visit func(*typeNode)
	visit = func(n *typeNode) {
		if n == nil || visited[n] {
			return
		}
		visited[n] = true
		w.attachNestedOwners(n)
		switch n.Kind {
		case typeNodeClass:
			if n.Name != "" && n.Name != "void" {
				w.mustClass(n.Name)
			}
			visit(n.Owner)
			visit(n.LexicalOwner)
		case typeNodeArray:
			if n.Desc != "" && n.Desc[0] == '[' {
				w.mustClass(n.Desc)
			}
			visit(n.Elem)
		case typeNodeParam:
			visit(n.Owner)
			visit(n.LexicalOwner)
			for _, a := range n.Args {
				visit(a)
			}
		case typeNodeVar:
			for _, b := range n.Bounds {
				visit(b)
			}
		case typeNodeWildcard:
			for _, b := range n.Bounds {
				visit(b)
			}
		}
	}
	for i := 0; i < len(w.Order); i++ {
		ci := w.Classes[w.Order[i]]
		if ci == nil {
			continue
		}
		cf := ci.CF
		sig := ""
		if cf != nil {
			sig = cf.Signature
		} else {
			sig = builtinClassSignatures[ci.Name]
		}
		if cf == nil && sig == "" {
			continue
		}
		var classVars map[string]typeVarInfo
		if sig != "" {
			s, ins, vars := parseClassSignature(sig)
			classVars = vars
			visit(s)
			for _, in := range ins {
				visit(in)
			}
			for _, tv := range orderedTypeVars(classVars) {
				for _, b := range tv.info.bounds {
					visit(b)
				}
			}
		}
		if cf == nil {
			continue
		}
		for _, f := range cf.Fields {
			visit(fieldTypeTree(f))
		}
		for _, rc := range cf.RecordComponents {
			visit(recordComponentTypeTree(rc))
		}
		for _, m := range cf.Methods {
			if m.Name == "<clinit>" {
				continue
			}
			mt := methodTypeTrees(m, cf.Name)
			for _, p := range mt.Params {
				visit(p)
			}
			visit(mt.Return)
			for _, t := range mt.Throws {
				visit(t)
			}
			for _, tv := range orderedTypeVars(mt.Vars) {
				for _, b := range tv.info.bounds {
					visit(b)
				}
			}
			if classVars != nil {
				for _, tv := range orderedTypeVars(classVars) {
					for _, b := range tv.info.bounds {
						visit(b)
					}
				}
			}
		}
	}
}

// EmitAnnotatedTypeTable emits AnnotatedType root metadata for classes,
// fields and methods (including generic type trees parsed from signatures).
func (w *World) EmitAnnotatedTypeTable(m *llvm.Module) (string, int) {
	type rootEntry struct {
		owner   *ClassInfo
		member  string
		desc    string
		context int32
		index   int32
		nodes   string
	}
	var roots []rootEntry
	seq := 0
	addRoot := func(ci *ClassInfo, member, desc string, context, index int32, n *typeNode) {
		sym := w.emitTypeTree(m, n, seq)
		seq++
		roots = append(roots, rootEntry{owner: ci, member: member, desc: desc, context: context, index: index, nodes: sym})
	}
	objectNode := func() *typeNode {
		return &typeNode{Kind: typeNodeClass, Name: "java/lang/Object", Desc: "Ljava/lang/Object;"}
	}
	for _, name := range w.Order {
		ci := w.Classes[name]
		if ci == nil {
			continue
		}
		cf := ci.CF
		sig := ""
		if cf != nil {
			sig = cf.Signature
		} else {
			sig = builtinClassSignatures[name]
		}
		if cf == nil && sig == "" {
			continue
		}
		var classVars map[string]typeVarInfo
		var super *typeNode
		var ifaces []*typeNode
		if sig != "" {
			s, ins, vars := parseClassSignature(sig)
			classVars = vars
			super = attachVarBounds(s, classVars, 1)
			for _, in := range ins {
				ifaces = append(ifaces, attachVarBounds(in, classVars, 1))
			}
			for _, tv := range orderedTypeVars(classVars) {
				addRoot(ci, "", "", 0x00, int32(tv.info.index),
					declVarNode(tv.name, tv.info, 1, classVars))
			}
		}
		superName := ""
		if cf != nil {
			superName = cf.SuperName
		} else if ci.Sup != nil {
			superName = ci.Sup.Name
		}
		if super == nil && superName != "" {
			super = &typeNode{Kind: typeNodeClass, Name: superName, Desc: "L" + superName + ";"}
		}
		if len(ifaces) == 0 {
			if cf != nil {
				for _, in := range cf.Interfaces {
					ifaces = append(ifaces, &typeNode{Kind: typeNodeClass, Name: in, Desc: "L" + in + ";"})
				}
			} else {
				for _, in := range ci.Ifaces {
					if in != nil {
						ifaces = append(ifaces, &typeNode{Kind: typeNodeClass, Name: in.Name, Desc: "L" + in.Name + ";"})
					}
				}
			}
		}
		isIface := ci.IsIface
		if cf != nil {
			isIface = cf.IsInterface()
		}
		if name != "java/lang/Object" && !isIface && superName != "" {
			if super == nil {
				super = objectNode()
			}
			addRoot(ci, "", "", 0x10, 65535, super)
		}
		for i, in := range ifaces {
			if in == nil {
				in = objectNode()
			}
			addRoot(ci, "", "", 0x10, int32(i), in)
		}
		if cf == nil {
			continue
		}
		for _, f := range cf.Fields {
			tree := fieldTypeTree(f)
			if classVars != nil {
				tree = attachVarBounds(tree, classVars, 1)
			}
			addRoot(ci, f.Name, f.Descriptor, 0x13, 0, tree)
		}
		for _, rc := range cf.RecordComponents {
			tree := recordComponentTypeTree(rc)
			if classVars != nil {
				tree = attachVarBounds(tree, classVars, 1)
			}
			addRoot(ci, rc.Name, rc.Descriptor, recordComponentContext, 0, tree)
		}
		for _, meth := range cf.Methods {
			if meth.Name == "<clinit>" {
				continue
			}
			mt := methodTypeTrees(meth, cf.Name)
			for _, tv := range orderedTypeVars(mt.Vars) {
				v := declVarNode(tv.name, tv.info, 2, mt.Vars)
				if classVars != nil {
					for i := range v.Bounds {
						v.Bounds[i] = attachVarBounds(v.Bounds[i], classVars, 1)
					}
				}
				addRoot(ci, meth.Name, meth.Descriptor, 0x01, int32(tv.info.index), v)
			}
			if classVars != nil {
				for i := range mt.Params {
					mt.Params[i] = attachVarBounds(mt.Params[i], classVars, 1)
				}
				if mt.Return != nil {
					mt.Return = attachVarBounds(mt.Return, classVars, 1)
				}
				for i := range mt.Throws {
					mt.Throws[i] = attachVarBounds(mt.Throws[i], classVars, 1)
				}
			}
			if mt.Return != nil {
				addRoot(ci, meth.Name, meth.Descriptor, 0x14, 0, mt.Return)
			}
			for i, p := range mt.Params {
				addRoot(ci, meth.Name, meth.Descriptor, 0x16, int32(i), p)
			}
			// Non-static methods and constructors have a receiver type; preserve
			// the declaring class's type parameters on generic classes.
			if meth.AccessFlags&classfile.AccStatic == 0 {
				addRoot(ci, meth.Name, meth.Descriptor, 0x15, 0,
					classReceiverTree(cf.Name, classVars))
			}
			throws := mt.Throws
			if len(throws) == 0 {
				for _, ex := range meth.Exceptions {
					throws = append(throws, &typeNode{Kind: typeNodeClass, Name: ex, Desc: "L" + ex + ";"})
				}
			}
			for i, ex := range throws {
				addRoot(ci, meth.Name, meth.Descriptor, 0x17, int32(i), ex)
			}
		}
	}
	if len(roots) == 0 {
		return "", 0
	}
	var sb strings.Builder
	fmt.Fprintf(&sb, "@jc_annotated_roots = internal global [%d x %%jc_annotated_root] [", len(roots))
	for i, r := range roots {
		if i > 0 {
			sb.WriteString(", ")
		}
		member := "ptr null"
		if r.member != "" {
			member = fmt.Sprintf("ptr @raw.%d", w.RawID(r.member))
		}
		desc := "ptr null"
		if r.desc != "" {
			desc = fmt.Sprintf("ptr @raw.%d", w.RawID(r.desc))
		}
		fmt.Fprintf(&sb, "%%jc_annotated_root { ptr @%s, %s, %s, i32 %d, i32 %d, ptr %s }",
			classSym(r.owner.Name), member, desc, r.context, r.index, r.nodes)
	}
	sb.WriteString("]")
	m.AddGlobal(sb.String())
	return "@jc_annotated_roots", len(roots)
}
