package e2e

import (
	"os"
	"path/filepath"
	"testing"
)

// TestConstantBootstrapsVarHandle checks the ConstantBootstraps
// staticFieldVarHandle and arrayVarHandle factories on a condy class file.
func TestConstantBootstrapsVarHandle(t *testing.T) {
	need(t, "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}

	w := newClassWriter()
	lookup5 := "(Ljava/lang/invoke/MethodHandles$Lookup;Ljava/lang/String;Ljava/lang/Class;Ljava/lang/Class;Ljava/lang/Class;)Ljava/lang/invoke/VarHandle;"
	lookup4 := "(Ljava/lang/invoke/MethodHandles$Lookup;Ljava/lang/String;Ljava/lang/Class;Ljava/lang/Class;)Ljava/lang/invoke/VarHandle;"
	bsmField := w.methodHandle(6, "java/lang/invoke/ConstantBootstraps", "staticFieldVarHandle", lookup5)
	bsmArray := w.methodHandle(6, "java/lang/invoke/ConstantBootstraps", "arrayVarHandle", lookup4)
	clsSelf := w.addClass("CondyVH")
	strCls := w.addClass("java/lang/String")
	arrCls := w.addClass("[I")
	bsmIdxField := w.addBSM(bsmField, clsSelf, strCls)
	bsmIdxArray := w.addBSM(bsmArray, arrCls)
	cSF := w.dynamic(bsmIdxField, "SF", "Ljava/lang/invoke/VarHandle;")
	cArr := w.dynamic(bsmIdxArray, "arr", "Ljava/lang/invoke/VarHandle;")

	outRef := w.fieldref("java/lang/System", "out", "Ljava/io/PrintStream;")
	setStatic := w.methodref("java/lang/invoke/VarHandle", "set", "(Ljava/lang/String;)V")
	getStatic := w.methodref("java/lang/invoke/VarHandle", "get", "()Ljava/lang/Object;")
	setArr := w.methodref("java/lang/invoke/VarHandle", "set", "([III)V")
	getArr := w.methodref("java/lang/invoke/VarHandle", "get", "([II)Ljava/lang/Object;")
	printObj := w.methodref("java/io/PrintStream", "println", "(Ljava/lang/Object;)V")

	var code []byte
	emitLdc := func(idx uint16) { code = append(code, 0x13, byte(idx>>8), byte(idx)) }
	inv := func(ref uint16) { code = append(code, 0xB6, byte(ref>>8), byte(ref)) }
	getOut := func() { code = append(code, 0xB2, byte(outRef>>8), byte(outRef)) }
	emitLdc(cSF)
	emitLdc(w.string("hello"))
	inv(setStatic)
	getOut()
	emitLdc(cSF)
	inv(getStatic)
	inv(printObj)
	code = append(code, 0x04, 0xBC, 0x0A, 0x4C) // iconst_1, newarray int, astore_1
	emitLdc(cArr)
	code = append(code, 0x2B, 0x03, 0x10, 0x07) // aload_1, iconst_0, bipush 7
	inv(setArr)
	getOut()
	emitLdc(cArr)
	code = append(code, 0x2B, 0x03) // aload_1, iconst_0
	inv(getArr)
	inv(printObj)
	code = append(code, 0xB1)

	this := w.addClass("CondyVH")
	super := w.addClass("java/lang/Object")
	codeNameIdx := w.utf8("Code")
	mname := w.utf8("main")
	mdesc := w.utf8("([Ljava/lang/String;)V")
	bsmName := w.utf8("BootstrapMethods")
	sfName := w.utf8("SF")
	sfDesc := w.utf8("Ljava/lang/String;")

	var body []byte
	body = put2(body, 8)
	body = put2(body, 2)
	body = append(body, byte(len(code)>>24), byte(len(code)>>16), byte(len(code)>>8), byte(len(code)))
	body = append(body, code...)
	body = put2(body, 0)
	body = put2(body, 0)
	var methodInfo []byte
	methodInfo = put2(methodInfo, 0x0009)
	methodInfo = put2(methodInfo, mname)
	methodInfo = put2(methodInfo, mdesc)
	methodInfo = put2(methodInfo, 1)
	methodInfo = put2(methodInfo, codeNameIdx)
	methodInfo = append(methodInfo, byte(len(body)>>24), byte(len(body)>>16), byte(len(body)>>8), byte(len(body)))
	methodInfo = append(methodInfo, body...)

	var fbytes []byte
	fbytes = put2(fbytes, 0x0009)
	fbytes = put2(fbytes, sfName)
	fbytes = put2(fbytes, sfDesc)
	fbytes = put2(fbytes, 0)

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
	out = put2(out, 0)
	out = put2(out, 1)
	out = append(out, fbytes...)
	out = put2(out, 1)
	out = append(out, methodInfo...)
	out = put2(out, 1)
	out = append(out, classAttr...)
	if err := os.WriteFile(filepath.Join(classes, "CondyVH.class"), out, 0o644); err != nil {
		t.Fatal(err)
	}

	want := run(t, "", "java", "-cp", classes, "CondyVH")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "condyvh")
	r := run(t, "", jc, "build", "-main", "CondyVH", "-cp", classes, "-o", bin, filepath.Join(classes, "CondyVH.class"))
	if r.code != 0 {
		t.Fatalf("jc build: %s", r.err)
	}
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("run failed: %s", got.err)
	}
	if got.out != want.out {
		t.Fatalf("stdout = %q, want %q", got.out, want.out)
	}
}
