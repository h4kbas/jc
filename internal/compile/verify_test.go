package compile

import (
	"bytes"
	"strings"
	"testing"

	"github.com/h4kbas/jc/internal/classfile"
)

type testExc struct {
	start, end, handler uint16
	catch               string
}

type testMethod struct {
	access     uint16
	name       string
	desc       string
	maxStack   uint16
	maxLocals  uint16
	code       []byte
	exceptions []testExc
	stackmap   []byte // raw StackMapTable attribute payload, nil omits it
}

type testClass struct {
	major   uint16
	entries [][]byte
	utf     map[string]uint16
	classes map[string]uint16
}

func newTestClass(major uint16) *testClass {
	return &testClass{major: major, utf: map[string]uint16{}, classes: map[string]uint16{}}
}

func (b *testClass) add(raw ...byte) uint16 {
	b.entries = append(b.entries, raw)
	return uint16(len(b.entries))
}

func (b *testClass) utf8(s string) uint16 {
	if i, ok := b.utf[s]; ok {
		return i
	}
	raw := []byte{1, byte(len(s) >> 8), byte(len(s))}
	raw = append(raw, s...)
	i := b.add(raw...)
	b.utf[s] = i
	return i
}

func (b *testClass) class(name string) uint16 {
	if i, ok := b.classes[name]; ok {
		return i
	}
	n := b.utf8(name)
	i := b.add(7, byte(n>>8), byte(n))
	b.classes[name] = i
	return i
}

func (b *testClass) nameType(name, desc string) uint16 {
	n, d := b.utf8(name), b.utf8(desc)
	return b.add(12, byte(n>>8), byte(n), byte(d>>8), byte(d))
}

func (b *testClass) methodRef(owner, name, desc string) uint16 {
	c, nt := b.class(owner), b.nameType(name, desc)
	return b.add(10, byte(c>>8), byte(c), byte(nt>>8), byte(nt))
}

func (b *testClass) fieldRef(owner, name, desc string) uint16 {
	c, nt := b.class(owner), b.nameType(name, desc)
	return b.add(9, byte(c>>8), byte(c), byte(nt>>8), byte(nt))
}

func (b *testClass) interfaceMethodRef(owner, name, desc string) uint16 {
	c, nt := b.class(owner), b.nameType(name, desc)
	return b.add(11, byte(c>>8), byte(c), byte(nt>>8), byte(nt))
}

func (b *testClass) build(t *testing.T, name string, methods []testMethod) (*classfile.Class, *classfile.Method) {
	t.Helper()
	b.utf8("Code")
	b.utf8("StackMapTable")
	this := b.class(name)
	sup := b.class("java/lang/Object")
	for i := range methods {
		b.utf8(methods[i].name)
		b.utf8(methods[i].desc)
		for _, e := range methods[i].exceptions {
			if e.catch != "" {
				b.class(e.catch)
			}
		}
	}
	var w bytes.Buffer
	w.Write([]byte{0xCA, 0xFE, 0xBA, 0xBE})
	u2 := func(v uint16) { w.WriteByte(byte(v >> 8)); w.WriteByte(byte(v)) }
	u4 := func(v uint32) {
		w.WriteByte(byte(v >> 24))
		w.WriteByte(byte(v >> 16))
		w.WriteByte(byte(v >> 8))
		w.WriteByte(byte(v))
	}
	u2(0)
	u2(b.major)
	u2(uint16(len(b.entries) + 1))
	for _, e := range b.entries {
		w.Write(e)
	}
	u2(0x0021)
	u2(this)
	u2(sup)
	u2(0) // interfaces
	u2(0) // fields
	u2(uint16(len(methods)))
	for _, m := range methods {
		u2(m.access)
		u2(b.utf8(m.name))
		u2(b.utf8(m.desc))
		var body bytes.Buffer
		bu2 := func(v uint16) { body.WriteByte(byte(v >> 8)); body.WriteByte(byte(v)) }
		bu4 := func(v uint32) {
			body.WriteByte(byte(v >> 24))
			body.WriteByte(byte(v >> 16))
			body.WriteByte(byte(v >> 8))
			body.WriteByte(byte(v))
		}
		bu2(m.maxStack)
		bu2(m.maxLocals)
		bu4(uint32(len(m.code)))
		body.Write(m.code)
		bu2(uint16(len(m.exceptions)))
		for _, e := range m.exceptions {
			bu2(e.start)
			bu2(e.end)
			bu2(e.handler)
			if e.catch == "" {
				bu2(0)
			} else {
				bu2(b.class(e.catch))
			}
		}
		attrs := 0
		if m.stackmap != nil {
			attrs++
		}
		bu2(uint16(attrs))
		if m.stackmap != nil {
			bu2(b.utf8("StackMapTable"))
			bu4(uint32(len(m.stackmap)))
			body.Write(m.stackmap)
		}
		u2(1) // method attributes
		u2(b.utf8("Code"))
		u4(uint32(body.Len()))
		w.Write(body.Bytes())
	}
	u2(0) // class attributes
	cf, err := classfile.Parse(w.Bytes())
	if err != nil {
		t.Fatalf("parse generated class: %v", err)
	}
	if len(cf.Methods) != len(methods) {
		t.Fatalf("parsed %d methods, want %d", len(cf.Methods), len(methods))
	}
	return cf, cf.Methods[0]
}

