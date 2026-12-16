import java.lang.annotation.*;
import java.lang.reflect.*;
import java.util.*;

// AnnotationAdvanced.java covers repeatable containers, retention filtering,
// arrays/nested annotation values, TYPE_USE annotations and AnnotatedType.
public class AnnotationAdvanced {
  enum Color { RED, GREEN }

  @Retention(RetentionPolicy.RUNTIME) @interface Leaf { String value(); }
  @Retention(RetentionPolicy.RUNTIME) @interface Everything {
    String text() default "d";
    int[] nums() default {1, 2};
    String[] names() default {"x", "y"};
    Class<?>[] types() default {String.class, int.class};
    Color[] colors() default {Color.RED, Color.GREEN};
    Leaf[] leaves() default {@Leaf("a"), @Leaf("b")};
    Leaf one() default @Leaf("one");
  }

  @Retention(RetentionPolicy.RUNTIME)
  @Target({ElementType.TYPE, ElementType.FIELD, ElementType.METHOD, ElementType.PARAMETER})
  @Repeatable(Reps.class)
  @interface Rep { String value(); int n() default 0; }
  @Retention(RetentionPolicy.RUNTIME)
  @Target({ElementType.TYPE, ElementType.FIELD, ElementType.METHOD, ElementType.PARAMETER})
  @interface Reps { Rep[] value(); }

  @Retention(RetentionPolicy.CLASS) @interface ClassOnly {}
  @Retention(RetentionPolicy.SOURCE) @interface SourceOnly {}

  @Retention(RetentionPolicy.RUNTIME) @Target({ElementType.TYPE_USE, ElementType.TYPE_PARAMETER})
  @interface Use { String value(); }

  static class Base<T extends @Use("bound") Number> { T value; }

  interface Iface<U> {}

  @Rep("a") @Rep(value = "b", n = 2) @ClassOnly @SourceOnly
  @Everything(text = "custom", nums = {3, 4, 5}, colors = {Color.GREEN},
      leaves = {@Leaf("x"), @Leaf("y")})
  static class Subject extends @Use("super") Base<@Use("arg") Integer>
      implements @Use("iface") Iface<@Use("ifaceArg") String> {
    @Use("field") List<@Use("listArg") String @Use("array") []> field;
    Map<@Use("key") String, ? super @Use("lower") Number> lower;
    List<?> any;
    List<String>[] genericArray;

    String @Use("return") [] method(@Use("p0") int x, @Use("p1") String y)
        throws @Use("throws") Exception { return null; }
  }

  @Retention(RetentionPolicy.CLASS) @Target(ElementType.TYPE_USE) @interface Hidden {}
  static class HiddenUse { @Hidden String value; }

