// ReflectionTypes.java covers parameter/return/field types, primitive Class
// objects (Integer.TYPE), getComponentType and java.lang.reflect.Array.
import java.lang.reflect.Array;
import java.lang.reflect.Constructor;
import java.lang.reflect.Field;
import java.lang.reflect.Method;

public class ReflectionTypes {
  static class Model {
    String name;
    int size;
    Model(String n) { this(n, 0); }
    Model(String n, int s) { name = n; size = s; }
    String describe(int mult, String suffix) { return name + (size * mult) + suffix; }
    static int total(String a, int b) { return a.length() + b; }
  }

  public static void main(String[] a) throws Exception {
    Class<?> c = Model.class;
    System.out.println("name=" + c.getName() + " simple=" + c.getSimpleName()
        + " prim=" + c.isPrimitive() + " array=" + c.isArray());

    Method m = c.getDeclaredMethod("describe", int.class, String.class);
    System.out.println("m=" + m.getName() + " count=" + m.getParameterCount()
        + " ret=" + m.getReturnType().getSimpleName());
    Class<?>[] ps = m.getParameterTypes();
    for (int i = 0; i < ps.length; i++) {
      System.out.println("  p" + i + "=" + ps[i].getName() + " prim=" + ps[i].isPrimitive());
    }
    Object inst = c.getDeclaredConstructor(String.class, int.class).newInstance("bo", 7);
    System.out.println("invoke=" + m.invoke(inst, 3, "!"));

    Constructor<?> ctor = c.getDeclaredConstructor(String.class);
    System.out.println("ctor count=" + ctor.getParameterCount() + " p0="
        + ctor.getParameterTypes()[0].getName());
    Method st = c.getDeclaredMethod("total", String.class, int.class);
    System.out.println("static=" + st.invoke(null, "abc", 4) + " ret=" + st.getReturnType().getName());

    Field f = c.getDeclaredField("size");
    System.out.println("field=" + f.getName() + " type=" + f.getType().getName()
        + " prim=" + f.getType().isPrimitive() + " value=" + f.getInt(inst));

    Object arr = Array.newInstance(int.class, 3);
    Array.set(arr, 0, 11);
    Array.set(arr, 1, 22);
    Array.set(arr, 2, 33);
    System.out.println("array len=" + Array.getLength(arr) + " v=" + Array.get(arr, 0) + ","
        + Array.get(arr, 2) + " comp=" + arr.getClass().getComponentType().getName());
    Object refs = Array.newInstance(String.class, 2);
    Array.set(refs, 1, "hi");
    System.out.println("refs=" + Array.get(refs, 0) + "," + Array.get(refs, 1)
        + " comp=" + refs.getClass().getComponentType().getSimpleName());
    System.out.println("done");
  }
}
