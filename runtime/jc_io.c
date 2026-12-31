/* java.io file system, streams and text formatting for jc compiled programs. */
#include "jc.h"
#include "jc_gui.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <pthread.h>
#include <time.h>
#ifdef _WIN32
#include <io.h>
#include <process.h>
#endif

/* ------------------------------------------------------------------ helpers */

static jc_string *S(int64_t v) { return (jc_string *)(intptr_t)v; }

static int64_t str_new(const char *bytes, int32_t len) {
  return jc_string_from_utf8(bytes, len);
}

static int64_t str_cstr(const char *bytes) { return str_new(bytes, (int32_t)strlen(bytes)); }

#ifdef _WIN32
#define IO_SEP '\\'
#define IO_IS_SEP(c) ((c) == '/' || (c) == '\\')
#else
#define IO_SEP '/'
#define IO_IS_SEP(c) ((c) == '/')
#endif

/* Normalize Java File paths: Windows accepts / and converts it to \ while
   preserving drive/UNC roots and trailing root separators. */
static char *file_norm_path(const char *in) {
  if (in == NULL) return NULL;
#ifdef _WIN32
  size_t n = strlen(in);
  char *out = (char *)GC_MALLOC(n + 2);
  size_t o = 0;
  for (size_t i = 0; i < n; i++) {
    char c = in[i] == '/' ? '\\' : in[i];
    if (c == '\\' && o > 0 && out[o - 1] == '\\') {
      /* Keep \\server\share UNC prefixes, collapse later duplicates. */
      int unc_head = (o == 1 && out[0] == '\\');
      if (!unc_head) continue;
    }
    out[o++] = c;
  }
  out[o] = 0;
  while (o > 1 && out[o - 1] == '\\') {
    int root = (o == 3 && out[1] == ':') || o == 1 ||
               (o == 2 && out[0] == '\\' && out[1] == '\\');
    if (root) break;
    /* keep UNC share root \\server\share\ */
    if (out[0] == '\\' && out[1] == '\\') {
      int seps = 0;
      for (size_t i = 0; i < o; i++) if (out[i] == '\\') seps++;
      if (seps <= 3) break;
    }
    out[--o] = 0;
  }
  return out;
#else
  size_t n = strlen(in);
  char *out = (char *)GC_MALLOC(n + 1);
  memcpy(out, in, n + 1);
  return out;
#endif
}

#ifdef _WIN32
static wchar_t *io_wide_path(const char *utf8) {
  uint16_t *w = jc_utf8_to_utf16_dup(utf8);
  return (wchar_t *)w;
}
#endif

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

static void jc_throw_illegal_argument(const char *msg) {
  jc_class *k = jc_class_for_name("java/lang/IllegalArgumentException");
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
  char *p = cstr(path);
  FILE_PATH(o) = str_cstr(file_norm_path(p));
}

void jc_file_init_uri(int64_t o, int64_t uri) {
  if (uri == 0) jc_throw_null();
  int64_t scheme = jc_uri_getScheme(uri);
  if (scheme != 0) {
    char *sc = cstr(scheme);
    if (strcmp(sc, "file") != 0) {
      jc_class *k = jc_class_for_name("java/lang/IllegalArgumentException");
      jc_throw_class(k, "URI scheme is not \"file\"");
      return;
    }
  }
  int64_t path = jc_uri_getPath(uri);
  if (path == 0) {
    jc_class *k = jc_class_for_name("java/lang/IllegalArgumentException");
    jc_throw_class(k, "URI is not hierarchical");
    return;
  }
  jc_file_init_str(o, path);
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
  snprintf(joined, n, "%s%c%s", p, IO_SEP, c);
  FILE_PATH(o) = str_cstr(file_norm_path(joined));
}

static char *abs_path(int64_t path) {
  char *p = cstr(path);
#ifdef _WIN32
  if (p[0] == '\\' || (isalpha((unsigned char)p[0]) && p[1] == ':')) return p;
  char cwd[4096];
  if (_getcwd(cwd, sizeof cwd) == NULL) return p;
  size_t n = strlen(cwd) + strlen(p) + 2;
  char *out = (char *)GC_MALLOC(n);
  snprintf(out, n, "%s\\%s", cwd, p);
  return out;
#else
  if (p[0] == '/') return p;
  char cwd[4096];
  if (getcwd(cwd, sizeof cwd) == NULL) return p;
  size_t n = strlen(cwd) + strlen(p) + 2;
  char *out = (char *)GC_MALLOC(n);
  snprintf(out, n, "%s/%s", cwd, p);
  return out;
#endif
}

int64_t jc_file_getPath(int64_t o) { return file_path(o); }

int64_t jc_file_toString(int64_t o) { return file_path(o); }

static char *last_sep_ptr(char *p) {
  char *r = NULL;
  for (char *q = p; *q; q++) if (IO_IS_SEP(*q)) r = q;
  return r;
}

int64_t jc_file_getName(int64_t o) {
  char *p = cstr(file_path(o));
  size_t n = strlen(p);
  while (n > 1 && IO_IS_SEP(p[n - 1])) p[--n] = '\0';
  char *slash = last_sep_ptr(p);
  return str_cstr(slash != NULL ? slash + 1 : p);
}

