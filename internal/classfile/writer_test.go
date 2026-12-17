package classfile

import (
	"testing"
)

func TestClassWriterBuildsConstantPoolCodeAndStackMap(t *testing.T) {
	w := NewClassWriter(52, AccPublic|AccSuper, "demo/Written", "java/lang/Object")
	w.AddInterface("java/lang/Runnable")
	w.AddField(AccPrivate, "value", "I", nil)
	w.AddField(AccPublic|AccStatic|AccFinal, "TAG", "I", int32(7))

	ctor := NewCode(2, 2)
	ctor.Op(OpAload0)
	ctor.U2(OpInvokespecial, w.Methodref("java/lang/Object", "<init>", "()V"))
	ctor.Op(OpAload0)
	ctor.Op(0x1b)
	ctor.U2(OpPutfield, w.Fieldref("demo/Written", "value", "I"))
	ctor.Op(OpReturn)
	w.AddMethod(AccPublic, "<init>", "(I)V", ctor)

	branch := NewCode(1, 2)
	branch.Op(0x1b)
	branch.Branch16At(OpIfeq, 1, 7)
	branch.U1(OpBipush, 42)
	branch.Op(OpIreturn)
	branch.Op(OpIconstM1)
	branch.Op(OpIreturn)
	branch.AddFullFrame(7, []VType{VObject("demo/Written"), {Tag: VTInteger}}, nil)
	w.AddMethod(AccPublic, "pick", "(I)I", branch)

	run := NewCode(1, 1)
	run.Op(OpReturn)
	w.AddMethod(AccPublic, "run", "()V", run)

	// CP interning should deduplicate Utf8 and Class entries.
	if w.Utf8("value") != w.Utf8("value") {
		t.Fatal("Utf8 was not interned")
	}
	before := len(NewClassWriter(52, AccPublic, "x", "").Bytes())
	_ = before

	data := w.Bytes()
	cf, err := Parse(data)
	if err != nil {
		t.Fatalf("written class did not parse: %v", err)
	}
	if cf.Name != "demo/Written" || cf.SuperName != "java/lang/Object" {
		t.Fatalf("class header = %q / %q", cf.Name, cf.SuperName)
	}
	if len(cf.Interfaces) != 1 || cf.Interfaces[0] != "java/lang/Runnable" {
		t.Fatalf("interfaces = %v", cf.Interfaces)
	}
	if len(cf.Fields) != 2 || len(cf.Methods) != 3 {
		t.Fatalf("fields=%d methods=%d", len(cf.Fields), len(cf.Methods))
	}
	pick := cf.Method("pick", "(I)I")
	if pick == nil || pick.Code == nil {
		t.Fatal("pick method missing Code")
	}
	if _, ok := pick.Code.Attr("StackMapTable"); !ok {
		t.Fatal("StackMapTable missing from pick")
	}
	ins, err := Decode(pick.Code.Bytes)
	if err != nil {
		t.Fatalf("decode written code: %v", err)
	}
	if len(ins) != 6 || ins[1].Off != 7 {
		t.Fatalf("unexpected decoded code: %+v", ins)
	}
}
