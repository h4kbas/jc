// Package classfile parses the JVM class file format (JVMS chapter 4).
package classfile

import (
	"encoding/binary"
	"fmt"
	"strings"
)

// Constant pool tags.
const (
	TagUtf8               = 1
	TagInteger            = 3
	TagFloat              = 4
	TagLong               = 5
	TagDouble             = 6
	TagClass              = 7
	TagString             = 8
	TagFieldref           = 9
	TagMethodref          = 10
	TagInterfaceMethodref = 11
	TagNameAndType        = 12
	TagMethodHandle       = 15
	TagMethodType         = 16
	TagDynamic            = 17
	TagInvokeDynamic      = 18
	TagModule             = 19
	TagPackage            = 20
)

// Access flags.
const (
	AccPublic       = 0x0001
	AccPrivate      = 0x0002
	AccProtected    = 0x0004
	AccStatic       = 0x0008
	AccFinal        = 0x0010
	AccSuper        = 0x0020
	AccSynchronized = 0x0020
	AccVolatile     = 0x0040
	AccBridge       = 0x0040
	AccTransient    = 0x0080
	AccVarargs      = 0x0080
	AccNative       = 0x0100
	AccInterface    = 0x0200
	AccAbstract     = 0x0400
	AccStrict       = 0x0800
	AccSynthetic    = 0x1000
	AccAnnotation   = 0x2000
	AccEnum         = 0x4000
	AccModule       = 0x8000
	AccMandated     = 0x8000
)

// Supported class-file versions. Java 1.1 is major 45 and Java 25 is major 69.
// Preview class files use minor version 0xFFFF (JVMS 4.1).
const (
	MinMajorVersion     = 45
	MaxMajorVersion     = 69
	PreviewMinorVersion = 0xFFFF
)

type entry struct {
	tag uint8
	a   uint16
	b   uint16
	i32 int32
	i64 int64
	f32 float32
	f64 float64
	str string
}

// Pool is a constant pool. Index 0 is unused; long/double entries occupy two
// slots, the second of which is tag 0.
type Pool []entry

func (p Pool) Entry(i uint16) (entry, bool) {
	if int(i) >= len(p) || i == 0 {
		return entry{}, false
	}
	return p[i], p[i].tag != 0
}

func (p Pool) Tag(i uint16) uint8 {
	if int(i) >= len(p) {
		return 0
	}
	return p[i].tag
}

func (p Pool) Has(i uint16) bool {
	_, ok := p.Entry(i)
	return ok
}

func (p Pool) UTF8(i uint16) string {
	if int(i) < len(p) {
		return p[i].str
	}
	return ""
}

// ClassName returns the internal name of a CONSTANT_Class ("java/lang/Object").
func (p Pool) ClassName(i uint16) string {
	if int(i) < len(p) && p[i].tag == TagClass {
		return p.UTF8(p[i].a)
	}
	return ""
}

func (p Pool) StringConst(i uint16) string {
	if int(i) < len(p) && p[i].tag == TagString {
		return p.UTF8(p[i].a)
	}
	return ""
}

func (p Pool) NameAndType(i uint16) (name, desc string) {
	if int(i) < len(p) && p[i].tag == TagNameAndType {
		return p.UTF8(p[i].a), p.UTF8(p[i].b)
	}
	return "", ""
}

// Member returns owner, name, descriptor for a Fieldref/Methodref/InterfaceMethodref.
func (p Pool) Member(i uint16) (owner, name, desc string) {
	if int(i) >= len(p) {
		return "", "", ""
	}
	e := p[i]
	switch e.tag {
	case TagFieldref, TagMethodref, TagInterfaceMethodref:
		owner = p.ClassName(e.a)
		name, desc = p.NameAndType(e.b)
	}
	return
}

func (p Pool) TagOf(i uint16) uint8 { return p.Tag(i) }

func (p Pool) IntConst(i uint16) int32 {
	if int(i) < len(p) {
		return p[i].i32
	}
	return 0
}

func (p Pool) FloatConst(i uint16) float32 {
	if int(i) < len(p) {
		return p[i].f32
	}
	return 0
}

func (p Pool) LongConst(i uint16) int64 {
	if int(i) < len(p) {
		return p[i].i64
	}
	return 0
}

func (p Pool) DoubleConst(i uint16) float64 {
	if int(i) < len(p) {
		return p[i].f64
	}
	return 0
}

