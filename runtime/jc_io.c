/* java.io file system, streams and text formatting for jc compiled programs. */
#include "jc.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#ifdef _WIN32
#include <direct.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

/* ------------------------------------------------------------------ helpers */

static jc_string *S(int64_t v) { return (jc_string *)(intptr_t)v; }

static int64_t str_new(const char *bytes, int32_t len) {
  return jc_string_from_utf8(bytes, len);
}

static int64_t str_cstr(const char *bytes) { return str_new(bytes, (int32_t)strlen(bytes)); }

/* cstr converts a Java string to a NUL terminated UTF-8 buffer. */
static char *cstr(int64_t s) {
  if (s == 0) return NULL;
  jc_string *str = S(s);
  size_t cap = (size_t)str->length * 3 + 1;
  char *out = (char *)GC_MALLOC(cap);
  size_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < str->length) {
      uint32_t lo = str->chars[i + 1];
      if (lo >= 0xDC00 && lo <= 0xDFFF) {
        c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00);
        i++;
      }
    }
    if (c < 0x80) {
      out[n++] = (char)c;
    } else if (c < 0x800) {
      out[n++] = (char)(0xC0 | (c >> 6));
      out[n++] = (char)(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
      out[n++] = (char)(0xE0 | (c >> 12));
      out[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
      out[n++] = (char)(0x80 | (c & 0x3F));
    } else {
      out[n++] = (char)(0xF0 | (c >> 18));
      out[n++] = (char)(0x80 | ((c >> 12) & 0x3F));
      out[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
      out[n++] = (char)(0x80 | (c & 0x3F));
    }
  }
  out[n] = '\0';
  return out;
}

static void throw_io(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/io/IOException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static jc_array *A(int64_t v) { return (jc_array *)(intptr_t)v; }

/* doubles cross the ABI as raw IEEE-754 bits in an i64. */
static void format_fixed(char *out, size_t n, double d, int prec);

static double bits_to_double(int64_t bits) {
  double d;
  memcpy(&d, &bits, sizeof d);
  return d;
}

/* -------------------------------------------------------------- java.io.File */

#define FILE_PATH(o) (*(int64_t *)((char *)(intptr_t)(o) + 8))

static int64_t file_path(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t p = FILE_PATH(o);
  if (p == 0) jc_throw_null();
  return p;
}

void jc_file_init_str(int64_t o, int64_t path) {
  if (path == 0) jc_throw_null();
  FILE_PATH(o) = path;
}

void jc_file_init_parent(int64_t o, int64_t parent, int64_t child) {
  jc_file_init_parent_str(o, parent == 0 ? 0 : file_path(parent), child);
}

void jc_file_init_parent_str(int64_t o, int64_t parentPath, int64_t child) {
  if (child == 0) jc_throw_null();
  if (parentPath == 0) {
    FILE_PATH(o) = child;
    return;
  }
  char *p = cstr(parentPath);
  char *c = cstr(child);
  size_t n = strlen(p) + strlen(c) + 2;
  char *joined = (char *)GC_MALLOC(n);
  snprintf(joined, n, "%s/%s", p, c);
  FILE_PATH(o) = str_cstr(joined);
}

static char *abs_path(int64_t path) {
  char *p = cstr(path);
  if (p[0] == '/') return p;
  char cwd[4096];
  if (getcwd(cwd, sizeof cwd) == NULL) return p;
  size_t n = strlen(cwd) + strlen(p) + 2;
  char *out = (char *)GC_MALLOC(n);
  snprintf(out, n, "%s/%s", cwd, p);
  return out;
}

int64_t jc_file_getPath(int64_t o) { return file_path(o); }

int64_t jc_file_toString(int64_t o) { return file_path(o); }

int64_t jc_file_getName(int64_t o) {
  char *p = cstr(file_path(o));
  size_t n = strlen(p);
  while (n > 1 && p[n - 1] == '/') p[--n] = '\0';
  char *slash = strrchr(p, '/');
  return str_cstr(slash != NULL ? slash + 1 : p);
}

int64_t jc_file_getParent(int64_t o) {
  char *p = cstr(file_path(o));
  size_t n = strlen(p);
  while (n > 1 && p[n - 1] == '/') p[--n] = '\0';
  char *slash = strrchr(p, '/');
  if (slash == NULL) return 0;
  if (slash == p) return str_cstr("/");
  *slash = '\0';
  return str_cstr(p);
}

int64_t jc_file_getParentFile(int64_t o) {
  int64_t parent = jc_file_getParent(o);
  if (parent == 0) return 0;
  jc_class *k = jc_class_for_name("java/io/File");
  int64_t f = (int64_t)(intptr_t)jc_alloc(k);
  jc_file_init_str(f, parent);
  return f;
}

static int64_t file_wrap(int64_t path) {
  jc_class *k = jc_class_for_name("java/io/File");
  int64_t f = (int64_t)(intptr_t)jc_alloc(k);
  jc_file_init_str(f, path);
  return f;
}

int64_t jc_file_getAbsolutePath(int64_t o) {
  char *p = abs_path(file_path(o));
  return str_cstr(p);
}

int64_t jc_file_getCanonicalPath(int64_t o) {
  char *p = abs_path(file_path(o));
#ifndef _WIN32
  char resolved[4096];
  if (realpath(p, resolved) != NULL) return str_cstr(resolved);
#endif
  return str_cstr(p);
}

int64_t jc_file_getAbsoluteFile(int64_t o) { return file_wrap(jc_file_getAbsolutePath(o)); }

int64_t jc_file_getCanonicalFile(int64_t o) { return file_wrap(jc_file_getCanonicalPath(o)); }

int32_t jc_file_exists(int64_t o) {
  struct stat st;
  return stat(cstr(file_path(o)), &st) == 0;
}

int32_t jc_file_isFile(int64_t o) {
  struct stat st;
  return stat(cstr(file_path(o)), &st) == 0 && S_ISREG(st.st_mode);
}

int32_t jc_file_isDirectory(int64_t o) {
  struct stat st;
  return stat(cstr(file_path(o)), &st) == 0 && S_ISDIR(st.st_mode);
}

int32_t jc_file_isHidden(int64_t o) {
  int64_t name = jc_file_getName(o);
  char *p = cstr(name);
  return p[0] == '.';
}

int32_t jc_file_canRead(int64_t o) { return access(cstr(file_path(o)), R_OK) == 0; }
int32_t jc_file_canWrite(int64_t o) { return access(cstr(file_path(o)), W_OK) == 0; }
int32_t jc_file_canExecute(int64_t o) { return access(cstr(file_path(o)), X_OK) == 0; }

int64_t jc_file_length(int64_t o) {
  struct stat st;
  if (stat(cstr(file_path(o)), &st) != 0) return 0;
  return (int64_t)st.st_size;
}

int64_t jc_file_lastModified(int64_t o) {
  struct stat st;
  if (stat(cstr(file_path(o)), &st) != 0) return 0;
  return (int64_t)st.st_mtime * 1000;
}

int32_t jc_file_setLastModified(int64_t o, int64_t t) {
  struct stat st;
  const char *p = cstr(file_path(o));
  if (stat(p, &st) != 0) return 0;
#ifndef _WIN32
  struct timespec ts[2];
  ts[0].tv_sec = 0;
  ts[0].tv_nsec = UTIME_OMIT;
  ts[1].tv_sec = (time_t)(t / 1000);
  ts[1].tv_nsec = (long)((t % 1000) * 1000000L);
  return utimensat(AT_FDCWD, p, ts, 0) == 0;
#else
  (void)t;
  return 0;
#endif
}

/* make_dir hides the mkdir/_mkdir difference between POSIX and Windows. */
static int make_dir(const char *p) {
#ifdef _WIN32
  return _mkdir(p);
#else
  return mkdir(p, 0777);
#endif
}

int32_t jc_file_mkdir(int64_t o) { return make_dir(cstr(file_path(o))) == 0; }

int32_t jc_file_mkdirs(int64_t o) {
  char *p = cstr(file_path(o));
  size_t n = strlen(p);
  for (size_t i = 1; i <= n; i++) {
    if (p[i] == '/' || p[i] == '\0') {
      char saved = p[i];
      p[i] = '\0';
      if (make_dir(p) != 0 && errno != EEXIST) {
        p[i] = saved;
        return 0;
      }
      p[i] = saved;
    }
  }
  return 1;
}

int32_t jc_file_delete(int64_t o) {
  char *p = cstr(file_path(o));
  struct stat st;
  if (stat(p, &st) == 0 && S_ISDIR(st.st_mode)) return rmdir(p) == 0;
  return unlink(p) == 0;
}

int32_t jc_file_createNewFile(int64_t o) {
  FILE *f = fopen(cstr(file_path(o)), "rb");
  if (f != NULL) {
    fclose(f);
    return 0;
  }
  f = fopen(cstr(file_path(o)), "wb");
  if (f == NULL) return 0;
  fclose(f);
  return 1;
}

void jc_file_deleteOnExit(int64_t o) { (void)o; }

static int cmp_names(const void *a, const void *b) {
  return strcmp(*(const char *const *)a, *(const char *const *)b);
}

/* list_names returns the sorted entry names of a directory, or NULL. */
static char **list_names(int64_t o, int32_t *count) {
  DIR *d = opendir(cstr(file_path(o)));
  *count = 0;
  if (d == NULL) return NULL;
  size_t cap = 16, n = 0;
  char **names = (char **)GC_MALLOC(cap * sizeof(char *));
  struct dirent *e;
  while ((e = readdir(d)) != NULL) {
    if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
    if (n == cap) {
      cap *= 2;
      char **grown = (char **)GC_MALLOC(cap * sizeof(char *));
      memcpy(grown, names, n * sizeof(char *));
      names = grown;
    }
    size_t len = strlen(e->d_name);
    char *copy = (char *)GC_MALLOC(len + 1);
    memcpy(copy, e->d_name, len + 1);
    names[n++] = copy;
  }
  closedir(d);
  if (n > 1) qsort(names, n, sizeof(char *), cmp_names);
  *count = (int32_t)n;
  return names;
}

int64_t jc_file_list(int64_t o) {
  int32_t count = 0;
  char **names = list_names(o, &count);
  if (names == NULL) return 0;
  jc_class *k = jc_class_for_name("[Ljava/lang/String;");
  jc_array *arr = (jc_array *)jc_newarray(k, count, 8);
  int64_t *elems = (int64_t *)arr->data;
  for (int32_t i = 0; i < count; i++) elems[i] = (int64_t)(intptr_t)str_cstr(names[i]);
  return (int64_t)(intptr_t)arr;
}

int64_t jc_file_listFiles(int64_t o) {
  int32_t count = 0;
  char **names = list_names(o, &count);
  if (names == NULL) return 0;
  jc_class *k = jc_class_for_name("[Ljava/io/File;");
  jc_array *arr = (jc_array *)jc_newarray(k, count, 8);
  int64_t *elems = (int64_t *)arr->data;
  const char *parent = cstr(file_path(o));
  for (int32_t i = 0; i < count; i++) {
    size_t n = strlen(parent) + strlen(names[i]) + 2;
    char *full = (char *)GC_MALLOC(n);
    snprintf(full, n, "%s/%s", parent, names[i]);
    elems[i] = file_wrap(str_cstr(full));
  }
  return (int64_t)(intptr_t)arr;
}

/* ------------------------------------------------------------- byte streams */

typedef struct jc_stream {
  FILE *fp;
  int32_t owned;
  /* memory-backed streams (resources) use these instead of fp */
  const uint8_t *mem;
  int32_t memlen;
  int32_t mempos;
  /* writable memory streams (request bodies) keep a growable buffer */
  uint8_t *wbuf;
  int32_t wlen;
  int32_t wcap;
  /* callback-backed output streams (HTTP chunked/fixed streaming) */
  void *cb_ctx;
  jc_stream_write_fn on_write;
  jc_stream_notify_fn on_flush;
  jc_stream_notify_fn on_close;
} jc_stream;

static jc_stream *stream_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_stream *s = *(jc_stream **)((char *)(intptr_t)o + 8);
  if (s == NULL || (s->fp == NULL && s->mem == NULL && s->wbuf == NULL && s->on_write == NULL)) throw_io("java/io/IOException", "stream closed");
  return s;
}

static void prepare_fp(FILE *fp) {
  if (fp == NULL) return;
#ifndef _WIN32
  int fd = fileno(fp);
  struct stat st;
  if (fd >= 0 && fstat(fd, &st) == 0 && S_ISREG(st.st_mode)) return;
#endif
  setvbuf(fp, NULL, _IONBF, 0);
}

static void wait_readable_fp(FILE *fp) {
  if (fp == NULL) return;
#ifdef _WIN32
  int fd = _fileno(fp);
#else
  int fd = fileno(fp);
#endif
  if (fd < 0) return;
  int32_t r = jc_thread_wait_readable(fd);
  if (r == 0) throw_io("java/net/SocketTimeoutException", "Read timed out");
}

void jc_io_wait_file(void *fp) {
  wait_readable_fp((FILE *)fp);
}

static jc_stream *stream_new(FILE *fp, int32_t owned) {
  prepare_fp(fp);
  jc_stream *s = (jc_stream *)GC_MALLOC(sizeof(jc_stream));
  s->fp = fp;
  s->owned = owned;
  return s;
}

static jc_class *stream_class(const char *name) {
  jc_class *k = jc_class_for_name(name);
  if (k == NULL) k = jc_class_for_name("java/io/FileInputStream");
  if (k == NULL) k = jc_class_for_name("java/io/InputStream");
  return k;
}

int64_t jc_system_in(void) {
  static int64_t in;
  if (in == 0) {
    int64_t o = (int64_t)(intptr_t)jc_alloc(stream_class("java/io/InputStream"));
    *(jc_stream **)((char *)(intptr_t)o + 8) = stream_new(stdin, 0);
    in = o;
  }
  return in;
}

static FILE *open_or_throw(int64_t path, const char *mode) {
  FILE *f = fopen(cstr(path), mode);
  if (f == NULL) {
    char msg[512];
    snprintf(msg, sizeof msg, "%s (%s)", cstr(path), strerror(errno));
    throw_io("java/io/FileNotFoundException", msg);
  }
  prepare_fp(f);
  return f;
}

void jc_is_init_file(int64_t o, int64_t path) {
  if (path == 0) jc_throw_null();
  *(jc_stream **)((char *)(intptr_t)o + 8) = stream_new(open_or_throw(path, "rb"), 1);
}

/* InflaterInputStream/GZIPInputStream are InputStreams but hold an inflater
 * state, so the InputStream helpers dispatch on the runtime class. */
static int32_t is_zip_stream(int64_t o) {
  jc_class *k = jc_class_of(o);
  if (k == NULL) return 0;
  const char *n = k->name;
  return strcmp(n, "java/util/zip/InflaterInputStream") == 0 ||
         strcmp(n, "java/util/zip/GZIPInputStream") == 0;
}

static int32_t is_zip_input(int64_t o) {
  jc_class *k = jc_class_of(o);
  return k != NULL && strcmp(k->name, "java/util/zip/ZipInputStream") == 0;
}

int32_t jc_is_read1(int64_t o) {
  if (is_zip_stream(o)) return jc_inflater_stream_read1(o);
  if (is_zip_input(o)) return jc_zipin_read1(o);
  jc_stream *s = stream_of(o);
  if (s->mem != NULL) {
    if (s->mempos >= s->memlen) return -1;
    return s->mem[s->mempos++];
  }
  wait_readable_fp(s->fp);
  int c = fgetc(s->fp);
  return c == EOF ? -1 : c;
}

int32_t jc_is_read_arr(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (is_zip_stream(o)) return jc_inflater_stream_read(o, arr, off, len);
  if (is_zip_input(o)) return jc_zipin_read_arr(o, arr, off, len);
  if (arr == 0) jc_throw_null();
  jc_array *a = A(arr);
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  if (len == 0) return 0;
  jc_stream *s = stream_of(o);
  uint8_t *dst = (uint8_t *)a->data;
  if (s->mem != NULL) {
    int32_t avail = s->memlen - s->mempos;
    int32_t n = avail < len ? avail : len;
    if (n <= 0) return -1;
    memcpy(dst + off, s->mem + s->mempos, (size_t)n);
    s->mempos += n;
    return n;
  }
  wait_readable_fp(s->fp);
  size_t n = fread(dst + off, 1, (size_t)len, s->fp);
  if (n == 0 && feof(s->fp)) return -1;
  return (int32_t)n;
}

int32_t jc_is_read_arr_all(int64_t o, int64_t arr) {
  if (is_zip_stream(o)) return jc_inflater_stream_read(o, arr, 0, -1);
  if (is_zip_input(o)) return jc_zipin_read_arr(o, arr, 0, -1);
  if (arr == 0) jc_throw_null();
  return jc_is_read_arr(o, arr, 0, A(arr)->length);
}

int64_t jc_is_skip(int64_t o, int64_t n) {
  jc_stream *s = stream_of(o);
  if (n <= 0) return 0;
  if (s->mem != NULL) {
    int64_t avail = s->memlen - s->mempos;
    int64_t k = avail < n ? avail : n;
    s->mempos += (int32_t)k;
    return k;
  }
  int64_t done = 0;
  while (done < n) {
    wait_readable_fp(s->fp);
    int c = fgetc(s->fp);
    if (c == EOF) break;
    done++;
  }
  return done;
}

int32_t jc_is_available(int64_t o) {
  jc_stream *s = stream_of(o);
  if (s->mem != NULL) return s->memlen - s->mempos;
  long pos = ftell(s->fp);
  if (pos < 0) return 0;
  if (fseek(s->fp, 0, SEEK_END) != 0) return 0;
  long end = ftell(s->fp);
  fseek(s->fp, pos, SEEK_SET);
  if (end < pos) return 0;
  return (int32_t)(end - pos);
}

void jc_is_close(int64_t o) {
  if (is_zip_stream(o)) {
    jc_inflater_stream_close(o);
    return;
  }
  if (is_zip_input(o)) {
    jc_zipin_close(o);
    return;
  }
  if (o == 0) return;
  jc_stream *s = *(jc_stream **)((char *)(intptr_t)o + 8);
  if (s == NULL) return;
  if (s->on_close != NULL) {
    jc_stream_notify_fn cb = s->on_close;
    void *ctx = s->cb_ctx;
    s->on_write = NULL;
    s->on_flush = NULL;
    s->on_close = NULL;
    cb(ctx);
    return;
  }
  if (s->fp != NULL && s->owned) fclose(s->fp);
  s->fp = NULL;
  s->mem = NULL;
  s->memlen = 0;
  s->mempos = 0;
}

/* jc_stream_from_file wraps an open stdio stream in a java.io stream object. */
int64_t jc_stream_from_file(void *fp, int32_t owned) {
  prepare_fp((FILE *)fp);
  jc_stream *s = (jc_stream *)GC_MALLOC(sizeof(jc_stream));
  memset(s, 0, sizeof *s);
  s->fp = (FILE *)fp;
  s->owned = owned;
  int64_t o = (int64_t)(intptr_t)jc_alloc(stream_class("java/io/InputStream"));
  *(jc_stream **)((char *)(intptr_t)o + 8) = s;
  return o;
}

/* jc_input_stream_bytes wraps a memory buffer in a java.io.InputStream. */
int64_t jc_input_stream_bytes(const void *data, int32_t len) {
  jc_stream *s = (jc_stream *)GC_MALLOC(sizeof(jc_stream));
  s->fp = NULL;
  s->owned = 0;
  s->mem = (const uint8_t *)data;
  s->memlen = len;
  s->mempos = 0;
  int64_t o = (int64_t)(intptr_t)jc_alloc(stream_class("java/io/InputStream"));
  *(jc_stream **)((char *)(intptr_t)o + 8) = s;
  return o;
}

/* jc_stream_take_remaining returns the remaining memory bytes of a stream (or
 * NULL when it is file backed), consuming them. */
const char *jc_stream_take_remaining(int64_t o, int32_t *outLen) {
  jc_stream *s = stream_of(o);
  if (s->mem == NULL) return NULL;
  int32_t avail = s->memlen - s->mempos;
  const char *p = (const char *)(s->mem + s->mempos);
  s->mempos = s->memlen;
  *outLen = avail > 0 ? avail : 0;
  return p;
}

/* jc_stream_read_bytes reads up to n bytes; -1 on EOF. */
int32_t jc_stream_read_bytes(int64_t o, void *dst, int32_t n) {
  jc_stream *s = stream_of(o);
  if (n <= 0) return 0;
  if (s->mem != NULL) {
    int32_t avail = s->memlen - s->mempos;
    int32_t k = avail < n ? avail : n;
    if (k <= 0) return -1;
    memcpy(dst, s->mem + s->mempos, (size_t)k);
    s->mempos += k;
    return k;
  }
  wait_readable_fp(s->fp);
  size_t got = fread(dst, 1, (size_t)n, s->fp);
  if (got == 0 && feof(s->fp)) return -1;
  return (int32_t)got;
}

/* jc_stream_write_bytes writes bytes to a stream. */
void jc_stream_write_bytes(int64_t o, const void *src, int32_t n) {
  jc_stream *s = stream_of(o);
  if (n <= 0) return;
  if (s->fp != NULL) {
    fwrite(src, 1, (size_t)n, s->fp);
    fflush(s->fp);
  }
}

/* jc_stream_slurp reads the rest of a stream into a fresh buffer. */
char *jc_stream_slurp(int64_t o, int32_t *outLen) {
  jc_stream *s = stream_of(o);
  if (s->mem != NULL) {
    int32_t avail = s->memlen - s->mempos;
    char *out = (char *)GC_MALLOC((size_t)(avail > 0 ? avail : 1));
    if (avail > 0) memcpy(out, s->mem + s->mempos, (size_t)avail);
    s->mempos = s->memlen;
    *outLen = avail > 0 ? avail : 0;
    return out;
  }
  int32_t cap = 4096, n = 0;
  char *out = (char *)GC_MALLOC((size_t)cap);
  for (;;) {
    if (n == cap) {
      cap *= 2;
      char *grown = (char *)GC_MALLOC((size_t)cap);
      memcpy(grown, out, (size_t)n);
      out = grown;
    }
    wait_readable_fp(s->fp);
    size_t got = fread(out + n, 1, (size_t)(cap - n), s->fp);
    n += (int32_t)got;
    if (got == 0) break;
  }
  *outLen = n;
  return out;
}

void jc_os_init_file(int64_t o, int64_t path, int32_t append) {
  if (path == 0) jc_throw_null();
  *(jc_stream **)((char *)(intptr_t)o + 8) = stream_new(open_or_throw(path, append ? "ab" : "wb"), 1);
}

static void stream_mem_write(jc_stream *s, const uint8_t *p, int32_t n) {
  if (n <= 0) return;
  if (s->wlen + n > s->wcap) {
    int32_t cap = s->wcap > 0 ? s->wcap : 128;
    while (s->wlen + n > cap) cap *= 2;
    uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)cap);
    if (s->wlen > 0) memcpy(grown, s->wbuf, (size_t)s->wlen);
    s->wbuf = grown;
    s->wcap = cap;
  }
  memcpy(s->wbuf + s->wlen, p, (size_t)n);
  s->wlen += n;
}

