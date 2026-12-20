package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func writeFileT(t *testing.T, path, data string) {
	t.Helper()
	if err := os.MkdirAll(filepath.Dir(path), 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(path, []byte(data), 0o644); err != nil {
		t.Fatal(err)
	}
}

func buildAndCompare(t *testing.T, jc string, args []string, cp, main, outDir, mainSrc string, javaArgs, nativeArgs []string, release string) string {
	t.Helper()
	classes := filepath.Join(outDir, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	src := filepath.Join(outDir, "Main.java")
	writeFileT(t, src, mainSrc)
	javacArgs := []string{}
	if release != "" {
		javacArgs = append(javacArgs, "--release", release)
	}
	if cp != "" {
		javacArgs = append(javacArgs, "-cp", cp)
	}
	javacArgs = append(javacArgs, "-d", classes, src)
	javac(t, javacArgs...)
	javaCmd := []string{"-cp", classes}
	if cp != "" {
		javaCmd = []string{"-cp", classes + string(os.PathListSeparator) + cp}
	}
	javaCmd = append(javaCmd, main)
	javaCmd = append(javaCmd, javaArgs...)
	want := run(t, "", "java", javaCmd...)
	bin := filepath.Join(outDir, "bin")
	buildArgs := []string{"build"}
	if cp != "" {
		buildArgs = append(buildArgs, "-cp", cp)
	}
	buildArgs = append(buildArgs, "-main", main, "-o", bin, classes)
	built := run(t, "", jc, buildArgs...)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin, nativeArgs...)
	if got.code != want.code {
		t.Fatalf("exit code %d, want %d\nstdout:\n%s\nstderr:\n%s", got.code, want.code, got.out, got.err)
	}
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s--- jc ---\n%s--- stderr ---\n%s", want.out, got.out, got.err)
	}
	return got.out
}

const perLoaderBaseSrc = `public class Base {
  public static int baseCount = 7;
  public int bumpBase() { baseCount++; return baseCount; }
}`

const perLoaderHelperSrc = `public class Helper extends Base {
  public static int n = 0;
  public int bump() { n += 2; return n; }
  public static int bumpStatic() { n += 10; return n; }
}`

