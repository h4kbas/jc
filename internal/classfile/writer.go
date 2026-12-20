package classfile

import (
	"encoding/binary"
	"fmt"
	"math"
	"strings"
)

// ClassWriter builds JVM class files. It provides constant-pool interning,
// fields, methods with Code attributes, bootstrap methods, and StackMapTable
// generation from verification frames.
type ClassWriter struct {
	minor, major uint16
	access       uint16
	nameIdx      uint16
	superIdx     uint16
	interfaces   []uint16
	fields       []writerField
	methods      []writerMethod
	attrs        []writerAttr
	bsms         []BootstrapMethod

	cp     []writerCPEntry
	cpNext uint16
	cache  map[string]uint16
}

type writerCPEntry struct {
	tag     uint8
	payload []byte
}

type writerField struct {
	access uint16
	name   uint16
	desc   uint16
	attrs  []writerAttr
}

type writerMethod struct {
	access uint16
	name   uint16
	desc   uint16
	code   *CodeBuilder
	attrs  []writerAttr
}

type writerAttr struct {
	name uint16
	data []byte
}

// NewClassWriter starts a class file with the given version, access flags and
// internal names. An empty super omits the super_class entry (java/lang/Object).
func NewClassWriter(major uint16, access uint16, name, super string) *ClassWriter {
	if major == 0 {
		major = 52
	}
	w := &ClassWriter{major: major, access: access, cpNext: 1, cache: map[string]uint16{}}
	w.nameIdx = w.Class(name)
	if super != "" {
		w.superIdx = w.Class(super)
	}
	return w
}

// SetVersion overrides the class-file major/minor version.
func (w *ClassWriter) SetVersion(major, minor uint16) {
	w.major, w.minor = major, minor
}

// AddInterface adds a directly implemented interface by internal name.
func (w *ClassWriter) AddInterface(name string) uint16 {
	idx := w.Class(name)
	w.interfaces = append(w.interfaces, idx)
	return idx
}

func (w *ClassWriter) addCP(key string, tag uint8, payload []byte, slots uint16) uint16 {
	if key != "" {
		if idx, ok := w.cache[key]; ok {
			return idx
		}
	}
	idx := w.cpNext
	w.cp = append(w.cp, writerCPEntry{tag: tag, payload: payload})
	w.cpNext += slots
	if key != "" {
		w.cache[key] = idx
	}
	return idx
}

func u2b(v uint16) []byte { return []byte{byte(v >> 8), byte(v)} }
func u4b(v uint32) []byte {
	return []byte{byte(v >> 24), byte(v >> 16), byte(v >> 8), byte(v)}
}

// Utf8 adds a CONSTANT_Utf8 entry.
func (w *ClassWriter) Utf8(s string) uint16 {
	payload := append(u2b(uint16(len(s))), []byte(s)...)
	return w.addCP("u:"+s, TagUtf8, payload, 1)
}

// Class adds a CONSTANT_Class entry for an internal name or array descriptor.
func (w *ClassWriter) Class(name string) uint16 {
	if idx, ok := w.cache["c:"+name]; ok {
		return idx
	}
	idx := w.addCP("", TagClass, u2b(w.Utf8(name)), 1)
	w.cache["c:"+name] = idx
	return idx
}

// String adds a CONSTANT_String entry.
func (w *ClassWriter) String(s string) uint16 {
	if idx, ok := w.cache["s:"+s]; ok {
		return idx
	}
	idx := w.addCP("", TagString, u2b(w.Utf8(s)), 1)
	w.cache["s:"+s] = idx
	return idx
}

// Integer adds a CONSTANT_Integer entry.
func (w *ClassWriter) Integer(v int32) uint16 {
	return w.addCP(fmt.Sprintf("i:%d", v), TagInteger, u4b(uint32(v)), 1)
}

// Float adds a CONSTANT_Float entry from raw IEEE-754 bits.
func (w *ClassWriter) Float(bits uint32) uint16 {
	return w.addCP(fmt.Sprintf("f:%d", bits), TagFloat, u4b(bits), 1)
}

// Long adds a CONSTANT_Long entry (occupying two constant-pool slots).
func (w *ClassWriter) Long(v int64) uint16 {
	b := append(u4b(uint32(uint64(v)>>32)), u4b(uint32(v))...)
	return w.addCP(fmt.Sprintf("l:%d", v), TagLong, b, 2)
}

