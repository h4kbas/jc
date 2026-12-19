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

const dynamicPerLoaderIfaceSrc = `public interface Iface {
  default String who() { return "iface:" + value(); }
  int value();
}`

const dynamicPerLoaderBaseSrc = `public class Base {
  public static int baseCount = 7;
}`

const dynamicPerLoaderGenSrc = `public class Gen extends Base implements Iface {
  public static int n = 1;
  public int value() { return 10; }
  public int bump() { n += 2; return n; }
  public int bumpBase() { baseCount += 5; return baseCount; }
  public Class<?> arrayClass() { return Gen[].class; }
}`

const dynamicPerLoaderMainSrc = `import java.io.*;
import java.lang.reflect.*;
import java.nio.file.*;

public class Main {
  static class PathLoader extends ClassLoader {
    final String dir;
    PathLoader(String d) { super(null); dir = d; }
    protected Class<?> findClass(String name) throws ClassNotFoundException {
      try {
        byte[] b = Files.readAllBytes(Paths.get(dir, name.replace('.', '/') + ".class"));
        return defineClass(name, b, 0, b.length);
      } catch (IOException e) { throw new ClassNotFoundException(name); }
    }
  }
  public static void main(String[] args) throws Exception {
    String dir = args[0];
    PathLoader l1 = new PathLoader(dir);
    PathLoader l2 = new PathLoader(dir);
    Class<?> c1 = l1.loadClass("Gen");
    Class<?> c2 = l2.loadClass("Gen");
    System.out.println("distinct=" + (c1 != c2)
        + " loaders=" + (c1.getClassLoader() == l1) + "," + (c2.getClassLoader() == l2));
    Class<?> s1 = c1.getSuperclass(), s2 = c2.getSuperclass();
    Class<?> i1 = c1.getInterfaces()[0], i2 = c2.getInterfaces()[0];
    System.out.println("graphs=" + (s1 != s2) + "," + (i1 != i2)
        + " supers=" + (s1.getClassLoader() == l1) + "," + (i2.getClassLoader() == l2)
        + " names=" + s1.getName() + "/" + i1.getName());
    Object o1 = c1.getDeclaredConstructor().newInstance();
    Object o2 = c2.getDeclaredConstructor().newInstance();
    System.out.println("default=" + i1.getMethod("who").invoke(o1));
    Method bump1 = c1.getMethod("bump"), bump2 = c2.getMethod("bump");
    System.out.println("bumps=" + bump1.invoke(o1) + "," + bump1.invoke(o1) + ","
        + bump2.invoke(o2));
    Method base1 = c1.getMethod("bumpBase"), base2 = c2.getMethod("bumpBase");
    System.out.println("baseBumps=" + base1.invoke(o1) + "," + base2.invoke(o2) + ","
        + base1.invoke(o1));
    Field n1 = c1.getDeclaredField("n"), n2 = c2.getDeclaredField("n");
    Field b1 = s1.getDeclaredField("baseCount"), b2 = s2.getDeclaredField("baseCount");
    System.out.println("statics=" + n1.getInt(null) + "," + n2.getInt(null) + "/"
        + b1.getInt(null) + "," + b2.getInt(null));
    Class<?> a1 = (Class<?>) c1.getMethod("arrayClass").invoke(o1);
    Class<?> a1b = (Class<?>) c1.getMethod("arrayClass").invoke(o1);
    Class<?> a2 = (Class<?>) c2.getMethod("arrayClass").invoke(o2);
    System.out.println("arrays=" + (a1 == a1b) + "," + (a1 != a2) + ","
        + (a1.getComponentType() == c1) + "," + (a2.getComponentType() == c2));
  }
}`

