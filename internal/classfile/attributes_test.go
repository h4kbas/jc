package classfile

import "testing"

type attrBuilder struct {
	name uint16
	data []byte
}

type classBuilder struct {
	pool     []byte
	poolNext uint16
}

func newClassBuilder() *classBuilder { return &classBuilder{poolNext: 1} }

func (b *classBuilder) utf8(s string) uint16 {
	idx := b.poolNext
	b.poolNext++
	b.pool = append(b.pool, TagUtf8, byte(len(s)>>8), byte(len(s)))
	b.pool = append(b.pool, s...)
	return idx
}

func (b *classBuilder) class(name string) uint16 {
	u := b.utf8(name)
	return b.raw(TagClass, putU2(u))
}

func (b *classBuilder) nameAndType(name, desc string) uint16 {
	n := b.utf8(name)
	d := b.utf8(desc)
	return b.raw(TagNameAndType, append(putU2(n), putU2(d)...))
}

func (b *classBuilder) methodHandle(ref uint16) uint16 {
	return b.raw(TagMethodHandle, append([]byte{6}, putU2(ref)...))
}

func (b *classBuilder) methodRef(owner, name, desc string) uint16 {
	c := b.class(owner)
	nt := b.nameAndType(name, desc)
	return b.raw(TagMethodref, append(putU2(c), putU2(nt)...))
}

func (b *classBuilder) raw(tag byte, payload []byte) uint16 {
	idx := b.poolNext
	b.poolNext++
	b.pool = append(b.pool, tag)
	b.pool = append(b.pool, payload...)
	return idx
}

func putU2(v uint16) []byte { return []byte{byte(v >> 8), byte(v)} }
func putU4(v uint32) []byte {
	return []byte{byte(v >> 24), byte(v >> 16), byte(v >> 8), byte(v)}
}

func encodeAttrs(attrs []attrBuilder) []byte {
	out := putU2(uint16(len(attrs)))
	for _, a := range attrs {
		out = append(out, putU2(a.name)...)
		out = append(out, putU4(uint32(len(a.data)))...)
		out = append(out, a.data...)
	}
	return out
}

