package e2e

import (
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strings"
	"testing"
)

// TestJNI exercises native library loading, symbol resolution (short, long and
// RegisterNatives), the JNIEnv table, arrays/strings/fields/methods, upcalls,
// pending exceptions, local/global references and monitor operations.
func TestJNI(t *testing.T) {
	need(t, "clang", "javac", "java")
	jc := buildJC(t)
	root := repoRoot(t)
	tmp := t.TempDir()

	javaSrc := filepath.Join(tmp, "JniTest.java")
	if err := os.WriteFile(javaSrc, []byte(jniTestJava), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, javaSrc)

	javacPath, err := exec.LookPath("javac")
	if err != nil {
		t.Fatal(err)
	}
	if resolved, err := filepath.EvalSymlinks(javacPath); err == nil {
		javacPath = resolved
	}
	jdkHome := filepath.Dir(filepath.Dir(javacPath))
	include := filepath.Join(jdkHome, "include")
	platformInclude := filepath.Join(include, map[string]string{
		"linux": "linux", "darwin": "darwin", "windows": "win32",
	}[runtime.GOOS])
	if _, err := os.Stat(filepath.Join(include, "jni.h")); err != nil {
		t.Skipf("JDK jni.h not found under %s", include)
	}

	cSrc := filepath.Join(tmp, "jnitest.c")
	if err := os.WriteFile(cSrc, []byte(jniTestC), 0o644); err != nil {
		t.Fatal(err)
	}
	ext := ".so"
	args := []string{"-shared", "-fPIC"}
	if runtime.GOOS == "darwin" {
		ext = ".dylib"
		args = []string{"-dynamiclib", "-fPIC"}
	}
	if runtime.GOOS == "windows" {
		ext = ".dll"
	}
	lib := filepath.Join(tmp, "libjnitest"+ext)
	args = append(args, "-I", include, "-I", platformInclude, cSrc, "-o", lib)
	if r := run(t, root, "clang", args...); r.code != 0 {
		t.Fatalf("compile JNI library: %s", r.err)
	}

	want := run(t, root, "java", "-Djava.library.path="+tmp, "-cp", classes, "JniTest", tmp)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "jnitest-bin")
	if r := run(t, root, jc, "build", "-release", "8", "-o", bin, javaSrc); r.code != 0 {
		t.Fatalf("jc build: %s\n%s", r.err, r.out)
	}
	got := run(t, tmp, bin, tmp)
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s\n--- jc ---\n%s\n--- jc stderr ---\n%s",
			want.out, got.out, got.err)
	}
	if got.code != want.code {
		t.Fatalf("exit code %d, want %d (stderr: %s)", got.code, want.code, got.err)
	}
	if !strings.Contains(got.out, "registered=22") {
		t.Fatalf("RegisterNatives path did not run:\n%s", got.out)
	}
}