int64_t jc_file_getParent(int64_t o) {
  char *p = cstr(file_path(o));
  size_t n = strlen(p);
  while (n > 1 && IO_IS_SEP(p[n - 1])) p[--n] = '\0';
  char *slash = last_sep_ptr(p);
  if (slash == NULL) return 0;
  if (slash == p) {
    char root[2] = {IO_SEP, 0};
    return str_cstr(root);
  }
#ifdef _WIN32
  if (slash == p + 2 && p[1] == ':') {
    slash[1] = '\0';
    return str_cstr(p);
  }
#endif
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

/* ---------------------------------------------------- temp files / exit hooks */

char *jc_temp_create_file(const char *dir, const char *prefix, const char *suffix) {
  static pthread_mutex_t temp_mu = PTHREAD_MUTEX_INITIALIZER;
  static uint64_t temp_seq;
  if (dir == NULL || dir[0] == '\0') {
#ifdef _WIN32
    dir = getenv("TEMP");
    if (dir == NULL || dir[0] == '\0') dir = getenv("TMP");
    if (dir == NULL || dir[0] == '\0') dir = ".";
#else
    dir = getenv("TMPDIR");
    if (dir == NULL || dir[0] == '\0') dir = "/tmp";
#endif
  }
  if (prefix == NULL) prefix = "jc";
  if (suffix == NULL) suffix = ".tmp";
  size_t dlen = strlen(dir);
  int need_sep = dlen > 0 && dir[dlen - 1] != '/' && dir[dlen - 1] != '\\';
  size_t cap = dlen + 1 + strlen(prefix) + 64 + strlen(suffix) + 1;
  char *path = (char *)malloc(cap);
  if (path == NULL) return NULL;
  for (int attempt = 0; attempt < 10000; attempt++) {
    pthread_mutex_lock(&temp_mu);
    uint64_t seq = ++temp_seq;
    pthread_mutex_unlock(&temp_mu);
#ifdef _WIN32
    unsigned long pid = (unsigned long)_getpid();
#else
    unsigned long pid = (unsigned long)getpid();
#endif
    unsigned long long mix = ((unsigned long long)time(NULL) * 1000003ull) ^
                             ((unsigned long long)pid << 17) ^
                             (seq * 2654435761ull) ^
                             ((unsigned long long)attempt << 7);
    snprintf(path, cap, "%s%s%s%llx%s", dir, need_sep ? "/" : "", prefix, mix, suffix);
#ifdef _WIN32
    int fd = _open(path, _O_CREAT | _O_EXCL | _O_RDWR | _O_BINARY, _S_IREAD | _S_IWRITE);
#else
    int fd = open(path, O_CREAT | O_EXCL | O_RDWR, 0600);
#endif
    if (fd >= 0) {
#ifdef _WIN32
      _close(fd);
#else
      close(fd);
#endif
      return path;
    }
    if (errno != EEXIST) break;
  }
  int saved = errno;
  free(path);
  errno = saved;
  return NULL;
}

int64_t jc_file_createTempFile_dir(int64_t prefix, int64_t suffix, int64_t dirFile) {
  if (prefix == 0) jc_throw_null();
  if (S(prefix)->length < 3) jc_throw_illegal_argument("Prefix string too short");
  char *pre = cstr(prefix);
  char *suf = suffix == 0 ? (char *)".tmp" : cstr(suffix);
  char *dir = NULL;
  if (dirFile != 0) {
    dir = cstr(file_path(dirFile));
  } else {
    int64_t key = str_cstr("java.io.tmpdir");
    int64_t prop = jc_system_getProperty(key);
    if (prop != 0) dir = cstr(prop);
    if (dir == NULL || dir[0] == '\0') {
      const char *env = getenv("TMPDIR");
      dir = (char *)(env != NULL ? env : "/tmp");
    }
  }
  struct stat st;
  if (stat(dir, &st) != 0 || !S_ISDIR(st.st_mode)) {
    throw_io("java/io/IOException", "No such file or directory");
    return 0;
  }
  char *path = jc_temp_create_file(dir, pre, suf);
  if (path == NULL) {
    char msg[256];
    snprintf(msg, sizeof msg, "Unable to create temporary file: %s", strerror(errno));
    throw_io("java/io/IOException", msg);
    return 0;
  }
  int64_t result = file_wrap(str_cstr(path));
  free(path);
  return result;
}

int64_t jc_file_createTempFile(int64_t prefix, int64_t suffix) {
  return jc_file_createTempFile_dir(prefix, suffix, 0);
}

int64_t jc_file_getAbsolutePath(int64_t o) {
  char *p = abs_path(file_path(o));
  return str_cstr(p);
}

int64_t jc_file_getCanonicalPath(int64_t o) {
  char *p = abs_path(file_path(o));
#ifdef _WIN32
  char resolved[4096];
  if (_fullpath(resolved, p, sizeof resolved) != NULL) return str_cstr(resolved);
#else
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
#ifdef _WIN32
  DWORD attr = GetFileAttributesA(cstr(file_path(o)));
  if (attr != INVALID_FILE_ATTRIBUTES) return (attr & FILE_ATTRIBUTE_HIDDEN) != 0;
#endif
  int64_t name = jc_file_getName(o);
  char *p = cstr(name);
  return p[0] == '.';
}

int32_t jc_file_canRead(int64_t o) { return access(cstr(file_path(o)), 4) == 0; }
int32_t jc_file_canWrite(int64_t o) { return access(cstr(file_path(o)), 2) == 0; }
int32_t jc_file_canExecute(int64_t o) {
#ifdef _WIN32
  return access(cstr(file_path(o)), 0) == 0;
#else
  return access(cstr(file_path(o)), X_OK) == 0;
#endif
}

static int32_t file_set_perm(int64_t o, int32_t allow, int32_t ownerOnly, int32_t bitsOwner, int32_t bitsAll) {
  const char *p = cstr(file_path(o));
#ifdef _WIN32
  (void)ownerOnly;
  if (bitsAll == 0) return access(p, 0) == 0;
  struct _stat st;
  if (_stat(p, &st) != 0) return 0;
  int mode = st.st_mode & (_S_IREAD | _S_IWRITE);
  if (bitsAll & 4) {
    if (allow) mode |= _S_IREAD; else mode &= ~_S_IREAD;
  }
  if (bitsAll & 2) {
    if (allow) mode |= _S_IWRITE; else mode &= ~_S_IWRITE;
  }
  return _chmod(p, mode) == 0;
#else
  struct stat st;
  if (stat(p, &st) != 0) return 0;
  mode_t mode = st.st_mode & 07777;
  mode_t bits = (mode_t)bitsOwner;
  if (!ownerOnly) bits |= (mode_t)bitsAll;
  if (allow) mode |= bits; else mode &= ~bits;
  return chmod(p, mode) == 0;
#endif
}

int32_t jc_file_setReadable(int64_t o, int32_t readable, int32_t ownerOnly) {
#ifdef _WIN32
  return file_set_perm(o, readable, ownerOnly, 0, 4);
#else
  return file_set_perm(o, readable, ownerOnly, S_IRUSR, S_IRGRP | S_IROTH);
#endif
}

int32_t jc_file_setWritable(int64_t o, int32_t writable, int32_t ownerOnly) {
#ifdef _WIN32
  return file_set_perm(o, writable, ownerOnly, 0, 2);
#else
  return file_set_perm(o, writable, ownerOnly, S_IWUSR, S_IWGRP | S_IWOTH);
#endif
}

int32_t jc_file_setExecutable(int64_t o, int32_t executable, int32_t ownerOnly) {
#ifdef _WIN32
  (void)executable; (void)ownerOnly;
  return access(cstr(file_path(o)), 0) == 0;
#else
  return file_set_perm(o, executable, ownerOnly, S_IXUSR, S_IXGRP | S_IXOTH);
#endif
}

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
  wchar_t *wp = io_wide_path(p);
  if (wp == NULL) return 0;
  HANDLE h = CreateFileW(wp, FILE_WRITE_ATTRIBUTES,
                         FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                         NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
  free(wp);
  if (h == INVALID_HANDLE_VALUE) return 0;
  uint64_t unix_ns = (uint64_t)t * 1000000ull;
  uint64_t ft100 = (unix_ns / 100ull) + 116444736000000000ull;
  FILETIME ft;
  ft.dwLowDateTime = (DWORD)(ft100 & 0xffffffffull);
  ft.dwHighDateTime = (DWORD)(ft100 >> 32);
  BOOL ok = SetFileTime(h, NULL, NULL, &ft);
  CloseHandle(h);
  return ok ? 1 : 0;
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

int32_t jc_file_mkdir(int64_t o) {
  int64_t path = file_path(o);
  jc_security_check_write(path);
  return make_dir(cstr(path)) == 0;
}

int32_t jc_file_mkdirs(int64_t o) {
  int64_t path = file_path(o);
  jc_security_check_write(path);
  char *p = cstr(path);
  size_t n = strlen(p);
  for (size_t i = 1; i <= n; i++) {
    if (IO_IS_SEP(p[i]) || p[i] == '\0') {
#ifdef _WIN32
      if (p[i] == '\0' && i == 2 && p[1] == ':') continue;
#endif
      char saved = p[i];
      p[i] = '\0';
      if (p[0] != 0 && make_dir(p) != 0 && errno != EEXIST) {
        p[i] = saved;
        return 0;
      }
      p[i] = saved;
    }
  }
  return 1;
}

int32_t jc_file_delete(int64_t o) {
  int64_t path = file_path(o);
  jc_security_check_delete(path);
  char *p = cstr(path);
  struct stat st;
  if (stat(p, &st) == 0 && S_ISDIR(st.st_mode)) return rmdir(p) == 0;
  return unlink(p) == 0;
}

int32_t jc_file_createNewFile(int64_t o) {
  int64_t path = file_path(o);
  jc_security_check_write(path);
  FILE *f = jc_sys_fopen(cstr(path), "rb");
  if (f != NULL) {
    fclose(f);
    return 0;
  }
  f = jc_sys_fopen(cstr(file_path(o)), "wb");
  if (f == NULL) return 0;
  fclose(f);
  return 1;
}

typedef struct jc_delete_path {
  char *path;
  struct jc_delete_path *next;
} jc_delete_path;

static pthread_mutex_t g_delete_mu = PTHREAD_MUTEX_INITIALIZER;
static jc_delete_path *g_delete_head;

void jc_file_deleteOnExit(int64_t o) {
  if (o == 0) jc_throw_null();
  char *p = cstr(file_path(o));
  if (p == NULL || p[0] == '\0') return;
  size_t n = strlen(p);
  char *copy = (char *)malloc(n + 1);
  if (copy == NULL) return;
  memcpy(copy, p, n + 1);
  pthread_mutex_lock(&g_delete_mu);
  for (jc_delete_path *e = g_delete_head; e != NULL; e = e->next) {
    if (strcmp(e->path, copy) == 0) {
      pthread_mutex_unlock(&g_delete_mu);
      free(copy);
      return;
    }
  }
  jc_delete_path *node = (jc_delete_path *)malloc(sizeof *node);
  if (node == NULL) {
    pthread_mutex_unlock(&g_delete_mu);
    free(copy);
    return;
  }
  node->path = copy;
  node->next = g_delete_head;
  g_delete_head = node;
  pthread_mutex_unlock(&g_delete_mu);
}

void jc_file_cleanup_on_exit(void) {
  pthread_mutex_lock(&g_delete_mu);
  jc_delete_path *list = g_delete_head;
  g_delete_head = NULL;
  pthread_mutex_unlock(&g_delete_mu);
  while (list != NULL) {
    jc_delete_path *next = list->next;
    if (list->path != NULL) {
      remove(list->path);
      free(list->path);
    }
    free(list);
    list = next;
  }
}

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
    snprintf(full, n, "%s%c%s", parent, IO_SEP, names[i]);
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
  int32_t memmark;
  /* writable memory streams (request bodies) keep a growable buffer */
  uint8_t *wbuf;
  int32_t wlen;
  int32_t wcap;
  /* callback-backed output streams (HTTP chunked/fixed streaming) */
  void *cb_ctx;
  jc_stream_write_fn on_write;
  jc_stream_read_fn on_read;
  jc_stream_notify_fn on_flush;
  jc_stream_notify_fn on_close;
  /* wrappers, pushback, sequences, pipes and mark buffers */
  int32_t kind; /* 0 direct, 1 wrapper, 2 pushback, 3 sequence, 4 pipe in, 5 pipe out */
  int64_t inner;
  uint8_t *pb;
  int32_t pbcap;
  int32_t pbpos;
  int64_t seq_a;
  int64_t seq_b;
  int64_t seq_cur;
  int64_t seq_enum;
  int32_t seq_stage;
  void *pipe;
  uint8_t *markbuf;
  int32_t marklen;
  int32_t markcap;
  int32_t markpos;
  int32_t marking;
  int32_t marklimit;
  int32_t closed;
  int64_t fdobj;
} jc_stream;

enum {
  JC_SK_DIRECT = 0,
  JC_SK_WRAPPER = 1,
  JC_SK_PUSHBACK = 2,
  JC_SK_SEQUENCE = 3,
  JC_SK_PIPE_IN = 4,
  JC_SK_PIPE_OUT = 5
};

/* Piped byte streams share this ring buffer between endpoints. */
typedef struct jc_bytepipe {
  uint8_t *buf;
  int32_t cap;
  int32_t head;
  int32_t count;
  int32_t writer_closed;
  int32_t reader_closed;
  int64_t reader_obj;
  int64_t writer_obj;
  pthread_mutex_t mu;
  pthread_cond_t not_empty;
  pthread_cond_t not_full;
} jc_bytepipe;

static jc_stream *stream_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_stream *s = *(jc_stream **)((char *)(intptr_t)o + 8);
  if (s == NULL || (s->fp == NULL && s->mem == NULL && s->wbuf == NULL &&
                    s->on_write == NULL && s->on_read == NULL && s->kind == JC_SK_DIRECT)) {
    throw_io("java/io/IOException", "stream closed");
  }
  return s;
}

static jc_stream *stream_state(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_stream *s = *(jc_stream **)((char *)(intptr_t)o + 8);
  if (s == NULL) throw_io("java/io/IOException", "Stream closed");
  return s;
}

static int class_is(int64_t o, const char *name) {
  jc_class *k = jc_class_of(o);
  return k != NULL && strcmp(k->name, name) == 0;
}

