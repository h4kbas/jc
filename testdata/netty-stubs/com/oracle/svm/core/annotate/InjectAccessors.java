package com.oracle.svm.core.annotate;
import java.lang.annotation.*;
@Retention(RetentionPolicy.RUNTIME)
public @interface InjectAccessors { Class<?> value() default Object.class; }
