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

  interface Alpha {}
  interface Beta extends Alpha {}
  interface Gamma {}
  static class NoIfaces {}
  static class MultiIfaces implements Beta, Gamma {}
  static class Outer { static class StaticN {} class Inner {} }

  @Use("ret") List<@Use("w") ? super Integer> wildSuper;
  List<?> wildAny;
  Outer.@Use("inner") Inner nestedInner;
  Outer.@Use("staticN") StaticN nestedStatic;
  @Use("owner") Outer.Inner nestedArray[];

  static String ifaceNames(Class<?>[] cs) {
    if (cs == null) return "null";
    StringBuilder sb = new StringBuilder();
    for (Class<?> c : cs) {
      if (sb.length() > 0) sb.append(',');
      sb.append(c.getName());
    }
    return sb.toString();
  }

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

    System.out.println("noIfaces=" + ifaceNames(NoIfaces.class.getInterfaces()));
    System.out.println("multiIfaces=" + ifaceNames(MultiIfaces.class.getInterfaces()));
    System.out.println("betaIfaces=" + ifaceNames(Beta.class.getInterfaces()));
    System.out.println("arrayIfaces=" + ifaceNames(Point[].class.getInterfaces()));
    System.out.println("primIfaces=" + ifaceNames(int.class.getInterfaces()));

    AnnotatedType innerAt = ReflectionRecords.class.getDeclaredField("nestedInner").getAnnotatedType();
    AnnotatedType innerOwner = innerAt.getAnnotatedOwnerType();
    AnnotatedType innerGrand = innerOwner == null ? null : innerOwner.getAnnotatedOwnerType();
    System.out.println("innerOwner=" + innerAt.getAnnotation(Use.class).value()
        + ":" + innerAt.getType().getTypeName()
        + ":" + (innerOwner == null ? "null"
            : (innerOwner.getAnnotation(Use.class) == null ? "none" : innerOwner.getAnnotation(Use.class).value()))
        + ":" + (innerOwner == null ? "null" : innerOwner.getType().getTypeName())
        + ":" + (innerGrand == null ? "null" : innerGrand.getType().getTypeName()));
    AnnotatedType staticAt = ReflectionRecords.class.getDeclaredField("nestedStatic").getAnnotatedType();
    AnnotatedType staticOwner = staticAt.getAnnotatedOwnerType();
    AnnotatedType staticGrand = staticOwner == null ? null : staticOwner.getAnnotatedOwnerType();
    System.out.println("staticOwner=" + staticAt.getAnnotation(Use.class).value()
        + ":" + staticAt.getType().getTypeName()
        + ":" + (staticOwner == null ? "null"
            : (staticOwner.getAnnotation(Use.class) == null ? "none" : staticOwner.getAnnotation(Use.class).value()))
        + ":" + (staticOwner == null ? "null" : staticOwner.getType().getTypeName())
        + ":" + (staticGrand == null ? "null" : staticGrand.getType().getTypeName()));
    AnnotatedArrayType arrayAt = (AnnotatedArrayType) ReflectionRecords.class
        .getDeclaredField("nestedArray").getAnnotatedType();
    AnnotatedType arrayComp = arrayAt.getAnnotatedGenericComponentType();
    AnnotatedType arrayOwner = arrayComp.getAnnotatedOwnerType();
    System.out.println("nestedArray="
        + (arrayAt.getAnnotation(Use.class) == null ? "none" : arrayAt.getAnnotation(Use.class).value())
        + ":" + (arrayComp.getAnnotation(Use.class) == null ? "none" : arrayComp.getAnnotation(Use.class).value())
        + ":" + (arrayOwner == null ? "null"
            : (arrayOwner.getAnnotation(Use.class) == null ? "none" : arrayOwner.getAnnotation(Use.class).value()))
        + ":" + (arrayOwner == null ? "null" : arrayOwner.getType().getTypeName()));

    Field wildField = ReflectionRecords.class.getDeclaredField("wildSuper");
    AnnotatedParameterizedType wildParam = (AnnotatedParameterizedType) wildField.getAnnotatedType();
    AnnotatedWildcardType wild = (AnnotatedWildcardType) wildParam.getAnnotatedActualTypeArguments()[0];
    System.out.println("wild=" + wildParam.getAnnotation(Use.class).value() + ":"
        + wild.getAnnotation(Use.class).value() + ":"
        + (wild.getAnnotatedUpperBounds()[0].getAnnotation(Use.class) == null ? "none"
            : wild.getAnnotatedUpperBounds()[0].getAnnotation(Use.class).value())
        + ":" + wild.getAnnotatedUpperBounds()[0].getType().getTypeName()
        + ":" + wild.getAnnotatedLowerBounds()[0].getType().getTypeName());
    Type wildAny = ReflectionRecords.class.getDeclaredField("wildAny").getGenericType();
    System.out.println("wildAny=" + wildAny + ":" + wildAny.getTypeName());

    Method hidden = Params.class.getDeclaredMethod("hidden");
    AccessibleObject.setAccessible(new AccessibleObject[]{hidden}, true);
    System.out.println("setAll=" + hidden.isAccessible() + "," + hidden.invoke(new Params<Integer>(0)));
    AccessibleObject.setAccessible(new AccessibleObject[]{hidden}, false);
    System.out.println("reset=" + hidden.isAccessible());
  }
}