const perLoaderMainSrc = `import java.io.*;
import java.net.*;
import java.nio.file.*;
import java.lang.reflect.*;
import java.util.*;
import java.util.concurrent.*;

public class Main {
  static class PathLoader extends ClassLoader {
    final String dir;
    PathLoader(String d, ClassLoader p) { super(p); this.dir = d; }
    protected Class<?> findClass(String name) throws ClassNotFoundException {
      try {
        byte[] b = Files.readAllBytes(Paths.get(dir, name.replace('.', '/') + ".class"));
        return defineClass(name, b, 0, b.length);
      } catch (IOException e) { throw new ClassNotFoundException(name); }
    }
  }
  static class ParallelLoader extends ClassLoader {
    static { System.out.println("reg=" + registerAsParallelCapable()); }
    final String dir;
    final CountDownLatch both;
    ParallelLoader(String d, CountDownLatch b) { super(null); dir = d; both = b; }
    protected Class<?> findClass(String name) throws ClassNotFoundException {
      try {
        both.countDown();
        both.await();
        byte[] b = Files.readAllBytes(Paths.get(dir, name + ".class"));
        return defineClass(name, b, 0, b.length);
      } catch (Exception e) { throw new ClassNotFoundException(name); }
    }
  }
  static Class<?> pa, pb;
  public static void main(String[] args) throws Exception {
    String dir = args[0];
    PathLoader l1 = new PathLoader(dir, null);
    PathLoader l2 = new PathLoader(dir, null);
    Class<?> c1 = l1.loadClass("Helper");
    Class<?> c2 = l2.loadClass("Helper");
    System.out.println("same=" + (c1 == c2) + " names=" + c1.getName() + "/" + c2.getName()
        + " loaders=" + (c1.getClassLoader() == l1) + "/" + (c2.getClassLoader() == l2));
    System.out.println("supers=" + (c1.getSuperclass() == c2.getSuperclass())
        + " baseName=" + c1.getSuperclass().getName());
    Object o1 = c1.getDeclaredConstructor().newInstance();
    Object o2 = c2.getDeclaredConstructor().newInstance();
    Method m1 = c1.getMethod("bump");
    Method m2 = c2.getMethod("bump");
    System.out.println("bumps=" + m1.invoke(o1) + "," + m1.invoke(o1) + "," + m2.invoke(o2));
    Field n1 = c1.getDeclaredField("n");
    Field n2 = c2.getDeclaredField("n");
    Field b1 = c1.getSuperclass().getDeclaredField("baseCount");
    Field b2 = c2.getSuperclass().getDeclaredField("baseCount");
    Method mb1 = c1.getSuperclass().getMethod("bumpBase");
    mb1.invoke(o1);
    System.out.println("statics=" + n1.getInt(null) + "," + n2.getInt(null) + "/"
        + b1.getInt(null) + "," + b2.getInt(null));
    Method s1 = c1.getMethod("bumpStatic");
    Method s2 = c2.getMethod("bumpStatic");
    System.out.println("staticMethods=" + s1.invoke(null) + "," + s2.invoke(null)
        + "/" + n1.getInt(null) + "," + n2.getInt(null));
    try { c1.cast(o2); System.out.println("cast=ok"); }
    catch (Throwable t) { System.out.println("cast=" + t.getClass().getSimpleName()); }

    CountDownLatch both = new CountDownLatch(2);
    final ParallelLoader pl = new ParallelLoader(dir, both);
    Thread t1 = new Thread(new Runnable() { public void run() {
      try { pa = pl.loadClass("Base"); } catch (Exception e) { e.printStackTrace(); }
    }});
    Thread t2 = new Thread(new Runnable() { public void run() {
      try { pb = pl.loadClass("Helper"); } catch (Exception e) { e.printStackTrace(); }
    }});
    t1.start(); t2.start(); t1.join(); t2.join();
    System.out.println("parallel=" + (pa != null) + "," + (pb != null)
        + " sameLoader=" + (pa.getClassLoader() == pb.getClassLoader()));
  }
}`

func TestClassLoaderPerLoaderIdentityAndParallel(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	helperDir := filepath.Join(tmp, "helper")
	if err := os.MkdirAll(helperDir, 0o755); err != nil {
		t.Fatal(err)
	}
	writeFileT(t, filepath.Join(tmp, "Base.java"), perLoaderBaseSrc)
	writeFileT(t, filepath.Join(tmp, "Helper.java"), perLoaderHelperSrc)
	javac(t, "--release", "8", "-d", helperDir, filepath.Join(tmp, "Base.java"), filepath.Join(tmp, "Helper.java"))
	got := buildAndCompare(t, jc, nil, helperDir, "Main", tmp, perLoaderMainSrc, []string{helperDir}, []string{helperDir}, "8")
	if !strings.Contains(got, "same=false") || !strings.Contains(got, "cast=ClassCastException") ||
		!strings.Contains(got, "parallel=true,true") {
		t.Fatalf("unexpected output:\n%s", got)
	}
}

