package e2e

import (
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"testing"
)

// TestStaticFieldSlotsCustomLoader checks per-loader static field slots from
// Unsafe, JNI and VarHandle accesses on a class loaded by a custom class loader,
// and verifies dynamically registered JNI natives survive collection.
func TestStaticFieldSlotsCustomLoader(t *testing.T) {
	need(t, "clang", "javac", "java")
	jc := buildJC(t)
	root := repoRoot(t)
	tmp := t.TempDir()

	targetDir := filepath.Join(tmp, "target")
	classes := filepath.Join(tmp, "classes")
	for _, d := range []string{targetDir, classes} {
		if err := os.MkdirAll(d, 0o755); err != nil {
			t.Fatal(err)
		}
	}
	targetSrc := filepath.Join(tmp, "Target.java")
	if err := os.WriteFile(targetSrc, []byte(staticTargetJava), 0o644); err != nil {
		t.Fatal(err)
	}
	mainSrc := filepath.Join(tmp, "Main.java")
	if err := os.WriteFile(mainSrc, []byte(staticSlotsJava), 0o644); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", targetDir, targetSrc)
	targetBytes, err := os.ReadFile(filepath.Join(targetDir, "Target.class"))
	if err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(classes, "Target.class"), targetBytes, 0o644); err != nil {
		t.Fatal(err)
	}
	javac(t, "-cp", classes, "-d", classes, mainSrc)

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

	cSrc := filepath.Join(tmp, "jniroot.c")
	if err := os.WriteFile(cSrc, []byte(staticJniC), 0o644); err != nil {
		t.Fatal(err)
	}
	ext := ".so"
	cargs := []string{"-shared", "-fPIC"}
	if runtime.GOOS == "darwin" {
		ext = ".dylib"
		cargs = []string{"-dynamiclib", "-fPIC"}
	}
	if runtime.GOOS == "windows" {
		ext = ".dll"
	}
	lib := filepath.Join(tmp, "libjniroot"+ext)
	args := append(append([]string{}, cargs...), "-I", include, "-I", platformInclude, cSrc, "-o", lib)
	if r := run(t, root, "clang", args...); r.code != 0 {
		t.Fatalf("compile jniroot: %s", r.err)
	}

	want := run(t, root, "java", "-Djava.library.path="+tmp, "-cp", classes, "Main", targetDir, tmp)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}

	bin := filepath.Join(tmp, "slots-bin")
	if r := run(t, root, jc, "build", "-release", "21", "-cp", classes, "-main", "Main", "-o", bin, classes); r.code != 0 {
		t.Fatalf("jc build: %s\n%s", r.err, r.out)
	}
	got := run(t, tmp, bin, targetDir, tmp)
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s--- jc ---\n%s--- jc stderr ---\n%s",
			want.out, got.out, got.err)
	}
	if got.code != want.code {
		t.Fatalf("exit code %d, want %d (stderr: %s)", got.code, want.code, got.err)
	}
}

const staticTargetJava = `
public class Target {
  public static int value = 7;
  public static long lvalue = 11L;
  public static String label = "init";
  public static native int nativePing(int x);
  public static int read() { return value; }
}
`