static int class_extends(int64_t o, const char *name) {
  jc_class *k = jc_class_of(o);
  for (; k != NULL; k = k->super) {
    if (strcmp(k->name, name) == 0) return 1;
  }
  return 0;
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
  memset(s, 0, sizeof *s);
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
  if (strchr(mode, 'r') != NULL || strchr(mode, '+') != NULL) jc_security_check_read(path);
  if (strchr(mode, 'w') != NULL || strchr(mode, 'a') != NULL || strchr(mode, '+') != NULL)
    jc_security_check_write(path);
  FILE *f = jc_sys_fopen(cstr(path), mode);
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

/* InflaterInputStream/GZIPInputStream and the other stream wrappers keep
 * their own state at offset +8 instead of a jc_stream, so the generic
 * byte-stream helpers dispatch on the runtime class. */
static int32_t is_zip_stream(int64_t o) {
  return class_is(o, "java/util/zip/InflaterInputStream") ||
         class_is(o, "java/util/zip/GZIPInputStream");
}

static int32_t is_zip_input(int64_t o) {
  return class_is(o, "java/util/zip/ZipInputStream") ||
         class_is(o, "java/util/jar/JarInputStream");
}

static int32_t is_checked_input(int64_t o) {
  return class_is(o, "java/util/zip/CheckedInputStream");
}

static int32_t is_digest_input(int64_t o) {
  return class_is(o, "java/security/DigestInputStream");
}

static int32_t is_input_wrapper(int64_t o) {
  return is_zip_stream(o) || is_zip_input(o) || is_checked_input(o) || is_digest_input(o);
}

static int32_t is_gzip_output(int64_t o) {
  return class_is(o, "java/util/zip/GZIPOutputStream");
}

static int32_t is_deflater_output(int64_t o) {
  return class_is(o, "java/util/zip/GZIPOutputStream") ||
         class_is(o, "java/util/zip/DeflaterOutputStream");
}

static int32_t is_checked_output(int64_t o) {
  return class_is(o, "java/util/zip/CheckedOutputStream");
}

static int32_t is_zip_output(int64_t o) {
  return class_is(o, "java/util/zip/ZipOutputStream") ||
         class_is(o, "java/util/jar/JarOutputStream");
}

static int32_t is_output_wrapper(int64_t o) {
  return is_deflater_output(o) || is_checked_output(o) || is_zip_output(o);
}

/* --------------------------- byte pipes */

static void pipe_fail(jc_bytepipe *p, const char *msg) {
  pthread_mutex_unlock(&p->mu);
  throw_io("java/io/IOException", msg);
}

static jc_bytepipe *new_bytepipe(int32_t cap) {
  if (cap <= 0) jc_throw_illegal_argument("Pipe size <= 0");
  jc_bytepipe *p = (jc_bytepipe *)GC_MALLOC(sizeof(jc_bytepipe));
  memset(p, 0, sizeof *p);
  p->cap = cap;
  p->buf = (uint8_t *)GC_MALLOC((size_t)cap);
  pthread_mutex_init(&p->mu, NULL);
  pthread_cond_init(&p->not_empty, NULL);
  pthread_cond_init(&p->not_full, NULL);
  return p;
}

static int32_t bytepipe_read1(jc_bytepipe *p) {
  if (p == NULL) throw_io("java/io/IOException", "Pipe not connected");
  pthread_mutex_lock(&p->mu);
  for (;;) {
    if (p->writer_obj == 0) {
      pthread_mutex_unlock(&p->mu);
      throw_io("java/io/IOException", "Pipe not connected");
    }
    if (p->reader_closed) {
      pthread_mutex_unlock(&p->mu);
      throw_io("java/io/IOException", "Pipe closed");
    }
    if (p->count > 0) break;
    if (p->writer_closed) {
      pthread_mutex_unlock(&p->mu);
      return -1;
    }
    jc_cond_wait(&p->not_empty, &p->mu);
  }
  uint8_t b = p->buf[p->head];
  p->head = (p->head + 1) % p->cap;
  p->count--;
  jc_cond_signal(&p->not_full);
  pthread_mutex_unlock(&p->mu);
  return b;
}

static int32_t bytepipe_read_arr(jc_bytepipe *p, uint8_t *dst, int32_t len) {
  if (len <= 0) return 0;
  if (p == NULL) throw_io("java/io/IOException", "Pipe not connected");
  pthread_mutex_lock(&p->mu);
  for (;;) {
    if (p->writer_obj == 0) {
      pthread_mutex_unlock(&p->mu);
      throw_io("java/io/IOException", "Pipe not connected");
    }
    if (p->reader_closed) {
      pthread_mutex_unlock(&p->mu);
      throw_io("java/io/IOException", "Pipe closed");
    }
    if (p->count > 0) break;
    if (p->writer_closed) {
      pthread_mutex_unlock(&p->mu);
      return -1;
    }
    jc_cond_wait(&p->not_empty, &p->mu);
  }
  int32_t n = 0;
  while (n < len && p->count > 0) {
    dst[n++] = p->buf[p->head];
    p->head = (p->head + 1) % p->cap;
    p->count--;
  }
  jc_cond_broadcast(&p->not_full);
  pthread_mutex_unlock(&p->mu);
  return n;
}

static void bytepipe_write(jc_bytepipe *p, const uint8_t *data, int32_t len) {
  if (len <= 0) return;
  pthread_mutex_lock(&p->mu);
  if (p->writer_obj == 0) {
    pthread_mutex_unlock(&p->mu);
    throw_io("java/io/IOException", "Pipe not connected");
  }
  int32_t done = 0;
  while (done < len) {
    if (p->writer_closed || p->reader_closed) pipe_fail(p, "Pipe closed");
    while (p->count == p->cap) {
      if (p->writer_closed || p->reader_closed) pipe_fail(p, "Pipe closed");
      jc_cond_wait(&p->not_full, &p->mu);
    }
    int32_t tail = (p->head + p->count) % p->cap;
    while (done < len && p->count < p->cap) {
      p->buf[tail] = data[done++];
      tail = (tail + 1) % p->cap;
      p->count++;
    }
    jc_cond_broadcast(&p->not_empty);
  }
  pthread_mutex_unlock(&p->mu);
}

static int32_t bytepipe_available(jc_bytepipe *p) {
  pthread_mutex_lock(&p->mu);
  int32_t n = p->count;
  pthread_mutex_unlock(&p->mu);
  return n;
}

static void bytepipe_close_writer(jc_bytepipe *p) {
  if (p == NULL) return;
  pthread_mutex_lock(&p->mu);
  p->writer_closed = 1;
  jc_cond_broadcast(&p->not_empty);
  jc_cond_broadcast(&p->not_full);
  pthread_mutex_unlock(&p->mu);
}

static void bytepipe_close_reader(jc_bytepipe *p) {
  if (p == NULL) return;
  pthread_mutex_lock(&p->mu);
  p->reader_closed = 1;
  p->head = 0;
  p->count = 0;
  jc_cond_broadcast(&p->not_empty);
  jc_cond_broadcast(&p->not_full);
  pthread_mutex_unlock(&p->mu);
}

/* --------------------------- sequence enumeration */

static int64_t enum_next_value(int64_t e, int32_t *ok) {
  *ok = 0;
  if (e == 0) return 0;
  jc_class *iface = jc_class_for_name("java/util/Enumeration");
  if (iface == NULL) return 0;
  void *has = jc_itab_lookup_opt(jc_class_of(e), iface, "hasMoreElements", "()Z");
  if (has == NULL) return 0;
  int64_t more = ((int64_t (*)(int64_t))has)(e);
  if (!more) return 0;
  void *next = jc_itab_lookup_opt(jc_class_of(e), iface, "nextElement", "()Ljava/lang/Object;");
  if (next == NULL) return 0;
  *ok = 1;
  return ((int64_t (*)(int64_t))next)(e);
}

static int32_t sequence_advance(jc_stream *s) {
  if (s->seq_enum != 0) {
    int32_t ok = 0;
    int64_t nxt = enum_next_value(s->seq_enum, &ok);
    if (ok) {
      s->seq_cur = nxt;
      return 1;
    }
    s->seq_enum = 0;
    s->seq_cur = 0;
    return 0;
  }
  if (s->seq_stage == 0 && s->seq_b != 0) {
    s->seq_cur = s->seq_b;
    s->seq_stage = 1;
    return 1;
  }
  s->seq_cur = 0;
  return 0;
}

/* --------------------------- generic input dispatch */

static int32_t stream_read1_state(int64_t o, jc_stream *s) {
  if (s->kind == JC_SK_WRAPPER) {
    if (s->marking) {
      if (s->markpos < s->marklen) return s->markbuf[s->markpos++];
      int32_t c = jc_is_read1(s->inner);
      if (c < 0) return c;
      if (s->marklen == s->markcap) {
        int32_t cap = s->markcap ? s->markcap * 2 : 64;
        uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)cap);
        if (s->marklen > 0) memcpy(grown, s->markbuf, (size_t)s->marklen);
        s->markbuf = grown;
        s->markcap = cap;
      }
      s->markbuf[s->marklen++] = (uint8_t)c;
      if (s->marklen > s->marklimit) {
        s->marking = 0;
        s->marklen = 0;
        s->markpos = 0;
      } else {
        s->markpos = s->marklen;
      }
      return c;
    }
    return jc_is_read1(s->inner);
  }
  if (s->kind == JC_SK_PUSHBACK) {
    if (s->pbpos < s->pbcap) return s->pb[s->pbpos++];
    return jc_is_read1(s->inner);
  }
  if (s->kind == JC_SK_SEQUENCE) {
    for (;;) {
      if (s->seq_cur == 0) {
        if (!sequence_advance(s)) return -1;
      }
      int32_t c = jc_is_read1(s->seq_cur);
      if (c >= 0) return c;
      s->seq_cur = 0;
    }
  }
  if (s->kind == JC_SK_PIPE_IN) return bytepipe_read1((jc_bytepipe *)s->pipe);
  if (s->on_read != NULL) {
    uint8_t b;
    int32_t n = s->on_read(s->cb_ctx, &b, 1);
    if (n <= 0) return -1;
    return b;
  }
  if (s->mem != NULL) {
    if (s->mempos >= s->memlen) return -1;
    return s->mem[s->mempos++];
  }
  if (s->fp == NULL) throw_io("java/io/IOException", "stream closed");
  wait_readable_fp(s->fp);
  int c = fgetc(s->fp);
  return c == EOF ? -1 : c;
}

int32_t jc_is_read1(int64_t o) {
  if (o == 0) jc_throw_null();
  if (is_zip_stream(o)) return jc_inflater_stream_read1(o);
  if (is_zip_input(o)) return jc_zipin_read1(o);
  if (is_checked_input(o)) return jc_checked_in_read1(o);
  if (is_digest_input(o)) return jc_digest_in_read1(o);
  if (class_is(o, "java/io/DataInputStream")) {
    int64_t inner = *(int64_t *)((char *)(intptr_t)o + 8);
    if (inner == 0) jc_throw_null();
    return jc_is_read1(inner);
  }
  jc_stream *s = stream_state(o);
  return stream_read1_state(o, s);
}