const sealedMainSrc = `import java.net.*;
import java.nio.file.*;
import java.lang.reflect.*;

public class Main {
  static class PathLoader extends ClassLoader {
    final String dir;
    PathLoader(String d, ClassLoader p) { super(p); dir = d; }
    protected Class<?> findClass(String n) throws ClassNotFoundException {
      try {
        byte[] b = Files.readAllBytes(Paths.get(dir, n.replace('.', '/') + ".class"));
        return defineClass(n, b, 0, b.length);
      } catch (Exception e) { throw new ClassNotFoundException(n); }
    }
    void mk(String n, URL u) { definePackage(n, null, null, null, null, null, null, u); }
    void mkPlain(String n) { definePackage(n, null, null, null, null, null, null, null); }
  }
  static String load(URLClassLoader l, String n) throws Exception {
    Class<?> c = l.loadClass(n);
    Object o = c.getDeclaredConstructor().newInstance();
    return c.getName() + ":" + c.getMethod("hi").invoke(o) + ":" + c.getPackage().getName()
        + ":" + c.getPackage().isSealed();
  }
  public static void main(String[] a) throws Exception {
    URL u1 = new URL("file:" + a[0]);
    PathLoader l = new PathLoader(a[1], null);
    l.mk("p", u1);
    Class<?> c = l.loadClass("p.A");
    Package p = c.getPackage();
    System.out.println("pkg=" + p + " name=" + p.getName() + " sealed=" + p.isSealed()
        + " same=" + p.isSealed(u1) + " neq=" + p.isSealed(new URL("file:/other.jar")));
    try { l.mkPlain("p"); System.out.println("dup=no"); }
    catch (Throwable t) { System.out.println("dup=" + t.getClass().getSimpleName()); }
    URLClassLoader l1 = new URLClassLoader(new URL[]{new URL("file:" + a[2]), new URL("file:" + a[3])}, null);
    System.out.println("sealed=" + load(l1, "p.A"));
    try { System.out.println("viol=" + load(l1, "p.B")); }
    catch (Throwable t) { System.out.println("viol=" + t.getClass().getSimpleName()); }
    l1.close();
  }
}`

func TestPackageSealing(t *testing.T) {
	need(t, "javac", "java", "jar")
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "pclasses")
	writeFileT(t, filepath.Join(tmp, "A.java"), "package p; public class A { public String hi(){return \"A\";} }")
	writeFileT(t, filepath.Join(tmp, "B.java"), "package p; public class B { public String hi(){return \"B\";} }")
	javac(t, "--release", "8", "-d", classes, filepath.Join(tmp, "A.java"), filepath.Join(tmp, "B.java"))
	j1 := filepath.Join(tmp, "j1")
	j2 := filepath.Join(tmp, "j2")
	aBytes, _ := os.ReadFile(filepath.Join(classes, "p", "A.class"))
	bBytes, _ := os.ReadFile(filepath.Join(classes, "p", "B.class"))
	writeFileT(t, filepath.Join(j1, "p", "A.class"), string(aBytes))
	writeFileT(t, filepath.Join(j2, "p", "B.class"), string(bBytes))
	mf := filepath.Join(tmp, "mf.txt")
	writeFileT(t, mf, "Manifest-Version: 1.0\nSealed: true\n\n")
	jar1 := filepath.Join(tmp, "a1.jar")
	jar2 := filepath.Join(tmp, "a2.jar")
	run(t, j1, "jar", "cfm", jar1, mf, "p/A.class")
	run(t, j2, "jar", "cfm", jar2, mf, "p/B.class")
	buildAndCompare(t, jc, nil, classes, "Main", tmp, sealedMainSrc,
		[]string{classes, classes, jar1, jar2}, []string{classes, classes, jar1, jar2}, "8")
}

const signedMainSrc = `import java.net.*;
import java.security.*;
import java.security.cert.*;

public class Main {
  public static void main(String[] a) throws Exception {
    URLClassLoader l = new URLClassLoader(new URL[]{new URL("file:" + a[0])}, null);
    Class<?> c = l.loadClass("p.A");
    Object o = c.getDeclaredConstructor().newInstance();
    Object[] s = c.getSigners();
    System.out.println("hi=" + c.getMethod("hi").invoke(o) + " signers=" + (s == null ? "null" : s.length));
    if (s != null && s.length > 0) {
      X509Certificate x = (X509Certificate) s[0];
      System.out.println("cert=" + (s[0] instanceof X509Certificate) + " subj=" + x.getSubjectX500Principal().getName());
    }
    ProtectionDomain pd = c.getProtectionDomain();
    CodeSource cs = pd.getCodeSource();
    System.out.println("loc=" + cs.getLocation() + " certs=" + (cs.getCertificates() == null ? "null" : cs.getCertificates().length));
    l.close();
    URLClassLoader t = new URLClassLoader(new URL[]{new URL("file:" + a[1])}, null);
    try { t.loadClass("p.A"); System.out.println("tampered=loaded"); }
    catch (Throwable e) { System.out.println("tampered=" + e.getClass().getSimpleName()); }
    t.close();
  }
}`

