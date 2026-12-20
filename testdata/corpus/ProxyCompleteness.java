// release: 17
import java.lang.annotation.*;
import java.lang.reflect.*;
import java.util.*;

// ProxyCompleteness.java covers JDK Proxy semantics: duplicate-method
// precedence and annotation forwarding, default method dispatch through
// InvocationHandler.invokeDefault, Object method handling, getProxyClass
// caching/order, proxy class metadata and constructor reflection.
public class ProxyCompleteness {
  @Retention(RetentionPolicy.RUNTIME)
  @interface Tag { String value(); }

  interface Base {
    @Tag("base") String alpha();
    String common();
    default String d() { return "Base.d"; }
    default int add(int a, int b) { return a + b; }
  }

  interface Derived extends Base {
    @Tag("derived") String alpha();
    @Tag("dcommon") String common();
    default String d() { return "Derived.d:" + Base.super.d(); }
  }

  interface Extra {
    String common();
    @Tag("middle") String middle(int x);
    default long big(long x, String s, boolean flag) {
      return x + (flag ? s.length() : 0);
    }
    default void append(StringBuilder sb, String s) { sb.append(s); }
  }

  interface Marker {}

  interface HashOverride {
    int hashCode();
    String toString();
    boolean equals(Object other);
  }

  interface AbstractOnly {
    String only(int x);
  }

  interface PlainThrow {
    String plain();
  }

  interface DeclThrow {
    String io() throws java.io.IOException;
    String undeclared();
    String runtime();
    String error();
  }

  interface CovG {
    CharSequence c();
  }

  interface CovH {
    String c();
  }

  interface CovSub extends CovG {
    String c();
  }

