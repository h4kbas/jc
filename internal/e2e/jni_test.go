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

// TestJNIAdvanced exercises the rest of the JNI contract: weak/global/local
// reference identity and lifecycle, local frames, critical sections, Throw,
// RegisterNatives/UnregisterNatives, reflection bridges, direct buffers,
// JavaVM GetEnv, and JNI_OnLoad failure handling.
func TestJNIAdvanced(t *testing.T) {
	need(t, "clang", "javac", "java")
	jc := buildJC(t)
	root := repoRoot(t)
	tmp := t.TempDir()

	javaSrc := filepath.Join(tmp, "JniAdv.java")
	if err := os.WriteFile(javaSrc, []byte(jniAdvJava), 0o644); err != nil {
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

	ext := ".so"
	cargs := []string{"-shared", "-fPIC"}
	if runtime.GOOS != "windows" {
		cargs = append(cargs, "-pthread")
	}
	if runtime.GOOS == "darwin" {
		ext = ".dylib"
		cargs = []string{"-dynamiclib", "-fPIC", "-pthread"}
	}
	if runtime.GOOS == "windows" {
		ext = ".dll"
	}
	compileLib := func(name, src string) {
		t.Helper()
		cSrc := filepath.Join(tmp, name+".c")
		if err := os.WriteFile(cSrc, []byte(src), 0o644); err != nil {
			t.Fatal(err)
		}
		lib := filepath.Join(tmp, "lib"+name+ext)
		args := append(append([]string{}, cargs...), "-I", include, "-I", platformInclude, cSrc, "-o", lib)
		if r := run(t, root, "clang", args...); r.code != 0 {
			t.Fatalf("compile %s: %s", name, r.err)
		}
	}
	compileLib("jniadv", jniAdvC)
	compileLib("jnifail", jniFailC)

	want := run(t, root, "java", "-Djava.library.path="+tmp, "-cp", classes, "JniAdv", tmp)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "jniadv-bin")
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
}

const jniAdvJava = `
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.nio.ByteBuffer;

public class JniAdv {
    static int counter = 5;

    static class Unreg {
        static native int ping(int x);
    }

    static native boolean weakSetup(Object o);
    static native boolean weakPresent();
    static native boolean weakTypeIsWeak();
    static native void weakCleanup();
    static native boolean refKinds();
    static native boolean frames();
    static native int criticalWork(int[] a, String s);
    static native void throwExisting(Throwable t);
    static native int unregisterPing();
    static native String reflectionBridge(Method m, Field f);
    static native ByteBuffer directWork();
    static native boolean directInfo(ByteBuffer b);
    static native int vmInfo();
    static native int threadAttachWork();

    static int cbStatic(int x) { return x * 5 + 2; }

    static Object weakKeep;
    static boolean weakAlivePhase() {
        Object o = new Object();
        weakKeep = o;
        if (!weakSetup(o)) return false;
        System.gc();
        System.runFinalization();
        System.gc();
        boolean alive = weakPresent() && weakTypeIsWeak();
        weakKeep = null;
        return alive;
    }

    static boolean weakSetupFromThread() throws Exception {
        final boolean[] ok = new boolean[1];
        Thread t = new Thread(new Runnable() {
            public void run() {
                Object o = new Object();
                ok[0] = weakSetup(o);
            }
        });
        t.start();
        t.join();
        return ok[0];
    }

    public static void main(String[] args) throws Exception {
        System.setProperty("java.library.path", args[0]);
        System.loadLibrary("jniadv");

        weakCleanup();
        boolean alive = weakAlivePhase();
        boolean setup = weakSetupFromThread();
        for (int i = 0; i < 100; i++) {
            System.gc();
            System.runFinalization();
        }
        boolean cleared = setup && !weakPresent();
        boolean weakType = weakTypeIsWeak();
        weakCleanup();
        System.out.println("weak=" + alive + "," + cleared + "," + weakType);

        System.out.println("refKinds=" + refKinds());
        System.out.println("frames=" + frames());

        int[] arr = new int[]{1, 2, 3, 4};
        int cr = criticalWork(arr, "hi");
        System.out.println("critical=" + cr + ":" + arr[0] + "," + arr[1] + "," + arr[2] + "," + arr[3]);

        IllegalStateException ex = new IllegalStateException("manual");
        try {
            throwExisting(ex);
            System.out.println("throwExisting=none");
        } catch (IllegalStateException e) {
            System.out.println("throwExisting=" + e.getMessage() + ":" + (e == ex));
        }

        System.out.println("regping=" + Unreg.ping(5));
        System.out.println("unreg=" + unregisterPing());
        try {
            Unreg.ping(5);
            System.out.println("unregCall=ok");
        } catch (UnsatisfiedLinkError e) {
            System.out.println("unregCall=error");
        }

        try {
            Method m = JniAdv.class.getDeclaredMethod("cbStatic", new Class[]{int.class});
            Field f = JniAdv.class.getDeclaredField("counter");
            System.out.println("reflectBridge=" + reflectionBridge(m, f));
        } catch (Exception e) {
            System.out.println("reflectBridge=exception:" + e);
        }

        ByteBuffer db = directWork();
        db.position(0);
        int x = db.getInt();
        db.position(4);
        db.putInt(0x11223344);
        db.position(4);
        int y = db.getInt();
        System.out.println("direct=" + x + ":" + Integer.toHexString(y) + ":" + db.capacity() + ":" + directInfo(db));

        System.out.println("vm=" + vmInfo());
        System.out.println("thread=" + threadAttachWork());

        try {
            System.loadLibrary("jnifail");
            System.out.println("failOnLoad=loaded");
        } catch (UnsatisfiedLinkError e) {
            System.out.println("failOnLoad=error");
        }
        System.out.println("done");
    }
}
`