func TestSignedJarClassLoading(t *testing.T) {
	need(t, "javac", "java", "jar", "keytool", "jarsigner")
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	writeFileT(t, filepath.Join(tmp, "A.java"), "package p; public class A { public String hi(){return \"signed\";} }")
	javac(t, "--release", "8", "-d", classes, filepath.Join(tmp, "A.java"))
	plain := filepath.Join(tmp, "plain.jar")
	run(t, classes, "jar", "cf", plain, "p/A.class")
	ks := filepath.Join(tmp, "ks.jks")
	if r := run(t, "", "keytool", "-genkeypair", "-keystore", ks, "-storepass", "changeit",
		"-keypass", "changeit", "-alias", "test", "-keyalg", "RSA", "-keysize", "2048",
		"-validity", "3650", "-dname", "CN=Test Signer,O=JC,C=US"); r.code != 0 {
		t.Fatalf("keytool failed: %s", r.err)
	}
	if r := run(t, "", "jarsigner", "-keystore", ks, "-storepass", "changeit", "-keypass",
		"changeit", plain, "test"); r.code != 0 {
		t.Fatalf("jarsigner failed: %s", r.err)
	}
	// Extract signed jar contents, replace the class, and re-jar without manifest.
	unz := filepath.Join(tmp, "unz")
	if err := os.MkdirAll(unz, 0o755); err != nil {
		t.Fatal(err)
	}
	run(t, unz, "jar", "xf", plain)
	tamperSrc := filepath.Join(tmp, "tamper-src", "A.java")
	writeFileT(t, tamperSrc, "package p; public class A { public String hi(){return \"TAMPER\";} }")
	tamperClasses := filepath.Join(tmp, "tamper")
	javac(t, "--release", "8", "-d", tamperClasses, tamperSrc)
	bad, _ := os.ReadFile(filepath.Join(tamperClasses, "p", "A.class"))
	if err := os.WriteFile(filepath.Join(unz, "p", "A.class"), bad, 0o644); err != nil {
		t.Fatal(err)
	}
	tampered := filepath.Join(tmp, "tampered.jar")
	run(t, unz, "jar", "cfM", tampered, ".")
	buildAndCompare(t, jc, nil, classes, "Main", tmp, signedMainSrc,
		[]string{plain, tampered}, []string{plain, tampered}, "8")
}

const constraintMainSrc = `import java.io.*;
import java.nio.file.*;

public class Main {
  static class L extends ClassLoader {
    final String dir;
    final String first;
    L(String d, ClassLoader p, String f) { super(p); dir = d; first = f; }
    protected Class<?> findClass(String n) throws ClassNotFoundException {
      try {
        byte[] b = Files.readAllBytes(Paths.get(dir, n + ".class"));
        return defineClass(n, b, 0, b.length);
      } catch (Exception e) { throw new ClassNotFoundException(n); }
    }
    public Class<?> loadClass(String n) throws ClassNotFoundException {
      if (first.equals(n)) {
        Class<?> c = findLoadedClass(n);
        if (c == null) c = findClass(n);
        return c;
      }
      return super.loadClass(n);
    }
  }
  public static void main(String[] a) throws Exception {
    L pl = new L(a[0], null, "NONE");
    Class<?> t1 = pl.loadClass("T");
    pl.loadClass("B");
    L cl = new L(a[1], pl, "T");
    try {
      Class<?> t2 = cl.loadClass("T");
      System.out.println("t2same=" + (t1 == t2));
      Class<?> ac = cl.loadClass("A");
      Object ao = ac.getDeclaredConstructor().newInstance();
      Object to = t2.getDeclaredConstructor().newInstance();
      ac.getMethod("go", t2).invoke(ao, to);
      System.out.println("constraint=ok");
    } catch (Throwable t) {
      System.out.println("err=" + t.getClass().getSimpleName());
      System.out.println("cause=" + (t.getCause() == null ? "null" : t.getCause().getClass().getSimpleName()));
    }
  }
}`