func TestParseDebugAndReflectionAttributes(t *testing.T) {
	b := newClassBuilder()
	thisClass := b.class("pkg/Sample$Inner")
	superClass := b.class("java/lang/Object")
	outerClass := b.class("pkg/Outer")
	innerName := b.utf8("Inner")
	sourceIdx := b.utf8("Sample.java")
	sigIdx := b.utf8("Ljava/lang/Object;Lpkg/Iface;")
	enclosingNT := b.nameAndType("make", "(I)V")
	permitted1 := b.class("pkg/Sub1")
	permitted2 := b.class("pkg/Sub2")
	nestMember1 := b.class("pkg/Sample")
	nestMember2 := b.class("pkg/Sample$Other")
	compName := b.utf8("value")
	compDesc := b.utf8("Ljava/lang/String;")
	compSig := b.utf8("Ljava/lang/Comparable<Ljava/lang/String;>;")
	recordName := b.utf8("Record")
	sigAttr := b.utf8("Signature")
	fieldName := b.utf8("field")
	fieldDesc := b.utf8("I")
	fieldSig := b.utf8("Ljava/lang/Number;")
	methodName := b.utf8("run")
	methodDesc := b.utf8("(ILjava/lang/String;)V")
	methodSig := b.utf8("(ILjava/lang/String;)V")
	paramA := b.utf8("count")
	paramB := b.utf8("label")
	methodParamAttr := b.utf8("MethodParameters")
	codeName := b.utf8("Code")
	lineAttr := b.utf8("LineNumberTable")
	localAttr := b.utf8("LocalVariableTable")
	lineVarName := b.utf8("count")
	lineVarDesc := b.utf8("I")
	sourceAttr := b.utf8("SourceFile")
	sigName := b.utf8("Signature")
	innerAttr := b.utf8("InnerClasses")
	enclosingAttr := b.utf8("EnclosingMethod")
	permittedAttr := b.utf8("PermittedSubclasses")
	nestHostAttr := b.utf8("NestHost")
	nestMembersAttr := b.utf8("NestMembers")
	bsmAttr := b.utf8("BootstrapMethods")
	customName := b.utf8("Custom")
	customAttr := b.utf8("Custom")
	ref := b.methodRef("pkg/Bootstrap", "bootstrap", "()V")
	handle := b.methodHandle(ref)
	arg1 := b.utf8("arg-one")

	// Field with Signature.
	fieldAttrs := encodeAttrs([]attrBuilder{{name: sigAttr, data: putU2(fieldSig)}})
	fieldInfo := append(putU2(AccPrivate), append(putU2(fieldName), putU2(fieldDesc)...)...)
	fieldInfo = append(fieldInfo, fieldAttrs...)

	// Code with two LineNumberTables and two LocalVariableTables.
	lineTable := func(entries ...[2]uint16) []byte {
		d := putU2(uint16(len(entries)))
		for _, e := range entries {
			d = append(d, putU2(e[0])...)
			d = append(d, putU2(e[1])...)
		}
		return d
	}
	localTable := func(entries ...[4]uint16) []byte {
		d := putU2(uint16(len(entries)))
		for _, e := range entries {
			d = append(d, putU2(e[0])...)
			d = append(d, putU2(e[1])...)
			d = append(d, putU2(e[2])...)
			d = append(d, putU2(e[3])...)
			d = append(d, putU2(0)...)
		}
		return d
	}
	codeData := putU2(3)
	codeData = append(codeData, putU2(3)...)
	codeData = append(codeData, putU4(1)...)
	codeData = append(codeData, 0xB1)        // return
	codeData = append(codeData, putU2(0)...) // exception table
	codeData = append(codeData, encodeAttrs([]attrBuilder{
		{name: lineAttr, data: lineTable([2]uint16{0, 10}, [2]uint16{4, 12})},
		{name: lineAttr, data: lineTable([2]uint16{8, 15})},
		{name: localAttr, data: localTable([4]uint16{0, 3, lineVarName, lineVarDesc})},
		{name: localAttr, data: localTable([4]uint16{0, 1, paramB, lineVarDesc})},
	})...)

	methodAttrs := encodeAttrs([]attrBuilder{
		{name: sigAttr, data: putU2(methodSig)},
		{name: methodParamAttr, data: func() []byte {
			d := []byte{3}
			d = append(d, putU2(paramA)...)
			d = append(d, putU2(AccFinal)...)
			d = append(d, putU2(0)...) // unnamed synthetic parameter
			d = append(d, putU2(AccSynthetic)...)
			d = append(d, putU2(paramB)...)
			d = append(d, putU2(AccMandated)...)
			return d
		}()},
		{name: codeName, data: codeData},
	})
	methodInfo := append(putU2(AccPublic), append(putU2(methodName), putU2(methodDesc)...)...)
	methodInfo = append(methodInfo, methodAttrs...)

	// Record component attrs.
	recordData := putU2(1)
	recordData = append(recordData, putU2(compName)...)
	recordData = append(recordData, putU2(compDesc)...)
	recordData = append(recordData, encodeAttrs([]attrBuilder{
		{name: sigAttr, data: putU2(compSig)},
		{name: customAttr, data: []byte{1, 2, 3}},
	})...)
	innerData := putU2(2)
	innerData = append(innerData, putU2(thisClass)...)
	innerData = append(innerData, putU2(outerClass)...)
	innerData = append(innerData, putU2(innerName)...)
	innerData = append(innerData, putU2(AccPrivate|AccStatic)...)
	innerData = append(innerData, putU2(customName)...)
	innerData = append(innerData, putU2(0)...) // anonymous outer
	innerData = append(innerData, putU2(0)...) // no name
	innerData = append(innerData, putU2(AccStatic)...)

	bsmData := putU2(1)
	bsmData = append(bsmData, putU2(handle)...)
	bsmData = append(bsmData, putU2(2)...)
	bsmData = append(bsmData, putU2(arg1)...)
	bsmData = append(bsmData, putU2(permitted1)...)

	classAttrs := encodeAttrs([]attrBuilder{
		{name: sourceAttr, data: putU2(sourceIdx)},
		{name: sigName, data: putU2(sigIdx)},
		{name: innerAttr, data: innerData},
		{name: enclosingAttr, data: append(putU2(outerClass), putU2(enclosingNT)...)},
		{name: permittedAttr, data: append(putU2(2), append(putU2(permitted1), putU2(permitted2)...)...)},
		{name: nestHostAttr, data: putU2(outerClass)},
		{name: nestMembersAttr, data: append(putU2(2), append(putU2(nestMember1), putU2(nestMember2)...)...)},
		{name: recordName, data: recordData},
		{name: bsmAttr, data: bsmData},
	})

	var out []byte
	out = append(out, 0xCA, 0xFE, 0xBA, 0xBE)
	out = append(out, putU2(0)...)
	out = append(out, putU2(65)...)
	out = append(out, putU2(b.poolNext)...)
	out = append(out, b.pool...)
	out = append(out, putU2(AccPublic|AccFinal)...)
	out = append(out, putU2(thisClass)...)
	out = append(out, putU2(superClass)...)
	out = append(out, putU2(0)...) // interfaces
	out = append(out, putU2(1)...) // fields
	out = append(out, fieldInfo...)
	out = append(out, putU2(1)...) // methods
	out = append(out, methodInfo...)
	out = append(out, classAttrs...)

	c, err := Parse(out)
	if err != nil {
		t.Fatalf("Parse: %v", err)
	}
	if c.Name != "pkg/Sample$Inner" || c.SourceFile != "Sample.java" {
		t.Fatalf("class identity/source = %q %q", c.Name, c.SourceFile)
	}
	if c.Signature != "Ljava/lang/Object;Lpkg/Iface;" {
		t.Fatalf("class signature = %q", c.Signature)
	}
	if !c.Sealed || len(c.Permitted) != 2 || c.Permitted[0] != "pkg/Sub1" ||
		len(c.PermittedSubclasses) != 2 || c.PermittedSubclasses[1] != "pkg/Sub2" {
		t.Fatalf("permitted = %#v / %#v sealed=%v", c.Permitted, c.PermittedSubclasses, c.Sealed)
	}
	if c.NestHost != "pkg/Outer" || len(c.NestMembers) != 2 || c.NestMembers[1] != "pkg/Sample$Other" {
		t.Fatalf("nest = %q %#v", c.NestHost, c.NestMembers)
	}
	if len(c.InnerClasses) != 2 {
		t.Fatalf("inner classes = %#v", c.InnerClasses)
	}
	ic := c.InnerClass("pkg/Sample$Inner")
	if ic == nil || ic.Outer != "pkg/Outer" || ic.InnerName != "Inner" ||
		ic.Name != ic.Inner || ic.OuterName != ic.Outer || ic.AccessFlags != AccPrivate|AccStatic {
		t.Fatalf("inner entry = %#v", ic)
	}
	if !c.HasEnclosingMethod || c.EnclosingClass != "pkg/Outer" || c.EnclosingMethod != "make(I)V" ||
		c.EnclosingMethodName != "make" || c.EnclosingMethodDescriptor != "(I)V" {
		t.Fatalf("enclosing = %v %q %q %q %q", c.HasEnclosingMethod, c.EnclosingClass,
			c.EnclosingMethod, c.EnclosingMethodName, c.EnclosingMethodDescriptor)
	}
	if !c.HasRecord || !c.IsRecord() || len(c.Record()) != 1 {
		t.Fatalf("record = has:%v components:%#v", c.HasRecord, c.RecordComponents)
	}
	rc := c.RecordComponents[0]
	if rc.Name != "value" || rc.Descriptor != "Ljava/lang/String;" ||
		rc.Signature != "Ljava/lang/Comparable<Ljava/lang/String;>;" {
		t.Fatalf("record component = %#v", rc)
	}
	if _, ok := rc.Attr("Custom"); !ok {
		t.Fatal("record component custom attribute missing")
	}
	if len(c.Bootstraps) != 1 || len(c.BootstrapMethods) != 1 || c.Bootstraps[0].MethodHandle != handle ||
		len(c.Bootstraps[0].Args) != 2 || c.Bootstraps[0].Args[1] != permitted1 {
		t.Fatalf("bootstraps = %#v", c.Bootstraps)
	}
	if c.Bootstrap(0) == nil || c.Bootstrap(1) != nil {
		t.Fatal("Bootstrap(index) out of range behavior")
	}
	if len(c.Fields) != 1 || c.Fields[0].Signature != "Ljava/lang/Number;" {
		t.Fatalf("field signature = %#v", c.Fields[0])
	}
	if _, ok := c.Fields[0].Attr("Signature"); !ok {
		t.Fatal("field Attr missing")
	}
	m := c.Method("run", "(ILjava/lang/String;)V")
	if m == nil || m.Signature != "(ILjava/lang/String;)V" {
		t.Fatalf("method = %#v", m)
	}
	if len(m.Parameters) != 3 || len(m.MethodParameters) != 3 {
		t.Fatalf("parameters = %#v", m.Parameters)
	}
	if m.Parameters[0].Name != "count" || m.Parameters[0].AccessFlags != AccFinal ||
		m.Parameters[0].Flags != AccFinal {
		t.Fatalf("param 0 = %#v", m.Parameters[0])
	}
	if m.Parameters[1].Name != "" || m.Parameters[1].AccessFlags != AccSynthetic {
		t.Fatalf("param 1 = %#v", m.Parameters[1])
	}
	if m.Parameters[2].Name != "label" || m.Parameters[2].AccessFlags != AccMandated {
		t.Fatalf("param 2 = %#v", m.Parameters[2])
	}
	if _, ok := m.Attr("MethodParameters"); !ok {
		t.Fatal("method Attr missing")
	}
	if m.Code == nil {
		t.Fatal("method code missing")
	}
	lines := m.Code.LineNumberTable(c.Pool)
	if len(lines) != 3 || lines[0] != 10 || lines[4] != 12 || lines[8] != 15 {
		t.Fatalf("line table = %#v", lines)
	}
	if len(m.Code.LineNumbers) != 3 {
		t.Fatalf("decoded line numbers = %#v", m.Code.LineNumbers)
	}
	locals := m.Code.LocalVariableTable(c.Pool)
	if len(locals) != 2 || locals[0].Name != "count" || locals[0].Descriptor != "I" ||
		locals[1].Name != "label" || locals[0].Slot != 0 {
		t.Fatalf("local vars = %#v", locals)
	}
	if _, ok := m.Code.Attr("LineNumberTable"); !ok {
		t.Fatal("code Attr missing")
	}
}

func TestParseTruncatedAttributesReturnsError(t *testing.T) {
	// A valid minimal class with a truncated SourceFile attribute payload must
	// fail parse instead of panicking (the fuzz contract).
	minimal := minimalClass(0, 65)
	// Add one UTF8 entry and a class attribute whose declared data is short.
	b := make([]byte, 0, len(minimal)+32)
	b = append(b, 0xCA, 0xFE, 0xBA, 0xBE)
	b = append(b, putU2(0)...)
	b = append(b, putU2(65)...)
	b = append(b, putU2(2)...)
	b = append(b, TagUtf8, 0, 10)
	b = append(b, []byte("SourceFile")...)
	b = append(b, putU2(0)...) // access
	b = append(b, putU2(0)...) // this
	b = append(b, putU2(0)...) // super
	b = append(b, putU2(0)...) // interfaces
	b = append(b, putU2(0)...) // fields
	b = append(b, putU2(0)...) // methods
	b = append(b, putU2(1)...) // attributes
	b = append(b, putU2(1)...) // name index
	b = append(b, putU4(1)...) // declared length 1, but payload has 0
	if _, err := Parse(b); err == nil {
		t.Fatal("truncated attribute should fail parse")
	}
}