// MethodHandle returns kind (1..9) and the referenced member.
func (p Pool) MethodHandle(i uint16) (kind uint8, owner, name, desc string) {
	if int(i) >= len(p) {
		return 0, "", "", ""
	}
	e := p[i]
	if e.tag != TagMethodHandle {
		return 0, "", "", ""
	}
	owner, name, desc = p.Member(e.b)
	return uint8(e.a), owner, name, desc
}

func (p Pool) MethodType(i uint16) string {
	if int(i) < len(p) && p[i].tag == TagMethodType {
		return p.UTF8(p[i].a)
	}
	return ""
}

// InvokeDynamic returns the bootstrap method index and call site name/descriptor.
func (p Pool) InvokeDynamic(i uint16) (bsm uint16, name, desc string) {
	if int(i) >= len(p) {
		return 0, "", ""
	}
	e := p[i]
	if e.tag != TagInvokeDynamic && e.tag != TagDynamic {
		return 0, "", ""
	}
	name, desc = p.NameAndType(e.b)
	return e.a, name, desc
}

// Dynamic returns the bootstrap method index and constant name/descriptor for
// a CONSTANT_Dynamic (condy) entry.
func (p Pool) Dynamic(i uint16) (bsm uint16, name, desc string) {
	if int(i) >= len(p) || p[i].tag != TagDynamic {
		return 0, "", ""
	}
	e := p[i]
	name, desc = p.NameAndType(e.b)
	return e.a, name, desc
}

// Attribute is a raw class, field, method or code attribute.
type Attribute struct {
	Name string
	Data []byte
}

type Field struct {
	AccessFlags uint16
	Name        string
	Descriptor  string
	Signature   string
	Attributes  []Attribute
	Constant    any // value of ConstantValue attribute when present
}

// Attr finds a field-level attribute by name.
func (f *Field) Attr(name string) ([]byte, bool) {
	return findAttr(f.Attributes, name)
}

// Parameter is one entry of a method's MethodParameters attribute.
type Parameter struct {
	Name        string
	AccessFlags uint16
	Flags       uint16 // alias for AccessFlags
}

// MethodParameter is an alias for Parameter.
type MethodParameter = Parameter

type Method struct {
	AccessFlags      uint16
	Name             string
	Descriptor       string
	Signature        string
	Parameters       []Parameter
	MethodParameters []Parameter // alias for Parameters
	Attributes       []Attribute
	Code             *Code
	Exceptions       []string // checked exception class names
}

// Attr finds a method-level attribute by name.
func (m *Method) Attr(name string) ([]byte, bool) {
	return findAttr(m.Attributes, name)
}

// InnerClass is one entry of the InnerClasses attribute.
type InnerClass struct {
	Inner       string // inner class internal name
	Name        string // alias for Inner
	Outer       string // outer/enclosing class internal name, empty if none
	OuterName   string // alias for Outer
	InnerName   string // original simple name, empty for anonymous classes
	AccessFlags uint16
}

// RecordComponent is one component declared by a Record attribute.
type RecordComponent struct {
	Name       string
	Descriptor string
	Signature  string
	Attributes []Attribute
}

// Attr finds a record-component attribute by name.
func (r *RecordComponent) Attr(name string) ([]byte, bool) {
	return findAttr(r.Attributes, name)
}

// LineNumber is one pc -> source line pair in a LineNumberTable.
type LineNumber struct {
	PC   uint16
	Line uint16
}

type ExceptionEntry struct {
	StartPC        uint16
	EndPC          uint16
	HandlerPC      uint16
	CatchType      string // "" means catch-all (finally)
	CatchTypeIndex uint16 // raw constant pool index, 0 for catch-all
}

type Code struct {
	MaxStack       uint16
	MaxLocals      uint16
	Bytes          []byte
	Exceptions     []ExceptionEntry
	Attributes     []Attribute
	LineNumbers    []LineNumber
	LocalVariables []LocalVar
}

// Attr finds a Code attribute by name.
func (c *Code) Attr(name string) ([]byte, bool) {
	return findAttr(c.Attributes, name)
}

type BootstrapMethod struct {
	MethodHandle uint16
	Args         []uint16
}