func TestClassLoaderConstraints(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	pDir := filepath.Join(tmp, "parent")
	cDir := filepath.Join(tmp, "child")
	writeFileT(t, filepath.Join(tmp, "T.java"), "public class T { public String id(){return \"T\";} }")
	writeFileT(t, filepath.Join(tmp, "B.java"), "public class B { public void m(T t){ System.out.println(\"B.m \" + t.id()); } }")
	writeFileT(t, filepath.Join(tmp, "A.java"), "public class A { public void go(T t){ new B().m(t); } }")
	javac(t, "--release", "8", "-d", pDir, filepath.Join(tmp, "T.java"), filepath.Join(tmp, "B.java"))
	javac(t, "--release", "8", "-cp", pDir, "-d", cDir, filepath.Join(tmp, "A.java"))
	tBytes, _ := os.ReadFile(filepath.Join(pDir, "T.class"))
	writeFileT(t, filepath.Join(cDir, "T.class"), string(tBytes))
	cp := pDir + string(os.PathListSeparator) + cDir
	got := buildAndCompare(t, jc, nil, cp, "Main", tmp, constraintMainSrc,
		[]string{pDir, cDir}, []string{pDir, cDir}, "8")
	if !strings.Contains(got, "err=InvocationTargetException") || !strings.Contains(got, "cause=LinkageError") {
		t.Fatalf("constraint violation not reported like HotSpot:\n%s", got)
	}
}

const moduleMainSrc = `import java.lang.module.*;
import java.lang.ModuleLayer;
import java.util.*;
import java.nio.file.*;

public class Main {
  public static void main(String[] a) throws Exception {
    ModuleLayer boot = ModuleLayer.boot();
    System.out.println("boot=" + boot.findModule("java.base").isPresent());
    System.out.println("strmod=" + String.class.getModule().getName());
    System.out.println("unnamed=" + !Main.class.getModule().isNamed() + " name=" + Main.class.getModule().getName());
    System.out.println("cun=" + (Main.class.getClassLoader().getUnnamedModule() == Main.class.getModule()));
    ModuleFinder f = ModuleFinder.of(Paths.get(a[0]));
    System.out.println("find=" + f.find("m").isPresent() + " all=" + f.findAll().size());
    HashSet<String> roots = new HashSet<>();
    roots.add("m");
    Configuration cfg = Configuration.resolve(f, Collections.singletonList(ModuleLayer.boot().configuration()),
        ModuleFinder.of(), roots);
    ModuleLayer layer = ModuleLayer.defineModulesWithOneLoader(cfg,
        Collections.singletonList(ModuleLayer.boot()), ClassLoader.getSystemClassLoader()).layer();
    Module mod = layer.findModule("m").get();
    System.out.println("mod=" + mod.getName() + " named=" + mod.isNamed()
        + " layer=" + (mod.getLayer() == layer) + " pkg=" + mod.getPackages().contains("p")
        + " desc=" + mod.getDescriptor().name());
    Class<?> c = mod.getClassLoader().loadClass("p.M");
    System.out.println("class=" + c.getName() + " sameLayer=" + (c.getModule() == mod)
        + " hi=" + c.getMethod("hi").invoke(null));
  }
}`

func TestModuleLayerLoading(t *testing.T) {
	need(t, "javac", "java", "jar")
	jc := buildJC(t)
	tmp := t.TempDir()
	mods := filepath.Join(tmp, "mods")
	writeFileT(t, filepath.Join(tmp, "module-info.java"), "module m { exports p; }")
	writeFileT(t, filepath.Join(tmp, "M.java"), "package p; public class M { public static String hi(){return \"hi\";} }")
	javac(t, "-d", mods, filepath.Join(tmp, "module-info.java"), filepath.Join(tmp, "M.java"))
	jarPath := filepath.Join(tmp, "m.jar")
	run(t, mods, "jar", "--create", "--file", jarPath, ".")
	buildAndCompare(t, jc, nil, mods, "Main", tmp, moduleMainSrc, []string{jarPath}, []string{jarPath}, "")
}

