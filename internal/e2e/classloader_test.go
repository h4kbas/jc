package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

const classLoaderHelperSrc = `public class Helper {
    public String hello() { return "hello-from-helper"; }
}`

const classLoaderMainSrc = `import java.io.*;
import java.net.*;
import java.net.URLClassLoader;
import java.nio.file.*;
import java.util.*;

public class Main {
  static String read(InputStream in) throws Exception {
    if (in == null) return "null";
    StringBuilder sb = new StringBuilder();
    int c;
    while ((c = in.read()) >= 0) sb.append((char) c);
    in.close();
    return sb.toString().trim();
  }

  static class PathLoader extends ClassLoader {
    final String dir;
    PathLoader(String dir, ClassLoader parent) { super(parent); this.dir = dir; }
    protected Class<?> findClass(String name) throws ClassNotFoundException {
      try {
        byte[] b = Files.readAllBytes(Paths.get(dir, name.replace('.', '/') + ".class"));
        return defineClass(name, b, 0, b.length);
      } catch (IOException e) {
        throw new ClassNotFoundException(name);
      }
    }
    protected URL findResource(String name) {
      try {
        File f = new File(dir, name);
        return f.exists() ? f.toURI().toURL() : null;
      } catch (Exception e) {
        return null;
      }
    }
    Class<?> loaded(String n) { return findLoadedClass(n); }
    Class<?> def(String n, byte[] b) { return defineClass(n, b, 0, b.length); }
    Class<?> defPd(String n, byte[] b) { return defineClass(n, b, 0, b.length, null); }
  }

  static class LoggingLoader extends ClassLoader {
    final String dir;
    LoggingLoader(String dir) { super(null); this.dir = dir; }
    public Class<?> loadClass(String name) throws ClassNotFoundException {
      if (name.equals("Helper")) System.out.println("load=" + name);
      return super.loadClass(name);
    }
    protected Class<?> findClass(String name) throws ClassNotFoundException {
      try {
        byte[] b = Files.readAllBytes(Paths.get(dir, name.replace('.', '/') + ".class"));
        return defineClass(name, b, 0, b.length);
      } catch (IOException e) {
        throw new ClassNotFoundException(name);
      }
    }
  }

  static class GetResourceLoader extends ClassLoader {
    final String dir;
    GetResourceLoader(String dir) { super(null); this.dir = dir; }
    public URL getResource(String name) {
      try {
        File f = new File(dir, name);
        return f.exists() ? f.toURI().toURL() : null;
      } catch (Exception e) {
        return null;
      }
    }
  }

  static class StreamLoader extends ClassLoader {
    StreamLoader() { super(null); }
    public InputStream getResourceAsStream(String name) {
      return new ByteArrayInputStream(("direct:" + name).getBytes());
    }
  }

  public static void main(String[] args) throws Exception {
    String dir = args[0];
    String jar = args[1];

    ClassLoader sys = ClassLoader.getSystemClassLoader();
    ClassLoader sysParent = sys.getParent();
    System.out.println("sys=" + (sys != null) + " sysParent=" + (sysParent != null)
        + " sysParentRoot=" + (sysParent != null && sysParent.getParent() == null));
    ClassLoader dflt = new ClassLoader() {};
    System.out.println("dfltParent=" + (dflt.getParent() == sys));
    ClassLoader nullParent = new ClassLoader(null) {};
    System.out.println("nullParent=" + (nullParent.getParent() == null));
    ClassLoader child = new ClassLoader(dflt) {};
    System.out.println("explicitParent=" + (child.getParent() == dflt));

    PathLoader pl = new PathLoader(dir, null);
    System.out.println("before=" + (pl.loaded("Helper") == null));
    Class<?> c = pl.loadClass("Helper");
    System.out.println("loaded=" + c.getName() + " same=" + (pl.loadClass("Helper") == c)
        + " now=" + (pl.loaded("Helper") == c) + " cl=" + (c.getClassLoader() == pl));
    Object o = c.getDeclaredConstructor().newInstance();
    System.out.println("hello=" + c.getMethod("hello").invoke(o));
    Class<?> cf = Class.forName("Helper", true, pl);
    System.out.println("forName=" + cf.getName() + " same=" + (cf == c));
    try {
      pl.loadClass("Nope");
      System.out.println("missing=no");
    } catch (ClassNotFoundException e) {
      System.out.println("missing=" + e.getClass().getSimpleName());
    }
    try {
      Class.forName("Nope", false, pl);
      System.out.println("missing2=no");
    } catch (ClassNotFoundException e) {
      System.out.println("missing2=" + e.getClass().getSimpleName());
    }

    ClassLoader viaBase = new LoggingLoader(dir);
    Class<?> lc = viaBase.loadClass("Helper");
    System.out.println("overrideLoad=" + lc.getName());

    byte[] helperBytes = Files.readAllBytes(Paths.get(dir, "Helper.class"));
    PathLoader pl2 = new PathLoader(dir, null);
    try {
      pl2.def("Wrong", helperBytes);
    } catch (Throwable t) {
      System.out.println("wrong=" + t.getClass().getSimpleName());
    }
    byte[] bad = helperBytes.clone();
    bad[0] = 0;
    try {
      pl2.def("Helper", bad);
    } catch (Throwable t) {
      System.out.println("bad=" + t.getClass().getSimpleName());
    }
    Class<?> c2 = pl2.defPd("Helper", helperBytes);
    System.out.println("defined=" + c2.getName() + " cl=" + (c2.getClassLoader() == pl2));
    try {
      pl2.def("Helper", helperBytes);
    } catch (Throwable t) {
      System.out.println("dup=" + t.getClass().getSimpleName());
    }

    URL ru = pl.getResource("data.txt");
    System.out.println("findRes=" + (ru != null) + " data=" + read(pl.getResourceAsStream("data.txt")));
    ClassLoader gr = new GetResourceLoader(dir);
    System.out.println("getRes=" + (gr.getResource("data.txt") != null)
        + " data=" + read(gr.getResourceAsStream("data.txt")));
    ClassLoader sl = new StreamLoader();
    System.out.println("overrideRes=" + read(sl.getResourceAsStream("x")));

    URL appUrl = Main.class.getResource("/app.properties");
    System.out.println("classRes=" + (appUrl != null)
        + " stream=" + read(Main.class.getResourceAsStream("/app.properties"))
        + " urlStream=" + read(appUrl.openStream()));
    URL sysUrl = ClassLoader.getSystemResource("app.properties");
    Enumeration<URL> sysAll = ClassLoader.getSystemResources("app.properties");
    int sysCount = 0;
    while (sysAll.hasMoreElements()) { sysAll.nextElement(); sysCount++; }
    System.out.println("sysRes=" + (sysUrl != null)
        + " sysStream=" + read(ClassLoader.getSystemResourceAsStream("app.properties"))
        + " urlStream=" + read(sysUrl.openStream())
        + " sysResources=" + sysCount);

    URLClassLoader dirLoader = new URLClassLoader(new URL[]{new File(dir).toURI().toURL()}, null);
    Class<?> dc = dirLoader.loadClass("Helper");
    System.out.println("dirClass=" + dc.getName() + " urls=" + dirLoader.getURLs().length
        + " cl=" + (dc.getClassLoader() == dirLoader));
    System.out.println("dirRes=" + (dirLoader.getResource("data.txt") != null)
        + " data=" + read(dirLoader.getResourceAsStream("data.txt")));
    dirLoader.close();

    URLClassLoader jarLoader = URLClassLoader.newInstance(
        new URL[]{new File(jar).toURI().toURL()}, null);
    Class<?> jc = jarLoader.loadClass("Helper");
    System.out.println("jarClass=" + jc.getName() + " urls=" + jarLoader.getURLs().length
        + " cl=" + (jc.getClassLoader() == jarLoader));
    URL jr = jarLoader.getResource("jar.txt");
    System.out.println("jarRes=" + (jr != null)
        + " data=" + read(jarLoader.getResourceAsStream("jar.txt")));
    Enumeration<URL> all = jarLoader.getResources("jar.txt");
    int count = 0;
    while (all.hasMoreElements()) { all.nextElement(); count++; }
    System.out.println("jarAll=" + count);
    jarLoader.close();

    URLClassLoader parentLoader = new URLClassLoader(
        new URL[]{new File(jar).toURI().toURL()}, pl);
    System.out.println("parentDelegation=" + (parentLoader.loadClass("Helper") == c));
    parentLoader.close();
  }
}`

