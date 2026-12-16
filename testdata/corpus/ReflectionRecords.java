// release: 17
import java.lang.annotation.*;
import java.lang.reflect.*;
import java.util.*;

// ReflectionRecords.java covers Java 16+ record metadata, record-component
// annotations and annotated types, parameter reflection (names/flags/types),
// TypeVariable declarations/bounds and AccessibleObject array toggling.
public class ReflectionRecords {
  @Retention(RetentionPolicy.RUNTIME)
  @Target({ElementType.RECORD_COMPONENT, ElementType.FIELD, ElementType.METHOD, ElementType.PARAMETER})
  @interface Tag { String value(); }

  @Retention(RetentionPolicy.RUNTIME)
  @Target({ElementType.TYPE_USE, ElementType.TYPE_PARAMETER})
  @interface Use { String value(); }

  record Point(@Tag("x") @Use("xType") int x,
               @Tag("y") String y,
               List<@Use("listArg") String> xs) {}

  record Empty() {}

  @Retention(RetentionPolicy.RUNTIME) @Target(ElementType.RECORD_COMPONENT)
  @interface OnlyComponent { String value(); }

  @Retention(RetentionPolicy.RUNTIME) @Target(ElementType.FIELD)
  @interface OnlyField { String value(); }

  record Split(@OnlyComponent("c") @OnlyField("f") int value) {}

  interface Box<Q extends @Use("qb") Number> { Q get(); }

  static class Params<T> {
    private Params(int a, String... rest) {}
    <M extends @Use("bound") Number> M id(final M value) { return value; }
    private int hidden() { return 7; }
  }

  class Inner { Inner(int x) {} }

  enum Mode { A(1); Mode(int code) {} }

  public static void main(String[] args) throws Exception {
    System.out.println("isRecord=" + Point.class.isRecord() + "," + Empty.class.isRecord()
        + "," + Params.class.isRecord());
    System.out.println("nonRecordComps=" + Params.class.getRecordComponents());
    System.out.println("emptyComps=" + Empty.class.getRecordComponents().length);
    RecordComponent[] rcs = Point.class.getRecordComponents();
    for (RecordComponent rc : rcs) {
      Tag tag = rc.getAnnotation(Tag.class);
      AnnotatedType at = rc.getAnnotatedType();
      System.out.println("rc=" + rc.getName() + " type=" + rc.getType().getTypeName()
          + " generic=" + rc.getGenericType() + " sig=" + rc.getGenericSignature()
          + " decl=" + rc.getDeclaringRecord().getSimpleName()
          + " acc=" + rc.getAccessor().getName()
          + " tag=" + (tag == null ? "null" : tag.value())
          + " at=" + (at.getAnnotation(Use.class) == null ? "null"
              : at.getAnnotation(Use.class).value())
          + " anns=" + rc.getAnnotations().length + " str=" + rc);
      if (at instanceof AnnotatedParameterizedType) {
        AnnotatedParameterizedType apt = (AnnotatedParameterizedType) at;
        System.out.println("  arg=" + apt.getAnnotatedActualTypeArguments()[0]
            .getAnnotation(Use.class).value());
      }
    }
    Point p = new Point(3, "hi", Arrays.asList("a"));
    System.out.println("accessor=" + rcs[0].getAccessor().invoke(p)
        + "," + rcs[2].getAccessor().invoke(p));

    Field valueField = Split.class.getDeclaredField("value");
    System.out.println("splitField=" + valueField.getAnnotation(OnlyField.class).value()
        + "," + (valueField.getAnnotation(OnlyComponent.class) == null));
    RecordComponent splitComp = Split.class.getRecordComponents()[0];
    System.out.println("splitComp=" + splitComp.getAnnotation(OnlyComponent.class).value()
        + "," + (splitComp.getAnnotation(OnlyField.class) == null));

    Constructor<?> pc = Params.class.getDeclaredConstructor(int.class, String[].class);
    System.out.println("ctorParams=" + pc.getParameterCount() + "," + pc.getParameters().length);
    for (Parameter prm : pc.getParameters()) {
      System.out.println("  p=" + prm.getName() + ":" + prm.isNamePresent() + ":"
          + prm.getModifiers() + ":" + prm.isImplicit() + ":" + prm.isSynthetic()
          + ":" + prm.isVarArgs() + ":" + prm.getType().getSimpleName()
          + ":" + prm.getParameterizedType() + ":" + prm);
    }
    Method id = Params.class.getDeclaredMethod("id", Number.class);
    Parameter idp = id.getParameters()[0];
    System.out.println("idParam=" + idp.getName() + "," + idp.isNamePresent() + ","
        + idp.getModifiers() + "," + idp.getDeclaringExecutable().getName() + ","
        + idp.getType().getSimpleName() + "," + idp.getParameterizedType() + ","
        + idp.toString());
    System.out.println("paramAnns=" + id.getParameterAnnotations().length + ","
        + id.getParameterAnnotations()[0].length + "," + idp.getAnnotatedType().getType());

    Constructor<?> innerCtor = Inner.class.getDeclaredConstructors()[0];
    for (Parameter prm : innerCtor.getParameters()) {
      System.out.println("inner=" + prm.getName() + ":" + prm.isNamePresent() + ":"
          + prm.getModifiers() + ":" + prm.isImplicit() + ":" + prm.getType().getSimpleName());
    }
    Constructor<?> enumCtor = Mode.class.getDeclaredConstructors()[0];
    for (Parameter prm : enumCtor.getParameters()) {
      System.out.println("enum=" + prm.getName() + ":" + prm.isNamePresent() + ":"
          + prm.getModifiers() + ":" + prm.isImplicit() + ":" + prm.isSynthetic());
    }
    Constructor<?> pointCtor = Point.class.getDeclaredConstructors()[0];
    for (Parameter prm : pointCtor.getParameters()) {
      System.out.println("pointCtor=" + prm.getName() + ":" + prm.isNamePresent() + ":"
          + prm.getModifiers() + ":" + prm.isImplicit() + ":" + prm.getType().getSimpleName());
    }

    TypeVariable<?> tv = Box.class.getTypeParameters()[0];
    System.out.println("tv=" + tv.getName() + " decl="
        + ((Class<?>) tv.getGenericDeclaration()).getSimpleName()
        + " bounds=" + Arrays.toString(tv.getBounds())
        + " ab=" + tv.getAnnotatedBounds()[0].getAnnotation(Use.class).value()
        + ":" + tv.getAnnotatedBounds()[0].getType());
    TypeVariable<?> mtv = id.getTypeParameters()[0];
    System.out.println("mtv=" + mtv.getName() + " decl="
        + ((Method) mtv.getGenericDeclaration()).getName()
        + " ab=" + mtv.getAnnotatedBounds()[0].getAnnotation(Use.class).value());
    Type t = Point.class.getDeclaredField("xs").getGenericType();
    Type rt = rcs[2].getGenericType();
    System.out.println("teq=" + t.equals(rt) + "," + (t.hashCode() == rt.hashCode()));

    Method hidden = Params.class.getDeclaredMethod("hidden");
    AccessibleObject.setAccessible(new AccessibleObject[]{hidden}, true);
    System.out.println("setAll=" + hidden.isAccessible() + "," + hidden.invoke(new Params<Integer>(0)));
    AccessibleObject.setAccessible(new AccessibleObject[]{hidden}, false);
    System.out.println("reset=" + hidden.isAccessible());
  }
}
