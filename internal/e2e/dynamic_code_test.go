package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"

	"github.com/h4kbas/jc/internal/classfile"
)

// writerDynamicClass builds a class file at test time with the classfile
// writer, exercising the CP/Code/StackMapTable writer as well as the runtime
// bytecode interpreter.
func writerDynamicClass(t *testing.T) []byte {
	t.Helper()
	w := classfile.NewClassWriter(52, classfile.AccPublic|classfile.AccSuper, "Written", "java/lang/Object")
	w.AddField(classfile.AccPublic, "value", "I", nil)
	ctor := classfile.NewCode(2, 2)
	ctor.Op(classfile.OpAload0)
	ctor.U2(classfile.OpInvokespecial, w.Methodref("java/lang/Object", "<init>", "()V"))
	ctor.Op(classfile.OpAload0)
	ctor.Op(0x1b)
	ctor.U2(classfile.OpPutfield, w.Fieldref("Written", "value", "I"))
	ctor.Op(classfile.OpReturn)
	w.AddMethod(classfile.AccPublic, "<init>", "(I)V", ctor)

	add := classfile.NewCode(2, 2)
	add.Op(classfile.OpAload0)
	add.U2(classfile.OpGetfield, w.Fieldref("Written", "value", "I"))
	add.Op(0x1b)
	add.Op(classfile.OpIadd)
	add.Op(classfile.OpIreturn)
	w.AddMethod(classfile.AccPublic, "add", "(I)I", add)

	// pick(int): branch with a StackMapTable full frame at offset 7.
	pick := classfile.NewCode(1, 2)
	pick.Op(0x1b)
	pick.Branch16At(classfile.OpIfeq, 1, 7)
	pick.U1(classfile.OpBipush, 10)
	pick.Op(classfile.OpIreturn)
	pick.Op(classfile.OpIconstM1)
	pick.Op(classfile.OpIreturn)
	pick.AddFullFrame(7, []classfile.VType{classfile.VObject("Written"), {Tag: classfile.VTInteger}}, nil)
	w.AddMethod(classfile.AccPublic, "pick", "(I)I", pick)

	cf, err := w.ParseAndVerify()
	if err != nil {
		t.Fatal(err)
	}
	if len(cf.Methods) != 3 {
		t.Fatalf("written methods = %d", len(cf.Methods))
	}
	return w.Bytes()
}

const dynamicWriterMainSrc = `import java.lang.invoke.*;
import java.nio.file.*;
import java.lang.reflect.*;

public class Main {
  public static void main(String[] a) throws Throwable {
    byte[] b = Files.readAllBytes(Paths.get(a[0]));
    Class<?> c = MethodHandles.lookup().defineClass(b);
    System.out.println("name=" + c.getName() + " super=" + c.getSuperclass().getName()
        + " forName=" + (Class.forName("Written") == c));
    Object o = c.getDeclaredConstructor(int.class).newInstance(5);
    Method add = c.getMethod("add", int.class);
    Method pick = c.getMethod("pick", int.class);
    System.out.println("add=" + add.invoke(o, 7)
        + " pick0=" + pick.invoke(o, 0) + " pick3=" + pick.invoke(o, 3));
    MethodHandle mh = MethodHandles.lookup().findVirtual(c, "add",
        MethodType.methodType(int.class, int.class));
    System.out.println("mh=" + mh.invoke(o, 8));
  }
}`

func TestDynamicClassWriterAndLookupDefineClass(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	classPath := filepath.Join(tmp, "Written.class")
	if err := os.WriteFile(classPath, writerDynamicClass(t), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	writeFileT(t, filepath.Join(tmp, "Main.java"), dynamicWriterMainSrc)
	javac(t, "--release", "21", "-d", classes, filepath.Join(tmp, "Main.java"))
	want := run(t, "", "java", "-cp", classes, "Main", classPath)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "bin")
	built := run(t, "", jc, "build", "-main", "Main", "-o", bin, classes)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin, classPath)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("dynamic writer mismatch\n--- java ---\n%s--- jc (%d) ---\n%s--- stderr ---\n%s",
			want.out, got.code, got.out, got.err)
	}
	if !strings.Contains(got.out, "add=12 pick0=-1 pick3=10") {
		t.Fatalf("unexpected dynamic output:\n%s", got.out)
	}
}

