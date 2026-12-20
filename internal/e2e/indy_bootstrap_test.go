package e2e

import (
	"os"
	"path/filepath"
	"testing"
)

// TestInvokeDynamicBootstrapLinkage builds a call site whose bootstrap is an
// ordinary static Java method returning ConstantCallSite/MutableCallSite, then
// checks initial linkage, mutable target updates and bootstrap arguments.
func TestInvokeDynamicBootstrapLinkage(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	src := filepath.Join(tmp, "Boot.java")
	if err := os.WriteFile(src, []byte(`import java.lang.invoke.*;

public class Boot {
  static MutableCallSite mutable;
  static String join(Object[] xs) { return xs[0] + ":" + xs[1]; }
  static int plus(int a, String s) { return a + s.length(); }
  static int times(int a, String s) { return a * s.length(); }
  static int twice(int x) { return x * 2; }

  public static CallSite bootstrapMutable(MethodHandles.Lookup lk, String name,
      MethodType type, int add, String method) throws Exception {
    System.out.println("bsm=" + lk.lookupClass().getSimpleName() + ":" + name + ":"
        + type + ":" + add + ":" + method);
    MethodHandle target = lk.findStatic(Boot.class, method,
        MethodType.methodType(int.class, int.class, String.class));
    mutable = new MutableCallSite(MethodHandles.insertArguments(target, 0, add));
    return mutable;
  }

  public static CallSite bootstrapConst(MethodHandles.Lookup lk, String name,
      MethodType type, int k, Class<?> owner) throws Exception {
    System.out.println("const=" + lk.lookupClass().getSimpleName() + ":" + name + ":"
        + type + ":" + k + ":" + owner.getSimpleName());
    MethodHandle target = lk.findStatic(owner, "twice",
        MethodType.methodType(int.class, int.class));
    return new ConstantCallSite(MethodHandles.insertArguments(target, 0, k));
  }

  public static CallSite bootstrapVarargs(MethodHandles.Lookup lk, String name,
      MethodType type, Object... xs) throws Exception {
    System.out.println("varargs=" + xs.length + ":" + xs[0] + ":" + xs[1]);
    MethodHandle target = lk.findStatic(Boot.class, "join",
        MethodType.methodType(String.class, Object[].class));
    return new ConstantCallSite(MethodHandles.insertArguments(target, 0, (Object) xs));
  }

  public static void swap(int add) throws Throwable {
    MethodHandle target = MethodHandles.lookup().findStatic(Boot.class, "times",
        MethodType.methodType(int.class, int.class, String.class));
    mutable.setTarget(MethodHandles.insertArguments(target, 0, add));
  }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "17", "-d", classes, src)

	w := newClassWriter()
	bsmMutable := w.methodHandle(6, "Boot", "bootstrapMutable",
		"(Ljava/lang/invoke/MethodHandles$Lookup;Ljava/lang/String;Ljava/lang/invoke/MethodType;ILjava/lang/String;)Ljava/lang/invoke/CallSite;")
	bsmConst := w.methodHandle(6, "Boot", "bootstrapConst",
		"(Ljava/lang/invoke/MethodHandles$Lookup;Ljava/lang/String;Ljava/lang/invoke/MethodType;ILjava/lang/Class;)Ljava/lang/invoke/CallSite;")
	bsmVarargs := w.methodHandle(6, "Boot", "bootstrapVarargs",
		"(Ljava/lang/invoke/MethodHandles$Lookup;Ljava/lang/String;Ljava/lang/invoke/MethodType;[Ljava/lang/Object;)Ljava/lang/invoke/CallSite;")
	bootClass := w.addClass("Boot")
	bsmMutableIdx := w.addBSM(bsmMutable, w.integer(10), w.string("plus"))
	bsmConstIdx := w.addBSM(bsmConst, w.integer(21), bootClass)
	bsmVarargsIdx := w.addBSM(bsmVarargs, w.string("a"), w.string("b"))

	indyMutable := w.invokeDynamic(bsmMutableIdx, "op", "(Ljava/lang/String;)I")
	indyConst := w.invokeDynamic(bsmConstIdx, "answer", "()I")
	indyVarargs := w.invokeDynamic(bsmVarargsIdx, "joined", "()Ljava/lang/String;")

	m := &methodCode{w: w}
	// print(indyMutable("abc"))
	m.getOut()
	m.emitLdc(w.string("abc"))
	m.code = append(m.code, 0xBA, byte(indyMutable>>8), byte(indyMutable), 0, 0)
	m.println("(I)V")
	// Boot.swap(10)
	swapRef := w.methodref("Boot", "swap", "(I)V")
	m.code = append(m.code, 0x10, 10, 0xB8, byte(swapRef>>8), byte(swapRef))
	// print(indyMutable("abcd"))
	m.getOut()
	m.emitLdc(w.string("abcd"))
	m.code = append(m.code, 0xBA, byte(indyMutable>>8), byte(indyMutable), 0, 0)
	m.println("(I)V")
	// print(indyConst())
	m.getOut()
	m.code = append(m.code, 0xBA, byte(indyConst>>8), byte(indyConst), 0, 0)
	m.println("(I)V")
	// print(indyVarargs())
	m.getOut()
	m.code = append(m.code, 0xBA, byte(indyVarargs>>8), byte(indyVarargs), 0, 0)
	m.println("(Ljava/lang/String;)V")
	code := append(append([]byte(nil), m.code...), 0xB1)

	this := w.addClass("IndyBoot")
	super := w.addClass("java/lang/Object")
	codeNameIdx := w.utf8("Code")
	mname := w.utf8("main")
	mdesc := w.utf8("([Ljava/lang/String;)V")
	bsmName := w.utf8("BootstrapMethods")

	var body []byte
	body = put2(body, 4) // max_stack
	body = put2(body, 1) // max_locals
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
	out = put2(out, 61)
	out = put2(out, w.poolNext)
	out = append(out, w.pool...)
	out = put2(out, 0x0021)
	out = put2(out, this)
	out = put2(out, super)
	out = put2(out, 0)
	out = put2(out, 0)
	out = put2(out, 1)
	out = append(out, methodInfo...)
	out = put2(out, 1)
	out = append(out, classAttr...)
	if err := os.WriteFile(filepath.Join(classes, "IndyBoot.class"), out, 0o644); err != nil {
		t.Fatal(err)
	}

	want := run(t, "", "java", "-cp", classes, "IndyBoot")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "indyboot")
	build := run(t, "", jc, "build", "-main", "IndyBoot", "-cp", classes, "-o", bin,
		filepath.Join(classes, "IndyBoot.class"))
	if build.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", build.err, build.out)
	}
	got := run(t, "", bin)
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s\n--- jc ---\n%s\n--- jc stderr ---\n%s",
			want.out, got.out, got.err)
	}
	if got.code != want.code {
		t.Fatalf("exit code %d, want %d (stderr: %s)", got.code, want.code, got.err)
	}
}

// TestGenericBridgeAndSignatureReflection compares generic bridge dispatch,
// bridge reflection flags and generic signature reflection with HotSpot.
func TestGenericBridgeAndSignatureReflection(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	src := filepath.Join(tmp, "BridgeSig.java")
	if err := os.WriteFile(src, []byte(`import java.lang.reflect.*;
import java.lang.invoke.*;
import java.util.*;

public class BridgeSig {
  interface Box<T> { T get(); default T or(T fallback) { return get() == null ? fallback : get(); } }
  interface StrBox extends Box<String> { @Override String get(); }
  static class Impl implements Box<String> {
    public String get() { return "base"; }
  }
  static class Sub extends Impl {
    @Override public String get() { return "sub:" + super.get(); }
  }
  static class StrImpl implements StrBox {
    public String get() { return "str"; }
  }
  static <T> T useBox(Box<T> b, T fallback) { return b.or(fallback); }

  static void dump(Class<?> c) {
    List<String> out = new ArrayList<>();
    for (Method m : c.getDeclaredMethods()) {
      if (!m.getName().equals("get")) continue;
      out.add(m.getReturnType().getSimpleName() + ":"
          + m.getGenericReturnType().getTypeName() + ":" + m.isBridge());
    }
    Collections.sort(out);
    System.out.println(c.getSimpleName() + "=" + out);
  }

  static class Handler implements InvocationHandler {
    public Object invoke(Object proxy, Method m, Object[] args) {
      if (m.getName().equals("get")) return "g" + m.getReturnType().getSimpleName();
      return null;
    }
  }

  public static void main(String[] args) throws Throwable {
    Box<String> b = new Sub();
    System.out.println("call=" + b.get() + ":" + useBox(b, "x") + ":"
        + ((Box) new Impl()).get() + ":" + ((Box) new Sub()).get());
    Box<String> sb = new StrImpl();
    System.out.println("str=" + sb.get() + ":" + useBox(sb, "x"));
    dump(Impl.class);
    dump(Sub.class);
    dump(StrBox.class);
    dump(StrImpl.class);
    System.out.println("sig=" + BridgeSig.class.getDeclaredMethod("useBox", Box.class, Object.class)
        .getGenericReturnType() + ":"
        + Arrays.toString(BridgeSig.class.getDeclaredMethod("useBox", Box.class, Object.class)
            .getGenericParameterTypes()));
    MethodHandles.Lookup lk = MethodHandles.lookup();
    MethodHandle actual = lk.findVirtual(Sub.class, "get", MethodType.methodType(String.class));
    MethodHandle bridge = lk.findVirtual(Sub.class, "get", MethodType.methodType(Object.class));
    System.out.println("mh=" + (String) actual.invokeExact(new Sub())
        + ":" + (Object) bridge.invokeExact(new Sub()));
    Object p = Proxy.newProxyInstance(BridgeSig.class.getClassLoader(),
        new Class<?>[]{StrBox.class}, new Handler());
    Box<String> pb = (Box<String>) p;
    System.out.println("proxy=" + pb.get() + ":" + ((StrBox) p).get());
  }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "17", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "BridgeSig")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "bridgesig")
	build := run(t, "", jc, "build", "-release", "17", "-cp", classes, "-main", "BridgeSig", "-o", bin, src)
	if build.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", build.err, build.out)
	}
	got := run(t, "", bin)
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s\n--- jc ---\n%s\n--- jc stderr ---\n%s",
			want.out, got.out, got.err)
	}
	if got.code != want.code {
		t.Fatalf("exit code %d, want %d (stderr: %s)", got.code, want.code, got.err)
	}
}