func smData(entries ...[]byte) []byte {
	out := []byte{byte(len(entries) >> 8), byte(len(entries))}
	for _, e := range entries {
		out = append(out, e...)
	}
	return out
}
func smSame(delta byte) []byte { return []byte{delta} }
func smFull(offset uint16, locals, stack [][]byte) []byte {
	out := []byte{255, byte(offset >> 8), byte(offset), byte(len(locals) >> 8), byte(len(locals))}
	for _, l := range locals {
		out = append(out, l...)
	}
	out = append(out, byte(len(stack)>>8), byte(len(stack)))
	for _, s := range stack {
		out = append(out, s...)
	}
	return out
}
func vti(tag byte) []byte         { return []byte{tag} }
func vtiObject(idx uint16) []byte { return []byte{7, byte(idx >> 8), byte(idx)} }
func vtiUninit(off uint16) []byte { return []byte{8, byte(off >> 8), byte(off)} }

func analyzeMethod(t *testing.T, cf *classfile.Class, m *classfile.Method) (*Analysis, error) {
	t.Helper()
	return Analyze(cf, m)
}

func wantVerifyError(t *testing.T, cf *classfile.Class, m *classfile.Method, sub string) {
	t.Helper()
	_, err := analyzeMethod(t, cf, m)
	if err == nil {
		t.Fatalf("expected verification error containing %q, got nil", sub)
	}
	if !strings.Contains(err.Error(), sub) {
		t.Fatalf("error %q does not contain %q", err, sub)
	}
}

func TestVerifyValidStackMap(t *testing.T) {
	b := newTestClass(52)
	code := []byte{0x1a, 0x99, 0x00, 0x05, 0x04, 0xac, 0x05, 0xac}
	cf, m := b.build(t, "T", []testMethod{{
		access: 0x0009, name: "f", desc: "(Z)I", maxStack: 1, maxLocals: 1, code: code,
		stackmap: smData(smSame(6)),
	}})
	a, err := analyzeMethod(t, cf, m)
	if err != nil {
		t.Fatalf("Analyze: %v", err)
	}
	if len(a.Before[6]) != 0 || len(a.After[6]) != 1 || a.After[6][0] != kInt {
		t.Fatalf("unexpected frame at 6: before=%v after=%v", a.Before[6], a.After[6])
	}
}

func TestVerifyMissingBranchFrame(t *testing.T) {
	b := newTestClass(52)
	code := []byte{0x1a, 0x99, 0x00, 0x05, 0x04, 0xac, 0x05, 0xac}
	cf, m := b.build(t, "T", []testMethod{{
		access: 0x0009, name: "f", desc: "(Z)I", maxStack: 1, maxLocals: 1, code: code,
	}})
	wantVerifyError(t, cf, m, "stack map frame at branch target 6")
}