const dynamicJavacBaseSrc = `public class Base {
  public int value() { return 1; }
  public String label() { return "base"; }
}`

const dynamicJavacGenSrc = `public class Gen extends Base implements Runnable {
  int value;
  static int count;
  static { count = 7; }
  public Gen(int v) { this.value = v; }
  public int value() { return value + 1; }
  public String label() { return "gen" + value; }
  public void run() { System.out.println("run " + value); }
  public static int twice(int x) { return x * 2; }
  public int safeDiv(int a, int b) {
    try { return a / b; }
    catch (ArithmeticException e) { return -1; }
  }
  public String greet(String name) {
    StringBuilder sb = new StringBuilder();
    sb.append("hi "); sb.append(name); sb.append(" "); sb.append(value);
    return sb.toString();
  }
  public static int lambda(int x) {
    java.util.function.IntUnaryOperator op = y -> y * 3 + count;
    return op.applyAsInt(x);
  }
  public Runnable task() {
    int cap = 5;
    return () -> System.out.println("task " + cap);
  }
}`

const dynamicJavacMainSrc = `import java.lang.invoke.*;
import java.lang.reflect.*;
import java.nio.file.*;

public class Main {
  static class L extends ClassLoader {
    Class<?> def(String name, byte[] b) { return defineClass(name, b, 0, b.length); }
  }
  public static void main(String[] a) throws Throwable {
    byte[] b = Files.readAllBytes(Paths.get(a[0]));
    Class<?> c = MethodHandles.lookup().defineClass(b);
    System.out.println("name=" + c.getName() + " simple=" + c.getSimpleName()
        + " super=" + c.getSuperclass().getName());
    Object o = c.getDeclaredConstructor(int.class).newInstance(41);
    Base base = (Base) o;
    System.out.println("virt=" + base.value() + " label=" + base.label());
    Runnable r = (Runnable) o;
    r.run();
    Method twice = c.getMethod("twice", int.class);
    System.out.println("twice=" + twice.invoke(null, 5));
    Method safe = c.getMethod("safeDiv", int.class, int.class);
    System.out.println("div=" + safe.invoke(o, 10, 2) + "," + safe.invoke(o, 10, 0));
    Method concat = c.getMethod("greet", String.class);
    System.out.println("greet=" + concat.invoke(o, "bob"));
    Field f = c.getDeclaredField("value");
    f.setAccessible(true);
    System.out.println("field=" + f.getInt(o));
    Field sf = c.getDeclaredField("count");
    sf.setAccessible(true);
    System.out.println("static=" + sf.getInt(null));
    MethodHandles.Lookup lk = MethodHandles.lookup();
    MethodHandle vh = lk.findVirtual(c, "value", MethodType.methodType(int.class));
    System.out.println("mhv=" + vh.invoke(o));
    MethodHandle sh = lk.findStatic(c, "twice", MethodType.methodType(int.class, int.class));
    System.out.println("mhs=" + sh.invoke(6));
    System.out.println("lambda=" + c.getMethod("lambda", int.class).invoke(null, 4));
    Runnable task = (Runnable) c.getMethod("task").invoke(o);
    task.run();
    L custom = new L();
    Class<?> c2 = custom.def("Gen", b);
    System.out.println("loader=" + (c2 != c) + "," + (c2.getClassLoader() == custom));
    try {
      custom.def("Gen", b);
      System.out.println("dup=none");
    } catch (Throwable e) {
      System.out.println("dup=" + e.getClass().getSimpleName());
    }
  }
}`

func TestDynamicJavacClassLookupAndInterpreter(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	mainClasses := filepath.Join(tmp, "main")
	genClasses := filepath.Join(tmp, "gen")
	writeFileT(t, filepath.Join(tmp, "Base.java"), dynamicJavacBaseSrc)
	writeFileT(t, filepath.Join(tmp, "Main.java"), dynamicJavacMainSrc)
	writeFileT(t, filepath.Join(tmp, "Gen.java"), dynamicJavacGenSrc)
	javac(t, "--release", "8", "-d", mainClasses, filepath.Join(tmp, "Base.java"))
	javac(t, "--release", "21", "-cp", mainClasses, "-d", mainClasses, filepath.Join(tmp, "Main.java"))
	javac(t, "--release", "21", "-cp", mainClasses, "-d", genClasses, filepath.Join(tmp, "Gen.java"))
	genPath := filepath.Join(genClasses, "Gen.class")
	want := run(t, "", "java", "-cp", mainClasses, "Main", genPath)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "bin")
	built := run(t, "", jc, "build", "-cp", mainClasses, "-main", "Main", "-o", bin, mainClasses)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin, genPath)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("dynamic javac mismatch\n--- java ---\n%s--- jc (%d) ---\n%s--- stderr ---\n%s",
			want.out, got.code, got.out, got.err)
	}
	for _, wantLine := range []string{
		"virt=42 label=gen41", "run 41", "twice=10", "div=5,-1",
		"greet=hi bob 41", "field=41", "static=7", "mhv=42", "mhs=12",
		"lambda=19", "task 5", "loader=true,true", "dup=LinkageError",
	} {
		if !strings.Contains(got.out, wantLine) {
			t.Fatalf("missing %q in dynamic output:\n%s", wantLine, got.out)
		}
	}
}

