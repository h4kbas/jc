// release: 17
import java.lang.annotation.*;
import java.lang.reflect.*;
import java.util.*;

// ReflectionFidelity.java covers core reflection fidelity for arrays, enums,
// annotations, records and sealed types: getEnumConstants, getAnnotationsByType,
// getDeclaredAnnotation, getDeclaredClasses/getClasses, getSigners and
// java.lang.reflect.Array edge cases.
public class ReflectionFidelity {
  enum Color { RED, GREEN, BLUE }
  enum Empty { }
  enum Body {
    A { int code() { return 1; } },
    B { int code() { return 2; } };
    abstract int code();
  }

  @Retention(RetentionPolicy.RUNTIME)
  @Repeatable(Tags.class)
  @interface Tag { String value(); }
  @Retention(RetentionPolicy.RUNTIME)
  @interface Tags { Tag[] value(); }

  @Retention(RetentionPolicy.RUNTIME)
  @Inherited
  @Repeatable(InhTags.class)
  @interface InhTag { String value(); }
  @Retention(RetentionPolicy.RUNTIME)
  @Inherited
  @interface InhTags { InhTag[] value(); }

  @Retention(RetentionPolicy.RUNTIME)
  @interface Mark { String value(); }

  @Retention(RetentionPolicy.RUNTIME)
  @Target({ElementType.TYPE_USE, ElementType.FIELD, ElementType.METHOD, ElementType.PARAMETER})
  @interface Use { String value(); }

  @Retention(RetentionPolicy.RUNTIME)
  @Target({ElementType.RECORD_COMPONENT, ElementType.FIELD, ElementType.METHOD, ElementType.PARAMETER})
  @interface Comp { String value(); }

  @Tag("one") @Tag("two") @Mark("m")
  static class Tagged {
    @Use("field") @Tag("field") int value;
    @Use("ret") @Tag("method") String work(@Use("p") @Tag("param") int n) { return "" + n; }
  }

  @Tag("one") @Tags({@Tag("two"), @Tag("three")})
  static class Mixed {}

  @InhTag("base1") @InhTag("base2")
  static class Base {}
  static class Sub extends Base {}
  @InhTag("own") @Mark("sub")
  static class Over extends Base {}

  @Mark("base") static class MarkBase {}
  static class MarkSub extends MarkBase {}

  static class Outer {
    public static class Pub {}
    protected static class Prot {}
    private static class Priv {}
    static class Pkg {}
    enum NestedEnum { N1, N2 }
  }
  static class OuterSub extends Outer {}

  record Point(@Comp("x") @Use("xType") int x, @Comp("y") List<String> ys) {}
  record EmptyRec() {}
  static class NotRec {}

  sealed interface Shape permits Circle, Square {}
  static final class Circle implements Shape {}
  static final class Square implements Shape {}
  static final class Triangle {}

  static class Dyn { }

  static void sortStrings(String[] a) {
    for (int i = 1; i < a.length; i++) {
      String v = a[i];
      int j = i - 1;
      while (j >= 0 && a[j].compareTo(v) > 0) {
        a[j + 1] = a[j];
        j--;
      }
      a[j + 1] = v;
    }
  }

  static String vals(Annotation[] anns) {
    String[] out = new String[anns.length];
    for (int i = 0; i < anns.length; i++) {
      Annotation a = anns[i];
      String v = "";
      if (a instanceof Tag t) v = ":" + t.value();
      else if (a instanceof InhTag t) v = ":" + t.value();
      else if (a instanceof Mark m) v = ":" + m.value();
      out[i] = a.annotationType().getSimpleName() + v;
    }
    sortStrings(out);
    return String.join(",", out);
  }

  static String names(Class<?>[] cs) {
    if (cs == null) return "null";
    String[] out = new String[cs.length];
    for (int i = 0; i < cs.length; i++) out[i] = cs[i].getName();
    sortStrings(out);
    return String.join(",", out);
  }

  static String types(Type[] ts) {
    if (ts == null) return "null";
    String[] out = new String[ts.length];
    for (int i = 0; i < ts.length; i++) out[i] = ts[i].getTypeName();
    sortStrings(out);
    return String.join(",", out);
  }