type Class struct {
	Minor, Major     uint16
	Preview          bool
	Pool             Pool
	AccessFlags      uint16
	Name             string
	SuperName        string // "" for java/lang/Object
	Interfaces       []string
	Fields           []*Field
	Methods          []*Method
	Attributes       []Attribute
	SourceFile       string
	Signature        string
	Bootstraps       []BootstrapMethod
	BootstrapMethods []BootstrapMethod // alias for Bootstraps
	// Sealed reports whether the class declares a PermittedSubclasses attribute.
	Sealed bool
	// Permitted and PermittedSubclasses hold the direct permitted subclasses
	// named by that attribute.
	Permitted           []string
	PermittedSubclasses []string
	// InnerClasses holds every decoded InnerClasses attribute entry.
	InnerClasses []InnerClass
	// Nestmate metadata.
	NestHost    string
	NestMembers []string
	// Record metadata. HasRecord is true when a Record attribute is present,
	// including for an empty record component list.
	RecordComponents []RecordComponent
	HasRecord        bool
	// EnclosingMethod metadata for local and anonymous classes.
	EnclosingClass            string
	EnclosingMethod           string // concatenated name+descriptor, kept for compatibility
	EnclosingMethodName       string
	EnclosingMethodDescriptor string
	HasEnclosingMethod        bool
	// Module metadata for module-info.class (nil for ordinary classes).
	Module          *ModuleInfo
	ModulePackages  []string
	ModuleMainClass string
}

func (c *Class) IsInterface() bool { return c.AccessFlags&AccInterface != 0 }

// IsPreview reports whether the class file carries the preview-feature minor
// version flag.
func (c *Class) IsPreview() bool { return c.Major >= 56 && c.Minor == PreviewMinorVersion }

func (c *Class) Method(name, desc string) *Method {
	for _, m := range c.Methods {
		if m.Name == name && m.Descriptor == desc {
			return m
		}
	}
	return nil
}

func (c *Class) Field(name, desc string) *Field {
	for _, f := range c.Fields {
		if f.Name == name && f.Descriptor == desc {
			return f
		}
	}
	return nil
}

func (c *Class) Bootstrap(i uint16) *BootstrapMethod {
	if int(i) < len(c.Bootstraps) {
		return &c.Bootstraps[i]
	}
	return nil
}

// Attr finds a class-level attribute by name.
func (c *Class) Attr(name string) ([]byte, bool) {
	return findAttr(c.Attributes, name)
}

func findAttr(attrs []Attribute, name string) ([]byte, bool) {
	for _, a := range attrs {
		if a.Name == name {
			return a.Data, true
		}
	}
	return nil, false
}