func TestVerifyUnreachableCode(t *testing.T) {
	t.Run("no frame", func(t *testing.T) {
		b := newTestClass(52)
		code := []byte{0x04, 0xac, 0x05, 0xac}
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "()I", maxStack: 1, maxLocals: 0, code: code,
		}})
		wantVerifyError(t, cf, m, "expecting a stack map frame at 2")
	})
	t.Run("framed valid dead code", func(t *testing.T) {
		b := newTestClass(52)
		code := []byte{0x04, 0xac, 0x05, 0xac}
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "()I", maxStack: 1, maxLocals: 0, code: code,
			stackmap: smData(smSame(2)),
		}})
		a, err := analyzeMethod(t, cf, m)
		if err != nil {
			t.Fatalf("Analyze: %v", err)
		}
		if _, ok := a.Before[2]; !ok {
			t.Fatalf("dead but framed instruction at 2 was not analyzed")
		}
	})
	t.Run("framed invalid dead code", func(t *testing.T) {
		b := newTestClass(52)
		code := []byte{0x04, 0xac, 0x57, 0xac}
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "()I", maxStack: 1, maxLocals: 0, code: code,
			stackmap: smData(smSame(2)),
		}})
		wantVerifyError(t, cf, m, "operand stack underflow")
	})
	t.Run("fallthrough off end", func(t *testing.T) {
		b := newTestClass(52)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "()I", maxStack: 1, maxLocals: 0, code: []byte{0x04, 0x57},
		}})
		wantVerifyError(t, cf, m, "falls through the end")
	})
}

func TestVerifyMalformedStackMap(t *testing.T) {
	t.Run("truncated", func(t *testing.T) {
		b := newTestClass(52)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "()I", maxStack: 1, maxLocals: 0, code: []byte{0x04, 0xac},
			stackmap: []byte{0x00, 0x01},
		}})
		wantVerifyError(t, cf, m, "truncated StackMapTable")
	})
	t.Run("reserved tag", func(t *testing.T) {
		b := newTestClass(52)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "()I", maxStack: 1, maxLocals: 0, code: []byte{0x04, 0xac},
			stackmap: smData([]byte{128}),
		}})
		wantVerifyError(t, cf, m, "reserved stack map frame tag")
	})
	t.Run("offset outside code", func(t *testing.T) {
		b := newTestClass(52)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "()I", maxStack: 1, maxLocals: 0, code: []byte{0x04, 0xac},
			stackmap: smData(smSame(5)),
		}})
		wantVerifyError(t, cf, m, "outside code")
	})
	t.Run("offset mid instruction", func(t *testing.T) {
		b := newTestClass(52)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "()I", maxStack: 1, maxLocals: 0, code: []byte{0x10, 0x05, 0xac},
			stackmap: smData(smSame(1)),
		}})
		wantVerifyError(t, cf, m, "not an instruction boundary")
	})
	t.Run("object vti not class", func(t *testing.T) {
		b := newTestClass(52)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "()I", maxStack: 1, maxLocals: 0, code: []byte{0x04, 0xac},
			stackmap: smData(smFull(0, nil, [][]byte{vtiObject(b.utf8("java/lang/String"))})),
		}})
		wantVerifyError(t, cf, m, "is not a class")
	})
	t.Run("uninitialized not new", func(t *testing.T) {
		b := newTestClass(52)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "()I", maxStack: 1, maxLocals: 0, code: []byte{0x04, 0xac},
			stackmap: smData(smFull(0, nil, [][]byte{vtiUninit(0)})),
		}})
		wantVerifyError(t, cf, m, "not a new instruction")
	})
}