func TestDynamicPerLoaderClassIsolation(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	helperDir := filepath.Join(tmp, "helper")
	mainDir := filepath.Join(tmp, "main")
	writeFileT(t, filepath.Join(tmp, "Iface.java"), dynamicPerLoaderIfaceSrc)
	writeFileT(t, filepath.Join(tmp, "Base.java"), dynamicPerLoaderBaseSrc)
	writeFileT(t, filepath.Join(tmp, "Gen.java"), dynamicPerLoaderGenSrc)
	writeFileT(t, filepath.Join(tmp, "Main.java"), dynamicPerLoaderMainSrc)
	javac(t, "--release", "8", "-d", helperDir,
		filepath.Join(tmp, "Iface.java"),
		filepath.Join(tmp, "Base.java"),
		filepath.Join(tmp, "Gen.java"))
	javac(t, "--release", "8", "-d", mainDir, filepath.Join(tmp, "Main.java"))
	want := run(t, "", "java", "-cp", mainDir, "Main", helperDir)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "bin")
	built := run(t, "", jc, "build", "-main", "Main", "-o", bin, mainDir)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin, helperDir)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("per-loader dynamic isolation mismatch\n--- java ---\n%s--- jc (%d) ---\n%s--- stderr ---\n%s",
			want.out, got.code, got.out, got.err)
	}
}

const dynamicDefaultIfaceRootSrc = `public interface Root {
  default String root() { return "root"; }
}`

const dynamicDefaultIfaceSrc = `public interface Greeter extends Root {
  default String greet() { return "hi:" + name(); }
  String name();
}`

const dynamicDefaultGenSrc = `public class Gen implements Greeter {
  public String name() { return "dyn"; }
}`

const dynamicDefaultMainSrc = `import java.lang.invoke.*;
import java.lang.reflect.*;
import java.nio.file.*;

public class Main {
  public static void main(String[] a) throws Throwable {
    byte[] b = Files.readAllBytes(Paths.get(a[0]));
    Class<?> c = MethodHandles.lookup().defineClass(b);
    Object o = c.getDeclaredConstructor().newInstance();
    Greeter g = (Greeter) o;
    System.out.println("direct=" + g.greet() + " root=" + g.root());
    Method rm = Root.class.getMethod("root");
    System.out.println("reflect=" + rm.invoke(o));
  }
}`

func TestDynamicDefaultInterfaceDispatch(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	genDir := filepath.Join(tmp, "gen")
	writeFileT(t, filepath.Join(tmp, "Root.java"), dynamicDefaultIfaceRootSrc)
	writeFileT(t, filepath.Join(tmp, "Greeter.java"), dynamicDefaultIfaceSrc)
	writeFileT(t, filepath.Join(tmp, "Gen.java"), dynamicDefaultGenSrc)
	writeFileT(t, filepath.Join(tmp, "Main.java"), dynamicDefaultMainSrc)
	javac(t, "--release", "21", "-d", classes,
		filepath.Join(tmp, "Root.java"),
		filepath.Join(tmp, "Greeter.java"),
		filepath.Join(tmp, "Main.java"))
	javac(t, "--release", "21", "-cp", classes, "-d", genDir, filepath.Join(tmp, "Gen.java"))
	genPath := filepath.Join(genDir, "Gen.class")
	want := run(t, "", "java", "-cp", classes, "Main", genPath)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "bin")
	built := run(t, "", jc, "build", "-main", "Main", "-o", bin, classes)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin, genPath)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("dynamic default interface dispatch mismatch\n--- java ---\n%s--- jc (%d) ---\n%s--- stderr ---\n%s",
			want.out, got.code, got.out, got.err)
	}
	if !strings.Contains(got.out, "direct=hi:dyn root=root") ||
		!strings.Contains(got.out, "reflect=root") {
		t.Fatalf("unexpected dynamic default output:\n%s", got.out)
	}
}

const dynamicMetadataSrc = `import java.io.IOException;
public class Meta {
  public static class Nested {}
  public void m() {
    class Local {}
    Runnable r = new Runnable() { public void run() {} };
  }
  public void checked() throws IOException, IllegalStateException {}
}`