int64_t jc_output_stream_mem(void) {
  jc_stream *s = (jc_stream *)GC_MALLOC(sizeof(jc_stream));
  memset(s, 0, sizeof *s);
  s->wbuf = (uint8_t *)GC_MALLOC(128);
  s->wcap = 128;
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/io/OutputStream"));
  *(jc_stream **)((char *)(intptr_t)o + 8) = s;
  return o;
}

int64_t jc_output_stream_callback(void *ctx, jc_stream_write_fn write_fn,
                                  jc_stream_notify_fn flush_fn, jc_stream_notify_fn close_fn) {
  jc_stream *s = (jc_stream *)GC_MALLOC(sizeof(jc_stream));
  memset(s, 0, sizeof *s);
  s->cb_ctx = ctx;
  s->on_write = write_fn;
  s->on_flush = flush_fn;
  s->on_close = close_fn;
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/io/OutputStream"));
  *(jc_stream **)((char *)(intptr_t)o + 8) = s;
  return o;
}

int64_t jc_stream_mem_array(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_stream *s = *(jc_stream **)((char *)(intptr_t)o + 8);
  if (s == NULL) return 0;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), s->wlen, 1);
  if (s->wlen > 0) memcpy(a->data, s->wbuf, (size_t)s->wlen);
  return (int64_t)(intptr_t)a;
}