  public static void main(String[] args) throws Exception {
    Class<?> subj = Subject.class;
    System.out.println("decl=" + subj.getDeclaredAnnotations().length
        + " direct=" + (subj.getAnnotation(Rep.class) == null)
        + " container=" + subj.getAnnotation(Reps.class).value().length);
    Rep[] reps = subj.getAnnotationsByType(Rep.class);
    System.out.println("reps=" + reps.length + " " + reps[0].value() + ":" + reps[0].n()
        + " " + reps[1].value() + ":" + reps[1].n()
        + " present=" + subj.isAnnotationPresent(Rep.class));

    Everything e = subj.getAnnotation(Everything.class);
    System.out.println("everything=" + e.text() + " " + Arrays.toString(e.nums())
        + " " + Arrays.toString(e.names()) + " " + e.types()[0].getSimpleName()
        + "," + e.types()[1].getSimpleName() + " " + e.colors()[0]
        + " leaves=" + e.leaves().length + ":" + e.leaves()[0].value() + "," + e.leaves()[1].value()
        + " one=" + e.one().value());

    Retention rmeta = Rep.class.getAnnotation(Retention.class);
    System.out.println("meta=" + rmeta.value() + " same=" + (rmeta.value() == RetentionPolicy.RUNTIME)
        + " target=" + (Rep.class.getAnnotation(Target.class).value()[0] == ElementType.TYPE)
        + " repeat=" + Rep.class.getAnnotation(Repeatable.class).value().getSimpleName());

    AnnotatedType sup = subj.getAnnotatedSuperclass();
    AnnotatedParameterizedType supArgs = (AnnotatedParameterizedType) sup;
    System.out.println("super=" + sup.getAnnotation(Use.class).value() + " " + sup.getType()
        + " arg=" + supArgs.getAnnotatedActualTypeArguments()[0].getAnnotation(Use.class).value());
    AnnotatedType iface = subj.getAnnotatedInterfaces()[0];
    AnnotatedParameterizedType ifaceArgs = (AnnotatedParameterizedType) iface;
    System.out.println("iface=" + iface.getAnnotation(Use.class).value() + " " + iface.getType()
        + " arg=" + ifaceArgs.getAnnotatedActualTypeArguments()[0].getAnnotation(Use.class).value());

    AnnotatedType field = Subject.class.getDeclaredField("field").getAnnotatedType();
    AnnotatedParameterizedType fp = (AnnotatedParameterizedType) field;
    AnnotatedArrayType fa = (AnnotatedArrayType) fp.getAnnotatedActualTypeArguments()[0];
    System.out.println("field=" + field.getAnnotation(Use.class).value() + " " + field.getType()
        + " raw=" + ((ParameterizedType) field.getType()).getRawType().getTypeName()
        + " farg=" + fa.getAnnotation(Use.class).value()
        + " fcomp=" + fa.getAnnotatedGenericComponentType().getAnnotation(Use.class).value());

    AnnotatedParameterizedType lp = (AnnotatedParameterizedType)
        Subject.class.getDeclaredField("lower").getAnnotatedType();
    AnnotatedWildcardType lw = (AnnotatedWildcardType) lp.getAnnotatedActualTypeArguments()[1];
    System.out.println("lower=" + lw.getAnnotatedLowerBounds()[0].getAnnotation(Use.class).value()
        + " upper=" + lw.getAnnotatedUpperBounds()[0].getType() + " type=" + lw.getType());
    AnnotatedWildcardType any = (AnnotatedWildcardType) ((AnnotatedParameterizedType)
        Subject.class.getDeclaredField("any").getAnnotatedType()).getAnnotatedActualTypeArguments()[0];
    System.out.println("any=" + any.getAnnotatedUpperBounds().length + " "
        + any.getAnnotatedUpperBounds()[0].getType() + " " + any.getAnnotatedLowerBounds().length);

    AnnotatedArrayType ga = (AnnotatedArrayType)
        Subject.class.getDeclaredField("genericArray").getAnnotatedType();
    System.out.println("genericArray=" + (ga.getType() instanceof GenericArrayType) + " "
        + ((GenericArrayType) ga.getType()).getGenericComponentType());

    Method m = Subject.class.getDeclaredMethod("method", int.class, String.class);
    AnnotatedArrayType ret = (AnnotatedArrayType) m.getAnnotatedReturnType();
    System.out.println("ret=" + ret.getAnnotation(Use.class).value()
        + " comp=" + ret.getAnnotatedGenericComponentType().getAnnotation(Use.class)
        + " params=" + m.getAnnotatedParameterTypes()[0].getAnnotation(Use.class).value()
        + "," + m.getAnnotatedParameterTypes()[1].getAnnotation(Use.class).value()
        + " throws=" + m.getAnnotatedExceptionTypes()[0].getAnnotation(Use.class).value());
    AnnotatedElement element = m;
    System.out.println("element=" + element.getAnnotation(Use.class)
        + " recv=" + (m.getAnnotatedReceiverType().getAnnotation(Use.class) == null));

    AnnotatedTypeVariable boundVar = (AnnotatedTypeVariable)
        Base.class.getDeclaredField("value").getAnnotatedType();
    System.out.println("var=" + ((TypeVariable<?>) boundVar.getType()).getName()
        + " bound=" + boundVar.getAnnotatedBounds()[0].getType()
        + " boundAnno=" + boundVar.getAnnotatedBounds()[0].getAnnotation(Use.class).value());

    System.out.println("hidden=" + HiddenUse.class.getDeclaredField("value")
        .getAnnotatedType().getAnnotations().length);
  }
}
