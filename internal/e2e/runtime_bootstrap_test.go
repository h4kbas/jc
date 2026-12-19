package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"

	"github.com/h4kbas/jc/internal/classfile"
)

const runtimeBootstrapBootSrc = `import java.lang.invoke.*;

public class Boot {
  public static int calls;
  public static MutableCallSite mutable;
  public static Class<?> dynClass;
  public static MethodHandles.Lookup dynLookup;

  public static CallSite link(MethodHandles.Lookup lk, String name, MethodType type,
      int add, String method) throws Throwable {
    System.out.println("bsm=" + lk.lookupClass().getSimpleName() + ":" + name + ":" + type + ":" + add + ":" + method);
    MethodHandle target = lk.findStatic(lk.lookupClass(), method,
        MethodType.methodType(int.class, int.class, String.class));
    return new ConstantCallSite(MethodHandles.insertArguments(target, 0, add));
  }

  public static CallSite linkMutable(MethodHandles.Lookup lk, String name, MethodType type,
      int add, String method) throws Throwable {
    dynClass = lk.lookupClass();
    dynLookup = lk;
    MethodHandle target = lk.findStatic(lk.lookupClass(), method,
        MethodType.methodType(int.class, int.class, String.class));
    mutable = new MutableCallSite(MethodHandles.insertArguments(target, 0, add));
    System.out.println("mbsm=" + lk.lookupClass().getSimpleName() + ":" + name + ":" + type + ":" + add + ":" + method);
    return mutable;
  }

  public static void swap(int add) throws Throwable {
    MethodHandle target = dynLookup.findStatic(dynClass, "times",
        MethodType.methodType(int.class, int.class, String.class));
    mutable.setTarget(MethodHandles.insertArguments(target, 0, add));
  }

  public static CallSite linkVar(MethodHandles.Lookup lk, String name, MethodType type,
      Object... args) throws Throwable {
    StringBuilder sb = new StringBuilder();
    for (int i = 0; i < args.length; i++) {
      if (i > 0) sb.append('|');
      sb.append(args[i]).append(':').append(args[i].getClass().getSimpleName());
    }
    System.out.println("vbsm=" + lk.lookupClass().getSimpleName() + ":" + name + ":" + type + ":" + sb);
    MethodHandle target = MethodHandles.lookup().findStatic(Boot.class, "echo",
        MethodType.methodType(String.class, String.class));
    return new ConstantCallSite(MethodHandles.insertArguments(target, 0, sb.toString()));
  }

  public static String echo(String s) { return s; }

  public static Object condy(MethodHandles.Lookup lk, String name, Class<?> type,
      int k, String label) throws Throwable {
    calls++;
    System.out.println("cbsm=" + lk.lookupClass().getSimpleName() + ":" + name + ":"
        + type.getSimpleName() + ":" + k + ":" + label);
    return k * 2;
  }

  public static Object condyVar(MethodHandles.Lookup lk, String name, Class<?> type,
      String... args) throws Throwable {
    System.out.println("cvbsm=" + lk.lookupClass().getSimpleName() + ":" + name + ":"
        + type.getName() + ":" + args.length + ":" + args[0] + args[1]);
    return args[0] + args[1];
  }
}`

const runtimeBootstrapMainSrc = `import java.lang.invoke.*;
import java.lang.reflect.*;
import java.nio.file.*;

public class Main {
  static class L extends ClassLoader {
    Class<?> def(String name, byte[] b) { return defineClass(name, b, 0, b.length); }
  }
  public static void main(String[] a) throws Throwable {
    byte[] b = Files.readAllBytes(Paths.get(a[0]));
    L loader = new L();
    Class<?> c = loader.def("Dyn", b);
    System.out.println("loader=" + (c.getClassLoader() == loader));
    System.out.println("op=" + c.getMethod("op", String.class).invoke(null, "abc"));
    Method mut = c.getMethod("mutableOp", String.class);
    System.out.println("mut1=" + mut.invoke(null, "abc"));
    Boot.swap(10);
    System.out.println("mut2=" + mut.invoke(null, "abcd"));
    System.out.println("joined=" + c.getMethod("joined").invoke(null));
    Method cv = c.getMethod("condyValue");
    System.out.println("condy=" + cv.invoke(null) + "," + cv.invoke(null));
    System.out.println("calls=" + Boot.calls);
    System.out.println("condyvar=" + c.getMethod("condyVar").invoke(null));
  }
}`