int32_t jc_is_read_arr(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (is_zip_stream(o)) return jc_inflater_stream_read(o, arr, off, len);
  if (is_zip_input(o)) return jc_zipin_read_arr(o, arr, off, len);
  if (is_checked_input(o)) return jc_checked_in_read_arr(o, arr, off, len);
  if (is_digest_input(o)) return jc_digest_in_read_arr(o, arr, off, len);
  if (arr == 0) jc_throw_null();
  jc_array *a = A(arr);
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  if (len == 0) return 0;
  if (class_is(o, "java/io/DataInputStream")) {
    int64_t inner = *(int64_t *)((char *)(intptr_t)o + 8);
    if (inner == 0) jc_throw_null();
    return jc_is_read_arr(inner, arr, off, len);
  }
  jc_stream *s = stream_state(o);
  uint8_t *dst = (uint8_t *)a->data;
  if (s->kind == JC_SK_SEQUENCE) {
    for (;;) {
      if (s->seq_cur == 0 && !sequence_advance(s)) return -1;
      int32_t got = jc_is_read_arr(s->seq_cur, arr, off, len);
      if (got > 0) return got;
      s->seq_cur = 0;
      if (!sequence_advance(s)) return -1;
    }
  }
  if (s->kind == JC_SK_DIRECT && s->on_read != NULL) {
    int32_t n = s->on_read(s->cb_ctx, dst + off, len);
    return n > 0 ? n : -1;
  }
  if (s->kind == JC_SK_DIRECT && s->mem == NULL && s->fp != NULL) {
    wait_readable_fp(s->fp);
#ifndef _WIN32
    int rfd = fileno(s->fp);
    struct stat st;
    if (rfd >= 0 && fstat(rfd, &st) == 0 && !S_ISREG(st.st_mode)) {
      ssize_t n;
      do {
        n = read(rfd, dst + off, (size_t)len);
      } while (n < 0 && errno == EINTR);
      if (n <= 0) return -1;
      return (int32_t)n;
    }
#endif
    size_t n = fread(dst + off, 1, (size_t)len, s->fp);
    if (n == 0 && feof(s->fp)) return -1;
    return (int32_t)n;
  }
  if (s->kind == JC_SK_DIRECT && s->mem != NULL) {
    int32_t avail = s->memlen - s->mempos;
    int32_t n = avail < len ? avail : len;
    if (n <= 0) return -1;
    memcpy(dst + off, s->mem + s->mempos, (size_t)n);
    s->mempos += n;
    return n;
  }
  if (s->kind == JC_SK_PIPE_IN) return bytepipe_read_arr((jc_bytepipe *)s->pipe, dst + off, len);
  int32_t n = 0;
  while (n < len) {
    int32_t c = stream_read1_state(o, s);
    if (c < 0) break;
    dst[off + n++] = (uint8_t)c;
  }
  if (n == 0) return -1;
  return n;
}

int32_t jc_is_read_arr_all(int64_t o, int64_t arr) {
  if (is_zip_stream(o)) return jc_inflater_stream_read(o, arr, 0, -1);
  if (is_zip_input(o)) return jc_zipin_read_arr(o, arr, 0, -1);
  if (is_checked_input(o)) return jc_checked_in_read_arr(o, arr, 0, -1);
  if (is_digest_input(o)) return jc_digest_in_read_arr(o, arr, 0, -1);
  if (arr == 0) jc_throw_null();
  return jc_is_read_arr(o, arr, 0, A(arr)->length);
}

int64_t jc_is_skip(int64_t o, int64_t n) {
  if (n <= 0) return 0;
  if (is_checked_input(o)) return jc_checked_in_skip(o, n);
  if (is_digest_input(o)) return jc_digest_in_skip(o, n);
  int64_t done = 0;
  while (done < n) {
    int32_t c = jc_is_read1(o);
    if (c < 0) break;
    done++;
  }
  return done;
}

int32_t jc_is_available(int64_t o) {
  if (o == 0) jc_throw_null();
  if (is_checked_input(o)) return jc_checked_in_available(o);
  if (is_digest_input(o)) return jc_digest_in_available(o);
  if (is_input_wrapper(o)) return 0;
  if (class_is(o, "java/io/ByteArrayOutputStream")) return 0;
  if (class_is(o, "java/io/DataInputStream")) {
    int64_t inner = *(int64_t *)((char *)(intptr_t)o + 8);
    return inner ? jc_is_available(inner) : 0;
  }
  jc_stream *s = stream_state(o);
  if (s->kind == JC_SK_PUSHBACK)
    return (s->pbcap - s->pbpos) + jc_is_available(s->inner);
  if (s->kind == JC_SK_WRAPPER) {
    int32_t n = jc_is_available(s->inner);
    if (s->marking && s->markbuf) n += s->marklen - s->markpos;
    return n;
  }
  if (s->kind == JC_SK_SEQUENCE) {
    if (s->seq_cur == 0 && !sequence_advance(s)) return 0;
    return s->seq_cur ? jc_is_available(s->seq_cur) : 0;
  }
  if (s->kind == JC_SK_PIPE_IN) return bytepipe_available((jc_bytepipe *)s->pipe);
  if (s->on_read != NULL) return 0;
  if (s->mem != NULL) return s->memlen - s->mempos;
  if (s->fp == NULL) return 0;
  long pos = ftell(s->fp);
  if (pos < 0) return 0;
  if (fseek(s->fp, 0, SEEK_END) != 0) return 0;
  long end = ftell(s->fp);
  fseek(s->fp, pos, SEEK_SET);
  if (end < pos) return 0;
  return (int32_t)(end - pos);
}

void jc_is_mark(int64_t o, int32_t readAhead) {
  if (o == 0) jc_throw_null();
  if (class_extends(o, "java/io/PushbackInputStream")) return;
  if (class_extends(o, "java/io/BufferedInputStream")) {
    jc_stream *s = stream_state(o);
    s->marking = 1;
    s->marklen = 0;
    s->markpos = 0;
    s->marklimit = readAhead < 0 ? 0 : (readAhead > 65536 ? 65536 : readAhead);
    return;
  }
  if (class_is(o, "java/io/ByteArrayInputStream")) {
    jc_stream *s = stream_state(o);
    s->memmark = s->mempos;
    return;
  }
  if (class_extends(o, "java/io/FilterInputStream")) {
    jc_stream *s = stream_state(o);
    jc_is_mark(s->inner, readAhead);
    return;
  }
  /* Default InputStream.mark is a no-op. */
  (void)readAhead;
}

void jc_is_reset(int64_t o) {
  if (o == 0) jc_throw_null();
  if (class_extends(o, "java/io/PushbackInputStream"))
    throw_io("java/io/IOException", "mark/reset not supported");
  if (class_extends(o, "java/io/BufferedInputStream")) {
    jc_stream *s = stream_state(o);
    if (!s->marking) throw_io("java/io/IOException", "Resetting to invalid mark");
    s->markpos = 0;
    return;
  }
  if (class_is(o, "java/io/ByteArrayInputStream")) {
    jc_stream *s = stream_state(o);
    if (s->memmark < 0 || s->memmark > s->memlen)
      throw_io("java/io/IOException", "Resetting to invalid mark");
    s->mempos = s->memmark;
    return;
  }
  if (class_extends(o, "java/io/FilterInputStream")) {
    jc_stream *s = stream_state(o);
    jc_is_reset(s->inner);
    return;
  }
  throw_io("java/io/IOException", "mark/reset not supported");
}

int32_t jc_is_markSupported(int64_t o) {
  if (o == 0) jc_throw_null();
  if (class_extends(o, "java/io/PushbackInputStream")) return 0;
  if (class_extends(o, "java/io/BufferedInputStream")) return 1;
  if (class_is(o, "java/io/ByteArrayInputStream")) return 1;
  if (class_extends(o, "java/io/FilterInputStream")) {
    jc_stream *s = stream_state(o);
    return jc_is_markSupported(s->inner);
  }
  return 0;
}

int64_t jc_is_read_all_bytes(int64_t o) {
  int32_t cap = 256, len = 0;
  uint8_t *buf = (uint8_t *)GC_MALLOC((size_t)cap);
  for (;;) {
    if (len == cap) {
      cap *= 2;
      uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)cap);
      if (len > 0) memcpy(grown, buf, (size_t)len);
      buf = grown;
    }
    int32_t n = jc_stream_read_bytes(o, buf + len, cap - len);
    if (n <= 0) break;
    len += n;
  }
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), len, 1);
  if (len > 0) memcpy(a->data, buf, (size_t)len);
  return (int64_t)(intptr_t)a;
}

int64_t jc_is_read_nbytes(int64_t o, int32_t n) {
  if (n < 0) jc_throw_illegal_argument("len < 0");
  uint8_t *buf = (uint8_t *)GC_MALLOC((size_t)(n > 0 ? n : 1));
  int32_t got = 0;
  while (got < n) {
    int32_t r = jc_stream_read_bytes(o, buf + got, n - got);
    if (r <= 0) break;
    got += r;
  }
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), got, 1);
  if (got > 0) memcpy(a->data, buf, (size_t)got);
  return (int64_t)(intptr_t)a;
}

int32_t jc_is_read_nbytes_arr(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = A(arr);
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  uint8_t *dst = (uint8_t *)a->data + off;
  int32_t got = 0;
  while (got < len) {
    int32_t r = jc_stream_read_bytes(o, dst + got, len - got);
    if (r <= 0) break;
    got += r;
  }
  return got;
}

int64_t jc_is_transferTo(int64_t o, int64_t out) {
  if (out == 0) jc_throw_null();
  uint8_t buf[8192];
  int64_t total = 0;
  for (;;) {
    int32_t n = jc_stream_read_bytes(o, buf, (int32_t)sizeof buf);
    if (n <= 0) break;
    jc_out_write_bytes_any(out, buf, n);
    total += n;
  }
  return total;
}

