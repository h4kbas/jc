package compile

import (
	"bytes"
	"crypto/sha1"
	"encoding/binary"
	"fmt"
	"sort"
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
	"github.com/h4kbas/jc/internal/llvm"
)

const (
	serialFlagSerializable   = 1
	serialFlagExternalizable = 2
	serialFlagEnum           = 4
	serialFlagRecord         = 8
	serialFlagSuidFromField  = 16
)

type serialFieldInfo struct {
	name   string
	desc   string
	offset int
}

type serialClassInfo struct {
	ci     *ClassInfo
	suid   int64
	flags  int32
	fields []serialFieldInfo
}

// builtinSerializable reports whether a runtime-defined class is one of the
// serializable types handled directly by the runtime.
func builtinSerializable(name string) bool {
	switch name {
	case "java/lang/String", "java/lang/Enum", "java/lang/Number",
		"java/lang/Integer", "java/lang/Long", "java/lang/Short", "java/lang/Byte",
		"java/lang/Float", "java/lang/Double", "java/lang/Boolean", "java/lang/Character",
		"java/math/BigInteger", "java/math/BigDecimal",
		"java/util/Date",
		"java/util/ArrayList", "java/util/LinkedList",
		"java/util/HashMap", "java/util/LinkedHashMap", "java/util/IdentityHashMap",
		"java/util/HashSet", "java/util/LinkedHashSet",
		"java/util/Hashtable", "java/util/Properties", "java/util/TreeMap", "java/util/TreeSet",
		"java/util/EnumSet", "java/util/EnumSet$SerializationProxy", "java/util/UUID",
		"java/util/Collections$UnmodifiableCollection", "java/util/Collections$UnmodifiableSet",
		"java/util/Collections$UnmodifiableList", "java/util/Collections$UnmodifiableRandomAccessList",
		"java/util/Collections$UnmodifiableMap", "java/util/Collections$UnmodifiableSortedSet",
		"java/util/Collections$UnmodifiableNavigableSet", "java/util/Collections$UnmodifiableSortedMap",
		"java/util/Collections$UnmodifiableNavigableMap",
		"java/util/Collections$SingletonList", "java/util/Collections$SingletonSet",
		"java/util/Collections$SingletonMap", "java/util/Collections$CopiesList",
		"java/util/Collections$EmptyList", "java/util/Collections$EmptySet",
		"java/util/Collections$EmptyMap", "java/util/Collections$ReverseComparator":
		return true
	}
	return false
}

func (w *World) classExtendsName(ci *ClassInfo, name string) bool {
	for c := ci; c != nil; c = c.Sup {
		if c.Name == name {
			return true
		}
	}
	return false
}

func (w *World) classImplements(ci *ClassInfo, target string) bool {
	seen := map[string]bool{}
	var visit func(*ClassInfo) bool
	visit = func(c *ClassInfo) bool {
		if c == nil || seen[c.Name] {
			return false
		}
		seen[c.Name] = true
		if c.Name == target {
			return true
		}
		if target == "java/io/Serializable" && c.Name == "java/io/Externalizable" {
			return true
		}
		if c.IsBuiltin || c.CF == nil {
			if target == "java/io/Serializable" && builtinSerializable(c.Name) {
				return true
			}
			return false
		}
		for _, in := range c.Ifaces {
			if visit(in) {
				return true
			}
		}
		return visit(c.Sup)
	}
	return visit(ci)
}

func explicitSerialUID(ci *ClassInfo) (found bool, value int64, hasConst bool) {
	if ci.CF == nil {
		return false, 0, false
	}
	for _, f := range ci.CF.Fields {
		if f.Name != "serialVersionUID" || f.Descriptor != "J" {
			continue
		}
		if f.AccessFlags&classfile.AccStatic == 0 || f.AccessFlags&classfile.AccFinal == 0 {
			continue
		}
		found = true
		switch v := f.Constant.(type) {
		case int64:
			return true, v, true
		case int32:
			return true, int64(v), true
		}
		return true, 0, false
	}
	return false, 0, false
}

func writeJavaInt(buf *bytes.Buffer, v int32) {
	var b [4]byte
	binary.BigEndian.PutUint32(b[:], uint32(v))
	buf.Write(b[:])
}