// Double adds a CONSTANT_Double entry from raw IEEE-754 bits.
func (w *ClassWriter) Double(bits uint64) uint16 {
	b := append(u4b(uint32(bits>>32)), u4b(uint32(bits))...)
	return w.addCP(fmt.Sprintf("d:%d", bits), TagDouble, b, 2)
}

// NameAndType adds a CONSTANT_NameAndType entry.
func (w *ClassWriter) NameAndType(name, desc string) uint16 {
	key := "nt:" + name + "\x00" + desc
	if idx, ok := w.cache[key]; ok {
		return idx
	}
	payload := append(u2b(w.Utf8(name)), u2b(w.Utf8(desc))...)
	idx := w.addCP("", TagNameAndType, payload, 1)
	w.cache[key] = idx
	return idx
}

func (w *ClassWriter) memberRef(tag uint8, prefix, owner, name, desc string) uint16 {
	key := prefix + ":" + owner + "." + name + desc
	if idx, ok := w.cache[key]; ok {
		return idx
	}
	payload := append(u2b(w.Class(owner)), u2b(w.NameAndType(name, desc))...)
	idx := w.addCP("", tag, payload, 1)
	w.cache[key] = idx
	return idx
}

// Fieldref adds a CONSTANT_Fieldref entry.
func (w *ClassWriter) Fieldref(owner, name, desc string) uint16 {
	return w.memberRef(TagFieldref, "fr", owner, name, desc)
}

// Methodref adds a CONSTANT_Methodref entry.
func (w *ClassWriter) Methodref(owner, name, desc string) uint16 {
	return w.memberRef(TagMethodref, "mr", owner, name, desc)
}

// InterfaceMethodref adds a CONSTANT_InterfaceMethodref entry.
func (w *ClassWriter) InterfaceMethodref(owner, name, desc string) uint16 {
	return w.memberRef(TagInterfaceMethodref, "ir", owner, name, desc)
}

// MethodType adds a CONSTANT_MethodType entry.
func (w *ClassWriter) MethodType(desc string) uint16 {
	key := "mt:" + desc
	if idx, ok := w.cache[key]; ok {
		return idx
	}
	idx := w.addCP("", TagMethodType, u2b(w.Utf8(desc)), 1)
	w.cache[key] = idx
	return idx
}

// MethodHandle adds a CONSTANT_MethodHandle entry.
func (w *ClassWriter) MethodHandle(kind byte, ref uint16) uint16 {
	payload := append([]byte{kind}, u2b(ref)...)
	return w.addCP(fmt.Sprintf("mh:%d:%d", kind, ref), TagMethodHandle, payload, 1)
}

// InvokeDynamic adds a CONSTANT_InvokeDynamic entry.
func (w *ClassWriter) InvokeDynamic(bsm uint16, name, desc string) uint16 {
	payload := append(u2b(bsm), u2b(w.NameAndType(name, desc))...)
	return w.addCP(fmt.Sprintf("id:%d:%s:%s", bsm, name, desc), TagInvokeDynamic, payload, 1)
}

// Dynamic adds a CONSTANT_Dynamic entry.
func (w *ClassWriter) Dynamic(bsm uint16, name, desc string) uint16 {
	payload := append(u2b(bsm), u2b(w.NameAndType(name, desc))...)
	return w.addCP(fmt.Sprintf("dy:%d:%s:%s", bsm, name, desc), TagDynamic, payload, 1)
}

// BootstrapMethod records one BootstrapMethods entry and returns its index.
func (w *ClassWriter) BootstrapMethod(handle uint16, args ...uint16) uint16 {
	idx := uint16(len(w.bsms))
	w.bsms = append(w.bsms, BootstrapMethod{MethodHandle: handle, Args: append([]uint16(nil), args...)})
	return idx
}

// AddField adds a field. constant, when non-nil, is emitted as a ConstantValue
// attribute and may be int32, int64, float32, float64 or string.
func (w *ClassWriter) AddField(access uint16, name, desc string, constant any) {
	f := writerField{access: access, name: w.Utf8(name), desc: w.Utf8(desc)}
	if constant != nil {
		var idx uint16
		switch v := constant.(type) {
		case int32:
			idx = w.Integer(v)
		case int64:
			idx = w.Long(v)
		case float32:
			idx = w.Float(math.Float32bits(v))
		case float64:
			idx = w.Double(math.Float64bits(v))
		case string:
			idx = w.String(v)
		default:
			panic(fmt.Sprintf("classfile: unsupported constant %T", constant))
		}
		f.attrs = append(f.attrs, writerAttr{name: w.Utf8("ConstantValue"), data: u2b(idx)})
	}
	w.fields = append(w.fields, f)
}