void jc_is_skipNBytes(int64_t o, int64_t n) {
  int64_t skipped = jc_is_skip(o, n);
  if (skipped < n) {
    jc_class *k = jc_class_for_name("java/io/EOFException");
    if (k == NULL) k = jc_class_for_name("java/io/IOException");
    jc_throw_class(k, "unexpected end of stream");
  }
}

static void fd_invalidate(int64_t o);

void jc_is_close_any(int64_t o) {
  if (o == 0) return;
  if (class_is(o, "java/io/ByteArrayOutputStream")) return;
  if (class_is(o, "java/io/DataOutputStream")) {
    int64_t inner = *(int64_t *)((char *)(intptr_t)o + 8);
    if (inner) jc_is_close_virtual(inner);
    return;
  }
  if (is_zip_output(o)) {
    if (class_is(o, "java/util/jar/JarOutputStream")) jc_jarout_close(o);
    else jc_zipout_close(o);
    return;
  }
  if (is_deflater_output(o)) { jc_gzipout_close(o); return; }
  if (is_checked_output(o)) { jc_checked_out_close(o); return; }
  if (class_is(o, "java/io/PrintStream")) { jc_writer_close(o); return; }
  if (is_zip_stream(o)) {
    jc_inflater_stream_close(o);
    return;
  }
  if (is_zip_input(o)) {
    jc_zipin_close(o);
    return;
  }
  if (is_checked_input(o)) {
    jc_checked_in_close(o);
    return;
  }
  if (is_digest_input(o)) {
    jc_digest_in_close(o);
    return;
  }
  if (class_is(o, "java/io/DataInputStream")) {
    int64_t inner = *(int64_t *)((char *)(intptr_t)o + 8);
    if (inner) jc_is_close_virtual(inner);
    return;
  }
  jc_stream *s = *(jc_stream **)((char *)(intptr_t)o + 8);
  if (s == NULL) return;
  if (s->kind == JC_SK_WRAPPER || s->kind == JC_SK_PUSHBACK) {
    if (!s->closed) {
      s->closed = 1;
      if (s->inner) jc_is_close_virtual(s->inner);
    }
    return;
  }
  if (s->kind == JC_SK_SEQUENCE) {
    if (!s->closed) {
      s->closed = 1;
      if (s->seq_cur) jc_is_close_virtual(s->seq_cur);
      if (s->seq_a && s->seq_a != s->seq_cur) jc_is_close_virtual(s->seq_a);
      if (s->seq_b && s->seq_b != s->seq_cur && s->seq_b != s->seq_a) jc_is_close_virtual(s->seq_b);
      if (s->seq_enum) {
        for (;;) {
          int32_t ok = 0;
          int64_t nxt = enum_next_value(s->seq_enum, &ok);
          if (!ok) break;
          if (nxt && nxt != s->seq_cur) jc_is_close_virtual(nxt);
        }
        s->seq_enum = 0;
      }
    }
    return;
  }
  if (s->kind == JC_SK_PIPE_IN) {
    if (!s->closed) {
      s->closed = 1;
      bytepipe_close_reader((jc_bytepipe *)s->pipe);
    }
    return;
  }
  if (s->kind == JC_SK_PIPE_OUT) {
    if (!s->closed) {
      s->closed = 1;
      if (s->pipe) bytepipe_close_writer((jc_bytepipe *)s->pipe);
    }
    return;
  }
  if (s->on_close != NULL) {
    jc_stream_notify_fn cb = s->on_close;
    void *ctx = s->cb_ctx;
    s->on_write = NULL;
    s->on_read = NULL;
    s->on_flush = NULL;
    s->on_close = NULL;
    cb(ctx);
    return;
  }
  if (s->fdobj != 0) fd_invalidate(s->fdobj);
  if (s->fp != NULL && s->owned) fclose(s->fp);
  s->fp = NULL;
  s->mem = NULL;
  s->memlen = 0;
  s->mempos = 0;
  s->closed = 1;
}

void jc_is_close(int64_t o) { jc_is_close_any(o); }

void jc_is_close_virtual(int64_t o) {
  if (o == 0) return;
  if (jc_reflect_call_close(o)) return;
  jc_is_close_any(o);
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
  memset(s, 0, sizeof *s);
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
 * NULL when it is not memory backed), consuming them. */
const char *jc_stream_take_remaining(int64_t o, int32_t *outLen) {
  if (o == 0) jc_throw_null();
  if (class_is(o, "java/io/DataInputStream")) {
    return jc_stream_take_remaining(*(int64_t *)((char *)(intptr_t)o + 8), outLen);
  }
  jc_stream *s = stream_state(o);
  if (s->kind == JC_SK_WRAPPER || s->kind == JC_SK_PUSHBACK) {
    if (s->kind == JC_SK_PUSHBACK && s->pbpos < s->pbcap) return NULL;
    return jc_stream_take_remaining(s->inner, outLen);
  }
  if (s->mem == NULL) return NULL;
  int32_t avail = s->memlen - s->mempos;
  const char *p = (const char *)(s->mem + s->mempos);
  s->mempos = s->memlen;
  *outLen = avail > 0 ? avail : 0;
  return p;
}

/* jc_stream_read_bytes reads up to n bytes; -1 on EOF. */
int32_t jc_stream_read_bytes(int64_t o, void *dst, int32_t n) {
  if (o == 0) jc_throw_null();
  if (n <= 0) return 0;
  if (is_zip_stream(o)) {
    if (n == 1) {
      int32_t c = jc_inflater_stream_read1(o);
      if (c < 0) return -1;
      *(uint8_t *)dst = (uint8_t)c;
      return 1;
    }
    jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), n, 1);
    int32_t got = jc_inflater_stream_read(o, (int64_t)(intptr_t)a, 0, n);
    if (got > 0) memcpy(dst, a->data, (size_t)got);
    return got;
  }
  if (is_zip_input(o)) {
    jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), n, 1);
    int32_t got = jc_zipin_read_arr(o, (int64_t)(intptr_t)a, 0, n);
    if (got > 0) memcpy(dst, a->data, (size_t)got);
    return got;
  }
  if (is_checked_input(o)) return jc_checked_in_read_into(o, dst, n);
  if (is_digest_input(o)) return jc_digest_in_read_into(o, dst, n);
  if (class_is(o, "java/io/DataInputStream")) {
    int64_t inner = *(int64_t *)((char *)(intptr_t)o + 8);
    if (inner == 0) jc_throw_null();
    return jc_stream_read_bytes(inner, dst, n);
  }
  jc_stream *s = stream_state(o);
  if (s->kind == JC_SK_DIRECT) {
    if (s->on_read != NULL) {
      int32_t got = s->on_read(s->cb_ctx, dst, n);
      return got > 0 ? got : -1;
    }
    if (s->mem != NULL) {
      int32_t avail = s->memlen - s->mempos;
      int32_t k = avail < n ? avail : n;
      if (k <= 0) return -1;
      memcpy(dst, s->mem + s->mempos, (size_t)k);
      s->mempos += k;
      return k;
    }
    if (s->fp != NULL) {
      wait_readable_fp(s->fp);
      size_t got = fread(dst, 1, (size_t)n, s->fp);
      if (got == 0 && feof(s->fp)) return -1;
      return (int32_t)got;
    }
  }
  if (s->kind == JC_SK_PIPE_IN) return bytepipe_read_arr((jc_bytepipe *)s->pipe, (uint8_t *)dst, n);
  uint8_t *out = (uint8_t *)dst;
  int32_t got = 0;
  while (got < n) {
    int32_t c = stream_read1_state(o, s);
    if (c < 0) break;
    out[got++] = (uint8_t)c;
  }
  return got == 0 ? -1 : got;
}

/* jc_stream_slurp reads the rest of a stream into a fresh buffer. */
char *jc_stream_slurp(int64_t o, int32_t *outLen) {
  int32_t cap = 4096, n = 0;
  char *out = (char *)GC_MALLOC((size_t)cap);
  for (;;) {
    if (n == cap) {
      cap *= 2;
      char *grown = (char *)GC_MALLOC((size_t)cap);
      memcpy(grown, out, (size_t)n);
      out = grown;
    }
    int32_t got = jc_stream_read_bytes(o, out + n, cap - n);
    if (got <= 0) break;
    n += got;
  }
  *outLen = n;
  return out;
}

/* --------------------------- generic output dispatch */

void jc_out_write_bytes_any(int64_t o, const uint8_t *p, int32_t n) {
  if (o == 0) jc_throw_null();
  if (n <= 0) return;
  if (class_is(o, "java/io/ByteArrayOutputStream")) {
    jc_baos_write_raw(o, p, n);
    return;
  }
  if (class_is(o, "java/io/DataOutputStream")) {
    int64_t inner = *(int64_t *)((char *)(intptr_t)o + 8);
    if (inner == 0) jc_throw_null();
    jc_out_write_bytes_any(inner, p, n);
    return;
  }
  if (is_deflater_output(o)) {
    jc_gzipout_write_bytes(o, p, n);
    return;
  }
  if (is_checked_output(o)) {
    jc_checked_out_write_bytes(o, p, n);
    return;
  }
  if (is_zip_output(o)) {
    jc_zipout_write_bytes(o, p, n);
    return;
  }
  if (class_is(o, "java/io/PrintStream")) {
    jc_writer_write_bytes(o, p, n);
    return;
  }
  jc_stream *s = stream_state(o);
  if (s->kind == JC_SK_WRAPPER) {
    jc_out_write_bytes_any(s->inner, p, n);
    return;
  }
  if (s->kind == JC_SK_PIPE_OUT) {
    if (s->pipe == NULL) throw_io("java/io/IOException", "Pipe not connected");
    bytepipe_write((jc_bytepipe *)s->pipe, p, n);
    return;
  }
  if (s->on_write != NULL) {
    s->on_write(s->cb_ctx, p, n);
    return;
  }
  if (s->fp == NULL) {
    if (s->wcap == 0) {
      s->wcap = 128;
      s->wbuf = (uint8_t *)GC_MALLOC((size_t)s->wcap);
    }
    if (s->wlen + n > s->wcap) {
      int32_t cap = s->wcap;
      while (s->wlen + n > cap) cap *= 2;
      uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)cap);
      if (s->wlen > 0) memcpy(grown, s->wbuf, (size_t)s->wlen);
      s->wbuf = grown;
      s->wcap = cap;
    }
    memcpy(s->wbuf + s->wlen, p, (size_t)n);
    s->wlen += n;
    return;
  }
  fwrite(p, 1, (size_t)n, s->fp);
  fflush(s->fp);
}

