package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"

	"github.com/h4kbas/jc/internal/classfile"
)

func writeGenericCondyClass(t *testing.T) []byte {
	t.Helper()
	w := classfile.NewClassWriter(61, classfile.AccPublic|classfile.AccSuper, "CondyGeneric", "java/lang/Object")
	w.AddField(classfile.AccPublic|classfile.AccStatic, "hits", "I", nil)
	hitsField := w.Fieldref("CondyGeneric", "hits", "I")

	bsmDesc := "(Ljava/lang/invoke/MethodHandles$Lookup;Ljava/lang/String;Ljava/lang/Class;II)I"
	bsmCode := classfile.NewCode(3, 5)
	bsmCode.U2(0xb2, hitsField) // getstatic hits
	bsmCode.Op(0x04)            // iconst_1
	bsmCode.Op(0x60)            // iadd
	bsmCode.Op(0x59)            // dup
	bsmCode.U2(0xb3, hitsField) // putstatic hits
	bsmCode.U1(0x10, 10)        // bipush 10
	bsmCode.Op(0x68)            // imul
	bsmCode.Op(0x1d)            // iload_3
	bsmCode.U1(0x15, 4)         // iload 4
	bsmCode.Op(0x60)            // iadd
	bsmCode.Op(0x60)            // iadd
	bsmCode.Op(0xac)            // ireturn
	w.AddMethod(classfile.AccPublic|classfile.AccStatic, "bsm", bsmDesc, bsmCode)

	bsmHandle := w.MethodHandle(6, w.Methodref("CondyGeneric", "bsm", bsmDesc))
	bsmIdx := w.BootstrapMethod(bsmHandle, w.Integer(20), w.Integer(22))
	condy := w.Dynamic(bsmIdx, "sum", "I")

	outRef := w.Fieldref("java/lang/System", "out", "Ljava/io/PrintStream;")
	printInt := w.Methodref("java/io/PrintStream", "println", "(I)V")
	mainCode := classfile.NewCode(2, 1)
	mainCode.U2(0xb2, outRef) // getstatic System.out
	mainCode.U2(0x13, condy)  // ldc condy
	mainCode.U2(0xb6, printInt)
	mainCode.U2(0xb2, outRef)
	mainCode.U2(0x13, condy) // same CP entry must stay cached
	mainCode.U2(0xb6, printInt)
	mainCode.U2(0xb2, outRef)
	mainCode.U2(0xb2, hitsField)
	mainCode.U2(0xb6, printInt)
	mainCode.Op(0xb1) // return
	w.AddMethod(classfile.AccPublic|classfile.AccStatic, "main", "([Ljava/lang/String;)V", mainCode)
	return w.Bytes()
}

func TestGenericCondyCompiledAndCaching(t *testing.T) {
	need(t, "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	classPath := filepath.Join(classes, "CondyGeneric.class")
	if err := os.WriteFile(classPath, writeGenericCondyClass(t), 0o644); err != nil {
		t.Fatal(err)
	}

	want := run(t, "", "java", "-cp", classes, "CondyGeneric")
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "condygeneric")
	built := run(t, "", jc, "build", "-main", "CondyGeneric", "-cp", classes, "-o", bin, classPath)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("generic condy mismatch\n--- java ---\n%s--- jc (%d) ---\n%s--- stderr ---\n%s",
			want.out, got.code, got.out, got.err)
	}
	if !strings.Contains(got.out, "52\n52\n1\n") {
		t.Fatalf("unexpected generic condy output:\n%s", got.out)
	}
}

func writeVarargsCondyClass(t *testing.T) []byte {
	t.Helper()
	w := classfile.NewClassWriter(61, classfile.AccPublic|classfile.AccSuper, "CondyVarargs", "java/lang/Object")
	bsmDesc := "(Ljava/lang/invoke/MethodHandles$Lookup;Ljava/lang/String;Ljava/lang/Class;[Ljava/lang/Object;)Ljava/lang/String;"
	sbClass := w.Class("java/lang/StringBuilder")
	sbInit := w.Methodref("java/lang/StringBuilder", "<init>", "()V")
	sbAppendStr := w.Methodref("java/lang/StringBuilder", "append", "(Ljava/lang/String;)Ljava/lang/StringBuilder;")
	sbAppendInt := w.Methodref("java/lang/StringBuilder", "append", "(I)Ljava/lang/StringBuilder;")
	sbToString := w.Methodref("java/lang/StringBuilder", "toString", "()Ljava/lang/String;")
	colon := w.String(":")

	bsmCode := classfile.NewCode(3, 4)
	bsmCode.U2(0xbb, sbClass)     // new StringBuilder
	bsmCode.Op(0x59)              // dup
	bsmCode.U2(0xb7, sbInit)      // invokespecial <init>
	bsmCode.Op(0x2b)              // aload_1
	bsmCode.U2(0xb6, sbAppendStr) // append(String)
	bsmCode.U2(0x13, colon)       // ldc ":"
	bsmCode.U2(0xb6, sbAppendStr) // append(String)
	bsmCode.Op(0x2d)              // aload_3
	bsmCode.Op(0xbe)              // arraylength
	bsmCode.U2(0xb6, sbAppendInt) // append(int)
	bsmCode.U2(0xb6, sbToString)  // toString
	bsmCode.Op(0xb0)              // areturn
	w.AddMethod(classfile.AccPublic|classfile.AccStatic|classfile.AccVarargs, "bsm", bsmDesc, bsmCode)

	bsmHandle := w.MethodHandle(6, w.Methodref("CondyVarargs", "bsm", bsmDesc))
	bsmIdx := w.BootstrapMethod(bsmHandle, w.String("a"), w.Integer(7), w.Class("java/lang/String"))
	condy := w.Dynamic(bsmIdx, "joined", "Ljava/lang/String;")

	outRef := w.Fieldref("java/lang/System", "out", "Ljava/io/PrintStream;")
	printStr := w.Methodref("java/io/PrintStream", "println", "(Ljava/lang/String;)V")
	mainCode := classfile.NewCode(2, 1)
	mainCode.U2(0xb2, outRef)
	mainCode.U2(0x13, condy)
	mainCode.U2(0xb6, printStr)
	mainCode.Op(0xb1)
	w.AddMethod(classfile.AccPublic|classfile.AccStatic, "main", "([Ljava/lang/String;)V", mainCode)
	return w.Bytes()
}

