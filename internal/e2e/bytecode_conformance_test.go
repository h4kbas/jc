package e2e

import (
	"encoding/binary"
	"fmt"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"testing"

	"github.com/h4kbas/jc/internal/classfile"
)

// This file exercises bytecode shapes javac no longer emits (legacy jsr/ret,
// wide locals, unusual constant-pool entries, old class-file versions) and
// checks that malformed bytecode is rejected like HotSpot.

type confBSM struct {
	handle uint16
	args   []uint16
}

type confPool struct {
	data []byte
	next uint16
	bsms []confBSM
}

func newConfPool() *confPool { return &confPool{next: 1} }

func bcU2(b []byte, v uint16) []byte { return append(b, byte(v>>8), byte(v)) }
func bcU4(b []byte, v uint32) []byte {
	return append(b, byte(v>>24), byte(v>>16), byte(v>>8), byte(v))
}

func (p *confPool) raw(tag byte, payload ...byte) uint16 {
	idx := p.next
	p.next++
	p.data = append(p.data, tag)
	p.data = append(p.data, payload...)
	return idx
}

func (p *confPool) alloc(n uint16) uint16 {
	idx := p.next
	p.next += n
	return idx
}

func (p *confPool) utf8Value(s string) uint16 {
	b := bcU2(nil, uint16(len(s)))
	b = append(b, s...)
	return p.raw(1, b...)
}

func (p *confPool) class(name string) uint16 {
	return p.raw(7, bcU2(nil, p.utf8Value(name))...)
}

func (p *confPool) string(s string) uint16 {
	return p.raw(8, bcU2(nil, p.utf8Value(s))...)
}

func (p *confPool) nat(name, desc string) uint16 {
	b := bcU2(nil, p.utf8Value(name))
	b = bcU2(b, p.utf8Value(desc))
	return p.raw(12, b...)
}

func (p *confPool) methodref(owner, name, desc string) uint16 {
	b := bcU2(nil, p.class(owner))
	b = bcU2(b, p.nat(name, desc))
	return p.raw(10, b...)
}

func (p *confPool) fieldref(owner, name, desc string) uint16 {
	b := bcU2(nil, p.class(owner))
	b = bcU2(b, p.nat(name, desc))
	return p.raw(9, b...)
}

func (p *confPool) imethodref(owner, name, desc string) uint16 {
	b := bcU2(nil, p.class(owner))
	b = bcU2(b, p.nat(name, desc))
	return p.raw(11, b...)
}

func (p *confPool) integer(v int32) uint16 {
	return p.raw(3, bcU4(nil, uint32(v))...)
}

func (p *confPool) long(v int64) uint16 {
	idx := p.alloc(2)
	b := bcU4(nil, uint32(uint64(v)>>32))
	b = bcU4(b, uint32(v))
	p.data = append(p.data, 5)
	p.data = append(p.data, b...)
	return idx
}

func (p *confPool) floatBits(bits uint32) uint16 {
	return p.raw(4, bcU4(nil, bits)...)
}

func (p *confPool) doubleBits(bits uint64) uint16 {
	idx := p.alloc(2)
	p.data = append(p.data, 6)
	var b [8]byte
	binary.BigEndian.PutUint64(b[:], bits)
	p.data = append(p.data, b[:]...)
	return idx
}

func (p *confPool) methodType(desc string) uint16 {
	return p.raw(16, bcU2(nil, p.utf8Value(desc))...)
}

func (p *confPool) methodHandle(kind byte, ref uint16) uint16 {
	b := []byte{kind}
	b = bcU2(b, ref)
	return p.raw(15, b...)
}

func (p *confPool) dynamic(bsm uint16, name, desc string) uint16 {
	b := bcU2(nil, bsm)
	b = bcU2(b, p.nat(name, desc))
	return p.raw(17, b...)
}

func (p *confPool) invokeDynamic(bsm uint16, name, desc string) uint16 {
	b := bcU2(nil, bsm)
	b = bcU2(b, p.nat(name, desc))
	return p.raw(18, b...)
}

func (p *confPool) addBSM(handle uint16, args ...uint16) uint16 {
	idx := uint16(len(p.bsms))
	p.bsms = append(p.bsms, confBSM{handle: handle, args: args})
	return idx
}

type confMethod struct {
	access    uint16
	name      string
	desc      string
	maxStack  uint16
	maxLocals uint16
	code      []byte
}

type confAttr struct {
	name string
	data []byte
}