const jniAdvC = `
#include <jni.h>
#ifndef _WIN32
#include <pthread.h>
#endif
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static jweak weakRef = 0;
static JavaVM *g_vm = 0;
static jint JNICALL impl_ping(JNIEnv *env, jclass cls, jint x) {
    (void)env; (void)cls;
    return x * 7 + 3;
}

static unsigned char direct_mem[32];

JNIEXPORT jboolean JNICALL Java_JniAdv_weakSetup(JNIEnv *env, jclass cls, jobject o) {
    (void)cls;
    if (weakRef != 0) {
        (*env)->DeleteWeakGlobalRef(env, weakRef);
        weakRef = 0;
    }
    weakRef = (*env)->NewWeakGlobalRef(env, o);
    return weakRef != 0 ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_JniAdv_weakPresent(JNIEnv *env, jclass cls) {
    (void)cls;
    if (weakRef == 0) return JNI_FALSE;
    return (*env)->IsSameObject(env, weakRef, NULL) ? JNI_FALSE : JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_JniAdv_weakTypeIsWeak(JNIEnv *env, jclass cls) {
    (void)cls;
    if (weakRef == 0) return JNI_FALSE;
    return (*env)->GetObjectRefType(env, weakRef) == JNIWeakGlobalRefType ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_JniAdv_weakCleanup(JNIEnv *env, jclass cls) {
    (void)cls;
    if (weakRef != 0) {
        (*env)->DeleteWeakGlobalRef(env, weakRef);
        weakRef = 0;
    }
}

JNIEXPORT jboolean JNICALL Java_JniAdv_refKinds(JNIEnv *env, jclass cls) {
    (void)cls;
    jobject local = (*env)->NewStringUTF(env, "same");
    jobject global = (*env)->NewGlobalRef(env, local);
    if (local == 0 || global == 0) return JNI_FALSE;
    jboolean same = (*env)->IsSameObject(env, local, global);
    jboolean localType = (*env)->GetObjectRefType(env, local) == JNILocalRefType;
    jboolean globalType = (*env)->GetObjectRefType(env, global) == JNIGlobalRefType;
    jobject l2 = (*env)->NewLocalRef(env, global);
    jboolean l2Type = l2 != 0 && (*env)->GetObjectRefType(env, l2) == JNILocalRefType;
    (*env)->DeleteLocalRef(env, local);
    jboolean stillGlobal = (*env)->GetObjectRefType(env, global) == JNIGlobalRefType;
    (*env)->DeleteLocalRef(env, l2);
    jobject l3 = (*env)->NewLocalRef(env, global);
    jboolean same3 = l3 != 0 && (*env)->IsSameObject(env, l3, global);
    (*env)->DeleteLocalRef(env, l3);
    (*env)->DeleteGlobalRef(env, global);
    return same && localType && globalType && l2Type && stillGlobal && same3 ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_JniAdv_frames(JNIEnv *env, jclass cls) {
    (void)cls;
    if ((*env)->EnsureLocalCapacity(env, 64) != 0) return JNI_FALSE;
    if ((*env)->PushLocalFrame(env, 4) != 0) return JNI_FALSE;
    for (int i = 0; i < 40; i++) {
        if ((*env)->NewStringUTF(env, "frame") == 0) return JNI_FALSE;
    }
    jobject kept = (*env)->NewStringUTF(env, "kept");
    jobject result = (*env)->PopLocalFrame(env, kept);
    if (result == 0) return JNI_FALSE;
    jboolean ok = (*env)->GetObjectRefType(env, result) == JNILocalRefType;
    if ((*env)->PushLocalFrame(env, 8) != 0) return JNI_FALSE;
    (*env)->NewStringUTF(env, "discard");
    if ((*env)->PopLocalFrame(env, NULL) != NULL) return JNI_FALSE;
    return ok;
}

JNIEXPORT jint JNICALL Java_JniAdv_criticalWork(JNIEnv *env, jclass cls, jintArray a, jstring s) {
    (void)cls;
    jboolean copy = JNI_TRUE;
    jint *p = (jint *)(*env)->GetPrimitiveArrayCritical(env, a, &copy);
    if (p == 0) return -1;
    jint sum = 0;
    for (int i = 0; i < 4; i++) {
        sum += p[i];
        p[i] += 10;
    }
    (*env)->ReleasePrimitiveArrayCritical(env, a, p, 0);

    jboolean scopy = JNI_TRUE;
    const jchar *c = (*env)->GetStringCritical(env, s, &scopy);
    jint slen = (*env)->GetStringLength(env, s);
    jint rc = 0;
    if (c != 0 && slen >= 2) rc = (jint)c[0] + (jint)c[1];
    (*env)->ReleaseStringCritical(env, s, c);
    return sum + slen * 100 + rc;
}

JNIEXPORT void JNICALL Java_JniAdv_throwExisting(JNIEnv *env, jclass cls, jthrowable t) {
    (void)cls;
    if ((*env)->Throw(env, t) != 0) {
        jclass ex = (*env)->FindClass(env, "java/lang/IllegalStateException");
        (*env)->ThrowNew(env, ex, "throw failed");
    }
}

JNIEXPORT jint JNICALL Java_JniAdv_unregisterPing(JNIEnv *env, jclass cls) {
    (void)cls;
    jclass target = (*env)->FindClass(env, "JniAdv$Unreg");
    if (target == 0) return -1;
    return (*env)->UnregisterNatives(env, target);
}

JNIEXPORT jstring JNICALL Java_JniAdv_reflectionBridge(JNIEnv *env, jclass cls, jobject method, jobject field) {
    jclass mainCls = (*env)->FindClass(env, "JniAdv");
    if (mainCls == 0) return 0;
    jmethodID mid = (*env)->FromReflectedMethod(env, method);
    jfieldID fid = (*env)->FromReflectedField(env, field);
    if (mid == 0 || fid == 0) return (*env)->NewStringUTF(env, "ids=null");
    jint called = (*env)->CallStaticIntMethod(env, mainCls, mid, 6);
    jint cnt = (*env)->GetStaticIntField(env, mainCls, fid);
    jobject mObj = (*env)->ToReflectedMethod(env, mainCls, mid, JNI_TRUE);
    jobject fObj = (*env)->ToReflectedField(env, mainCls, fid, JNI_TRUE);
    jclass methodCls = (*env)->FindClass(env, "java/lang/reflect/Method");
    jclass fieldCls = (*env)->FindClass(env, "java/lang/reflect/Field");
    jboolean mOk = mObj != 0 && (*env)->IsInstanceOf(env, mObj, methodCls);
    jboolean fOk = fObj != 0 && (*env)->IsInstanceOf(env, fObj, fieldCls);
    char buf[128];
    snprintf(buf, sizeof buf, "%d:%d:%d:%d", called, cnt, mOk, fOk);
    return (*env)->NewStringUTF(env, buf);
}

JNIEXPORT jobject JNICALL Java_JniAdv_directWork(JNIEnv *env, jclass cls) {
    (void)cls;
    for (int i = 0; i < 16; i++) direct_mem[i] = (unsigned char)(i + 1);
    return (*env)->NewDirectByteBuffer(env, direct_mem, 16);
}

JNIEXPORT jboolean JNICALL Java_JniAdv_directInfo(JNIEnv *env, jclass cls, jobject b) {
    (void)cls;
    void *addr = (*env)->GetDirectBufferAddress(env, b);
    jlong cap = (*env)->GetDirectBufferCapacity(env, b);
    return addr == (void *)direct_mem && cap == 16 ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL Java_JniAdv_vmInfo(JNIEnv *env, jclass cls) {
    (void)cls;
    JavaVM *vm = 0;
    if ((*env)->GetJavaVM(env, &vm) != 0 || vm == 0) return -1;
    JNIEnv *env2 = 0;
    if ((*vm)->GetEnv(vm, (void **)&env2, JNI_VERSION_1_8) != JNI_OK) return -2;
    if (env2 == 0 || (*env2)->GetVersion(env2) < JNI_VERSION_1_8) return -3;
    if ((*vm)->GetEnv(vm, (void **)&env2, 0x00999999) != JNI_EVERSION) return -4;
    return 1;
}

#ifndef _WIN32
static void *attach_thread(void *arg) {
    (void)arg;
    JNIEnv *env = 0;
    if ((*g_vm)->GetEnv(g_vm, (void **)&env, JNI_VERSION_1_8) != JNI_EDETACHED) return (void *)1;
    if ((*g_vm)->AttachCurrentThread(g_vm, (void **)&env, 0) != JNI_OK || env == 0) return (void *)2;
    jclass cls = (*env)->FindClass(env, "JniAdv");
    if (cls == 0) return (void *)3;
    jstring s = (*env)->NewStringUTF(env, "thread");
    if (s == 0) return (void *)4;
    jfieldID f = (*env)->GetStaticFieldID(env, cls, "counter", "I");
    if (f == 0) return (void *)5;
    if ((*env)->GetStaticIntField(env, cls, f) != 5) return (void *)6;
    if ((*g_vm)->GetEnv(g_vm, (void **)&env, JNI_VERSION_1_8) != JNI_OK) return (void *)7;
    if ((*g_vm)->DetachCurrentThread(g_vm) != JNI_OK) return (void *)8;
    return (void *)11;
}
#endif

JNIEXPORT jint JNICALL Java_JniAdv_threadAttachWork(JNIEnv *env, jclass cls) {
    (void)cls;
#ifdef _WIN32
    return 11;
#else
    if ((*env)->GetJavaVM(env, &g_vm) != 0 || g_vm == 0) return -1;
    pthread_t tid;
    if (pthread_create(&tid, 0, attach_thread, 0) != 0) return -2;
    void *result = 0;
    if (pthread_join(tid, &result) != 0) return -3;
    return (jint)(intptr_t)result;
#endif
}

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *vm, void *reserved) {
    (void)reserved;
    JNIEnv *env = 0;
    if ((*vm)->GetEnv(vm, (void **)&env, JNI_VERSION_1_8) != JNI_OK) return JNI_ERR;
    jclass unreg = (*env)->FindClass(env, "JniAdv$Unreg");
    if (unreg == 0) return JNI_ERR;
    JNINativeMethod methods[] = {
        {"ping", "(I)I", (void *)impl_ping},
    };
    if ((*env)->RegisterNatives(env, unreg, methods, 1) != 0) return JNI_ERR;
    return JNI_VERSION_1_8;
}
`

