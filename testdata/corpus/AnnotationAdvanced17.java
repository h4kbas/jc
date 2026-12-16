// release: 17
import java.lang.annotation.*;
import java.lang.reflect.*;
import java.util.*;

// Regression coverage for inherited annotations, nested parameterized type-use
// annotations, array Type names, generic receivers and generic reflection.
public class AnnotationAdvanced17 {
  @Retention(RetentionPolicy.RUNTIME) @Inherited @interface B { String value(); }
  @Retention(RetentionPolicy.RUNTIME) @Inherited @Repeatable(Rs.class) @interface R { String value(); }
  @Retention(RetentionPolicy.RUNTIME) @Inherited @interface Rs { R[] value(); }
  @B("base") @R("r1") @R("r2") static class Base {}
  static class Sub extends Base {}
  @B("sub") @R("s1") static class Over extends Base {}

  @Retention(RetentionPolicy.RUNTIME) @interface NotInherited { String value(); }
  @NotInherited("x") static class NIBase {}
  static class NISub extends NIBase {}

  @Retention(RetentionPolicy.RUNTIME) @Target({ElementType.TYPE_USE, ElementType.TYPE_PARAMETER})
  @interface U { String value(); }
  static class Outer<T> { class Inner<X> {} }
  static class Holder {
    @U("outer") Outer<@U("outerArg") String>.@U("inner") Inner<@U("innerArg") Integer> nested;
    String[][] names;
    List<String>[] arrays;
  }
  static class Gen<X> {
    void recv(Gen<X> this) {}
  }
  static class GenericBase<Y> {}
  interface GenericIface<Z> {}
  static class GenericSubject extends GenericBase<String> implements GenericIface<Integer> {
    @U("field") Map<String, ? super Number> map;
    <M extends @U("bound") CharSequence> M id(M m) throws @U("throws") Exception { return m; }
  }

  public static void main(String[] args) throws Exception {
    System.out.println("base=" + Base.class.getAnnotation(B.class).value()
        + " sub=" + Sub.class.getAnnotation(B.class).value()
        + " declared=" + Sub.class.getDeclaredAnnotations().length
        + " all=" + Sub.class.getAnnotations().length);
    R[] reps = Sub.class.getAnnotationsByType(R.class);
    System.out.println("reps=" + reps.length + ":" + reps[0].value() + "," + reps[1].value()
        + " declaredReps=" + Sub.class.getDeclaredAnnotationsByType(R.class).length);
    System.out.println("over=" + Over.class.getAnnotation(B.class).value()
        + " all=" + Over.class.getAnnotations().length
        + " reps=" + Over.class.getAnnotationsByType(R.class).length);
    System.out.println("notInherited=" + NISub.class.getAnnotation(NotInherited.class)
        + " all=" + NISub.class.getAnnotations().length);

    AnnotatedType nested = Holder.class.getDeclaredField("nested").getAnnotatedType();
    AnnotatedParameterizedType np = (AnnotatedParameterizedType) nested;
    AnnotatedType owner = np.getAnnotatedOwnerType();
    System.out.println("nested=" + nested.getAnnotation(U.class).value() + " " + nested.getType()
        + " owner=" + owner.getAnnotation(U.class).value() + " " + owner.getType()
        + " ownerType=" + ((ParameterizedType) nested.getType()).getOwnerType()
        + " ownerOwner=" + ((ParameterizedType) owner.getType()).getOwnerType());
    System.out.println("args=" + np.getAnnotatedActualTypeArguments()[0].getAnnotation(U.class).value()
        + " " + np.getAnnotatedActualTypeArguments()[0].getType()
        + " ownerArg=" + ((AnnotatedParameterizedType) owner).getAnnotatedActualTypeArguments()[0]
            .getAnnotation(U.class).value());

    Type namesType = Holder.class.getDeclaredField("names").getAnnotatedType().getType();
    System.out.println("names=" + namesType.getTypeName() + " / " + namesType
        + " / " + ((Class<?>) namesType).getName());
    AnnotatedType arrays = Holder.class.getDeclaredField("arrays").getAnnotatedType();
    AnnotatedParameterizedType listType = (AnnotatedParameterizedType)
        ((AnnotatedArrayType) arrays).getAnnotatedGenericComponentType();
    System.out.println("arrays=" + ((AnnotatedArrayType) arrays).getType().getTypeName()
        + " arg=" + listType.getAnnotatedActualTypeArguments()[0].getType());

    Method recv = Gen.class.getDeclaredMethod("recv");
    System.out.println("recv=" + recv.getAnnotatedReceiverType().getType()
        + " / " + recv.getAnnotatedReceiverType().getType().getTypeName());

    Field mapField = GenericSubject.class.getDeclaredField("map");
    System.out.println("genericField=" + mapField.getGenericType()
        + " owner=" + ((ParameterizedType) mapField.getGenericType()).getOwnerType());
    Method id = GenericSubject.class.getDeclaredMethod("id", CharSequence.class);
    System.out.println("genericMethod=" + id.getGenericReturnType()
        + " params=" + Arrays.toString(id.getGenericParameterTypes())
        + " throws=" + Arrays.toString(id.getGenericExceptionTypes()));
    System.out.println("methodVar=" + id.getTypeParameters()[0].getName()
        + " " + Arrays.toString(id.getTypeParameters()[0].getBounds())
        + " bound=" + ((AnnotatedTypeVariable) id.getAnnotatedParameterTypes()[0])
            .getAnnotatedBounds()[0].getAnnotation(U.class).value());
    System.out.println("classVars=" + GenericSubject.class.getTypeParameters().length);
    System.out.println("super=" + GenericSubject.class.getGenericSuperclass()
        + " ifaces=" + Arrays.toString(GenericSubject.class.getGenericInterfaces()));
  }
}