func buildConfClass(cp *confPool, name string, major, minor, access uint16, methods []confMethod, attrs []confAttr) []byte {
	codeName := cp.utf8Value("Code")
	classIdx := cp.class(name)
	var superIdx uint16
	if access&0x8000 == 0 {
		superIdx = cp.class("java/lang/Object")
	}
	if len(cp.bsms) > 0 {
		var data []byte
		data = bcU2(data, uint16(len(cp.bsms)))
		for _, bsm := range cp.bsms {
			data = bcU2(data, bsm.handle)
			data = bcU2(data, uint16(len(bsm.args)))
			for _, a := range bsm.args {
				data = bcU2(data, a)
			}
		}
		attrs = append(append([]confAttr(nil), attrs...), confAttr{name: "BootstrapMethods", data: data})
	}
	nameIdx := make([]uint16, len(methods))
	descIdx := make([]uint16, len(methods))
	for i, m := range methods {
		nameIdx[i] = cp.utf8Value(m.name)
		descIdx[i] = cp.utf8Value(m.desc)
	}
	attrNameIdx := make([]uint16, len(attrs))
	for i, a := range attrs {
		attrNameIdx[i] = cp.utf8Value(a.name)
	}

	out := []byte{0xCA, 0xFE, 0xBA, 0xBE}
	out = bcU2(out, minor)
	out = bcU2(out, major)
	out = bcU2(out, cp.next)
	out = append(out, cp.data...)
	out = bcU2(out, access)
	out = bcU2(out, classIdx)
	out = bcU2(out, superIdx)
	out = bcU2(out, 0) // interfaces
	out = bcU2(out, 0) // fields
	out = bcU2(out, uint16(len(methods)))
	for i, m := range methods {
		out = bcU2(out, m.access)
		out = bcU2(out, nameIdx[i])
		out = bcU2(out, descIdx[i])
		var body []byte
		body = bcU2(body, m.maxStack)
		body = bcU2(body, m.maxLocals)
		body = bcU4(body, uint32(len(m.code)))
		body = append(body, m.code...)
		body = bcU2(body, 0) // exception table
		body = bcU2(body, 0) // code attributes
		out = bcU2(out, 1)   // method attributes
		out = bcU2(out, codeName)
		out = bcU4(out, uint32(len(body)))
		out = append(out, body...)
	}
	out = bcU2(out, uint16(len(attrs)))
	for i, a := range attrs {
		out = bcU2(out, attrNameIdx[i])
		out = bcU4(out, uint32(len(a.data)))
		out = append(out, a.data...)
	}
	return out
}

func conformanceMain(cp *confPool, code []byte, maxStack, maxLocals uint16) confMethod {
	return confMethod{
		access:    0x0009,
		name:      "main",
		desc:      "([Ljava/lang/String;)V",
		maxStack:  maxStack,
		maxLocals: maxLocals,
		code:      code,
	}
}

func emitPrintString(code []byte, out, printRef, str uint16) []byte {
	code = append(code, 0xB2)
	code = bcU2(code, out)
	code = append(code, 0x13)
	code = bcU2(code, str)
	code = append(code, 0xB6)
	return bcU2(code, printRef)
}

func runConformanceClass(t *testing.T, jc, tmp, name string, data []byte) {
	t.Helper()
	dir := filepath.Join(tmp, name+"-classes")
	if err := os.MkdirAll(dir, 0o755); err != nil {
		t.Fatal(err)
	}
	path := filepath.Join(dir, name+".class")
	if err := os.WriteFile(path, data, 0o644); err != nil {
		t.Fatal(err)
	}
	want := run(t, "", "java", "-Xverify:all", "-cp", dir, name)
	if want.code != 0 {
		t.Fatalf("HotSpot rejected generated class: %s", want.err)
	}
	bin := filepath.Join(tmp, name+".bin")
	built := run(t, "", jc, "build", "-main", name, "-cp", dir, "-o", bin, path)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s", built.err)
	}
	got := run(t, "", bin)
	if got.out != want.out || got.code != want.code {
		t.Fatalf("differential mismatch\n--- java (%d) ---\n%s\n--- jc (%d) ---\n%s\n--- jc stderr ---\n%s",
			want.code, want.out, got.code, got.out, got.err)
	}
}