func writeJavaUTF(buf *bytes.Buffer, s string) {
	units := make([]uint16, 0, len(s))
	for _, r := range s {
		if r <= 0xFFFF {
			units = append(units, uint16(r))
		} else {
			r -= 0x10000
			units = append(units, uint16(0xD800+(r>>10)), uint16(0xDC00+(r&0x3FF)))
		}
	}
	var enc []byte
	for _, c := range units {
		switch {
		case c >= 1 && c <= 0x7F:
			enc = append(enc, byte(c))
		case c <= 0x7FF:
			enc = append(enc, byte(0xC0|(c>>6)), byte(0x80|(c&0x3F)))
		default:
			enc = append(enc, byte(0xE0|(c>>12)), byte(0x80|((c>>6)&0x3F)), byte(0x80|(c&0x3F)))
		}
	}
	var hdr [2]byte
	binary.BigEndian.PutUint16(hdr[:], uint16(len(enc)))
	buf.Write(hdr[:])
	buf.Write(enc)
}

// defaultSerialUID computes the JVM default serialVersionUID using the
// ObjectStreamClass.computeDefaultSUID algorithm.
func defaultSerialUID(ci *ClassInfo) int64 {
	cf := ci.CF
	if cf == nil {
		return 0
	}
	var buf bytes.Buffer
	writeJavaUTF(&buf, strings.ReplaceAll(ci.Name, "/", "."))
	classMods := int(cf.AccessFlags & (classfile.AccPublic | classfile.AccFinal | classfile.AccInterface | classfile.AccAbstract))
	methodCount := 0
	for _, m := range cf.Methods {
		if m.Name != "<init>" && m.Name != "<clinit>" {
			methodCount++
		}
	}
	if classMods&classfile.AccInterface != 0 {
		if methodCount > 0 {
			classMods |= classfile.AccAbstract
		} else {
			classMods &^= classfile.AccAbstract
		}
	}
	writeJavaInt(&buf, int32(classMods))
	ifaces := make([]string, 0, len(cf.Interfaces))
	for _, in := range cf.Interfaces {
		ifaces = append(ifaces, strings.ReplaceAll(in, "/", "."))
	}
	sort.Strings(ifaces)
	for _, in := range ifaces {
		writeJavaUTF(&buf, in)
	}
	fields := append([]*classfile.Field(nil), cf.Fields...)
	sort.SliceStable(fields, func(i, j int) bool { return fields[i].Name < fields[j].Name })
	for _, f := range fields {
		mods := int(f.AccessFlags & (classfile.AccPublic | classfile.AccPrivate | classfile.AccProtected |
			classfile.AccStatic | classfile.AccFinal | classfile.AccVolatile | classfile.AccTransient))
		if mods&classfile.AccPrivate != 0 && mods&(classfile.AccStatic|classfile.AccTransient) != 0 {
			continue
		}
		writeJavaUTF(&buf, f.Name)
		writeJavaInt(&buf, int32(mods))
		writeJavaUTF(&buf, f.Descriptor)
	}
	hasClinit := false
	for _, m := range cf.Methods {
		if m.Name == "<clinit>" {
			hasClinit = true
			break
		}
	}
	if hasClinit {
		writeJavaUTF(&buf, "<clinit>")
		writeJavaInt(&buf, int32(classfile.AccStatic))
		writeJavaUTF(&buf, "()V")
	}
	methodMask := int(classfile.AccPublic | classfile.AccPrivate | classfile.AccProtected |
		classfile.AccStatic | classfile.AccFinal | classfile.AccSynchronized |
		classfile.AccNative | classfile.AccAbstract | classfile.AccStrict)
	var ctors, methods []*classfile.Method
	for _, m := range cf.Methods {
		switch m.Name {
		case "<init>":
			ctors = append(ctors, m)
		case "<clinit>":
		default:
			methods = append(methods, m)
		}
	}
	sort.SliceStable(ctors, func(i, j int) bool { return ctors[i].Descriptor < ctors[j].Descriptor })
	for _, m := range ctors {
		mods := int(m.AccessFlags) & methodMask
		if mods&classfile.AccPrivate != 0 {
			continue
		}
		writeJavaUTF(&buf, "<init>")
		writeJavaInt(&buf, int32(mods))
		writeJavaUTF(&buf, strings.ReplaceAll(m.Descriptor, "/", "."))
	}
	sort.SliceStable(methods, func(i, j int) bool {
		if methods[i].Name != methods[j].Name {
			return methods[i].Name < methods[j].Name
		}
		return methods[i].Descriptor < methods[j].Descriptor
	})
	for _, m := range methods {
		mods := int(m.AccessFlags) & methodMask
		if mods&classfile.AccPrivate != 0 {
			continue
		}
		writeJavaUTF(&buf, m.Name)
		writeJavaInt(&buf, int32(mods))
		writeJavaUTF(&buf, strings.ReplaceAll(m.Descriptor, "/", "."))
	}
	sum := sha1.Sum(buf.Bytes())
	var hash uint64
	n := len(sum)
	if n > 8 {
		n = 8
	}
	for i := n - 1; i >= 0; i-- {
		hash = (hash << 8) | uint64(sum[i])
	}
	return int64(hash)
}

