package compile

import (
	"fmt"
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
)

// Verification types follow JVMS 4.10.1. A long or double occupies one entry
// on the operand stack, while the locals array stores the value followed by a
// Top entry in its second slot.
type vKind uint8

const (
	vTop vKind = iota
	vInt
	vFloat
	vDouble
	vLong
	vNull
	vRef
	vUninitThis
	vUninit
	vReturn
)

type vType struct {
	kind   vKind
	name   string // internal class name or array descriptor for vRef
	offset int    // bytecode offset for vUninit
	src    string // source label for helpful NullPointerException messages
	srcRet bool   // src names a method return value rather than a source expression
}

func sameVType(a, b vType) bool {
	return a.kind == b.kind && a.name == b.name && a.offset == b.offset
}

func refType(name string) vType { return vType{kind: vRef, name: name} }

func (t vType) isCat2() bool { return t.kind == vLong || t.kind == vDouble }

func (t vType) String() string {
	switch t.kind {
	case vTop:
		return "top"
	case vInt:
		return "int"
	case vFloat:
		return "float"
	case vDouble:
		return "double"
	case vLong:
		return "long"
	case vNull:
		return "null"
	case vRef:
		return t.name
	case vUninitThis:
		return "uninitializedThis"
	case vUninit:
		return fmt.Sprintf("uninitialized(%d)", t.offset)
	case vReturn:
		return "returnAddress"
	}
	return "?"
}

func kindOfVType(t vType) byte {
	switch t.kind {
	case vInt:
		return kInt
	case vFloat:
		return kFloat
	case vLong:
		return kLong
	case vDouble:
		return kDouble
	case vNull, vRef, vUninitThis, vUninit:
		return kRef
	case vReturn:
		return kInt
	}
	return 0
}

func kindsOfStack(stack []vType) []byte {
	out := make([]byte, len(stack))
	for i, t := range stack {
		out[i] = kindOfVType(t)
	}
	return out
}

func stackSlotDepth(stack []vType) int {
	d := 0
	for _, t := range stack {
		if t.isCat2() {
			d += 2
		} else {
			d++
		}
	}
	return d
}

func typeFromDesc(t classfile.Type) (vType, error) {
	switch t.Kind {
	case classfile.Boolean, classfile.Byte, classfile.Char, classfile.Short, classfile.Int:
		return vType{kind: vInt}, nil
	case classfile.Float:
		return vType{kind: vFloat}, nil
	case classfile.Long:
		return vType{kind: vLong}, nil
	case classfile.Double:
		return vType{kind: vDouble}, nil
	case classfile.Object, classfile.Array:
		return refType(t.Name), nil
	case classfile.Void:
		return vType{kind: vTop}, nil
	}
	return vType{}, fmt.Errorf("unsupported descriptor type %v", t)
}

// typeResolver answers class-hierarchy questions needed for reference type
// checks. The compiler's World provides the complete loaded hierarchy; tests
// and standalone calls to Analyze use the local class only.
type typeResolver interface {
	assignableName(from, to string) bool
	commonSuperName(a, b string) string
}

type localResolver struct{ cf *classfile.Class }

func (r localResolver) assignableName(from, to string) bool {
	if from == to {
		return true
	}
	if to == "java/lang/Object" {
		return true
	}
	if strings.HasPrefix(from, "[") {
		if to == "java/lang/Cloneable" || to == "java/io/Serializable" {
			return true
		}
		if strings.HasPrefix(to, "[") {
			fc, fprim := arrayComponent(from)
			tc, tprim := arrayComponent(to)
			if fprim != 0 || tprim != 0 {
				return false
			}
			return r.assignableName(fc, tc)
		}
		return false
	}
	if r.cf != nil && from == r.cf.Name {
		if to == r.cf.SuperName {
			return true
		}
		for _, iface := range r.cf.Interfaces {
			if iface == to {
				return true
			}
		}
	}
	return false
}

func (r localResolver) commonSuperName(a, b string) string {
	if a == b {
		return a
	}
	if r.assignableName(a, b) {
		return b
	}
	if r.assignableName(b, a) {
		return a
	}
	if strings.HasPrefix(a, "[") && strings.HasPrefix(b, "[") {
		ac, ap := arrayComponent(a)
		bc, bp := arrayComponent(b)
		if ap == 0 && bp == 0 {
			c := r.commonSuperName(ac, bc)
			if strings.HasPrefix(c, "[") {
				return "[" + c
			}
			return "[L" + c + ";"
		}
	}
	return "java/lang/Object"
}