func TestVerifyTypeMismatchAndMerge(t *testing.T) {
	branchCode := []byte{0x04, 0x1a, 0x99, 0x00, 0x06, 0x57, 0x05, 0xac, 0xac}
	// iconst_1; iload_0; ifeq -> 8; pop; iconst_2; ireturn; ireturn
	t.Run("branch stack mismatch", func(t *testing.T) {
		b := newTestClass(52)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "(Z)I", maxStack: 2, maxLocals: 1, code: branchCode,
			stackmap: smData(smFull(8, nil, [][]byte{vti(2)})),
		}})
		wantVerifyError(t, cf, m, "stack[0] type int is not assignable to float")
	})
	t.Run("branch stack depth mismatch", func(t *testing.T) {
		b := newTestClass(52)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "(Z)I", maxStack: 2, maxLocals: 1, code: branchCode,
			stackmap: smData(smFull(8, nil, nil)),
		}})
		wantVerifyError(t, cf, m, "stack depth")
	})
	t.Run("branch local mismatch", func(t *testing.T) {
		b := newTestClass(52)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "(Z)I", maxStack: 2, maxLocals: 1, code: branchCode,
			stackmap: smData(smFull(8, [][]byte{vti(2)}, [][]byte{vti(1)})),
		}})
		wantVerifyError(t, cf, m, "local 0 type int is not assignable to float")
	})
	t.Run("wrong local load", func(t *testing.T) {
		b := newTestClass(52)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "(I)I", maxStack: 1, maxLocals: 1, code: []byte{0x22, 0xac},
		}})
		wantVerifyError(t, cf, m, "fload expects local 0 of type float")
	})
	t.Run("store float then load int", func(t *testing.T) {
		b := newTestClass(52)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "()I", maxStack: 1, maxLocals: 1,
			code: []byte{0x0b, 0x43, 0x1a, 0xac},
		}})
		wantVerifyError(t, cf, m, "iload expects local 0 of type int")
	})
	t.Run("category 2 store invalidates other half", func(t *testing.T) {
		b := newTestClass(52)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "()V", maxStack: 2, maxLocals: 2,
			code: []byte{0x09, 0x3f, 0x03, 0x3c, 0x1e, 0x57, 0xb1},
		}})
		// lconst_0; lstore_0; iconst_0; istore_1; lload_0; pop; return
		wantVerifyError(t, cf, m, "lload expects local 0 of type long")
	})
	t.Run("return type mismatch", func(t *testing.T) {
		b := newTestClass(52)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "()I", maxStack: 1, maxLocals: 0,
			code: []byte{0x0b, 0xae}, // fconst_0; freturn
		}})
		wantVerifyError(t, cf, m, "return type float is not assignable to int")
	})
	t.Run("max stack exceeded", func(t *testing.T) {
		b := newTestClass(52)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "()I", maxStack: 1, maxLocals: 0,
			code: []byte{0x04, 0x04, 0x60, 0xac},
		}})
		wantVerifyError(t, cf, m, "exceeds max_stack")
	})
	t.Run("max locals too small", func(t *testing.T) {
		b := newTestClass(52)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "(J)V", maxStack: 0, maxLocals: 1, code: []byte{0xb1},
		}})
		wantVerifyError(t, cf, m, "max_locals")
	})
}

