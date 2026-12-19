#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#if defined(_WIN32) && !defined(_WIN32_WINNT)
#define _WIN32_WINNT 0x0602
#endif
#include "jc_sys.h"
#include "jc_platform.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef JC_NO_GC
#ifndef GC_THREADS
#define GC_THREADS 1
#endif
#include <gc.h>
#endif

#ifdef _WIN32
#include <io.h>
#include <signal.h>
#include <winsock2.h>
#include <windows.h>
#else
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#endif

/* --------------------------------------------------- UTF-8 / UTF-16 */

size_t jc_utf8_to_utf16(const char *src, uint16_t *dst, size_t cap) {
  if (src == NULL) return (size_t)-1;
  size_t out = 0;
  const unsigned char *p = (const unsigned char *)src;
  while (*p != 0) {
    uint32_t cp = 0;
    size_t extra = 0;
    unsigned char c = *p++;
    if (c < 0x80) { cp = c; }
    else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; if (cp < 2) return (size_t)-1; }
    else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
    else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; if (cp > 4) return (size_t)-1; }
    else return (size_t)-1;
    for (size_t i = 0; i < extra; i++) {
      if ((*p & 0xC0) != 0x80) return (size_t)-1;
      cp = (cp << 6) | (uint32_t)(*p++ & 0x3F);
    }
    if ((extra == 1 && cp < 0x80) || (extra == 2 && cp < 0x800) ||
        (extra == 3 && cp < 0x10000)) return (size_t)-1;
    if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return (size_t)-1;
    if (cp <= 0xFFFF) {
      if (dst != NULL && out < cap) dst[out] = (uint16_t)cp;
      out++;
    } else {
      cp -= 0x10000;
      uint16_t hi = (uint16_t)(0xD800 + (cp >> 10));
      uint16_t lo = (uint16_t)(0xDC00 + (cp & 0x3FF));
      if (dst != NULL && out < cap) dst[out] = hi;
      out++;
      if (dst != NULL && out < cap) dst[out] = lo;
      out++;
    }
  }
  if (dst != NULL && out < cap) dst[out] = 0;
  return out;
}