// arrayComponent splits an array descriptor into its component type. The
// second result is non-zero for a primitive component; otherwise the first is
// an internal class name or another array descriptor.
func arrayComponent(desc string) (string, byte) {
	if !strings.HasPrefix(desc, "[") || len(desc) < 2 {
		return desc, 0
	}
	c := desc[1:]
	if strings.HasPrefix(c, "L") && strings.HasSuffix(c, ";") {
		return c[1 : len(c)-1], 0
	}
	if strings.HasPrefix(c, "[") {
		return c, 0
	}
	return "", c[0]
}

// World implements typeResolver over the loaded closed-world hierarchy.
func (w *World) assignableName(from, to string) bool {
	if from == to {
		return true
	}
	key := from + "|" + to
	if w.assignableCache != nil {
		if v, ok := w.assignableCache[key]; ok {
			return v
		}
	} else {
		w.assignableCache = map[string]bool{}
	}
	v := w.assignableNameUncached(from, to)
	w.assignableCache[key] = v
	return v
}

func (w *World) assignableNameUncached(from, to string) bool {
	if from == "" || to == "" {
		return false
	}
	if to == "java/lang/Object" {
		return true
	}
	if strings.HasPrefix(from, "[") {
		if to == "java/lang/Cloneable" || to == "java/io/Serializable" {
			return true
		}
		if strings.HasPrefix(to, "[") {
			fc, fp := arrayComponent(from)
			tc, tp := arrayComponent(to)
			if fp != 0 || tp != 0 {
				return false
			}
			return w.assignableName(fc, tc)
		}
		return false
	}
	if strings.HasPrefix(to, "[") {
		return false
	}
	ci := w.Classes[from]
	if ci == nil || ci.Missing {
		// An unloaded or unresolved source class has an unknown hierarchy.
		// Do not reject a potentially valid subtype relation for an optional
		// dependency that is not on the classpath.
		return true
	}
	targetIface := false
	if bd, ok := builtinClass(to); ok {
		targetIface = bd.IsIface
	} else if tc := w.Classes[to]; tc != nil {
		if tc.Missing {
			// The target is an unresolved optional class; cannot rule out
			// that the source extends or implements it.
			return true
		}
		if tc.CF != nil {
			targetIface = tc.IsIface
		} else {
			targetIface = true
		}
	} else {
		// An opaque JDK stub or one referenced only in a descriptor: the
		// compiler does not have enough metadata to distinguish interfaces.
		targetIface = true
	}
	seenIface := map[string]bool{}
	var checkIface func(string)
	checkIface = func(name string) {
		if seenIface[name] {
			return
		}
		seenIface[name] = true
		ic := w.Classes[name]
		if ic == nil {
			return
		}
		for _, f := range ic.Ifaces {
			if f != nil {
				if f.Name == to {
					seenIface[to] = true
				}
				checkIface(f.Name)
			}
		}
		if ic.Sup != nil {
			if ic.Sup.Name == to {
				seenIface[to] = true
			}
			checkIface(ic.Sup.Name)
		}
		if ic.CF != nil {
			for _, n := range ic.CF.Interfaces {
				if n == to {
					seenIface[to] = true
				}
				checkIface(n)
			}
		}
	}
	incompleteIface := false
	incompleteAll := false
	for c := ci; c != nil; c = c.Sup {
		if c.Name == to {
			return true
		}
		if c.Missing {
			incompleteAll = true
		} else if c.CF == nil {
			if _, known := builtinClass(c.Name); !known {
				// Opaque JDK stub: its superclass/interface closure is unknown.
				incompleteAll = true
			} else if c.Name != "java/lang/Object" {
				// Runtime-defined builtins model only the interfaces the
				// compiler needs, not the full JDK declaration.
				incompleteIface = true
			}
		} else if c.CF.SuperName != "" && c.Sup == nil && c.CF.SuperName != "java/lang/Object" {
			// The superclass was referenced but could not be loaded (an
			// absent optional dependency). Its base hierarchy is unknown.
			incompleteAll = true
		}
		for _, f := range c.Ifaces {
			if f != nil {
				if f.Name == to {
					return true
				}
				checkIface(f.Name)
			}
		}
		if c.CF != nil {
			for _, n := range c.CF.Interfaces {
				if n == to {
					return true
				}
				ic := w.Classes[n]
				if ic == nil || ic.Missing || (ic.CF == nil && !ic.IsBuiltin) {
					// An unresolved interface base makes the interface
					// closure incomplete.
					incompleteIface = true
				}
				checkIface(n)
			}
		}
		if seenIface[to] {
			return true
		}
	}
	if incompleteAll {
		return true
	}
	if targetIface && incompleteIface {
		return true
	}
	if incompleteIface && ci.CF == nil && ci.Name != "java/lang/Object" {
		// Runtime-defined builtins use simplified Super metadata (for example
		// PrintStream is modelled as Object rather than OutputStream).
		return true
	}
	return false
}