func TestClassLoaderHierarchy(t *testing.T) {
	need(t, "javac", "java", "jar")
	jc := buildJC(t)
	tmp := t.TempDir()
	helperDir := filepath.Join(tmp, "helper")
	mainDir := filepath.Join(tmp, "main")
	for _, d := range []string{helperDir, mainDir} {
		if err := os.MkdirAll(d, 0o755); err != nil {
			t.Fatal(err)
		}
	}
	helperSrc := filepath.Join(tmp, "Helper.java")
	mainSrc := filepath.Join(tmp, "Main.java")
	if err := os.WriteFile(helperSrc, []byte(classLoaderHelperSrc), 0o644); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(mainSrc, []byte(classLoaderMainSrc), 0o644); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(helperDir, "data.txt"), []byte("data-here\n"), 0o644); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(mainDir, "app.properties"), []byte("app-resource\n"), 0o644); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", helperDir, helperSrc)
	javac(t, "--release", "8", "-cp", helperDir, "-d", mainDir, mainSrc)
	if err := os.WriteFile(filepath.Join(helperDir, "jar.txt"), []byte("jar-data\n"), 0o644); err != nil {
		t.Fatal(err)
	}
	jarPath := filepath.Join(tmp, "helper.jar")
	run(t, helperDir, "jar", "cf", jarPath, "Helper.class", "jar.txt")

	want := run(t, "", "java", "-cp", mainDir+string(os.PathListSeparator)+helperDir, "Main", helperDir, jarPath)
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "mainbin")
	built := run(t, "", jc, "build", "-cp", helperDir, "-main", "Main", "-o", bin, mainDir)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin, helperDir, jarPath)
	if got.code != 0 {
		t.Fatalf("binary failed: exit %d: %s\nstdout:\n%s", got.code, got.err, got.out)
	}
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s--- jc ---\n%s--- stderr ---\n%s",
			want.out, got.out, got.err)
	}
	if !strings.Contains(got.out, "load=Helper") {
		t.Fatalf("custom loadClass override was not dispatched:\n%s", got.out)
	}
}