void jc_os_write1(int64_t o, int32_t b) {
  jc_stream *s = stream_of(o);
  if (s->on_write != NULL) {
    uint8_t byte = (uint8_t)(b & 0xFF);
    s->on_write(s->cb_ctx, &byte, 1);
    return;
  }
  if (s->fp == NULL) {
    uint8_t byte = (uint8_t)(b & 0xFF);
    stream_mem_write(s, &byte, 1);
    return;
  }
  fputc(b & 0xFF, s->fp);
  fflush(s->fp);
}

void jc_os_write_arr(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = A(arr);
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  jc_stream *s = stream_of(o);
  uint8_t *src = (uint8_t *)a->data;
  if (s->on_write != NULL) {
    s->on_write(s->cb_ctx, src + off, len);
    return;
  }
  if (s->fp == NULL) {
    stream_mem_write(s, src + off, len);
    return;
  }
  fwrite(src + off, 1, (size_t)len, s->fp);
  fflush(s->fp);
}

void jc_os_flush(int64_t o) {
  jc_stream *s = *(jc_stream **)((char *)(intptr_t)o + 8);
  if (s == NULL) return;
  if (s->on_flush != NULL) s->on_flush(s->cb_ctx);
  if (s->fp != NULL) fflush(s->fp);
}

void jc_os_close(int64_t o) { jc_is_close(o); }