// AddMethod adds a method. code may be nil for abstract/native methods.
func (w *ClassWriter) AddMethod(access uint16, name, desc string, code *CodeBuilder) {
	w.methods = append(w.methods, writerMethod{
		access: access, name: w.Utf8(name), desc: w.Utf8(desc), code: code,
	})
}

// AddAttribute adds a raw class-level attribute.
func (w *ClassWriter) AddAttribute(name string, data []byte) {
	w.attrs = append(w.attrs, writerAttr{name: w.Utf8(name), data: append([]byte(nil), data...)})
}

// CodeException is one exception-table entry. CatchType is an internal class
// name; an empty string catches all exceptions.
type CodeException struct {
	StartPC, EndPC, HandlerPC uint16
	CatchType                 string
}

// Verification type tags from JVMS 4.7.4.
const (
	VTTop            = 0
	VTInteger        = 1
	VTFloat          = 2
	VTDouble         = 3
	VTLong           = 4
	VTNull           = 5
	VTUninitialized  = 6
	VTObject         = 7
	VTUninitialized2 = 8
)

// VType is a verification type in a StackMapTable frame.
type VType struct {
	Tag    uint8
	Name   string // internal class name for VTObject
	Offset uint16 // bytecode offset for uninitialized types
}

// VObject constructs an Object verification type.
func VObject(name string) VType { return VType{Tag: VTObject, Name: name} }

// VUninit constructs an uninitialized(offset) verification type.
func VUninit(offset uint16) VType { return VType{Tag: VTUninitialized, Offset: offset} }

// StackMapFrame is an absolute frame entry. FullFrame forces a full_frame
// encoding; otherwise the encoder selects the compact frame if possible.
type StackMapFrame struct {
	Offset    int
	Locals    []VType
	Stack     []VType
	FullFrame bool
	// Compact frame kind (when set): 0 auto, 1 same_frame, 2 same_locals_1_stack_item,
	// 3 chop_frame, 4 append_frame.
	Kind     int
	Chop     int // 1..3 locals removed for chop_frame
	Append   []VType
	StackOne *VType
	UseSame  bool
}

// FullFrame constructs a full_frame stack map entry.
func FullFrame(offset int, locals, stack []VType) StackMapFrame {
	return StackMapFrame{Offset: offset, Locals: locals, Stack: stack, FullFrame: true}
}

// SameFrame constructs a same_frame entry.
func SameFrame(offset int) StackMapFrame {
	return StackMapFrame{Offset: offset, UseSame: true}
}

// SameLocalsOneStack constructs a same_locals_1_stack_item_frame entry.
func SameLocalsOneStack(offset int, stack VType) StackMapFrame {
	return StackMapFrame{Offset: offset, StackOne: &stack}
}

// CodeBuilder assembles a method Code attribute.
type CodeBuilder struct {
	Code       []byte
	MaxStack   uint16
	MaxLocals  uint16
	Exceptions []CodeException
	Frames     []StackMapFrame
	Attrs      []Attribute
}

// NewCode starts a Code attribute builder.
func NewCode(maxStack, maxLocals uint16) *CodeBuilder {
	return &CodeBuilder{MaxStack: maxStack, MaxLocals: maxLocals}
}

// Op appends a raw opcode and operand bytes.
func (b *CodeBuilder) Op(op byte, operands ...byte) *CodeBuilder {
	b.Code = append(b.Code, op)
	b.Code = append(b.Code, operands...)
	return b
}

// U1 appends an opcode followed by one byte.
func (b *CodeBuilder) U1(op byte, v uint8) *CodeBuilder { return b.Op(op, v) }

// U2 appends an opcode followed by a big-endian u2.
func (b *CodeBuilder) U2(op byte, v uint16) *CodeBuilder { return b.Op(op, u2b(v)...) }

// I16 appends an opcode followed by a big-endian signed i2.
func (b *CodeBuilder) I16(op byte, v int16) *CodeBuilder { return b.Op(op, u2b(uint16(v))...) }

// Branch16 appends a 16-bit branch opcode targeting an absolute PC. The target
// must be populated with Patch16 once its offset is known.
func (b *CodeBuilder) Branch16(op byte, target int) *CodeBuilder {
	return b.Branch16At(op, -1, target)
}

// Branch16At appends a 16-bit branch opcode at a known source PC.
func (b *CodeBuilder) Branch16At(op byte, source, target int) *CodeBuilder {
	start := len(b.Code)
	b.Code = append(b.Code, op, 0, 0)
	if source >= 0 {
		b.patchBranch(start, source, target, 2)
	}
	return b
}

