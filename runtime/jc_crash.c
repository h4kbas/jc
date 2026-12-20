/* Fatal-signal crash diagnostics and native stack symbolization.
 *
 * Installs handlers for fatal signals (SIGSEGV/SIGBUS/SIGILL/SIGFPE/SIGABRT)
 * on POSIX targets, writes a HotSpot-style crash report to stderr and to
 * -XX:ErrorFile (default hs_err_pid<pid>.log), and symbolizes the crashing
 * thread's Java frames and native backtrace. */
#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#include "jc.h"
#include "jc_platform.h"

#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
void jc_crash_init(void) {}
#else

#include <fcntl.h>
#include <unistd.h>

#if defined(__has_include)
#if __has_include(<execinfo.h>)
#include <execinfo.h>
#define JC_HAVE_BACKTRACE 1
#endif
#if __has_include(<dlfcn.h>)
#include <dlfcn.h>
#define JC_HAVE_DLADDR 1
#endif
#endif

static volatile int32_t g_crash_in_handler;
static volatile int32_t g_crash_ready;

typedef struct CrashOut {
  int fd;
  size_t n;
  char buf[2048];
} CrashOut;

static void co_flush(CrashOut *o) {
  if (o->fd < 0 || o->n == 0) return;
  size_t off = 0;
  while (off < o->n) {
    ssize_t w = write(o->fd, o->buf + off, o->n - off);
    if (w <= 0) break;
    off += (size_t)w;
  }
  o->n = 0;
}

static void co_putn(CrashOut *o, const char *s, size_t len) {
  if (o->fd < 0) return;
  while (len > 0) {
    size_t room = sizeof o->buf - o->n;
    if (room == 0) {
      co_flush(o);
      room = sizeof o->buf;
    }
    size_t take = len < room ? len : room;
    memcpy(o->buf + o->n, s, take);
    o->n += take;
    s += take;
    len -= take;
  }
}

static void co_puts(CrashOut *o, const char *s) {
  if (s == NULL) s = "(null)";
  co_putn(o, s, strlen(s));
}

static void co_ch(CrashOut *o, char c) { co_putn(o, &c, 1); }

static void co_uint(CrashOut *o, uint64_t v, int base) {
  char b[32];
  static const char hex[] = "0123456789abcdef";
  int n = 0;
  if (v == 0) b[n++] = '0';
  while (v != 0 && n < (int)sizeof b) {
    b[n++] = hex[v % (uint64_t)base];
    v /= (uint64_t)base;
  }
  while (n > 0) co_ch(o, b[--n]);
}

static void co_hex(CrashOut *o, uint64_t v) {
  co_puts(o, "0x");
  co_uint(o, v, 16);
}

typedef struct CrashReport {
  CrashOut err;
  CrashOut file;
  int has_file;
} CrashReport;

static void r_puts(CrashReport *r, const char *s) {
  co_puts(&r->err, s);
  if (r->has_file) co_puts(&r->file, s);
}
static void r_ch(CrashReport *r, char c) {
  co_ch(&r->err, c);
  if (r->has_file) co_ch(&r->file, c);
}
static void r_uint(CrashReport *r, uint64_t v, int base) {
  co_uint(&r->err, v, base);
  if (r->has_file) co_uint(&r->file, v, base);
}
static void r_hex(CrashReport *r, uint64_t v) {
  co_hex(&r->err, v);
  if (r->has_file) co_hex(&r->file, v);
}

static void mangle_class(const char *src, char *out, size_t cap) {
  size_t n = 0;
  if (src != NULL) {
    for (const char *p = src; *p != 0 && n + 1 < cap; p++) {
      char c = *p;
      if (c == '[') c = 'A';
      else if (c == '/' || c == ';' || c == '(' || c == ')' ||
               c == '$' || c == '<' || c == '>' || c == '-') c = '_';
      out[n++] = c;
    }
  }
  out[n] = 0;
}

/* Convert generated AOT method symbols M_<class>__<method>__<desc> into
 * Class.method using the runtime class table to recover dotted class names. */