void jc_filter_out_write_arr_cb(int64_t o, int64_t arr, int32_t off, int32_t len,
                                const jc_class *expect, void *fn) {
  if (arr == 0) jc_throw_null();
  jc_array *a = A(arr);
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  uint8_t *src = (uint8_t *)a->data + off;
  int32_t use_fn = fn != NULL && (expect == NULL || jc_class_of(o) == expect);
  for (int32_t i = 0; i < len; i++) {
    if (use_fn) ((void (*)(int64_t, int64_t))fn)(o, (int64_t)(int8_t)src[i]);
    else jc_os_write1(o, src[i]);
  }
}

void jc_filter_out_write1_cb(int64_t o, int32_t b, const jc_class *expect, void *fn) {
  if (fn != NULL && (expect == NULL || jc_class_of(o) == expect)) {
    ((void (*)(int64_t, int64_t))fn)(o, (int64_t)b);
  } else {
    jc_os_write1(o, b);
  }
}

void jc_stream_write_bytes(int64_t o, const void *src, int32_t n) {
  jc_out_write_bytes_any(o, (const uint8_t *)src, n);
}

/* --------------------------- FileDescriptor */

typedef struct jc_fd {
  int32_t fd;
  int32_t closed;
  int32_t standard;
} jc_fd;

static jc_fd *fd_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_fd *f = *(jc_fd **)((char *)(intptr_t)o + 8);
  if (f == NULL) {
    f = (jc_fd *)GC_MALLOC(sizeof(jc_fd));
    f->fd = -1;
    *(jc_fd **)((char *)(intptr_t)o + 8) = f;
  }
  return f;
}

static void fd_invalidate(int64_t o) {
  if (o == 0) return;
  jc_fd *f = *(jc_fd **)((char *)(intptr_t)o + 8);
  if (f != NULL) {
    f->fd = -1;
    f->closed = 1;
  }
}

static int64_t new_fd_obj(int32_t fd, int32_t standard) {
  jc_class *k = jc_class_for_name("java/io/FileDescriptor");
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  jc_fd *f = (jc_fd *)GC_MALLOC(sizeof(jc_fd));
  f->fd = fd;
  f->closed = 0;
  f->standard = standard;
  *(jc_fd **)((char *)(intptr_t)o + 8) = f;
  return o;
}

void jc_fd_init(int64_t o) {
  jc_fd *f = (jc_fd *)GC_MALLOC(sizeof(jc_fd));
  f->fd = -1;
  f->closed = 0;
  f->standard = 0;
  *(jc_fd **)((char *)(intptr_t)o + 8) = f;
}

int32_t jc_fd_valid(int64_t o) { jc_fd *f = fd_of(o); return f->fd >= 0 && !f->closed; }

void jc_fd_sync(int64_t o) {
  jc_fd *f = fd_of(o);
  if (f->fd < 0 || f->closed) {
    jc_class *k = jc_class_for_name("java/io/SyncFailedException");
    if (k == NULL) k = jc_class_for_name("java/io/IOException");
    jc_throw_class(k, "Invalid file descriptor");
  }
#ifndef _WIN32
  if (f->standard == 0 && fsync(f->fd) != 0) {
    jc_class *k = jc_class_for_name("java/io/SyncFailedException");
    if (k == NULL) k = jc_class_for_name("java/io/IOException");
    jc_throw_class(k, "sync failed");
  }
#else
  if (f->standard == 0 && _commit(f->fd) != 0) {
    jc_class *k = jc_class_for_name("java/io/SyncFailedException");
    if (k == NULL) k = jc_class_for_name("java/io/IOException");
    jc_throw_class(k, "sync failed");
  }
#endif
}

int64_t jc_fd_in(void) { static int64_t o; if (!o) o = new_fd_obj(0, 1); return o; }
int64_t jc_fd_out(void) { static int64_t o; if (!o) o = new_fd_obj(1, 1); return o; }
int64_t jc_fd_err(void) { static int64_t o; if (!o) o = new_fd_obj(2, 1); return o; }

static FILE *open_fd_dup(int64_t fdObj, const char *mode) {
  jc_fd *f = fd_of(fdObj);
  if (f->fd < 0 || f->closed) throw_io("java/io/IOException", "Invalid file descriptor");
#ifdef _WIN32
  int d = _dup(f->fd);
  FILE *fp = d < 0 ? NULL : _fdopen(d, mode);
#else
  int d = dup(f->fd);
  FILE *fp = d < 0 ? NULL : fdopen(d, mode);
#endif
  if (fp == NULL) throw_io("java/io/IOException", "Cannot open file descriptor");
  prepare_fp(fp);
  return fp;
}

void jc_is_init_fd(int64_t o, int64_t fd) {
  if (fd == 0) jc_throw_null();
  *(jc_stream **)((char *)(intptr_t)o + 8) = stream_new(open_fd_dup(fd, "rb"), 1);
}

void jc_os_init_fd(int64_t o, int64_t fd) {
  if (fd == 0) jc_throw_null();
  *(jc_stream **)((char *)(intptr_t)o + 8) = stream_new(open_fd_dup(fd, "wb"), 1);
}

int64_t jc_is_getFD(int64_t o) {
  jc_stream *s = stream_state(o);
  if (s->kind != JC_SK_DIRECT || s->fp == NULL)
    throw_io("java/io/IOException", "No file descriptor");
#ifdef _WIN32
  int fd = _fileno(s->fp);
#else
  int fd = fileno(s->fp);
#endif
  if (fd < 0) throw_io("java/io/IOException", "No file descriptor");
  int64_t fo = new_fd_obj(fd, 0);
  s->fdobj = fo;
  return fo;
}

int64_t jc_os_getFD(int64_t o) {
  jc_stream *s = stream_state(o);
  if (s->kind != JC_SK_DIRECT || s->fp == NULL)
    throw_io("java/io/IOException", "No file descriptor");
#ifdef _WIN32
  int fd = _fileno(s->fp);
#else
  int fd = fileno(s->fp);
#endif
  if (fd < 0) throw_io("java/io/IOException", "No file descriptor");
  int64_t fo = new_fd_obj(fd, 0);
  s->fdobj = fo;
  return fo;
}

/* --------------------------- new input/output stream classes */

void jc_filter_in_init(int64_t o, int64_t in) {
  if (in == 0) jc_throw_null();
  jc_stream *s = (jc_stream *)GC_MALLOC(sizeof(jc_stream));
  memset(s, 0, sizeof *s);
  s->kind = JC_SK_WRAPPER;
  s->inner = in;
  *(jc_stream **)((char *)(intptr_t)o + 8) = s;
  *(int64_t *)((char *)(intptr_t)o + 16) = in;
}

void jc_filter_out_init(int64_t o, int64_t out) {
  if (out == 0) jc_throw_null();
  jc_stream *s = (jc_stream *)GC_MALLOC(sizeof(jc_stream));
  memset(s, 0, sizeof *s);
  s->kind = JC_SK_WRAPPER;
  s->inner = out;
  *(jc_stream **)((char *)(intptr_t)o + 8) = s;
  *(int64_t *)((char *)(intptr_t)o + 16) = out;
}

void jc_pushback_in_init(int64_t o, int64_t in, int32_t size) {
  if (in == 0) jc_throw_null();
  if (size <= 0) jc_throw_illegal_argument("size <= 0");
  jc_stream *s = (jc_stream *)GC_MALLOC(sizeof(jc_stream));
  memset(s, 0, sizeof *s);
  s->kind = JC_SK_PUSHBACK;
  s->inner = in;
  s->pbcap = size;
  s->pbpos = size;
  s->pb = (uint8_t *)GC_MALLOC((size_t)size);
  *(jc_stream **)((char *)(intptr_t)o + 8) = s;
}

void jc_pushback_in_unread1(int64_t o, int32_t b) {
  jc_stream *s = stream_state(o);
  if (s->kind != JC_SK_PUSHBACK) return;
  if (s->pbpos == 0) throw_io("java/io/IOException", "Push back buffer is full");
  s->pb[--s->pbpos] = (uint8_t)(b & 0xFF);
}

void jc_pushback_in_unread_arr(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = A(arr);
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  jc_stream *s = stream_state(o);
  if (s->kind != JC_SK_PUSHBACK) return;
  if (len > s->pbpos) throw_io("java/io/IOException", "Push back buffer is full");
  s->pbpos -= len;
  memcpy(s->pb + s->pbpos, (uint8_t *)a->data + off, (size_t)len);
}

void jc_sequence_in_init2(int64_t o, int64_t s1, int64_t s2) {
  if (s1 == 0 || s2 == 0) jc_throw_null();
  jc_stream *s = (jc_stream *)GC_MALLOC(sizeof(jc_stream));
  memset(s, 0, sizeof *s);
  s->kind = JC_SK_SEQUENCE;
  s->seq_a = s1;
  s->seq_b = s2;
  s->seq_cur = s1;
  s->seq_stage = 0;
  *(jc_stream **)((char *)(intptr_t)o + 8) = s;
}

void jc_sequence_in_init_enum(int64_t o, int64_t e) {
  if (e == 0) jc_throw_null();
  jc_stream *s = (jc_stream *)GC_MALLOC(sizeof(jc_stream));
  memset(s, 0, sizeof *s);
  s->kind = JC_SK_SEQUENCE;
  s->seq_enum = e;
  s->seq_stage = 1;
  *(jc_stream **)((char *)(intptr_t)o + 8) = s;
}

void jc_piped_in_init(int64_t o, int32_t size) {
  jc_bytepipe *p = new_bytepipe(size);
  p->reader_obj = o;
  jc_stream *s = (jc_stream *)GC_MALLOC(sizeof(jc_stream));
  memset(s, 0, sizeof *s);
  s->kind = JC_SK_PIPE_IN;
  s->pipe = p;
  *(jc_stream **)((char *)(intptr_t)o + 8) = s;
}