func (w *World) commonSuperName(a, b string) string {
	if a == b {
		return a
	}
	key := a + "|" + b
	if w.commonSuperCache != nil {
		if v, ok := w.commonSuperCache[key]; ok {
			return v
		}
	} else {
		w.commonSuperCache = map[string]string{}
	}
	var out string
	ab := w.assignableName(a, b)
	ba := w.assignableName(b, a)
	if ab && ba {
		// Opaque builtins may report both directions as assignable. Pick a
		// deterministic representative so frame merging is monotone and
		// cannot oscillate between two types.
		if a < b {
			out = a
		} else {
			out = b
		}
	} else if ab {
		out = b
	} else if ba {
		out = a
	} else if strings.HasPrefix(a, "[") && strings.HasPrefix(b, "[") {
		ac, ap := arrayComponent(a)
		bc, bp := arrayComponent(b)
		if ap == 0 && bp == 0 {
			c := w.commonSuperName(ac, bc)
			if strings.HasPrefix(c, "[") {
				out = "[" + c
			} else {
				out = "[L" + c + ";"
			}
		}
	}
	if out == "" {
		out = "java/lang/Object"
	}
	w.commonSuperCache[key] = out
	return out
}

// vFrame is a verification frame. Locals in frames stored in stackMapFrames
// are unpadded: entries beyond the slice are treated as Top (unusable).
type vFrame struct {
	locals []vType
	stack  []vType
}

type stackMapEntry struct {
	pc    int
	frame *vFrame
}

type vReader struct {
	b   []byte
	pos int
}

func (r *vReader) u1() (byte, error) {
	if r.pos >= len(r.b) {
		return 0, fmt.Errorf("truncated StackMapTable")
	}
	v := r.b[r.pos]
	r.pos++
	return v, nil
}

func (r *vReader) u2() (int, error) {
	if r.pos+2 > len(r.b) {
		return 0, fmt.Errorf("truncated StackMapTable")
	}
	v := int(r.b[r.pos])<<8 | int(r.b[r.pos+1])
	r.pos += 2
	return v, nil
}

type verifier struct {
	cf        *classfile.Class
	m         *classfile.Method
	res       typeResolver
	a         *Analysis
	ins       []classfile.Instr
	index     map[int]classfile.Instr
	codeLen   int
	maxLocals int
	maxStack  int
	// typeChecking is true when the class uses StackMapTable-based
	// verification; legacy jsr/ret subroutines are only allowed otherwise.
	typeChecking bool
	sig          classfile.MethodSig
	sigReady     bool
	sigErr       error
	localPlaces  map[int]string
}

func analyze(cf *classfile.Class, m *classfile.Method, res typeResolver) (*Analysis, error) {
	if m.Code == nil {
		return nil, fmt.Errorf("%s.%s: no code", cf.Name, m.Name)
	}
	if res == nil {
		res = localResolver{cf: cf}
	}
	ins, err := classfile.Decode(m.Code.Bytes)
	if err != nil {
		return nil, fmt.Errorf("%s.%s: %w", cf.Name, m.Name, err)
	}
	a := &Analysis{
		Before: map[int][]byte{}, After: map[int][]byte{}, BeforeSrc: map[int][]string{},
		Shuf: map[int][]int{}, Pops: map[int]int{}, Pushes: map[int]int{},
		Instrs: ins, Index: map[int]classfile.Instr{},
	}
	v := &verifier{
		cf: cf, m: m, res: res, a: a, ins: ins, index: map[int]classfile.Instr{},
		codeLen: len(m.Code.Bytes), maxLocals: int(m.Code.MaxLocals), maxStack: int(m.Code.MaxStack),
	}
	for _, in := range ins {
		if _, dup := v.index[in.PC]; dup {
			return nil, fmt.Errorf("%s.%s: duplicate instruction at %d", cf.Name, m.Name, in.PC)
		}
		v.index[in.PC] = in
		a.Index[in.PC] = in
	}
	if len(ins) == 0 {
		return nil, fmt.Errorf("%s.%s: empty code", cf.Name, m.Name)
	}
	if err := v.validateExceptionTable(); err != nil {
		return nil, err
	}
	hasStackMap := false
	for _, attr := range m.Code.Attributes {
		if attr.Name == "StackMapTable" {
			hasStackMap = true
			break
		}
	}
	hasSubroutine := false
	for _, in := range ins {
		if in.Op == classfile.OpJsr || in.Op == classfile.OpJsrW ||
			(in.Wide && in.WideOp == classfile.OpRet) {
			hasSubroutine = true
			break
		}
	}
	v.typeChecking = cf.Major > 50 || (cf.Major == 50 && hasStackMap && !hasSubroutine)
	if v.typeChecking {
		if err := v.verifyTypeChecking(); err != nil {
			return nil, fmt.Errorf("%s.%s: %w", cf.Name, m.Name, err)
		}
	} else {
		if err := v.verifyLegacy(); err != nil {
			return nil, fmt.Errorf("%s.%s: %w", cf.Name, m.Name, err)
		}
	}
	return a, nil
}