/* ------------------------------------------------------ print destinations */

/* PrintStream and PrintWriter objects both hold a jc_writer at offset 8, so
 * the shared jc_writer_* helpers write to the right destination. */
static void out_str(int64_t o, int64_t s) {
  if (s == 0) {
    jc_writer_write_str(o, str_cstr("null"));
    return;
  }
  jc_writer_write_str(o, s);
}

static void out_obj(int64_t o, int64_t v) { out_str(o, jc_obj_toString(v)); }

void jc_ps_print_str(int64_t o, int64_t s) { out_str(o, s); }
void jc_ps_print_int(int64_t o, int32_t v) { out_str(o, jc_int_to_string(v)); }
void jc_ps_print_long(int64_t o, int64_t v) { out_str(o, jc_long_to_string(v)); }
void jc_ps_print_char(int64_t o, int32_t v) { out_str(o, jc_char_to_string(v)); }
void jc_ps_print_bool(int64_t o, int32_t v) { out_str(o, jc_bool_to_string(v)); }
void jc_ps_print_float(int64_t o, int64_t bits) { out_str(o, jc_float_to_string(bits)); }
void jc_ps_print_double(int64_t o, int64_t bits) { out_str(o, jc_double_to_string(bits)); }
void jc_ps_print_obj(int64_t o, int64_t v) { out_obj(o, v); }
void jc_ps_print_nl(int64_t o) { out_str(o, str_cstr("\n")); }
void jc_ps_println_str(int64_t o, int64_t s) {
  out_str(o, s);
  jc_ps_print_nl(o);
}
void jc_ps_println_int(int64_t o, int32_t v) {
  jc_ps_print_int(o, v);
  jc_ps_print_nl(o);
}
void jc_ps_println_long(int64_t o, int64_t v) {
  jc_ps_print_long(o, v);
  jc_ps_print_nl(o);
}
void jc_ps_println_char(int64_t o, int32_t v) {
  jc_ps_print_char(o, v);
  jc_ps_print_nl(o);
}
void jc_ps_println_bool(int64_t o, int32_t v) {
  jc_ps_print_bool(o, v);
  jc_ps_print_nl(o);
}
void jc_ps_println_float(int64_t o, int64_t bits) {
  jc_ps_print_float(o, bits);
  jc_ps_print_nl(o);
}
void jc_ps_println_double(int64_t o, int64_t bits) {
  jc_ps_print_double(o, bits);
  jc_ps_print_nl(o);
}
void jc_ps_println_obj(int64_t o, int64_t v) {
  out_obj(o, v);
  jc_ps_print_nl(o);
}
void jc_ps_println_nl(int64_t o) { jc_ps_print_nl(o); }
void jc_ps_flush(int64_t o) { jc_writer_flush(o); }
void jc_ps_close(int64_t o) { jc_writer_close(o); }

