package e2e

import (
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"testing"
)

// TestNioDirectBufferDifferential compares ByteBuffer.allocateDirect behavior
// against HotSpot: isDirect/hasArray/array, JNI address/capacity, and get/put
// sharing the direct memory.
func TestNioDirectBufferDifferential(t *testing.T) {
	need(t, "clang", "javac", "java")
	jc := buildJC(t)
	root := repoRoot(t)
	tmp := t.TempDir()

	javaSrc := filepath.Join(tmp, "DirectBufferDiff.java")
	if err := os.WriteFile(javaSrc, []byte(directBufferJava), 0o644); err != nil {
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

	cSrc := filepath.Join(tmp, "directbuf.c")
	if err := os.WriteFile(cSrc, []byte(directBufferC), 0o644); err != nil {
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
	lib := filepath.Join(tmp, "libdirectbuf"+ext)
	args = append(args, "-I", include, "-I", platformInclude, cSrc, "-o", lib)
	if r := run(t, root, "clang", args...); r.code != 0 {
		t.Fatalf("compile JNI library: %s", r.err)
	}

	want := run(t, root, "java", "-Djava.library.path="+tmp, "-cp", classes, "DirectBufferDiff", tmp)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "directbuf-bin")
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

const directBufferJava = `
import java.nio.Buffer;
import java.nio.ByteBuffer;

public class DirectBufferDiff {
    static native long address(ByteBuffer b);
    static native long capacity(ByteBuffer b);
    static native int poke(ByteBuffer b, int idx, int val);
    static native int peek(ByteBuffer b, int idx);

    interface Body { void run() throws Exception; }
    static void probe(String name, Body b) {
        try { b.run(); System.out.println(name + "=ok"); }
        catch (Throwable e) { System.out.println(name + "=" + e.getClass().getName()); }
    }

    public static void main(String[] args) throws Exception {
        System.setProperty("java.library.path", args[0]);
        System.loadLibrary("directbuf");

        ByteBuffer direct = ByteBuffer.allocateDirect(16);
        ByteBuffer heap = ByteBuffer.allocate(16);
        Buffer directAsBuffer = direct;

        System.out.println("direct=" + direct.isDirect() + ":" + direct.hasArray()
            + ":" + direct.capacity() + ":" + direct.remaining());
        System.out.println("bufferDirect=" + directAsBuffer.isDirect());
        System.out.println("heap=" + heap.isDirect() + ":" + heap.hasArray()
            + ":" + heap.capacity() + ":" + heap.array().length + ":" + heap.arrayOffset());
        System.out.println("jniDirect=" + (address(direct) != 0) + ":" + capacity(direct));
        System.out.println("jniHeap=" + (address(heap) != 0) + ":" + capacity(heap));

        System.out.println("zero=" + direct.get(0));
        System.out.println("poke=" + poke(direct, 2, 42) + ":" + direct.get(2));
        direct.put(3, (byte) 11);
        System.out.println("peek=" + peek(direct, 3) + ":" + direct.get(3));

        ByteBuffer seq = ByteBuffer.allocateDirect(16);
        seq.put((byte) 1);
        seq.put((byte) 2);
        seq.putShort((short) 0x0304);
        seq.putInt(0x05060708);
        seq.flip();
        System.out.println("seq=" + seq.get() + ":" + seq.get() + ":" + seq.getShort()
            + ":" + seq.getInt() + ":" + seq.remaining());

        byte[] backing = new byte[]{1, 2, 3};
        ByteBuffer wrapped = ByteBuffer.wrap(backing);
        System.out.println("wrap=" + wrapped.isDirect() + ":" + wrapped.hasArray()
            + ":" + (wrapped.array() == backing) + ":" + wrapped.arrayOffset());

        probe("directArray", () -> { direct.array(); });
        probe("directArrayOffset", () -> { direct.arrayOffset(); });
        probe("directCapacityNeg", () -> { ByteBuffer.allocateDirect(-1); });
    }
}
`

const directBufferC = `
#include <jni.h>
#include <stdint.h>

static void *buf_addr(JNIEnv *env, jobject b) {
    return (*env)->GetDirectBufferAddress(env, b);
}

JNIEXPORT jlong JNICALL Java_DirectBufferDiff_address(JNIEnv *env, jclass cls, jobject b) {
    (void)cls;
    return (jlong)(intptr_t)buf_addr(env, b);
}

JNIEXPORT jlong JNICALL Java_DirectBufferDiff_capacity(JNIEnv *env, jclass cls, jobject b) {
    (void)cls;
    return (jlong)(*env)->GetDirectBufferCapacity(env, b);
}

JNIEXPORT jint JNICALL Java_DirectBufferDiff_poke(JNIEnv *env, jclass cls, jobject b, jint idx, jint val) {
    (void)cls;
    unsigned char *p = (unsigned char *)buf_addr(env, b);
    jlong cap = (jlong)(*env)->GetDirectBufferCapacity(env, b);
    if (p == 0 || idx < 0 || (jlong)idx >= cap) return -1;
    p[idx] = (unsigned char)val;
    return 1;
}

JNIEXPORT jint JNICALL Java_DirectBufferDiff_peek(JNIEnv *env, jclass cls, jobject b, jint idx) {
    (void)cls;
    unsigned char *p = (unsigned char *)buf_addr(env, b);
    jlong cap = (jlong)(*env)->GetDirectBufferCapacity(env, b);
    if (p == 0 || idx < 0 || (jlong)idx >= cap) return -1;
    return p[idx];
}
`