const unloadMainSrc = `import java.io.*;
import java.nio.file.*;
import java.lang.ref.*;
import java.lang.reflect.*;
import java.lang.management.*;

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
        WeakReference<ClassLoader> wl = new WeakReference<ClassLoader>(l);
        Class<?> c = l.loadClass("Helper");
        WeakReference<Class<?>> wc = new WeakReference<Class<?>>(c);
        Object o = c.getDeclaredConstructor().newInstance();
        Method bump = c.getMethod("bump");
        Field n = c.getDeclaredField("n");
        n.setAccessible(true);
        WeakReference<Method> wm = new WeakReference<Method>(bump);
        WeakReference<Field> wf = new WeakReference<Field>(n);
        String before = "first=" + bump.invoke(o) + "," + bump.invoke(o)
            + " n=" + n.getInt(null)
            + " refl=" + (c.getDeclaredMethods().length > 0)
            + " loader=" + (c.getClassLoader() == l);
        n.setInt(null, 99);
        Package p = c.getPackage();
        WeakReference<Package> wp = new WeakReference<Package>(p);
        refs = new WeakReference[]{wl, wc, wp, wm, wf};
        workerOut = before;
      } catch (Throwable t) {
        t.printStackTrace();
      }
    }
  }
  public static void main(String[] args) throws Exception {
    ClassLoadingMXBean cl = ManagementFactory.getClassLoadingMXBean();
    long unloadedBefore = cl.getUnloadedClassCount();
    Worker w = new Worker(args[0]);
    w.start();
    w.join();
    WeakReference wl = refs[0], wc = refs[1], wp = refs[2], wm = refs[3], wf = refs[4];
    refs = null;
    long loadedWithClass = cl.getLoadedClassCount();
    for (int i = 0; i < 20 && (wl.get() != null || wc.get() != null || wp.get() != null
        || wm.get() != null || wf.get() != null); i++) {
      byte[] junk = new byte[4096];
      junk[i & 255] = (byte) i;
      System.gc();
      System.runFinalization();
    }
    System.out.println("before=" + workerOut);
    System.out.println("released=" + (wl.get() == null) + "," + (wc.get() == null)
        + "," + (wp.get() == null) + "," + (wm.get() == null) + "," + (wf.get() == null));
    System.out.println("counts=" + (cl.getLoadedClassCount() < loadedWithClass)
        + "," + (cl.getUnloadedClassCount() > unloadedBefore)
        + "," + (cl.getTotalLoadedClassCount() >= cl.getLoadedClassCount()));
    PathLoader l2 = new PathLoader(args[0]);
    Class<?> c2 = l2.loadClass("Helper");
    Object o2 = c2.getDeclaredConstructor().newInstance();
    Field n2 = c2.getDeclaredField("n");
    n2.setAccessible(true);
    Method bump2 = c2.getMethod("bump");
    int initial = n2.getInt(null);
    String reload = "initial=" + initial + " bumps=" + bump2.invoke(o2) + "," + bump2.invoke(o2)
        + " refl=" + (c2.getDeclaredMethods().length > 0)
        + " loader=" + (c2.getClassLoader() == l2);
    System.out.println("reload=" + reload);
  }
}`

func TestClassLoaderUnloadingMetadataLifetime(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	helperDir := filepath.Join(tmp, "helper")
	mainDir := filepath.Join(tmp, "main")
	writeFileT(t, filepath.Join(tmp, "Helper.java"),
		`public class Helper {
  public static int n = 5;
  public int bump() { n += 2; return n; }
}`)
	writeFileT(t, filepath.Join(tmp, "Main.java"), unloadMainSrc)
	javac(t, "--release", "8", "-d", helperDir, filepath.Join(tmp, "Helper.java"))
	javac(t, "--release", "8", "-cp", helperDir, "-d", mainDir, filepath.Join(tmp, "Main.java"))
	bin := filepath.Join(tmp, "bin")
	built := run(t, "", jc, "build", "-cp", helperDir, "-main", "Main", "-o", bin, mainDir)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin, helperDir)
	if got.code != 0 {
		t.Fatalf("binary failed: exit %d: %s\nstdout:\n%s", got.code, got.err, got.out)
	}
	want := "before=first=7,9 n=9 refl=true loader=true\n" +
		"released=true,true,true,true,true\n" +
		"counts=true,true,true\n" +
		"reload=initial=5 bumps=7,9 refl=true loader=true\n"
	if got.out != want {
		t.Fatalf("stdout mismatch\n--- want ---\n%s--- got ---\n%s--- stderr ---\n%s",
			want, got.out, got.err)
	}
}

