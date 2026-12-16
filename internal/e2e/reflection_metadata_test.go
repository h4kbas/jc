package e2e

import (
	"os"
	"path/filepath"
	"testing"
)

// TestReflectionParameterNamesAndRecords compiles with -parameters and feeds
// the resulting class files to jc, verifying real parameter names, implicit
// parameter flags and record-component metadata match HotSpot.
func TestReflectionParameterNamesAndRecords(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	srcDir := filepath.Join(tmp, "src")
	classes := filepath.Join(tmp, "classes")
	for _, dir := range []string{srcDir, classes} {
		if err := os.MkdirAll(dir, 0o755); err != nil {
			t.Fatal(err)
		}
	}
	src := filepath.Join(srcDir, "ParameterProbe.java")
	if err := os.WriteFile(src, []byte(`import java.lang.annotation.*;
import java.lang.reflect.*;
import java.util.*;

public class ParameterProbe {
  @Retention(RetentionPolicy.RUNTIME)
  @Target({ElementType.RECORD_COMPONENT, ElementType.FIELD, ElementType.METHOD, ElementType.PARAMETER})
  @interface Tag { String value(); }

  @Retention(RetentionPolicy.RUNTIME)
  @Target({ElementType.TYPE_USE, ElementType.TYPE_PARAMETER})
  @interface Use { String value(); }

  record Point(@Tag("x") @Use("xType") int x,
               @Tag("y") String y,
               List<@Use("listArg") String> xs) {}

  @Retention(RetentionPolicy.RUNTIME) @Target(ElementType.RECORD_COMPONENT)
  @interface ComponentOnly { String value(); }

  @Retention(RetentionPolicy.RUNTIME) @Target(ElementType.FIELD)
  @interface FieldOnly { String value(); }

  record Split(@ComponentOnly("c") @FieldOnly("f") int value) {}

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
  interface SelfBound<T extends Comparable<T>> { T identity(T v); }
  SelfBound<String> selfBound;

  static class Params {
    Params(int a, String... rest) {}
    <M extends @Use("bound") Number> M id(@Tag("param") M value) { return value; }
  }

  class Inner { Inner(int x) {} }
  enum Mode { A(1); Mode(int code) {} }

  public static void main(String[] args) throws Exception {
    RecordComponent[] rcs = Point.class.getRecordComponents();
    for (RecordComponent rc : rcs) {
      Tag tag = rc.getAnnotation(Tag.class);
      AnnotatedType at = rc.getAnnotatedType();
      System.out.println("rc=" + rc.getName() + " type=" + rc.getType().getSimpleName()
          + " generic=" + rc.getGenericType() + " sig=" + rc.getGenericSignature()
          + " decl=" + rc.getDeclaringRecord().getSimpleName()
          + " acc=" + rc.getAccessor().getName()
          + " tag=" + (tag == null ? "null" : tag.value())
          + " at=" + (at.getAnnotation(Use.class) == null ? "null"
              : at.getAnnotation(Use.class).value())
          + " str=" + rc);
      if (at instanceof AnnotatedParameterizedType) {
        AnnotatedParameterizedType apt = (AnnotatedParameterizedType) at;
        System.out.println("  arg=" + apt.getAnnotatedActualTypeArguments()[0]
            .getAnnotation(Use.class).value());
      }
    }
    Point p = new Point(4, "hi", Arrays.asList("a"));
    System.out.println("accessor=" + rcs[0].getAccessor().invoke(p)
        + "," + rcs[2].getAccessor().invoke(p));
    Field vf = Split.class.getDeclaredField("value");
    System.out.println("splitField=" + vf.getAnnotation(FieldOnly.class).value()
        + "," + (vf.getAnnotation(ComponentOnly.class) == null));
    RecordComponent sc = Split.class.getRecordComponents()[0];
    System.out.println("splitComp=" + sc.getAnnotation(ComponentOnly.class).value()
        + "," + (sc.getAnnotation(FieldOnly.class) == null));

    Constructor<?> pc = Params.class.getDeclaredConstructor(int.class, String[].class);
    for (Parameter prm : pc.getParameters()) {
      System.out.println("ctor=" + prm.getName() + ":" + prm.isNamePresent() + ":"
          + prm.getModifiers() + ":" + prm.isImplicit() + ":" + prm.isSynthetic()
          + ":" + prm.isVarArgs() + ":" + prm.getType().getSimpleName()
          + ":" + prm.getParameterizedType() + ":" + prm);
    }
    Method id = Params.class.getDeclaredMethod("id", Number.class);
    Parameter idp = id.getParameters()[0];
    System.out.println("id=" + idp.getName() + ":" + idp.isNamePresent() + ":"
        + idp.getModifiers() + ":" + idp.getDeclaringExecutable().getName() + ":"
        + idp.getType().getSimpleName() + ":" + idp.getParameterizedType() + ":"
        + idp.toString());
    System.out.println("idAnn=" + id.getParameterAnnotations()[0].length + ":"
        + idp.getAnnotation(Tag.class).value() + ":"
        + idp.getAnnotatedType().getAnnotation(Use.class));
    for (Parameter prm : Inner.class.getDeclaredConstructors()[0].getParameters()) {
      System.out.println("inner=" + prm.getName() + ":" + prm.isNamePresent() + ":"
          + prm.getModifiers() + ":" + prm.isImplicit() + ":" + prm.getType().getSimpleName());
    }
    for (Parameter prm : Mode.class.getDeclaredConstructors()[0].getParameters()) {
      System.out.println("enum=" + prm.getName() + ":" + prm.isNamePresent() + ":"
          + prm.getModifiers() + ":" + prm.isImplicit() + ":" + prm.isSynthetic()
          + ":" + prm.getParameterizedType() + ":" + prm);
    }
    for (Parameter prm : Point.class.getDeclaredConstructors()[0].getParameters()) {
      System.out.println("pointCtor=" + prm.getName() + ":" + prm.isNamePresent() + ":"
          + prm.getModifiers() + ":" + prm.isImplicit() + ":" + prm.getType().getSimpleName());
    }
    TypeVariable<?> tv = Box.class.getTypeParameters()[0];
    System.out.println("tv=" + tv.getName() + ":"
        + ((Class<?>) tv.getGenericDeclaration()).getSimpleName() + ":"
        + tv.getAnnotatedBounds()[0].getAnnotation(Use.class).value());
    TypeVariable<?> mtv = id.getTypeParameters()[0];
    System.out.println("mtv=" + mtv.getName() + ":"
        + ((Method) mtv.getGenericDeclaration()).getName() + ":"
        + mtv.getAnnotatedBounds()[0].getAnnotation(Use.class).value());
    ParameterizedType selfType = (ParameterizedType) ParameterProbe.class
        .getDeclaredField("selfBound").getGenericType();
    TypeVariable<?> selfVar = ((Class<?>) selfType.getRawType()).getTypeParameters()[0];
    System.out.println("selfBound=" + selfType.getRawType().getTypeName() + ":"
        + selfVar.getName() + ":" + selfVar.getBounds()[0].getTypeName());
    Type t = Point.class.getDeclaredField("xs").getGenericType();
    Type rt = rcs[2].getGenericType();
    System.out.println("teq=" + t.equals(rt) + "," + (t.hashCode() == rt.hashCode()));

    System.out.println("noIfaces=" + ifaceNames(NoIfaces.class.getInterfaces()));
    System.out.println("multiIfaces=" + ifaceNames(MultiIfaces.class.getInterfaces()));
    System.out.println("betaIfaces=" + ifaceNames(Beta.class.getInterfaces()));
    System.out.println("arrayIfaces=" + ifaceNames(Point[].class.getInterfaces()));
    System.out.println("primIfaces=" + ifaceNames(int.class.getInterfaces()));

    AnnotatedType innerAt = ParameterProbe.class.getDeclaredField("nestedInner").getAnnotatedType();
    AnnotatedType innerOwner = innerAt.getAnnotatedOwnerType();
    AnnotatedType innerGrand = innerOwner == null ? null : innerOwner.getAnnotatedOwnerType();
    System.out.println("innerOwner=" + innerAt.getAnnotation(Use.class).value()
        + ":" + innerAt.getType().getTypeName()
        + ":" + (innerOwner == null ? "null"
            : (innerOwner.getAnnotation(Use.class) == null ? "none" : innerOwner.getAnnotation(Use.class).value()))
        + ":" + (innerOwner == null ? "null" : innerOwner.getType().getTypeName())
        + ":" + (innerGrand == null ? "null" : innerGrand.getType().getTypeName()));
    AnnotatedType staticAt = ParameterProbe.class.getDeclaredField("nestedStatic").getAnnotatedType();
    AnnotatedType staticOwner = staticAt.getAnnotatedOwnerType();
    AnnotatedType staticGrand = staticOwner == null ? null : staticOwner.getAnnotatedOwnerType();
    System.out.println("staticOwner=" + staticAt.getAnnotation(Use.class).value()
        + ":" + staticAt.getType().getTypeName()
        + ":" + (staticOwner == null ? "null"
            : (staticOwner.getAnnotation(Use.class) == null ? "none" : staticOwner.getAnnotation(Use.class).value()))
        + ":" + (staticOwner == null ? "null" : staticOwner.getType().getTypeName())
        + ":" + (staticGrand == null ? "null" : staticGrand.getType().getTypeName()));
    AnnotatedArrayType arrayAt = (AnnotatedArrayType) ParameterProbe.class
        .getDeclaredField("nestedArray").getAnnotatedType();
    AnnotatedType arrayComp = arrayAt.getAnnotatedGenericComponentType();
    AnnotatedType arrayOwner = arrayComp.getAnnotatedOwnerType();
    System.out.println("nestedArray="
        + (arrayAt.getAnnotation(Use.class) == null ? "none" : arrayAt.getAnnotation(Use.class).value())
        + ":" + (arrayComp.getAnnotation(Use.class) == null ? "none" : arrayComp.getAnnotation(Use.class).value())
        + ":" + (arrayOwner == null ? "null"
            : (arrayOwner.getAnnotation(Use.class) == null ? "none" : arrayOwner.getAnnotation(Use.class).value()))
        + ":" + (arrayOwner == null ? "null" : arrayOwner.getType().getTypeName()));

    Field wildField = ParameterProbe.class.getDeclaredField("wildSuper");
    AnnotatedParameterizedType wildParam = (AnnotatedParameterizedType) wildField.getAnnotatedType();
    AnnotatedWildcardType wild = (AnnotatedWildcardType) wildParam.getAnnotatedActualTypeArguments()[0];
    System.out.println("wild=" + wildParam.getAnnotation(Use.class).value() + ":"
        + wild.getAnnotation(Use.class).value() + ":"
        + (wild.getAnnotatedUpperBounds()[0].getAnnotation(Use.class) == null ? "none"
            : wild.getAnnotatedUpperBounds()[0].getAnnotation(Use.class).value())
        + ":" + wild.getAnnotatedUpperBounds()[0].getType().getTypeName()
        + ":" + wild.getAnnotatedLowerBounds()[0].getType().getTypeName());
    Type wildAny = ParameterProbe.class.getDeclaredField("wildAny").getGenericType();
    System.out.println("wildAny=" + wildAny + ":" + wildAny.getTypeName());
  }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "17", "-parameters", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "ParameterProbe")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "probe")
	build := run(t, "", jc, "build", "-release", "17", "-cp", classes, "-o", bin,
		filepath.Join(classes, "ParameterProbe.class"))
	if build.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", build.err, build.out)
	}
	got := run(t, "", bin)
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s\n--- jc ---\n%s\n--- jc stderr ---\n%s",
			want.out, got.out, got.err)
	}
	if got.code != want.code {
		t.Fatalf("exit code %d, want %d (stderr: %s)", got.code, want.code, got.err)
	}
}