const dynamicMetadataMainSrc = `import java.io.IOException;
import java.lang.invoke.*;
import java.lang.reflect.*;
import java.nio.file.*;

public class Main {
  static byte[] read(String dir, String name) throws Exception {
    return Files.readAllBytes(Paths.get(dir, name));
  }
  public static void main(String[] a) throws Throwable {
    MethodHandles.Lookup lk = MethodHandles.lookup();
    Class<?> nested = lk.defineClass(read(a[0], "Meta$Nested.class"));
    Class<?> local = lk.defineClass(read(a[0], "Meta$1Local.class"));
    Class<?> anon = lk.defineClass(read(a[0], "Meta$1.class"));
    Class<?> meta = lk.defineClass(read(a[0], "Meta.class"));
    System.out.println("names=" + meta.getSimpleName() + "," + nested.getSimpleName()
        + "," + local.getSimpleName() + "," + anon.getSimpleName());
    System.out.println("members=" + meta.isMemberClass() + "," + nested.isMemberClass()
        + "," + nested.getDeclaringClass().getName() + "," + local.isLocalClass()
        + "," + anon.isAnonymousClass());
    Method em = local.getEnclosingMethod();
    System.out.println("enclosing=" + local.getEnclosingClass().getName() + "," + em.getName());
    Class<?>[] members = meta.getNestMembers();
    System.out.println("nest=" + meta.isNestmateOf(nested) + ","
        + nested.isNestmateOf(anon) + "," + members.length + ","
        + (nested.getNestHost() == meta));
    Class<?>[] exs = meta.getMethod("checked").getExceptionTypes();
    System.out.println("exceptions=" + exs.length + "," + exs[0].getName() + ","
        + exs[1].getName());
    System.out.println("io=" + IOException.class.getName());
  }
}`

func TestDynamicClassMetadata(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	metaDir := filepath.Join(tmp, "meta")
	mainDir := filepath.Join(tmp, "main")
	writeFileT(t, filepath.Join(tmp, "Meta.java"), dynamicMetadataSrc)
	writeFileT(t, filepath.Join(tmp, "Main.java"), dynamicMetadataMainSrc)
	javac(t, "--release", "21", "-d", metaDir, filepath.Join(tmp, "Meta.java"))
	javac(t, "--release", "21", "-d", mainDir, filepath.Join(tmp, "Main.java"))
	want := run(t, "", "java", "-cp", mainDir, "Main", metaDir)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "bin")
	built := run(t, "", jc, "build", "-main", "Main", "-o", bin, mainDir)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin, metaDir)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("dynamic class metadata mismatch\n--- java ---\n%s--- jc (%d) ---\n%s--- stderr ---\n%s",
			want.out, got.code, got.out, got.err)
	}
}

const dynamicUnloadGenSrc = `public class Gen {
  public static int n = 1;
  public int bump() { n += 2; return n; }
  public Class<?> arrayClass() { return Gen[].class; }
}`

const dynamicUnloadMainSrc = `import java.io.*;
import java.lang.management.*;
import java.lang.ref.*;
import java.lang.reflect.*;
import java.nio.file.*;

public class Main {
  static class PathLoader extends ClassLoader {
    final String dir;
    PathLoader(String d) { super(null); dir = d; }
    protected Class<?> findClass(String name) throws ClassNotFoundException {
      try {
        byte[] b = Files.readAllBytes(Paths.get(dir, name.replace('.', '/') + ".class"));
        return defineClass(name, b, 0, b.length);
      } catch (IOException e) { throw new ClassNotFoundException(name); }
    }
  }
  static WeakReference[] refs;
  static String workerOut = "";
  static class Worker extends Thread {
    final String dir;
    Worker(String d) { dir = d; }
    public void run() {
      try {
        PathLoader l = new PathLoader(dir);
        Class<?> c = l.loadClass("Gen");
        Object o = c.getDeclaredConstructor().newInstance();
        Method bump = c.getMethod("bump");
        Method arr = c.getMethod("arrayClass");
        Field n = c.getDeclaredField("n");
        n.setAccessible(true);
        int v = ((Integer) bump.invoke(o)).intValue();
        Class<?> ac = (Class<?>) arr.invoke(o);
        int nv = n.getInt(null);
        boolean comp = ac.getComponentType() == c;
        refs = new WeakReference[] { new WeakReference<ClassLoader>(l),
            new WeakReference<Class<?>>(c), new WeakReference<Class<?>>(ac),
            new WeakReference<Method>(bump), new WeakReference<Field>(n) };
        workerOut = "first=" + v + "," + nv + " comp=" + comp;
      } catch (Throwable t) {
        t.printStackTrace();
      }
    }
  }
  public static void main(String[] args) throws Exception {
    ClassLoadingMXBean cl = ManagementFactory.getClassLoadingMXBean();
    long before = cl.getUnloadedClassCount();
    Worker w = new Worker(args[0]);
    w.start();
    w.join();
    WeakReference wl = refs[0], wc = refs[1], wa = refs[2], wm = refs[3], wf = refs[4];
    refs = null;
    long loadedCount = cl.getLoadedClassCount();
    for (int i = 0; i < 60 && (wl.get() != null || wc.get() != null
        || wa.get() != null || wm.get() != null || wf.get() != null
        || cl.getUnloadedClassCount() == before); i++) {
      byte[] junk = new byte[4096];
      junk[i & 255] = (byte) i;
      System.gc();
      System.runFinalization();
    }
    System.out.println("worker=" + workerOut);
    System.out.println("released=" + (wl.get() == null) + "," + (wc.get() == null)
        + "," + (wa.get() == null) + "," + (wm.get() == null) + "," + (wf.get() == null));
    System.out.println("counts=" + (cl.getUnloadedClassCount() > before));
    PathLoader l2 = new PathLoader(args[0]);
    Class<?> c2 = l2.loadClass("Gen");
    Object o2 = c2.getDeclaredConstructor().newInstance();
    Method bump2 = c2.getMethod("bump");
    Field n2 = c2.getDeclaredField("n");
    n2.setAccessible(true);
    Class<?> ac2 = (Class<?>) c2.getMethod("arrayClass").invoke(o2);
    System.out.println("fresh=" + bump2.invoke(o2) + "," + n2.getInt(null)
        + " comp=" + (ac2.getComponentType() == c2));
  }
}`