const methodAreaMainSrc = `import java.io.*;
import java.lang.management.*;
import java.lang.ref.*;
import java.lang.reflect.*;
import java.nio.file.*;
import java.util.*;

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
        Class<?> c = l.loadClass("Helper");
        Object o = c.getDeclaredConstructor().newInstance();
        Method m = c.getDeclaredMethod("bump");
        Method vm = c.getMethod("bump");
        Field f = c.getDeclaredField("n");
        Field vf = c.getField("n");
        f.setAccessible(true);
        vf.setAccessible(true);
        int v1 = ((Integer) m.invoke(o)).intValue();
        int v2 = ((Integer) vm.invoke(o)).intValue();
        int f1 = f.getInt(null);
        int f2 = vf.getInt(null);
        for (int i = 0; i < 32; i++) {
          c.getDeclaredMethod("bump");
          c.getMethod("bump");
          c.getDeclaredField("n");
          c.getField("n");
        }
        boolean decl = m.getDeclaringClass() == c && vm.getDeclaringClass() == c
            && f.getDeclaringClass() == c && vf.getDeclaringClass() == c;
        boolean lists = c.getDeclaredMethods().length > 0
            && c.getDeclaredConstructors().length > 0
            && c.getDeclaredFields().length > 0;
        Method bump2 = c.getDeclaredMethod("bump");
        bump2.setAccessible(false);
        boolean accessibleLocal = f.isAccessible() != bump2.isAccessible();
        refs = new WeakReference[] { new WeakReference<ClassLoader>(l),
            new WeakReference<Class<?>>(c), new WeakReference<Method>(m),
            new WeakReference<Method>(vm), new WeakReference<Field>(f),
            new WeakReference<Field>(vf), new WeakReference<Method>(bump2) };
        workerOut = "first=" + v1 + "," + v2 + "," + f1 + "," + f2
            + " decl=" + decl + " lists=" + lists + " local=" + accessibleLocal;
      } catch (Throwable t) {
        t.printStackTrace();
      }
    }
  }
  public static void main(String[] args) throws Exception {
    MemoryPoolMXBean meta = null;
    List<MemoryPoolMXBean> pools = ManagementFactory.getMemoryPoolMXBeans();
    for (int i = 0; i < pools.size(); i++) {
      if ("Metaspace".equals(pools.get(i).getName())) meta = pools.get(i);
    }
    ClassLoadingMXBean cl = ManagementFactory.getClassLoadingMXBean();
    long beforeUsed = meta.getUsage().getUsed();
    long unloadedBefore = cl.getUnloadedClassCount();
    Worker w = new Worker(args[0]);
    w.start();
    w.join();
    long loadedUsed = meta.getUsage().getUsed();
    WeakReference wl = refs[0], wc = refs[1], wm = refs[2], wvm = refs[3];
    WeakReference wf = refs[4], wvf = refs[5], wb = refs[6];
    refs = null;
    long loadedCount = cl.getLoadedClassCount();
    for (int i = 0; i < 60 && (wl.get() != null || wc.get() != null || wm.get() != null
        || wvm.get() != null || wf.get() != null || wvf.get() != null || wb.get() != null
        || cl.getUnloadedClassCount() == unloadedBefore); i++) {
      byte[] junk = new byte[4096];
      junk[i & 255] = (byte) i;
      System.gc();
      System.runFinalization();
    }
    long afterUsed = meta.getUsage().getUsed();
    System.out.println("worker=" + workerOut);
    System.out.println("released=" + (wl.get() == null) + "," + (wc.get() == null)
        + "," + (wm.get() == null) + "," + (wvm.get() == null)
        + "," + (wf.get() == null) + "," + (wvf.get() == null) + "," + (wb.get() == null));
    System.out.println("counts=" + (cl.getUnloadedClassCount() > unloadedBefore)
        + "," + (cl.getLoadedClassCount() < loadedCount));
    System.out.println("metaspace=" + (loadedUsed > beforeUsed)
        + "," + (afterUsed < loadedUsed) + "," + (afterUsed <= beforeUsed + 8192));
    PathLoader l2 = new PathLoader(args[0]);
    Class<?> c2 = l2.loadClass("Helper");
    Object o2 = c2.getDeclaredConstructor().newInstance();
    Method m2 = c2.getDeclaredMethod("bump");
    Field n2 = c2.getDeclaredField("n");
    n2.setAccessible(true);
    String reload = "initial=" + n2.getInt(null) + " bumps=" + m2.invoke(o2) + ","
        + m2.invoke(o2) + " decl=" + (m2.getDeclaringClass() == c2);
    System.out.println("reload=" + reload);
  }
}`

