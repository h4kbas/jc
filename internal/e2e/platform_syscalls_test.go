package e2e

import (
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strings"
	"testing"
)

const platformSyscallsCHarness = `
#include "jc_sys.h"

#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(x) do { if (!(x)) { \
  fprintf(stderr, "FAIL %s:%d: %s (err=%d)\n", __FILE__, __LINE__, #x, jc_sys_error()); \
  return 1; } } while (0)

static volatile sig_atomic_t got_signal;

static void on_signal(int sig) { got_signal = sig; }

static volatile int timer_hits;
static void on_timer(void *user) {
  (void)user;
  __atomic_add_fetch(&timer_hits, 1, __ATOMIC_SEQ_CST);
}

typedef struct {
  pthread_mutex_t mu;
  pthread_cond_t cv;
  int ready;
  int release;
  int result;
} lock_ctx;

static void *lock_waiter(void *arg) {
  lock_ctx *c = (lock_ctx *)arg;
  pthread_mutex_lock(&c->mu);
  c->ready = 1;
  pthread_cond_broadcast(&c->cv);
  while (!c->release) pthread_cond_wait(&c->cv, &c->mu);
  pthread_mutex_unlock(&c->mu);
  return NULL;
}

int main(int argc, char **argv) {
  if (argc < 3) return 2;
  const char *libpath = argv[1];
  const char *filepath = argv[2];

  /* Dynamic loading. */
  void *lib = jc_dl_open(libpath);
  CHECK(lib != 0);
  typedef int (*probe_fn)(int);
  probe_fn probe = (probe_fn)jc_dl_symbol(lib, "jc_sys_probe");
  CHECK(probe != 0);
  CHECK(probe(41) == 42);
  CHECK(jc_dl_close(lib) == 0);

  /* Signals. */
  got_signal = 0;
  CHECK(jc_signal_install(SIGUSR1, on_signal) == 0);
  CHECK(jc_signal_raise(SIGUSR1) == 0);
  CHECK(got_signal == SIGUSR1);
  CHECK(jc_signal_number("USR1") == SIGUSR1);
  CHECK(strcmp(jc_signal_name(SIGUSR1), "USR1") == 0);
  CHECK(jc_signal_ignore(SIGUSR1) == 0);
  CHECK(jc_signal_install_default(SIGUSR1) == 0);

  /* One-shot timer. */
  timer_hits = 0;
  jc_os_timer *t = jc_timer_create(on_timer, NULL);
  CHECK(t != 0);
  CHECK(jc_timer_arm(t, 15000000ull, 0) == 0);
  for (int i = 0; i < 200 && __atomic_load_n(&timer_hits, __ATOMIC_SEQ_CST) == 0; i++) {
    jc_sleep_ns(1000000ull);
  }
  CHECK(__atomic_load_n(&timer_hits, __ATOMIC_SEQ_CST) == 1);
  jc_timer_destroy(t);

  /* Monotonic clock advances across a sleep. */
  uint64_t t0 = jc_clock_monotonic_ns();
  jc_sleep_ns(2000000ull);
  CHECK(jc_clock_monotonic_ns() > t0);

  /* mmap read/write/private and flush. */
  int fd = open(filepath, O_RDWR | O_CREAT | O_TRUNC, 0666);
  CHECK(fd >= 0);
  const char *initial = "abcdefgh";
  CHECK(write(fd, initial, 8) == 8);
  jc_mmap ro;
  CHECK(jc_mmap_file(fd, 0, 8, JC_MMAP_READ, &ro) == 0);
  CHECK(memcmp(ro.data, "abcdefgh", 8) == 0);
  CHECK(jc_mmap_unmap(&ro) == 0);

  jc_mmap rw;
  CHECK(jc_mmap_file(fd, 0, 8, JC_MMAP_WRITE, &rw) == 0);
  memcpy((char *)rw.data + 2, "ZZ", 2);
  CHECK(jc_mmap_flush(&rw, 1) == 0);
  CHECK(jc_mmap_unmap(&rw) == 0);
  char buf[9];
  memset(buf, 0, sizeof buf);
  CHECK(pread(fd, buf, 8, 0) == 8);
  CHECK(memcmp(buf, "abZZefgh", 8) == 0);

  jc_mmap priv;
  CHECK(jc_mmap_file(fd, 0, 4, JC_MMAP_READ, &priv) == 0);
  CHECK(memcmp(priv.data, "abZZ", 4) == 0);
  CHECK(jc_mmap_unmap(&priv) == 0);

  /* File locks across two open descriptions. */
  int fd2 = open(filepath, O_RDWR);
  CHECK(fd2 >= 0);
  CHECK(jc_file_lock_range(fd, 0, 4, 0, 1) == 0);
  CHECK(jc_file_lock_range(fd2, 0, 4, 0, 1) == 1);
  CHECK(jc_file_unlock_range(fd, 0, 4) == 0);
  CHECK(jc_file_lock_range(fd2, 0, 4, 0, 1) == 0);
  uint64_t id0 = 0, id1 = 0;
  CHECK(jc_file_identity(fd, &id0, &id1) == 0);
  CHECK(jc_file_unlock_range(fd2, 0, 4) == 0);
  close(fd2);
  close(fd);

  fprintf(stderr, "SYS OK\n");
  return 0;
}
`

