package e2e

import (
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strings"
	"testing"
)

const windowsHelpersCHarness = `
#include "jc_sys.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { \
  fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)

int main(int argc, char **argv) {
  CHECK(argc >= 2);
  /* UTF-8 <-> UTF-16 including BMP and supplementary planes. */
  const char *src = "a\xC3\xA9\xF0\x9F\x98\x80";
  uint16_t wide[32];
  size_t wn = jc_utf8_to_utf16(src, wide, 32);
  CHECK(wn == 4);
  CHECK(wide[0] == 'a' && wide[1] == 0x00E9 && wide[2] == 0xD83D && wide[3] == 0xDE00);
  char utf8[32];
  size_t bn = jc_utf16_to_utf8(wide, wn, utf8, sizeof utf8);
  CHECK(bn == strlen(src) && strcmp(utf8, src) == 0);
  CHECK(jc_utf8_to_utf16("\xFF", NULL, 0) == (size_t)-1);
  uint16_t lone = 0xD800;
  CHECK(jc_utf16_to_utf8(&lone, 1, NULL, 0) == (size_t)-1);

  /* Allocated round-trip used by Windows wide-path/command-line code. */
  uint16_t *dup = jc_utf8_to_utf16_dup(src);
  CHECK(dup != NULL);
  char *back = jc_utf16_to_utf8_dup(dup, wn);
  CHECK(back != NULL && strcmp(back, src) == 0);
  free(dup);
  free(back);

  /* UTF-8 path open wrapper used for Windows wide file APIs. */
  FILE *f = jc_sys_fopen(argv[1], "wb");
  CHECK(f != NULL);
  CHECK(fwrite("ok", 1, 2, f) == 2);
  fclose(f);
  f = jc_sys_fopen(argv[1], "rb");
  CHECK(f != NULL);
  char buf[4] = {0};
  CHECK(fread(buf, 1, 2, f) == 2 && strcmp(buf, "ok") == 0);
  fclose(f);

  CHECK(jc_console_init() == 0);
  CHECK(jc_console_write("", 0) == 0);
  fprintf(stderr, "WIN HELPERS OK\n");
  return 0;
}
`

func TestWindowsPlatformHelpersC(t *testing.T) {
	if runtime.GOOS == "windows" {
		t.Skip("POSIX C harness")
	}
	cc := "cc"
	if _, err := exec.LookPath(cc); err != nil {
		cc = "clang"
		if _, err := exec.LookPath(cc); err != nil {
			t.Skip("no C compiler")
		}
	}
	root := repoRoot(t)
	tmp := t.TempDir()
	harness := filepath.Join(tmp, "win_helpers.c")
	if err := os.WriteFile(harness, []byte(windowsHelpersCHarness), 0o644); err != nil {
		t.Fatal(err)
	}
	bin := filepath.Join(tmp, "win_helpers")
	args := []string{"-DJC_NO_GC", "-I" + filepath.Join(root, "runtime"), harness,
		filepath.Join(root, "runtime", "jc_sys.c"), "-lpthread"}
	if runtime.GOOS != "darwin" {
		args = append(args, "-ldl")
	}
	args = append(args, "-o", bin)
	if r := run(t, "", cc, args...); r.code != 0 {
		t.Fatalf("compile Windows helper harness: %s", r.err)
	}
	data := filepath.Join(tmp, "wide-path.txt")
	got := run(t, "", bin, data)
	if got.code != 0 || !strings.Contains(got.err, "WIN HELPERS OK") {
		t.Fatalf("Windows helper harness failed: code=%d\nstdout:\n%s\nstderr:\n%s", got.code, got.out, got.err)
	}
}

// TestWindowsPlatformCrossSurface checks the Windows platform-specific surface
// compiles for both Windows targets and carries SEH unwind metadata, TLS, and
// the wide-path/DLL-search/JNI invocation exports.
func TestWindowsPlatformCrossSurface(t *testing.T) {
	if _, err := exec.LookPath("zig"); err != nil {
		t.Skip("zig not available")
	}
	if _, err := exec.LookPath("llvm-objdump"); err != nil {
		t.Skip("llvm-objdump not available")
	}
	root := repoRoot(t)
	tmp := t.TempDir()
	for _, target := range []string{"x86_64-windows-gnu", "aarch64-windows-gnu"} {
		sysObj := filepath.Join(tmp, target+"-sys.o")
		r := run(t, root, "zig", "cc", "-target", target, "-O2", "-funwind-tables",
			"-DJC_NO_GC", "-c", filepath.Join(root, "runtime", "jc_sys.c"),
			"-I"+filepath.Join(root, "runtime"), "-o", sysObj)
		if r.code != 0 {
			t.Fatalf("compile jc_sys.c for %s: %s", target, r.err)
		}
		hdr := run(t, "", "llvm-objdump", "-h", sysObj)
		if hdr.code != 0 {
			t.Fatalf("objdump %s: %s", target, hdr.err)
		}
		for _, section := range []string{".pdata", ".xdata", ".tls"} {
			if !strings.Contains(hdr.out, section) {
				t.Fatalf("%s jc_sys.o missing %s section:\n%s", target, section, hdr.out)
			}
		}
		syms := run(t, "", "llvm-objdump", "-t", sysObj)
		if syms.code != 0 {
			t.Fatalf("objdump symbols %s: %s", target, syms.err)
		}
		for _, sym := range []string{"jc_utf8_to_utf16", "jc_sys_fopen", "jc_dl_add_search_dir", "jc_console_write"} {
			if !strings.Contains(syms.out, sym) {
				t.Fatalf("%s jc_sys.o missing symbol %s", target, sym)
			}
		}

		jniObj := filepath.Join(tmp, target+"-jni.o")
		r = run(t, root, "zig", "cc", "-target", target, "-O2", "-funwind-tables",
			"-DJC_NO_GC", "-c", filepath.Join(root, "runtime", "jc_jni.c"),
			"-I"+filepath.Join(root, "runtime"), "-o", jniObj)
		if r.code != 0 {
			t.Fatalf("compile jc_jni.c for %s: %s", target, r.err)
		}
		jsyms := run(t, "", "llvm-objdump", "-t", jniObj)
		if jsyms.code != 0 {
			t.Fatalf("objdump jni symbols %s: %s", target, jsyms.err)
		}
		for _, sym := range []string{"JNI_CreateJavaVM", "JNI_GetDefaultJavaVMInitArgs", "JNI_GetCreatedJavaVMs"} {
			if !strings.Contains(jsyms.out, sym) {
				t.Fatalf("%s jc_jni.o missing exported symbol %s", target, sym)
			}
		}
	}
}
