// release: 17
import java.lang.reflect.Constructor;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.lang.reflect.Modifier;

// Nestmates.java covers Java 11+ nestmate access, inner/enclosing metadata,
// nest host/member reflection, and synthetic/bridge member flags.
public class Nestmates {
  private int secret = 40;
  private static String tag = "host";
  private Nestmates() {}
  private Nestmates(int v) { secret = v; }
  private int hidden(int x) { return secret + x; }

  static class Member {
    private int msecret = 2;
    int readOuter(Nestmates o) { return o.secret + o.hidden(1); }
  }

  class Inner {
    private int isecret = 5;
    int bump() { secret++; return hidden(2); }
    int reflectOuter(Nestmates o) throws Exception {
      Method m = Nestmates.class.getDeclaredMethod("hidden", int.class);
      return (Integer) m.invoke(o, 3);
    }
  }

  interface Box<T> {
    T value();
    default String extra() { return "default"; }
    private int priv() { return 3; }
  }

  static class StringBox implements Box<String> {
    public String value() { return "box"; }
  }

  static class Vars {
    int count(int... xs) { return xs.length; }
  }

  static class LocalMaker {
    Object[] make() {
      final class Local { int read(Nestmates o) { return o.secret; } }
      Runnable anon = new Runnable() { public void run() {} };
      return new Object[]{new Local(), anon};
    }
  }

  static class CtorHolder {
    Object anon;
    CtorHolder() {
      anon = new Object() {};
    }
  }

  private static class PrivateCtor {
    private PrivateCtor() {}
  }

  public static class CtorVisibility {
    public CtorVisibility() {}
    protected CtorVisibility(int v) {}
    private CtorVisibility(String s) {}
  }

  static class ArrayModel {
    String[] values;
  }

