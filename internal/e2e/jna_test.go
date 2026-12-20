package e2e

import (
	"os"
	"path/filepath"
	"runtime"
	"strings"
	"testing"
)

// TestJNA exercises com.sun.jna NativeLibrary/Function direct calls, dynamic
// interface mapping via Native.load, Pointer/Memory, primitive arrays and the
// by-reference wrappers against a real shared library, comparing with HotSpot.
func TestJNA(t *testing.T) {
	need(t, "clang", "javac", "java")
	jc := buildJC(t)
	root := repoRoot(t)
	jnaJar, err := filepath.Abs(filepath.Join(root, "testdata/jars/jna-5.14.0.jar"))
	if err != nil {
		t.Fatal(err)
	}
	if _, err := os.Stat(jnaJar); err != nil {
		t.Skipf("missing %s; run scripts/fetch-test-jars.sh", jnaJar)
	}
	tmp := t.TempDir()

	libSrc := filepath.Join(tmp, "jnatest.c")
	if err := os.WriteFile(libSrc, []byte(jnaTestC), 0o644); err != nil {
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
	lib := filepath.Join(tmp, "libjnatest"+ext)
	args = append(args, libSrc, "-o", lib)
	if r := run(t, root, "clang", args...); r.code != 0 {
		t.Fatalf("compile JNA test library: %s", r.err)
	}

	libSrcJava := filepath.Join(tmp, "CLib.java")
	mainSrc := filepath.Join(tmp, "JnaTest.java")
	if err := os.WriteFile(libSrcJava, []byte(jnaCLibJava), 0o644); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(mainSrc, []byte(jnaTestJava), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-cp", jnaJar, "-d", classes, libSrcJava, mainSrc)

	want := run(t, tmp, "java", "-cp", jnaJar+string(os.PathListSeparator)+classes, "JnaTest", lib)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "jnatest-bin")
	cp := classes + string(os.PathListSeparator) + jnaJar
	if r := run(t, root, jc, "build", "-release", "8", "-cp", cp, "-o", bin, mainSrc); r.code != 0 {
		t.Fatalf("jc build: %s\n%s", r.err, r.out)
	}
	got := run(t, tmp, bin, lib)
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s\n--- jc ---\n%s\n--- jc stderr ---\n%s",
			want.out, got.out, got.err)
	}
	if got.code != want.code {
		t.Fatalf("exit code %d, want %d (stderr: %s)", got.code, want.code, got.err)
	}
	if !strings.Contains(got.out, "fn=5") {
		t.Fatalf("JNA Function path did not run:\n%s", got.out)
	}
}

const jnaTestC = `
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

int jna_add(int a, int b) { return a + b; }
long jna_mix(long a, double d, const char *s) {
    return a + (long)(d * 100) + (long)strlen(s);
}
double jna_mul(double a, double b) { return a * b; }
const char *jna_greeting(const char *name) {
    static char buf[128];
    snprintf(buf, sizeof buf, "hi %s", name);
    return buf;
}
int jna_ptr_read(const int *p) { return *p; }
void jna_ptr_write(int *p, int v) { *p = v; }
int jna_out_param(int *out) { *out = 77; return 5; }
int jna_make_buffer(void **out) {
    int *p = (int *)malloc(16);
    p[0] = 42;
    p[1] = 99;
    *out = p;
    return 0;
}
void jna_free_buffer(void *p) { free(p); }
long jna_sum_bytes(const unsigned char *b, int n) {
    long s = 0;
    for (int i = 0; i < n; i++) s += b[i];
    return s;
}
`

const jnaCLibJava = `
import com.sun.jna.*;
import com.sun.jna.ptr.*;

public interface CLib extends Library {
    int jna_add(int a, int b);
    long jna_mix(long a, double d, String s);
    double jna_mul(double a, double b);
    String jna_greeting(String name);
    int jna_ptr_read(Pointer p);
    void jna_ptr_write(Pointer p, int v);
    int jna_out_param(IntByReference ref);
    int jna_make_buffer(PointerByReference out);
    void jna_free_buffer(Pointer p);
    long jna_sum_bytes(byte[] b, int n);
    int no_such_symbol_xyz();
}
`