static void demangle_symbol(const char *sym, char *out, size_t cap) {
  if (sym == NULL || cap == 0) {
    if (cap > 0) out[0] = 0;
    return;
  }
  if (sym[0] == '_' && sym[1] == 'M' && sym[2] == '_') sym++;
  if (strncmp(sym, "M_", 2) != 0) {
    size_t n = strlen(sym);
    if (n >= cap) n = cap - 1;
    memcpy(out, sym, n);
    out[n] = 0;
    return;
  }
  const char *rest = sym + 2;
  const char *d1 = strstr(rest, "__");
  if (d1 == NULL) {
    size_t n = strlen(sym);
    if (n >= cap) n = cap - 1;
    memcpy(out, sym, n);
    out[n] = 0;
    return;
  }
  const char *mstart = d1 + 2;
  const char *d2 = strstr(mstart, "__");
  const char *mend = d2 ? d2 : mstart + strlen(mstart);
  size_t olen = (size_t)(d1 - rest);
  size_t mlen = (size_t)(mend - mstart);
  size_t n = 0;

  char owner_mangled[512];
  if (olen >= sizeof owner_mangled) olen = sizeof owner_mangled - 1;
  memcpy(owner_mangled, rest, olen);
  owner_mangled[olen] = 0;

  int32_t matched = 0;
  int32_t cn = 0;
  jc_class **classes = jc_runtime_class_list(&cn);
  for (int32_t i = 0; classes != NULL && i < cn; i++) {
    if (classes[i] == NULL || classes[i]->name == NULL) continue;
    char m[512];
    mangle_class(classes[i]->name, m, sizeof m);
    if (strcmp(m, owner_mangled) == 0) {
      const char *cnm = classes[i]->name;
      for (size_t j = 0; cnm[j] != 0 && n + 1 < cap; j++)
        out[n++] = cnm[j] == '/' ? '.' : cnm[j];
      matched = 1;
      break;
    }
  }
  if (!matched) {
    for (size_t j = 0; j < olen && n + 1 < cap; j++)
      out[n++] = owner_mangled[j] == '_' ? '.' : owner_mangled[j];
  }
  if (n + 1 < cap) out[n++] = '.';
  if (mlen == 6 && strncmp(mstart, "_init_", 6) == 0) {
    const char *s = "<init>";
    while (*s && n + 1 < cap) out[n++] = *s++;
  } else if (mlen == 8 && strncmp(mstart, "_clinit_", 8) == 0) {
    const char *s = "<clinit>";
    while (*s && n + 1 < cap) out[n++] = *s++;
  } else {
    for (size_t j = 0; j < mlen && n + 1 < cap; j++) out[n++] = mstart[j];
  }
  out[n] = 0;
}

static void crash_path(char *out, size_t cap) {
  const char *tmpl = jc_vm_error_file();
  if (tmpl == NULL || tmpl[0] == 0) tmpl = "hs_err_pid%p.log";
  long pid = (long)getpid();
  size_t n = 0;
  for (const char *p = tmpl; *p != 0 && n + 1 < cap; p++) {
    if (p[0] == '%' && p[1] == 'p') {
      char b[32];
      int m = 0;
      long v = pid;
      if (v == 0) b[m++] = '0';
      while (v > 0 && m < (int)sizeof b) {
        b[m++] = (char)('0' + (v % 10));
        v /= 10;
      }
      while (m > 0 && n + 1 < cap) out[n++] = b[--m];
      p++;
      continue;
    }
    out[n++] = *p;
  }
  out[n] = 0;
}

static void crash_symbolize_frame(CrashReport *r, void *addr) {
  r_puts(r, "C  [");
  r_hex(r, (uint64_t)(uintptr_t)addr);
  r_puts(r, "] ");
#ifdef JC_HAVE_DLADDR
  Dl_info info;
  if (dladdr(addr, &info) != 0 && info.dli_sname != NULL) {
    char dem[768];
    demangle_symbol(info.dli_sname, dem, sizeof dem);
    r_puts(r, dem);
    if (info.dli_fname != NULL) {
      r_puts(r, " [");
      r_puts(r, info.dli_fname);
      r_puts(r, "+");
      r_hex(r, (uint64_t)(uintptr_t)addr - (uint64_t)(uintptr_t)info.dli_fbase);
      r_puts(r, "]");
    }
  } else if (dladdr(addr, &info) != 0 && info.dli_fname != NULL) {
    r_puts(r, info.dli_fname);
    r_puts(r, "+");
    r_hex(r, (uint64_t)(uintptr_t)addr - (uint64_t)(uintptr_t)info.dli_fbase);
  } else
#endif
  {
    r_puts(r, "(unknown)");
  }
  r_puts(r, "\n");
}