  public static void main(String[] args) throws Throwable {
    ClassLoader loader = ProxyCompleteness.class.getClassLoader();
    InvocationHandler handler = new InvocationHandler() {
      public Object invoke(Object proxy, Method method, Object[] a) throws Throwable {
        Tag tag = method.getAnnotation(Tag.class);
        System.out.println("call=" + method.getName()
            + " decl=" + method.getDeclaringClass().getSimpleName()
            + " tag=" + (tag == null ? "none" : tag.value())
            + " default=" + method.isDefault()
            + " args=" + (a == null ? "null" : a.length));
        String name = method.getName();
        if (name.equals("alpha") || name.equals("common") || name.equals("middle"))
          return name + ":" + (a == null ? "" : Arrays.toString(a));
        if (name.equals("d") || name.equals("add") || name.equals("big") || name.equals("append"))
          return InvocationHandler.invokeDefault(proxy, method, a);
        if (name.equals("hashCode")) return 77;
        if (name.equals("equals")) return proxy == a[0];
        if (name.equals("toString")) return "proxy-string";
        return null;
      }
    };

    Class<?> pc = Proxy.getProxyClass(loader, Derived.class, Extra.class, Marker.class);
    Class<?> pcSame = Proxy.getProxyClass(loader, new Class<?>[]{Derived.class, Extra.class, Marker.class});
    Class<?> pcOrder = Proxy.getProxyClass(loader, Extra.class, Derived.class, Marker.class);
    System.out.println("cache=" + (pc == pcSame) + "," + (pc != pcOrder)
        + " order=" + Arrays.toString(pcOrder.getInterfaces()));
    System.out.println("meta=" + Proxy.isProxyClass(pc) + "," + Proxy.isProxyClass(ProxyCompleteness.class)
        + " super=" + (pc.getSuperclass() == Proxy.class)
        + " final=" + Modifier.isFinal(pc.getModifiers())
        + " ifaces=" + Arrays.toString(pc.getInterfaces()));

    Object p = Proxy.newProxyInstance(loader,
        new Class<?>[]{Derived.class, Extra.class, Marker.class}, handler);
    System.out.println("inst=" + (p.getClass() == pc) + " handler=" + (Proxy.getInvocationHandler(p) == handler)
        + " marker=" + (p instanceof Marker));
    Base asBase = (Base) p;
    Derived asDerived = (Derived) p;
    Extra asExtra = (Extra) p;
    System.out.println("dup=" + asBase.alpha() + "|" + asDerived.alpha()
        + "|" + asBase.common() + "|" + asExtra.common());
    System.out.println("defaults=" + asBase.d() + "|" + asBase.add(20, 22));
    System.out.println("extra=" + asExtra.middle(9) + "|" + asExtra.big(5L, "abc", true));
    StringBuilder sb = new StringBuilder();
    asExtra.append(sb, "ok");
    System.out.println("void=" + sb);
    System.out.println("object=" + p.hashCode() + "," + p.equals(p) + "," + p.toString()
        + "," + String.valueOf(p));

    // Duplicate method with different default interface annotations.
    Class<?> hashClass = Proxy.getProxyClass(loader, HashOverride.class);
    Object hashProxy = hashClass.getConstructor(InvocationHandler.class).newInstance(handler);
    System.out.println("hashObject=" + hashProxy.hashCode() + "," + hashProxy.toString()
        + "," + hashProxy.equals(hashProxy));
    Method hashCodeMethod = hashClass.getDeclaredMethod("hashCode");
    Method toStringMethod = hashClass.getDeclaredMethod("toString");
    Method equalsMethod = hashClass.getDeclaredMethod("equals", Object.class);
    System.out.println("declared=" + (hashCodeMethod.getDeclaringClass() == hashClass)
        + "," + (toStringMethod.getDeclaringClass() == hashClass)
        + "," + (equalsMethod.getDeclaringClass() == hashClass)
        + " mods=" + Modifier.isPublic(hashCodeMethod.getModifiers())
        + "," + Modifier.isFinal(hashCodeMethod.getModifiers()));

    // Invoke interface and proxy methods reflectively.
    Method alpha = Derived.class.getMethod("alpha");
    System.out.println("reflectIface=" + alpha.invoke(p) + " ann="
        + alpha.getAnnotation(Tag.class).value() + " default=" + alpha.isDefault());
    Method middle = pc.getMethod("middle", int.class);
    System.out.println("reflectProxy=" + middle.invoke(p, 3)
        + " decl=" + (middle.getDeclaringClass() == pc)
        + " mods=" + Modifier.isPublic(middle.getModifiers())
        + "," + Modifier.isFinal(middle.getModifiers()));

    // Public declared methods are Object methods plus interface methods.
    int publicDeclared = 0;
    for (Method m : pc.getDeclaredMethods()) {
      if (Modifier.isPublic(m.getModifiers())) publicDeclared++;
    }
    System.out.println("publicDeclared=" + publicDeclared);

    // Undeclared checked exceptions are wrapped; declared, unchecked and
    // error throwables pass through unchanged.
    InvocationHandler throwHandler = new InvocationHandler() {
      public Object invoke(Object proxy, Method method, Object[] a) throws Throwable {
        if (method.getName().equals("io")) {
          Class<?>[] ex = method.getExceptionTypes();
          System.out.println("ioThrows=" + ex.length + ":" + ex[0].getSimpleName());
        }
        if (method.getName().equals("runtime")) throw new IllegalStateException("rt");
        if (method.getName().equals("error")) throw new AssertionError("err");
        throw new java.io.IOException("boom");
      }
    };
    Object plainThrow = Proxy.newProxyInstance(loader,
        new Class<?>[]{PlainThrow.class}, throwHandler);
    try {
      ((PlainThrow) plainThrow).plain();
      System.out.println("plainThrow=none");
    } catch (Throwable t) {
      System.out.println("plainThrow=" + t.getClass().getName() + ":" + t.getMessage()
          + ":" + (t.getCause() == null ? "null" : t.getCause().getClass().getName())
          + ":" + (t.getCause() == null ? "null" : t.getCause().getMessage()));
    }
    Method ioDecl = DeclThrow.class.getMethod("io");
    Method undeclaredDecl = DeclThrow.class.getMethod("undeclared");
    System.out.println("declaredThrows=" + ioDecl.getExceptionTypes().length + ":"
        + ioDecl.getExceptionTypes()[0].getSimpleName() + ":"
        + undeclaredDecl.getExceptionTypes().length);
    Object declThrow = Proxy.newProxyInstance(loader,
        new Class<?>[]{DeclThrow.class}, throwHandler);
    try {
      ((DeclThrow) declThrow).io();
      System.out.println("declThrow=none");
    } catch (Throwable t) {
      System.out.println("declThrow=" + t.getClass().getName() + ":" + t.getMessage());
    }
    try {
      ((DeclThrow) declThrow).undeclared();
      System.out.println("undeclaredThrow=none");
    } catch (Throwable t) {
      System.out.println("undeclaredThrow=" + t.getClass().getName()
          + ":" + (t.getCause() == null ? "null" : t.getCause().getClass().getName()));
    }
    try {
      ((DeclThrow) declThrow).runtime();
      System.out.println("runtimeThrow=none");
    } catch (Throwable t) {
      System.out.println("runtimeThrow=" + t.getClass().getName() + ":" + t.getMessage());
    }
    try {
      ((DeclThrow) declThrow).error();
      System.out.println("errorThrow=none");
    } catch (Throwable t) {
      System.out.println("errorThrow=" + t.getClass().getName() + ":" + t.getMessage());
    }

    // Covariant interface methods forward the most specific Method metadata.
    InvocationHandler covHandler = new InvocationHandler() {
      public Object invoke(Object proxy, Method method, Object[] a) {
        System.out.println("covCall=" + method.getName() + ":"
            + method.getDeclaringClass().getSimpleName() + ":"
            + method.getReturnType().getSimpleName());
        return method.getReturnType() == String.class ? "cov-string" : "cov-chars";
      }
    };
    Object covProxy = Proxy.newProxyInstance(loader,
        new Class<?>[]{CovG.class, CovH.class}, covHandler);
    System.out.println("covH=" + ((CovH) covProxy).c() + " covG=" + ((CovG) covProxy).c());
    Object covSub = Proxy.newProxyInstance(loader,
        new Class<?>[]{CovSub.class}, covHandler);
    System.out.println("covSubG=" + ((CovG) covSub).c() + " covSub=" + ((CovSub) covSub).c());

    // Error cases.
    try {
      Proxy.getProxyClass(loader, (Class<?>) null);
      System.out.println("nullIface=none");
    } catch (Throwable t) {
      System.out.println("nullIface=" + t.getClass().getSimpleName());
    }
    try {
      Proxy.getProxyClass(loader, Derived.class, Derived.class);
      System.out.println("dupIface=none");
    } catch (Throwable t) {
      System.out.println("dupIface=" + t.getClass().getSimpleName());
    }
    try {
      Proxy.getProxyClass(loader, String.class);
      System.out.println("nonIface=none");
    } catch (Throwable t) {
      System.out.println("nonIface=" + t.getClass().getSimpleName());
    }
    try {
      Proxy.newProxyInstance(loader, new Class<?>[]{AbstractOnly.class}, null);
      System.out.println("nullHandler=none");
    } catch (Throwable t) {
      System.out.println("nullHandler=" + t.getClass().getSimpleName());
    }
    try {
      Proxy.getInvocationHandler(new Object());
      System.out.println("notProxy=none");
    } catch (Throwable t) {
      System.out.println("notProxy=" + t.getClass().getSimpleName());
    }
  }
}