func TestClassLoaderMethodAreaMetadata(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	helperDir := filepath.Join(tmp, "helper")
	mainDir := filepath.Join(tmp, "main")
	writeFileT(t, filepath.Join(tmp, "Iface.java"), `public interface Iface { int value(); }`)
	writeFileT(t, filepath.Join(tmp, "Base.java"), `public class Base {
  public int base() { return 1; }
}`)
	writeFileT(t, filepath.Join(tmp, "Helper.java"), `public class Helper extends Base implements Iface {
  public static int n = 5;
  public int bump() { n += 2; return n; }
  public int value() { return 40 + n; }
}`)
	writeFileT(t, filepath.Join(tmp, "Main.java"), methodAreaMainSrc)
	javac(t, "--release", "8", "-d", helperDir, filepath.Join(tmp, "Iface.java"),
		filepath.Join(tmp, "Base.java"), filepath.Join(tmp, "Helper.java"))
	javac(t, "--release", "8", "-cp", helperDir, "-d", mainDir, filepath.Join(tmp, "Main.java"))
	bin := filepath.Join(tmp, "bin")
	built := run(t, "", jc, "build", "-cp", helperDir, "-main", "Main", "-o", bin, mainDir)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin, helperDir)
	if got.code != 0 {
		t.Fatalf("binary failed: exit %d: %s\nstdout:\n%s", got.code, got.err, got.out)
	}
	want := "worker=first=7,9,9,9 decl=true lists=true local=true\n" +
		"released=true,true,true,true,true,true,true\n" +
		"counts=true,true\n" +
		"metaspace=true,true,true\n" +
		"reload=initial=5 bumps=7,9 decl=true\n"
	if got.out != want {
		t.Fatalf("stdout mismatch\n--- want ---\n%s--- got ---\n%s--- stderr ---\n%s",
			want, got.out, got.err)
	}
}

const classNameSource = `public class Main {
  static class NamedLoader extends ClassLoader {
    NamedLoader() { super("NamedLoader", ClassLoader.getSystemClassLoader()); }
  }
  static class UnnamedLoader extends ClassLoader {
  }
  static String loaderName(ClassLoader loader) {
    return loader == null ? "null" : loader.getName();
  }
  public static void main(String[] args) {
    ClassLoader platform = ClassLoader.getPlatformClassLoader();
    ClassLoader system = ClassLoader.getSystemClassLoader();
    System.out.println("bootstrap=" + loaderName(String.class.getClassLoader()));
    System.out.println("platform=" + loaderName(platform));
    System.out.println("system=" + loaderName(system));
    System.out.println("custom=" + new NamedLoader().getName());
    System.out.println("unnamed=" + new UnnamedLoader().getName());
    System.out.println("urlNamed=" + new java.net.URLClassLoader(
        "URLNamed", new java.net.URL[0], null).getName());
  }
}`

func TestClassLoaderGetName(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	got := buildAndCompare(t, jc, nil, "", "Main", tmp, classNameSource, nil, nil, "17")
	for _, want := range []string{
		"bootstrap=null", "platform=platform", "system=app",
		"custom=NamedLoader", "unnamed=null", "urlNamed=URLNamed",
	} {
		if !strings.Contains(got, want) {
			t.Fatalf("missing %q in output:\n%s", want, got)
		}
	}
}