const jnaTestJava = `
import com.sun.jna.*;
import com.sun.jna.ptr.*;

public class JnaTest {
    public static void main(String[] args) {
        CLib lib = Native.load(args[0], CLib.class);
        System.out.println("add=" + lib.jna_add(20, 22));
        System.out.println("mix=" + lib.jna_mix(10L, 2.5, "abc"));
        System.out.println("mul=" + lib.jna_mul(1.5, 4.0));
        System.out.println("greet=" + lib.jna_greeting("jc"));

        Memory m = new Memory(32);
        m.setInt(0, 1234);
        System.out.println("ptr=" + m.getInt(0) + "," + lib.jna_ptr_read(m));
        lib.jna_ptr_write(m, 5678);
        System.out.println("write=" + m.getInt(0));
        m.setLong(8, 1234567890123L);
        System.out.println("long=" + m.getLong(8));
        System.out.println("memory=" + m.size() + ":" + m.valid());
        m.close();
        System.out.println("closed=" + m.valid());

        Memory held = new Memory(16);
        held.setInt(0, 0x5a5a);
        for (int i = 0; i < 10; i++) {
            System.gc();
            System.runFinalization();
        }
        System.out.println("held=" + held.getInt(0) + ":" + held.valid());
        held = null;
        for (int i = 0; i < 32; i++) {
            Memory junk = new Memory(4096);
            junk.setInt(0, i);
            if ((i & 1) == 0) junk.close();
            junk = null;
            System.gc();
            System.runFinalization();
        }
        System.out.println("finalizerLoop=ok");

        byte[] data = {1, 2, 3, 4, 5};
        System.out.println("bytes=" + lib.jna_sum_bytes(data, data.length));
        LongByReference lr = new LongByReference(9L);
        System.out.println("lref=" + lr.getValue());
        lr.setValue(11L);
        System.out.println("lref2=" + lr.getValue());
        IntByReference ref = new IntByReference(0);
        int rc = lib.jna_out_param(ref);
        System.out.println("ref=" + rc + ":" + ref.getValue());

        PointerByReference out = new PointerByReference();
        lib.jna_make_buffer(out);
        Pointer p = out.getValue();
        System.out.println("out=" + p.getInt(0) + ":" + p.getInt(4));
        lib.jna_free_buffer(p);

        NativeLibrary nl = NativeLibrary.getInstance(args[0]);
        Function f = nl.getFunction("jna_add");
        System.out.println("fn=" + f.invokeInt(new Object[]{Integer.valueOf(2), Integer.valueOf(3)}));
        System.out.println("fnName=" + f.getName());
        Function greeting = nl.getFunction("jna_greeting");
        System.out.println("fnStr=" + greeting.invokeString(new Object[]{"jna"}, false));
        Function mul = nl.getFunction("jna_mul");
        System.out.println("fnDbl=" + mul.invokeDouble(new Object[]{Double.valueOf(2.5), Double.valueOf(4.0)}));
        Function mallocFn = NativeLibrary.getProcess().getFunction("malloc");
        Pointer buf = mallocFn.invokePointer(new Object[]{Integer.valueOf(16)});
        buf.setInt(0, 4321);
        System.out.println("process=" + buf.getInt(0));

        boolean proxyToString = false;
        try {
            String text = lib.toString();
            proxyToString = text != null
                && text.startsWith("Proxy interface to Native Library <")
                && text.endsWith(">");
        } catch (Throwable t) {
            proxyToString = false;
        }
        System.out.println("proxyToString=" + proxyToString);
        System.out.println("proxyEquals=" + (lib.equals(lib) ? "self" : "bad")
            + ":" + (lib.equals("other") ? "bad" : "other"));
        System.out.println("proxyHashStable=" + (lib.hashCode() == lib.hashCode()));

        String missingLib = "";
        try {
            Native.load("definitely_not_a_library_xyz", CLib.class);
        } catch (Throwable t) {
            missingLib = t.getClass().getName();
        }
        System.out.println("missingLib=" + missingLib);

        String missingSym = "";
        try {
            NativeLibrary.getInstance("c").getFunction("no_such_symbol_xyz");
        } catch (Throwable t) {
            missingSym = t.getClass().getName();
        }
        System.out.println("missingSym=" + missingSym);

        String missingProxySym = "";
        try {
            lib.no_such_symbol_xyz();
        } catch (Throwable t) {
            missingProxySym = t.getClass().getName();
        }
        System.out.println("missingProxySym=" + missingProxySym);

        String negMem = "";
        try {
            new Memory(-1);
        } catch (Throwable t) {
            negMem = t.getClass().getName();
        }
        System.out.println("negMem=" + negMem);

        String zeroMem = "";
        try {
            new Memory(0);
        } catch (Throwable t) {
            zeroMem = t.getClass().getName();
        }
        System.out.println("zeroMem=" + zeroMem);

        Memory bounds = new Memory(4);
        String oobGet = "";
        try {
            bounds.getInt(8);
        } catch (Throwable t) {
            oobGet = t.getClass().getName();
        }
        System.out.println("oobGet=" + oobGet);

        String oobNegOff = "";
        try {
            bounds.getInt(-1);
        } catch (Throwable t) {
            oobNegOff = t.getClass().getName();
        }
        System.out.println("oobNegOff=" + oobNegOff);

        String oobSet = "";
        try {
            bounds.setLong(0, 1L);
        } catch (Throwable t) {
            oobSet = t.getClass().getName();
        }
        System.out.println("oobSet=" + oobSet);
        bounds.close();
    }
}
`