// TestProxyMetadataScopedToRequestedInterfaces checks that Proxy handler
// Method metadata comes from the interfaces requested for that proxy, even
// when the compiled world contains other unrelated interfaces, and that
// incompatible same-signature return types are rejected like HotSpot.
func TestProxyMetadataScopedToRequestedInterfaces(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "ProxyScope.java")
	if err := os.WriteFile(src, []byte(`import java.lang.reflect.*;

public class ProxyScope {
  interface Box<T> { T get(); }
  interface StrBox extends Box<String> { String get(); }
  interface IntBox extends Box<Integer> { Integer get(); }
  static class H implements InvocationHandler {
    public Object invoke(Object p, Method m, Object[] a) {
      return m.getReturnType().getSimpleName() + ":" + m.getDeclaringClass().getSimpleName();
    }
  }
  public static void main(String[] args) {
    System.out.println("loaded=" + IntBox.class.getSimpleName());
    Object p = Proxy.newProxyInstance(ProxyScope.class.getClassLoader(),
        new Class<?>[]{StrBox.class}, new H());
    System.out.println("str=" + ((StrBox) p).get());
    System.out.println("box=" + ((Box<String>) p).get());
    try {
      Proxy.newProxyInstance(ProxyScope.class.getClassLoader(),
          new Class<?>[]{StrBox.class, IntBox.class}, new H());
      System.out.println("both=ok");
    } catch (Throwable e) {
      System.out.println("both=" + e.getClass().getSimpleName());
    }
  }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "17", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "ProxyScope")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "proxyscope")
	build := run(t, "", jc, "build", "-release", "17", "-main", "ProxyScope", "-o", bin, src)
	if build.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", build.err, build.out)
	}
	got := run(t, "", bin)
	if got.out != want.out || got.code != want.code {
		t.Fatalf("output mismatch\n--- java ---\n%s--- jc ---\n%s--- stderr ---\n%s",
			want.out, got.out, got.err)
	}
}
