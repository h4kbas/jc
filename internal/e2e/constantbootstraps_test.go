package e2e

import (
	"os"
	"path/filepath"
	"testing"
)

// classWriter builds a minimal JVM class file for tests that need bytecode
// features javac does not emit from Java source (such as ConstantDynamic).
type classWriter struct {
	pool     []byte
	poolNext uint16
	bsms     []bsmEntry
}

type bsmEntry struct {
	handle uint16
	args   []uint16
}

func newClassWriter() *classWriter { return &classWriter{poolNext: 1} }

func put2(b []byte, v uint16) []byte { return append(b, byte(v>>8), byte(v)) }

func (w *classWriter) raw(tag byte, payload ...byte) uint16 {
	idx := w.poolNext
	w.poolNext++
	w.pool = append(w.pool, tag)
	w.pool = append(w.pool, payload...)
	return idx
}

func (w *classWriter) utf8(s string) uint16 {
	idx := w.poolNext
	w.poolNext++
	w.pool = append(w.pool, 1)
	w.pool = put2(w.pool, uint16(len(s)))
	w.pool = append(w.pool, s...)
	return idx
}

func (w *classWriter) addClass(name string) uint16 {
	n := w.utf8(name)
	return w.raw(7, byte(n>>8), byte(n))
}

func (w *classWriter) nat(name, desc string) uint16 {
	n := w.utf8(name)
	d := w.utf8(desc)
	return w.raw(12, byte(n>>8), byte(n), byte(d>>8), byte(d))
}

func (w *classWriter) methodref(owner, name, desc string) uint16 {
	c := w.addClass(owner)
	nt := w.nat(name, desc)
	return w.raw(10, byte(c>>8), byte(c), byte(nt>>8), byte(nt))
}

func (w *classWriter) fieldref(owner, name, desc string) uint16 {
	c := w.addClass(owner)
	nt := w.nat(name, desc)
	return w.raw(9, byte(c>>8), byte(c), byte(nt>>8), byte(nt))
}

func (w *classWriter) integer(v int32) uint16 {
	return w.raw(3, byte(v>>24), byte(v>>16), byte(v>>8), byte(v))
}

func (w *classWriter) string(s string) uint16 {
	u := w.utf8(s)
	return w.raw(8, byte(u>>8), byte(u))
}

func (w *classWriter) methodHandle(kind byte, owner, name, desc string) uint16 {
	ref := w.methodref(owner, name, desc)
	return w.raw(15, kind, byte(ref>>8), byte(ref))
}

func (w *classWriter) dynamic(bsm uint16, name, desc string) uint16 {
	nt := w.nat(name, desc)
	return w.raw(17, byte(bsm>>8), byte(bsm), byte(nt>>8), byte(nt))
}

func (w *classWriter) methodType(desc string) uint16 {
	u := w.utf8(desc)
	return w.raw(16, byte(u>>8), byte(u))
}

func (w *classWriter) invokeDynamic(bsm uint16, name, desc string) uint16 {
	nt := w.nat(name, desc)
	return w.raw(18, byte(bsm>>8), byte(bsm), byte(nt>>8), byte(nt))
}

func (w *classWriter) addBSM(handle uint16, args ...uint16) uint16 {
	idx := uint16(len(w.bsms))
	w.bsms = append(w.bsms, bsmEntry{handle: handle, args: args})
	return idx
}

type methodCode struct {
	w    *classWriter
	code []byte
}

func (m *methodCode) getOut() {
	ref := m.w.fieldref("java/lang/System", "out", "Ljava/io/PrintStream;")
	m.code = append(m.code, 0xB2, byte(ref>>8), byte(ref))
}

func (m *methodCode) emitLdc(idx uint16) {
	m.code = append(m.code, 0x13, byte(idx>>8), byte(idx))
}

func (m *methodCode) emitLdc2(idx uint16) {
	m.code = append(m.code, 0x14, byte(idx>>8), byte(idx))
}

func (m *methodCode) println(desc string) {
	ref := m.w.methodref("java/io/PrintStream", "println", desc)
	m.code = append(m.code, 0xB6, byte(ref>>8), byte(ref))
}