// Parse decodes a .class file. Truncated or corrupt input yields an error
// instead of a panic so parsers and fuzzers can consume untrusted files.
func Parse(data []byte) (c *Class, err error) {
	defer func() {
		if r := recover(); r != nil {
			c = nil
			err = fmt.Errorf("classfile: malformed class file: %v", r)
		}
	}()
	r := &reader{b: data}
	if r.u4() != 0xCAFEBABE {
		return nil, fmt.Errorf("not a class file: bad magic")
	}
	c = &Class{}
	c.Minor = r.u2()
	c.Major = r.u2()
	if c.Major < MinMajorVersion || c.Major > MaxMajorVersion {
		return nil, fmt.Errorf("classfile: unsupported class file version %d.%d (supported major versions %d-%d)",
			c.Major, c.Minor, MinMajorVersion, MaxMajorVersion)
	}
	if c.Major >= 56 && c.Minor != 0 && c.Minor != PreviewMinorVersion {
		return nil, fmt.Errorf("classfile: invalid minor version %d for major version %d", c.Minor, c.Major)
	}
	c.Preview = c.IsPreview()
	pool, err := parsePool(r, c.Major)
	if err != nil {
		return nil, err
	}
	if err := validatePool(pool); err != nil {
		return nil, err
	}
	c.Pool = pool
	c.AccessFlags = r.u2()
	if c.AccessFlags&AccModule == 0 {
		for i := 1; i < len(pool); i++ {
			if pool[i].tag == TagModule || pool[i].tag == TagPackage {
				return nil, fmt.Errorf("classfile: constant pool entry #%d uses module/package tag outside a module class", i)
			}
		}
	}
	c.Name = pool.ClassName(r.u2())
	super := r.u2()
	if super != 0 {
		c.SuperName = pool.ClassName(super)
	}
	n := int(r.u2())
	for i := 0; i < n; i++ {
		c.Interfaces = append(c.Interfaces, pool.ClassName(r.u2()))
	}
	c.Fields = parseFields(r, pool)
	c.Methods = parseMethods(r, pool)
	c.Attributes = parseAttributes(r, pool)
	if d, ok := findAttr(c.Attributes, "SourceFile"); ok && len(d) >= 2 {
		c.SourceFile = pool.UTF8(binary.BigEndian.Uint16(d))
	}
	if d, ok := findAttr(c.Attributes, "Signature"); ok && len(d) >= 2 {
		c.Signature = pool.UTF8(binary.BigEndian.Uint16(d))
	}
	if d, ok := findAttr(c.Attributes, "BootstrapMethods"); ok {
		c.Bootstraps = parseBootstrapMethods(d, pool)
		c.BootstrapMethods = c.Bootstraps
	}
	if d, ok := findAttr(c.Attributes, "EnclosingMethod"); ok && len(d) >= 4 {
		c.HasEnclosingMethod = true
		c.EnclosingClass = pool.ClassName(binary.BigEndian.Uint16(d))
		if nt := binary.BigEndian.Uint16(d[2:]); nt != 0 {
			name, desc := pool.NameAndType(nt)
			c.EnclosingMethodName = name
			c.EnclosingMethodDescriptor = desc
			c.EnclosingMethod = name + desc
		}
	}
	if d, ok := findAttr(c.Attributes, "PermittedSubclasses"); ok {
		c.Sealed = true
		c.Permitted = parseClassList(d, pool)
		c.PermittedSubclasses = c.Permitted
	}
	if d, ok := findAttr(c.Attributes, "InnerClasses"); ok {
		c.InnerClasses = parseInnerClasses(d, pool)
	}
	if c.EnclosingClass == "" {
		for _, ic := range c.InnerClasses {
			if ic.Inner == c.Name && ic.Outer != "" {
				c.EnclosingClass = ic.Outer
				break
			}
		}
	}
	if d, ok := findAttr(c.Attributes, "NestHost"); ok && len(d) >= 2 {
		c.NestHost = pool.ClassName(binary.BigEndian.Uint16(d))
	}
	if d, ok := findAttr(c.Attributes, "NestMembers"); ok {
		c.NestMembers = parseClassList(d, pool)
	}
	if d, ok := findAttr(c.Attributes, "Record"); ok {
		c.HasRecord = true
		c.RecordComponents = parseRecord(d, pool)
	}
	if d, ok := findAttr(c.Attributes, "Module"); ok {
		c.Module = parseModule(d, pool)
	}
	if d, ok := findAttr(c.Attributes, "ModulePackages"); ok {
		c.ModulePackages = parseModulePackages(d, pool)
	}
	if d, ok := findAttr(c.Attributes, "ModuleMainClass"); ok && len(d) >= 2 {
		c.ModuleMainClass = pool.ClassName(binary.BigEndian.Uint16(d))
		if c.Module != nil {
			c.Module.MainClass = c.ModuleMainClass
		}
	}
	return c, nil
}

// Record returns the decoded components of the class's Record attribute.
func (c *Class) Record() []RecordComponent { return c.RecordComponents }

// IsRecord reports whether the class carries a Record attribute.
func (c *Class) IsRecord() bool { return c.HasRecord }

// InnerClass finds an InnerClasses entry for the named internal class.
func (c *Class) InnerClass(name string) *InnerClass {
	for i := range c.InnerClasses {
		if c.InnerClasses[i].Inner == name {
			return &c.InnerClasses[i]
		}
	}
	return nil
}

func parsePool(r *reader, major uint16) (Pool, error) {
	n := int(r.u2())
	pool := make(Pool, n)
	for i := 1; i < n; i++ {
		tag := r.u1()
		e := entry{tag: tag}
		minMajor := uint16(0)
		switch tag {
		case TagMethodHandle, TagMethodType, TagInvokeDynamic:
			minMajor = 51
		case TagDynamic:
			minMajor = 55
		case TagModule, TagPackage:
			minMajor = 53
		}
		if minMajor != 0 && major < minMajor {
			return nil, fmt.Errorf("constant pool: tag %d at %d requires class file version %d", tag, i, minMajor)
		}
		switch tag {
		case TagUtf8:
			l := int(r.u2())
			e.str = string(r.bytes(l))
		case TagInteger:
			e.i32 = int32(r.u4())
		case TagFloat:
			e.f32 = float32frombits(r.u4())
		case TagLong:
			if i+1 >= n {
				return nil, fmt.Errorf("constant pool: long entry at %d has no second slot", i)
			}
			e.i64 = int64(r.u8())
			pool[i] = e
			i++
			continue
		case TagDouble:
			if i+1 >= n {
				return nil, fmt.Errorf("constant pool: double entry at %d has no second slot", i)
			}
			e.f64 = float64frombits(r.u8())
			pool[i] = e
			i++
			continue
		case TagClass, TagString, TagMethodType, TagModule, TagPackage:
			e.a = r.u2()
		case TagFieldref, TagMethodref, TagInterfaceMethodref, TagNameAndType, TagDynamic, TagInvokeDynamic:
			e.a = r.u2()
			e.b = r.u2()
		case TagMethodHandle:
			// CONSTANT_MethodHandle: kind (u1) + reference_index (u2)
			e.a = uint16(r.u1())
			e.b = r.u2()
		default:
			return nil, fmt.Errorf("constant pool: unknown tag %d at %d", tag, i)
		}
		pool[i] = e
	}
	return pool, nil
}