  public static void main(String[] args) throws Exception {
    System.out.println("enumSimple=" + Arrays.toString(Color.class.getEnumConstants()));
    System.out.println("enumEmpty=" + Empty.class.getEnumConstants().length
        + " same=" + (Color.class.getEnumConstants() == Color.class.getEnumConstants())
        + " valueOf=" + Enum.valueOf(Color.class, "GREEN"));
    System.out.println("enumBody=" + Arrays.toString(Body.class.getEnumConstants())
        + " constEnum=" + Body.A.getClass().isEnum() + ":"
        + (Body.A.getClass().getEnumConstants() == null));
    System.out.println("enumNon=" + ReflectionFidelity.class.getEnumConstants()
        + ":" + int.class.getEnumConstants() + ":" + Enum.class.getEnumConstants());
    System.out.println("enumBuiltin=" + Arrays.toString(RetentionPolicy.class.getEnumConstants())
        + ":" + Arrays.toString(java.time.DayOfWeek.class.getEnumConstants()));
    System.out.println("enumDecl=" + Color.RED.getDeclaringClass().getName()
        + ":" + Body.A.getDeclaringClass().getName()
        + ":" + (Body.B.getDeclaringClass() == Body.class)
        + ":" + (Body.A.getClass() != Body.class)
        + ":" + java.util.concurrent.TimeUnit.SECONDS.getDeclaringClass().getName()
        + ":" + java.util.Locale.Category.FORMAT.getDeclaringClass().getName());

    System.out.println("tags=" + vals(Tagged.class.getAnnotations())
        + " by=" + vals(Tagged.class.getAnnotationsByType(Tag.class))
        + " decl=" + vals(Tagged.class.getDeclaredAnnotations())
        + " declBy=" + vals(Tagged.class.getDeclaredAnnotationsByType(Tag.class)));
    System.out.println("mixedBy=" + vals(Mixed.class.getAnnotationsByType(Tag.class))
        + " mixedAll=" + vals(Mixed.class.getAnnotations()));
    System.out.println("mixedDeclTag=" + (Mixed.class.getDeclaredAnnotation(Tag.class) == null));
    System.out.println("mixedDeclContainer=" + vals(new Annotation[]{Mixed.class.getDeclaredAnnotation(Tags.class)}));
    System.out.println("inhSub=" + vals(Sub.class.getAnnotationsByType(InhTag.class))
        + " all=" + vals(Sub.class.getAnnotations()));
    System.out.println("inhOver=" + vals(Over.class.getAnnotationsByType(InhTag.class))
        + " decl=" + vals(Over.class.getDeclaredAnnotationsByType(InhTag.class))
        + " mark=" + Over.class.getDeclaredAnnotation(Mark.class).value());
    System.out.println("inherited=" + MarkSub.class.getAnnotation(Mark.class)
        + ":" + MarkSub.class.getDeclaredAnnotation(Mark.class)
        + ":" + MarkBase.class.getDeclaredAnnotation(Mark.class).value());
    Field f = Tagged.class.getDeclaredField("value");
    Method m = Tagged.class.getDeclaredMethod("work", int.class);
    Parameter p = m.getParameters()[0];
    System.out.println("members=" + f.getAnnotation(Tag.class).value() + ":"
        + f.getAnnotationsByType(Tag.class).length + ":" + f.getDeclaredAnnotation(Use.class).value()
        + ":" + m.getAnnotation(Tag.class).value() + ":" + p.getAnnotation(Tag.class).value()
        + ":" + p.getAnnotationsByType(Tag.class).length + ":" + m.getAnnotatedReturnType().getAnnotation(Use.class).value());
    System.out.println("unusedAnnArray=" + Tagged.class.getAnnotationsByType(Comp.class).getClass().getName());

    System.out.println("declared=" + names(Outer.class.getDeclaredClasses()));
    System.out.println("classes=" + names(Outer.class.getClasses()));
    System.out.println("declaredSub=" + names(OuterSub.class.getDeclaredClasses())
        + " classesSub=" + names(OuterSub.class.getClasses()));
    System.out.println("emptyDecl=" + names(int.class.getDeclaredClasses())
        + ":" + names(String[].class.getDeclaredClasses()));

    System.out.println("signers=" + ReflectionFidelity.class.getSigners()
        + ":" + String.class.getSigners() + ":" + int.class.getSigners()
        + ":" + int[].class.getSigners() + ":" + Color.class.getSigners());

    Class<?>[] arrs = {String[].class, int[].class, int[][].class};
    for (Class<?> c : arrs) {
      System.out.println("array=" + c.getName() + ":" + c.getSimpleName() + ":" + c.isArray()
          + ":" + c.getComponentType().getName() + ":" + c.getSuperclass().getName()
          + ":" + c.getGenericSuperclass().getTypeName() + ":"
          + types(c.getGenericInterfaces()) + ":" + (c.getAnnotatedSuperclass() == null)
          + ":" + c.getAnnotatedInterfaces().length);
    }
    System.out.println("prim=" + int.class.getSuperclass() + ":" + int.class.getGenericSuperclass()
        + ":" + int.class.getInterfaces().length + ":" + int.class.getGenericInterfaces().length);

    Object dyn = Array.newInstance(Dyn.class, 2);
    System.out.println("dyn=" + dyn.getClass().getName() + ":" + dyn.getClass().getSimpleName()
        + ":" + dyn.getClass().getComponentType().getName());
    Object multi = Array.newInstance(Dyn.class, 2, 3);
    System.out.println("multi=" + multi.getClass().getName() + ":"
        + multi.getClass().getComponentType().getName() + ":" + ((Object[]) multi)[0].getClass().getName()
        + ":" + ((Object[]) (Object[]) multi)[0].getClass().getComponentType().getName());
    Object intMatrix = Array.newInstance(int[].class, 2);
    System.out.println("intMatrix=" + intMatrix.getClass().getName() + ":"
        + intMatrix.getClass().getComponentType().getName()
        + ":" + Array.newInstance(int.class, 3).getClass().getName());
    int[] ints = (int[]) Array.newInstance(int.class, 2);
    Array.setInt(ints, 1, 9);
    boolean[] bools = {false, true};
    char[] chars = {'a', 'b'};
    byte[] bytes = {1, -2};
    short[] shorts = {3, -4};
    long[] longs = {5L, -6L};
    float[] floats = {1.5f, 2.5f};
    double[] doubles = {3.5, 4.5};
    System.out.println("prims=" + Array.getInt(ints, 1) + ":" + Array.getBoolean(bools, 1)
        + ":" + Array.getChar(chars, 1) + ":" + Array.getByte(bytes, 1)
        + ":" + Array.getShort(shorts, 1) + ":" + Array.getLong(longs, 1)
        + ":" + Array.getFloat(floats, 1) + ":" + Array.getDouble(doubles, 1)
        + ":" + (Array.get(ints, 0) instanceof Integer));
    Array.setBoolean(bools, 0, true);
    Array.setChar(chars, 0, 'z');
    Array.setByte(bytes, 0, (byte) 7);
    Array.setShort(shorts, 0, (short) 8);
    Array.setInt(ints, 0, 10);
    Array.setLong(longs, 0, 11L);
    Array.setFloat(floats, 0, 1.5f);
    Array.setDouble(doubles, 0, 2.5);
    System.out.println("primSet=" + bools[0] + ":" + chars[0] + ":" + bytes[0] + ":"
        + shorts[0] + ":" + ints[0] + ":" + longs[0] + ":" + floats[0] + ":" + doubles[0]);
    System.out.println("assign=" + Object[].class.isAssignableFrom(String[].class)
        + ":" + Object[].class.isAssignableFrom(int[].class)
        + ":" + Object[].class.isAssignableFrom(int[][].class)
        + ":" + Cloneable.class.isAssignableFrom(String[].class)
        + ":" + String[].class.isAssignableFrom(Object[].class));
    try { Array.getInt(new Object[]{1}, 0); } catch (Exception e) {
      System.out.println("badArray=" + e.getClass().getSimpleName());
    }
    try { Array.newInstance(Dyn.class, -1); } catch (Exception e) {
      System.out.println("negArray=" + e.getClass().getSimpleName());
    }
    try { Array.newInstance(void.class, 1); } catch (Exception e) {
      System.out.println("voidArray=" + e.getClass().getSimpleName());
    }
    try { Array.newInstance(void.class, new int[]{1}); } catch (Exception e) {
      System.out.println("voidArrayDims=" + e.getClass().getSimpleName());
    }
    try { Array.newInstance(void.class, 0); } catch (Exception e) {
      System.out.println("voidArrayZero=" + e.getClass().getSimpleName());
    }
    try { Array.set(new int[1], 0, null); } catch (Exception e) {
      System.out.println("setNull=" + e.getClass().getSimpleName() + ":" + e.getMessage());
    }
    try { Array.set(new int[1], 0, Long.valueOf(5)); } catch (Exception e) {
      System.out.println("setMismatch=" + e.getClass().getSimpleName() + ":" + e.getMessage());
    }
    try { Array.set(new String[1], 0, Integer.valueOf(1)); } catch (Exception e) {
      System.out.println("setRefMismatch=" + e.getClass().getSimpleName() + ":" + e.getMessage());
    }
    System.out.println("widenGet=" + Array.getShort(new byte[]{1, -2}, 1)
        + ":" + Array.getInt(new char[]{97, 65535}, 1)
        + ":" + Array.getLong(new byte[]{-2}, 0)
        + ":" + Array.getFloat(new int[]{3}, 0)
        + ":" + Array.getDouble(new float[]{1.5f}, 0));
    long[] wideLong = new long[1];
    Array.setByte(wideLong, 0, (byte) 0xFF);
    short[] wideShort = new short[1];
    Array.setByte(wideShort, 0, (byte) -3);
    double[] wideDouble = new double[1];
    Array.setLong(wideDouble, 0, 5L);
    float[] wideFloat = new float[1];
    Array.setInt(wideFloat, 0, 7);
    double[] wideDouble2 = new double[1];
    Array.setFloat(wideDouble2, 0, 1.5f);
    int[] boxedWide = new int[1];
    Array.set(boxedWide, 0, Byte.valueOf((byte) -3));
    System.out.println("widenSet=" + wideLong[0] + ":" + wideShort[0] + ":"
        + wideDouble[0] + ":" + wideFloat[0] + ":" + wideDouble2[0] + ":" + boxedWide[0]);

    RecordComponent[] rcs = Point.class.getRecordComponents();
    for (RecordComponent rc : rcs) {
      Comp comp = rc.getAnnotation(Comp.class);
      Comp compDecl = rc.getDeclaredAnnotation(Comp.class);
      Use use = rc.getAnnotatedType().getAnnotation(Use.class);
      System.out.println("rc=" + rc.getName() + ":" + rc.getType().getSimpleName()
          + ":" + rc.getGenericSignature() + ":" + rc.getDeclaringRecord().getSimpleName()
          + ":" + rc.getAccessor().getName() + ":" + (comp == null ? "null" : comp.value())
          + ":" + (compDecl == null ? "null" : compDecl.value())
          + ":" + (use == null ? "null" : use.value()));
    }
    System.out.println("rec=" + Point.class.isRecord() + ":" + EmptyRec.class.isRecord()
        + ":" + EmptyRec.class.getRecordComponents().length + ":" + NotRec.class.isRecord()
        + ":" + NotRec.class.getRecordComponents());
    Point pt = new Point(3, Arrays.asList("a"));
    System.out.println("recAccess=" + rcs[0].getAccessor().invoke(pt) + ":" + pt);

    System.out.println("sealed=" + Shape.class.isSealed() + ":" + names(Shape.class.getPermittedSubclasses())
        + ":" + Circle.class.isSealed() + ":" + Circle.class.getPermittedSubclasses()
        + ":" + Triangle.class.isSealed() + ":" + Triangle.class.getPermittedSubclasses());
  }
}