void jc_pw_print_str(int64_t o, int64_t s) { out_str(o, s); }
void jc_pw_print_object(int64_t o, int64_t v) { out_obj(o, v); }
void jc_pw_print_int(int64_t o, int32_t v) { out_str(o, jc_int_to_string(v)); }
void jc_pw_print_long(int64_t o, int64_t v) { out_str(o, jc_long_to_string(v)); }
void jc_pw_print_char(int64_t o, int32_t v) { out_str(o, jc_char_to_string(v)); }
void jc_pw_print_bool(int64_t o, int32_t v) { out_str(o, jc_bool_to_string(v)); }
void jc_pw_print_double(int64_t o, int64_t bits) { out_str(o, jc_double_to_string(bits)); }
void jc_pw_print_float(int64_t o, int64_t bits) { out_str(o, jc_float_to_string(bits)); }
void jc_pw_println_str(int64_t o, int64_t s) {
  out_str(o, s);
  jc_ps_print_nl(o);
}
void jc_pw_println_object(int64_t o, int64_t v) {
  out_obj(o, v);
  jc_ps_print_nl(o);
}
void jc_pw_println_int(int64_t o, int32_t v) {
  jc_pw_print_int(o, v);
  jc_ps_print_nl(o);
}
void jc_pw_println_long(int64_t o, int64_t v) {
  jc_pw_print_long(o, v);
  jc_ps_print_nl(o);
}
void jc_pw_println_char(int64_t o, int32_t v) {
  jc_pw_print_char(o, v);
  jc_ps_print_nl(o);
}
void jc_pw_println_bool(int64_t o, int32_t v) {
  jc_pw_print_bool(o, v);
  jc_ps_print_nl(o);
}
void jc_pw_println_double(int64_t o, int64_t bits) {
  jc_pw_print_double(o, bits);
  jc_ps_print_nl(o);
}
void jc_pw_println_float(int64_t o, int64_t bits) {
  jc_pw_print_float(o, bits);
  jc_ps_print_nl(o);
}
void jc_pw_println_nl(int64_t o) { jc_ps_print_nl(o); }
void jc_pw_flush(int64_t o) { jc_writer_flush(o); }
void jc_pw_close(int64_t o) { jc_writer_close(o); }

/* ------------------------------------------------------------- formatting */

typedef struct jc_buf {
  char *p;
  size_t len;
  size_t cap;
} jc_buf;

static void buf_reserve(jc_buf *b, size_t extra) {
  if (b->len + extra + 1 <= b->cap) return;
  size_t cap = b->cap ? b->cap : 64;
  while (cap < b->len + extra + 1) cap *= 2;
  char *grown = (char *)GC_MALLOC(cap);
  if (b->p != NULL) memcpy(grown, b->p, b->len);
  b->p = grown;
  b->cap = cap;
}