func TestGenericCondyVarargs(t *testing.T) {
	need(t, "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	classPath := filepath.Join(classes, "CondyVarargs.class")
	if err := os.WriteFile(classPath, writeVarargsCondyClass(t), 0o644); err != nil {
		t.Fatal(err)
	}

	want := run(t, "", "java", "-cp", classes, "CondyVarargs")
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "condyvarargs")
	built := run(t, "", jc, "build", "-main", "CondyVarargs", "-cp", classes, "-o", bin, classPath)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("varargs condy mismatch\n--- java ---\n%s--- jc (%d) ---\n%s--- stderr ---\n%s",
			want.out, got.code, got.out, got.err)
	}
	if !strings.Contains(got.out, "joined:3") {
		t.Fatalf("unexpected varargs condy output:\n%s", got.out)
	}
}

func writeRuntimeCondyClass(t *testing.T) []byte {
	t.Helper()
	w := classfile.NewClassWriter(61, classfile.AccPublic|classfile.AccSuper, "CondyDyn", "java/lang/Object")
	w.AddField(classfile.AccPublic|classfile.AccStatic, "hits", "I", nil)
	hitsField := w.Fieldref("CondyDyn", "hits", "I")

	bsmDesc := "(Ljava/lang/invoke/MethodHandles$Lookup;Ljava/lang/String;Ljava/lang/Class;I)I"
	bsmCode := classfile.NewCode(2, 4)
	bsmCode.U2(0xb2, hitsField) // getstatic hits
	bsmCode.Op(0x04)            // iconst_1
	bsmCode.Op(0x60)            // iadd
	bsmCode.Op(0x59)            // dup
	bsmCode.U2(0xb3, hitsField) // putstatic hits
	bsmCode.Op(0x1d)            // iload_3
	bsmCode.Op(0x60)            // iadd
	bsmCode.Op(0xac)            // ireturn
	w.AddMethod(classfile.AccPublic|classfile.AccStatic, "bsm", bsmDesc, bsmCode)

	bsmHandle := w.MethodHandle(6, w.Methodref("CondyDyn", "bsm", bsmDesc))
	bsmIdx := w.BootstrapMethod(bsmHandle, w.Integer(10))
	condy := w.Dynamic(bsmIdx, "value", "I")

	valueCode := classfile.NewCode(2, 0)
	valueCode.U2(0x13, condy)
	valueCode.U2(0x13, condy)
	valueCode.Op(0x60) // iadd
	valueCode.Op(0xac) // ireturn
	w.AddMethod(classfile.AccPublic|classfile.AccStatic, "value", "()I", valueCode)
	return w.Bytes()
}

const runtimeCondyMainSrc = `import java.lang.invoke.*;
import java.lang.reflect.*;
import java.nio.file.*;

public class Main {
  public static void main(String[] a) throws Throwable {
    byte[] b = Files.readAllBytes(Paths.get(a[0]));
    Class<?> c = MethodHandles.lookup().defineClass(b);
    Method m = c.getMethod("value");
    System.out.println("value=" + m.invoke(null));
    Field f = c.getDeclaredField("hits");
    f.setAccessible(true);
    System.out.println("hits=" + f.getInt(null));
  }
}`

func TestGenericCondyRuntimeInterpreter(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	mainClasses := filepath.Join(tmp, "main")
	dynClasses := filepath.Join(tmp, "dyn")
	writeFileT(t, filepath.Join(tmp, "Main.java"), runtimeCondyMainSrc)
	javac(t, "--release", "21", "-d", mainClasses, filepath.Join(tmp, "Main.java"))
	if err := os.MkdirAll(dynClasses, 0o755); err != nil {
		t.Fatal(err)
	}
	classPath := filepath.Join(dynClasses, "CondyDyn.class")
	if err := os.WriteFile(classPath, writeRuntimeCondyClass(t), 0o644); err != nil {
		t.Fatal(err)
	}

	want := run(t, "", "java", "-cp", mainClasses, "Main", classPath)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "bin")
	built := run(t, "", jc, "build", "-cp", mainClasses, "-main", "Main", "-o", bin, mainClasses)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin, classPath)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("runtime condy mismatch\n--- java ---\n%s--- jc (%d) ---\n%s--- stderr ---\n%s",
			want.out, got.code, got.out, got.err)
	}
	if !strings.Contains(got.out, "value=22\nhits=1\n") {
		t.Fatalf("unexpected runtime condy output:\n%s", got.out)
	}
}
