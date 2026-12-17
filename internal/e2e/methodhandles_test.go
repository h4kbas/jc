package e2e

import (
	"os"
	"path/filepath"
	"testing"
)

// TestLdcMethodTypeAndMethodHandle builds a class file that loads a
// CONSTANT_MethodType and CONSTANT_MethodHandle through ldc, exercising the
// java.lang.invoke constant-pool linkers.
func TestLdcMethodTypeAndMethodHandle(t *testing.T) {
	need(t, "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}

	w := newClassWriter()
	this := w.addClass("LdcMH")
	super := w.addClass("java/lang/Object")
	mtUtf := w.utf8("(I)I")
	methodType := w.raw(16, byte(mtUtf>>8), byte(mtUtf))
	handle := w.methodHandle(6, "LdcMH", "twice", "(I)I")
	getDesc := w.methodref("java/lang/invoke/MethodType", "toMethodDescriptorString", "()Ljava/lang/String;")
	invoke := w.methodref("java/lang/invoke/MethodHandle", "invokeExact", "(I)I")
	printStr := w.methodref("java/io/PrintStream", "println", "(Ljava/lang/String;)V")
	printInt := w.methodref("java/io/PrintStream", "println", "(I)V")
	outRef := w.fieldref("java/lang/System", "out", "Ljava/io/PrintStream;")

	var mainCode []byte
	ldc := func(idx uint16) { mainCode = append(mainCode, 0x13, byte(idx>>8), byte(idx)) }
	virt := func(ref uint16) { mainCode = append(mainCode, 0xB6, byte(ref>>8), byte(ref)) }
	getOut := func() { mainCode = append(mainCode, 0xB2, byte(outRef>>8), byte(outRef)) }
	getOut()
	ldc(methodType)
	virt(getDesc)
	virt(printStr)
	getOut()
	ldc(handle)
	mainCode = append(mainCode, 0x10, 21) // bipush 21
	virt(invoke)
	virt(printInt)
	mainCode = append(mainCode, 0xB1)

	twiceCode := []byte{0x1A, 0x05, 0x68, 0xAC} // iload_0, iconst_2, imul, ireturn

	codeNameIdx := w.utf8("Code")
	twiceName := w.utf8("twice")
	twiceDesc := w.utf8("(I)I")
	mainName := w.utf8("main")
	mainDesc := w.utf8("([Ljava/lang/String;)V")

	makeMethod := func(flags uint16, name, desc uint16, code []byte, maxStack, maxLocals uint16) []byte {
		var body []byte
		body = put2(body, maxStack)
		body = put2(body, maxLocals)
		body = append(body, byte(len(code)>>24), byte(len(code)>>16), byte(len(code)>>8), byte(len(code)))
		body = append(body, code...)
		body = put2(body, 0)
		body = put2(body, 0)
		var m []byte
		m = put2(m, flags)
		m = put2(m, name)
		m = put2(m, desc)
		m = put2(m, 1)
		m = put2(m, codeNameIdx)
		m = append(m, byte(len(body)>>24), byte(len(body)>>16), byte(len(body)>>8), byte(len(body)))
		m = append(m, body...)
		return m
	}

	twice := makeMethod(0x0009, twiceName, twiceDesc, twiceCode, 2, 1)
	mainM := makeMethod(0x0009, mainName, mainDesc, mainCode, 4, 1)

	var out []byte
	out = append(out, 0xCA, 0xFE, 0xBA, 0xBE)
	out = put2(out, 0)
	out = put2(out, 65)
	out = put2(out, w.poolNext)
	out = append(out, w.pool...)
	out = put2(out, 0x0021)
	out = put2(out, this)
	out = put2(out, super)
	out = put2(out, 0)
	out = put2(out, 0)
	out = put2(out, 2)
	out = append(out, twice...)
	out = append(out, mainM...)
	out = put2(out, 0)
	if err := os.WriteFile(filepath.Join(classes, "LdcMH.class"), out, 0o644); err != nil {
		t.Fatal(err)
	}

	want := run(t, "", "java", "-cp", classes, "LdcMH")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "ldcmh")
	r := run(t, "", jc, "build", "-main", "LdcMH", "-cp", classes, "-o", bin,
		filepath.Join(classes, "LdcMH.class"))
	if r.code != 0 {
		t.Fatalf("jc build: %s\n%s", r.err, r.out)
	}
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("run failed: %s", got.err)
	}
	if got.out != want.out {
		t.Fatalf("stdout = %q, want %q", got.out, want.out)
	}
}
