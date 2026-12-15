import java.lang.annotation.Retention;
import java.lang.annotation.RetentionPolicy;
import java.lang.reflect.Method;

// AnnotationBasics.java covers runtime annotations: class/method/field
// annotations read through reflection, element defaults and annotationType().
public class AnnotationBasics {
  @Retention(RetentionPolicy.RUNTIME)
  @interface Tag {
    String value();
    int level() default 1;
  }

  @Tag("class-level")
  static class Service {
    @Tag(value = "run", level = 5)
    public void run() {}

    @Tag("plain")
    public void plain() {}

    public void unmarked() {}
  }

  @Tag(value = "field", level = 9)
  static int counter;

  public static void main(String[] a) throws Exception {
    Class<?> cls = Service.class;
    Tag classTag = cls.getAnnotation(Tag.class);
    System.out.println("class=" + classTag.value() + " level=" + classTag.level()
        + " present=" + cls.isAnnotationPresent(Tag.class));
    System.out.println("classAnnos=" + cls.getAnnotations().length);
    System.out.println("type=" + classTag.annotationType().getSimpleName());

    Method run = cls.getDeclaredMethod("run");
    Tag runTag = run.getAnnotation(Tag.class);
    System.out.println("run=" + runTag.value() + " level=" + runTag.level()
        + " present=" + run.isAnnotationPresent(Tag.class));

    Method plain = cls.getDeclaredMethod("plain");
    System.out.println("plain=" + plain.getAnnotation(Tag.class).value()
        + " default=" + plain.getAnnotation(Tag.class).level());

    Method unmarked = cls.getDeclaredMethod("unmarked");
    System.out.println("unmarked=" + (unmarked.getAnnotation(Tag.class) == null)
        + " present=" + unmarked.isAnnotationPresent(Tag.class));

    java.lang.reflect.Field f = AnnotationBasics.class.getDeclaredField("counter");
    f.setAccessible(true);
    Tag fieldTag = f.getAnnotation(Tag.class);
    System.out.println("field=" + fieldTag.value() + " level=" + fieldTag.level()
        + " present=" + f.isAnnotationPresent(Tag.class));
  }
}