const jniFailC = `
#include <jni.h>
JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *vm, void *reserved) {
    (void)vm; (void)reserved;
    return JNI_ERR;
}
`

// TestJNIDefineClass exercises JNI DefineClass with named and derived names,
// custom and null loaders, duplicate detection and error paths, comparing the
// result with HotSpot.
func TestJNIDefineClass(t *testing.T) {
	need(t, "clang", "javac", "java")
	jc := buildJC(t)
	root := repoRoot(t)
	tmp := t.TempDir()

	targetSrc := filepath.Join(tmp, "JniTarget.java")
	if err := os.WriteFile(targetSrc, []byte(jniDefTargetJava), 0o644); err != nil {
		t.Fatal(err)
	}
	javaSrc := filepath.Join(tmp, "JniDef.java")
	if err := os.WriteFile(javaSrc, []byte(jniDefJava), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, targetSrc, javaSrc)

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

	ext := ".so"
	cargs := []string{"-shared", "-fPIC"}
	if runtime.GOOS != "windows" {
		cargs = append(cargs, "-pthread")
	}
	if runtime.GOOS == "darwin" {
		ext = ".dylib"
		cargs = []string{"-dynamiclib", "-fPIC", "-pthread"}
	}
	if runtime.GOOS == "windows" {
		ext = ".dll"
	}
	cSrc := filepath.Join(tmp, "jnidef.c")
	if err := os.WriteFile(cSrc, []byte(jniDefC), 0o644); err != nil {
		t.Fatal(err)
	}
	lib := filepath.Join(tmp, "libjnidef"+ext)
	args := append(append([]string{}, cargs...), "-I", include, "-I", platformInclude, cSrc, "-o", lib)
	if r := run(t, root, "clang", args...); r.code != 0 {
		t.Fatalf("compile jnidef: %s", r.err)
	}

	targetClass := filepath.Join(classes, "JniTarget.class")
	want := run(t, root, "java", "-Djava.library.path="+tmp, "-cp", classes, "JniDef", tmp, targetClass)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "jnidef-bin")
	if r := run(t, root, jc, "build", "-release", "8", "-cp", classes, "-main", "JniDef", "-o", bin, classes); r.code != 0 {
		t.Fatalf("jc build: %s\n%s", r.err, r.out)
	}
	got := run(t, tmp, bin, tmp, targetClass)
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s\n--- jc ---\n%s\n--- jc stderr ---\n%s",
			want.out, got.out, got.err)
	}
	if got.code != want.code {
		t.Fatalf("exit code %d, want %d (stderr: %s)", got.code, want.code, got.err)
	}
}