func (b *CodeBuilder) patchBranch(pc, source, target, width int) {
	off := target - source
	if width == 2 {
		binary.BigEndian.PutUint16(b.Code[pc+1:], uint16(int16(off)))
	} else {
		binary.BigEndian.PutUint32(b.Code[pc+1:], uint32(int32(off)))
	}
}

// Patch16 patches a 16-bit branch previously emitted at pc with target relative
// to source.
func (b *CodeBuilder) Patch16(pc, source, target int) { b.patchBranch(pc, source, target, 2) }

// Branch32At appends a 32-bit branch opcode targeting an absolute PC.
func (b *CodeBuilder) Branch32At(op byte, source, target int) *CodeBuilder {
	start := len(b.Code)
	b.Code = append(b.Code, op, 0, 0, 0, 0)
	if source >= 0 {
		b.patchBranch(start, source, target, 4)
	}
	return b
}

// AddException appends an exception-table entry.
func (b *CodeBuilder) AddException(start, end, handler uint16, catchType string) {
	b.Exceptions = append(b.Exceptions, CodeException{start, end, handler, catchType})
}

// AddFullFrame appends a full_frame stack map entry.
func (b *CodeBuilder) AddFullFrame(offset int, locals, stack []VType) {
	b.Frames = append(b.Frames, FullFrame(offset, locals, stack))
}

// AddSameFrame appends a same_frame stack map entry.
func (b *CodeBuilder) AddSameFrame(offset int) {
	b.Frames = append(b.Frames, SameFrame(offset))
}

// AddSameLocalsOneStack appends a same_locals_1_stack_item frame.
func (b *CodeBuilder) AddSameLocalsOneStack(offset int, stack VType) {
	b.Frames = append(b.Frames, SameLocalsOneStack(offset, stack))
}

// Len returns the current bytecode length.
func (b *CodeBuilder) Len() int { return len(b.Code) }

func encodeVType(w *ClassWriter, t VType) []byte {
	switch t.Tag {
	case VTObject:
		return append([]byte{7}, u2b(w.Class(t.Name))...)
	case VTUninitialized:
		return append([]byte{8}, u2b(t.Offset)...)
	default:
		if t.Tag == 0 && t.Name == "" && t.Offset == 0 {
			return []byte{0}
		}
		return []byte{t.Tag}
	}
}

func encodeFrame(w *ClassWriter, f StackMapFrame, prev *int) []byte {
	delta := f.Offset
	if *prev >= 0 {
		delta = f.Offset - *prev - 1
	}
	*prev = f.Offset
	if delta < 0 {
		delta = 0
	}
	if f.UseSame {
		return []byte{byte(delta)}
	}
	if f.StackOne != nil {
		out := []byte{byte(64 + delta)} // same_locals_1_stack_item_frame
		return append(out, encodeVType(w, *f.StackOne)...)
	}
	// Default to a full_frame encoding, which is valid for every method.
	out := []byte{255}
	out = append(out, u2b(uint16(delta))...)
	out = append(out, u2b(uint16(len(f.Locals)))...)
	for _, t := range f.Locals {
		out = append(out, encodeVType(w, t)...)
	}
	out = append(out, u2b(uint16(len(f.Stack)))...)
	for _, t := range f.Stack {
		out = append(out, encodeVType(w, t)...)
	}
	return out
}

// StackMapTable encodes the frames into a StackMapTable attribute payload.
func (w *ClassWriter) StackMapTable(frames []StackMapFrame) []byte {
	sorted := append([]StackMapFrame(nil), frames...)
	// Keep caller order; it should already be sorted by offset. Stable sort
	// avoids corrupting equal-offset dead frames.
	for i := 1; i < len(sorted); i++ {
		for j := i; j > 0 && sorted[j].Offset < sorted[j-1].Offset; j-- {
			sorted[j], sorted[j-1] = sorted[j-1], sorted[j]
		}
	}
	out := u2b(uint16(len(sorted)))
	prev := -1
	for _, f := range sorted {
		out = append(out, encodeFrame(w, f, &prev)...)
	}
	return out
}

func writeAttrList(w *ClassWriter, attrs []writerAttr) []byte {
	out := u2b(uint16(len(attrs)))
	for _, a := range attrs {
		out = append(out, u2b(a.name)...)
		out = append(out, u4b(uint32(len(a.data)))...)
		out = append(out, a.data...)
	}
	return out
}

