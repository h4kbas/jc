package com.oracle.svm.core.annotate;
import java.lang.annotation.*;
@Retention(RetentionPolicy.RUNTIME)
public @interface Alias { String value() default ""; }