static void crash_handler(int sig, siginfo_t *si, void *uc) {
  (void)si;
  (void)uc;
  if (__atomic_exchange_n(&g_crash_in_handler, 1, __ATOMIC_ACQ_REL) != 0) {
    _exit(128 + sig);
  }
  char path[1024];
  crash_path(path, sizeof path);
  int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  CrashReport r;
  memset(&r, 0, sizeof r);
  r.err.fd = 2;
  r.file.fd = fd;
  r.has_file = fd >= 0;

  r_puts(&r, "#\n# A fatal error has been detected by the Java Runtime Environment:\n#\n#  ");
  const char *sname = jc_signal_name(sig);
  r_puts(&r, sname ? sname : "SIG");
  r_puts(&r, " (");
  r_uint(&r, (uint64_t)(unsigned)sig, 10);
  r_puts(&r, ") at pc=");
  r_hex(&r, (uint64_t)(uintptr_t)(si ? si->si_addr : NULL));
  r_puts(&r, ", pid=");
  r_uint(&r, (uint64_t)(unsigned long)getpid(), 10);
  r_puts(&r, "\n#\n# JRE version: OpenJDK 21.0.0 (jc native)\n");
  r_puts(&r, "# Problematic frame:\n# C  jc native runtime\n");
  r_puts(&r, "#\n# Java frames on the crashing thread:\n");

  jc_frame *f = jc_frames_get_current();
  int jf = 0;
  for (; f != NULL; f = f->prev) {
    if (f->cls == NULL || f->method == NULL) continue;
    r_puts(&r, "J  ");
    /* Dotted class name directly to both streams. */
    for (const char *p = f->cls; *p != 0; p++) {
      char c = *p == '/' ? '.' : *p;
      r_ch(&r, c);
    }
    r_ch(&r, '.');
    r_puts(&r, f->method);
    r_ch(&r, '(');
    r_puts(&r, f->file && f->file[0] ? f->file : "Unknown Source");
    if (f->line > 0) {
      r_ch(&r, ':');
      r_uint(&r, (uint64_t)f->line, 10);
    }
    r_puts(&r, ")\n");
    jf++;
  }
  if (jf == 0) r_puts(&r, "(no Java frames)\n");

  r_puts(&r, "#\n# Native frames (symbolized):\n");
#ifdef JC_HAVE_BACKTRACE
  void *frames[64];
  int nf = backtrace(frames, 64);
  for (int i = 0; i < nf; i++) crash_symbolize_frame(&r, frames[i]);
#else
  r_puts(&r, "(native backtrace unavailable on this target)\n");
#endif
  r_puts(&r, "#\n# An error report file with more information is saved as:\n# ");
  r_puts(&r, fd >= 0 ? path : "(could not create error file)");
  r_puts(&r, "\n#\n# If you would like to submit a bug report, please include this file.\n");

  co_flush(&r.err);
  if (r.has_file) {
    co_flush(&r.file);
    close(fd);
  }

  struct sigaction sa;
  memset(&sa, 0, sizeof sa);
  sa.sa_handler = SIG_DFL;
  sigemptyset(&sa.sa_mask);
  sigaction(sig, &sa, NULL);
  raise(sig);
  _exit(128 + sig);
}

void jc_crash_init(void) {
  if (__atomic_exchange_n(&g_crash_ready, 1, __ATOMIC_ACQ_REL) != 0) return;
  /* Warm up the unwinder before installing handlers so the first backtrace
     does not need to load helper libraries from inside the signal handler. */
#ifdef JC_HAVE_BACKTRACE
  void *warm[4];
  (void)backtrace(warm, 4);
#endif
  static char altstack[128 * 1024] __attribute__((aligned(16)));
  stack_t ss;
  memset(&ss, 0, sizeof ss);
  ss.ss_sp = altstack;
  ss.ss_size = sizeof altstack;
  sigaltstack(&ss, NULL);

  static const int sigs[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT};
  struct sigaction sa;
  memset(&sa, 0, sizeof sa);
  sa.sa_sigaction = crash_handler;
  sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
  sigemptyset(&sa.sa_mask);
  for (size_t i = 0; i < sizeof(sigs) / sizeof(sigs[0]); i++)
    sigaction(sigs[i], &sa, NULL);
}

#endif