func (v *verifier) methodSig() (classfile.MethodSig, error) {
	if v.sigReady {
		return v.sig, v.sigErr
	}
	v.sigReady = true
	sig, err := classfile.ParseMethodSig(v.m.Descriptor)
	if err != nil {
		v.sigErr = fmt.Errorf("bad method descriptor %q", v.m.Descriptor)
	} else {
		v.sig = sig
	}
	return v.sig, v.sigErr
}

func (v *verifier) initialFrame() (*vFrame, error) {
	sig, err := v.methodSig()
	if err != nil {
		return nil, err
	}
	locals := make([]vType, v.maxLocals)
	for i := range locals {
		locals[i] = vType{kind: vTop}
	}
	slot := 0
	if v.m.AccessFlags&classfile.AccStatic == 0 {
		if v.maxLocals < 1 {
			return nil, fmt.Errorf("max_locals %d cannot hold receiver", v.maxLocals)
		}
		if v.m.Name == "<init>" {
			locals[0] = vType{kind: vUninitThis}
		} else {
			locals[0] = refType(v.cf.Name)
		}
		slot = 1
	}
	for _, p := range sig.Params {
		t, err := typeFromDesc(p)
		if err != nil {
			return nil, err
		}
		width := 1
		if t.isCat2() {
			width = 2
		}
		if slot+width > v.maxLocals {
			return nil, fmt.Errorf("parameters need %d locals but max_locals is %d", slot+width, v.maxLocals)
		}
		locals[slot] = t
		if width == 2 {
			locals[slot+1] = vType{kind: vTop}
		}
		slot += width
	}
	return &vFrame{locals: locals}, nil
}

func (v *verifier) validateExceptionTable() error {
	entries := v.m.Code.Exceptions
	for i, e := range entries {
		start, end, handler := int(e.StartPC), int(e.EndPC), int(e.HandlerPC)
		if start >= end {
			return fmt.Errorf("exception table entry %d: handler range [%d,%d) is empty or reversed", i, start, end)
		}
		if end > v.codeLen {
			return fmt.Errorf("exception table entry %d: end_pc %d beyond code length %d", i, end, v.codeLen)
		}
		if _, ok := v.index[start]; !ok {
			return fmt.Errorf("exception table entry %d: start_pc %d is not an instruction boundary", i, start)
		}
		if end != v.codeLen {
			if _, ok := v.index[end]; !ok {
				return fmt.Errorf("exception table entry %d: end_pc %d is not an instruction boundary", i, end)
			}
		}
		if _, ok := v.index[handler]; !ok {
			return fmt.Errorf("exception table entry %d: handler_pc %d is not an instruction boundary", i, handler)
		}
		if e.CatchTypeIndex != 0 {
			if v.cf.Pool.Tag(e.CatchTypeIndex) != classfile.TagClass || e.CatchType == "" {
				return fmt.Errorf("exception table entry %d: catch_type #%d is not a class", i, e.CatchTypeIndex)
			}
			if !v.throwableType(refType(e.CatchType)) {
				return fmt.Errorf("exception table entry %d: catch_type %s is not a Throwable", i, e.CatchType)
			}
		}
	}
	return nil
}