func isPrimitiveDesc(desc string) bool {
	return desc != "" && desc[0] != 'L' && desc[0] != '['
}

func (w *World) buildSerialClassInfo(ci *ClassInfo) serialClassInfo {
	info := serialClassInfo{ci: ci}
	isEnum := w.classExtendsName(ci, "java/lang/Enum")
	isRecord := w.classExtendsName(ci, "java/lang/Record")
	serializable := isEnum || w.classImplements(ci, "java/io/Serializable")
	externalizable := w.classImplements(ci, "java/io/Externalizable")
	if serializable {
		info.flags |= serialFlagSerializable
	}
	if externalizable {
		info.flags |= serialFlagExternalizable
	}
	if isEnum {
		info.flags |= serialFlagEnum
	}
	if isRecord {
		info.flags |= serialFlagRecord
	}
	if found, val, hasConst := explicitSerialUID(ci); found {
		if hasConst {
			info.suid = val
		} else {
			info.flags |= serialFlagSuidFromField
		}
	} else if serializable && !isEnum && !isRecord {
		info.suid = defaultSerialUID(ci)
	}
	if ci.CF != nil && !ci.IsIface && !externalizable {
		for _, f := range ci.CF.Fields {
			if f.AccessFlags&(classfile.AccStatic|classfile.AccTransient) != 0 {
				continue
			}
			off, ok := ci.Fields[f.Name+f.Descriptor]
			if !ok {
				continue
			}
			info.fields = append(info.fields, serialFieldInfo{name: f.Name, desc: f.Descriptor, offset: off})
		}
		sort.SliceStable(info.fields, func(i, j int) bool {
			pi, pj := isPrimitiveDesc(info.fields[i].desc), isPrimitiveDesc(info.fields[j].desc)
			if pi != pj {
				return pi
			}
			return info.fields[i].name < info.fields[j].name
		})
	}
	return info
}

func serialFieldsSym(class string) string { return "SERF_" + mangle(class) }

// EmitSerialTables emits per-class serialization metadata (serialVersionUID,
// flags and serializable instance fields) for the runtime object streams.
func (w *World) EmitSerialTables(m *llvm.Module) (string, int) {
	if !w.serialization {
		return "", 0
	}
	var entries []serialClassInfo
	for _, name := range w.Order {
		ci := w.Classes[name]
		if ci == nil || ci.CF == nil {
			continue
		}
		entries = append(entries, w.buildSerialClassInfo(ci))
	}
	if len(entries) == 0 {
		return "", 0
	}
	var sb strings.Builder
	fmt.Fprintf(&sb, "@jc_serial = internal global [%d x %%jc_serial_class] [", len(entries))
	for i, e := range entries {
		if i > 0 {
			sb.WriteString(", ")
		}
		fsym, fcount := "ptr null", 0
		if len(e.fields) > 0 {
			fsym = "ptr @" + serialFieldsSym(e.ci.Name)
			fcount = len(e.fields)
			var fb strings.Builder
			fmt.Fprintf(&fb, "@%s = internal global [%d x %%jc_serial_field] [", serialFieldsSym(e.ci.Name), len(e.fields))
			for j, sf := range e.fields {
				if j > 0 {
					fb.WriteString(", ")
				}
				fmt.Fprintf(&fb, "%%jc_serial_field { ptr @raw.%d, ptr @raw.%d, i32 %d, i32 0 }",
					w.RawID(sf.name), w.RawID(sf.desc), sf.offset)
			}
			fb.WriteString("]")
			m.AddGlobal(fb.String())
		}
		fmt.Fprintf(&sb, "%%jc_serial_class { ptr @%s, i64 %d, %s, i32 %d, i32 %d }",
			classSym(e.ci.Name), e.suid, fsym, fcount, e.flags)
	}
	sb.WriteString("]")
	m.AddGlobal(sb.String())
	return "@jc_serial", len(entries)
}