func writeRuntimeBootstrapDyn(t *testing.T) []byte {
	t.Helper()
	w := classfile.NewClassWriter(61, classfile.AccPublic|classfile.AccSuper, "Dyn", "java/lang/Object")

	lookupDesc := "Ljava/lang/invoke/MethodHandles$Lookup;"
	bsmDesc := "(" + lookupDesc + "Ljava/lang/String;Ljava/lang/invoke/MethodType;ILjava/lang/String;)Ljava/lang/invoke/CallSite;"
	bsmVarDesc := "(" + lookupDesc + "Ljava/lang/String;Ljava/lang/invoke/MethodType;[Ljava/lang/Object;)Ljava/lang/invoke/CallSite;"
	condyDesc := "(" + lookupDesc + "Ljava/lang/String;Ljava/lang/Class;ILjava/lang/String;)Ljava/lang/Object;"
	condyVarDesc := "(" + lookupDesc + "Ljava/lang/String;Ljava/lang/Class;[Ljava/lang/String;)Ljava/lang/Object;"
	plusDesc := "(ILjava/lang/String;)I"

	addDelegate := func(name, delegateDesc, owner, target string, targetDesc string) {
		code := classfile.NewCode(5, 5)
		// bsm(Lookup, String, MethodType/Class, int, String) -> delegate
		code.Op(0x2a).Op(0x2b).Op(0x2c).Op(0x1d).Op(classfile.OpAload, 0x04)
		code.U2(classfile.OpInvokestatic, w.Methodref(owner, target, targetDesc))
		code.Op(classfile.OpAreturn)
		w.AddMethod(classfile.AccPublic|classfile.AccStatic, name, delegateDesc, code)
	}
	addArrayDelegate := func(name, delegateDesc, owner, target string, targetDesc string) {
		code := classfile.NewCode(4, 4)
		code.Op(0x2a).Op(0x2b).Op(0x2c).Op(0x2d)
		code.U2(classfile.OpInvokestatic, w.Methodref(owner, target, targetDesc))
		code.Op(classfile.OpAreturn)
		w.AddMethod(classfile.AccPublic|classfile.AccStatic|classfile.AccVarargs, name, delegateDesc, code)
	}
	addDelegate("bsm", bsmDesc, "Boot", "link", bsmDesc)
	addDelegate("bsmMutable", bsmDesc, "Boot", "linkMutable", bsmDesc)
	addArrayDelegate("bsmVar", bsmVarDesc, "Boot", "linkVar", bsmVarDesc)
	addDelegate("bsmCondy", condyDesc, "Boot", "condy", condyDesc)
	addArrayDelegate("bsmCondyVar", condyVarDesc, "Boot", "condyVar", condyVarDesc)

	// Static target methods called through bootstrap MethodHandles.
	plus := classfile.NewCode(2, 2)
	plus.Op(0x1a) // iload_0
	plus.Op(0x2b) // aload_1
	plus.U2(classfile.OpInvokevirtual, w.Methodref("java/lang/String", "length", "()I"))
	plus.Op(classfile.OpIadd)
	plus.Op(classfile.OpIreturn)
	w.AddMethod(classfile.AccPublic|classfile.AccStatic, "plus", plusDesc, plus)

	times := classfile.NewCode(2, 2)
	times.Op(0x1a)
	times.Op(0x2b)
	times.U2(classfile.OpInvokevirtual, w.Methodref("java/lang/String", "length", "()I"))
	times.Op(classfile.OpImul)
	times.Op(classfile.OpIreturn)
	w.AddMethod(classfile.AccPublic|classfile.AccStatic, "times", plusDesc, times)

	echo := classfile.NewCode(1, 1)
	echo.Op(0x2a)
	echo.Op(classfile.OpAreturn)
	w.AddMethod(classfile.AccPublic|classfile.AccStatic, "echo",
		"(Ljava/lang/String;)Ljava/lang/String;", echo)

	bsmHandle := w.MethodHandle(6, w.Methodref("Dyn", "bsm", bsmDesc))
	bsmMutableHandle := w.MethodHandle(6, w.Methodref("Dyn", "bsmMutable", bsmDesc))
	bsmVarHandle := w.MethodHandle(6, w.Methodref("Dyn", "bsmVar", bsmVarDesc))
	bsmCondyHandle := w.MethodHandle(6, w.Methodref("Dyn", "bsmCondy", condyDesc))
	bsmCondyVarHandle := w.MethodHandle(6, w.Methodref("Dyn", "bsmCondyVar", condyVarDesc))
	bsmIdx := w.BootstrapMethod(bsmHandle, w.Integer(10), w.String("plus"))
	bsmMutableIdx := w.BootstrapMethod(bsmMutableHandle, w.Integer(10), w.String("plus"))
	bsmVarIdx := w.BootstrapMethod(bsmVarHandle, w.Integer(7), w.String("x"))
	bsmCondyIdx := w.BootstrapMethod(bsmCondyHandle, w.Integer(21), w.String("hi"))
	bsmCondyVarIdx := w.BootstrapMethod(bsmCondyVarHandle, w.String("a"), w.String("b"))

	indyOp := w.InvokeDynamic(bsmIdx, "calc", "(Ljava/lang/String;)I")
	indyMut := w.InvokeDynamic(bsmMutableIdx, "mcalc", "(Ljava/lang/String;)I")
	indyVar := w.InvokeDynamic(bsmVarIdx, "joined", "()Ljava/lang/String;")
	condyInt := w.Dynamic(bsmCondyIdx, "answer", "I")
	condyStr := w.Dynamic(bsmCondyVarIdx, "text", "Ljava/lang/String;")

	op := classfile.NewCode(1, 1)
	op.Op(0x2a)
	op.U2(0xba, indyOp).Op(0x00).Op(0x00)
	op.Op(classfile.OpIreturn)
	w.AddMethod(classfile.AccPublic|classfile.AccStatic, "op", "(Ljava/lang/String;)I", op)

	mut := classfile.NewCode(1, 1)
	mut.Op(0x2a)
	mut.U2(0xba, indyMut).Op(0x00).Op(0x00)
	mut.Op(classfile.OpIreturn)
	w.AddMethod(classfile.AccPublic|classfile.AccStatic, "mutableOp", "(Ljava/lang/String;)I", mut)

	joined := classfile.NewCode(1, 0)
	joined.U2(0xba, indyVar).Op(0x00).Op(0x00)
	joined.Op(classfile.OpAreturn)
	w.AddMethod(classfile.AccPublic|classfile.AccStatic, "joined", "()Ljava/lang/String;", joined)

	condyValue := classfile.NewCode(1, 0)
	condyValue.U2(classfile.OpLdcW, condyInt)
	condyValue.Op(classfile.OpIreturn)
	w.AddMethod(classfile.AccPublic|classfile.AccStatic, "condyValue", "()I", condyValue)

	condyVar := classfile.NewCode(1, 0)
	condyVar.U2(classfile.OpLdcW, condyStr)
	condyVar.Op(classfile.OpAreturn)
	w.AddMethod(classfile.AccPublic|classfile.AccStatic, "condyVar", "()Ljava/lang/String;", condyVar)

	return w.Bytes()
}