func validatePool(pool Pool) error {
	for i := 1; i < len(pool); i++ {
		e := pool[i]
		switch e.tag {
		case 0, TagUtf8, TagInteger, TagFloat, TagLong, TagDouble:
		case TagClass, TagString, TagMethodType, TagModule, TagPackage:
			if pool.Tag(e.a) != TagUtf8 {
				return fmt.Errorf("constant pool: entry #%d references non-Utf8 index %d", i, e.a)
			}
		case TagFieldref, TagMethodref, TagInterfaceMethodref:
			if pool.Tag(e.a) != TagClass {
				return fmt.Errorf("constant pool: entry #%d references non-Class index %d", i, e.a)
			}
			if pool.Tag(e.b) != TagNameAndType {
				return fmt.Errorf("constant pool: entry #%d references non-NameAndType index %d", i, e.b)
			}
		case TagNameAndType:
			if pool.Tag(e.a) != TagUtf8 || pool.Tag(e.b) != TagUtf8 {
				return fmt.Errorf("constant pool: NameAndType #%d does not reference Utf8 entries", i)
			}
		case TagMethodHandle:
			kind := uint8(e.a)
			if kind < 1 || kind > 9 {
				return fmt.Errorf("constant pool: MethodHandle #%d has invalid kind %d", i, kind)
			}
			refTag := pool.Tag(e.b)
			switch {
			case kind <= 4:
				if refTag != TagFieldref {
					return fmt.Errorf("constant pool: MethodHandle #%d kind %d must reference a field", i, kind)
				}
			case kind == 5 || kind == 8:
				if refTag != TagMethodref {
					return fmt.Errorf("constant pool: MethodHandle #%d kind %d must reference a method", i, kind)
				}
			case kind == 6 || kind == 7:
				// Java 8+ class files use CONSTANT_InterfaceMethodref for static
				// and special interface methods (for example interface lambdas).
				if refTag != TagMethodref && refTag != TagInterfaceMethodref {
					return fmt.Errorf("constant pool: MethodHandle #%d kind %d must reference a method", i, kind)
				}
			case kind == 9:
				if refTag != TagInterfaceMethodref {
					return fmt.Errorf("constant pool: MethodHandle #%d kind %d must reference an interface method", i, kind)
				}
			}
			if kind >= 5 && kind <= 9 {
				_, name, _ := pool.Member(e.b)
				if kind == 8 {
					if name != "<init>" {
						return fmt.Errorf("constant pool: MethodHandle #%d kind 8 must reference <init>", i)
					}
				} else if name == "<init>" || name == "<clinit>" {
					return fmt.Errorf("constant pool: MethodHandle #%d kind %d cannot reference %s", i, kind, name)
				}
			}
		case TagDynamic, TagInvokeDynamic:
			if pool.Tag(e.b) != TagNameAndType {
				return fmt.Errorf("constant pool: entry #%d references non-NameAndType index %d", i, e.b)
			}
		default:
			return fmt.Errorf("constant pool: unknown tag %d at %d", e.tag, i)
		}
	}
	return nil
}