const lookupPackageMainSrc = `import java.lang.invoke.*;
import java.nio.file.*;

public class Main {
  public static void main(String[] a) throws Throwable {
    byte[] b = Files.readAllBytes(Paths.get(a[0]));
    try {
      Class<?> c = MethodHandles.lookup().defineClass(b);
      System.out.println("ok=" + c.getName());
    } catch (Throwable t) {
      System.out.println("ex=" + t.getClass().getName() + ":" + t.getMessage());
    }
  }
}`

const lookupPackageSameSrc = `package p;
import java.lang.invoke.*;
import java.nio.file.*;

public class SameMain {
  public static void main(String[] a) throws Throwable {
    byte[] b = Files.readAllBytes(Paths.get(a[0]));
    try {
      Class<?> c = MethodHandles.lookup().defineClass(b);
      Object o = c.getConstructor().newInstance();
      System.out.println("same=" + c.getName() + ":" + c.getMethod("x").invoke(o));
    } catch (Throwable t) {
      System.out.println("sameEx=" + t.getClass().getName() + ":" + t.getMessage());
    }
  }
}`

func TestLookupDefineClassPackageCheck(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	writeFileT(t, filepath.Join(tmp, "p", "Bar.java"), `package p;
public class Bar { public int x() { return 7; } }`)
	writeFileT(t, filepath.Join(tmp, "Main.java"), lookupPackageMainSrc)
	writeFileT(t, filepath.Join(tmp, "p", "SameMain.java"), lookupPackageSameSrc)
	javac(t, "--release", "21", "-d", classes,
		filepath.Join(tmp, "p", "Bar.java"),
		filepath.Join(tmp, "Main.java"),
		filepath.Join(tmp, "p", "SameMain.java"))
	barPath := filepath.Join(classes, "p", "Bar.class")

	// Different package must be rejected by Lookup.defineClass.
	want := run(t, "", "java", "-cp", classes, "Main", barPath)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "bin")
	built := run(t, "", jc, "build", "-cp", classes, "-main", "Main", "-o", bin, classes)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin, barPath)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("defineClass package check mismatch\n--- java ---\n%s--- jc (%d) ---\n%s--- stderr ---\n%s",
			want.out, got.code, got.out, got.err)
	}
	if !strings.Contains(got.out, "IllegalArgumentException") {
		t.Fatalf("expected different-package rejection, got:\n%s", got.out)
	}

	// Same package must still be accepted.
	wantSame := run(t, "", "java", "-cp", classes, "p.SameMain", barPath)
	if wantSame.code != 0 {
		t.Fatalf("java same failed: %s\n%s", wantSame.err, wantSame.out)
	}
	binSame := filepath.Join(tmp, "binSame")
	builtSame := run(t, "", jc, "build", "-cp", classes, "-main", "p.SameMain", "-o", binSame, classes)
	if builtSame.code != 0 {
		t.Fatalf("jc build same failed: %s\n%s", builtSame.err, builtSame.out)
	}
	gotSame := run(t, "", binSame, barPath)
	if gotSame.code != wantSame.code || gotSame.out != wantSame.out {
		t.Fatalf("defineClass same-package mismatch\n--- java ---\n%s--- jc (%d) ---\n%s--- stderr ---\n%s",
			wantSame.out, gotSame.code, gotSame.out, gotSame.err)
	}
	if !strings.Contains(gotSame.out, "same=p.Bar:7") {
		t.Fatalf("expected same-package success, got:\n%s", gotSame.out)
	}
}