// TestRuntimeCustomBootstrapMethods defines a class at runtime whose condy
// and invokedynamic sites use custom static bootstrap methods, including
// argument conversion, varargs collection, mutable call sites and lookup
// class/loader context.
func TestRuntimeCustomBootstrapMethods(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	mainClasses := filepath.Join(tmp, "main")
	dynClasses := filepath.Join(tmp, "dyn")
	writeFileT(t, filepath.Join(tmp, "Boot.java"), runtimeBootstrapBootSrc)
	writeFileT(t, filepath.Join(tmp, "Main.java"), runtimeBootstrapMainSrc)
	javac(t, "--release", "17", "-d", mainClasses,
		filepath.Join(tmp, "Boot.java"), filepath.Join(tmp, "Main.java"))
	if err := os.MkdirAll(dynClasses, 0o755); err != nil {
		t.Fatal(err)
	}
	classPath := filepath.Join(dynClasses, "Dyn.class")
	if err := os.WriteFile(classPath, writeRuntimeBootstrapDyn(t), 0o644); err != nil {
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
		t.Fatalf("runtime bootstrap mismatch\n--- java ---\n%s--- jc (%d) ---\n%s--- stderr ---\n%s",
			want.out, got.code, got.out, got.err)
	}
	for _, line := range []string{
		"loader=true",
		"bsm=Dyn:calc:(String)int:10:plus",
		"op=13",
		"mut1=13",
		"mut2=40",
		"vbsm=Dyn:joined:()String:7:Integer|x:String",
		"joined=7:Integer|x:String",
		"cbsm=Dyn:answer:int:21:hi",
		"condy=42,42",
		"calls=1",
		"cvbsm=Dyn:text:java.lang.String:2:ab",
		"condyvar=ab",
	} {
		if !strings.Contains(got.out, line) {
			t.Fatalf("missing %q in runtime bootstrap output:\n%s", line, got.out)
		}
	}
}
