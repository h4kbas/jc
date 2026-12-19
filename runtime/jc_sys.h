/* Per-platform syscall layer: dynamic loading, signals, timers, memory
 * mapping and file locking.  Every operation has a POSIX implementation
 * (Linux/macOS/FreeBSD/musl) and a Win32 implementation (x64/arm64). */
#ifndef JC_SYS_H
#define JC_SYS_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* UTF-8 <-> UTF-16 code-unit conversion used for Windows wide APIs.
 * Returns the number of output units/bytes needed excluding the NUL
 * terminator, or (size_t)-1 on malformed input.  When dst is non-NULL and
 * cap is large enough, writes a NUL-terminated string. */
size_t jc_utf8_to_utf16(const char *src, uint16_t *dst, size_t cap);
size_t jc_utf16_to_utf8(const uint16_t *src, size_t len, char *dst, size_t cap);
/* malloc-backed convenience wrappers (caller frees). */
uint16_t *jc_utf8_to_utf16_dup(const char *src);
char *jc_utf16_to_utf8_dup(const uint16_t *src, size_t len);

/* Opens a UTF-8 path with the platform's native wide/ANSI API. */
FILE *jc_sys_fopen(const char *utf8_path, const char *mode);

/* Last OS error (errno on POSIX, GetLastError on Windows). */
int jc_sys_error(void);
/* Fills buf with a human-readable description of err. */
void jc_sys_error_string(int err, char *buf, size_t cap);
int jc_sys_error_interrupted(int err);
int jc_sys_error_would_block(int err);

/* Dynamic loading.  jc_dl_open(NULL) opens the current process image. */
void *jc_dl_open(const char *path);
void *jc_dl_symbol(void *handle, const char *name);
void *jc_dl_default_symbol(const char *name);
int jc_dl_close(void *handle);
const char *jc_dl_error(void);
void jc_dl_library_name(const char *base, char *buf, size_t cap);
/* Windows DLL search path controls (no-ops on POSIX where the loader owns
 * the search order).  jc_dl_add_search_dir adds an application directory
 * consulted by subsequent loads; jc_dl_open_search also tries the platform
 * mapped library filename when no extension is supplied. */
int jc_dl_add_search_dir(const char *dir);
void *jc_dl_open_search(const char *name);

/* Console setup and UTF-8 output.  On Windows configures UTF-8 console code
 * pages and VT processing; jc_console_write emits UTF-16 through
 * WriteConsoleW on a console and falls back to raw UTF-8 on redirected pipes. */
int jc_console_init(void);
int jc_console_is_tty(void);
long jc_console_write(const char *utf8, size_t len);

/* Clocks and sleeping. */
uint64_t jc_clock_monotonic_ns(void);
uint64_t jc_clock_realtime_ns(void);
void jc_sleep_ns(uint64_t ns);

/* Signals. */
typedef void (*jc_signal_fn)(int);
int jc_signal_install(int sig, jc_signal_fn fn);
int jc_signal_install_default(int sig);
int jc_signal_ignore(int sig);
int jc_signal_raise(int sig);
int jc_signal_valid(int sig);
int jc_signal_number(const char *name);
const char *jc_signal_name(int sig);

/* One-shot / periodic OS timers.  The callback runs on a timer thread. */
typedef struct jc_os_timer jc_os_timer;
typedef void (*jc_timer_cb)(void *user);
jc_os_timer *jc_timer_create(jc_timer_cb cb, void *user);
int jc_timer_arm(jc_os_timer *t, uint64_t delay_ns, uint64_t period_ns);
int jc_timer_disarm(jc_os_timer *t);
void jc_timer_destroy(jc_os_timer *t);

/* Memory-mapped files. */
#define JC_MMAP_READ 0
#define JC_MMAP_WRITE 1
#define JC_MMAP_PRIVATE 2

typedef struct jc_mmap {
  void *base;
  size_t map_len;
  void *data;
  uint64_t len;
  int fd;
  int mode;
} jc_mmap;

uint64_t jc_page_size(void);
int jc_mmap_file(int fd, uint64_t offset, uint64_t length, int mode, jc_mmap *out);
int jc_mmap_flush(jc_mmap *m, int sync);
int jc_mmap_unmap(jc_mmap *m);

/* File byte-range locking.  Returns 0 on success, 1 when a non-blocking
 * request conflicts with an existing lock, -1 on error.  length 0 means
 * "to end of file" (POSIX) / max range (Windows). */
int jc_file_lock_range(int fd, int64_t start, int64_t length, int shared, int nonblock);
int jc_file_unlock_range(int fd, int64_t start, int64_t length);
int jc_file_identity(int fd, uint64_t *id0, uint64_t *id1);

#ifdef __cplusplus
}
#endif

#endif
