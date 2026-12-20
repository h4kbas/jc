package e2e

import (
	"path/filepath"
	"testing"
)

const proxyLoaderIfaceSrc = `public interface LoaderIface {
  String hi(String name);
}`

const proxyLoaderMainSrc = `import java.io.*;
import java.lang.reflect.*;
import java.nio.file.*;

public class Main {
  static class PathLoader extends ClassLoader {
    final String dir;
    PathLoader(String d, ClassLoader p) { super(p); dir = d; }
    protected Class<?> findClass(String n) throws ClassNotFoundException {
      try {
        byte[] b = Files.readAllBytes(Paths.get(dir, n.replace('.', '/') + ".class"));
        return defineClass(n, b, 0, b.length);
      } catch (IOException e) { throw new ClassNotFoundException(n); }
    }
  }
  public static void main(String[] a) throws Exception {
    String dir = a[0];
    PathLoader l1 = new PathLoader(dir, null);
    PathLoader l2 = new PathLoader(dir, null);
    PathLoader child = new PathLoader(dir, l1);
    Class<?> i1 = l1.loadClass("LoaderIface");
    Class<?> i2 = l2.loadClass("LoaderIface");
    InvocationHandler h = new InvocationHandler() {
      public Object invoke(Object proxy, Method m, Object[] args) {
        System.out.println("handler=" + m.getName() + "," + m.getDeclaringClass().getName()
          + "," + (m.getDeclaringClass() == i1 ? "i1" : (m.getDeclaringClass() == i2 ? "i2" : "other")));
        return "hi:" + args[0];
      }
    };
    Class<?> p1 = Proxy.getProxyClass(l1, i1);
    Class<?> p1b = Proxy.getProxyClass(l1, new Class<?>[]{i1});
    Class<?> p2 = Proxy.getProxyClass(l2, i2);
    Class<?> pchild = Proxy.getProxyClass(child, i1);
    System.out.println("same=" + (p1 == p1b) + "," + (p1 != p2) + "," + (p1 != pchild));
    System.out.println("loaders=" + (p1.getClassLoader() == l1) + ","
        + (p2.getClassLoader() == l2) + "," + (pchild.getClassLoader() == child));
    System.out.println("ifaces=" + (p1.getInterfaces()[0] == i1) + "," + (p2.getInterfaces()[0] == i2));
    System.out.println("proxy=" + Proxy.isProxyClass(p1) + "," + Proxy.isProxyClass(p2));
    Object o1 = Proxy.newProxyInstance(l1, new Class<?>[]{i1}, h);
    Object o2 = Proxy.newProxyInstance(l2, new Class<?>[]{i2}, h);
    System.out.println("inst=" + i1.isInstance(o1) + "," + i1.isInstance(o2)
        + "," + (o1.getClass() == p1));
    Method m1 = i1.getMethod("hi", String.class);
    System.out.println("invoke=" + m1.invoke(o1, "x"));
    Method pm = p1.getMethod("hi", String.class);
    System.out.println("proxyInvoke=" + pm.invoke(o1, "y") + "," + (pm.getDeclaringClass() == p1));
    try {
      Proxy.getProxyClass(ClassLoader.getSystemClassLoader(), i1);
      System.out.println("wrongLoader=none");
    } catch (Throwable t) {
      System.out.println("wrongLoader=" + t.getClass().getSimpleName());
    }
  }
}`

func TestProxyPerLoaderClasses(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	ifaceDir := filepath.Join(tmp, "ifaces")
	writeFileT(t, filepath.Join(tmp, "LoaderIface.java"), proxyLoaderIfaceSrc)
	javac(t, "--release", "17", "-d", ifaceDir, filepath.Join(tmp, "LoaderIface.java"))
	got := buildAndCompare(t, jc, nil, ifaceDir, "Main", tmp, proxyLoaderMainSrc,
		[]string{ifaceDir}, []string{ifaceDir}, "17")
	if got == "" {
		t.Fatal("expected output")
	}
}