const staticSlotsJava = `
import java.lang.reflect.*;
import java.lang.invoke.*;
import java.net.*;
import java.io.*;
import sun.misc.Unsafe;

public class Main {
  static native int getStaticInt(Class<?> cls, String name);
  static native void setStaticInt(Class<?> cls, String name, int value);
  static native void registerPing(Class<?> cls);

  static int readInt(Class<?> c) throws Exception {
    Field f = c.getDeclaredField("value");
    return f.getInt(null);
  }
  static String readLabel(Class<?> c) throws Exception {
    Field f = c.getDeclaredField("label");
    return (String) f.get(null);
  }
  static void gc() {
    for (int i = 0; i < 12; i++) {
      System.gc();
      System.runFinalization();
    }
  }

  public static void main(String[] a) throws Exception {
    System.setProperty("java.library.path", a[1]);
    System.loadLibrary("jniroot");
    URLClassLoader l1 = new URLClassLoader(new URL[]{new File(a[0]).toURI().toURL()}, null);
    URLClassLoader l2 = new URLClassLoader(new URL[]{new File(a[0]).toURI().toURL()}, null);
    Class<?> c1 = l1.loadClass("Target");
    Class<?> c2 = l2.loadClass("Target");
    gc();
    System.out.println("init=" + readInt(c1) + "," + readInt(c2));

    Field uf = Unsafe.class.getDeclaredField("theUnsafe");
    uf.setAccessible(true);
    Unsafe u = (Unsafe)uf.get(null);
    Field vf = c1.getDeclaredField("value");
    long off = u.staticFieldOffset(vf);
    Object base = u.staticFieldBase(vf);
    System.out.println("unsafeRead=" + u.getInt(base, off));
    u.putInt(base, off, 21);
    System.out.println("unsafeSet=" + u.getInt(base, off) + "," + readInt(c1) + "," + readInt(c2));
    u.putIntVolatile(base, off, 22);
    System.out.println("unsafeVol=" + u.getIntVolatile(base, off));
    u.putOrderedInt(base, off, 23);
    System.out.println("unsafeOrdered=" + u.getIntVolatile(base, off));
    gc();
    System.out.println("unsafeAfterGC=" + readInt(c1));

    Field lf = c1.getDeclaredField("label");
    long loff = u.staticFieldOffset(lf);
    Object lbase = u.staticFieldBase(lf);
    System.out.println("unsafeObj=" + u.getObject(lbase, loff));
    u.putObject(lbase, loff, "unsafeLabel");
    System.out.println("unsafeObjSet=" + u.getObject(lbase, loff) + "," + readLabel(c1) + "," + readLabel(c2));

    System.out.println("jniRead=" + getStaticInt(c1, "value"));
    setStaticInt(c1, "value", 34);
    System.out.println("jniSet=" + readInt(c1) + "," + readInt(c2));

    VarHandle vh = MethodHandles.lookup().findStaticVarHandle(c1, "value", int.class);
    System.out.println("vhRead=" + vh.get());
    vh.set(45);
    System.out.println("vhSet=" + vh.get() + "," + readInt(c1) + "," + readInt(c2));
    vh.setVolatile(46);
    System.out.println("vhVol=" + vh.getVolatile() + "," + vh.getAcquire() + "," + vh.getOpaque());
    vh.setRelease(47);
    System.out.println("vhRel=" + vh.getAcquire() + "," + readInt(c1));

    VarHandle lvh = MethodHandles.lookup().findStaticVarHandle(c1, "label", String.class);
    System.out.println("vhObjRead=" + lvh.get());
    lvh.set("vhLabel");
    System.out.println("vhObjSet=" + lvh.get() + "," + readLabel(c1) + "," + readLabel(c2));

    registerPing(c1);
    registerPing(c2);
    gc();
    Method pm1 = c1.getMethod("nativePing", int.class);
    Method pm2 = c2.getMethod("nativePing", int.class);
    System.out.println("ping=" + pm1.invoke(null, 5) + "," + pm2.invoke(null, 6));
    gc();
    System.out.println("ping2=" + pm1.invoke(null, 7));
    l1.close();
    l2.close();
  }
}
`

const staticJniC = `
#include <jni.h>

static jint JNICALL impl_ping(JNIEnv *env, jclass cls, jint x) {
  (void)env; (void)cls;
  return x * 11 + 5;
}
JNIEXPORT jint JNICALL Java_Main_getStaticInt(JNIEnv *env, jclass cls, jclass target, jstring name) {
  (void)cls;
  const char *n = (*env)->GetStringUTFChars(env, name, 0);
  jfieldID f = (*env)->GetStaticFieldID(env, target, n, "I");
  jint v = f == 0 ? -1 : (*env)->GetStaticIntField(env, target, f);
  (*env)->ReleaseStringUTFChars(env, name, n);
  return v;
}
JNIEXPORT void JNICALL Java_Main_setStaticInt(JNIEnv *env, jclass cls, jclass target, jstring name, jint v) {
  (void)cls;
  const char *n = (*env)->GetStringUTFChars(env, name, 0);
  jfieldID f = (*env)->GetStaticFieldID(env, target, n, "I");
  if (f != 0) (*env)->SetStaticIntField(env, target, f, v);
  (*env)->ReleaseStringUTFChars(env, name, n);
}
JNIEXPORT void JNICALL Java_Main_registerPing(JNIEnv *env, jclass cls, jclass target) {
  (void)cls;
  JNINativeMethod m = {"nativePing", "(I)I", (void *)impl_ping};
  (*env)->RegisterNatives(env, target, &m, 1);
}
`