func parseFields(r *reader, pool Pool) []*Field {
	n := int(r.u2())
	out := make([]*Field, 0, n)
	for i := 0; i < n; i++ {
		f := &Field{AccessFlags: r.u2(), Name: pool.UTF8(r.u2()), Descriptor: pool.UTF8(r.u2())}
		f.Attributes = parseAttributes(r, pool)
		if d, ok := findAttr(f.Attributes, "Signature"); ok && len(d) >= 2 {
			f.Signature = pool.UTF8(binary.BigEndian.Uint16(d))
		}
		if d, ok := findAttr(f.Attributes, "ConstantValue"); ok && len(d) >= 2 {
			idx := binary.BigEndian.Uint16(d)
			switch pool.Tag(idx) {
			case TagInteger:
				f.Constant = pool.IntConst(idx)
			case TagLong:
				f.Constant = pool.LongConst(idx)
			case TagFloat:
				f.Constant = pool.FloatConst(idx)
			case TagDouble:
				f.Constant = pool.DoubleConst(idx)
			case TagString:
				f.Constant = pool.StringConst(idx)
			}
		}
		out = append(out, f)
	}
	return out
}

func parseMethods(r *reader, pool Pool) []*Method {
	n := int(r.u2())
	out := make([]*Method, 0, n)
	for i := 0; i < n; i++ {
		m := &Method{AccessFlags: r.u2(), Name: pool.UTF8(r.u2()), Descriptor: pool.UTF8(r.u2())}
		m.Attributes = parseAttributes(r, pool)
		if d, ok := findAttr(m.Attributes, "Signature"); ok && len(d) >= 2 {
			m.Signature = pool.UTF8(binary.BigEndian.Uint16(d))
		}
		if d, ok := findAttr(m.Attributes, "MethodParameters"); ok {
			m.Parameters = parseParameters(d, pool)
			m.MethodParameters = m.Parameters
		}
		if d, ok := findAttr(m.Attributes, "Code"); ok {
			m.Code = parseCode(d, pool)
		}
		if d, ok := findAttr(m.Attributes, "Exceptions"); ok && len(d) >= 2 {
			m.Exceptions = parseClassList(d, pool)
		}
		out = append(out, m)
	}
	return out
}

func parseCode(data []byte, pool Pool) *Code {
	r := &reader{b: data}
	c := &Code{MaxStack: r.u2(), MaxLocals: r.u2()}
	l := int(r.u4())
	c.Bytes = r.bytes(l)
	n := int(r.u2())
	for i := 0; i < n; i++ {
		start, end, handler, catchIdx := r.u2(), r.u2(), r.u2(), r.u2()
		c.Exceptions = append(c.Exceptions, ExceptionEntry{
			StartPC:        start,
			EndPC:          end,
			HandlerPC:      handler,
			CatchType:      pool.ClassName(catchIdx),
			CatchTypeIndex: catchIdx,
		})
	}
	c.Attributes = parseAttributes(r, pool)
	c.LineNumbers = parseLineNumbers(c.Attributes)
	c.LocalVariables = parseLocalVariables(c.Attributes, pool)
	return c
}

func parseAttributes(r *reader, pool Pool) []Attribute {
	n := int(r.u2())
	out := make([]Attribute, 0, n)
	for i := 0; i < n; i++ {
		name := pool.UTF8(r.u2())
		l := int(r.u4())
		out = append(out, Attribute{Name: name, Data: r.bytes(l)})
	}
	return out
}

// LineNumberTable returns pc -> source line pairs. When multiple tables are
// present, later entries for the same pc win.
func (c *Code) LineNumberTable(pool Pool) map[uint16]uint16 {
	out := map[uint16]uint16{}
	if c == nil {
		return out
	}
	lines := c.LineNumbers
	if lines == nil {
		lines = parseLineNumbers(c.Attributes)
	}
	for _, ln := range lines {
		out[ln.PC] = ln.Line
	}
	return out
}

// LocalVariables returns the decoded LocalVariableTable entries.
func (c *Code) LocalVarTable(pool Pool) []LocalVar {
	if c == nil {
		return nil
	}
	if c.LocalVariables != nil {
		return c.LocalVariables
	}
	return parseLocalVariables(c.Attributes, pool)
}

func (c *Code) LocalVariableTable(pool Pool) []LocalVar {
	return c.LocalVarTable(pool)
}

type LocalVar struct {
	StartPC    uint16
	Length     uint16
	Name       string
	Descriptor string
	Index      uint16
	Slot       uint16 // alias for Index
}

func (c *Class) String() string { return "class " + c.Name }

// IsPublic reports whether the class is public.
func (c *Class) IsPublic() bool { return c.AccessFlags&AccPublic != 0 }

// JdkName converts an internal name to a dotted name.
func JdkName(internal string) string { return strings.ReplaceAll(internal, "/", ".") }