func requireBothReject(t *testing.T, jc, tmp, name string, data []byte) {
	t.Helper()
	dir := filepath.Join(tmp, name+"-classes")
	if err := os.MkdirAll(dir, 0o755); err != nil {
		t.Fatal(err)
	}
	path := filepath.Join(dir, name+".class")
	if err := os.WriteFile(path, data, 0o644); err != nil {
		t.Fatal(err)
	}
	want := run(t, "", "java", "-Xverify:all", "-cp", dir, name)
	if want.code == 0 {
		t.Fatalf("HotSpot unexpectedly accepted %s", name)
	}
	bin := filepath.Join(tmp, name+".bin")
	got := run(t, "", jc, "build", "-main", name, "-cp", dir, "-o", bin, path)
	if got.code == 0 {
		t.Fatalf("jc unexpectedly accepted %s", name)
	}
}

func TestBytecodeConformance(t *testing.T) {
	need(t, "java")
	jc := buildJC(t)
	tmp := t.TempDir()

	t.Run("OldClassVersions", func(t *testing.T) {
		for _, ver := range []struct {
			name         string
			major, minor uint16
		}{
			{"45.3", 45, 3},
			{"46", 46, 0},
			{"49", 49, 0},
			{"50", 50, 0},
			{"51", 51, 0},
			{"52", 52, 0},
		} {
			cp := newConfPool()
			out := cp.fieldref("java/lang/System", "out", "Ljava/io/PrintStream;")
			pr := cp.methodref("java/io/PrintStream", "println", "(Ljava/lang/String;)V")
			hi := cp.string("v" + ver.name)
			code := emitPrintString(nil, out, pr, hi)
			code = append(code, 0xB1)
			name := "V" + strings.ReplaceAll(ver.name, ".", "_")
			data := buildConfClass(cp, name, ver.major, ver.minor, 0x0021,
				[]confMethod{conformanceMain(cp, code, 3, 1)}, nil)
			t.Run(ver.name, func(t *testing.T) {
				runConformanceClass(t, jc, tmp, name, data)
			})
		}
	})

	t.Run("LegacyJsrRet", func(t *testing.T) {
		for _, major := range []uint16{49, 50} {
			cp := newConfPool()
			out := cp.fieldref("java/lang/System", "out", "Ljava/io/PrintStream;")
			pr := cp.methodref("java/io/PrintStream", "println", "(Ljava/lang/String;)V")
			strs := map[string]uint16{}
			for _, s := range []string{"A", "B", "C", "S"} {
				strs[s] = cp.string(s)
			}
			var code []byte
			code = emitPrintString(code, out, pr, strs["A"])
			jsrPC := len(code)
			afterFirst := emitPrintString(nil, out, pr, strs["B"])
			jsrwPC := jsrPC + 3 + len(afterFirst)
			afterSecond := emitPrintString(nil, out, pr, strs["C"])
			afterSecond = append(afterSecond, 0xB1)
			subPC := jsrwPC + 5 + len(afterSecond)
			code = append(code, 0xA8)
			code = bcU2(code, uint16(subPC-jsrPC))
			code = append(code, afterFirst...)
			code = append(code, 0xC9)
			code = bcU4(code, uint32(subPC-jsrwPC))
			code = append(code, afterSecond...)
			// Shared subroutine: astore_1; print S; ret 1.
			code = append(code, 0x4C)
			code = emitPrintString(code, out, pr, strs["S"])
			code = append(code, 0xA9, 0x01)
			name := "LegacyJsr" + func() string {
				if major == 49 {
					return "49"
				}
				return "50"
			}()
			data := buildConfClass(cp, name, major, 0, 0x0021,
				[]confMethod{conformanceMain(cp, code, 4, 2)}, nil)
			t.Run(name, func(t *testing.T) {
				runConformanceClass(t, jc, tmp, name, data)
			})
		}
	})

	t.Run("LegacyWideRet", func(t *testing.T) {
		cp := newConfPool()
		out := cp.fieldref("java/lang/System", "out", "Ljava/io/PrintStream;")
		pr := cp.methodref("java/io/PrintStream", "println", "(Ljava/lang/String;)V")
		a, b, s := cp.string("A"), cp.string("B"), cp.string("S")
		var code []byte
		code = emitPrintString(code, out, pr, a)
		jsrPC := len(code)
		after := emitPrintString(nil, out, pr, b)
		after = append(after, 0xB1)
		subPC := jsrPC + 3 + len(after)
		code = append(code, 0xA8)
		code = bcU2(code, uint16(subPC-jsrPC))
		code = append(code, after...)
		code = append(code, 0xC4, 0x3A, 0x01, 0x2C) // wide astore 300
		code = emitPrintString(code, out, pr, s)
		code = append(code, 0xC4, 0xA9, 0x01, 0x2C) // wide ret 300
		data := buildConfClass(cp, "LegacyWideRet", 49, 0, 0x0021,
			[]confMethod{conformanceMain(cp, code, 4, 302)}, nil)
		runConformanceClass(t, jc, tmp, "LegacyWideRet", data)
	})

	t.Run("WideInstructions", func(t *testing.T) {
		cp := newConfPool()
		out := cp.fieldref("java/lang/System", "out", "Ljava/io/PrintStream;")
		printInt := cp.methodref("java/io/PrintStream", "println", "(I)V")
		printStr := cp.methodref("java/io/PrintStream", "println", "(Ljava/lang/String;)V")
		text := cp.string("wide-ok")
		var code []byte
		code = append(code, 0x10, 0x07)                         // bipush 7
		code = append(code, 0xC4, 0x36, 0x01, 0x2C)             // wide istore 300
		code = append(code, 0xC4, 0x84, 0x01, 0x2C, 0xFF, 0xFE) // wide iinc 300, -2
		code = append(code, 0xB2)
		code = bcU2(code, out)
		code = append(code, 0xC4, 0x15, 0x01, 0x2C) // wide iload 300
		code = append(code, 0xB6)
		code = bcU2(code, printInt)
		code = append(code, 0x13)
		code = bcU2(code, text)
		code = append(code, 0xC4, 0x3A, 0x01, 0x2D) // wide astore 301
		code = append(code, 0xB2)
		code = bcU2(code, out)
		code = append(code, 0xC4, 0x19, 0x01, 0x2D) // wide aload 301
		code = append(code, 0xB6)
		code = bcU2(code, printStr)
		code = append(code, 0xB1)
		data := buildConfClass(cp, "WideInstructions", 52, 0, 0x0021,
			[]confMethod{conformanceMain(cp, code, 4, 302)}, nil)
		runConformanceClass(t, jc, tmp, "WideInstructions", data)
	})

	t.Run("UnusualConstantPool", func(t *testing.T) {
		cp := newConfPool()
		out := cp.fieldref("java/lang/System", "out", "Ljava/io/PrintStream;")
		pr := cp.methodref("java/io/PrintStream", "println", "(Ljava/lang/String;)V")
		hi := cp.string("cp-ok")
		code := emitPrintString(nil, out, pr, hi)
		code = append(code, 0xB1)
		// Unreferenced entries covering tags javac does not normally emit here,
		// including long/double two-slot entries and dynamic constants.
		cp.long(0x1122334455667788)
		cp.doubleBits(0x3FF8000000000000)
		cp.floatBits(0x40200000)
		cp.integer(42)
		cp.imethodref("java/lang/CharSequence", "length", "()I")
		cp.methodType("(Ljava/lang/String;)I")
		parseIntRef := cp.methodref("java/lang/Integer", "parseInt", "(Ljava/lang/String;)I")
		cp.methodHandle(6, parseIntRef)
		nullDesc := "(Ljava/lang/invoke/MethodHandles$Lookup;Ljava/lang/String;Ljava/lang/Class;)Ljava/lang/Object;"
		nullRef := cp.methodref("java/lang/invoke/ConstantBootstraps", "nullConstant", nullDesc)
		bsm := cp.addBSM(cp.methodHandle(6, nullRef))
		cp.dynamic(bsm, "unusedCondy", "Ljava/lang/String;")
		cp.invokeDynamic(bsm, "unusedIndy", "()Ljava/lang/Object;")
		data := buildConfClass(cp, "UnusualCP", 55, 0, 0x0021,
			[]confMethod{conformanceMain(cp, code, 3, 1)}, nil)
		runConformanceClass(t, jc, tmp, "UnusualCP", data)
	})
}