size_t jc_utf16_to_utf8(const uint16_t *src, size_t len, char *dst, size_t cap) {
  if (src == NULL && len != 0) return (size_t)-1;
  size_t out = 0;
  for (size_t i = 0; i < len; i++) {
    uint32_t cp = src[i];
    if (cp >= 0xD800 && cp <= 0xDBFF) {
      if (i + 1 >= len) return (size_t)-1;
      uint32_t lo = src[++i];
      if (lo < 0xDC00 || lo > 0xDFFF) return (size_t)-1;
      cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
      return (size_t)-1;
    }
    unsigned char bytes[4];
    size_t n = 0;
    if (cp < 0x80) { bytes[n++] = (unsigned char)cp; }
    else if (cp < 0x800) {
      bytes[n++] = (unsigned char)(0xC0 | (cp >> 6));
      bytes[n++] = (unsigned char)(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
      bytes[n++] = (unsigned char)(0xE0 | (cp >> 12));
      bytes[n++] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
      bytes[n++] = (unsigned char)(0x80 | (cp & 0x3F));
    } else {
      bytes[n++] = (unsigned char)(0xF0 | (cp >> 18));
      bytes[n++] = (unsigned char)(0x80 | ((cp >> 12) & 0x3F));
      bytes[n++] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
      bytes[n++] = (unsigned char)(0x80 | (cp & 0x3F));
    }
    if (dst != NULL && out + n <= cap) memcpy(dst + out, bytes, n);
    out += n;
  }
  if (dst != NULL && out < cap) dst[out] = '\0';
  return out;
}

uint16_t *jc_utf8_to_utf16_dup(const char *src) {
  size_t n = jc_utf8_to_utf16(src, NULL, 0);
  if (n == (size_t)-1) return NULL;
  uint16_t *out = (uint16_t *)malloc((n + 1) * sizeof(uint16_t));
  if (out == NULL) return NULL;
  if (jc_utf8_to_utf16(src, out, n + 1) != n) {
    free(out);
    return NULL;
  }
  return out;
}

char *jc_utf16_to_utf8_dup(const uint16_t *src, size_t len) {
  size_t n = jc_utf16_to_utf8(src, len, NULL, 0);
  if (n == (size_t)-1) return NULL;
  char *out = (char *)malloc(n + 1);
  if (out == NULL) return NULL;
  if (jc_utf16_to_utf8(src, len, out, n + 1) != n) {
    free(out);
    return NULL;
  }
  return out;
}

FILE *jc_sys_fopen(const char *utf8_path, const char *mode) {
  if (utf8_path == NULL || mode == NULL) return NULL;
#ifdef _WIN32
  uint16_t *wpath = jc_utf8_to_utf16_dup(utf8_path);
  size_t mlen = strlen(mode);
  uint16_t *wmode = (uint16_t *)malloc((mlen + 1) * sizeof(uint16_t));
  if (wpath == NULL || wmode == NULL) {
    free(wpath);
    free(wmode);
    errno = EINVAL;
    return NULL;
  }
  for (size_t i = 0; i <= mlen; i++) wmode[i] = (uint16_t)(unsigned char)mode[i];
  FILE *f = _wfopen((const wchar_t *)wpath, (const wchar_t *)wmode);
  free(wpath);
  free(wmode);
  return f;
#else
  return fopen(utf8_path, mode);
#endif
}

/* ------------------------------------------------------------- errors */

int jc_sys_error(void) {
#ifdef _WIN32
  return (int)GetLastError();
#else
  return errno;
#endif
}

void jc_sys_error_string(int err, char *buf, size_t cap) {
  if (buf == NULL || cap == 0) return;
  buf[0] = '\0';
#ifdef _WIN32
  DWORD flags = FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS;
  DWORD n = FormatMessageA(flags, NULL, (DWORD)err, 0, buf, (DWORD)cap, NULL);
  if (n == 0) snprintf(buf, cap, "Windows error %d", err);
  while (n > 0 && (buf[n - 1] == '\r' || buf[n - 1] == '\n' ||
                   buf[n - 1] == ' ' || buf[n - 1] == '.')) {
    buf[--n] = '\0';
  }
#else
  const char *s = strerror(err);
  if (s == NULL) s = "unknown error";
  snprintf(buf, cap, "%s", s);
#endif
}

int jc_sys_error_interrupted(int err) {
#ifdef _WIN32
  return err == WSAEINTR;
#else
  return err == EINTR;
#endif
}

int jc_sys_error_would_block(int err) {
#ifdef _WIN32
  return err == WSAEWOULDBLOCK || err == WSAEINPROGRESS || err == WSAEALREADY ||
         err == WSAETIMEDOUT || err == ERROR_LOCK_VIOLATION ||
         err == ERROR_IO_PENDING || err == ERROR_SHARING_VIOLATION;
#else
  return err == EAGAIN || err == EWOULDBLOCK || err == EACCES;
#endif
}

/* ------------------------------------------------------ dynamic loading */

static JC_THREAD_LOCAL char g_dl_error[512];
static char *g_dl_dirs[64];
static int g_dl_dir_count;
#ifdef _WIN32
static int g_dl_wide_search;
static HMODULE g_dl_self(void) { return GetModuleHandleW(NULL); }
#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif
static void *jc_dl_open_utf8(const char *path, DWORD flags) {
  uint16_t *wpath = jc_utf8_to_utf16_dup(path);
  if (wpath == NULL) {
    snprintf(g_dl_error, sizeof g_dl_error, "invalid UTF-8 library path");
    return NULL;
  }
  HMODULE h = LoadLibraryExW((const wchar_t *)wpath, NULL, flags);
  if (h == NULL) {
    DWORD e = GetLastError();
    char tmp[384];
    jc_sys_error_string((int)e, tmp, sizeof tmp);
    snprintf(g_dl_error, sizeof g_dl_error, "%s", tmp);
  }
  free(wpath);
  return (void *)h;
}
static int jc_dl_has_sep(const char *path) {
  return path != NULL && (strchr(path, '/') != NULL || strchr(path, '\\') != NULL ||
                          (strlen(path) >= 2 && path[1] == ':'));
}
static void *jc_dl_search_env(const char *name, DWORD flags) {
  static const char *vars[] = {"JC_LIBRARY_PATH", "PATH", NULL};
  for (int v = 0; vars[v] != NULL; v++) {
    const char *p = getenv(vars[v]);
    while (p != NULL && *p != '\0') {
      const char *end = strchr(p, ';');
      size_t len = end != NULL ? (size_t)(end - p) : strlen(p);
      if (len > 0 && len < 4000) {
        char cand[4096];
        memcpy(cand, p, len);
        cand[len] = '\0';
        if (cand[len - 1] != '/' && cand[len - 1] != '\\') {
          cand[len++] = '\\';
          cand[len] = '\0';
        }
        if (strlen(cand) + strlen(name) + 1 < sizeof cand) {
          strcat(cand, name);
          uint16_t *w = jc_utf8_to_utf16_dup(cand);
          if (w != NULL) {
            HMODULE h = LoadLibraryExW((const wchar_t *)w, NULL, flags);
            free(w);
            if (h != NULL) return (void *)h;
          }
        }
      }
      if (end == NULL) break;
      p = end + 1;
    }
  }
  return NULL;
}
#endif

int jc_dl_add_search_dir(const char *dir) {
  if (dir == NULL || dir[0] == '\0') return -1;
  if (g_dl_dir_count >= 64) return -1;
  char *copy = (char *)malloc(strlen(dir) + 1);
  if (copy == NULL) return -1;
  strcpy(copy, dir);
#ifdef _WIN32
  uint16_t *w = jc_utf8_to_utf16_dup(dir);
  if (w != NULL) {
    if (AddDllDirectory((const wchar_t *)w) != NULL) {
      g_dl_wide_search = 1;
      /* Ensure later loads include user directories. */
      SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    }
    free(w);
  }
#endif
  g_dl_dirs[g_dl_dir_count++] = copy;
  return 0;
}

void *jc_dl_open(const char *path) {
  g_dl_error[0] = '\0';
#if defined(JC_RESTRICT_DLOPEN)
  if (path != NULL && path[0] != '\0') {
    snprintf(g_dl_error, sizeof g_dl_error,
             "dynamic loading is restricted on iOS");
    return NULL;
  }
#endif
#ifdef _WIN32
  if (path == NULL) return (void *)g_dl_self();
  DWORD flags = 0;
  if (g_dl_wide_search) {
    flags = LOAD_LIBRARY_SEARCH_DEFAULT_DIRS | LOAD_LIBRARY_SEARCH_USER_DIRS;
  }
  void *h = jc_dl_open_utf8(path, flags);
  if (h != NULL) return h;
  if (!jc_dl_has_sep(path)) {
    /* Try configured application directories and the PATH environment. */
    for (int i = 0; i < g_dl_dir_count; i++) {
      char cand[4096];
      snprintf(cand, sizeof cand, "%s\\%s", g_dl_dirs[i], path);
      h = jc_dl_open_utf8(cand, flags);
      if (h != NULL) return h;
    }
    h = jc_dl_search_env(path, flags);
    if (h != NULL) return h;
  }
  return NULL;
#else
  if (path == NULL) return dlopen(NULL, RTLD_NOW | RTLD_LOCAL);
  void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
  if (h == NULL && strchr(path, '/') == NULL) {
    for (int i = 0; i < g_dl_dir_count; i++) {
      char cand[4096];
      snprintf(cand, sizeof cand, "%s/%s", g_dl_dirs[i], path);
      h = dlopen(cand, RTLD_NOW | RTLD_LOCAL);
      if (h != NULL) return h;
    }
  }
  if (h == NULL) {
    const char *e = dlerror();
    snprintf(g_dl_error, sizeof g_dl_error, "%s", e ? e : "dlopen failed");
  }
  return h;
#endif
}

void *jc_dl_open_search(const char *name) {
  if (name == NULL) return NULL;
  void *h = jc_dl_open(name);
  if (h != NULL) return h;
  const char *base = strrchr(name, '/');
  const char *bs = strrchr(name, '\\');
  if (bs != NULL && (base == NULL || bs > base)) base = bs;
  base = base ? base + 1 : name;
  if (strchr(base, '.') != NULL) return NULL;
  char mapped[1024];
  jc_dl_library_name(name, mapped, sizeof mapped);
  return jc_dl_open(mapped);
}

void *jc_dl_symbol(void *handle, const char *name) {
  if (name == NULL) return NULL;
#ifdef _WIN32
  FARPROC p = GetProcAddress((HMODULE)handle, name);
  if (p == NULL) {
    DWORD e = GetLastError();
    char tmp[384];
    jc_sys_error_string((int)e, tmp, sizeof tmp);
    snprintf(g_dl_error, sizeof g_dl_error, "%s", tmp);
  }
  return (void *)p;
#else
  return dlsym(handle, name);
#endif
}

void *jc_dl_default_symbol(const char *name) {
  if (name == NULL) return NULL;
#ifdef _WIN32
  HMODULE self = g_dl_self();
  if (self != NULL) {
    FARPROC p = GetProcAddress(self, name);
    if (p != NULL) return (void *)p;
    /* MinGW/MSVC x86 cdecl decoration fallback. */
    char decorated[512];
    snprintf(decorated, sizeof decorated, "_%s", name);
    p = GetProcAddress(self, decorated);
    if (p != NULL) return (void *)p;
  }
  return NULL;
#else
  return dlsym(RTLD_DEFAULT, name);
#endif
}

int jc_dl_close(void *handle) {
  if (handle == NULL) return 0;
#ifdef _WIN32
  if (handle == (void *)g_dl_self()) return 0;
  return FreeLibrary((HMODULE)handle) ? 0 : -1;
#else
  return dlclose(handle);
#endif
}

const char *jc_dl_error(void) {
  return g_dl_error;
}

void jc_dl_library_name(const char *base, char *buf, size_t cap) {
  if (base == NULL || buf == NULL || cap == 0) return;
#ifdef _WIN32
  snprintf(buf, cap, "%s.dll", base);
#elif defined(__APPLE__)
  snprintf(buf, cap, "lib%s.dylib", base);
#else
  snprintf(buf, cap, "lib%s.so", base);
#endif
}

/* ----------------------------------------------------------- console */

int jc_console_init(void) {
#ifdef _WIN32
  HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
  DWORD mode = 0;
  if (out != INVALID_HANDLE_VALUE && GetConsoleMode(out, &mode)) {
    SetConsoleMode(out, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
  }
  HANDLE err = GetStdHandle(STD_ERROR_HANDLE);
  if (err != INVALID_HANDLE_VALUE && GetConsoleMode(err, &mode)) {
    SetConsoleMode(err, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
  }
  SetConsoleOutputCP(CP_UTF8);
  SetConsoleCP(CP_UTF8);
  return 0;
#else
  return 0;
#endif
}

int jc_console_is_tty(void) {
#ifdef _WIN32
  return _isatty(_fileno(stdin)) && _isatty(_fileno(stdout));
#else
  return isatty(fileno(stdin)) && isatty(fileno(stdout));
#endif
}

long jc_console_write(const char *utf8, size_t len) {
  if (utf8 == NULL) return -1;
#ifdef _WIN32
  HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
  DWORD mode = 0;
  if (h != INVALID_HANDLE_VALUE && GetConsoleMode(h, &mode)) {
    size_t need = jc_utf8_to_utf16(utf8, NULL, 0);
    if (need == (size_t)-1) return -1;
    if (need == 0) return 0;
    uint16_t *w = (uint16_t *)malloc((need + 1) * sizeof(uint16_t));
    if (w == NULL) return -1;
    jc_utf8_to_utf16(utf8, w, need + 1);
    fflush(stdout);
    DWORD wrote = 0;
    size_t off = 0;
    while (off < need) {
      DWORD chunk = (DWORD)(need - off > 16384 ? 16384 : need - off);
      DWORD n = 0;
      if (!WriteConsoleW(h, (const wchar_t *)w + off, chunk, &n, NULL) || n == 0) break;
      off += n;
    }
    free(w);
    return off == need ? (long)len : -1;
  }
#endif
  size_t n = fwrite(utf8, 1, len, stdout);
  return (long)n;
}

/* ------------------------------------------------------- clocks / sleep */

uint64_t jc_clock_monotonic_ns(void) {
#ifdef _WIN32
  LARGE_INTEGER freq, now;
  QueryPerformanceFrequency(&freq);
  QueryPerformanceCounter(&now);
  if (freq.QuadPart <= 0) return 0;
  uint64_t sec = (uint64_t)(now.QuadPart / freq.QuadPart);
  uint64_t rem = (uint64_t)(now.QuadPart % freq.QuadPart);
  return sec * 1000000000ull + (rem * 1000000000ull) / (uint64_t)freq.QuadPart;
#else
  struct timespec ts;
#ifdef CLOCK_MONOTONIC
  if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
#else
  if (clock_gettime(CLOCK_REALTIME, &ts) == 0) {
#endif
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
  }
  return 0;
#endif
}

uint64_t jc_clock_realtime_ns(void) {
#ifdef _WIN32
  FILETIME ft;
  GetSystemTimeAsFileTime(&ft);
  ULARGE_INTEGER u;
  u.LowPart = ft.dwLowDateTime;
  u.HighPart = ft.dwHighDateTime;
  /* 100ns ticks since 1601-01-01; offset to Unix epoch. */
  return (uint64_t)(u.QuadPart - 116444736000000000ull) * 100ull;
#else
  struct timespec ts;
  if (clock_gettime(CLOCK_REALTIME, &ts) == 0) {
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
  }
  return 0;
#endif
}

void jc_sleep_ns(uint64_t ns) {
  if (ns == 0) return;
#ifdef _WIN32
  uint64_t ms = (ns + 999999ull) / 1000000ull;
  Sleep(ms > 0x7fffffffull ? 0x7fffffff : (DWORD)ms);
#else
  struct timespec req;
  req.tv_sec = (time_t)(ns / 1000000000ull);
  req.tv_nsec = (long)(ns % 1000000000ull);
  while (nanosleep(&req, &req) != 0 && errno == EINTR) {}
#endif
}

/* -------------------------------------------------------------- signals */

typedef struct {
  int number;
  const char *name;
} jc_sig_entry;

static const jc_sig_entry g_sig_table[] = {
#ifdef SIGHUP
  {SIGHUP, "HUP"},
#endif
#ifdef SIGINT
  {SIGINT, "INT"},
#endif
#ifdef SIGQUIT
  {SIGQUIT, "QUIT"},
#endif
#ifdef SIGILL
  {SIGILL, "ILL"},
#endif
#ifdef SIGTRAP
  {SIGTRAP, "TRAP"},
#endif
#ifdef SIGABRT
  {SIGABRT, "ABRT"},
#endif
#ifdef SIGBUS
  {SIGBUS, "BUS"},
#endif
#ifdef SIGFPE
  {SIGFPE, "FPE"},
#endif
#ifdef SIGKILL
  {SIGKILL, "KILL"},
#endif
#ifdef SIGUSR1
  {SIGUSR1, "USR1"},
#endif
#ifdef SIGSEGV
  {SIGSEGV, "SEGV"},
#endif
#ifdef SIGUSR2
  {SIGUSR2, "USR2"},
#endif
#ifdef SIGPIPE
  {SIGPIPE, "PIPE"},
#endif
#ifdef SIGALRM
  {SIGALRM, "ALRM"},
#endif
#ifdef SIGTERM
  {SIGTERM, "TERM"},
#endif
#ifdef SIGSTKFLT
  {SIGSTKFLT, "STKFLT"},
#endif
#ifdef SIGCHLD
  {SIGCHLD, "CHLD"},
#endif
#ifdef SIGCONT
  {SIGCONT, "CONT"},
#endif
#ifdef SIGSTOP
  {SIGSTOP, "STOP"},
#endif
#ifdef SIGTSTP
  {SIGTSTP, "TSTP"},
#endif
#ifdef SIGTTIN
  {SIGTTIN, "TTIN"},
#endif
#ifdef SIGTTOU
  {SIGTTOU, "TTOU"},
#endif
#ifdef SIGURG
  {SIGURG, "URG"},
#endif
#ifdef SIGXCPU
  {SIGXCPU, "XCPU"},
#endif
#ifdef SIGXFSZ
  {SIGXFSZ, "XFSZ"},
#endif
#ifdef SIGVTALRM
  {SIGVTALRM, "VTALRM"},
#endif
#ifdef SIGPROF
  {SIGPROF, "PROF"},
#endif
#ifdef SIGWINCH
  {SIGWINCH, "WINCH"},
#endif
#ifdef SIGIO
  {SIGIO, "IO"},
#endif
#ifdef SIGPWR
  {SIGPWR, "PWR"},
#endif
#ifdef SIGSYS
  {SIGSYS, "SYS"},
#endif
  {0, NULL}
};

int jc_signal_valid(int sig) {
  for (int i = 0; g_sig_table[i].name != NULL; i++) {
    if (g_sig_table[i].number == sig) return 1;
  }
  return 0;
}

const char *jc_signal_name(int sig) {
  for (int i = 0; g_sig_table[i].name != NULL; i++) {
    if (g_sig_table[i].number == sig) return g_sig_table[i].name;
  }
  return NULL;
}

int jc_signal_number(const char *name) {
  if (name == NULL) return -1;
  for (int i = 0; g_sig_table[i].name != NULL; i++) {
    if (strcmp(g_sig_table[i].name, name) == 0) return g_sig_table[i].number;
  }
  return -1;
}

int jc_signal_install(int sig, jc_signal_fn fn) {
  if (!jc_signal_valid(sig)) {
#ifdef _WIN32
    SetLastError(ERROR_INVALID_PARAMETER);
#else
    errno = EINVAL;
#endif
    return -1;
  }
#ifdef _WIN32
  return signal(sig, fn) == SIG_ERR ? -1 : 0;
#else
  struct sigaction sa;
  memset(&sa, 0, sizeof sa);
  sa.sa_handler = fn;
  sigemptyset(&sa.sa_mask);
  sa.sa_flags = SA_RESTART;
  return sigaction(sig, &sa, NULL);
#endif
}

int jc_signal_install_default(int sig) {
  if (!jc_signal_valid(sig)) {
#ifdef _WIN32
    SetLastError(ERROR_INVALID_PARAMETER);
#else
    errno = EINVAL;
#endif
    return -1;
  }
#ifdef _WIN32
  return signal(sig, SIG_DFL) == SIG_ERR ? -1 : 0;
#else
  struct sigaction sa;
  memset(&sa, 0, sizeof sa);
  sa.sa_handler = SIG_DFL;
  sigemptyset(&sa.sa_mask);
  sa.sa_flags = SA_RESTART;
  return sigaction(sig, &sa, NULL);
#endif
}

int jc_signal_ignore(int sig) {
  if (!jc_signal_valid(sig)) {
#ifdef _WIN32
    SetLastError(ERROR_INVALID_PARAMETER);
#else
    errno = EINVAL;
#endif
    return -1;
  }
#ifdef _WIN32
  return signal(sig, SIG_IGN) == SIG_ERR ? -1 : 0;
#else
  struct sigaction sa;
  memset(&sa, 0, sizeof sa);
  sa.sa_handler = SIG_IGN;
  sigemptyset(&sa.sa_mask);
  sa.sa_flags = SA_RESTART;
  return sigaction(sig, &sa, NULL);
#endif
}

int jc_signal_raise(int sig) {
  if (!jc_signal_valid(sig)) {
#ifdef _WIN32
    SetLastError(ERROR_INVALID_PARAMETER);
#else
    errno = EINVAL;
#endif
    return -1;
  }
  return raise(sig);
}

/* -------------------------------------------------------------- timers */

struct jc_os_timer {
  jc_timer_cb cb;
  void *user;
#ifdef _WIN32
  HANDLE timer;
  HANDLE stop_event;
  pthread_t thread;
  int32_t stop;
  volatile int32_t armed;
  volatile uint64_t generation;
#else
  pthread_t thread;
  pthread_mutex_t mu;
  pthread_cond_t cv;
  int32_t stop;
  int32_t armed;
  uint64_t due_ns;
  uint64_t period_ns;
  uint64_t generation;
#endif
};

static int timer_thread_create(pthread_t *tid, void *(*fn)(void *), void *arg) {
#ifndef JC_NO_GC
  return GC_pthread_create(tid, NULL, fn, arg);
#else
  return pthread_create(tid, NULL, fn, arg);
#endif
}

static int timer_thread_join(pthread_t tid) {
#ifndef JC_NO_GC
  return GC_pthread_join(tid, NULL);
#else
  return pthread_join(tid, NULL);
#endif
}

static void *timer_thread(void *arg) {
  jc_os_timer *t = (jc_os_timer *)arg;
#ifdef _WIN32
  for (;;) {
    HANDLE hs[2] = {t->stop_event, t->timer};
    DWORD w = WaitForMultipleObjects(2, hs, FALSE, INFINITE);
    if (w == WAIT_OBJECT_0) break;
    if (w == WAIT_OBJECT_0 + 1) {
      if (t->armed) {
        uint64_t gen = t->generation;
        jc_timer_cb cb = t->cb;
        void *user = t->user;
        if (cb != NULL) cb(user);
        (void)gen;
      }
    }
  }
#else
  pthread_mutex_lock(&t->mu);
  for (;;) {
    while (!t->stop && !t->armed) pthread_cond_wait(&t->cv, &t->mu);
    if (t->stop) break;
    uint64_t now = jc_clock_monotonic_ns();
    if (now < t->due_ns) {
      uint64_t wait_ns = t->due_ns - now;
      struct timespec ts;
      clock_gettime(CLOCK_REALTIME, &ts);
      uint64_t total = (uint64_t)ts.tv_nsec + wait_ns;
      ts.tv_sec += (time_t)(total / 1000000000ull);
      ts.tv_nsec = (long)(total % 1000000000ull);
      pthread_cond_timedwait(&t->cv, &t->mu, &ts);
      continue;
    }
    uint64_t gen = t->generation;
    int32_t periodic = t->period_ns > 0;
    if (periodic) {
      t->due_ns = now + t->period_ns;
    } else {
      t->armed = 0;
    }
    jc_timer_cb cb = t->cb;
    void *user = t->user;
    pthread_mutex_unlock(&t->mu);
    if (cb != NULL) cb(user);
    pthread_mutex_lock(&t->mu);
    if (gen != t->generation) continue;
  }
  pthread_mutex_unlock(&t->mu);
#endif
  return NULL;
}

jc_os_timer *jc_timer_create(jc_timer_cb cb, void *user) {
  jc_os_timer *t = (jc_os_timer *)calloc(1, sizeof *t);
  if (t == NULL) return NULL;
  t->cb = cb;
  t->user = user;
#ifdef _WIN32
  t->timer = CreateWaitableTimerA(NULL, FALSE, NULL);
  t->stop_event = CreateEventA(NULL, TRUE, FALSE, NULL);
  if (t->timer == NULL || t->stop_event == NULL || timer_thread_create(&t->thread, timer_thread, t) != 0) {
    if (t->timer != NULL) CloseHandle(t->timer);
    if (t->stop_event != NULL) CloseHandle(t->stop_event);
    free(t);
    return NULL;
  }
#else
  pthread_mutex_init(&t->mu, NULL);
  pthread_cond_init(&t->cv, NULL);
  if (timer_thread_create(&t->thread, timer_thread, t) != 0) {
    pthread_mutex_destroy(&t->mu);
    pthread_cond_destroy(&t->cv);
    free(t);
    return NULL;
  }
#endif
  return t;
}

int jc_timer_arm(jc_os_timer *t, uint64_t delay_ns, uint64_t period_ns) {
  if (t == NULL) return -1;
#ifdef _WIN32
  CancelWaitableTimer(t->timer);
  LARGE_INTEGER due;
  int64_t ticks = (int64_t)((delay_ns + 99ull) / 100ull);
  due.QuadPart = ticks > 0 ? -ticks : -1;
  LONG period_ms = period_ns == 0 ? 0 : (LONG)((period_ns + 999999ull) / 1000000ull);
  if (period_ms < 0) period_ms = 1;
  if (!SetWaitableTimer(t->timer, &due, period_ms, NULL, NULL, FALSE)) return -1;
  t->generation++;
  t->armed = 1;
  return 0;
#else
  pthread_mutex_lock(&t->mu);
  t->generation++;
  t->due_ns = jc_clock_monotonic_ns() + delay_ns;
  t->period_ns = period_ns;
  t->armed = 1;
  pthread_cond_broadcast(&t->cv);
  pthread_mutex_unlock(&t->mu);
  return 0;
#endif
}

int jc_timer_disarm(jc_os_timer *t) {
  if (t == NULL) return -1;
#ifdef _WIN32
  t->armed = 0;
  t->generation++;
  CancelWaitableTimer(t->timer);
  return 0;
#else
  pthread_mutex_lock(&t->mu);
  t->armed = 0;
  t->generation++;
  pthread_cond_broadcast(&t->cv);
  pthread_mutex_unlock(&t->mu);
  return 0;
#endif
}

void jc_timer_destroy(jc_os_timer *t) {
  if (t == NULL) return;
#ifdef _WIN32
  t->armed = 0;
  SetEvent(t->stop_event);
  timer_thread_join(t->thread);
  CloseHandle(t->timer);
  CloseHandle(t->stop_event);
#else
  pthread_mutex_lock(&t->mu);
  t->stop = 1;
  t->armed = 0;
  pthread_cond_broadcast(&t->cv);
  pthread_mutex_unlock(&t->mu);
  timer_thread_join(t->thread);
  pthread_mutex_destroy(&t->mu);
  pthread_cond_destroy(&t->cv);
#endif
  free(t);
}

/* ---------------------------------------------------------- memory maps */

uint64_t jc_page_size(void) {
#ifdef _WIN32
  SYSTEM_INFO si;
  GetSystemInfo(&si);
  return si.dwPageSize ? (uint64_t)si.dwPageSize : 4096ull;
#else
  long p = sysconf(_SC_PAGESIZE);
  return p > 0 ? (uint64_t)p : 4096ull;
#endif
}

static uint64_t jc_map_granularity(void) {
#ifdef _WIN32
  SYSTEM_INFO si;
  GetSystemInfo(&si);
  return si.dwAllocationGranularity ? (uint64_t)si.dwAllocationGranularity : 65536ull;
#else
  return jc_page_size();
#endif
}

int jc_mmap_file(int fd, uint64_t offset, uint64_t length, int mode, jc_mmap *out) {
  if (out == NULL || length == 0 || fd < 0) {
#ifdef _WIN32
    SetLastError(ERROR_INVALID_PARAMETER);
#else
    errno = EINVAL;
#endif
    return -1;
  }
  memset(out, 0, sizeof *out);
  uint64_t gran = jc_map_granularity();
  uint64_t delta = offset % gran;
  uint64_t map_off = offset - delta;
  uint64_t map_len = delta + length;
#ifdef _WIN32
  HANDLE h = (HANDLE)(intptr_t)_get_osfhandle(fd);
  if (h == INVALID_HANDLE_VALUE) return -1;
  DWORD prot = mode == JC_MMAP_READ ? PAGE_READONLY :
               mode == JC_MMAP_PRIVATE ? PAGE_WRITECOPY : PAGE_READWRITE;
  DWORD access = mode == JC_MMAP_READ ? FILE_MAP_READ :
                 mode == JC_MMAP_PRIVATE ? FILE_MAP_COPY : (FILE_MAP_READ | FILE_MAP_WRITE);
  uint64_t end = map_off + map_len;
  HANDLE mapping = CreateFileMappingA(h, NULL, prot,
                                      (DWORD)(end >> 32), (DWORD)(end & 0xffffffffull), NULL);
  if (mapping == NULL && GetLastError() == ERROR_FILE_INVALID) {
    /* Empty file: mapping a zero-size view is not possible. */
    return -1;
  }
  if (mapping == NULL) return -1;
  void *base = MapViewOfFile(mapping, access,
                             (DWORD)(map_off >> 32), (DWORD)(map_off & 0xffffffffull),
                             (SIZE_T)map_len);
  DWORD map_err = GetLastError();
  CloseHandle(mapping);
  if (base == NULL) {
    SetLastError(map_err);
    return -1;
  }
  out->base = base;
  out->map_len = (size_t)map_len;
  out->data = (uint8_t *)base + delta;
  out->len = length;
  out->fd = fd;
  out->mode = mode;
  return 0;
#else
  int prot = PROT_READ;
  if (mode == JC_MMAP_WRITE || mode == JC_MMAP_PRIVATE) prot |= PROT_WRITE;
  int flags = mode == JC_MMAP_PRIVATE ? MAP_PRIVATE : MAP_SHARED;
  void *base = mmap(NULL, (size_t)map_len, prot, flags, fd, (off_t)map_off);
  if (base == MAP_FAILED) return -1;
  out->base = base;
  out->map_len = (size_t)map_len;
  out->data = (uint8_t *)base + delta;
  out->len = length;
  out->fd = fd;
  out->mode = mode;
  return 0;
#endif
}

int jc_mmap_flush(jc_mmap *m, int sync) {
  if (m == NULL || m->base == NULL) return -1;
#ifdef _WIN32
  if (!FlushViewOfFile(m->base, m->map_len)) return -1;
  if (sync) {
    HANDLE h = (HANDLE)(intptr_t)_get_osfhandle(m->fd);
    if (h != INVALID_HANDLE_VALUE) FlushFileBuffers(h);
  }
  return 0;
#else
  int flags = sync ? MS_SYNC : MS_ASYNC;
  return msync(m->base, m->map_len, flags);
#endif
}

int jc_mmap_unmap(jc_mmap *m) {
  if (m == NULL || m->base == NULL) return 0;
  int rc;
#ifdef _WIN32
  rc = UnmapViewOfFile(m->base) ? 0 : -1;
#else
  rc = munmap(m->base, m->map_len);
#endif
  memset(m, 0, sizeof *m);
  return rc;
}

/* -------------------------------------------------------- file locking */

int jc_file_lock_range(int fd, int64_t start, int64_t length, int shared, int nonblock) {
  if (fd < 0 || start < 0) {
#ifdef _WIN32
    SetLastError(ERROR_INVALID_PARAMETER);
#else
    errno = EINVAL;
#endif
    return -1;
  }
#ifdef _WIN32
  HANDLE h = (HANDLE)(intptr_t)_get_osfhandle(fd);
  if (h == INVALID_HANDLE_VALUE) return -1;
  OVERLAPPED ov;
  memset(&ov, 0, sizeof ov);
  uint64_t off = (uint64_t)start;
  uint64_t len = length > 0 ? (uint64_t)length : (~0ull - off);
  ov.Offset = (DWORD)(off & 0xffffffffull);
  ov.OffsetHigh = (DWORD)(off >> 32);
  DWORD flags = (shared ? 0 : LOCKFILE_EXCLUSIVE_LOCK) |
                (nonblock ? LOCKFILE_FAIL_IMMEDIATELY : 0);
  if (!LockFileEx(h, flags, 0, (DWORD)(len & 0xffffffffull), (DWORD)(len >> 32), &ov)) {
    DWORD e = GetLastError();
    SetLastError(e);
    if (nonblock && (e == ERROR_LOCK_VIOLATION || e == ERROR_IO_PENDING)) return 1;
    return -1;
  }
  return 0;
#else
  struct flock fl;
  memset(&fl, 0, sizeof fl);
  fl.l_type = shared ? F_RDLCK : F_WRLCK;
  fl.l_whence = SEEK_SET;
  fl.l_start = (off_t)start;
  fl.l_len = (off_t)length;
  int cmd;
#if defined(F_OFD_SETLK) && defined(F_OFD_SETLKW)
  cmd = nonblock ? F_OFD_SETLK : F_OFD_SETLKW;
#else
  cmd = nonblock ? F_SETLK : F_SETLKW;
#endif
  for (;;) {
    if (fcntl(fd, cmd, &fl) == 0) return 0;
    int e = errno;
    if (e == EINTR) {
      if (jc_sys_error_interrupted(e) && !nonblock) continue;
    }
    if (nonblock && jc_sys_error_would_block(e)) return 1;
    errno = e;
    return -1;
  }
#endif
}

int jc_file_unlock_range(int fd, int64_t start, int64_t length) {
  if (fd < 0 || start < 0) {
#ifdef _WIN32
    SetLastError(ERROR_INVALID_PARAMETER);
#else
    errno = EINVAL;
#endif
    return -1;
  }
#ifdef _WIN32
  HANDLE h = (HANDLE)(intptr_t)_get_osfhandle(fd);
  if (h == INVALID_HANDLE_VALUE) return -1;
  OVERLAPPED ov;
  memset(&ov, 0, sizeof ov);
  uint64_t off = (uint64_t)start;
  uint64_t len = length > 0 ? (uint64_t)length : (~0ull - off);
  ov.Offset = (DWORD)(off & 0xffffffffull);
  ov.OffsetHigh = (DWORD)(off >> 32);
  return UnlockFileEx(h, 0, (DWORD)(len & 0xffffffffull), (DWORD)(len >> 32), &ov) ? 0 : -1;
#else
  struct flock fl;
  memset(&fl, 0, sizeof fl);
  fl.l_type = F_UNLCK;
  fl.l_whence = SEEK_SET;
  fl.l_start = (off_t)start;
  fl.l_len = (off_t)length;
#if defined(F_OFD_SETLK)
  int cmd = F_OFD_SETLK;
#else
  int cmd = F_SETLK;
#endif
  return fcntl(fd, cmd, &fl);
#endif
}

int jc_file_identity(int fd, uint64_t *id0, uint64_t *id1) {
  if (fd < 0 || id0 == NULL || id1 == NULL) return -1;
#ifdef _WIN32
  HANDLE h = (HANDLE)(intptr_t)_get_osfhandle(fd);
  if (h == INVALID_HANDLE_VALUE) return -1;
  BY_HANDLE_FILE_INFORMATION info;
  if (!GetFileInformationByHandle(h, &info)) return -1;
  *id0 = ((uint64_t)info.dwVolumeSerialNumber << 32) | 0;
  *id1 = ((uint64_t)info.nFileIndexHigh << 32) | info.nFileIndexLow;
  return 0;
#else
  struct stat st;
  if (fstat(fd, &st) != 0) return -1;
  *id0 = (uint64_t)st.st_dev;
  *id1 = (uint64_t)st.st_ino;
  return 0;
#endif
}