const jniDefTargetJava = `
public class JniTarget {
    public int value() { return 42; }
}
`

const jniDefJava = `
import java.nio.file.Files;
import java.nio.file.Paths;

public class JniDef {
    static class NativeLoader extends ClassLoader {
        NativeLoader() { super(null); }
    }

    static native Class<?> define(String name, byte[] bytes, ClassLoader loader);

    static String probe(Class<?> c, ClassLoader l) throws Exception {
        Object o = c.getDeclaredConstructor().newInstance();
        return c.getName() + ":" + (c.getClassLoader() == l) + ":"
            + c.getMethod("value").invoke(o);
    }

    public static void main(String[] args) throws Exception {
        System.setProperty("java.library.path", args[0]);
        System.loadLibrary("jnidef");
        byte[] bytes = Files.readAllBytes(Paths.get(args[1]));
        NativeLoader l1 = new NativeLoader();
        Class<?> c1 = define("JniTarget", bytes, l1);
        System.out.println("named=" + probe(c1, l1));
        try {
            define("JniTarget", bytes, l1);
            System.out.println("dup=none");
        } catch (Throwable t) {
            System.out.println("dup=" + t.getClass().getSimpleName());
        }
        NativeLoader l2 = new NativeLoader();
        Class<?> c2 = define("JniTarget", bytes, l2);
        System.out.println("distinct=" + (c1 != c2) + ":" + probe(c2, l2));
        NativeLoader l3 = new NativeLoader();
        Class<?> c3 = define(null, bytes, l3);
        System.out.println("derived=" + probe(c3, l3));
        Class<?> c4 = define("JniTarget", bytes, null);
        Object o4 = c4.getDeclaredConstructor().newInstance();
        System.out.println("bootstrap=" + c4.getName() + ":"
            + (c4.getClassLoader() == null) + ":" + c4.getMethod("value").invoke(o4));
        try {
            define("Wrong", bytes, new NativeLoader());
            System.out.println("wrong=none");
        } catch (Throwable t) {
            System.out.println("wrong=" + t.getClass().getSimpleName());
        }
        byte[] bad = bytes.clone();
        bad[0] = 0;
        try {
            define("JniTarget", bad, new NativeLoader());
            System.out.println("bad=none");
        } catch (Throwable t) {
            System.out.println("bad=" + t.getClass().getSimpleName());
        }
    }
}
`