func TestVerifyUninitializedObjects(t *testing.T) {
	t.Run("return uninitialized", func(t *testing.T) {
		b := newTestClass(52)
		c := b.class("C")
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "()LC;", maxStack: 1, maxLocals: 0,
			code: []byte{0xbb, byte(c >> 8), byte(c), 0xb0},
		}})
		wantVerifyError(t, cf, m, "uninitialized")
	})
	t.Run("valid new init", func(t *testing.T) {
		b := newTestClass(52)
		c := b.class("C")
		init := b.methodRef("C", "<init>", "()V")
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "()LC;", maxStack: 2, maxLocals: 0,
			code: []byte{0xbb, byte(c >> 8), byte(c), 0x59, 0xb7, byte(init >> 8), byte(init), 0xb0},
		}})
		a, err := analyzeMethod(t, cf, m)
		if err != nil {
			t.Fatalf("Analyze: %v", err)
		}
		if got := a.After[0]; len(got) != 1 || got[0] != kRef {
			t.Fatalf("new after kinds = %v", got)
		}
	})
	t.Run("wrong constructor owner", func(t *testing.T) {
		b := newTestClass(52)
		c := b.class("C")
		init := b.methodRef("D", "<init>", "()V")
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "()LC;", maxStack: 2, maxLocals: 0,
			code: []byte{0xbb, byte(c >> 8), byte(c), 0x59, 0xb7, byte(init >> 8), byte(init), 0xb0},
		}})
		wantVerifyError(t, cf, m, "does not match new")
	})
	t.Run("putfield on uninitializedThis", func(t *testing.T) {
		b := newTestClass(52)
		fld := b.fieldRef("T", "x", "I")
		objInit := b.methodRef("java/lang/Object", "<init>", "()V")
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0001, name: "<init>", desc: "()V", maxStack: 2, maxLocals: 1,
			code: []byte{0x2a, 0x04, 0xb5, byte(fld >> 8), byte(fld), 0x2a, 0xb7, byte(objInit >> 8), byte(objInit), 0xb1},
		}})
		if _, err := analyzeMethod(t, cf, m); err != nil {
			t.Fatalf("Analyze: %v", err)
		}
	})
	t.Run("getfield on uninitializedThis", func(t *testing.T) {
		b := newTestClass(52)
		fld := b.fieldRef("T", "x", "I")
		objInit := b.methodRef("java/lang/Object", "<init>", "()V")
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0001, name: "<init>", desc: "()V", maxStack: 2, maxLocals: 1,
			code: []byte{0x2a, 0xb4, byte(fld >> 8), byte(fld), 0x57, 0x2a, 0xb7, byte(objInit >> 8), byte(objInit), 0xb1},
		}})
		wantVerifyError(t, cf, m, "uninitialized")
	})
}

func TestVerifyExceptionHandlers(t *testing.T) {
	t.Run("missing handler frame", func(t *testing.T) {
		b := newTestClass(52)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "()I", maxStack: 1, maxLocals: 0,
			code:       []byte{0x04, 0xac, 0x04, 0xac},
			exceptions: []testExc{{0, 2, 2, ""}},
		}})
		wantVerifyError(t, cf, m, "expecting a stack map frame at handler 2")
	})
	t.Run("handler wrong stack type", func(t *testing.T) {
		b := newTestClass(52)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "()I", maxStack: 1, maxLocals: 0,
			code:       []byte{0x04, 0xac, 0x04, 0xac},
			exceptions: []testExc{{0, 2, 2, ""}},
			stackmap:   smData(smFull(2, nil, [][]byte{vti(1)})),
		}})
		wantVerifyError(t, cf, m, "not assignable to")
	})
	t.Run("valid handler", func(t *testing.T) {
		b := newTestClass(52)
		th := b.class("java/lang/Throwable")
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "()I", maxStack: 1, maxLocals: 0,
			code:       []byte{0x04, 0xac, 0x57, 0x04, 0xac},
			exceptions: []testExc{{0, 2, 2, ""}},
			stackmap:   smData(smFull(2, nil, [][]byte{vtiObject(th)})),
		}})
		if _, err := analyzeMethod(t, cf, m); err != nil {
			t.Fatalf("Analyze: %v", err)
		}
	})
	t.Run("bad exception range", func(t *testing.T) {
		b := newTestClass(52)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "()I", maxStack: 1, maxLocals: 0,
			code:       []byte{0x04, 0xac},
			exceptions: []testExc{{2, 1, 0, ""}},
		}})
		wantVerifyError(t, cf, m, "empty or reversed")
	})
}

func TestVerifyHugeExceptionTable(t *testing.T) {
	b := newTestClass(52)
	th := b.class("java/lang/Throwable")
	excs := make([]testExc, 2048)
	for i := range excs {
		excs[i] = testExc{0, 2, 2, ""}
	}
	cf, m := b.build(t, "T", []testMethod{{
		access: 0x0009, name: "f", desc: "()I", maxStack: 1, maxLocals: 0,
		code:       []byte{0x04, 0xac, 0x57, 0x04, 0xac},
		exceptions: excs,
		stackmap:   smData(smFull(2, nil, [][]byte{vtiObject(th)})),
	}})
	if _, err := analyzeMethod(t, cf, m); err != nil {
		t.Fatalf("Analyze huge exception table: %v", err)
	}
}