const jniTestJava = `
public class JniTest {
    static int counter = 5;
    int instanceValue = 3;

    static class Box {
        int v;
        static int base = 11;
        Box(int v) { this.v = v; }
        int twice() { return v * 2; }
        String label(String p) { return p + ":" + v; }
    }

    static native int add(int a, int b);
    static native long mix(long a, double d, String s, int[] arr);
    static native double primitiveMix(boolean z, byte b, char c, short s, int i, long j, float f, double d);
    static native double primitiveUpcall();
    static native String greeting(String name);
    static native int[] squares(int n);
    static native int arraySummary();
    static native int[] releaseModes();
    static native boolean describeClears();
    static native boolean refs();
    static native int callback(int x);
    static native int registered(int x);
    static native int overloaded(int x);
    static native int overloaded(int x, int y);
    static native int objectWork(int v);
    static native String joinObjects(Box a, Box b);
    static native String objectArrayWork();
    static native String stringWork(String s);
    static native void throwIt();
    static native int upcallThrow();
    static native void propagate();
    static native boolean monitorWork();

    static int cbStatic(int x) { return x * 5 + 2; }
    static int cbThrow(int x) { throw new IllegalStateException("upcall-" + x); }
    static long cbAll(long a, double b, String s) { return a + (long) b + s.length(); }
    static double cbPrim(boolean z, byte b, char c, short s, int i, long j, float f, double d) {
        return (z ? 1 : 0) + b + c + s + i + j + f + d;
    }

    static String arr(int[] a) {
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < a.length; i++) {
            if (i > 0) sb.append(',');
            sb.append(a[i]);
        }
        return sb.toString();
    }

    public static void main(String[] args) {
        System.setProperty("java.library.path", args[0]);
        System.loadLibrary("jnitest");
        System.out.println("map=" + System.mapLibraryName("jnitest"));
        System.out.println("add=" + add(20, 22));
        System.out.println("mix=" + mix(10, 2.5, "abc", new int[]{1, 2, 3}));
        System.out.println("greeting=" + greeting("world"));
        System.out.println("unicode=" + greeting("w\u00f6rld"));
        System.out.println("primitives=" + primitiveMix(true, (byte) -3, 'A', (short) 7, 9, 11L, 0.5f, 2.25));
        System.out.println("primUpcall=" + primitiveUpcall());
        System.out.println("squares=" + arr(squares(4)));
        System.out.println("arrays=" + arraySummary());
        System.out.println("release=" + arr(releaseModes()));
        System.out.println("describe=" + describeClears());
        System.out.println("refs=" + refs());
        System.out.println("callback=" + callback(7));
        System.out.println("registered=" + registered(7));
        System.out.println("overload=" + overloaded(4) + "," + overloaded(4, 5));
        System.out.println("object=" + objectWork(9));
        Box a = new Box(4);
        Box b = new Box(6);
        System.out.println("join=" + joinObjects(a, b));
        System.out.println("objectArray=" + objectArrayWork());
        System.out.println("string=" + stringWork("abc"));
        System.out.println("counter=" + counter + ",base=" + Box.base);
        try {
            throwIt();
            System.out.println("throwIt=none");
        } catch (IllegalArgumentException e) {
            System.out.println("throwIt=" + e.getMessage());
        }
        System.out.println("upcallCatch=" + upcallThrow());
        try {
            propagate();
            System.out.println("propagate=none");
        } catch (IllegalStateException e) {
            System.out.println("propagate=" + e.getMessage());
        }
        System.out.println("monitor=" + monitorWork());
        System.out.println("instance=" + new JniTest().instanceValue);
    }
}
`