const jniDefC = `
#include <jni.h>
#include <stdlib.h>

JNIEXPORT jclass JNICALL Java_JniDef_define(JNIEnv *env, jclass cls, jstring name,
                                             jbyteArray arr, jobject loader) {
    (void)cls;
    const char *n = name != 0 ? (*env)->GetStringUTFChars(env, name, 0) : 0;
    jsize len = (*env)->GetArrayLength(env, arr);
    jbyte *buf = (jbyte *)malloc(len > 0 ? (size_t)len : 1);
    if (buf == 0) return 0;
    if (len > 0) (*env)->GetByteArrayRegion(env, arr, 0, len, buf);
    jclass r = (*env)->DefineClass(env, n, loader, buf, len);
    free(buf);
    if (n != 0) (*env)->ReleaseStringUTFChars(env, name, n);
    return r;
}
`

// TestJNIInvocationAPI checks the exported JNI_CreateJavaVM,
// JNI_GetCreatedJavaVMs and JNI_GetDefaultJavaVMInitArgs entry points from a
// loaded native library.
func TestJNIInvocationAPI(t *testing.T) {
	if runtime.GOOS != "linux" {
		t.Skip("dlsym export check is Linux-specific")
	}
	need(t, "clang", "javac", "java")
	jc := buildJC(t)
	root := repoRoot(t)
	tmp := t.TempDir()

	javaSrc := filepath.Join(tmp, "JniInv.java")
	if err := os.WriteFile(javaSrc, []byte(jniInvJava), 0o644); err != nil {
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
	platformInclude := filepath.Join(include, "linux")
	if _, err := os.Stat(filepath.Join(include, "jni.h")); err != nil {
		t.Skipf("JDK jni.h not found under %s", include)
	}
	cSrc := filepath.Join(tmp, "jniinv.c")
	if err := os.WriteFile(cSrc, []byte(jniInvC), 0o644); err != nil {
		t.Fatal(err)
	}
	lib := filepath.Join(tmp, "libjniinv.so")
	if r := run(t, root, "clang", "-shared", "-fPIC", "-I", include, "-I", platformInclude,
		cSrc, "-o", lib, "-ldl"); r.code != 0 {
		t.Fatalf("compile jniinv: %s", r.err)
	}

	bin := filepath.Join(tmp, "jniinv-bin")
	if r := run(t, root, jc, "build", "-release", "8", "-o", bin, javaSrc); r.code != 0 {
		t.Fatalf("jc build: %s\n%s", r.err, r.out)
	}
	got := run(t, tmp, bin, tmp)
	if got.code != 0 || got.out != "invoke=42\n" {
		t.Fatalf("invocation API: code=%d out=%q err=%s", got.code, got.out, got.err)
	}
}

const jniInvJava = `
public class JniInv {
    static native int check();
    public static void main(String[] args) {
        System.setProperty("java.library.path", args[0]);
        System.loadLibrary("jniinv");
        System.out.println("invoke=" + check());
    }
}
`

const jniInvC = `
#include <jni.h>
#include <dlfcn.h>
#include <string.h>

typedef jint (JNICALL *create_fn)(JavaVM **, void **, void *);
typedef jint (JNICALL *created_fn)(JavaVM **, jsize, jsize *);
typedef jint (JNICALL *defaults_fn)(void *);

JNIEXPORT jint JNICALL Java_JniInv_check(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    void *self = dlopen(0, RTLD_NOW);
    if (!self) return -6;
    create_fn create = (create_fn)dlsym(self, "JNI_CreateJavaVM");
    created_fn created = (created_fn)dlsym(self, "JNI_GetCreatedJavaVMs");
    defaults_fn defaults = (defaults_fn)dlsym(self, "JNI_GetDefaultJavaVMInitArgs");
    if (!create || !created || !defaults) return -1;
    JavaVMInitArgs init;
    memset(&init, 0, sizeof init);
    init.version = JNI_VERSION_1_8;
    if (defaults(&init) != JNI_OK) return -2;
    JavaVM *vm = 0;
    if (create(&vm, 0, &init) != JNI_OK || vm == 0) return -3;
    JNIEnv *env2 = 0;
    if ((*vm)->GetEnv(vm, (void **)&env2, JNI_VERSION_1_8) != JNI_OK || env2 == 0) return -4;
    JavaVM *vms[2] = {0, 0};
    jsize n = 0;
    if (created(vms, 2, &n) != JNI_OK || n != 1 || vms[0] != vm) return -5;
    return 42;
}
`