  public static void main(String[] args) throws Exception {
    Nestmates host = new Nestmates();
    Member member = new Member();
    Inner inner = host.new Inner();
    System.out.println("direct=" + member.readOuter(host) + "," + inner.bump() + "," + host.secret);

    Method hidden = Nestmates.class.getDeclaredMethod("hidden", int.class);
    System.out.println("nestInvoke=" + hidden.invoke(host, 2));
    System.out.println("innerReflect=" + inner.reflectOuter(host));
    System.out.println("outsiderMethod=" + Outsider.probeMethod(Nestmates.class, host));
    Field secretField = Nestmates.class.getDeclaredField("secret");
    System.out.println("nestField=" + secretField.getInt(host));
    System.out.println("outsiderField=" + Outsider.probeField(Nestmates.class, host));
    System.out.println("outsiderCtor=" + Outsider.probeCtor(Nestmates.class));
    System.out.println("outsiderAccessible=" + Outsider.probeSetAccessible(Nestmates.class, host));

    Method hidden2 = Nestmates.class.getDeclaredMethod("hidden", int.class);
    hidden2.setAccessible(true);
    System.out.println("set=" + hidden2.isAccessible() + " try=" + hidden2.trySetAccessible());
    hidden2.setAccessible(false);
    System.out.println("reset=" + hidden2.isAccessible());

    System.out.println("nestHost=" + Nestmates.class.getNestHost().getName());
    Class<?>[] nestMembers = Nestmates.class.getNestMembers();
    StringBuilder members = new StringBuilder();
    for (Class<?> c : nestMembers) {
      if (members.length() > 0) members.append(",");
      members.append(c.getSimpleName());
    }
    System.out.println("nestMembers=" + nestMembers.length + ":" + members);
    System.out.println("isNestmate=" + Nestmates.class.isNestmateOf(Member.class)
        + "," + Nestmates.class.isNestmateOf(Outsider.class)
        + "," + Nestmates.class.isNestmateOf(Outsider.class));
    System.out.println("innerNestHost=" + Member.class.getNestHost().getName()
        + " innerMembers=" + Member.class.getNestMembers().length);

    Class<?>[] declared = Nestmates.class.getDeclaredClasses();
    StringBuilder names = new StringBuilder();
    for (Class<?> c : declared) {
      if (names.length() > 0) names.append(",");
      names.append(c.getSimpleName());
    }
    System.out.println("declared=" + declared.length + ":" + names);

    System.out.println("member=" + Member.class.getEnclosingClass().getSimpleName()
        + "," + Member.class.getDeclaringClass().getSimpleName()
        + "," + Member.class.isMemberClass() + "," + Member.class.isLocalClass()
        + "," + Member.class.isAnonymousClass() + "," + Member.class.getSimpleName());
    System.out.println("inner=" + Inner.class.getEnclosingClass().getSimpleName()
        + "," + Inner.class.isMemberClass() + "," + Inner.class.getSimpleName());

    Object[] made = new LocalMaker().make();
    Class<?> localCls = made[0].getClass();
    Class<?> anonCls = made[1].getClass();
    System.out.println("localEnclosing=" + localCls.getEnclosingClass().getSimpleName()
        + "," + localCls.getEnclosingMethod().getName() + "," + localCls.isLocalClass()
        + "," + localCls.isMemberClass() + "," + localCls.isAnonymousClass()
        + "," + localCls.getSimpleName());
    System.out.println("anonEnclosing=" + anonCls.getEnclosingClass().getSimpleName()
        + "," + anonCls.getEnclosingMethod().getName() + "," + anonCls.isLocalClass()
        + "," + anonCls.isAnonymousClass() + ",'" + anonCls.getSimpleName() + "'");
    Object ctorAnon = new CtorHolder().anon;
    System.out.println("ctorEnclosing=" + ctorAnon.getClass().getEnclosingClass().getSimpleName()
        + "," + ctorAnon.getClass().getEnclosingConstructor().getName()
        + "," + ctorAnon.getClass().getEnclosingMethod()
        + "," + ctorAnon.getClass().isAnonymousClass());

    System.out.println("mods=" + Modifier.isPublic(Nestmates.class.getModifiers())
        + "," + Modifier.isPrivate(PrivateCtor.class.getModifiers())
        + "," + Modifier.isStatic(Member.class.getModifiers())
        + "," + Nestmates.class.isSynthetic() + "," + PrivateCtor.class.isSynthetic());
    System.out.println("types=" + Nestmates.class.isInterface() + "," + Box.class.isInterface()
        + "," + Nestmates.class.isEnum() + "," + Box.class.isAnnotation());

    int bridges = 0;
    int synthetics = 0;
    int defaultMethods = 0;
    int varargs = 0;
    for (Method m : StringBox.class.getDeclaredMethods()) {
      if (m.isBridge()) bridges++;
      if (m.isSynthetic()) synthetics++;
    }
    for (Method m : Box.class.getDeclaredMethods()) {
      if (m.isDefault()) defaultMethods++;
    }
    Method vars = Vars.class.getDeclaredMethod("count", int[].class);
    if (vars.isVarArgs()) varargs++;
    System.out.println("methodFlags=bridge:" + bridges + ",synthetic:" + synthetics
        + ",default:" + defaultMethods + ",varargs:" + varargs);

    Constructor<?> ctor = PrivateCtor.class.getDeclaredConstructor();
    Constructor<?>[] ctors = PrivateCtor.class.getDeclaredConstructors();
    System.out.println("ctorFlags=" + ctor.isSynthetic() + "," + ctors.length);
    int synthFields = 0;
    for (Field f : Inner.class.getDeclaredFields()) {
      if (f.isSynthetic()) synthFields++;
    }
    System.out.println("fieldFlags=" + Inner.class.getDeclaredFields().length + "," + synthFields);
    System.out.println("arrays=" + ArrayModel.class.getDeclaredField("values").getType().getSimpleName()
        + "," + String[].class.getSimpleName() + "," + (String[].class.getModifiers() == int.class.getModifiers()));
    System.out.println("arrayMods=" + String[].class.getModifiers() + "," + PrivateCtor[].class.getModifiers()
        + "," + Member[].class.getModifiers() + "," + PrivateCtor[][].class.getModifiers());

    Constructor<?>[] publicCtors = CtorVisibility.class.getConstructors();
    Constructor<?>[] declaredCtors = CtorVisibility.class.getDeclaredConstructors();
    System.out.println("ctorLists=" + publicCtors.length + "," + declaredCtors.length);

    Method boxPriv = Box.class.getDeclaredMethod("priv");
    boolean hasAbstract = false;
    for (Method m : Box.class.getDeclaredMethods()) {
      if (m.getName().equals("value") && !m.isDefault() && Modifier.isAbstract(m.getModifiers())) {
        hasAbstract = true;
      }
    }
    System.out.println("interfaceMethods=" + Box.class.getDeclaredMethods().length
        + ",abstract:" + hasAbstract + ",privDefault:" + boxPriv.isDefault());
  }
}

class Outsider {
  private static Method hidden(Class<?> cls) throws Exception {
    return cls.getDeclaredMethod("hidden", int.class);
  }
  static String probeMethod(Class<?> cls, Object target) {
    try {
      return "v=" + hidden(cls).invoke(target, 4);
    } catch (IllegalAccessException e) {
      return "denied";
    } catch (Exception e) {
      return "other:" + e.getClass().getSimpleName();
    }
  }
  static String probeField(Class<?> cls, Object target) {
    try {
      Field f = cls.getDeclaredField("secret");
      return "v=" + f.getInt(target);
    } catch (IllegalAccessException e) {
      return "denied";
    } catch (Exception e) {
      return "other:" + e.getClass().getSimpleName();
    }
  }
  static String probeCtor(Class<?> cls) {
    try {
      Constructor<?> c = cls.getDeclaredConstructor();
      return "v=" + c.newInstance().getClass().getSimpleName();
    } catch (IllegalAccessException e) {
      return "denied";
    } catch (Exception e) {
      return "other:" + e.getClass().getSimpleName();
    }
  }
  static String probeSetAccessible(Class<?> cls, Object target) {
    try {
      Method m = hidden(cls);
      m.setAccessible(true);
      int v = (Integer) m.invoke(target, 4);
      m.setAccessible(false);
      boolean denied = false;
      try {
        m.invoke(target, 4);
      } catch (IllegalAccessException e) {
        denied = true;
      }
      return "v=" + v + ",resetDenied=" + denied;
    } catch (Exception e) {
      return "other:" + e.getClass().getSimpleName();
    }
  }
}