void jc_piped_in_connect(int64_t o, int64_t out) {
  if (out == 0) jc_throw_null();
  jc_stream *si = stream_state(o);
  jc_stream *so = stream_state(out);
  jc_bytepipe *p = (jc_bytepipe *)si->pipe;
  if (p == NULL) throw_io("java/io/IOException", "Pipe not connected");
  if (p->writer_obj != 0 || so->pipe != NULL)
    throw_io("java/io/IOException", "Already connected");
  so->pipe = p;
  p->writer_obj = out;
}

void jc_piped_in_init_out(int64_t o, int64_t out, int32_t size) {
  if (out == 0) jc_throw_null();
  jc_piped_in_init(o, size);
  jc_piped_in_connect(o, out);
}

void jc_piped_out_init(int64_t o) {
  jc_stream *s = (jc_stream *)GC_MALLOC(sizeof(jc_stream));
  memset(s, 0, sizeof *s);
  s->kind = JC_SK_PIPE_OUT;
  s->pipe = NULL;
  *(jc_stream **)((char *)(intptr_t)o + 8) = s;
}

void jc_piped_out_connect(int64_t o, int64_t in) {
  if (in == 0) jc_throw_null();
  jc_stream *so = stream_state(o);
  jc_stream *si = stream_state(in);
  jc_bytepipe *p = (jc_bytepipe *)si->pipe;
  if (p == NULL) throw_io("java/io/IOException", "Pipe not connected");
  if (so->pipe != NULL || p->writer_obj != 0)
    throw_io("java/io/IOException", "Already connected");
  so->pipe = p;
  p->writer_obj = o;
}

void jc_piped_out_init_in(int64_t o, int64_t in) {
  if (in == 0) jc_throw_null();
  jc_piped_out_init(o);
  jc_piped_out_connect(o, in);
}

void jc_piped_in_close_writer(int64_t o) {
  jc_stream *s = stream_state(o);
  if (s->kind == JC_SK_PIPE_IN) bytepipe_close_writer((jc_bytepipe *)s->pipe);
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

int64_t jc_input_stream_callback(void *ctx, jc_stream_read_fn read_fn,
                                  jc_stream_notify_fn close_fn) {
  jc_stream *s = (jc_stream *)GC_MALLOC(sizeof(jc_stream));
  memset(s, 0, sizeof *s);
  s->cb_ctx = ctx;
  s->on_read = read_fn;
  s->on_close = close_fn;
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/io/InputStream"));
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
  uint8_t byte = (uint8_t)(b & 0xFF);
  jc_out_write_bytes_any(o, &byte, 1);
}

void jc_os_write_arr(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = A(arr);
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  jc_out_write_bytes_any(o, (uint8_t *)a->data + off, len);
}

void jc_os_write_raw(int64_t o, const void *src, int32_t n) {
  if (n <= 0) return;
  jc_stream *s = stream_of(o);
  if (s->on_write != NULL) {
    s->on_write(s->cb_ctx, (const uint8_t *)src, n);
    return;
  }
  if (s->fp == NULL) {
    stream_mem_write(s, (const uint8_t *)src, n);
    return;
  }
  fwrite(src, 1, (size_t)n, s->fp);
  fflush(s->fp);
}

void jc_os_flush(int64_t o) {
  if (o == 0) jc_throw_null();
  if (class_is(o, "java/io/ByteArrayOutputStream")) return;
  if (class_is(o, "java/io/DataOutputStream")) {
    int64_t inner = *(int64_t *)((char *)(intptr_t)o + 8);
    if (inner) jc_os_flush(inner);
    return;
  }
  if (is_deflater_output(o)) { jc_gzipout_flush(o); return; }
  if (is_checked_output(o)) { jc_checked_out_flush(o); return; }
  if (is_zip_output(o)) { jc_zipout_flush(o); return; }
  if (class_is(o, "java/io/PrintStream")) { jc_writer_flush(o); return; }
  jc_stream *s = *(jc_stream **)((char *)(intptr_t)o + 8);
  if (s == NULL) return;
  if (s->kind == JC_SK_WRAPPER) { jc_os_flush(s->inner); return; }
  if (s->on_flush != NULL) s->on_flush(s->cb_ctx);
  if (s->fp != NULL) fflush(s->fp);
}

void jc_os_close(int64_t o) {
  if (o == 0) return;
  if (class_is(o, "java/io/ByteArrayOutputStream")) return;
  if (class_is(o, "java/io/DataOutputStream")) {
    int64_t inner = *(int64_t *)((char *)(intptr_t)o + 8);
    if (inner) jc_is_close_virtual(inner);
    return;
  }
  if (is_deflater_output(o)) { jc_gzipout_close(o); return; }
  if (is_checked_output(o)) { jc_checked_out_close(o); return; }
  if (is_zip_output(o)) {
    if (class_is(o, "java/util/jar/JarOutputStream")) jc_jarout_close(o);
    else jc_zipout_close(o);
    return;
  }
  if (class_is(o, "java/io/PrintStream")) { jc_writer_close(o); return; }
  jc_is_close_any(o);
}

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
void jc_ps_print_nl(int64_t o) { out_str(o, str_cstr(JC_LINE_SEP)); }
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

static int64_t jc_format_legacy(int64_t fmt, int64_t args) {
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

void jc_ps_printf(int64_t o, int64_t fmt, int64_t args) {
  out_str(o, jc_format(fmt, args));
  jc_writer_flush_auto(o);
}
void jc_ps_printf_locale(int64_t o, int64_t loc, int64_t fmt, int64_t args) {
  out_str(o, jc_format_locale(loc, fmt, args));
  jc_writer_flush_auto(o);
}
void jc_ps_print_chars(int64_t o, int64_t arr) {
  if (arr == 0) { out_str(o, str_cstr("null")); return; }
  jc_array *a = A(arr);
  jc_writer_write_chars(o, arr, 0, a->length);
}
void jc_ps_println_chars(int64_t o, int64_t arr) {
  jc_ps_print_chars(o, arr);
  jc_ps_print_nl(o);
}
void jc_ps_append_range(int64_t o, int64_t csq, int32_t start, int32_t end) {
  jc_writer_append_seq_range(o, csq, start, end);
}
void jc_ps_checkError(int64_t o) { jc_writer_flush_auto(o); }
int32_t jc_ps_checkError_r(int64_t o) {
  jc_writer *w = *(jc_writer **)((char *)(intptr_t)o + 8);
  return w ? w->error : 0;
}
void jc_ps_writeBytes(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = A(arr);
  jc_out_write_bytes_any(o, (uint8_t *)a->data, a->length);
}
void jc_pw_printf(int64_t o, int64_t fmt, int64_t args) {
  out_str(o, jc_format(fmt, args));
  jc_writer_flush_auto(o);
}
void jc_pw_printf_locale(int64_t o, int64_t loc, int64_t fmt, int64_t args) {
  out_str(o, jc_format_locale(loc, fmt, args));
  jc_writer_flush_auto(o);
}
void jc_pw_print_chars(int64_t o, int64_t arr) {
  if (arr == 0) { out_str(o, str_cstr("null")); return; }
  jc_array *a = A(arr);
  jc_writer_write_chars(o, arr, 0, a->length);
}
void jc_pw_println_chars(int64_t o, int64_t arr) {
  jc_pw_print_chars(o, arr);
  jc_ps_print_nl(o);
}
void jc_pw_append_seq(int64_t o, int64_t csq) {
  jc_writer_append_seq(o, csq);
}
void jc_pw_append_range(int64_t o, int64_t csq, int32_t start, int32_t end) {
  jc_writer_append_seq_range(o, csq, start, end);
}
int32_t jc_pw_checkError_r(int64_t o) {
  jc_writer *w = *(jc_writer **)((char *)(intptr_t)o + 8);
  return w ? w->error : 0;
}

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
  jc_security_check_property_read(key);
  int32_t pi = sys_prop_find(key);
  if (pi >= 0) return g_sys_props[pi].value;
  if (sys_cleared_find(key) >= 0) return 0;
  char *k = cstr(key);
  if (strcmp(k, "line.separator") == 0) return str_cstr(JC_LINE_SEP);
#ifdef _WIN32
  if (strcmp(k, "file.separator") == 0) return str_cstr("\\");
  if (strcmp(k, "path.separator") == 0) return str_cstr(";");
#else
  if (strcmp(k, "file.separator") == 0) return str_cstr("/");
  if (strcmp(k, "path.separator") == 0) return str_cstr(":");
#endif
  if (strcmp(k, "java.version") == 0) return str_cstr("1.8.0");
  if (strcmp(k, "java.vendor") == 0) return str_cstr("jc");
  if (strcmp(k, "java.class.version") == 0) return str_cstr("52.0");
  if (strcmp(k, "java.vm.name") == 0) return str_cstr("jc");
  if (strcmp(k, "java.vm.version") == 0) return str_cstr("0.1.0");
  if (strcmp(k, "java.vm.vendor") == 0) return str_cstr("jc");
  if (strcmp(k, "java.vm.info") == 0) return str_cstr("native, gc=bdw");
  if (strcmp(k, "java.specification.version") == 0) return str_cstr("1.8");
  if (strcmp(k, "sun.arch.data.model") == 0) {
    return str_cstr(sizeof(void *) == 8 ? "64" : "32");
  }
  if (strcmp(k, "jc.reference.strategy") == 0) {
    return str_cstr(jc_ref_strategy_name());
  }
  if (strcmp(k, "jc.reference.compressed") == 0) {
    return str_cstr(jc_ref_is_compressed() ? "true" : "false");
  }
  if (strcmp(k, "jc.reference.handles") == 0) {
    char num[64];
    snprintf(num, sizeof num, "%d", jc_ref_live_handles());
    return str_cstr(num);
  }
  if (strcmp(k, "jc.heap.max") == 0 || strcmp(k, "jc.heap.initial") == 0) {
    char num[64];
    snprintf(num, sizeof num, "%lld", (long long)(strcmp(k, "jc.heap.max") == 0
        ? jc_heap_max_bytes() : jc_heap_initial_bytes()));
    return str_cstr(num);
  }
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
#ifdef _WIN32
    const char *home = getenv("USERPROFILE");
    if (home == NULL) home = getenv("HOME");
    return home != NULL ? str_cstr(home) : 0;
#else
    const char *home = getenv("HOME");
    return home != NULL ? str_cstr(home) : 0;
#endif
  }
  if (strcmp(k, "user.name") == 0) {
#ifdef _WIN32
    const char *user = getenv("USERNAME");
    if (user == NULL) user = getenv("USER");
#else
    const char *user = getenv("USER");
#endif
    return user != NULL ? str_cstr(user) : 0;
  }
  if (strcmp(k, "java.io.tmpdir") == 0) {
#ifdef _WIN32
    const char *tmp = getenv("TEMP");
    if (tmp == NULL) tmp = getenv("TMP");
    return str_cstr(tmp != NULL ? tmp : "C:\\Windows\\Temp");
#else
    const char *tmp = getenv("TMPDIR");
    return str_cstr(tmp != NULL ? tmp : "/tmp");
#endif
  }
  if (strcmp(k, "file.encoding") == 0) return str_cstr("UTF-8");
  if (strcmp(k, "java.awt.headless") == 0)
    return str_cstr(jc_gui_available() ? "false" : "true");
  if (strcmp(k, "glass.platform") == 0 || strcmp(k, "javafx.platform") == 0) {
    const char *b = jc_gui_backend_name();
    if (strcmp(b, "cocoa") == 0) return str_cstr("mac");
    if (strcmp(b, "win32") == 0) return str_cstr("win");
    if (strcmp(b, "x11") == 0) return str_cstr("gtk");
    return str_cstr("headless");
  }
  if (strcmp(k, "prism.order") == 0) return str_cstr("sw");
  if (strcmp(k, "java.library.path") == 0) {
#ifdef _WIN32
    const char *lp = getenv("PATH");
#elif defined(__APPLE__)
    const char *lp = getenv("DYLD_LIBRARY_PATH");
    if (lp == NULL) lp = getenv("LD_LIBRARY_PATH");
#else
    const char *lp = getenv("LD_LIBRARY_PATH");
#endif
    return str_cstr(lp != NULL && lp[0] != '\0' ? lp : ".");
  }
  return 0;
}