func (v *verifier) parseStackMap(frames map[int]*vFrame) error {
	var attrData []byte
	found := false
	for _, attr := range v.m.Code.Attributes {
		if attr.Name == "StackMapTable" {
			if found {
				return fmt.Errorf("multiple StackMapTable attributes")
			}
			found = true
			attrData = attr.Data
		}
	}
	if !found {
		return nil
	}
	initial, err := v.initialUnpaddedLocals()
	if err != nil {
		return err
	}
	r := &vReader{b: attrData}
	n, err := r.u2()
	if err != nil {
		return err
	}
	prevLocals := append([]vType(nil), initial...)
	prevOffset := -1
	for i := 0; i < n; i++ {
		tag, err := r.u1()
		if err != nil {
			return err
		}
		offsetDelta := 0
		var locals []vType
		var stack []vType
		switch {
		case tag <= 63:
			offsetDelta = int(tag)
			locals = append([]vType(nil), prevLocals...)
		case tag <= 127:
			offsetDelta = int(tag - 64)
			locals = append([]vType(nil), prevLocals...)
			t, err := v.readVTI(r)
			if err != nil {
				return err
			}
			stack = append(stack, t)
		case tag == 247:
			if offsetDelta, err = r.u2(); err != nil {
				return err
			}
			locals = append([]vType(nil), prevLocals...)
			t, err := v.readVTI(r)
			if err != nil {
				return err
			}
			stack = append(stack, t)
		case tag >= 248 && tag <= 250:
			k := 251 - int(tag)
			if offsetDelta, err = r.u2(); err != nil {
				return err
			}
			var e error
			locals, e = chopLocals(prevLocals, k)
			if e != nil {
				return fmt.Errorf("frame %d: %w", i, e)
			}
		case tag == 251:
			if offsetDelta, err = r.u2(); err != nil {
				return err
			}
			locals = append([]vType(nil), prevLocals...)
		case tag >= 252 && tag <= 254:
			k := int(tag) - 251
			if offsetDelta, err = r.u2(); err != nil {
				return err
			}
			locals = append([]vType(nil), prevLocals...)
			for j := 0; j < k; j++ {
				t, err := v.readVTI(r)
				if err != nil {
					return err
				}
				locals = appendLocal(locals, t)
			}
		case tag == 255:
			if offsetDelta, err = r.u2(); err != nil {
				return err
			}
			nl, err := r.u2()
			if err != nil {
				return err
			}
			locals = nil
			for j := 0; j < nl; j++ {
				t, err := v.readVTI(r)
				if err != nil {
					return err
				}
				locals = appendLocal(locals, t)
			}
			ns, err := r.u2()
			if err != nil {
				return err
			}
			for j := 0; j < ns; j++ {
				t, err := v.readVTI(r)
				if err != nil {
					return err
				}
				stack = append(stack, t)
			}
		default:
			return fmt.Errorf("frame %d: reserved stack map frame tag %d", i, tag)
		}
		offset := offsetDelta
		if i > 0 {
			offset = prevOffset + offsetDelta + 1
		}
		prevOffset = offset
		if offset < 0 || offset >= v.codeLen {
			return fmt.Errorf("frame %d: offset %d outside code [0,%d)", i, offset, v.codeLen)
		}
		if _, ok := v.index[offset]; !ok {
			return fmt.Errorf("frame %d: offset %d is not an instruction boundary", i, offset)
		}
		if len(locals) > v.maxLocals {
			return fmt.Errorf("frame %d: locals need %d slots but max_locals is %d", i, len(locals), v.maxLocals)
		}
		if stackSlotDepth(stack) > v.maxStack {
			return fmt.Errorf("frame %d: stack depth %d exceeds max_stack %d", i, stackSlotDepth(stack), v.maxStack)
		}
		if _, dup := frames[offset]; dup {
			return fmt.Errorf("frame %d: duplicate frame at offset %d", i, offset)
		}
		frames[offset] = &vFrame{locals: locals, stack: stack}
		prevLocals = locals
	}
	if r.pos != len(r.b) {
		return fmt.Errorf("trailing bytes in StackMapTable")
	}
	return nil
}

func (v *verifier) initialUnpaddedLocals() ([]vType, error) {
	sig, err := v.methodSig()
	if err != nil {
		return nil, err
	}
	var locals []vType
	if v.m.AccessFlags&classfile.AccStatic == 0 {
		if v.m.Name == "<init>" {
			locals = append(locals, vType{kind: vUninitThis})
		} else {
			locals = append(locals, refType(v.cf.Name))
		}
	}
	for _, p := range sig.Params {
		t, err := typeFromDesc(p)
		if err != nil {
			return nil, err
		}
		locals = appendLocal(locals, t)
	}
	if len(locals) > v.maxLocals {
		return nil, fmt.Errorf("parameters need %d local slots but max_locals is %d", len(locals), v.maxLocals)
	}
	return locals, nil
}

func appendLocal(locals []vType, t vType) []vType {
	locals = append(locals, t)
	if t.isCat2() {
		locals = append(locals, vType{kind: vTop})
	}
	return locals
}

func chopLocals(locals []vType, k int) ([]vType, error) {
	out := append([]vType(nil), locals...)
	for i := 0; i < k; i++ {
		if len(out) == 0 {
			return nil, fmt.Errorf("chop_frame removes more locals than present")
		}
		if len(out) >= 2 && out[len(out)-1].kind == vTop && out[len(out)-2].isCat2() {
			out = out[:len(out)-2]
		} else {
			out = out[:len(out)-1]
		}
	}
	return out, nil
}