func TestConstantBootstraps(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	src := filepath.Join(tmp, "Shapes.java")
	if err := os.WriteFile(src, []byte(`enum Color { RED, GREEN }
class Helper {
    static final int ANSWER = 42;
    static int twice(int x) { return x * 2; }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "21", "-d", classes, src)

	w := newClassWriter()
	lookupDesc := "(Ljava/lang/invoke/MethodHandles$Lookup;Ljava/lang/String;Ljava/lang/Class;)Ljava/lang/Object;"
	lookupClassDesc := "(Ljava/lang/invoke/MethodHandles$Lookup;Ljava/lang/String;Ljava/lang/Class;Ljava/lang/Class;)Ljava/lang/Object;"
	enumDesc := "(Ljava/lang/invoke/MethodHandles$Lookup;Ljava/lang/String;Ljava/lang/Class;)Ljava/lang/Enum;"
	classDesc := "(Ljava/lang/invoke/MethodHandles$Lookup;Ljava/lang/String;Ljava/lang/Class;)Ljava/lang/Class;"
	explicitDesc := "(Ljava/lang/invoke/MethodHandles$Lookup;Ljava/lang/String;Ljava/lang/Class;Ljava/lang/Object;)Ljava/lang/Object;"
	invokeDesc := "(Ljava/lang/invoke/MethodHandles$Lookup;Ljava/lang/String;Ljava/lang/Class;Ljava/lang/invoke/MethodHandle;[Ljava/lang/Object;)Ljava/lang/Object;"

	bsmGet3 := w.methodHandle(6, "java/lang/invoke/ConstantBootstraps", "getStaticFinal", lookupDesc)
	bsmGet4 := w.methodHandle(6, "java/lang/invoke/ConstantBootstraps", "getStaticFinal", lookupClassDesc)
	bsmEnum := w.methodHandle(6, "java/lang/invoke/ConstantBootstraps", "enumConstant", enumDesc)
	bsmNull := w.methodHandle(6, "java/lang/invoke/ConstantBootstraps", "nullConstant", lookupDesc)
	bsmPrim := w.methodHandle(6, "java/lang/invoke/ConstantBootstraps", "primitiveClass", classDesc)
	bsmCast := w.methodHandle(6, "java/lang/invoke/ConstantBootstraps", "explicitCast", explicitDesc)
	bsmInvoke := w.methodHandle(6, "java/lang/invoke/ConstantBootstraps", "invoke", invokeDesc)

	helperClass := w.addClass("Helper")
	bsmIdxGet3 := w.addBSM(bsmGet3)
	bsmIdxGet4 := w.addBSM(bsmGet4, helperClass)
	bsmIdxEnum := w.addBSM(bsmEnum)
	bsmIdxNull := w.addBSM(bsmNull)
	bsmIdxPrim := w.addBSM(bsmPrim)
	bsmIdxCastLong := w.addBSM(bsmCast, w.integer(42))
	bsmIdxCastByte := w.addBSM(bsmCast, w.integer(300))
	bsmIdxCastObj := w.addBSM(bsmCast, w.integer(42))
	bsmIdxCastStr := w.addBSM(bsmCast, w.string("hi"))
	twiceHandle := w.methodHandle(6, "Helper", "twice", "(I)I")
	bsmIdxInvoke := w.addBSM(bsmInvoke, twiceHandle, w.integer(21))

	cMax := w.dynamic(bsmIdxGet3, "MAX_VALUE", "I")
	cAnswer := w.dynamic(bsmIdxGet4, "ANSWER", "I")
	cGreen := w.dynamic(bsmIdxEnum, "GREEN", "LColor;")
	cNull := w.dynamic(bsmIdxNull, "nothing", "Ljava/lang/String;")
	cPrim := w.dynamic(bsmIdxPrim, "I", "Ljava/lang/Class;")
	cLong := w.dynamic(bsmIdxCastLong, "longCast", "J")
	cByte := w.dynamic(bsmIdxCastByte, "byteCast", "B")
	cObj := w.dynamic(bsmIdxCastObj, "boxed", "Ljava/lang/Object;")
	cStr := w.dynamic(bsmIdxCastStr, "text", "Ljava/lang/String;")
	cInv := w.dynamic(bsmIdxInvoke, "invoked", "I")

	m := &methodCode{w: w}
	m.getOut()
	m.emitLdc(cMax)
	m.println("(I)V")
	m.getOut()
	m.emitLdc(cAnswer)
	m.println("(I)V")
	m.getOut()
	m.emitLdc(cGreen)
	m.println("(Ljava/lang/Object;)V")
	m.getOut()
	m.emitLdc(cNull)
	m.println("(Ljava/lang/Object;)V")
	m.getOut()
	m.emitLdc(cPrim)
	getName := w.methodref("java/lang/Class", "getName", "()Ljava/lang/String;")
	m.code = append(m.code, 0xB6, byte(getName>>8), byte(getName))
	m.println("(Ljava/lang/String;)V")
	m.getOut()
	m.emitLdc2(cLong)
	m.println("(J)V")
	m.getOut()
	m.emitLdc(cByte)
	m.println("(I)V")
	m.getOut()
	m.emitLdc(cObj)
	m.println("(Ljava/lang/Object;)V")
	m.getOut()
	m.emitLdc(cStr)
	m.println("(Ljava/lang/String;)V")
	m.getOut()
	m.emitLdc(cInv)
	m.println("(I)V")
	code := append(append([]byte(nil), m.code...), 0xB1) // return

	// Add the remaining class/method/attribute names after all code references.
	this := w.addClass("Condy")
	super := w.addClass("java/lang/Object")
	codeNameIdx := w.utf8("Code")
	mname := w.utf8("main")
	mdesc := w.utf8("([Ljava/lang/String;)V")
	bsmName := w.utf8("BootstrapMethods")

	var body []byte
	body = put2(body, 3) // max_stack
	body = put2(body, 1) // max_locals
	body = append(body, byte(len(code)>>24), byte(len(code)>>16), byte(len(code)>>8), byte(len(code)))
	body = append(body, code...)
	body = put2(body, 0) // exception table
	body = put2(body, 0) // code attributes
	var methodInfo []byte
	methodInfo = put2(methodInfo, 0x0009) // public static
	methodInfo = put2(methodInfo, mname)
	methodInfo = put2(methodInfo, mdesc)
	methodInfo = put2(methodInfo, 1)
	methodInfo = put2(methodInfo, codeNameIdx)
	methodInfo = append(methodInfo, byte(len(body)>>24), byte(len(body)>>16), byte(len(body)>>8), byte(len(body)))
	methodInfo = append(methodInfo, body...)

	var bsmBody []byte
	bsmBody = put2(bsmBody, uint16(len(w.bsms)))
	for _, b := range w.bsms {
		bsmBody = put2(bsmBody, b.handle)
		bsmBody = put2(bsmBody, uint16(len(b.args)))
		for _, a := range b.args {
			bsmBody = put2(bsmBody, a)
		}
	}
	var classAttr []byte
	classAttr = put2(classAttr, bsmName)
	classAttr = append(classAttr, byte(len(bsmBody)>>24), byte(len(bsmBody)>>16), byte(len(bsmBody)>>8), byte(len(bsmBody)))
	classAttr = append(classAttr, bsmBody...)

	var out []byte
	out = append(out, 0xCA, 0xFE, 0xBA, 0xBE)
	out = put2(out, 0)
	out = put2(out, 65)
	out = put2(out, w.poolNext)
	out = append(out, w.pool...)
	out = put2(out, 0x0021)
	out = put2(out, this)
	out = put2(out, super)
	out = put2(out, 0) // interfaces
	out = put2(out, 0) // fields
	out = put2(out, 1) // methods
	out = append(out, methodInfo...)
	out = put2(out, 1) // class attributes
	out = append(out, classAttr...)
	if err := os.WriteFile(filepath.Join(classes, "Condy.class"), out, 0o644); err != nil {
		t.Fatal(err)
	}

	want := run(t, "", "java", "-cp", classes, "Condy")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "condy")
	run(t, "", jc, "build", "-main", "Condy", "-cp", classes, "-o", bin, filepath.Join(classes, "Condy.class"))
	got := run(t, "", bin)
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s\n--- jc ---\n%s\n--- jc stderr ---\n%s",
			want.out, got.out, got.err)
	}
	if got.code != want.code {
		t.Fatalf("exit code %d, want %d", got.code, want.code)
	}
}