int64_t jc_system_getPropertyOr(int64_t key, int64_t fallback) {
  int64_t v = jc_system_getProperty(key);
  return v != 0 ? v : fallback;
}

int64_t jc_system_setProperty(int64_t key, int64_t value) {
  if (key == 0 || value == 0) jc_throw_null();
  jc_security_check_property_write(key);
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
  jc_security_check_property_write(key);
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
  jc_security_check_properties();
  int64_t p = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/Properties"));
  jc_map_init(p);
  static const char *keys[] = {
      "line.separator", "file.separator", "path.separator", "java.version",
      "java.vendor", "java.class.version", "java.vm.name", "java.vm.version",
      "java.vm.vendor", "java.vm.info", "java.specification.version",
      "sun.arch.data.model", "jc.reference.strategy", "jc.reference.compressed",
      "jc.reference.handles", "jc.heap.max", "jc.heap.initial", "os.name", "os.arch", "user.dir",
      "user.home", "user.name", "java.io.tmpdir", "file.encoding",
      "java.awt.headless", "java.library.path"};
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

int32_t jc_system_property_snapshot(int32_t index, int64_t *key, int64_t *value) {
  static const char *keys[] = {
      "line.separator", "file.separator", "path.separator", "java.version",
      "java.vendor", "java.class.version", "java.vm.name", "java.vm.version",
      "java.vm.vendor", "java.vm.info", "java.specification.version",
      "sun.arch.data.model", "jc.reference.strategy", "jc.reference.compressed",
      "jc.reference.handles", "jc.heap.max", "jc.heap.initial", "os.name", "os.arch", "user.dir",
      "user.home", "user.name", "java.io.tmpdir", "file.encoding",
      "java.awt.headless", "java.library.path"};
  int32_t nk = (int32_t)(sizeof(keys) / sizeof(keys[0]));
  if (index < nk) {
    int64_t k = str_cstr(keys[index]);
    int64_t v = jc_system_getProperty(k);
    if (v == 0) return 0;
    if (key != NULL) *key = k;
    if (value != NULL) *value = v;
    return 1;
  }
  index -= nk;
  if (index >= 0 && index < g_sys_prop_count) {
    if (key != NULL) *key = g_sys_props[index].key;
    if (value != NULL) *value = g_sys_props[index].value;
    return 1;
  }
  return 0;
}

int64_t jc_format(int64_t fmt, int64_t args) {
  return jc_fmt_to_string(jc_locale_getDefault(), fmt, args);
}

int64_t jc_format_locale(int64_t loc, int64_t fmt, int64_t args) {
  return jc_fmt_to_string(loc, fmt, args);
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

void jc_str_init_bytes(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = A(arr);
  jc_string *dst = (jc_string *)(intptr_t)o;
  jc_string *src = (jc_string *)(intptr_t)jc_string_from_utf8((const char *)a->data, a->length);
  dst->length = src->length;
  dst->hash = 0;
  dst->chars = src->chars;
}

/* -------------------------------------------------- file-object overloads */

void jc_is_init_file_obj(int64_t o, int64_t f) { jc_is_init_file(o, file_path(f)); }
void jc_os_init_file_obj(int64_t o, int64_t f, int32_t append) { jc_os_init_file(o, file_path(f), append); }
void jc_reader_open_file_obj(int64_t o, int64_t f) { jc_reader_open_file(o, file_path(f)); }

static int64_t io_charset_arg(int64_t arg) {
  if (arg == 0) return 0;
  jc_class *k = jc_class_of(arg);
  if (k != NULL && strcmp(k->name, "java/lang/String") == 0) {
    return jc_charset_forName_io(arg);
  }
  return arg;
}

void jc_reader_open_fd(int64_t o, int64_t fd) {
  jc_reader *r = (jc_reader *)GC_MALLOC(sizeof(jc_reader));
  memset(r, 0, sizeof *r);
  r->kind = 1; /* file-backed reader */
  r->fp = open_fd_dup(fd, "rb");
  r->cs = jc_charset_default_info();
  *(jc_reader **)((char *)(intptr_t)o + 8) = r;
}

void jc_reader_open_file_obj_cs(int64_t o, int64_t f, int64_t cs) {
  jc_reader_open_file_cs(o, file_path(f), cs);
}

void jc_writer_stream_init_flush_cs(int64_t o, int64_t stream, int32_t autoFlush, int64_t arg) {
  if (stream == 0) jc_throw_null();
  int64_t cs = io_charset_arg(arg);
  jc_writer *w = (jc_writer *)GC_MALLOC(sizeof(jc_writer));
  memset(w, 0, sizeof *w);
  w->kind = 3; /* stream-backed writer */
  w->target = stream;
  w->autoFlush = autoFlush;
  w->cs = jc_charset_info_from_obj(cs);
  if (w->cs == NULL) w->cs = jc_charset_default_info();
  *(jc_writer **)((char *)(intptr_t)o + 8) = w;
}

void jc_writer_stream_init_flush(int64_t o, int64_t stream, int32_t autoFlush) {
  jc_writer_stream_init_flush_cs(o, stream, autoFlush, 0);
}

void jc_writer_stream_init_cs(int64_t o, int64_t stream, int64_t cs) {
  jc_writer_stream_init_flush_cs(o, stream, 0, cs);
}

void jc_writer_stream_init_name(int64_t o, int64_t stream, int64_t name) {
  int64_t cs = jc_charset_forName_io(name);
  jc_writer_stream_init_cs(o, stream, cs);
}

void jc_writer_stream_init_charset(int64_t o, int64_t stream, int64_t arg) {
  jc_writer_stream_init_flush_cs(o, stream, 0, arg);
}

void jc_writer_stream_init(int64_t o, int64_t stream) {
  jc_writer_stream_init_flush(o, stream, 0);
}

void jc_writer_file_init_obj(int64_t o, int64_t f, int32_t append) {
  jc_writer_file_init(o, file_path(f), append);
}

void jc_writer_file_init_obj_cs(int64_t o, int64_t f, int64_t cs, int32_t append) {
  jc_writer_file_init_cs(o, file_path(f), cs, append);
}

void jc_writer_file_init_cs0(int64_t o, int64_t path, int64_t cs) {
  jc_writer_file_init_cs(o, path, io_charset_arg(cs), 0);
}

void jc_writer_file_init_obj_cs0(int64_t o, int64_t f, int64_t cs) {
  jc_writer_file_init_obj_cs(o, f, io_charset_arg(cs), 0);
}

void jc_writer_fd_init(int64_t o, int64_t fd, int32_t append) {
  if (fd == 0) jc_throw_null();
  jc_writer *w = (jc_writer *)GC_MALLOC(sizeof(jc_writer));
  memset(w, 0, sizeof *w);
  w->kind = 1; /* file-backed writer */
  w->fp = open_fd_dup(fd, append ? "ab" : "wb");
  w->owned = 1;
  w->cs = jc_charset_default_info();
  *(jc_writer **)((char *)(intptr_t)o + 8) = w;
}

void jc_ps_init_file(int64_t o, int64_t path) { jc_writer_file_init(o, path, 0); }
void jc_ps_init_file_obj(int64_t o, int64_t f) { jc_writer_file_init(o, file_path(f), 0); }

void jc_ps_init_stream(int64_t o, int64_t stream) {
  jc_writer_stream_init_flush(o, stream, 0);
}
void jc_ps_init_stream_flush(int64_t o, int64_t stream, int32_t autoFlush) {
  jc_writer_stream_init_flush(o, stream, autoFlush);
}
void jc_ps_init_stream_flush_cs(int64_t o, int64_t stream, int32_t autoFlush, int64_t cs) {
  jc_writer_stream_init_flush_cs(o, stream, autoFlush, cs);
}
void jc_ps_init_file_cs(int64_t o, int64_t path, int64_t cs) {
  int64_t resolved = io_charset_arg(cs);
  jc_writer_file_init_cs(o, path, resolved, 0);
}
void jc_ps_init_file_obj_cs(int64_t o, int64_t f, int64_t cs) {
  int64_t resolved = io_charset_arg(cs);
  jc_writer_file_init_cs(o, file_path(f), resolved, 0);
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