func writeProbeLibrary(t *testing.T, dir string) (src, lib string) {
	t.Helper()
	src = filepath.Join(dir, "probe.c")
	if err := os.WriteFile(src, []byte("int jc_sys_probe(int x) { return x + 1; }\n"), 0o644); err != nil {
		t.Fatal(err)
	}
	cc := "cc"
	if _, err := exec.LookPath(cc); err != nil {
		cc = "clang"
	}
	lib = filepath.Join(dir, "libjc_sys_probe.so")
	args := []string{"-shared", "-fPIC", src, "-o", lib}
	if runtime.GOOS == "darwin" {
		lib = filepath.Join(dir, "libjc_sys_probe.dylib")
		args = []string{"-dynamiclib", "-fPIC", src, "-o", lib}
	}
	if r := run(t, "", cc, args...); r.code != 0 {
		t.Fatalf("build probe library failed: %s", r.err)
	}
	return src, lib
}

func TestPlatformSyscallsC(t *testing.T) {
	if runtime.GOOS == "windows" {
		t.Skip("POSIX syscall harness")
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
	_, lib := writeProbeLibrary(t, tmp)
	harness := filepath.Join(tmp, "sys_harness.c")
	if err := os.WriteFile(harness, []byte(platformSyscallsCHarness), 0o644); err != nil {
		t.Fatal(err)
	}
	bin := filepath.Join(tmp, "sys_harness")
	args := []string{"-DJC_NO_GC", "-I" + filepath.Join(root, "runtime"), harness,
		filepath.Join(root, "runtime", "jc_sys.c"), "-lpthread", "-ldl", "-o", bin}
	r := run(t, "", cc, args...)
	if r.code != 0 {
		t.Fatalf("compile syscall harness: %s", r.err)
	}
	dataFile := filepath.Join(tmp, "mapped.bin")
	got := run(t, "", bin, lib, dataFile)
	if got.code != 0 || !strings.Contains(got.err, "SYS OK") {
		t.Fatalf("syscall harness failed: code=%d\nstdout:\n%s\nstderr:\n%s", got.code, got.out, got.err)
	}
}

// TestWindowsSEHTLS checks that the Windows runtime object carries SEH unwind
// metadata (.pdata/.xdata) and native TLS (.tls) when cross-compiled with zig.
func TestWindowsSEHTLS(t *testing.T) {
	if _, err := exec.LookPath("zig"); err != nil {
		t.Skip("zig not available")
	}
	if _, err := exec.LookPath("llvm-objdump"); err != nil {
		t.Skip("llvm-objdump not available")
	}
	root := repoRoot(t)
	tmp := t.TempDir()
	for _, target := range []string{"x86_64-windows-gnu", "aarch64-windows-gnu"} {
		obj := filepath.Join(tmp, target+".o")
		r := run(t, root, "zig", "cc", "-target", target, "-O2", "-funwind-tables",
			"-DJC_NO_GC", "-c", filepath.Join(root, "runtime", "jc_sys.c"),
			"-I"+filepath.Join(root, "runtime"), "-o", obj)
		if r.code != 0 {
			t.Fatalf("compile %s: %s", target, r.err)
		}
		hdr := run(t, "", "llvm-objdump", "-h", obj)
		if hdr.code != 0 {
			t.Fatalf("objdump %s: %s", target, hdr.err)
		}
		for _, section := range []string{".pdata", ".xdata", ".tls"} {
			if !strings.Contains(hdr.out, section) {
				t.Fatalf("%s object missing %s section:\n%s", target, section, hdr.out)
			}
		}
	}
}