func TestVerifyLegacyInference(t *testing.T) {
	code := []byte{0x1a, 0x99, 0x00, 0x05, 0x04, 0xac, 0x05, 0xac}
	for _, major := range []uint16{49, 50} {
		t.Run("branch no frame", func(t *testing.T) {
			b := newTestClass(major)
			cf, m := b.build(t, "T", []testMethod{{
				access: 0x0009, name: "f", desc: "(Z)I", maxStack: 1, maxLocals: 1, code: code,
			}})
			if _, err := analyzeMethod(t, cf, m); err != nil {
				t.Fatalf("Analyze v%d: %v", major, err)
			}
		})
	}
	t.Run("dead code ignored", func(t *testing.T) {
		b := newTestClass(49)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "()I", maxStack: 1, maxLocals: 0,
			code: []byte{0x04, 0xac, 0x57, 0xac},
		}})
		a, err := analyzeMethod(t, cf, m)
		if err != nil {
			t.Fatalf("Analyze: %v", err)
		}
		if _, ok := a.Before[2]; ok {
			t.Fatalf("unreachable legacy code should not be analyzed")
		}
	})
	t.Run("v50 with stackmap must match", func(t *testing.T) {
		b := newTestClass(50)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "(Z)I", maxStack: 1, maxLocals: 1, code: code,
			stackmap: smData(smSame(6)),
		}})
		if _, err := analyzeMethod(t, cf, m); err != nil {
			t.Fatalf("Analyze: %v", err)
		}
		b2 := newTestClass(50)
		badCode := []byte{0x04, 0x1a, 0x99, 0x00, 0x06, 0x57, 0x05, 0xac, 0xac}
		cf2, m2 := b2.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "(Z)I", maxStack: 2, maxLocals: 1, code: badCode,
			stackmap: smData(smFull(8, nil, [][]byte{vti(2)})),
		}})
		wantVerifyError(t, cf2, m2, "not assignable")
	})
}

func TestWorldAssignableUnresolvedOptionalBase(t *testing.T) {
	w := &World{Classes: map[string]*ClassInfo{
		"app/Service": {
			Name: "app/Service",
			CF:   &classfile.Class{Name: "app/Service", SuperName: "opt/Base"},
		},
		"opt/Base":    {Name: "opt/Base", Missing: true},
		"opt/Target":  {Name: "opt/Target", CF: &classfile.Class{Name: "opt/Target"}},
		"opt/Unknown": {Name: "opt/Unknown", Missing: true},
	}}
	if !w.assignableName("app/Service", "opt/Target") {
		t.Fatal("class with unresolved superclass should be conservatively assignable")
	}
	if !w.assignableName("opt/Base", "opt/Target") {
		t.Fatal("missing source class should be conservatively assignable")
	}
	if !w.assignableName("app/Service", "opt/Unknown") {
		t.Fatal("missing target class should be conservatively assignable")
	}
}

func TestWorldAssignableBuiltinInterfaceSuper(t *testing.T) {
	w := &World{Classes: map[string]*ClassInfo{
		"app/FloatIterator": {
			Name:    "app/FloatIterator",
			IsIface: true,
			CF: &classfile.Class{
				Name:       "app/FloatIterator",
				Interfaces: []string{"java/util/PrimitiveIterator"},
			},
		},
		"java/util/PrimitiveIterator": {
			Name:      "java/util/PrimitiveIterator",
			IsIface:   true,
			IsBuiltin: true,
			Sup:       &ClassInfo{Name: "java/util/Iterator", IsIface: true, IsBuiltin: true},
		},
		"java/util/Iterator": {
			Name:      "java/util/Iterator",
			IsIface:   true,
			IsBuiltin: true,
		},
	}}
	if !w.assignableName("app/FloatIterator", "java/util/Iterator") {
		t.Fatal("builtin interface Super metadata should make PrimitiveIterator assignable to Iterator")
	}
}