static void buf_put(jc_buf *b, const char *s, size_t n) {
  buf_reserve(b, n);
  memcpy(b->p + b->len, s, n);
  b->len += n;
  b->p[b->len] = '\0';
}

static void buf_putc(jc_buf *b, char c) { buf_put(b, &c, 1); }

static void buf_repeat(jc_buf *b, char c, int32_t n) {
  for (int32_t i = 0; i < n; i++) buf_putc(b, c);
}

int64_t jc_format(int64_t fmt, int64_t args) {
  if (fmt == 0) jc_throw_null();
  jc_string *f = S(fmt);
  jc_array *argv = args == 0 ? NULL : A(args);
  int64_t *vals = argv == NULL ? NULL : (int64_t *)argv->data;
  int32_t argc = argv == NULL ? 0 : argv->length;
  int32_t argi = 0;
  jc_buf out;
  memset(&out, 0, sizeof out);
  buf_reserve(&out, 1);
  out.p[0] = '\0';

  for (int32_t i = 0; i < f->length; i++) {
    if (f->chars[i] != '%') {
      char enc[4];
      uint32_t c = f->chars[i];
      size_t n = 0;
      if (c < 0x80) {
        enc[n++] = (char)c;
      } else if (c < 0x800) {
        enc[n++] = (char)(0xC0 | (c >> 6));
        enc[n++] = (char)(0x80 | (c & 0x3F));
      } else {
        enc[n++] = (char)(0xE0 | (c >> 12));
        enc[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
        enc[n++] = (char)(0x80 | (c & 0x3F));
      }
      buf_put(&out, enc, n);
      continue;
    }
    i++;
    if (i >= f->length) break;
    int32_t left = 0, zero = 0, plus = 0, space = 0;
    for (;; i++) {
      uint16_t c = f->chars[i];
      if (c == '-') {
        left = 1;
      } else if (c == '0') {
        zero = 1;
      } else if (c == '+') {
        plus = 1;
      } else if (c == ' ') {
        space = 1;
      } else {
        break;
      }
    }
    int32_t width = 0;
    while (i < f->length && f->chars[i] >= '0' && f->chars[i] <= '9') {
      width = width * 10 + (f->chars[i] - '0');
      i++;
    }
    int32_t prec = -1;
    if (i < f->length && f->chars[i] == '.') {
      i++;
      prec = 0;
      while (i < f->length && f->chars[i] >= '0' && f->chars[i] <= '9') {
        prec = prec * 10 + (f->chars[i] - '0');
        i++;
      }
    }
    if (i >= f->length) break;
    char conv = (char)f->chars[i];
    if (conv == 't' || conv == 'T') {
      i++;
      if (i >= f->length) break;
      char sub = (char)f->chars[i];
      int64_t millis = 0;
      if (argi < argc) {
        int64_t v = vals[argi++];
        if (v != 0 && strcmp(jc_class_of(v)->name, "java/util/Date") == 0) {
          millis = *(int64_t *)((char *)(intptr_t)v + 8);
        } else if (v != 0) {
          millis = jc_number_long(v);
        }
      }
      int64_t ds = jc_format_date_conv(millis, sub);
      char *cs = cstr(ds);
      buf_put(&out, cs, strlen(cs));
      continue;
    }
    char num[512];
    const char *body = "";
    num[0] = '\0';
    jc_buf tmp;
    memset(&tmp, 0, sizeof tmp);
    switch (conv) {
      case '%':
        body = "%";
        break;
      case 'n':
        body = "\n";
        break;
      case 'b':
        if (argi < argc) {
          int64_t v = vals[argi++];
          body = (v == 0 || jc_str_equals(jc_obj_toString(v), str_cstr("false"))) ? "false" : "true";
        } else {
          body = "false";
        }
        break;
      case 'c': {
        int64_t v = argi < argc ? vals[argi++] : 0;
        buf_put(&tmp, "\0", 0);
        char enc[4];
        uint32_t c = (uint32_t)(jc_number_long(v) & 0xFFFF);
        size_t n = 0;
        if (c < 0x80) {
          enc[n++] = (char)c;
        } else if (c < 0x800) {
          enc[n++] = (char)(0xC0 | (c >> 6));
          enc[n++] = (char)(0x80 | (c & 0x3F));
        } else {
          enc[n++] = (char)(0xE0 | (c >> 12));
          enc[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
          enc[n++] = (char)(0x80 | (c & 0x3F));
        }
        buf_put(&tmp, enc, n);
        body = tmp.p;
        break;
      }
      case 's':
      case 'S': {
        int64_t v = argi < argc ? vals[argi++] : 0;
        int64_t s = jc_obj_toString(v);
        if (s == 0) {
          body = "null";
          break;
        }
        jc_string *str = S(s);
        int32_t n = str->length;
        if (prec >= 0 && prec < n) n = prec;
        buf_put(&tmp, "\0", 0);
        /* convert the prefix through the shared string encoder */
        int64_t part = jc_str_substring(s, 0, n);
        char *cs = cstr(part);
        buf_put(&tmp, cs, strlen(cs));
        body = tmp.p;
        break;
      }
      case 'd':
      case 'i':
      case 'x':
      case 'X':
      case 'o': {
        int64_t v = argi < argc ? jc_number_long(vals[argi++]) : 0;
        if (conv == 'd' || conv == 'i') {
          snprintf(num, sizeof num, "%lld", (long long)v);
        } else if (conv == 'o') {
          snprintf(num, sizeof num, "%llo", (unsigned long long)v);
        } else if (conv == 'X') {
          snprintf(num, sizeof num, "%llX", (unsigned long long)v);
        } else {
          snprintf(num, sizeof num, "%llx", (unsigned long long)v);
        }
        if (v >= 0 && (plus || space) && (conv == 'd' || conv == 'i')) {
          char signed_num[520];
          snprintf(signed_num, sizeof signed_num, "%c%s", plus ? '+' : ' ', num);
          memcpy(num, signed_num, sizeof num);
        }
        body = num;
        break;
      }
      case 'f':
      case 'e':
      case 'E':
      case 'g':
      case 'G': {
        double d = argi < argc ? bits_to_double(jc_number_double(vals[argi++])) : 0.0;
        int p = prec < 0 ? 6 : prec;
        if (conv == 'f') {
          format_fixed(num, sizeof num, d, p);
        } else if (conv == 'e' || conv == 'E') {
          snprintf(num, sizeof num, conv == 'e' ? "%.*e" : "%.*E", p, d);
        } else {
          snprintf(num, sizeof num, conv == 'g' ? "%.*g" : "%.*G", p == 0 ? 1 : p, d);
        }
        body = num;
        break;
      }
      default:
        buf_putc(&out, '%');
        buf_putc(&out, conv);
        continue;
    }
    size_t blen = strlen(body);
    if ((int32_t)blen >= width) {
      buf_put(&out, body, blen);
    } else if (left) {
      buf_put(&out, body, blen);
      buf_repeat(&out, ' ', width - (int32_t)blen);
    } else if (zero && (conv == 'd' || conv == 'i' || conv == 'x' || conv == 'X' || conv == 'o' || conv == 'f')) {
      int32_t sign = body[0] == '-' || body[0] == '+' ? 1 : 0;
      buf_put(&out, body, sign);
      buf_repeat(&out, '0', width - (int32_t)blen);
      buf_put(&out, body + sign, blen - sign);
    } else {
      buf_repeat(&out, ' ', width - (int32_t)blen);
      buf_put(&out, body, blen);
    }
  }
  return str_new(out.p, (int32_t)out.len);
}

void jc_ps_printf(int64_t o, int64_t fmt, int64_t args) { out_str(o, jc_format(fmt, args)); }
void jc_pw_printf(int64_t o, int64_t fmt, int64_t args) { out_str(o, jc_format(fmt, args)); }

/* ------------------------------------------------------- system properties */

typedef struct sys_prop_entry {
  int64_t key;
  int64_t value;
} sys_prop_entry;

static sys_prop_entry *g_sys_props;
static int32_t g_sys_prop_count;
static int32_t g_sys_prop_cap;
static int64_t *g_sys_cleared;
static int32_t g_sys_cleared_count;
static int32_t g_sys_cleared_cap;

static int32_t sys_prop_find(int64_t key) {
  char *k = cstr(key);
  for (int32_t i = 0; i < g_sys_prop_count; i++) {
    if (strcmp(cstr(g_sys_props[i].key), k) == 0) return i;
  }
  return -1;
}

static int32_t sys_cleared_find(int64_t key) {
  char *k = cstr(key);
  for (int32_t i = 0; i < g_sys_cleared_count; i++) {
    if (strcmp(cstr(g_sys_cleared[i]), k) == 0) return i;
  }
  return -1;
}

int64_t jc_system_getProperty(int64_t key) {
  if (key == 0) return 0;
  int32_t pi = sys_prop_find(key);
  if (pi >= 0) return g_sys_props[pi].value;
  if (sys_cleared_find(key) >= 0) return 0;
  char *k = cstr(key);
  if (strcmp(k, "line.separator") == 0) return str_cstr("\n");
  if (strcmp(k, "file.separator") == 0) return str_cstr("/");
  if (strcmp(k, "path.separator") == 0) return str_cstr(":");
  if (strcmp(k, "java.version") == 0) return str_cstr("1.8.0");
  if (strcmp(k, "java.vendor") == 0) return str_cstr("jc");
  if (strcmp(k, "java.class.version") == 0) return str_cstr("52.0");
  if (strcmp(k, "os.name") == 0) {
#if defined(__APPLE__)
    return str_cstr("Mac OS X");
#elif defined(_WIN32)
    return str_cstr("Windows");
#else
    return str_cstr("Linux");
#endif
  }
  if (strcmp(k, "os.arch") == 0) {
#if defined(__aarch64__) || defined(_M_ARM64)
    return str_cstr("aarch64");
#else
    return str_cstr("amd64");
#endif
  }
  if (strcmp(k, "user.dir") == 0) {
    char cwd[4096];
    if (getcwd(cwd, sizeof cwd) != NULL) return str_cstr(cwd);
    return str_cstr(".");
  }
  if (strcmp(k, "user.home") == 0) {
    const char *home = getenv("HOME");
    return home != NULL ? str_cstr(home) : 0;
  }
  if (strcmp(k, "user.name") == 0) {
    const char *user = getenv("USER");
    return user != NULL ? str_cstr(user) : 0;
  }
  if (strcmp(k, "java.io.tmpdir") == 0) {
    const char *tmp = getenv("TMPDIR");
    return str_cstr(tmp != NULL ? tmp : "/tmp");
  }
  if (strcmp(k, "file.encoding") == 0) return str_cstr("UTF-8");
  if (strcmp(k, "java.awt.headless") == 0) return str_cstr("true");
  return 0;
}

int64_t jc_system_getPropertyOr(int64_t key, int64_t fallback) {
  int64_t v = jc_system_getProperty(key);
  return v != 0 ? v : fallback;
}

int64_t jc_system_setProperty(int64_t key, int64_t value) {
  if (key == 0 || value == 0) jc_throw_null();
  int64_t old = jc_system_getProperty(key);
  int32_t ci = sys_cleared_find(key);
  if (ci >= 0) {
    g_sys_cleared[ci] = g_sys_cleared[--g_sys_cleared_count];
  }
  int32_t pi = sys_prop_find(key);
  if (pi >= 0) {
    g_sys_props[pi].value = value;
  } else {
    if (g_sys_prop_count == g_sys_prop_cap) {
      int32_t cap = g_sys_prop_cap > 0 ? g_sys_prop_cap * 2 : 8;
      sys_prop_entry *grown = (sys_prop_entry *)GC_MALLOC(sizeof(sys_prop_entry) * (size_t)cap);
      if (g_sys_prop_count > 0) memcpy(grown, g_sys_props, sizeof(sys_prop_entry) * (size_t)g_sys_prop_count);
      g_sys_props = grown;
      g_sys_prop_cap = cap;
    }
    g_sys_props[g_sys_prop_count].key = key;
    g_sys_props[g_sys_prop_count].value = value;
    g_sys_prop_count++;
  }
  return old;
}

int64_t jc_system_clearProperty(int64_t key) {
  if (key == 0) jc_throw_null();
  int64_t old = jc_system_getProperty(key);
  int32_t pi = sys_prop_find(key);
  if (pi >= 0) {
    g_sys_props[pi] = g_sys_props[--g_sys_prop_count];
  }
  if (sys_cleared_find(key) < 0) {
    if (g_sys_cleared_count == g_sys_cleared_cap) {
      int32_t cap = g_sys_cleared_cap > 0 ? g_sys_cleared_cap * 2 : 8;
      int64_t *grown = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)cap);
      if (g_sys_cleared_count > 0) memcpy(grown, g_sys_cleared, sizeof(int64_t) * (size_t)g_sys_cleared_count);
      g_sys_cleared = grown;
      g_sys_cleared_cap = cap;
    }
    g_sys_cleared[g_sys_cleared_count++] = key;
  }
  return old;
}