func (v *verifier) readVTI(r *vReader) (vType, error) {
	tag, err := r.u1()
	if err != nil {
		return vType{}, err
	}
	switch tag {
	case 0:
		return vType{kind: vTop}, nil
	case 1:
		return vType{kind: vInt}, nil
	case 2:
		return vType{kind: vFloat}, nil
	case 3:
		return vType{kind: vDouble}, nil
	case 4:
		return vType{kind: vLong}, nil
	case 5:
		return vType{kind: vNull}, nil
	case 6:
		if v.m.Name != "<init>" {
			return vType{}, fmt.Errorf("uninitializedThis in non-constructor method")
		}
		return vType{kind: vUninitThis}, nil
	case 7:
		idx, err := r.u2()
		if err != nil {
			return vType{}, err
		}
		if v.cf.Pool.Tag(uint16(idx)) != classfile.TagClass {
			return vType{}, fmt.Errorf("object verification type #%d is not a class", idx)
		}
		name := v.cf.Pool.ClassName(uint16(idx))
		if name == "" {
			return vType{}, fmt.Errorf("object verification type #%d has no class name", idx)
		}
		return refType(name), nil
	case 8:
		off, err := r.u2()
		if err != nil {
			return vType{}, err
		}
		in, ok := v.index[off]
		if !ok || in.Op != classfile.OpNew {
			return vType{}, fmt.Errorf("uninitialized verification type offset %d is not a new instruction", off)
		}
		return vType{kind: vUninit, offset: off}, nil
	default:
		return vType{}, fmt.Errorf("bad verification_type_info tag %d", tag)
	}
}

func (v *verifier) installFrame(f *vFrame) *vFrame {
	locals := make([]vType, v.maxLocals)
	for i := range locals {
		locals[i] = vType{kind: vTop}
	}
	copy(locals, f.locals)
	stack := append([]vType(nil), f.stack...)
	return &vFrame{locals: locals, stack: stack}
}

func (v *verifier) cloneFrame(f *vFrame) *vFrame {
	return &vFrame{
		locals: append([]vType(nil), f.locals...),
		stack:  append([]vType(nil), f.stack...),
	}
}

func (v *verifier) assignable(from, to vType) bool {
	if to.kind == vTop {
		return true
	}
	if from.kind == to.kind {
		switch from.kind {
		case vRef:
			return from.name == to.name || v.res.assignableName(from.name, to.name)
		case vUninit:
			return from.offset == to.offset
		default:
			return true
		}
	}
	if from.kind == vNull && to.kind == vRef {
		return true
	}
	return false
}

func (v *verifier) mergeType(a, b vType) vType {
	if sameVType(a, b) {
		if a.src != "" {
			return a
		}
		return b
	}
	if a.kind == vTop || b.kind == vTop {
		return vType{kind: vTop}
	}
	if a.kind == vNull && b.kind == vRef {
		return b
	}
	if b.kind == vNull && a.kind == vRef {
		return a
	}
	if a.kind == vRef && b.kind == vRef {
		return refType(v.res.commonSuperName(a.name, b.name))
	}
	return vType{kind: vTop}
}

func (v *verifier) assignableLocals(from *vFrame, target *vFrame, where string) error {
	for i, want := range target.locals {
		have := vType{kind: vTop}
		if i < len(from.locals) {
			have = from.locals[i]
		}
		if !v.assignable(have, want) {
			return fmt.Errorf("%s: local %d type %s is not assignable to %s", where, i, have, want)
		}
	}
	return nil
}

// assignableToFrame checks that the actual frame can flow into the declared
// or merged target frame. Trailing target locals are unconstrained (Top).
func (v *verifier) assignableToFrame(from *vFrame, target *vFrame, where string) error {
	if err := v.assignableLocals(from, target, where); err != nil {
		return err
	}
	if len(from.stack) != len(target.stack) {
		return fmt.Errorf("%s: stack depth %d does not match stack map depth %d", where, len(from.stack), len(target.stack))
	}
	for i, want := range target.stack {
		if !v.assignable(from.stack[i], want) {
			return fmt.Errorf("%s: stack[%d] type %s is not assignable to %s", where, i, from.stack[i], want)
		}
	}
	return nil
}

func (v *verifier) checkHandlerFrame(e classfile.ExceptionEntry, handler *vFrame) error {
	if handler == nil {
		return fmt.Errorf("exception handler %d has no stack map frame", e.HandlerPC)
	}
	if len(handler.stack) != 1 {
		return fmt.Errorf("exception handler %d frame has stack depth %d, want 1", e.HandlerPC, len(handler.stack))
	}
	catch := "java/lang/Throwable"
	if e.CatchType != "" {
		catch = e.CatchType
	}
	if !v.assignable(refType(catch), handler.stack[0]) {
		return fmt.Errorf("exception handler %d: catch type %s is not assignable to frame stack %s",
			e.HandlerPC, catch, handler.stack[0])
	}
	return nil
}

