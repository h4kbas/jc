package com.oracle.svm.core.annotate;
import java.lang.annotation.*;
@Retention(RetentionPolicy.RUNTIME)
public @interface TargetClass { Class<?> value() default Object.class; }