const jniTestC = `
#include <jni.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static jint JNICALL impl_registered(JNIEnv *env, jclass cls, jint x) {
    (void)env; (void)cls;
    return x * 3 + 1;
}

JNIEXPORT jint JNICALL Java_JniTest_add(JNIEnv *env, jclass cls, jint a, jint b) {
    (void)env; (void)cls;
    return a + b;
}

JNIEXPORT jlong JNICALL Java_JniTest_mix(JNIEnv *env, jclass cls, jlong a, jdouble d,
                                         jstring s, jintArray arr) {
    (void)cls;
    const char *u = (*env)->GetStringUTFChars(env, s, 0);
    jint buf[8];
    jint n = (*env)->GetArrayLength(env, arr);
    (*env)->GetIntArrayRegion(env, arr, 0, n, buf);
    jint sum = 0;
    for (int i = 0; i < n; i++) sum += buf[i];
    jlong r = a + (jlong)(d * 100) + (jlong)strlen(u) + sum;
    (*env)->ReleaseStringUTFChars(env, s, u);
    return r;
}

JNIEXPORT jdouble JNICALL Java_JniTest_primitiveMix(JNIEnv *env, jclass cls, jboolean z, jbyte b,
                                                    jchar c, jshort s, jint i, jlong j,
                                                    jfloat f, jdouble d) {
    (void)env; (void)cls;
    return (z ? 1 : 0) + b + c + s + i + j + f + d;
}

JNIEXPORT jdouble JNICALL Java_JniTest_primitiveUpcall(JNIEnv *env, jclass cls) {
    jmethodID m = (*env)->GetStaticMethodID(env, cls, "cbPrim", "(ZBCSIJFD)D");
    return (*env)->CallStaticDoubleMethod(env, cls, m, JNI_TRUE, (jbyte)-3, (jchar)'A',
                                          (jshort)7, (jint)9, (jlong)11, (jfloat)0.5, (jdouble)2.25);
}

JNIEXPORT jstring JNICALL Java_JniTest_greeting(JNIEnv *env, jclass cls, jstring name) {
    (void)cls;
    const char *u = (*env)->GetStringUTFChars(env, name, 0);
    char buf[128];
    strcpy(buf, "hi ");
    strcat(buf, u);
    (*env)->ReleaseStringUTFChars(env, name, u);
    return (*env)->NewStringUTF(env, buf);
}

JNIEXPORT jintArray JNICALL Java_JniTest_squares(JNIEnv *env, jclass cls, jint n) {
    (void)cls;
    jintArray a = (*env)->NewIntArray(env, n);
    jint buf[16];
    for (int i = 0; i < n; i++) buf[i] = i * i;
    (*env)->SetIntArrayRegion(env, a, 0, n, buf);
    return a;
}

JNIEXPORT jint JNICALL Java_JniTest_arraySummary(JNIEnv *env, jclass cls) {
    (void)cls;
    jboolean za[2];
    jbyte ba[2];
    jchar ca[2];
    jshort sa[2];
    jint ia[2];
    jlong ja[2];
    jfloat fa[2];
    jdouble da[2];
    for (int i = 0; i < 2; i++) {
        za[i] = i == 0 ? JNI_TRUE : JNI_FALSE;
        ba[i] = (jbyte)(i - 1);
        ca[i] = (jchar)('A' + i);
        sa[i] = (jshort)(i + 3);
        ia[i] = i + 4;
        ja[i] = i + 5;
        fa[i] = (jfloat)(i + 1.5);
        da[i] = i + 2.5;
    }
    jbooleanArray zar = (*env)->NewBooleanArray(env, 2);
    jbyteArray bar = (*env)->NewByteArray(env, 2);
    jcharArray car = (*env)->NewCharArray(env, 2);
    jshortArray sar = (*env)->NewShortArray(env, 2);
    jintArray iar = (*env)->NewIntArray(env, 2);
    jlongArray jar = (*env)->NewLongArray(env, 2);
    jfloatArray far = (*env)->NewFloatArray(env, 2);
    jdoubleArray dar = (*env)->NewDoubleArray(env, 2);
    (*env)->SetBooleanArrayRegion(env, zar, 0, 2, za);
    (*env)->SetByteArrayRegion(env, bar, 0, 2, ba);
    (*env)->SetCharArrayRegion(env, car, 0, 2, ca);
    (*env)->SetShortArrayRegion(env, sar, 0, 2, sa);
    (*env)->SetIntArrayRegion(env, iar, 0, 2, ia);
    (*env)->SetLongArrayRegion(env, jar, 0, 2, ja);
    (*env)->SetFloatArrayRegion(env, far, 0, 2, fa);
    (*env)->SetDoubleArrayRegion(env, dar, 0, 2, da);
    jbyte *be = (*env)->GetByteArrayElements(env, bar, 0);
    be[1] = (jbyte)(be[1] + 10);
    (*env)->ReleaseByteArrayElements(env, bar, be, 0);
    jint sum = 0;
    (*env)->GetBooleanArrayRegion(env, zar, 0, 2, za);
    (*env)->GetByteArrayRegion(env, bar, 0, 2, ba);
    (*env)->GetCharArrayRegion(env, car, 0, 2, ca);
    (*env)->GetShortArrayRegion(env, sar, 0, 2, sa);
    (*env)->GetIntArrayRegion(env, iar, 0, 2, ia);
    (*env)->GetLongArrayRegion(env, jar, 0, 2, ja);
    (*env)->GetFloatArrayRegion(env, far, 0, 2, fa);
    (*env)->GetDoubleArrayRegion(env, dar, 0, 2, da);
    sum += za[0] ? 1 : 0;
    sum += ba[0] + ba[1];
    sum += ca[0] + ca[1];
    sum += sa[0] + sa[1];
    sum += ia[0] + ia[1];
    sum += (jint)(ja[0] + ja[1]);
    sum += (jint)(fa[0] + fa[1]);
    sum += (jint)(da[0] + da[1]);
    jint *ie = (*env)->GetIntArrayElements(env, iar, 0);
    ie[0] = 40;
    (*env)->ReleaseIntArrayElements(env, iar, ie, 0);
    (*env)->GetIntArrayRegion(env, iar, 0, 2, ia);
    sum += ia[0];
    return sum;
}

JNIEXPORT jintArray JNICALL Java_JniTest_releaseModes(JNIEnv *env, jclass cls) {
    (void)cls;
    jint init[3] = {1, 2, 3};
    jintArray a = (*env)->NewIntArray(env, 3);
    (*env)->SetIntArrayRegion(env, a, 0, 3, init);
    jint *e = (*env)->GetIntArrayElements(env, a, 0);
    e[0] = 10;
    (*env)->ReleaseIntArrayElements(env, a, e, JNI_COMMIT);
    jint afterCommit = 0;
    (*env)->GetIntArrayRegion(env, a, 0, 1, &afterCommit);
    e[0] = 20;
    e[1] = 30;
    (*env)->ReleaseIntArrayElements(env, a, e, 0);
    jint *e2 = (*env)->GetIntArrayElements(env, a, 0);
    e2[0] = 99;
    (*env)->ReleaseIntArrayElements(env, a, e2, JNI_ABORT);
    jint final[3] = {0, 0, 0};
    (*env)->GetIntArrayRegion(env, a, 0, 3, final);
    jint out[4] = {afterCommit, final[0], final[1], final[2]};
    jintArray result = (*env)->NewIntArray(env, 4);
    (*env)->SetIntArrayRegion(env, result, 0, 4, out);
    return result;
}

JNIEXPORT jboolean JNICALL Java_JniTest_describeClears(JNIEnv *env, jclass cls) {
    (void)cls;
    jclass ex = (*env)->FindClass(env, "java/lang/RuntimeException");
    (*env)->ThrowNew(env, ex, "boom");
    (*env)->ExceptionDescribe(env);
    return (*env)->ExceptionCheck(env) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_JniTest_refs(JNIEnv *env, jclass cls) {
    jobject g = (*env)->NewGlobalRef(env, cls);
    jboolean same = (*env)->IsSameObject(env, g, cls);
    jboolean isGlobal = (*env)->GetObjectRefType(env, g) == JNIGlobalRefType;
    (*env)->DeleteGlobalRef(env, g);
    if ((*env)->PushLocalFrame(env, 8) != 0) return JNI_FALSE;
    jstring s = (*env)->NewStringUTF(env, "local");
    jobject l = (*env)->NewLocalRef(env, s);
    jboolean isLocal = (*env)->GetObjectRefType(env, l) == JNILocalRefType;
    (*env)->DeleteLocalRef(env, l);
    jobject kept = (*env)->PopLocalFrame(env, s);
    jboolean keptLocal = (*env)->GetObjectRefType(env, kept) == JNILocalRefType;
    return same && isGlobal && isLocal && keptLocal;
}

JNIEXPORT jint JNICALL Java_JniTest_callback(JNIEnv *env, jclass cls, jint x) {
    jmethodID m = (*env)->GetStaticMethodID(env, cls, "cbStatic", "(I)I");
    jint r = (*env)->CallStaticIntMethod(env, cls, m, x);
    jfieldID f = (*env)->GetStaticFieldID(env, cls, "counter", "I");
    jint c = (*env)->GetStaticIntField(env, cls, f);
    jmethodID all = (*env)->GetStaticMethodID(env, cls, "cbAll", "(JDLjava/lang/String;)J");
    jlong r2 = (*env)->CallStaticLongMethod(env, cls, all, (jlong)x, 1.5, (*env)->NewStringUTF(env, "hey"));
    return r + c + (jint)r2;
}

JNIEXPORT jint JNICALL Java_JniTest_registered(JNIEnv *env, jclass cls, jint x) {
    (void)env; (void)cls;
    return -1;
}

JNIEXPORT jint JNICALL Java_JniTest_overloaded__I(JNIEnv *env, jclass cls, jint x) {
    (void)env; (void)cls;
    return x + 100;
}

JNIEXPORT jint JNICALL Java_JniTest_overloaded__II(JNIEnv *env, jclass cls, jint x, jint y) {
    (void)env; (void)cls;
    return x * y + 200;
}

JNIEXPORT jint JNICALL Java_JniTest_objectWork(JNIEnv *env, jclass cls, jint v) {
    jclass box = (*env)->FindClass(env, "JniTest$Box");
    jmethodID ctor = (*env)->GetMethodID(env, box, "<init>", "(I)V");
    jobject obj = (*env)->NewObject(env, box, ctor, v);
    jfieldID fv = (*env)->GetFieldID(env, box, "v", "I");
    jint before = (*env)->GetIntField(env, obj, fv);
    (*env)->SetIntField(env, obj, fv, before + 1);
    jmethodID twice = (*env)->GetMethodID(env, box, "twice", "()I");
    jint doubled = (*env)->CallIntMethod(env, obj, twice);
    jfieldID fb = (*env)->GetStaticFieldID(env, box, "base", "I");
    jint base = (*env)->GetStaticIntField(env, box, fb);
    (*env)->SetStaticIntField(env, box, fb, base + 2);
    return before + doubled + base;
}

JNIEXPORT jstring JNICALL Java_JniTest_joinObjects(JNIEnv *env, jclass cls, jobject a, jobject b) {
    (void)cls;
    jclass box = (*env)->GetObjectClass(env, a);
    jmethodID label = (*env)->GetMethodID(env, box, "label", "(Ljava/lang/String;)Ljava/lang/String;");
    jobject sa = (*env)->CallObjectMethod(env, a, label, (*env)->NewStringUTF(env, "a"));
    jobject sb = (*env)->CallObjectMethod(env, b, label, (*env)->NewStringUTF(env, "b"));
    const char *ua = (*env)->GetStringUTFChars(env, sa, 0);
    const char *ub = (*env)->GetStringUTFChars(env, sb, 0);
    char buf[128];
    strcpy(buf, ua);
    strcat(buf, "+");
    strcat(buf, ub);
    (*env)->ReleaseStringUTFChars(env, sa, ua);
    (*env)->ReleaseStringUTFChars(env, sb, ub);
    return (*env)->NewStringUTF(env, buf);
}

JNIEXPORT jstring JNICALL Java_JniTest_objectArrayWork(JNIEnv *env, jclass cls) {
    (void)cls;
    jclass str = (*env)->FindClass(env, "java/lang/String");
    jobject init = (*env)->NewStringUTF(env, "x");
    jobjectArray arr = (*env)->NewObjectArray(env, 2, str, init);
    (*env)->SetObjectArrayElement(env, arr, 1, (*env)->NewStringUTF(env, "y"));
    jobject e0 = (*env)->GetObjectArrayElement(env, arr, 0);
    jobject e1 = (*env)->GetObjectArrayElement(env, arr, 1);
    const char *u0 = (*env)->GetStringUTFChars(env, e0, 0);
    const char *u1 = (*env)->GetStringUTFChars(env, e1, 0);
    char buf[64];
    strcpy(buf, u0);
    strcat(buf, u1);
    (*env)->ReleaseStringUTFChars(env, e0, u0);
    (*env)->ReleaseStringUTFChars(env, e1, u1);
    return (*env)->NewStringUTF(env, buf);
}

JNIEXPORT jstring JNICALL Java_JniTest_stringWork(JNIEnv *env, jclass cls, jstring s) {
    (void)cls;
    jsize n = (*env)->GetStringLength(env, s);
    const jchar *chars = (*env)->GetStringChars(env, s, 0);
    jchar region[2] = {0, 0};
    (*env)->GetStringRegion(env, s, 1, 2, region);
    char utf[32];
    (*env)->GetStringUTFRegion(env, s, 0, n, utf);
    jsize ulen = (*env)->GetStringUTFLength(env, s);
    jstring made = (*env)->NewString(env, chars, n);
    (*env)->ReleaseStringChars(env, s, chars);
    const char *u = (*env)->GetStringUTFChars(env, made, 0);
    char buf[128];
    snprintf(buf, sizeof buf, "%c%c:%s:%s:%d", (char)region[0], (char)region[1],
             utf, u, (int)(ulen % 10));
    (*env)->ReleaseStringUTFChars(env, made, u);
    return (*env)->NewStringUTF(env, buf);
}

JNIEXPORT void JNICALL Java_JniTest_throwIt(JNIEnv *env, jclass cls) {
    (void)cls;
    jclass ex = (*env)->FindClass(env, "java/lang/IllegalArgumentException");
    (*env)->ThrowNew(env, ex, "boom");
}

JNIEXPORT jint JNICALL Java_JniTest_upcallThrow(JNIEnv *env, jclass cls) {
    jmethodID m = (*env)->GetStaticMethodID(env, cls, "cbThrow", "(I)I");
    (*env)->CallStaticIntMethod(env, cls, m, 5);
    jboolean pending = (*env)->ExceptionCheck(env);
    jthrowable ex = (*env)->ExceptionOccurred(env);
    (*env)->ExceptionClear(env);
    jboolean after = (*env)->ExceptionCheck(env);
    return (pending && ex != 0 && !after) ? 7 : -1;
}

JNIEXPORT void JNICALL Java_JniTest_propagate(JNIEnv *env, jclass cls) {
    jmethodID m = (*env)->GetStaticMethodID(env, cls, "cbThrow", "(I)I");
    (*env)->CallStaticIntMethod(env, cls, m, 6);
}

JNIEXPORT jboolean JNICALL Java_JniTest_monitorWork(JNIEnv *env, jclass cls) {
    jint a = (*env)->MonitorEnter(env, cls);
    jint b = (*env)->MonitorEnter(env, cls);
    jint c = (*env)->MonitorExit(env, cls);
    jint d = (*env)->MonitorExit(env, cls);
    jint bad = (*env)->MonitorExit(env, cls);
    jboolean pending = (*env)->ExceptionCheck(env);
    if (pending) (*env)->ExceptionClear(env);
    return a == 0 && b == 0 && c == 0 && d == 0 && (bad != 0 || pending);
}

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *vm, void *reserved) {
    (void)reserved;
    JNIEnv *env = 0;
    if ((*vm)->GetEnv(vm, (void **)&env, JNI_VERSION_1_8) != JNI_OK) return JNI_ERR;
    jclass cls = (*env)->FindClass(env, "JniTest");
    if (cls == 0) return JNI_ERR;
    JNINativeMethod methods[] = {
        {"registered", "(I)I", (void *)impl_registered},
    };
    if ((*env)->RegisterNatives(env, cls, methods, 1) != 0) return JNI_ERR;
    return JNI_VERSION_1_8;
}
`
