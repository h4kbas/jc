package e2e

import (
	"os"
	"path/filepath"
	"runtime"
	"testing"
)

// TestForeignFunctionMemory exercises java.lang.foreign descriptors (including
// void), symbol downcalls, no-symbol handle reuse across target addresses, and
// x86_64 SysV upcall stubs against a real shared library.
func TestForeignFunctionMemory(t *testing.T) {
	need(t, "clang", "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javaSrc := filepath.Join(tmp, "FfmTest.java")
	if err := os.WriteFile(javaSrc, []byte(ffmTestJava), 0o644); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "21", "--enable-preview", "-d", classes, javaSrc)

	cSrc := filepath.Join(tmp, "ffmtest.c")
	if err := os.WriteFile(cSrc, []byte(ffmTestC), 0o644); err != nil {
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
	lib := filepath.Join(tmp, "libffmtest"+ext)
	cargs = append(cargs, cSrc, "-o", lib)
	if r := run(t, "", "clang", cargs...); r.code != 0 {
		t.Fatalf("compile FFM library: %s", r.err)
	}

	mode := "skip"
	if runtime.GOARCH == "amd64" && runtime.GOOS != "windows" {
		mode = "upcall"
	}
	want := run(t, "", "java", "--enable-preview", "-cp", classes, "FfmTest", lib, mode)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}

	bin := filepath.Join(tmp, "ffmtest")
	if r := run(t, "", jc, "build", "-release", "21", "--enable-preview",
		"-cp", classes, "-o", bin, javaSrc); r.code != 0 {
		t.Fatalf("jc build: %s\n%s", r.err, r.out)
	}
	got := run(t, tmp, bin, lib, mode)
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s\n--- jc ---\n%s\n--- jc stderr ---\n%s",
			want.out, got.out, got.err)
	}
	if got.code != want.code {
		t.Fatalf("exit code %d, want %d (stderr: %s)", got.code, want.code, got.err)
	}
}

const ffmTestJava = `
import java.lang.foreign.*;
import java.lang.invoke.*;

public class FfmTest {
    static int cb(int a, int b) { return a * 10 + b; }

    public static void main(String[] args) throws Throwable {
        String libPath = args[0];
        boolean testUpcall = args.length > 1 && args[1].equals("upcall");
        Linker linker = Linker.nativeLinker();
        try (Arena arena = Arena.ofConfined()) {
            SymbolLookup lib = SymbolLookup.libraryLookup(libPath, arena);

            boolean ofNullNpe = false;
            try {
                FunctionDescriptor.of(null, ValueLayout.JAVA_INT);
            } catch (NullPointerException e) {
                ofNullNpe = true;
            }
            System.out.println("ofNullNpe=" + ofNullNpe);

            FunctionDescriptor voidDesc = FunctionDescriptor.ofVoid(ValueLayout.JAVA_INT);
            System.out.println("ofVoid=" + voidDesc.returnLayout().isPresent());
            MethodHandle record = linker.downcallHandle(
                lib.find("record").orElseThrow(), voidDesc);
            record.invokeExact(41);
            FunctionDescriptor getDesc = FunctionDescriptor.of(ValueLayout.JAVA_INT);
            MethodHandle getRec = linker.downcallHandle(
                lib.find("get_recorded").orElseThrow(), getDesc);
            System.out.println("voidCall=" + (int) getRec.invokeExact());

            FunctionDescriptor binDesc = FunctionDescriptor.of(
                ValueLayout.JAVA_INT, ValueLayout.JAVA_INT, ValueLayout.JAVA_INT);
            MethodHandle add = linker.downcallHandle(
                lib.find("add").orElseThrow(), binDesc);
            System.out.println("downcall=" + (int) add.invokeExact(20, 22));

            FunctionDescriptor unary = FunctionDescriptor.of(
                ValueLayout.JAVA_INT, ValueLayout.JAVA_INT);
            MethodHandle adaptive = linker.downcallHandle(unary);
            MemorySegment twiceSeg = lib.find("twice").orElseThrow();
            MemorySegment negSeg = lib.find("negate").orElseThrow();
            int r1 = (int) adaptive.invokeExact(twiceSeg, 7);
            int r2 = (int) adaptive.invokeExact(negSeg, 7);
            int r3 = (int) adaptive.invokeExact(twiceSeg, 8);
            System.out.println("adaptive=" + r1 + "," + r2 + "," + r3);

            if (testUpcall) {
                MethodHandle cbH = MethodHandles.lookup().findStatic(FfmTest.class, "cb",
                    MethodType.methodType(int.class, int.class, int.class));
                FunctionDescriptor cbDesc = FunctionDescriptor.of(ValueLayout.JAVA_INT,
                    ValueLayout.JAVA_INT, ValueLayout.JAVA_INT);
                MemorySegment stub = linker.upcallStub(cbH, cbDesc, arena);
                System.gc();
                System.runFinalization();
                System.gc();
                FunctionDescriptor applyDesc = FunctionDescriptor.of(ValueLayout.JAVA_INT,
                    ValueLayout.ADDRESS, ValueLayout.JAVA_INT, ValueLayout.JAVA_INT);
                MethodHandle apply = linker.downcallHandle(
                    lib.find("apply").orElseThrow(), applyDesc);
                System.out.println("upcall=" + (int) apply.invokeExact(stub, 6, 7));
                System.gc();
                System.runFinalization();
                System.out.println("upcallAfterGC=" + (int) apply.invokeExact(stub, 4, 5));

                SymbolLookup glib = SymbolLookup.libraryLookup(libPath, Arena.global());
                MethodHandle apply2 = linker.downcallHandle(
                    glib.find("apply").orElseThrow(), applyDesc);
                Arena tmp = Arena.ofConfined();
                MemorySegment stub2 = linker.upcallStub(cbH, cbDesc, tmp);
                System.gc();
                System.runFinalization();
                int before = (int) apply2.invokeExact(stub2, 2, 3);
                tmp.close();
                String after;
                try {
                    int z = (int) apply2.invokeExact(stub2, 2, 3);
                    after = "ok:" + z;
                } catch (Throwable t) {
                    after = t.getClass().getSimpleName();
                }
                System.out.println("upcallClose=" + before + "," + after);
            } else {
                System.out.println("upcall=skip");
            }
        }
    }
}
`

const ffmTestC = `
#include <stdint.h>

static int32_t recorded;

int32_t add(int32_t a, int32_t b) { return a + b; }
int32_t twice(int32_t x) { return x * 2; }
int32_t negate(int32_t x) { return -x; }
void record(int32_t x) { recorded = x; }
int32_t get_recorded(void) { return recorded; }
int32_t apply(int32_t (*cb)(int32_t, int32_t), int32_t a, int32_t b) {
    return cb(a, b);
}
`