func TestDynamicClassLoaderUnload(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	helperDir := filepath.Join(tmp, "helper")
	mainDir := filepath.Join(tmp, "main")
	writeFileT(t, filepath.Join(tmp, "Gen.java"), dynamicUnloadGenSrc)
	writeFileT(t, filepath.Join(tmp, "Main.java"), dynamicUnloadMainSrc)
	javac(t, "--release", "8", "-d", helperDir, filepath.Join(tmp, "Gen.java"))
	javac(t, "--release", "8", "-d", mainDir, filepath.Join(tmp, "Main.java"))
	want := run(t, "", "java", "-cp", mainDir, "Main", helperDir)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "bin")
	built := run(t, "", jc, "build", "-main", "Main", "-o", bin, mainDir)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin, helperDir)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("dynamic loader unload mismatch\n--- java ---\n%s--- jc (%d) ---\n%s--- stderr ---\n%s",
			want.out, got.code, got.out, got.err)
	}
}

const lookupPrivilegeMainSrc = `import java.lang.invoke.*;
import java.nio.file.*;

public class Main {
  public static void main(String[] a) throws Throwable {
    byte[] b = Files.readAllBytes(Paths.get(a[0]));
    try {
      Class<?> c = MethodHandles.publicLookup().defineClass(b);
      System.out.println("public=ok:" + c.getName());
    } catch (Throwable t) {
      System.out.println("public=" + t.getClass().getName());
    }
    try {
      Class<?> c = MethodHandles.lookup().defineClass(b);
      System.out.println("private=ok:" + c.getName());
    } catch (Throwable t) {
      System.out.println("private=" + t.getClass().getName());
    }
  }
}`

func TestLookupDefineClassPrivilegeCheck(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	writeFileT(t, filepath.Join(tmp, "Bar.java"), `public class Bar { public int x() { return 7; } }`)
	writeFileT(t, filepath.Join(tmp, "Main.java"), lookupPrivilegeMainSrc)
	javac(t, "--release", "21", "-d", classes,
		filepath.Join(tmp, "Bar.java"),
		filepath.Join(tmp, "Main.java"))
	barPath := filepath.Join(classes, "Bar.class")
	want := run(t, "", "java", "-cp", classes, "Main", barPath)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "bin")
	built := run(t, "", jc, "build", "-main", "Main", "-o", bin, classes)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin, barPath)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("defineClass privilege check mismatch\n--- java ---\n%s--- jc (%d) ---\n%s--- stderr ---\n%s",
			want.out, got.code, got.out, got.err)
	}
	if !strings.Contains(got.out, "public=java.lang.IllegalAccessException") ||
		!strings.Contains(got.out, "private=ok:Bar") {
		t.Fatalf("unexpected defineClass privilege output:\n%s", got.out)
	}
}