// Bytes serialises the completed class file.
func (w *ClassWriter) Bytes() []byte {
	// Serialise method Code attributes first because they can add CP entries
	// (exception catch types and stack map object types).
	methodBodies := make([][]byte, len(w.methods))
	for i, m := range w.methods {
		if m.code == nil {
			methodBodies[i] = writeAttrList(w, m.attrs)
			continue
		}
		c := m.code
		body := u2b(c.MaxStack)
		body = append(body, u2b(c.MaxLocals)...)
		body = append(body, u4b(uint32(len(c.Code)))...)
		body = append(body, c.Code...)
		body = append(body, u2b(uint16(len(c.Exceptions)))...)
		for _, e := range c.Exceptions {
			body = append(body, u2b(e.StartPC)...)
			body = append(body, u2b(e.EndPC)...)
			body = append(body, u2b(e.HandlerPC)...)
			if e.CatchType == "" {
				body = append(body, 0, 0)
			} else {
				body = append(body, u2b(w.Class(e.CatchType))...)
			}
		}
		codeAttrs := make([]writerAttr, 0, 1+len(c.Attrs))
		if len(c.Frames) > 0 {
			codeAttrs = append(codeAttrs, writerAttr{name: w.Utf8("StackMapTable"), data: w.StackMapTable(c.Frames)})
		}
		for _, a := range c.Attrs {
			codeAttrs = append(codeAttrs, writerAttr{name: w.Utf8(a.Name), data: a.Data})
		}
		body = append(body, writeAttrList(w, codeAttrs)...)
		methodAttrs := append([]writerAttr(nil), m.attrs...)
		methodAttrs = append([]writerAttr{{name: w.Utf8("Code"), data: body}}, methodAttrs...)
		methodBodies[i] = writeAttrList(w, methodAttrs)
	}

	// Build class attributes before serialising the constant pool because
	// BootstrapMethods may add a new Utf8 entry for its attribute name.
	attrs := append([]writerAttr(nil), w.attrs...)
	if len(w.bsms) > 0 {
		var bm []byte
		bm = append(bm, u2b(uint16(len(w.bsms)))...)
		for _, bsm := range w.bsms {
			bm = append(bm, u2b(bsm.MethodHandle)...)
			bm = append(bm, u2b(uint16(len(bsm.Args)))...)
			for _, a := range bsm.Args {
				bm = append(bm, u2b(a)...)
			}
		}
		attrs = append(attrs, writerAttr{name: w.Utf8("BootstrapMethods"), data: bm})
	}

	// Fields may need ConstantValue CP indices, already added by AddField.
	var out []byte
	out = append(out, 0xCA, 0xFE, 0xBA, 0xBE)
	out = append(out, u2b(w.minor)...)
	out = append(out, u2b(w.major)...)
	out = append(out, u2b(w.cpNext)...)
	for _, e := range w.cp {
		out = append(out, e.tag)
		out = append(out, e.payload...)
	}
	out = append(out, u2b(w.access)...)
	out = append(out, u2b(w.nameIdx)...)
	out = append(out, u2b(w.superIdx)...)
	out = append(out, u2b(uint16(len(w.interfaces)))...)
	for _, idx := range w.interfaces {
		out = append(out, u2b(idx)...)
	}
	out = append(out, u2b(uint16(len(w.fields)))...)
	for _, f := range w.fields {
		out = append(out, u2b(f.access)...)
		out = append(out, u2b(f.name)...)
		out = append(out, u2b(f.desc)...)
		out = append(out, writeAttrList(w, f.attrs)...)
	}
	out = append(out, u2b(uint16(len(w.methods)))...)
	for i, m := range w.methods {
		out = append(out, u2b(m.access)...)
		out = append(out, u2b(m.name)...)
		out = append(out, u2b(m.desc)...)
		out = append(out, methodBodies[i]...)
	}
	out = append(out, writeAttrList(w, attrs)...)
	return out
}

// ParseAndVerify is a small helper for tests: it builds a class, parses it
// back and ensures the generated bytes are structurally valid.
func (w *ClassWriter) ParseAndVerify() (*Class, error) {
	data := w.Bytes()
	c, err := Parse(data)
	if err != nil {
		return nil, fmt.Errorf("written class did not parse: %w", err)
	}
	return c, nil
}

// Descriptor helpers used by callers constructing generated methods.
func MethodDescriptor(params []string, ret string) string {
	return "(" + strings.Join(params, "") + ")" + ret
}
