import java.lang.reflect.Constructor;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.lang.reflect.Modifier;

// ReflectionBasics.java covers the W5 reflection subset: Class.forName,
// declared method/field/constructor lookup, invoke/newInstance, field get/set,
// static-member class initialisation and Modifier bit tests.
public class ReflectionBasics {
  static class Target {
    private int value;
    private static String label = "init";

    Target() { this.value = 0; }
    Target(int v) { this.value = v; }
    private int hidden(int x) { return value + x + secret(); }
    private int secret() { return 7; }
    static String describe(String s) { return "D:" + s; }
    void bump() { value++; }
  }

  public static void main(String[] args) throws Exception {
    Class<?> c = Class.forName("ReflectionBasics$Target");
    System.out.println("name=" + c.getName() + " simple=" + c.getSimpleName());

    Constructor<?> ctor = c.getDeclaredConstructor(int.class);
    ctor.setAccessible(true);
    Object t = ctor.newInstance(5);
    System.out.println("ctor=" + t.getClass().getSimpleName());

    Method hidden = c.getDeclaredMethod("hidden", int.class);
    hidden.setAccessible(true);
    System.out.println("invoke=" + hidden.invoke(t, 10));
    System.out.println("modifiers=" + Modifier.isPrivate(hidden.getModifiers())
        + "," + Modifier.isStatic(hidden.getModifiers()) + " name=" + hidden.getName());

    Method describe = c.getDeclaredMethod("describe", String.class);
    describe.setAccessible(true);
    System.out.println("static=" + describe.invoke(null, "x"));

    Field value = c.getDeclaredField("value");
    value.setAccessible(true);
    System.out.println("field=" + value.getName() + " get=" + value.get(t) + " int=" + value.getInt(t));
    value.set(t, 42);
    System.out.println("afterSet=" + value.getInt(t));
    value.setInt(t, 9);
    System.out.println("afterSetInt=" + value.getInt(t));

    Field label = c.getDeclaredField("label");
    label.setAccessible(true);
    System.out.println("label=" + label.get(null) + " static=" + Modifier.isStatic(label.getModifiers()));
    label.set(null, "changed");
    System.out.println("label2=" + label.get(null));

    Object fresh = c.newInstance();
    Method bump = c.getDeclaredMethod("bump");
    bump.setAccessible(true);
    bump.invoke(fresh);
    System.out.println("bump=" + value.getInt(fresh));

    Method[] methods = c.getDeclaredMethods();
    int declared = 0;
    for (int i = 0; i < methods.length; i++) declared++;
    System.out.println("declaredMethods=" + declared);
    Field[] fields = c.getDeclaredFields();
    System.out.println("declaredFields=" + fields.length);
  }
}