func TestBytecodeConformanceRejects(t *testing.T) {
	need(t, "java")
	jc := buildJC(t)
	tmp := t.TempDir()

	for _, op := range []byte{0xCA, 0xCB, 0xFD, 0xFE, 0xFF} {
		name := "Reserved"
		cp := newConfPool()
		code := []byte{op, 0xB1}
		data := buildConfClass(cp, name, 52, 0, 0x0021,
			[]confMethod{conformanceMain(cp, code, 1, 1)}, nil)
		t.Run("ReservedOpcode0x"+hexByte(op), func(t *testing.T) {
			requireBothReject(t, jc, tmp, name, data)
		})
	}

	t.Run("InvalidInvokeinterfaceCount", func(t *testing.T) {
		cp := newConfPool()
		ref := cp.imethodref("java/util/List", "size", "()I")
		code := []byte{0x01} // aconst_null
		code = append(code, 0xB9)
		code = bcU2(code, ref)
		code = append(code, 0x02, 0x00) // count=2 for ()I (should be 1)
		code = append(code, 0x57, 0xB1) // pop; return
		data := buildConfClass(cp, "InvokeinterfaceBadCount", 52, 0, 0x0021,
			[]confMethod{conformanceMain(cp, code, 1, 1)}, nil)
		requireBothReject(t, jc, tmp, "InvokeinterfaceBadCount", data)
	})

	t.Run("ZeroInvokeinterfaceCount", func(t *testing.T) {
		cp := newConfPool()
		ref := cp.imethodref("java/util/List", "size", "()I")
		code := []byte{0x01, 0xB9}
		code = bcU2(code, ref)
		code = append(code, 0x00, 0x00, 0x57, 0xB1)
		data := buildConfClass(cp, "InvokeinterfaceZeroCount", 52, 0, 0x0021,
			[]confMethod{conformanceMain(cp, code, 1, 1)}, nil)
		requireBothReject(t, jc, tmp, "InvokeinterfaceZeroCount", data)
	})

	t.Run("InvokeinterfaceReservedByte", func(t *testing.T) {
		cp := newConfPool()
		ref := cp.imethodref("java/util/List", "size", "()I")
		code := []byte{0x01, 0xB9}
		code = bcU2(code, ref)
		code = append(code, 0x01, 0x01, 0x57, 0xB1)
		data := buildConfClass(cp, "InvokeinterfaceReservedByte", 52, 0, 0x0021,
			[]confMethod{conformanceMain(cp, code, 1, 1)}, nil)
		requireBothReject(t, jc, tmp, "InvokeinterfaceReservedByte", data)
	})

	t.Run("ModernJsr", func(t *testing.T) {
		cp := newConfPool()
		data := buildConfClass(cp, "ModernJsr", 52, 0, 0x0021,
			[]confMethod{conformanceMain(cp, []byte{0xA8, 0x00, 0x03, 0xB1}, 1, 1)}, nil)
		requireBothReject(t, jc, tmp, "ModernJsr", data)
	})

	t.Run("ModernJsrW", func(t *testing.T) {
		cp := newConfPool()
		data := buildConfClass(cp, "ModernJsrW", 52, 0, 0x0021,
			[]confMethod{conformanceMain(cp, []byte{0xC9, 0, 0, 0, 3, 0xB1}, 1, 1)}, nil)
		requireBothReject(t, jc, tmp, "ModernJsrW", data)
	})

	t.Run("RetWithoutJsr", func(t *testing.T) {
		cp := newConfPool()
		data := buildConfClass(cp, "RetWithoutJsr", 49, 0, 0x0021,
			[]confMethod{conformanceMain(cp, []byte{0xA9, 0x00, 0xB1}, 1, 1)}, nil)
		requireBothReject(t, jc, tmp, "RetWithoutJsr", data)
	})

	t.Run("WideInvalidOpcode", func(t *testing.T) {
		cp := newConfPool()
		data := buildConfClass(cp, "WideInvalid", 52, 0, 0x0021,
			[]confMethod{conformanceMain(cp, []byte{0xC4, 0x00, 0xB1}, 1, 1)}, nil)
		requireBothReject(t, jc, tmp, "WideInvalid", data)
	})

	t.Run("WideIndexOutOfBounds", func(t *testing.T) {
		cp := newConfPool()
		code := []byte{0xC4, 0x15, 0x01, 0x2C, 0x57, 0xB1} // wide iload 300; pop; return
		data := buildConfClass(cp, "WideOOB", 52, 0, 0x0021,
			[]confMethod{conformanceMain(cp, code, 1, 1)}, nil)
		requireBothReject(t, jc, tmp, "WideOOB", data)
	})

	t.Run("LegacyTypeMismatch", func(t *testing.T) {
		cp := newConfPool()
		code := []byte{0x1A, 0x57, 0xB1} // iload_0 on String[]; pop; return
		data := buildConfClass(cp, "LegacyMismatch", 49, 0, 0x0021,
			[]confMethod{conformanceMain(cp, code, 1, 1)}, nil)
		requireBothReject(t, jc, tmp, "LegacyMismatch", data)
	})

	t.Run("MissingStackMap", func(t *testing.T) {
		cp := newConfPool()
		code := []byte{0x03, 0x99, 0x00, 0x04, 0xB1, 0xB1}
		data := buildConfClass(cp, "MissingFrame", 52, 0, 0x0021,
			[]confMethod{conformanceMain(cp, code, 1, 1)}, nil)
		requireBothReject(t, jc, tmp, "MissingFrame", data)
	})

	t.Run("UnknownConstantPoolTag", func(t *testing.T) {
		cp := newConfPool()
		cp.raw(2, 0, 0, 0, 0)
		data := buildConfClass(cp, "BadTag", 52, 0, 0x0021,
			[]confMethod{conformanceMain(cp, []byte{0xB1}, 0, 1)}, nil)
		requireBothReject(t, jc, tmp, "BadTag", data)
	})

	t.Run("NewTagInOldVersion", func(t *testing.T) {
		cp := newConfPool()
		ref := cp.methodref("java/lang/Integer", "parseInt", "(Ljava/lang/String;)I")
		cp.methodHandle(6, ref)
		data := buildConfClass(cp, "OldTag", 50, 0, 0x0021,
			[]confMethod{conformanceMain(cp, []byte{0xB1}, 0, 1)}, nil)
		requireBothReject(t, jc, tmp, "OldTag", data)
	})

	t.Run("InvalidMethodHandleKind", func(t *testing.T) {
		cp := newConfPool()
		ref := cp.methodref("java/lang/Integer", "parseInt", "(Ljava/lang/String;)I")
		cp.methodHandle(0, ref)
		data := buildConfClass(cp, "BadHandle", 52, 0, 0x0021,
			[]confMethod{conformanceMain(cp, []byte{0xB1}, 0, 1)}, nil)
		requireBothReject(t, jc, tmp, "BadHandle", data)
	})

	t.Run("BadClassReference", func(t *testing.T) {
		cp := newConfPool()
		num := cp.integer(7)
		cp.raw(7, bcU2(nil, num)...)
		data := buildConfClass(cp, "BadClassRef", 52, 0, 0x0021,
			[]confMethod{conformanceMain(cp, []byte{0xB1}, 0, 1)}, nil)
		requireBothReject(t, jc, tmp, "BadClassRef", data)
	})

	t.Run("UnsupportedVersion", func(t *testing.T) {
		// The fixture must be newer than both the host runtime and jc's parser
		// so it stays rejected when either supports a newer class-file major.
		runtimeMajor := runtimeJavaMajor(t)
		unsupportedMajor := runtimeMajor + 1
		if uint16(classfile.MaxMajorVersion) >= runtimeMajor {
			unsupportedMajor = uint16(classfile.MaxMajorVersion) + 1
		}
		for _, major := range []uint16{44, unsupportedMajor} {
			name := "BadVer"
			cp := newConfPool()
			data := buildConfClass(cp, name, major, 0, 0x0021,
				[]confMethod{conformanceMain(cp, []byte{0xB1}, 0, 1)}, nil)
			t.Run(fmt.Sprintf("major%d", major), func(t *testing.T) {
				requireBothReject(t, jc, tmp, name, data)
			})
		}
	})
}

func runtimeJavaMajor(t *testing.T) uint16 {
	t.Helper()
	r := run(t, "", "java", "-version")
	text := r.out + r.err
	for _, line := range strings.Split(text, "\n") {
		const marker = `version "`
		i := strings.Index(line, marker)
		if i < 0 {
			continue
		}
		rest := line[i+len(marker):]
		j := strings.IndexByte(rest, '"')
		if j < 0 {
			continue
		}
		ver := rest[:j]
		if strings.HasPrefix(ver, "1.") {
			ver = strings.TrimPrefix(ver, "1.")
		}
		if dot := strings.IndexByte(ver, '.'); dot >= 0 {
			ver = ver[:dot]
		}
		major, err := strconv.Atoi(ver)
		if err == nil && major > 0 {
			return uint16(major)
		}
	}
	t.Fatalf("unable to determine runtime Java major from java -version:\n%s", text)
	return 0
}

func hexByte(v byte) string {
	const digits = "0123456789ABCDEF"
	return string([]byte{digits[v>>4], digits[v&0xF]})
}
