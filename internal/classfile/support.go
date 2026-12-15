package classfile

import (
	"encoding/binary"
	"fmt"
	"math"
	"strings"
)

type reader struct {
	b   []byte
	pos int
}

func (r *reader) u1() uint8 {
	if r.pos >= len(r.b) {
		panic("classfile: unexpected EOF")
	}
	v := r.b[r.pos]
	r.pos++
	return v
}

func (r *reader) u2() uint16 {
	if r.pos+2 > len(r.b) {
		panic("classfile: unexpected EOF")
	}
	v := binary.BigEndian.Uint16(r.b[r.pos:])
	r.pos += 2
	return v
}

func (r *reader) u4() uint32 {
	if r.pos+4 > len(r.b) {
		panic("classfile: unexpected EOF")
	}
	v := binary.BigEndian.Uint32(r.b[r.pos:])
	r.pos += 4
	return v
}

func (r *reader) u8() uint64 {
	if r.pos+8 > len(r.b) {
		panic("classfile: unexpected EOF")
	}
	v := binary.BigEndian.Uint64(r.b[r.pos:])
	r.pos += 8
	return v
}

func (r *reader) bytes(n int) []byte {
	if n < 0 || r.pos+n > len(r.b) {
		panic("classfile: unexpected EOF")
	}
	v := r.b[r.pos : r.pos+n]
	r.pos += n
	return v
}

func (r *reader) uN(n int) uint64 {
	var v uint64
	for i := 0; i < n; i++ {
		v = v<<8 | uint64(r.u1())
	}
	return v
}

func float32frombits(v uint32) float32 { return math.Float32frombits(v) }
func float64frombits(v uint64) float64 { return math.Float64frombits(v) }

// Kind is a value kind from a field or method descriptor.
type Kind int

const (
	Void Kind = iota
	Boolean
	Byte
	Char
	Short
	Int
	Long
	Float
	Double
	Object
	Array
)

func (k Kind) String() string {
	switch k {
	case Void:
		return "void"
	case Boolean:
		return "boolean"
	case Byte:
		return "byte"
	case Char:
		return "char"
	case Short:
		return "short"
	case Int:
		return "int"
	case Long:
		return "long"
	case Float:
		return "float"
	case Double:
		return "double"
	case Object:
		return "object"
	case Array:
		return "array"
	}
	return "?"
}

// Slots is the number of 32-bit local/stack slots the kind occupies.
func (k Kind) Slots() int {
	if k == Long || k == Double {
		return 2
	}
	if k == Void {
		return 0
	}
	return 1
}

// Type is a parsed field type.
type Type struct {
	Kind  Kind
	Name  string // internal name for Object/Array (e.g. "[I", "java/lang/String")
	Elem  *Type  // array component
	Prim  byte   // primitive array descriptor char for arrays of primitives ('I', 'Z', ...)
	Array int    // array dimensions
}

func (t Type) String() string {
	if t.Kind == Object {
		return t.Name
	}
	if t.Kind == Array {
		return t.Name
	}
	return t.Kind.String()
}

func (t Type) IsRef() bool { return t.Kind == Object || t.Kind == Array }

// ParseFieldType parses one type descriptor.
func ParseFieldType(desc string) (Type, error) {
	t, rest, err := parseType(desc)
	if err != nil {
		return t, err
	}
	if rest != "" {
		return t, fmt.Errorf("trailing descriptor %q in %q", rest, desc)
	}
	return t, nil
}

func parseType(s string) (Type, string, error) {
	if s == "" {
		return Type{}, "", fmt.Errorf("empty descriptor")
	}
	switch s[0] {
	case 'V':
		return Type{Kind: Void}, s[1:], nil
	case 'Z':
		return Type{Kind: Boolean}, s[1:], nil
	case 'B':
		return Type{Kind: Byte}, s[1:], nil
	case 'C':
		return Type{Kind: Char}, s[1:], nil
	case 'S':
		return Type{Kind: Short}, s[1:], nil
	case 'I':
		return Type{Kind: Int}, s[1:], nil
	case 'J':
		return Type{Kind: Long}, s[1:], nil
	case 'F':
		return Type{Kind: Float}, s[1:], nil
	case 'D':
		return Type{Kind: Double}, s[1:], nil
	case 'L':
		end := strings.IndexByte(s, ';')
		if end < 0 {
			return Type{}, "", fmt.Errorf("unterminated object descriptor %q", s)
		}
		return Type{Kind: Object, Name: s[1:end]}, s[end+1:], nil
	case '[':
		inner, rest, err := parseType(s[1:])
		if err != nil {
			return Type{}, "", err
		}
		dims := 1
		if inner.Kind == Array {
			dims = inner.Array + 1
		}
		t := Type{Kind: Array, Name: s[:len(s)-len(rest)], Array: dims}
		t.Elem = &inner
		if inner.Kind != Array && inner.Kind != Object {
			t.Prim = s[1]
		}
		return t, rest, nil
	}
	return Type{}, "", fmt.Errorf("bad descriptor at %q", s)
}

// MethodSig is a parsed method descriptor.
type MethodSig struct {
	Params []Type
	Return Type
}

func ParseMethodSig(desc string) (MethodSig, error) {
	var sig MethodSig
	if !strings.HasPrefix(desc, "(") {
		return sig, fmt.Errorf("bad method descriptor %q", desc)
	}
	rest := desc[1:]
	for len(rest) > 0 && rest[0] != ')' {
		t, r, err := parseType(rest)
		if err != nil {
			return sig, err
		}
		sig.Params = append(sig.Params, t)
		rest = r
	}
	if len(rest) == 0 {
		return sig, fmt.Errorf("unterminated method descriptor %q", desc)
	}
	ret, rest, err := parseType(rest[1:])
	if err != nil {
		return sig, err
	}
	if rest != "" {
		return sig, fmt.Errorf("trailing data in method descriptor %q", desc)
	}
	sig.Return = ret
	return sig, nil
}

// FieldType returns the type of a field.
func (f *Field) Type() Type {
	t, _ := ParseFieldType(f.Descriptor)
	return t
}

// Sig returns the parsed descriptor.
func (m *Method) Sig() MethodSig {
	s, _ := ParseMethodSig(m.Descriptor)
	return s
}

// Allocates reports whether the method has a Code attribute.
func (m *Method) Allocates() bool { return m.Code != nil }

// Descriptor of a Kind for array element naming.
func PrimitiveArrayName(prim byte) string {
	switch prim {
	case 'Z':
		return "boolean[]"
	case 'B':
		return "byte[]"
	case 'C':
		return "char[]"
	case 'S':
		return "short[]"
	case 'I':
		return "int[]"
	case 'J':
		return "long[]"
	case 'F':
		return "float[]"
	case 'D':
		return "double[]"
	}
	return "?[]"
}
