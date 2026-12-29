package com.oracle.svm.core.annotate;
import java.lang.annotation.*;
@Retention(RetentionPolicy.RUNTIME)
public @interface RecomputeFieldValue {
  enum Kind { None, Reset, ArrayBaseOffset, ArrayIndexScale, FieldOffset, Manual, Translation }
  Kind kind() default Kind.None;
  Class<?> declClass() default Object.class;
  String name() default "";
  boolean isFinal() default false;
}