func (v *verifier) record(pc int, before, after *vFrame, shuf []int) error {
	if stackSlotDepth(before.stack) > v.maxStack {
		return fmt.Errorf("at pc %d: operand stack depth %d exceeds max_stack %d", pc, stackSlotDepth(before.stack), v.maxStack)
	}
	if stackSlotDepth(after.stack) > v.maxStack {
		return fmt.Errorf("at pc %d: operand stack depth %d exceeds max_stack %d", pc, stackSlotDepth(after.stack), v.maxStack)
	}
	v.a.Before[pc] = kindsOfStack(before.stack)
	v.a.After[pc] = kindsOfStack(after.stack)
	srcs := make([]string, len(before.stack))
	for i, t := range before.stack {
		if t.srcRet && t.src != "" {
			srcs[i] = `the return value of "` + t.src + `"`
		} else if t.src != "" {
			srcs[i] = `"` + t.src + `"`
		}
	}
	v.a.BeforeSrc[pc] = srcs
	v.a.Pops[pc] = len(before.stack)
	v.a.Pushes[pc] = len(after.stack)
	if len(shuf) > 0 {
		v.a.Shuf[pc] = shuf
	}
	return nil
}

func (v *verifier) verifyTypeChecking() error {
	frames := map[int]*vFrame{}
	if err := v.parseStackMap(frames); err != nil {
		return err
	}
	for i, e := range v.m.Code.Exceptions {
		if _, ok := frames[int(e.HandlerPC)]; !ok {
			return fmt.Errorf("exception table entry %d: expecting a stack map frame at handler %d", i, e.HandlerPC)
		}
		if err := v.checkHandlerFrame(e, frames[int(e.HandlerPC)]); err != nil {
			return err
		}
	}
	initial, err := v.initialFrame()
	if err != nil {
		return err
	}
	cur := v.cloneFrame(initial)
	prevFall := false
	var prevAfter *vFrame
	for _, in := range v.ins {
		pc := in.PC
		if sm, ok := frames[pc]; ok {
			if pc == 0 {
				if err := v.assignableToFrame(initial, sm, "initial frame does not match stack map at 0"); err != nil {
					return err
				}
			} else if prevFall {
				if err := v.assignableToFrame(prevAfter, sm, fmt.Sprintf("fallthrough into stack map at %d", pc)); err != nil {
					return err
				}
			}
			cur = v.installFrame(sm)
		} else if pc == 0 {
			cur = v.cloneFrame(initial)
		} else if !prevFall {
			return fmt.Errorf("expecting a stack map frame at %d", pc)
		}
		if stackSlotDepth(cur.stack) > v.maxStack {
			return fmt.Errorf("at pc %d: operand stack depth %d exceeds max_stack %d", pc, stackSlotDepth(cur.stack), v.maxStack)
		}
		// Exception edges from this instruction to every covering handler.
		for _, e := range v.m.Code.Exceptions {
			if int(e.StartPC) <= pc && pc < int(e.EndPC) {
				hf := frames[int(e.HandlerPC)]
				if err := v.assignableLocals(cur, &vFrame{locals: hf.locals}, fmt.Sprintf("exception edge at %d to handler %d", pc, e.HandlerPC)); err != nil {
					return err
				}
			}
		}
		before := cur
		after, shuf, err := v.simulate(in, before)
		if err != nil {
			return fmt.Errorf("at pc %d (%s): %w", pc, classfile.OpcodeName(in.Op), err)
		}
		if err := v.record(pc, before, after, shuf); err != nil {
			return err
		}
		// Validate branch targets and their declared frames.
		var targets []int
		if in.IsBranch() {
			targets = append(targets, in.Off)
		}
		switch in.Op {
		case classfile.OpTableswitch, classfile.OpLookupswitch:
			targets = append(targets, in.Def)
			targets = append(targets, in.Jmp...)
		}
		for _, target := range targets {
			if _, ok := v.index[target]; !ok {
				return fmt.Errorf("at pc %d: branch target %d is not an instruction boundary", pc, target)
			}
			tf, ok := frames[target]
			if !ok {
				return fmt.Errorf("at pc %d: expecting a stack map frame at branch target %d", pc, target)
			}
			if err := v.assignableToFrame(after, tf, fmt.Sprintf("branch %d -> %d", pc, target)); err != nil {
				return err
			}
		}
		prevFall = fallsThrough(in)
		prevAfter = after
		cur = after
	}
	if prevFall {
		return fmt.Errorf("control flow falls through the end of the code")
	}
	return nil
}

func fallsThrough(in classfile.Instr) bool {
	op := in.Op
	if in.Wide {
		op = in.WideOp
	}
	switch op {
	case classfile.OpGoto, classfile.OpGotoW, classfile.OpJsr, classfile.OpJsrW,
		classfile.OpRet, classfile.OpTableswitch, classfile.OpLookupswitch,
		classfile.OpIreturn, classfile.OpLreturn, classfile.OpFreturn,
		classfile.OpDreturn, classfile.OpAreturn, classfile.OpReturn, classfile.OpAthrow:
		return false
	}
	return true
}