int64_t jc_system_getProperties(void) {
  int64_t p = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/Properties"));
  jc_map_init(p);
  static const char *keys[] = {
      "line.separator", "file.separator", "path.separator", "java.version",
      "java.vendor", "java.class.version", "os.name", "os.arch", "user.dir",
      "user.home", "user.name", "java.io.tmpdir", "file.encoding",
      "java.awt.headless"};
  for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
    int64_t k = str_cstr(keys[i]);
    int64_t v = jc_system_getProperty(k);
    if (v != 0) jc_map_put(p, k, v);
  }
  for (int32_t i = 0; i < g_sys_prop_count; i++) {
    jc_map_put(p, g_sys_props[i].key, g_sys_props[i].value);
  }
  return p;
}

int64_t jc_format_locale(int64_t loc, int64_t fmt, int64_t args) {
  (void)loc;
  return jc_format(fmt, args);
}

int64_t jc_system_getenv(int64_t key) {
  if (key == 0) return 0;
  const char *v = getenv(cstr(key));
  return v != NULL ? str_cstr(v) : 0;
}

/* --------------------------------------------------------- string <-> bytes */

/* format_fixed matches java.util.Formatter's HALF_UP rounding of %f. */
static void format_fixed(char *out, size_t n, double d, int prec) {
  if (prec < 0) prec = 6;
  if (prec > 300) prec = 300;
  snprintf(out, n, "%.*f", prec + 1, d);
  char *dot = strchr(out, '.');
  if (dot == NULL) return;
  size_t len = strlen(out);
  if ((int)(len - (size_t)(dot - out) - 1) != prec + 1) return;
  char last = out[len - 1];
  out[--len] = '\0';
  if (last < '5') return;
  int i = (int)len - 1;
  while (i >= 0) {
    if (out[i] == '.' || out[i] == '-') {
      i--;
      continue;
    }
    if (out[i] == '9') {
      out[i] = '0';
      i--;
      continue;
    }
    out[i]++;
    return;
  }
  /* Carry past the leading digit: insert a 1 in front of the digits. */
  size_t at = out[0] == '-' ? 1 : 0;
  memmove(out + at + 1, out + at, len - at + 1);
  out[at] = '1';
}

int32_t jc_obj_isnull(int64_t o) { return o == 0; }
int32_t jc_obj_nonnull(int64_t o) { return o != 0; }

int32_t jc_objects_hash(int64_t arr) {
  if (arr == 0) return 0;
  jc_array *a = A(arr);
  int64_t *elems = (int64_t *)a->data;
  int32_t h = 1;
  for (int32_t i = 0; i < a->length; i++) {
    h = 31 * h + (elems[i] == 0 ? 0 : jc_obj_hashCode(elems[i]));
  }
  return h;
}

int64_t jc_require_nonnull(int64_t o) {
  if (o == 0) jc_throw_null();
  return o;
}

int64_t jc_str_getbytes_utf8(int64_t s) {
  char *cs = cstr(s);
  int32_t n = (int32_t)strlen(cs);
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), n, 1);
  if (n > 0) memcpy(a->data, cs, (size_t)n);
  return (int64_t)(intptr_t)a;
}

int64_t jc_str_getbytes_charset(int64_t s, int64_t charset) {
  (void)charset;
  return jc_str_getbytes_utf8(s);
}

void jc_str_init_bytes(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = A(arr);
  jc_string *dst = (jc_string *)(intptr_t)o;
  jc_string *src = (jc_string *)(intptr_t)jc_string_from_utf8((const char *)a->data, a->length);
  dst->length = src->length;
  dst->hash = 0;
  dst->chars = src->chars;
}

void jc_str_init_bytes_charset(int64_t o, int64_t arr, int64_t charset) {
  (void)charset;
  jc_str_init_bytes(o, arr);
}

/* -------------------------------------------------- file-object overloads */

void jc_is_init_file_obj(int64_t o, int64_t f) { jc_is_init_file(o, file_path(f)); }
void jc_os_init_file_obj(int64_t o, int64_t f, int32_t append) { jc_os_init_file(o, file_path(f), append); }
void jc_reader_open_file_obj(int64_t o, int64_t f) { jc_reader_open_file(o, file_path(f)); }
void jc_writer_stream_init(int64_t o, int64_t stream) {
  FILE *fp = (FILE *)jc_stream_file(stream);
  jc_writer *w = (jc_writer *)GC_MALLOC(sizeof(jc_writer));
  memset(w, 0, sizeof *w);
  w->fp = fp;
  w->owned = 0;
  *(jc_writer **)((char *)(intptr_t)o + 8) = w;
}

void jc_writer_file_init_obj(int64_t o, int64_t f, int32_t append) {
  jc_writer_file_init(o, file_path(f), append);
}

void jc_ps_init_file(int64_t o, int64_t path) { jc_writer_file_init(o, path, 0); }
void jc_ps_init_file_obj(int64_t o, int64_t f) { jc_writer_file_init(o, file_path(f), 0); }

void jc_ps_init_stream(int64_t o, int64_t stream) {
  FILE *fp = (FILE *)jc_stream_file(stream);
  jc_writer *w = (jc_writer *)GC_MALLOC(sizeof(jc_writer));
  w->sb = 0;
  w->fp = fp;
  w->owned = 0;
  *(jc_writer **)((char *)(intptr_t)o + 8) = w;
}

/* ------------------------------------------------------ runtime cross-links */

/* jc_open_file_for_read/write and jc_stream_file are used by the reader and
 * writer implementations in jc_runtime.c. */
void *jc_open_file_for_read(int64_t path) {
  if (path == 0) jc_throw_null();
  return open_or_throw(path, "rb");
}

void *jc_open_file_for_write(int64_t path, int32_t append) {
  if (path == 0) jc_throw_null();
  return open_or_throw(path, append ? "ab" : "wb");
}

void *jc_stream_file(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_stream *s = *(jc_stream **)((char *)(intptr_t)o + 8);
  if (s == NULL) throw_io("java/io/IOException", "stream closed");
  return s->fp;
}