func (v *verifier) verifyLegacy() error {
	initial, err := v.initialFrame()
	if err != nil {
		return err
	}
	subReturns := subroutineReturnPCs(v.ins)
	states := map[int]*vFrame{0: initial}
	queued := map[int]bool{0: true}
	queue := []int{0}
	mergeState := func(pc int, incoming *vFrame) (bool, error) {
		if _, ok := v.index[pc]; !ok {
			return false, fmt.Errorf("bad branch target %d", pc)
		}
		if stackSlotDepth(incoming.stack) > v.maxStack {
			return false, fmt.Errorf("operand stack depth %d exceeds max_stack %d at %d", stackSlotDepth(incoming.stack), v.maxStack, pc)
		}
		cur, ok := states[pc]
		if !ok {
			states[pc] = v.cloneFrame(incoming)
			return true, nil
		}
		changed := false
		for i := range cur.locals {
			m := v.mergeType(cur.locals[i], incoming.locals[i])
			if !sameVType(m, cur.locals[i]) {
				cur.locals[i] = m
				changed = true
			} else if cur.locals[i].src == "" && m.src != "" {
				cur.locals[i].src = m.src
				cur.locals[i].srcRet = m.srcRet
			}
		}
		if len(cur.stack) != len(incoming.stack) {
			return false, fmt.Errorf("mismatched operand stack depth at %d: %d vs %d", pc, len(cur.stack), len(incoming.stack))
		}
		for i := range cur.stack {
			m := v.mergeType(cur.stack[i], incoming.stack[i])
			if !sameVType(m, cur.stack[i]) {
				cur.stack[i] = m
				changed = true
			} else if cur.stack[i].src == "" && m.src != "" {
				cur.stack[i].src = m.src
				cur.stack[i].srcRet = m.srcRet
			}
		}
		return changed, nil
	}
	for len(queue) > 0 {
		pc := queue[0]
		queue = queue[1:]
		queued[pc] = false
		in, ok := v.index[pc]
		if !ok {
			return fmt.Errorf("bad branch target %d", pc)
		}
		before := v.cloneFrame(states[pc])
		if stackSlotDepth(before.stack) > v.maxStack {
			return fmt.Errorf("at pc %d: operand stack depth %d exceeds max_stack %d", pc, stackSlotDepth(before.stack), v.maxStack)
		}
		after, shuf, err := v.simulate(in, before)
		if err != nil {
			return fmt.Errorf("at pc %d (%s): %w", pc, classfile.OpcodeName(in.Op), err)
		}
		if err := v.record(pc, before, after, shuf); err != nil {
			return err
		}
		var succ []int
		op := in.Op
		if in.Wide {
			op = in.WideOp
		}
		switch {
		case op == classfile.OpJsr || op == classfile.OpJsrW:
			succ = append(succ, in.Off)
		case op == classfile.OpRet:
			succ = append(succ, subReturns...)
		case in.IsBranch():
			succ = append(succ, in.Off)
			if op != classfile.OpGoto && op != classfile.OpGotoW {
				succ = append(succ, pc+in.Len)
			}
		default:
			switch op {
			case classfile.OpTableswitch, classfile.OpLookupswitch:
				succ = append(succ, in.Def)
				succ = append(succ, in.Jmp...)
			case classfile.OpIreturn, classfile.OpLreturn, classfile.OpFreturn, classfile.OpDreturn,
				classfile.OpAreturn, classfile.OpReturn, classfile.OpAthrow,
				classfile.OpGoto, classfile.OpGotoW:
			default:
				if pc+in.Len >= v.codeLen {
					return fmt.Errorf("control flow falls through the end of the code at %d", pc)
				}
				succ = append(succ, pc+in.Len)
			}
		}
		for _, s := range succ {
			if s < 0 || s >= v.codeLen {
				return fmt.Errorf("at pc %d: bad branch target %d", pc, s)
			}
			changed, err := mergeState(s, after)
			if err != nil {
				return fmt.Errorf("at pc %d -> %d: %w", pc, s, err)
			}
			if changed && !queued[s] {
				queued[s] = true
				queue = append(queue, s)
			}
		}
		for _, e := range v.m.Code.Exceptions {
			if int(e.StartPC) <= pc && pc < int(e.EndPC) {
				handler := int(e.HandlerPC)
				catch := "java/lang/Throwable"
				if e.CatchType != "" {
					catch = e.CatchType
				}
				hf := &vFrame{
					locals: append([]vType(nil), before.locals...),
					stack:  []vType{refType(catch)},
				}
				changed, err := mergeState(handler, hf)
				if err != nil {
					return fmt.Errorf("at pc %d -> handler %d: %w", pc, handler, err)
				}
				if changed && !queued[handler] {
					queued[handler] = true
					queue = append(queue, handler)
				}
			}
		}
	}
	return nil
}
