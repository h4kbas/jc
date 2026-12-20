/* Filesystem semantics, platform attributes, permissions, symlinks, paths,
 * path matchers and watch service for jc compiled programs. */
#include "jc.h"
#include "jc_regex.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#include <winioctl.h>
#ifndef S_IFLNK
#define S_IFLNK 0120000
#endif
#ifndef S_ISLNK
#define S_ISLNK(m) (((m) & S_IFMT) == S_IFLNK)
#endif
#else
#include <sys/time.h>
#include <pwd.h>
#include <grp.h>
#if defined(__linux__)
#include <sys/xattr.h>
#endif
#endif

#if defined(_WIN32) || defined(__linux__)
#define JC_HAVE_DOS_ATTRS 1
#else
#define JC_HAVE_DOS_ATTRS 0
#endif

#ifndef S_ISDIR
#define S_ISDIR(m) (((m) & S_IFMT) == S_IFDIR)
#endif
#ifndef S_ISREG
#define S_ISREG(m) (((m) & S_IFMT) == S_IFREG)
#endif

#ifdef _WIN32
#define JC_SEP '\\'
#define JC_IS_SEP(c) ((c) == '/' || (c) == '\\')
#else
#define JC_SEP '/'
#define JC_IS_SEP(c) ((c) == '/')
#endif

/* ------------------------------------------------------------------ helpers */

static jc_array *FA(int64_t v) { return (jc_array *)(intptr_t)v; }

static int64_t fs_str(const char *b) {
  return jc_string_from_utf8(b, (int32_t)strlen(b));
}

static char *fs_to_utf8(int64_t v) {
  if (v == 0) return NULL;
  jc_string *str = (jc_string *)(intptr_t)v;
  char *out = (char *)GC_MALLOC((size_t)str->length * 4 + 1);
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
  out[n] = 0;
  return out;
}

static void fs_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/io/IOException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg ? msg : cls);
}

static void fs_throw_io(const char *msg) { fs_throw("java/io/IOException", msg); }
static void fs_throw_nofile(const char *path) { fs_throw("java/nio/file/NoSuchFileException", path ? path : ""); }
static void fs_throw_exists(const char *path) { fs_throw("java/nio/file/FileAlreadyExistsException", path ? path : ""); }
static void fs_throw_notdir(const char *path) { fs_throw("java/nio/file/NotDirectoryException", path ? path : ""); }
static void fs_throw_unsupported(const char *msg) { fs_throw("java/lang/UnsupportedOperationException", msg); }
static void fs_throw_illegal(const char *msg) { fs_throw("java/lang/IllegalArgumentException", msg); }

typedef struct {
  char *p;
  size_t len, cap;
} sbuf;

static void sb_init(sbuf *b) {
  b->cap = 128;
  b->p = (char *)GC_MALLOC(b->cap);
  b->p[0] = 0;
  b->len = 0;
}

static void sb_reserve(sbuf *b, size_t extra) {
  if (b->len + extra + 1 <= b->cap) return;
  size_t ncap = b->cap * 2;
  while (ncap < b->len + extra + 1) ncap *= 2;
  char *np = (char *)GC_MALLOC(ncap);
  if (b->len) memcpy(np, b->p, b->len);
  np[b->len] = 0;
  b->p = np;
  b->cap = ncap;
}

static void sb_putn(sbuf *b, const char *s, size_t n) {
  sb_reserve(b, n);
  memcpy(b->p + b->len, s, n);
  b->len += n;
  b->p[b->len] = 0;
}

static void sb_puts(sbuf *b, const char *s) { sb_putn(b, s, strlen(s)); }
static void sb_putc(sbuf *b, char c) { sb_putn(b, &c, 1); }

static int is_alpha_ascii(int c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

/* --------------------------------------------------------------- enums */

static int64_t fs_enum_cache[32];

int64_t jc_fs_enum(int32_t id) {
  if (id < 0 || id >= 32) return 0;
  if (fs_enum_cache[id] != 0) return fs_enum_cache[id];
  const char *cls = "java/lang/Object";
  const char *name = "UNKNOWN";
  int32_t ordinal = id;
  switch (id) {
    case 0: cls = "java/nio/file/LinkOption"; name = "NOFOLLOW_LINKS"; ordinal = 0; break;
    case 1: cls = "java/nio/file/StandardCopyOption"; name = "REPLACE_EXISTING"; ordinal = 0; break;
    case 2: cls = "java/nio/file/StandardCopyOption"; name = "COPY_ATTRIBUTES"; ordinal = 1; break;
    case 3: cls = "java/nio/file/StandardCopyOption"; name = "ATOMIC_MOVE"; ordinal = 2; break;
    case 4: cls = "java/nio/file/StandardOpenOption"; name = "READ"; ordinal = 0; break;
    case 5: cls = "java/nio/file/StandardOpenOption"; name = "WRITE"; ordinal = 1; break;
    case 6: cls = "java/nio/file/StandardOpenOption"; name = "APPEND"; ordinal = 2; break;
    case 7: cls = "java/nio/file/StandardOpenOption"; name = "TRUNCATE_EXISTING"; ordinal = 3; break;
    case 8: cls = "java/nio/file/StandardOpenOption"; name = "CREATE"; ordinal = 4; break;
    case 9: cls = "java/nio/file/StandardOpenOption"; name = "CREATE_NEW"; ordinal = 5; break;
    case 10: cls = "java/nio/file/StandardOpenOption"; name = "DELETE_ON_CLOSE"; ordinal = 6; break;
    case 11: cls = "java/nio/file/StandardOpenOption"; name = "SPARSE"; ordinal = 7; break;
    case 12: cls = "java/nio/file/StandardOpenOption"; name = "SYNC"; ordinal = 8; break;
    case 13: cls = "java/nio/file/StandardOpenOption"; name = "DSYNC"; ordinal = 9; break;
    case 14: cls = "java/nio/file/FileVisitOption"; name = "FOLLOW_LINKS"; ordinal = 0; break;
    case 15: cls = "java/nio/file/WatchEvent$Kind"; name = "OVERFLOW"; ordinal = 0; break;
    case 16: cls = "java/nio/file/WatchEvent$Kind"; name = "ENTRY_CREATE"; ordinal = 1; break;
    case 17: cls = "java/nio/file/WatchEvent$Kind"; name = "ENTRY_DELETE"; ordinal = 2; break;
    case 18: cls = "java/nio/file/WatchEvent$Kind"; name = "ENTRY_MODIFY"; ordinal = 3; break;
    case 19: cls = "java/nio/file/attribute/PosixFilePermission"; name = "OWNER_READ"; ordinal = 0; break;
    case 20: cls = "java/nio/file/attribute/PosixFilePermission"; name = "OWNER_WRITE"; ordinal = 1; break;
    case 21: cls = "java/nio/file/attribute/PosixFilePermission"; name = "OWNER_EXECUTE"; ordinal = 2; break;
    case 22: cls = "java/nio/file/attribute/PosixFilePermission"; name = "GROUP_READ"; ordinal = 3; break;
    case 23: cls = "java/nio/file/attribute/PosixFilePermission"; name = "GROUP_WRITE"; ordinal = 4; break;
    case 24: cls = "java/nio/file/attribute/PosixFilePermission"; name = "GROUP_EXECUTE"; ordinal = 5; break;
    case 25: cls = "java/nio/file/attribute/PosixFilePermission"; name = "OTHERS_READ"; ordinal = 6; break;
    case 26: cls = "java/nio/file/attribute/PosixFilePermission"; name = "OTHERS_WRITE"; ordinal = 7; break;
    case 27: cls = "java/nio/file/attribute/PosixFilePermission"; name = "OTHERS_EXECUTE"; ordinal = 8; break;
    case 28: cls = "java/nio/file/AccessMode"; name = "READ"; ordinal = 0; break;
    case 29: cls = "java/nio/file/AccessMode"; name = "WRITE"; ordinal = 1; break;
    case 30: cls = "java/nio/file/AccessMode"; name = "EXECUTE"; ordinal = 2; break;
    default: return 0;
  }
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  jc_object *o = (jc_object *)jc_alloc(k);
  int64_t n = fs_str(name);
  /* Objects for option/event enums use the java.lang.Enum-compatible layout
     (name at +8, ordinal at +16), which is also what jc_enum_ordinal reads. */
  if (strcmp(cls, "java/nio/file/WatchEvent$Kind") == 0) {
    *(int64_t *)((char *)o + 8) = n;
    *(int32_t *)((char *)o + 16) = ordinal;
  } else {
    jc_enum_init((int64_t)(intptr_t)o, n, ordinal);
  }
  fs_enum_cache[id] = (int64_t)(intptr_t)o;
  return fs_enum_cache[id];
}

int32_t jc_fs_opt_ordinal(int64_t o) {
  if (o == 0) return -1;
  jc_class *k = jc_class_of(o);
  if (k != NULL && strcmp(k->name, "java/nio/file/WatchEvent$Kind") == 0)
    return *(int32_t *)((char *)(intptr_t)o + 16);
  return jc_enum_ordinal(o);
}

static int32_t opts_has(int64_t arr, int32_t ordinal) {
  if (arr == 0) return 0;
  jc_array *a = FA(arr);
  for (int32_t i = 0; i < a->length; i++) {
    int64_t v = *(int64_t *)(a->data + (size_t)i * 8);
    if (v != 0 && jc_fs_opt_ordinal(v) == ordinal) return 1;
  }
  return 0;
}

/* ------------------------------------------------------- platform helpers */

static int fs_path_stat(const char *path, int follow, struct stat *st) {
#ifdef _WIN32
  if (!follow) {
    DWORD attr = GetFileAttributesA(path);
    if (attr == INVALID_FILE_ATTRIBUTES) return -1;
    if (attr & FILE_ATTRIBUTE_REPARSE_POINT) {
      memset(st, 0, sizeof *st);
      st->st_mode = (mode_t)(S_IFLNK | 0777);
      return 0;
    }
  }
  return stat(path, st) == 0 ? 0 : -1;
#else
  if (follow) return stat(path, st) == 0 ? 0 : -1;
  return lstat(path, st) == 0 ? 0 : -1;
#endif
}

static int64_t stat_mtime_ms(const struct stat *st) {
#ifdef _WIN32
  return (int64_t)st->st_mtime * 1000;
#elif defined(__APPLE__)
  return (int64_t)st->st_mtimespec.tv_sec * 1000 + st->st_mtimespec.tv_nsec / 1000000;
#else
  return (int64_t)st->st_mtim.tv_sec * 1000 + st->st_mtim.tv_nsec / 1000000;
#endif
}

static int64_t stat_atime_ms(const struct stat *st) {
#ifdef _WIN32
  return (int64_t)st->st_atime * 1000;
#elif defined(__APPLE__)
  return (int64_t)st->st_atimespec.tv_sec * 1000 + st->st_atimespec.tv_nsec / 1000000;
#else
  return (int64_t)st->st_atim.tv_sec * 1000 + st->st_atim.tv_nsec / 1000000;
#endif
}

static int64_t stat_ctime_ms(const struct stat *st) {
#ifdef _WIN32
  return (int64_t)st->st_ctime * 1000;
#elif defined(__APPLE__)
  return (int64_t)st->st_birthtimespec.tv_sec * 1000 + st->st_birthtimespec.tv_nsec / 1000000;
#else
  return (int64_t)st->st_ctim.tv_sec * 1000 + st->st_ctim.tv_nsec / 1000000;
#endif
}

static int fs_mkdir(const char *p) {
#ifdef _WIN32
  return _mkdir(p);
#else
  return mkdir(p, 0777);
#endif
}

static int fs_rmdir(const char *p) {
#ifdef _WIN32
  return _rmdir(p);
#else
  return rmdir(p);
#endif
}

static int fs_unlink(const char *p) { return unlink(p); }

static int fs_chmod(const char *p, int mode) {
#ifdef _WIN32
  (void)mode;
  return 0;
#else
  return chmod(p, (mode_t)mode);
#endif
}

static int fs_is_hidden(const char *path) {
#ifdef _WIN32
  DWORD attr = GetFileAttributesA(path);
  return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_HIDDEN);
#else
  const char *base = strrchr(path, '/');
  base = base ? base + 1 : path;
  return base[0] == '.' && base[1] != 0 && strcmp(base, ".") != 0 && strcmp(base, "..") != 0;
#endif
}

/* DOS attributes use native Windows flags and the Linux provider's
   user.DOSATTRIB xattr convention. Internal bits: 1=readonly, 2=hidden,
   4=archive, 8=system; the xattr stores Windows' bits (archive is 0x20). */
#if defined(__linux__)
static int dos_internal_to_xattr(int flags) {
  int v = 0;
  if (flags & 1) v |= 0x01;
  if (flags & 2) v |= 0x02;
  if (flags & 8) v |= 0x04;
  if (flags & 4) v |= 0x20;
  return v;
}

static int dos_xattr_to_internal(int v) {
  int flags = 0;
  if (v & 0x01) flags |= 1;
  if (v & 0x02) flags |= 2;
  if (v & 0x04) flags |= 8;
  if (v & 0x20) flags |= 4;
  return flags;
}
#endif

static int fs_read_dos_flags(const char *path, int follow) {
#ifdef _WIN32
  DWORD attr = GetFileAttributesA(path);
  int f = 0;
  if (attr != INVALID_FILE_ATTRIBUTES) {
    if (attr & FILE_ATTRIBUTE_READONLY) f |= 1;
    if (attr & FILE_ATTRIBUTE_HIDDEN) f |= 2;
    if (attr & FILE_ATTRIBUTE_ARCHIVE) f |= 4;
    if (attr & FILE_ATTRIBUTE_SYSTEM) f |= 8;
  }
  return f;
#elif defined(__linux__)
  char buf[64];
  ssize_t n = follow ? getxattr(path, "user.DOSATTRIB", buf, sizeof buf - 1)
                     : lgetxattr(path, "user.DOSATTRIB", buf, sizeof buf - 1);
  if (n <= 0) return 0;
  buf[n] = 0;
  const char *p = buf;
  unsigned long v = 0;
  if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) v = strtoul(p + 2, NULL, 16);
  else v = strtoul(p, NULL, 16);
  return dos_xattr_to_internal((int)v);
#else
  (void)path; (void)follow;
  return 0;
#endif
}

static int fs_write_dos_flags(const char *path, int flags, int follow) {
#ifdef _WIN32
  DWORD attr = GetFileAttributesA(path);
  if (attr == INVALID_FILE_ATTRIBUTES) return -1;
  attr &= ~(FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN |
            FILE_ATTRIBUTE_ARCHIVE | FILE_ATTRIBUTE_SYSTEM);
  if (flags & 1) attr |= FILE_ATTRIBUTE_READONLY;
  if (flags & 2) attr |= FILE_ATTRIBUTE_HIDDEN;
  if (flags & 4) attr |= FILE_ATTRIBUTE_ARCHIVE;
  if (flags & 8) attr |= FILE_ATTRIBUTE_SYSTEM;
  return SetFileAttributesA(path, attr) ? 0 : -1;
#elif defined(__linux__)
  char buf[32];
  int len = snprintf(buf, sizeof buf, "0x%x", dos_internal_to_xattr(flags));
  if (len < 0) return -1;
  size_t sz = (size_t)len + 1;
  return follow ? setxattr(path, "user.DOSATTRIB", buf, sz, 0)
                : lsetxattr(path, "user.DOSATTRIB", buf, sz, 0);
#else
  (void)path; (void)flags; (void)follow;
  return 0;
#endif
}

static int fs_create_symlink(const char *target, const char *linkpath) {
#ifdef _WIN32
  struct stat st;
  DWORD flags = 0;
  if (stat(target, &st) == 0 && S_ISDIR(st.st_mode)) flags |= SYMBOLIC_LINK_FLAG_DIRECTORY;
  return CreateSymbolicLinkA(linkpath, target, flags) ? 0 : -1;
#else
  return symlink(target, linkpath);
#endif
}

static int fs_create_hardlink(const char *target, const char *linkpath) {
#ifdef _WIN32
  return CreateHardLinkA(linkpath, target, NULL) ? 0 : -1;
#else
  return link(target, linkpath);
#endif
}

static int64_t fs_read_symlink_cstr(const char *path) {
#ifdef _WIN32
  HANDLE h = CreateFileA(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                         NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
  if (h == INVALID_HANDLE_VALUE) return 0;
  char buf[8192];
  DWORD got = 0;
  if (!DeviceIoControl(h, FSCTL_GET_REPARSE_POINT, NULL, 0, buf, sizeof buf, &got, NULL)) {
    CloseHandle(h);
    return 0;
  }
  CloseHandle(h);
  /* REPARSE_DATA_BUFFER header is 8 bytes, then mount-point/symlink fields. */
  wchar_t *w = (wchar_t *)(buf + 16);
  DWORD bytes = *(DWORD *)(buf + 8);
  if (bytes < sizeof(wchar_t)) return 0;
  char out[8192];
  int n = WideCharToMultiByte(CP_UTF8, 0, w, (int)(bytes / sizeof(wchar_t)), out, sizeof out - 1, NULL, NULL);
  if (n <= 0) return 0;
  out[n] = 0;
  char *p = out;
  if (strncmp(p, "\\\\?\\", 4) == 0) p += 4;
  return fs_str(p);
#else
  char buf[8192];
  ssize_t n = readlink(path, buf, sizeof buf - 1);
  if (n < 0) return 0;
  buf[n] = 0;
  return jc_string_from_utf8(buf, (int32_t)n);
#endif
}

static int fs_set_times_cstr(const char *path, int32_t has_a, int64_t a_ms,
                             int32_t has_m, int64_t m_ms, int follow) {
#ifdef _WIN32
  (void)follow;
  uint16_t *w = jc_utf8_to_utf16_dup(path);
  if (w == NULL) return -1;
  HANDLE h = CreateFileW((const wchar_t *)w, FILE_WRITE_ATTRIBUTES,
                         FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                         NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
  free(w);
  if (h == INVALID_HANDLE_VALUE) return -1;
  FILETIME at, mt;
  if (has_a) {
    uint64_t ft = ((uint64_t)a_ms * 10000ull) + 116444736000000000ull;
    at.dwLowDateTime = (DWORD)(ft & 0xffffffffull);
    at.dwHighDateTime = (DWORD)(ft >> 32);
  }
  if (has_m) {
    uint64_t ft = ((uint64_t)m_ms * 10000ull) + 116444736000000000ull;
    mt.dwLowDateTime = (DWORD)(ft & 0xffffffffull);
    mt.dwHighDateTime = (DWORD)(ft >> 32);
  }
  BOOL ok = SetFileTime(h, NULL, has_a ? &at : NULL, has_m ? &mt : NULL);
  CloseHandle(h);
  return ok ? 0 : -1;
#else
  struct timespec ts[2];
  if (has_a) {
    ts[0].tv_sec = (time_t)(a_ms / 1000);
    ts[0].tv_nsec = (long)((a_ms % 1000) * 1000000L);
  } else {
    ts[0].tv_sec = 0;
    ts[0].tv_nsec = UTIME_OMIT;
  }
  if (has_m) {
    ts[1].tv_sec = (time_t)(m_ms / 1000);
    ts[1].tv_nsec = (long)((m_ms % 1000) * 1000000L);
  } else {
    ts[1].tv_sec = 0;
    ts[1].tv_nsec = UTIME_OMIT;
  }
  return utimensat(AT_FDCWD, path, ts, follow ? 0 : AT_SYMLINK_NOFOLLOW);
#endif
}

/* ---------------------------------------------------------- path utilities */

static char *fs_strdup(const char *s) {
  size_t n = strlen(s);
  char *o = (char *)GC_MALLOC(n + 1);
  memcpy(o, s, n + 1);
  return o;
}

/* path_normalize_input collapses duplicate separators, converts separators on
 * Windows and strips trailing separators while preserving roots. */
static char *fs_norm_input(const char *in) {
  size_t n = strlen(in);
  if (n == 0) return fs_strdup("");
  sbuf b;
  sb_init(&b);
  int absolute = 0;
#ifdef _WIN32
  size_t i = 0;
  int unc = 0;
  if (n >= 2 && JC_IS_SEP(in[0]) && JC_IS_SEP(in[1])) {
    unc = 1;
    sb_putc(&b, JC_SEP);
    sb_putc(&b, JC_SEP);
    i = 2;
    while (i < n && JC_IS_SEP(in[i])) i++;
  } else if (JC_IS_SEP(in[0])) {
    sb_putc(&b, JC_SEP);
    absolute = 1;
    i = 1;
    while (i < n && JC_IS_SEP(in[i])) i++;
  } else if (n >= 2 && is_alpha_ascii((unsigned char)in[0]) && in[1] == ':') {
    sb_putc(&b, in[0]);
    sb_putc(&b, ':');
    i = 2;
    if (i < n && JC_IS_SEP(in[i])) {
      sb_putc(&b, JC_SEP);
      absolute = 1;
      while (i < n && JC_IS_SEP(in[i])) i++;
    }
  }
  int last_sep = 0;
  for (; i < n; i++) {
    char c = in[i];
    if (JC_IS_SEP(c)) {
      if (last_sep) continue;
      sb_putc(&b, JC_SEP);
      last_sep = 1;
    } else {
      sb_putc(&b, c);
      last_sep = 0;
    }
  }
  (void)unc;
  if (b.len > 0 && b.p[b.len - 1] == JC_SEP) {
    size_t root_len = 0;
    if (unc && n >= 2) {
      /* keep trailing slash only for share root; otherwise strip */
      root_len = 0;
    }
    int drive_root = b.len == 3 && is_alpha_ascii((unsigned char)b.p[0]) && b.p[1] == ':';
    int slash_root = b.len == 1 && b.p[0] == JC_SEP;
    int unc_only = unc && b.len <= 2;
    if (!drive_root && !slash_root && !unc_only) b.p[--b.len] = 0;
  }
  return b.p;
#else
  size_t i = 0;
  if (in[0] == '/') {
    absolute = 1;
    sb_putc(&b, '/');
    i = 1;
    while (i < n && in[i] == '/') i++;
  }
  int last_sep = 0;
  for (; i < n; i++) {
    char c = in[i];
    if (c == '/') {
      if (last_sep) continue;
      sb_putc(&b, '/');
      last_sep = 1;
    } else {
      sb_putc(&b, c);
      last_sep = 0;
    }
  }
  if (b.len > 0 && b.p[b.len - 1] == '/') {
    int root_only = absolute && b.len == 1;
    if (!root_only) b.p[--b.len] = 0;
  }
  (void)absolute;
  return b.p;
#endif
}

typedef struct {
  char *root;       /* root string or NULL */
  char *prefix;     /* Windows drive-relative prefix or NULL */
  int absolute;
  char **parts;
  int nparts;
  int root_only;
  int empty;
} path_parts;

static void path_parts_free(path_parts *pp) {
  (void)pp; /* GC managed */
}

static void parse_parts(const char *path, path_parts *pp) {
  memset(pp, 0, sizeof *pp);
  size_t len = strlen(path);
  if (len == 0) {
    pp->empty = 1;
    pp->nparts = 1;
    pp->parts = (char **)GC_MALLOC(sizeof(char *));
    pp->parts[0] = fs_strdup("");
    return;
  }
  const char *body = path;
#ifdef _WIN32
  if (len >= 3 && is_alpha_ascii((unsigned char)path[0]) && path[1] == ':' && path[2] == JC_SEP) {
    pp->root = (char *)GC_MALLOC(4);
    pp->root[0] = path[0]; pp->root[1] = ':'; pp->root[2] = JC_SEP; pp->root[3] = 0;
    pp->absolute = 1;
    body = path + 3;
  } else if (len >= 2 && path[0] == JC_SEP && path[1] == JC_SEP) {
    const char *p = path + 2;
    const char *sep1 = strchr(p, JC_SEP);
    const char *sep2 = sep1 ? strchr(sep1 + 1, JC_SEP) : NULL;
    size_t rlen = sep2 ? (size_t)(sep2 - path + 1) : len;
    pp->root = (char *)GC_MALLOC(rlen + 1);
    memcpy(pp->root, path, rlen);
    pp->root[rlen] = 0;
    pp->absolute = 1;
    body = path + rlen;
  } else if (len >= 1 && path[0] == JC_SEP) {
    pp->root = fs_strdup("\\");
    pp->absolute = 0;
    body = path + 1;
  } else if (len >= 2 && is_alpha_ascii((unsigned char)path[0]) && path[1] == ':') {
    pp->prefix = (char *)GC_MALLOC(3);
    pp->prefix[0] = path[0]; pp->prefix[1] = ':'; pp->prefix[2] = 0;
    pp->absolute = 0;
    body = path + 2;
  }
#else
  if (path[0] == '/') {
    pp->root = fs_strdup("/");
    pp->absolute = 1;
    body = path + 1;
  }
#endif
  if (*body == 0) {
    pp->root_only = pp->root != NULL;
    return;
  }
  int cap = 8, n = 0;
  char **parts = (char **)GC_MALLOC((size_t)cap * sizeof(char *));
  const char *p = body;
  while (1) {
    const char *q = p;
    while (*q && !JC_IS_SEP(*q)) q++;
    if (q > p) {
      if (n == cap) {
        cap *= 2;
        char **np = (char **)GC_MALLOC((size_t)cap * sizeof(char *));
        memcpy(np, parts, (size_t)n * sizeof(char *));
        parts = np;
      }
      size_t plen = (size_t)(q - p);
      char *part = (char *)GC_MALLOC(plen + 1);
      memcpy(part, p, plen);
      part[plen] = 0;
      parts[n++] = part;
    }
    if (*q == 0) break;
    p = q + 1;
    while (*p && JC_IS_SEP(*p)) p++;
    if (*p == 0) break;
  }
  pp->parts = parts;
  pp->nparts = n;
  pp->root_only = pp->root != NULL && n == 0;
}

static int str_casecmp_os(const char *a, const char *b) {
#ifdef _WIN32
  return _stricmp(a, b);
#else
  return strcmp(a, b);
#endif
}

static int part_cmp_os(const char *a, const char *b) {
  return str_casecmp_os(a, b);
}

static char *join_parts(const char *root, const char *prefix, char **parts, int n) {
  sbuf b;
  sb_init(&b);
  if (root) sb_puts(&b, root);
  if (prefix) sb_puts(&b, prefix);
  for (int i = 0; i < n; i++) {
    if (b.len > 0 && b.p[b.len - 1] != JC_SEP) sb_putc(&b, JC_SEP);
    else if (root && root[strlen(root) - 1] == JC_SEP && b.len == strlen(root)) {
      /* root already ends with separator; do not double it */
    }
    sb_puts(&b, parts[i]);
  }
  if (b.len == 0) return fs_strdup("");
  return b.p;
}

static int64_t new_path_raw(const char *s) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/nio/file/Path"));
  *(int64_t *)((char *)o + 8) = fs_str(s);
  *(int64_t *)((char *)o + 16) = 0;
  return (int64_t)(intptr_t)o;
}

static int64_t new_path_cstr(const char *s) {
  return new_path_raw(fs_norm_input(s));
}

static int64_t path_str_obj(int64_t p) {
  if (p == 0) jc_throw_null();
  int64_t s = *(int64_t *)((char *)(intptr_t)p + 8);
  if (s == 0) jc_throw_null();
  return s;
}

static char *path_cstr(int64_t p) { return fs_to_utf8(path_str_obj(p)); }

int64_t jc_path_of_string(int64_t str) {
  if (str == 0) jc_throw_null();
  return new_path_cstr(fs_to_utf8(str));
}

int64_t jc_paths_get(int64_t first, int64_t more) {
  if (first == 0) jc_throw_null();
  sbuf b;
  sb_init(&b);
  sb_puts(&b, fs_to_utf8(first));
  if (more != 0) {
    jc_array *a = FA(more);
    int64_t *slots = (int64_t *)a->data;
    for (int32_t i = 0; i < a->length; i++) {
      if (slots[i] == 0) jc_throw_null();
      char *part = fs_to_utf8(slots[i]);
      if (b.len > 0 && !JC_IS_SEP(b.p[b.len - 1])) sb_putc(&b, JC_SEP);
      sb_puts(&b, part);
    }
  }
  return new_path_cstr(b.p);
}

int64_t jc_paths_get_uri(int64_t uri) {
  if (uri == 0) jc_throw_null();
  char *u = fs_to_utf8(jc_uri_toString(uri));
  const char *p = u;
  if (strncmp(p, "file:", 5) == 0) {
    p += 5;
    if (p[0] == '/' && p[1] == '/') {
      p += 2;
      /* skip authority up to next '/' */
      while (*p && *p != '/') p++;
    }
    if (*p == 0) p = "/";
  } else if (strncmp(p, "jar:", 4) == 0) {
    return jc_zipfs_path_from_uri(uri);
  } else if (strchr(p, ':') != NULL) {
    fs_throw_illegal("URI scheme is not file");
    return 0;
  }
  /* percent-decode */
  sbuf b;
  sb_init(&b);
  for (const char *q = p; *q; q++) {
    if (*q == '%' && isxdigit((unsigned char)q[1]) && isxdigit((unsigned char)q[2])) {
      char hex[3] = {q[1], q[2], 0};
      sb_putc(&b, (char)strtol(hex, NULL, 16));
      q += 2;
    } else {
      sb_putc(&b, *q);
    }
  }
#ifdef _WIN32
  if (b.len >= 3 && b.p[0] == '/' && is_alpha_ascii((unsigned char)b.p[1]) && b.p[2] == ':') {
    char *q = b.p + 1;
    return new_path_cstr(q);
  }
#endif
  return new_path_cstr(b.p);
}

int64_t jc_path_getFileSystem(int64_t p) {
  if (p == 0) jc_throw_null();
  int64_t fs = *(int64_t *)((char *)(intptr_t)p + 16);
  if (fs != 0) return fs;
  return jc_filesystem_default();
}

int64_t jc_path_toString(int64_t p) { return path_str_obj(p); }

int64_t jc_path_toFile(int64_t p) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_path_toFile(p);
  int64_t f = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/io/File"));
  jc_file_init_str(f, path_str_obj(p));
  return f;
}

int32_t jc_path_isAbsolute(int64_t p) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_path_isAbsolute(p);
  char *s = path_cstr(p);
  path_parts pp;
  parse_parts(s, &pp);
  int a = pp.absolute;
  path_parts_free(&pp);
  return a;
}

int64_t jc_path_normalize(int64_t p) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_path_normalize(p);
  char *s = path_cstr(p);
  path_parts pp;
  parse_parts(s, &pp);
  if (pp.empty) return new_path_raw("");
  char **stack = (char **)GC_MALLOC((size_t)(pp.nparts + 1) * sizeof(char *));
  int n = 0;
  for (int i = 0; i < pp.nparts; i++) {
    char *part = pp.parts[i];
    if (strcmp(part, ".") == 0) continue;
    if (strcmp(part, "..") == 0) {
      if (n > 0 && strcmp(stack[n - 1], "..") != 0) {
        n--;
      } else if (!pp.absolute) {
        stack[n++] = part;
      }
    } else {
      stack[n++] = part;
    }
  }
  if (pp.root && n == 0) return new_path_raw(pp.root);
  char *joined = join_parts(pp.root, pp.prefix, stack, n);
  return new_path_raw(joined);
}

int64_t jc_path_getRoot(int64_t p) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_path_getRoot(p);
  char *s = path_cstr(p);
  path_parts pp;
  parse_parts(s, &pp);
  int64_t r = pp.root ? new_path_raw(pp.root) : (pp.prefix ? new_path_raw(pp.prefix) : 0);
  path_parts_free(&pp);
  return r;
}

int64_t jc_path_getFileName(int64_t p) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_path_getFileName(p);
  char *s = path_cstr(p);
  path_parts pp;
  parse_parts(s, &pp);
  if (pp.root_only) return 0;
  if (pp.empty) return new_path_raw("");
  if (pp.nparts == 0) return 0;
  return new_path_raw(pp.parts[pp.nparts - 1]);
}

int64_t jc_path_getParent(int64_t p) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_path_getParent(p);
  char *s = path_cstr(p);
  path_parts pp;
  parse_parts(s, &pp);
  if (pp.empty || pp.root_only || pp.nparts == 0) return 0;
  if (pp.nparts == 1) {
    if (pp.absolute || pp.root) return new_path_raw(pp.root ? pp.root : (pp.prefix ? pp.prefix : ""));
    return 0;
  }
  char *joined = join_parts(pp.root, pp.prefix, pp.parts, pp.nparts - 1);
  if (joined[0] == 0 && pp.root) joined = pp.root;
  return new_path_raw(joined);
}

int32_t jc_path_getNameCount(int64_t p) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_path_getNameCount(p);
  char *s = path_cstr(p);
  path_parts pp;
  parse_parts(s, &pp);
  int c = pp.empty ? 1 : pp.nparts;
  return c;
}

int64_t jc_path_getName(int64_t p, int32_t idx) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_path_getName(p, idx);
  char *s = path_cstr(p);
  path_parts pp;
  parse_parts(s, &pp);
  int count = pp.empty ? 1 : pp.nparts;
  if (idx < 0 || idx >= count) {
    fs_throw_illegal("name index out of range");
    return 0;
  }
  return new_path_raw(pp.parts[idx]);
}

int64_t jc_path_subpath(int64_t p, int32_t begin, int32_t end) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_path_subpath(p, begin, end);
  char *s = path_cstr(p);
  path_parts pp;
  parse_parts(s, &pp);
  int count = pp.empty ? 1 : pp.nparts;
  if (begin < 0 || end > count || begin > end) {
    fs_throw_illegal("subpath range");
    return 0;
  }
  char *joined = join_parts(NULL, NULL, pp.parts + begin, end - begin);
  return new_path_raw(joined);
}

int64_t jc_path_resolve_str(int64_t p, int64_t other) {
  if (other == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_path_resolve_str(p, other);
  char *o = fs_to_utf8(other);
  char *os = fs_norm_input(o);
  path_parts op;
  parse_parts(os, &op);
  if (op.absolute || op.root != NULL) return new_path_raw(os);
  char *ps = path_cstr(p);
  if (ps[0] == 0) return new_path_cstr(os);
  if (os[0] == 0) return new_path_raw(ps);
  sbuf b;
  sb_init(&b);
  sb_puts(&b, ps);
  if (b.len > 0 && !JC_IS_SEP(b.p[b.len - 1])) sb_putc(&b, JC_SEP);
  sb_puts(&b, os);
  return new_path_cstr(b.p);
}

int64_t jc_path_resolve_path(int64_t p, int64_t other) {
  if (other == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_path_resolve_path(p, other);
  return jc_path_resolve_str(p, path_str_obj(other));
}

int64_t jc_path_resolveSibling_str(int64_t p, int64_t other) {
  if (other == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_path_resolveSibling_str(p, other);
  int64_t parent = jc_path_getParent(p);
  if (parent == 0) return jc_path_resolve_str(new_path_raw(""), other);
  return jc_path_resolve_str(parent, other);
}

int64_t jc_path_resolveSibling_path(int64_t p, int64_t other) {
  if (other == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_path_resolveSibling_path(p, other);
  return jc_path_resolveSibling_str(p, path_str_obj(other));
}

int64_t jc_path_relativize(int64_t base, int64_t other) {
  if (base == 0 || other == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(base) || jc_zipfs_path_is_zip(other))
    return jc_zipfs_path_relativize(base, other);
  char *bs = path_cstr(base);
  char *os = path_cstr(other);
  path_parts bp, op;
  parse_parts(bs, &bp);
  parse_parts(os, &op);
  if (bp.absolute != op.absolute) {
    fs_throw_illegal("both paths must be absolute or both relative");
    return 0;
  }
  if ((bp.root != NULL || op.root != NULL) &&
      (bp.root == NULL || op.root == NULL || str_casecmp_os(bp.root, op.root) != 0)) {
    fs_throw_illegal("paths have different roots");
    return 0;
  }
  if ((bp.prefix != NULL || op.prefix != NULL) &&
      (bp.prefix == NULL || op.prefix == NULL || str_casecmp_os(bp.prefix, op.prefix) != 0)) {
    fs_throw_illegal("paths have different roots");
    return 0;
  }
  int common = 0;
  while (common < bp.nparts && common < op.nparts &&
         part_cmp_os(bp.parts[common], op.parts[common]) == 0) {
    common++;
  }
  int up = bp.nparts - common;
  int down = op.nparts - common;
  int total = up + down;
  char **out = (char **)GC_MALLOC((size_t)(total + 1) * sizeof(char *));
  int k = 0;
  for (int i = 0; i < up; i++) out[k++] = "..";
  for (int i = 0; i < down; i++) out[k++] = op.parts[common + i];
  if (k == 0) return new_path_raw("");
  char *joined = join_parts(NULL, NULL, out, k);
  return new_path_raw(joined);
}

int64_t jc_path_toAbsolutePath(int64_t p) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_path_toAbsolutePath(p);
  char *s = path_cstr(p);
  path_parts pp;
  parse_parts(s, &pp);
  if (pp.absolute) return new_path_raw(s);
  char cwd[4096];
#ifdef _WIN32
  char *c = _getcwd(cwd, sizeof cwd);
#else
  char *c = getcwd(cwd, sizeof cwd);
#endif
  if (c == NULL) return new_path_raw(s);
  if (s[0] == 0) return new_path_cstr(cwd);
  sbuf b;
  sb_init(&b);
  sb_puts(&b, cwd);
  if (b.len > 0 && !JC_IS_SEP(b.p[b.len - 1])) sb_putc(&b, JC_SEP);
  if (pp.root && !pp.absolute) {
    /* rooted path on Windows replaces the cwd root */
    sb_init(&b);
    sb_puts(&b, s);
    return new_path_cstr(b.p);
  }
  sb_puts(&b, s);
  return new_path_cstr(b.p);
}

int64_t jc_path_toRealPath(int64_t p, int64_t opts) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_path_toRealPath(p, opts);
  int32_t nofollow = opts_has(opts, 0);
  int64_t abs = jc_path_toAbsolutePath(p);
  char *abs_s = path_cstr(abs);
  if (nofollow) {
    char *norm = path_cstr(jc_path_normalize(abs));
    return new_path_raw(norm);
  }
#ifdef _WIN32
  char full[4096];
  if (_fullpath(full, abs_s, sizeof full) == NULL) {
    fs_throw_nofile(abs_s);
    return 0;
  }
  return new_path_cstr(full);
#else
  char resolved[4096];
  if (realpath(abs_s, resolved) == NULL) {
    fs_throw_nofile(abs_s);
    return 0;
  }
  return new_path_cstr(resolved);
#endif
}

static int path_compare_parts(int64_t p, int64_t other, int ends) {
  if (p == 0 || other == 0) jc_throw_null();
  char *ps = path_cstr(p);
  char *os = path_cstr(other);
  path_parts pp, op;
  parse_parts(ps, &pp);
  parse_parts(os, &op);
  if (pp.empty && op.empty) return 1;
  if (ends) {
    if (op.absolute) return strcmp(ps, os) == 0;
    if (op.nparts > pp.nparts) return 0;
    int off = pp.nparts - op.nparts;
    for (int i = 0; i < op.nparts; i++) {
      if (part_cmp_os(pp.parts[off + i], op.parts[i]) != 0) return 0;
    }
    return 1;
  }
  if (pp.absolute != op.absolute) return 0;
  if ((pp.root || op.root) && (!pp.root || !op.root || str_casecmp_os(pp.root, op.root) != 0)) return 0;
  if (op.nparts > pp.nparts) return 0;
  for (int i = 0; i < op.nparts; i++) {
    if (part_cmp_os(pp.parts[i], op.parts[i]) != 0) return 0;
  }
  return 1;
}

int32_t jc_path_startsWith_path(int64_t p, int64_t other) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_path_startsWith_path(p, other);
  return path_compare_parts(p, other, 0);
}
int32_t jc_path_endsWith_path(int64_t p, int64_t other) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_path_endsWith_path(p, other);
  return path_compare_parts(p, other, 1);
}

int32_t jc_path_startsWith_str(int64_t p, int64_t other) {
  if (other == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_path_startsWith_str(p, other);
  return jc_path_startsWith_path(p, jc_path_of_string(other));
}

int32_t jc_path_endsWith_str(int64_t p, int64_t other) {
  if (other == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_path_endsWith_str(p, other);
  return jc_path_endsWith_path(p, jc_path_of_string(other));
}

int32_t jc_path_equals(int64_t p, int64_t other) {
  if (p == 0 || other == 0) return 0;
  if (p == other) return 1;
  jc_class *k = jc_class_of(other);
  if (k == NULL || (strcmp(k->name, "java/nio/file/Path") != 0 &&
                    strcmp(k->name, "jdk/nio/zipfs/ZipPath") != 0)) return 0;
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_path_equals(p, other);
  if (jc_zipfs_path_is_zip(other)) return 0;
  int64_t os = *(int64_t *)((char *)(intptr_t)other + 8);
  if (os == 0) return 0;
  return str_casecmp_os(path_cstr(p), fs_to_utf8(os)) == 0;
}

int32_t jc_path_hashCode(int64_t p) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_path_hashCode(p);
  const char *s = path_cstr(p);
  uint32_t h = 0;
  for (; *s; s++) {
    unsigned char c = (unsigned char)*s;
#ifdef _WIN32
    c = (unsigned char)tolower(c);
#endif
    h = h * 31u + c;
  }
  return (int32_t)h;
}

int32_t jc_path_compareTo(int64_t p, int64_t other) {
  if (p == 0 || other == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(p) || jc_zipfs_path_is_zip(other))
    return jc_zipfs_path_compareTo(p, other);
  return str_casecmp_os(path_cstr(p), path_cstr(other));
}

int64_t jc_path_iterator(int64_t p) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_path_iterator(p);
  char *s = path_cstr(p);
  path_parts pp;
  parse_parts(s, &pp);
  int count = pp.empty ? 1 : pp.nparts;
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  for (int i = 0; i < count; i++) jc_list_add(list, new_path_raw(pp.parts[i]));
  return jc_list_iterator(list);
}

int64_t jc_path_toUri(int64_t p) {
  if (p == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_path_toUri(p);
  return jc_file_toURI(jc_path_toFile(p));
}

int64_t jc_file_toUri(int64_t f) {
  if (f == 0) jc_throw_null();
  return jc_file_toURI(f);
}

int64_t jc_file_toPath(int64_t f) {
  if (f == 0) jc_throw_null();
  return jc_path_of_string(jc_file_getPath(f));
}

int32_t jc_file_isAbsolute(int64_t f) {
  if (f == 0) jc_throw_null();
  return jc_path_isAbsolute(jc_file_toPath(f));
}

/* ------------------------------------------------------------- FileTime */

static int64_t new_filetime(int64_t ms) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/nio/file/attribute/FileTime"));
  *(int64_t *)((char *)o + 8) = ms;
  return (int64_t)(intptr_t)o;
}

static int64_t filetime_ms(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}

static int64_t unit_to_millis_scale(int64_t unit, int64_t v, int from_unit) {
  int32_t ord = unit == 0 ? 2 : jc_enum_ordinal(unit);
  if (from_unit) {
    switch (ord) {
      case 0: return v / 1000000;
      case 1: return v / 1000;
      case 2: return v;
      case 3: return v * 1000LL;
      case 4: return v * 60000LL;
      case 5: return v * 3600000LL;
      default: return v * 86400000LL;
    }
  }
  switch (ord) {
    case 0: return v * 1000000LL;
    case 1: return v * 1000LL;
    case 2: return v;
    case 3: return v / 1000;
    case 4: return v / 60000;
    case 5: return v / 3600000;
    default: return v / 86400000;
  }
}

int64_t jc_filetime_fromMillis(int64_t ms) { return new_filetime(ms); }

int64_t jc_filetime_from(int64_t value, int64_t unit) {
  return new_filetime(unit_to_millis_scale(unit, value, 1));
}

int64_t jc_filetime_fromInstant(int64_t inst) {
  if (inst == 0) jc_throw_null();
  return new_filetime(jc_instant_toEpochMilli(inst));
}

int64_t jc_filetime_toMillis(int64_t ft) { return filetime_ms(ft); }
int64_t jc_filetime_to(int64_t ft, int64_t unit) { return unit_to_millis_scale(unit, filetime_ms(ft), 0); }
int64_t jc_filetime_toInstant(int64_t ft) { return jc_instant_ofEpochMilli(filetime_ms(ft)); }
int32_t jc_filetime_equals(int64_t a, int64_t b) {
  if (a == 0 || b == 0) return 0;
  jc_class *k = jc_class_of(b);
  if (k == NULL || strcmp(k->name, "java/nio/file/attribute/FileTime") != 0) return 0;
  return filetime_ms(a) == filetime_ms(b);
}
int32_t jc_filetime_hashCode(int64_t ft) {
  int64_t v = filetime_ms(ft);
  return (int32_t)(v ^ (v >> 32));
}
int32_t jc_filetime_compareTo(int64_t a, int64_t b) {
  int64_t x = filetime_ms(a), y = filetime_ms(b);
  return x < y ? -1 : x > y ? 1 : 0;
}
int64_t jc_filetime_toString(int64_t ft) {
  char buf[64];
  snprintf(buf, sizeof buf, "%lld", (long long)filetime_ms(ft));
  return fs_str(buf);
}

/* ------------------------------------------------------------- attributes */

#define ATTR_SIZE_OFF 8
#define ATTR_KIND_OFF 16
#define ATTR_PERM_OFF 20
#define ATTR_MTIME_OFF 24
#define ATTR_ATIME_OFF 32
#define ATTR_CTIME_OFF 40
#define ATTR_DOS_OFF 48
#define ATTR_DEV_OFF 56
#define ATTR_INO_OFF 64
#define ATTR_MODE_OFF 72
#define ATTR_UID_OFF 80
#define ATTR_GID_OFF 88

static const char *platform_attrs_class(void) {
#ifdef _WIN32
  return "java/nio/file/attribute/DosFileAttributes";
#else
  return "java/nio/file/attribute/PosixFileAttributes";
#endif
}

static int32_t dos_flags_for(const char *path, const struct stat *st, int follow) {
  (void)st;
  return (int32_t)fs_read_dos_flags(path, follow);
}

static int64_t attrs_alloc(const char *cls_name) {
  jc_class *k = jc_class_for_name(cls_name);
  if (k == NULL) k = jc_class_for_name("java/nio/file/attribute/BasicFileAttributes");
  jc_object *o = (jc_object *)jc_alloc(k);
  memset((char *)o + 8, 0, 88);
  return (int64_t)(intptr_t)o;
}

static int fill_attrs(int64_t obj, const char *path, int follow) {
  struct stat st;
  if (fs_path_stat(path, follow, &st) != 0) return 0;
  int32_t kind = 3;
  if (S_ISLNK(st.st_mode)) kind = 2;
  else if (S_ISDIR(st.st_mode)) kind = 1;
  else if (S_ISREG(st.st_mode)) kind = 0;
  *(int64_t *)((char *)(intptr_t)obj + ATTR_SIZE_OFF) = (int64_t)st.st_size;
  *(int32_t *)((char *)(intptr_t)obj + ATTR_KIND_OFF) = kind;
  *(int32_t *)((char *)(intptr_t)obj + ATTR_PERM_OFF) = (int32_t)(st.st_mode & 0777);
  *(int64_t *)((char *)(intptr_t)obj + ATTR_MTIME_OFF) = stat_mtime_ms(&st);
  *(int64_t *)((char *)(intptr_t)obj + ATTR_ATIME_OFF) = stat_atime_ms(&st);
  *(int64_t *)((char *)(intptr_t)obj + ATTR_CTIME_OFF) = stat_ctime_ms(&st);
  *(int32_t *)((char *)(intptr_t)obj + ATTR_DOS_OFF) = dos_flags_for(path, &st, follow);
  *(int64_t *)((char *)(intptr_t)obj + ATTR_DEV_OFF) = (int64_t)st.st_dev;
  *(int64_t *)((char *)(intptr_t)obj + ATTR_INO_OFF) = (int64_t)st.st_ino;
  *(int64_t *)((char *)(intptr_t)obj + ATTR_MODE_OFF) = (int64_t)st.st_mode;
  *(int64_t *)((char *)(intptr_t)obj + ATTR_UID_OFF) = (int64_t)st.st_uid;
  *(int64_t *)((char *)(intptr_t)obj + ATTR_GID_OFF) = (int64_t)st.st_gid;
  return 1;
}

static int64_t attrs_for_path(const char *path, int follow, const char *requested) {
  const char *cls = requested ? requested : platform_attrs_class();
  int64_t obj = attrs_alloc(cls);
  if (!fill_attrs(obj, path, follow)) return 0;
  return obj;
}

int64_t jc_attrs_new(int64_t size, int32_t dir) {
  int64_t o = attrs_alloc(platform_attrs_class());
  *(int64_t *)((char *)(intptr_t)o + ATTR_SIZE_OFF) = size;
  *(int32_t *)((char *)(intptr_t)o + ATTR_KIND_OFF) = dir ? 1 : 0;
  return o;
}

int64_t jc_attrs_size(int64_t o) {
  if (o == 0) return 0;
  return *(int64_t *)((char *)(intptr_t)o + ATTR_SIZE_OFF);
}
int32_t jc_attrs_isRegularFile(int64_t o) {
  if (o == 0) return 0;
  return *(int32_t *)((char *)(intptr_t)o + ATTR_KIND_OFF) == 0;
}
int32_t jc_attrs_isDirectory(int64_t o) {
  if (o == 0) return 0;
  return *(int32_t *)((char *)(intptr_t)o + ATTR_KIND_OFF) == 1;
}
int32_t jc_attrs_isSymbolicLink(int64_t o) {
  if (o == 0) return 0;
  return *(int32_t *)((char *)(intptr_t)o + ATTR_KIND_OFF) == 2;
}
int32_t jc_attrs_isOther(int64_t o) {
  if (o == 0) return 0;
  return *(int32_t *)((char *)(intptr_t)o + ATTR_KIND_OFF) == 3;
}
int64_t jc_attrs_lastModifiedTime(int64_t o) {
  if (o == 0) return new_filetime(0);
  return new_filetime(*(int64_t *)((char *)(intptr_t)o + ATTR_MTIME_OFF));
}
int64_t jc_attrs_lastAccessTime(int64_t o) {
  if (o == 0) return new_filetime(0);
  return new_filetime(*(int64_t *)((char *)(intptr_t)o + ATTR_ATIME_OFF));
}
int64_t jc_attrs_creationTime(int64_t o) {
  if (o == 0) return new_filetime(0);
  return new_filetime(*(int64_t *)((char *)(intptr_t)o + ATTR_CTIME_OFF));
}
int64_t jc_attrs_fileKey(int64_t o) {
  if (o == 0) return 0;
  int64_t dev = *(int64_t *)((char *)(intptr_t)o + ATTR_DEV_OFF);
  int64_t ino = *(int64_t *)((char *)(intptr_t)o + ATTR_INO_OFF);
  if (dev == 0 && ino == 0) return 0;
  char buf[96];
  snprintf(buf, sizeof buf, "%lld:%lld", (long long)dev, (long long)ino);
  return fs_str(buf);
}

static int64_t make_principal(const char *cls, const char *name) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/nio/file/attribute/UserPrincipal");
  jc_object *o = (jc_object *)jc_alloc(k);
  *(int64_t *)((char *)o + 8) = fs_str(name ? name : "");
  return (int64_t)(intptr_t)o;
}

static const char *principal_name_cstr(int64_t o) {
  if (o == 0) return "";
  int64_t v = *(int64_t *)((char *)(intptr_t)o + 8);
  return v ? fs_to_utf8(v) : "";
}

int64_t jc_principal_getName(int64_t o) { return fs_str(principal_name_cstr(o)); }
int64_t jc_principal_toString(int64_t o) { return fs_str(principal_name_cstr(o)); }
int32_t jc_principal_equals(int64_t a, int64_t b) {
  if (a == 0 || b == 0) return 0;
  jc_class *k = jc_class_of(b);
  if (k == NULL || !strstr(k->name, "Principal")) return 0;
  return strcmp(principal_name_cstr(a), principal_name_cstr(b)) == 0;
}
int32_t jc_principal_hashCode(int64_t o) {
  const char *s = principal_name_cstr(o);
  uint32_t h = 0;
  for (; *s; s++) h = h * 31u + (unsigned char)*s;
  return (int32_t)h;
}

static int64_t make_posix_perm_set(int32_t mode) {
  int64_t set = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/LinkedHashSet"));
  jc_hashset_init(set);
  static const int32_t bits[9] = {0400, 0200, 0100, 0040, 0020, 0010, 0004, 0002, 0001};
  for (int i = 0; i < 9; i++) {
    if (mode & bits[i]) jc_set_add(set, jc_fs_enum(19 + i));
  }
  return set;
}

static int32_t mode_from_perm_set(int64_t set) {
  if (set == 0) jc_throw_null();
  static const int32_t bits[9] = {0400, 0200, 0100, 0040, 0020, 0010, 0004, 0002, 0001};
  int32_t mode = 0;
  int64_t it = jc_set_iterator(set);
  while (jc_iter_hasNext(it)) {
    int64_t v = jc_iter_next(it);
    int32_t ord = jc_fs_opt_ordinal(v);
    if (ord >= 0 && ord < 9) mode |= bits[ord];
  }
  return mode;
}

int64_t jc_attrs_permissions(int64_t o) {
  if (o == 0) return 0;
  return make_posix_perm_set(*(int32_t *)((char *)(intptr_t)o + ATTR_PERM_OFF));
}

static void current_user_group(char *user, size_t un, char *group, size_t gn) {
#ifdef _WIN32
  snprintf(user, un, "%s", "user");
  snprintf(group, gn, "%s", "group");
#else
  snprintf(user, un, "%s", getenv("USER") ? getenv("USER") : "user");
  snprintf(group, gn, "%s", getenv("GROUP") ? getenv("GROUP") : "group");
#endif
}

int64_t jc_attrs_owner(int64_t o) {
  char user[128], group[128];
  current_user_group(user, sizeof user, group, sizeof group);
#ifndef _WIN32
  if (o != 0) {
    uid_t uid = (uid_t)*(int64_t *)((char *)(intptr_t)o + ATTR_UID_OFF);
    struct passwd *pw = getpwuid(uid);
    if (pw != NULL && pw->pw_name != NULL) snprintf(user, sizeof user, "%s", pw->pw_name);
  }
#else
  (void)o;
#endif
  return make_principal("java/nio/file/attribute/UserPrincipal", user);
}
int64_t jc_attrs_group(int64_t o) {
  char user[128], group[128];
  current_user_group(user, sizeof user, group, sizeof group);
#ifndef _WIN32
  if (o != 0) {
    gid_t gid = (gid_t)*(int64_t *)((char *)(intptr_t)o + ATTR_GID_OFF);
    struct group *gr = getgrgid(gid);
    if (gr != NULL && gr->gr_name != NULL) snprintf(group, sizeof group, "%s", gr->gr_name);
  }
#else
  (void)o;
#endif
  return make_principal("java/nio/file/attribute/GroupPrincipal", group);
}

int32_t jc_attrs_dos_isReadOnly(int64_t o) { return o && (*(int32_t *)((char *)(intptr_t)o + ATTR_DOS_OFF) & 1); }
int32_t jc_attrs_dos_isHidden(int64_t o) { return o && (*(int32_t *)((char *)(intptr_t)o + ATTR_DOS_OFF) & 2); }
int32_t jc_attrs_dos_isArchive(int64_t o) { return o && (*(int32_t *)((char *)(intptr_t)o + ATTR_DOS_OFF) & 4); }
int32_t jc_attrs_dos_isSystem(int64_t o) { return o && (*(int32_t *)((char *)(intptr_t)o + ATTR_DOS_OFF) & 8); }

/* ---------------------------------------------------------- Posix perms */

int64_t jc_posixperms_fromString(int64_t s) {
  if (s == 0) jc_throw_null();
  char *str = fs_to_utf8(s);
  if (strlen(str) != 9) {
    fs_throw_illegal("invalid permission string");
    return 0;
  }
  int64_t set = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/LinkedHashSet"));
  jc_hashset_init(set);
  for (int i = 0; i < 9; i++) {
    char c = str[i];
    int want = (i % 3 == 0) ? 'r' : (i % 3 == 1) ? 'w' : 'x';
    if (c != '-' && c != want) {
      fs_throw_illegal("invalid permission string");
      return 0;
    }
    if (c == want) jc_set_add(set, jc_fs_enum(19 + i));
  }
  return set;
}

int64_t jc_posixperms_toString(int64_t set) {
  if (set == 0) jc_throw_null();
  char buf[10];
  for (int i = 0; i < 9; i++) buf[i] = '-';
  buf[9] = 0;
  int64_t it = jc_set_iterator(set);
  while (jc_iter_hasNext(it)) {
    int64_t v = jc_iter_next(it);
    int32_t ord = jc_fs_opt_ordinal(v);
    if (ord >= 0 && ord < 9) {
      buf[ord] = (ord % 3 == 0) ? 'r' : (ord % 3 == 1) ? 'w' : 'x';
    }
  }
  return fs_str(buf);
}

int64_t jc_posixperms_asFileAttribute(int64_t set) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/nio/file/attribute/FileAttribute"));
  *(int64_t *)((char *)o + 8) = fs_str("posix:permissions");
  *(int64_t *)((char *)o + 16) = set;
  return (int64_t)(intptr_t)o;
}

int64_t jc_fileattr_name(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}
int64_t jc_fileattr_value(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 16);
}

static void apply_file_attrs(const char *path, int64_t attrs) {
  if (attrs == 0) return;
  jc_array *a = FA(attrs);
  for (int32_t i = 0; i < a->length; i++) {
    int64_t fa = *(int64_t *)(a->data + (size_t)i * 8);
    if (fa == 0) continue;
    int64_t name = *(int64_t *)((char *)(intptr_t)fa + 8);
    int64_t val = *(int64_t *)((char *)(intptr_t)fa + 16);
    if (name != 0 && jc_str_equals(name, fs_str("posix:permissions"))) {
#ifndef _WIN32
      fs_chmod(path, mode_from_perm_set(val));
#else
      (void)val;
#endif
    }
  }
}

/* ---------------------------------------------------------------- Files */

static int64_t nofollow_opts(int64_t opts) { return opts_has(opts, 0); }

int64_t jc_files_readAllBytes(int64_t p) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_readAllBytes(p);
  char *path = path_cstr(p);
  FILE *f = jc_sys_fopen(path, "rb");
  if (f == NULL) {
    fs_throw_nofile(path);
    return 0;
  }
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (n < 0) n = 0;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), (int32_t)n, 1);
  size_t got = n > 0 ? fread(a->data, 1, (size_t)n, f) : 0;
  fclose(f);
  a->length = (int32_t)got;
  return (int64_t)(intptr_t)a;
}

int64_t jc_files_write(int64_t p, int64_t arr, int64_t opts) {
  if (arr == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_write(p, arr, opts);
  jc_array *a = FA(arr);
  char *path = path_cstr(p);
  FILE *f = jc_sys_fopen(path, "wb");
  if (f == NULL) {
    fs_throw_io("cannot write file");
    return p;
  }
  if (a->length > 0) fwrite(a->data, 1, (size_t)a->length, f);
  fclose(f);
  return p;
}

static int fs_exists_cstr(const char *path, int follow) {
  struct stat st;
  return fs_path_stat(path, follow, &st) == 0;
}

int32_t jc_files_exists(int64_t p, int64_t opts) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_exists(p, opts);
  return fs_exists_cstr(path_cstr(p), !nofollow_opts(opts));
}
int32_t jc_files_notExists(int64_t p, int64_t opts) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_notExists(p, opts);
  struct stat st;
  return fs_path_stat(path_cstr(p), !nofollow_opts(opts), &st) != 0;
}
int32_t jc_files_isDirectory(int64_t p, int64_t opts) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_isDirectory(p, opts);
  struct stat st;
  return fs_path_stat(path_cstr(p), !nofollow_opts(opts), &st) == 0 && S_ISDIR(st.st_mode);
}
int32_t jc_files_isRegularFile(int64_t p, int64_t opts) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_isRegularFile(p, opts);
  struct stat st;
  return fs_path_stat(path_cstr(p), !nofollow_opts(opts), &st) == 0 && S_ISREG(st.st_mode);
}
int32_t jc_files_isSymbolicLink(int64_t p) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_isSymbolicLink(p);
  struct stat st;
  return fs_path_stat(path_cstr(p), 0, &st) == 0 && S_ISLNK(st.st_mode);
}
int32_t jc_files_isHidden(int64_t p) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_isHidden(p);
  char *path = path_cstr(p);
#ifdef _WIN32
  struct stat st;
  if (fs_path_stat(path, 1, &st) != 0) {
    fs_throw_nofile(path);
    return 0;
  }
#else
  (void)path;
#endif
  return fs_is_hidden(path);
}
int32_t jc_files_isReadable(int64_t p) { if (jc_zipfs_path_is_zip(p)) return jc_zipfs_isReadable(p); return access(path_cstr(p), R_OK) == 0; }
int32_t jc_files_isWritable(int64_t p) { if (jc_zipfs_path_is_zip(p)) return jc_zipfs_isWritable(p); return access(path_cstr(p), W_OK) == 0; }
int32_t jc_files_isExecutable(int64_t p) { if (jc_zipfs_path_is_zip(p)) return jc_zipfs_isExecutable(p); return access(path_cstr(p), X_OK) == 0; }

int64_t jc_files_size(int64_t p) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_size(p);
  struct stat st;
  char *path = path_cstr(p);
  if (fs_path_stat(path, 1, &st) != 0) {
    fs_throw_nofile(path);
    return 0;
  }
  return (int64_t)st.st_size;
}

int64_t jc_files_getLastModifiedTime(int64_t p, int64_t opts) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_getLastModifiedTime(p, opts);
  struct stat st;
  char *path = path_cstr(p);
  if (fs_path_stat(path, !nofollow_opts(opts), &st) != 0) {
    fs_throw_nofile(path);
    return 0;
  }
  return new_filetime(stat_mtime_ms(&st));
}

int64_t jc_files_setLastModifiedTime(int64_t p, int64_t ft) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_setLastModifiedTime(p, ft);
  char *path = path_cstr(p);
  if (!fs_exists_cstr(path, 1)) {
    fs_throw_nofile(path);
    return p;
  }
  if (fs_set_times_cstr(path, 0, 0, 1, filetime_ms(ft), 1) != 0) fs_throw_io("setLastModifiedTime failed");
  return p;
}

int64_t jc_files_createDirectories(int64_t p, int64_t attrs) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_createDirectories(p, attrs);
  char *path = path_cstr(p);
  size_t n = strlen(path);
  if (n == 0) {
    fs_throw_io("empty path");
    return p;
  }
  for (size_t i = 1; i <= n; i++) {
    if (JC_IS_SEP(path[i]) || path[i] == '\0') {
      char saved = path[i];
      path[i] = '\0';
      if (path[0] != 0) {
        struct stat st;
        if (fs_path_stat(path, 1, &st) == 0) {
          if (!S_ISDIR(st.st_mode)) {
            if (saved == '\0') {
              path[i] = saved;
              fs_throw_exists(path);
              return p;
            }
            path[i] = saved;
            size_t j = i + 1;
            while (path[j] && !JC_IS_SEP(path[j])) j++;
            char msg[8192];
            snprintf(msg, sizeof msg, "%.*s: Not a directory", (int)j, path);
            fs_throw("java/nio/file/FileSystemException", msg);
            return p;
          }
        } else if (fs_mkdir(path) != 0 && errno != EEXIST) {
          path[i] = saved;
          fs_throw_io("cannot create directory");
          return p;
        }
      }
      path[i] = saved;
    }
  }
  apply_file_attrs(path, attrs);
  return p;
}

int64_t jc_files_createDirectory(int64_t p, int64_t attrs) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_createDirectory(p, attrs);
  char *path = path_cstr(p);
  struct stat st;
  if (fs_path_stat(path, 1, &st) == 0) {
    fs_throw_exists(path);
    return p;
  }
  if (fs_mkdir(path) != 0) {
    fs_throw_io("cannot create directory");
    return p;
  }
  apply_file_attrs(path, attrs);
  return p;
}

int64_t jc_files_createFile(int64_t p, int64_t attrs) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_createFile(p, attrs);
  char *path = path_cstr(p);
  struct stat st;
  if (fs_path_stat(path, 0, &st) == 0) {
    fs_throw_exists(path);
    return p;
  }
  FILE *f = jc_sys_fopen(path, "wb");
  if (f == NULL) {
    fs_throw_io("cannot create file");
    return p;
  }
  fclose(f);
  apply_file_attrs(path, attrs);
  return p;
}

void jc_files_delete(int64_t p) {
  if (jc_zipfs_path_is_zip(p)) { jc_zipfs_delete(p); return; }
  char *path = path_cstr(p);
  struct stat st;
  if (fs_path_stat(path, 0, &st) != 0) {
    fs_throw_nofile(path);
    return;
  }
  if (S_ISDIR(st.st_mode)) {
    if (fs_rmdir(path) != 0) {
      if (errno == ENOTEMPTY || errno == EEXIST)
        fs_throw("java/nio/file/DirectoryNotEmptyException", path);
      else
        fs_throw_io("cannot delete directory");
    }
  } else {
    if (fs_unlink(path) != 0) fs_throw_io("cannot delete file");
  }
}

int32_t jc_files_deleteIfExists(int64_t p) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_deleteIfExists(p);
  char *path = path_cstr(p);
  struct stat st;
  if (fs_path_stat(path, 0, &st) != 0) return 0;
  jc_files_delete(p);
  return 1;
}

static int fs_copy_file(const char *from, const char *to) {
  FILE *in = jc_sys_fopen(from, "rb");
  if (in == NULL) return -1;
  FILE *out = jc_sys_fopen(to, "wb");
  if (out == NULL) {
    fclose(in);
    return -1;
  }
  char buf[8192];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, in)) > 0) fwrite(buf, 1, n, out);
  fclose(in);
  fclose(out);
  return 0;
}

int64_t jc_files_copy(int64_t from, int64_t to, int64_t opts) {
  if (jc_zipfs_path_is_zip(from) || jc_zipfs_path_is_zip(to))
    return jc_zipfs_copy(from, to, opts);
  char *src = path_cstr(from);
  char *dst = path_cstr(to);
  int nofollow = opts_has(opts, 0);
  int copy_attrs = 0;
  struct stat sst;
  if (fs_path_stat(src, !nofollow, &sst) != 0) {
    fs_throw_nofile(src);
    return to;
  }
  int replace_existing = 0;
  if (opts != 0) {
    jc_array *oa = FA(opts);
    for (int32_t i = 0; i < oa->length; i++) {
      int64_t v = *(int64_t *)(oa->data + (size_t)i * 8);
      if (v == 0) continue;
      int32_t ord = jc_fs_opt_ordinal(v);
      jc_class *k = jc_class_of(v);
      if (k == NULL) continue;
      if (strcmp(k->name, "java/nio/file/StandardCopyOption") == 0) {
        if (ord == 0) replace_existing = 1;
        if (ord == 1) copy_attrs = 1;
      } else if (strcmp(k->name, "java/nio/file/LinkOption") == 0) {
        if (ord == 0) nofollow = 1;
      }
    }
  }
  struct stat dst_st;
  int dst_exists = fs_path_stat(dst, 0, &dst_st) == 0;
  if (dst_exists && !replace_existing) {
    fs_throw_exists(dst);
    return to;
  }
  if (S_ISLNK(sst.st_mode) && nofollow) {
    if (dst_exists) jc_files_delete(to);
    int64_t target = fs_read_symlink_cstr(src);
    if (target == 0) {
      fs_throw_io("cannot read symbolic link");
      return to;
    }
    if (fs_create_symlink(fs_to_utf8(target), dst) != 0) {
      fs_throw_io("cannot create symbolic link");
      return to;
    }
    return to;
  }
  if (S_ISDIR(sst.st_mode)) {
    if (dst_exists) {
      if (!S_ISDIR(dst_st.st_mode)) {
        fs_throw_exists(dst);
        return to;
      }
    } else if (fs_mkdir(dst) != 0) {
      fs_throw_io("cannot create directory");
      return to;
    }
    if (copy_attrs) fs_chmod(dst, sst.st_mode & 0777);
    return to;
  }
  if (dst_exists && replace_existing) jc_files_delete(to);
  if (fs_copy_file(src, dst) != 0) {
    fs_throw_io("cannot copy file");
    return to;
  }
  if (copy_attrs) {
    fs_chmod(dst, sst.st_mode & 0777);
    fs_set_times_cstr(dst, 0, 0, 1, stat_mtime_ms(&sst), 1);
  }
  return to;
}

int64_t jc_files_createTempFile(int64_t dir, int64_t prefix, int64_t suffix, int64_t attrs) {
  if (prefix == 0) jc_throw_null();
  jc_string *ps = (jc_string *)(intptr_t)prefix;
  if (ps->length < 3) {
    fs_throw_illegal("Prefix string too short");
    return 0;
  }
  char *pre = fs_to_utf8(prefix);
  char *suf = suffix == 0 ? (char *)".tmp" : fs_to_utf8(suffix);
  char *d = NULL;
  if (dir != 0) {
    d = path_cstr(dir);
  } else {
    int64_t key = fs_str("java.io.tmpdir");
    int64_t prop = jc_system_getProperty(key);
    if (prop != 0) d = fs_to_utf8(prop);
    if (d == NULL || d[0] == '\0') {
      const char *env = getenv("TMPDIR");
      d = (char *)(env != NULL ? env : "/tmp");
    }
  }
  struct stat st;
  if (stat(d, &st) != 0 || !S_ISDIR(st.st_mode)) {
    fs_throw_io("No such file or directory");
    return 0;
  }
  char *path = jc_temp_create_file(d, pre, suf);
  if (path == NULL) {
    fs_throw_io("Unable to create temporary file");
    return 0;
  }
  if (attrs != 0) apply_file_attrs(path, attrs);
  int64_t result = jc_path_of_string(fs_str(path));
  free(path);
  return result;
}

int64_t jc_files_createTempFile_default(int64_t prefix, int64_t suffix, int64_t attrs) {
  return jc_files_createTempFile(0, prefix, suffix, attrs);
}

int64_t jc_files_copy_in_stream(int64_t in, int64_t target, int64_t opts) {
  if (in == 0 || target == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(target)) {
    int64_t out = jc_zipfs_newOutputStream(target, 0);
    char buf[8192];
    int64_t total = 0;
    for (;;) {
      int32_t n = jc_stream_read_bytes(in, buf, (int32_t)sizeof buf);
      if (n <= 0) break;
      jc_out_write_bytes_any(out, (const uint8_t *)buf, n);
      total += n;
    }
    jc_is_close_any(out);
    return total;
  }
  char *dst = path_cstr(target);
  int replace_existing = 0;
  if (opts != 0) {
    jc_array *oa = FA(opts);
    for (int32_t i = 0; i < oa->length; i++) {
      int64_t v = *(int64_t *)(oa->data + (size_t)i * 8);
      if (v == 0) continue;
      jc_class *k = jc_class_of(v);
      if (k != NULL && strcmp(k->name, "java/nio/file/StandardCopyOption") == 0 &&
          jc_fs_opt_ordinal(v) == 0)
        replace_existing = 1;
    }
  }
  struct stat st;
  if (fs_path_stat(dst, 1, &st) == 0 && !replace_existing) {
    fs_throw_exists(dst);
    return 0;
  }
  FILE *f = fopen(dst, "wb");
  if (f == NULL) {
    fs_throw_io("cannot write file");
    return 0;
  }
  char buf[8192];
  int64_t total = 0;
  for (;;) {
    int32_t n = jc_stream_read_bytes(in, buf, (int32_t)sizeof buf);
    if (n <= 0) break;
    if (fwrite(buf, 1, (size_t)n, f) != (size_t)n) {
      fclose(f);
      fs_throw_io("cannot write file");
      return total;
    }
    total += n;
  }
  fclose(f);
  return total;
}

int64_t jc_files_copy_out_stream(int64_t src, int64_t out) {
  if (src == 0 || out == 0) jc_throw_null();
  char *path = path_cstr(src);
  FILE *f = fopen(path, "rb");
  if (f == NULL) {
    fs_throw_nofile(path);
    return 0;
  }
  char buf[8192];
  int64_t total = 0;
  for (;;) {
    size_t n = fread(buf, 1, sizeof buf, f);
    if (n > 0) {
      jc_out_write_bytes_any(out, (const uint8_t *)buf, (int32_t)n);
      total += (int64_t)n;
    }
    if (n < sizeof buf) break;
  }
  fclose(f);
  return total;
}

int64_t jc_files_move(int64_t from, int64_t to, int64_t opts) {
  if (jc_zipfs_path_is_zip(from) || jc_zipfs_path_is_zip(to))
    return jc_zipfs_move(from, to, opts);
  char *src = path_cstr(from);
  char *dst = path_cstr(to);
  int replace_existing = 0;
  if (opts != 0) {
    jc_array *oa = FA(opts);
    for (int32_t i = 0; i < oa->length; i++) {
      int64_t v = *(int64_t *)(oa->data + (size_t)i * 8);
      if (v == 0) continue;
      jc_class *k = jc_class_of(v);
      if (k != NULL && strcmp(k->name, "java/nio/file/StandardCopyOption") == 0 &&
          jc_fs_opt_ordinal(v) == 0)
        replace_existing = 1;
    }
  }
  if (!fs_exists_cstr(src, 0)) {
    fs_throw_nofile(src);
    return to;
  }
  struct stat dst_st;
  int dst_exists = fs_path_stat(dst, 0, &dst_st) == 0;
  if (dst_exists) {
    if (!replace_existing) {
      fs_throw_exists(dst);
      return to;
    }
    jc_files_delete(to);
  }
  if (rename(src, dst) != 0) {
    /* Cross-device move falls back to copy + delete. */
    struct stat sst;
    if (fs_path_stat(src, 0, &sst) == 0 && S_ISDIR(sst.st_mode)) {
      fs_throw_io("cross-device directory move");
      return to;
    }
    jc_files_copy(from, to, 0);
    jc_files_delete(from);
  }
  return to;
}

int64_t jc_files_createSymbolicLink(int64_t link, int64_t target, int64_t attrs) {
  if (jc_zipfs_path_is_zip(link) || jc_zipfs_path_is_zip(target))
    return jc_zipfs_createSymbolicLink(link, target, attrs);
  (void)attrs;
  char *lp = path_cstr(link);
  char *tp = path_cstr(target);
  if (fs_create_symlink(tp, lp) != 0) {
    fs_throw_io("cannot create symbolic link");
    return link;
  }
  return link;
}

int64_t jc_files_createLink(int64_t link, int64_t existing) {
  if (jc_zipfs_path_is_zip(link) || jc_zipfs_path_is_zip(existing))
    return jc_zipfs_createLink(link, existing);
  char *lp = path_cstr(link);
  char *ep = path_cstr(existing);
  if (fs_create_hardlink(ep, lp) != 0) {
    fs_throw_io("cannot create link");
    return link;
  }
  return link;
}

int64_t jc_files_readSymbolicLink(int64_t p) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_readSymbolicLink(p);
  char *path = path_cstr(p);
  struct stat st;
  if (fs_path_stat(path, 0, &st) != 0) {
    fs_throw_nofile(path);
    return 0;
  }
  if (!S_ISLNK(st.st_mode)) {
    fs_throw_illegal("not a symbolic link");
    return 0;
  }
  int64_t target = fs_read_symlink_cstr(path);
  if (target == 0) {
    fs_throw_io("cannot read symbolic link");
    return 0;
  }
  return jc_path_of_string(target);
}

int32_t jc_files_isSameFile(int64_t a, int64_t b) {
  if (jc_zipfs_path_is_zip(a) || jc_zipfs_path_is_zip(b))
    return jc_zipfs_isSameFile(a, b);
  char *as = path_cstr(a);
  char *bs = path_cstr(b);
  struct stat ast, bst;
  if (fs_path_stat(as, 1, &ast) != 0) {
    fs_throw_nofile(as);
    return 0;
  }
  if (fs_path_stat(bs, 1, &bst) != 0) {
    fs_throw_nofile(bs);
    return 0;
  }
#ifdef _WIN32
  return str_casecmp_os(as, bs) == 0 || (ast.st_dev == bst.st_dev && ast.st_ino == bst.st_ino);
#else
  return ast.st_dev == bst.st_dev && ast.st_ino == bst.st_ino;
#endif
}

int64_t jc_files_readAttributes(int64_t p, int64_t typeClass, int64_t opts) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_readAttributes(p, typeClass, opts);
  char *path = path_cstr(p);
  int follow = !nofollow_opts(opts);
  const char *want = NULL;
  if (typeClass != 0) {
    jc_class *k = (jc_class *)(intptr_t)typeClass;
    want = k->name;
    if (strcmp(want, "java/nio/file/attribute/PosixFileAttributes") == 0) {
#ifndef _WIN32
      /* supported */
#else
      fs_throw_unsupported("posix attributes not supported");
      return 0;
#endif
    } else if (strcmp(want, "java/nio/file/attribute/DosFileAttributes") == 0) {
#if JC_HAVE_DOS_ATTRS
      /* supported natively on Windows and by the Linux provider */
#else
      fs_throw_unsupported("dos attributes not supported");
      return 0;
#endif
    } else if (strcmp(want, "java/nio/file/attribute/BasicFileAttributes") == 0) {
      want = NULL;
    }
  }
  int64_t obj = attrs_for_path(path, follow, want);
  if (obj == 0) {
    fs_throw_nofile(path);
    return 0;
  }
  return obj;
}

int64_t jc_files_getPosixFilePermissions(int64_t p, int64_t opts) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_getPosixFilePermissions(p, opts);
#ifndef _WIN32
  int64_t attrs = jc_files_readAttributes(p, (int64_t)(intptr_t)jc_class_for_name("java/nio/file/attribute/PosixFileAttributes"), opts);
  return jc_attrs_permissions(attrs);
#else
  (void)p; (void)opts;
  fs_throw_unsupported("posix attributes not supported");
  return 0;
#endif
}

int64_t jc_files_setPosixFilePermissions(int64_t p, int64_t set) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_setPosixFilePermissions(p, set);
#ifndef _WIN32
  char *path = path_cstr(p);
  if (!fs_exists_cstr(path, 1)) {
    fs_throw_nofile(path);
    return p;
  }
  int32_t mode = mode_from_perm_set(set);
  if (fs_chmod(path, mode) != 0) fs_throw_io("setPosixFilePermissions failed");
  return p;
#else
  (void)p; (void)set;
  fs_throw_unsupported("posix attributes not supported");
  return p;
#endif
}

static int64_t attrs_value_by_name(int64_t attrs, const char *view, const char *name) {
  if (strcmp(name, "size") == 0) {
    int64_t v = *(int64_t *)((char *)(intptr_t)attrs + ATTR_SIZE_OFF);
    return jc_box(jc_class_for_name("java/lang/Long"), v);
  }
  if (strcmp(name, "isDirectory") == 0) return jc_attrs_isDirectory(attrs) ? jc_box_true() : jc_box_false();
  if (strcmp(name, "isRegularFile") == 0) return jc_attrs_isRegularFile(attrs) ? jc_box_true() : jc_box_false();
  if (strcmp(name, "isSymbolicLink") == 0) return jc_attrs_isSymbolicLink(attrs) ? jc_box_true() : jc_box_false();
  if (strcmp(name, "isOther") == 0) return jc_attrs_isOther(attrs) ? jc_box_true() : jc_box_false();
  if (strcmp(name, "lastModifiedTime") == 0) return jc_attrs_lastModifiedTime(attrs);
  if (strcmp(name, "lastAccessTime") == 0) return jc_attrs_lastAccessTime(attrs);
  if (strcmp(name, "creationTime") == 0) return jc_attrs_creationTime(attrs);
  if (strcmp(name, "fileKey") == 0) return jc_attrs_fileKey(attrs);
  if (strcmp(name, "permissions") == 0) {
    if (strcmp(view, "posix") == 0 || strcmp(view, "unix") == 0) return jc_attrs_permissions(attrs);
  }
  if (strcmp(name, "owner") == 0) return jc_attrs_owner(attrs);
  if (strcmp(name, "group") == 0) return jc_attrs_group(attrs);
  if (strcmp(name, "mode") == 0) {
    int64_t mode = *(int64_t *)((char *)(intptr_t)attrs + ATTR_MODE_OFF);
    return jc_box(jc_class_for_name("java/lang/Integer"), mode);
  }
  if (strcmp(name, "readonly") == 0 || strcmp(name, "hidden") == 0 ||
      strcmp(name, "archive") == 0 || strcmp(name, "system") == 0) {
    int32_t flag = 0;
    if (strcmp(view, "dos") == 0) {
      if (strcmp(name, "readonly") == 0) flag = jc_attrs_dos_isReadOnly(attrs);
      else if (strcmp(name, "hidden") == 0) flag = jc_attrs_dos_isHidden(attrs);
      else if (strcmp(name, "archive") == 0) flag = jc_attrs_dos_isArchive(attrs);
      else flag = jc_attrs_dos_isSystem(attrs);
    }
    return flag ? jc_box_true() : jc_box_false();
  }
  return 0;
}

int64_t jc_files_getAttribute(int64_t p, int64_t nameObj, int64_t opts) {
  if (nameObj == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_getAttribute(p, nameObj, opts);
  char *attr = fs_to_utf8(nameObj);
  char *colon = strchr(attr, ':');
  char *view = "basic";
  char *name = attr;
  char save = 0;
  if (colon != NULL) {
    save = *colon;
    *colon = 0;
    view = attr;
    name = colon + 1;
  }
  const char *cls = NULL;
  if (strcmp(view, "posix") == 0 || strcmp(view, "unix") == 0)
    cls = "java/nio/file/attribute/PosixFileAttributes";
  else if (strcmp(view, "dos") == 0)
    cls = "java/nio/file/attribute/DosFileAttributes";
  int64_t attrs = jc_files_readAttributes(p, cls ? (int64_t)(intptr_t)jc_class_for_name(cls) : 0, opts);
  int64_t v = attrs_value_by_name(attrs, view, name);
  if (colon != NULL) *colon = save;
  if (v == 0) {
    fs_throw_illegal("unknown attribute");
    return 0;
  }
  return v;
}

int64_t jc_files_setAttribute(int64_t p, int64_t nameObj, int64_t value, int64_t opts) {
  if (nameObj == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_setAttribute(p, nameObj, value, opts);
  char *attr = fs_to_utf8(nameObj);
  char *colon = strchr(attr, ':');
  char *view = "basic";
  char *name = attr;
  if (colon != NULL) {
    *colon = 0;
    view = attr;
    name = colon + 1;
  }
#if !JC_HAVE_DOS_ATTRS
  if (strcmp(view, "dos") == 0) {
    fs_throw_unsupported("dos attributes not supported");
    return p;
  }
#endif
  char *path = path_cstr(p);
  if (strcmp(name, "lastModifiedTime") == 0) {
    if (value == 0) jc_throw_null();
    if (fs_set_times_cstr(path, 0, 0, 1, filetime_ms(value), !nofollow_opts(opts)) != 0)
      fs_throw_io("set lastModifiedTime failed");
    return p;
  }
  if (strcmp(name, "lastAccessTime") == 0) {
    if (value == 0) jc_throw_null();
    if (fs_set_times_cstr(path, 1, filetime_ms(value), 0, 0, !nofollow_opts(opts)) != 0)
      fs_throw_io("set lastAccessTime failed");
    return p;
  }
  if (strcmp(name, "permissions") == 0) {
#ifndef _WIN32
    if (strcmp(view, "posix") != 0 && strcmp(view, "unix") != 0)
      fs_throw_unsupported("permissions require posix view");
    int32_t mode = mode_from_perm_set(value);
    if (fs_chmod(path, mode) != 0) fs_throw_io("set permissions failed");
    return p;
#else
    fs_throw_unsupported("posix attributes not supported");
    return p;
#endif
  }
  if (strcmp(view, "dos") == 0) {
    int follow = !nofollow_opts(opts);
    struct stat st;
    if (fs_path_stat(path, follow, &st) != 0) {
      fs_throw_nofile(path);
      return p;
    }
    if (value == 0) jc_throw_null();
    int on = jc_unbox(value) != 0;
    int bit = 0;
    if (strcmp(name, "readonly") == 0) bit = 1;
    else if (strcmp(name, "hidden") == 0) bit = 2;
    else if (strcmp(name, "archive") == 0) bit = 4;
    else if (strcmp(name, "system") == 0) bit = 8;
    else {
      fs_throw_unsupported("unsupported dos attribute");
      return p;
    }
    int flags = fs_read_dos_flags(path, follow);
    if (on) flags |= bit; else flags &= ~bit;
    if (fs_write_dos_flags(path, flags, follow) != 0)
      fs_throw_io("cannot set dos attribute");
    return p;
  }
  fs_throw_unsupported("unsupported attribute");
  return p;
}

int64_t jc_files_readAttributesMap(int64_t p, int64_t patternObj, int64_t opts) {
  if (patternObj == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_readAttributesMap(p, patternObj, opts);
  char *pat = fs_to_utf8(patternObj);
  char *colon = strchr(pat, ':');
  char *view = "basic";
  char *names = pat;
  if (colon != NULL) {
    *colon = 0;
    view = pat;
    names = colon + 1;
  }
  const char *cls = NULL;
  if (strcmp(view, "posix") == 0 || strcmp(view, "unix") == 0)
    cls = "java/nio/file/attribute/PosixFileAttributes";
  else if (strcmp(view, "dos") == 0)
    cls = "java/nio/file/attribute/DosFileAttributes";
  int64_t attrs = jc_files_readAttributes(p, cls ? (int64_t)(intptr_t)jc_class_for_name(cls) : 0, opts);
  int64_t map = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/HashMap"));
  jc_map_init(map);
  static const char *basic_names[] = {"size", "isDirectory", "isRegularFile", "isSymbolicLink",
                                     "isOther", "lastModifiedTime", "lastAccessTime",
                                     "creationTime", "fileKey", NULL};
  static const char *posix_names[] = {"permissions", "owner", "group", "mode", NULL};
  static const char *dos_names[] = {"readonly", "hidden", "archive", "system", NULL};
  int all = strcmp(names, "*") == 0;
  const char *order[32];
  int nlist = 0;
  for (int i = 0; basic_names[i]; i++) order[nlist++] = basic_names[i];
  if (strcmp(view, "posix") == 0 || strcmp(view, "unix") == 0) {
    for (int i = 0; posix_names[i]; i++) {
      if (strcmp(view, "posix") == 0 && strcmp(posix_names[i], "mode") == 0) continue;
      order[nlist++] = posix_names[i];
    }
  } else if (strcmp(view, "dos") == 0) {
    for (int i = 0; dos_names[i]; i++) order[nlist++] = dos_names[i];
  }
  for (int i = 0; i < nlist; i++) {
    if (!all) {
      int found = 0;
      const char *q = names;
      while (*q) {
        const char *comma = strchr(q, ',');
        size_t len = comma ? (size_t)(comma - q) : strlen(q);
        if (strlen(order[i]) == len && strncmp(order[i], q, len) == 0) { found = 1; break; }
        if (!comma) break;
        q = comma + 1;
      }
      if (!found) continue;
    }
    int64_t v = attrs_value_by_name(attrs, view, order[i]);
    if (v == 0) continue;
    jc_map_put(map, fs_str(order[i]), v);
  }
  return map;
}

int64_t jc_files_getOwner(int64_t p, int64_t opts) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_getOwner(p, opts);
  int64_t attrs = jc_files_readAttributes(p, 0, opts);
  return jc_attrs_owner(attrs);
}

int64_t jc_files_setOwner(int64_t p, int64_t owner) {
  (void)owner;
  if (p == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_setOwner(p, owner);
#ifndef _WIN32
  fs_throw_unsupported("setOwner not supported");
#else
  /* Runtime ownership changes need privileges; accepting the call keeps
     attribute-view workflows portable. */
#endif
  return p;
}

/* ------------------------------------------------------ attribute views */

static int64_t new_attr_view(int64_t p, int64_t opts, const char *cls) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  *(int64_t *)((char *)o + 8) = p;
  *(int32_t *)((char *)o + 16) = nofollow_opts(opts) ? 0 : 1;
  return (int64_t)(intptr_t)o;
}

int64_t jc_files_getFileAttributeView(int64_t p, int64_t typeClass, int64_t opts) {
  if (typeClass == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_getFileAttributeView(p, typeClass, opts);
  jc_class *k = (jc_class *)(intptr_t)typeClass;
  const char *n = k->name;
  if (strcmp(n, "java/nio/file/attribute/BasicFileAttributeView") == 0)
    return new_attr_view(p, opts, n);
  if (strcmp(n, "java/nio/file/attribute/PosixFileAttributeView") == 0) {
#ifndef _WIN32
    return new_attr_view(p, opts, n);
#else
    return 0;
#endif
  }
  if (strcmp(n, "java/nio/file/attribute/DosFileAttributeView") == 0) {
#if JC_HAVE_DOS_ATTRS
    return new_attr_view(p, opts, n);
#else
    return 0;
#endif
  }
  if (strcmp(n, "java/nio/file/attribute/FileOwnerAttributeView") == 0)
    return new_attr_view(p, opts, n);
  return 0;
}

static int64_t view_path(int64_t view) {
  if (view == 0) jc_throw_null();
  int64_t p = *(int64_t *)((char *)(intptr_t)view + 8);
  if (p == 0) jc_throw_null();
  return p;
}
static int view_follow(int64_t view) {
  return *(int32_t *)((char *)(intptr_t)view + 16) != 0;
}

int64_t jc_fs_view_name(int64_t view) {
  if (view == 0) jc_throw_null();
  jc_class *k = jc_class_of(view);
  const char *n = k ? k->name : "";
  if (strstr(n, "Posix")) return fs_str("posix");
  if (strstr(n, "Dos")) return fs_str("dos");
  if (strstr(n, "Owner")) return fs_str("owner");
  return fs_str("basic");
}

int64_t jc_fs_view_read(int64_t view) {
  int64_t p = view_path(view);
  if (jc_zipfs_path_is_zip(p)) {
    jc_class *vk = jc_class_of(view);
    const char *vn = vk ? vk->name : "";
    if (strstr(vn, "Posix") || strstr(vn, "Dos")) fs_throw_unsupported("attribute view not supported");
    return jc_zipfs_readAttributes(p, 0, 0);
  }
  char *path = path_cstr(p);
  jc_class *k = jc_class_of(view);
  const char *n = k ? k->name : "";
  const char *cls = "java/nio/file/attribute/BasicFileAttributes";
  if (strstr(n, "Posix")) cls = "java/nio/file/attribute/PosixFileAttributes";
  else if (strstr(n, "Dos")) {
#if JC_HAVE_DOS_ATTRS
    cls = "java/nio/file/attribute/DosFileAttributes";
#else
    fs_throw_unsupported("dos attributes not supported");
    return 0;
#endif
  }
  int64_t obj = attrs_for_path(path, view_follow(view), cls);
  if (obj == 0) {
    fs_throw_nofile(path);
    return 0;
  }
  return obj;
}

void jc_fs_view_setTimes(int64_t view, int64_t mtime, int64_t atime, int64_t ctime) {
  int64_t p = view_path(view);
  if (jc_zipfs_path_is_zip(p)) {
    (void)atime; (void)ctime;
    if (mtime != 0) jc_zipfs_setLastModifiedTime(p, mtime);
    return;
  }
  char *path = path_cstr(p);
  int has_m = mtime != 0, has_a = atime != 0;
  int64_t m = has_m ? filetime_ms(mtime) : 0;
  int64_t a = has_a ? filetime_ms(atime) : 0;
  (void)ctime;
  if (fs_set_times_cstr(path, has_a, a, has_m, m, view_follow(view)) != 0)
    fs_throw_io("setTimes failed");
}

void jc_fs_view_setPermissions(int64_t view, int64_t set) {
  int64_t p = view_path(view);
  if (jc_zipfs_path_is_zip(p)) fs_throw_unsupported("posix attributes not supported");
  jc_files_setPosixFilePermissions(p, set);
}

void jc_fs_view_setOwner(int64_t view, int64_t owner) {
  jc_files_setOwner(view_path(view), owner);
}

int64_t jc_fs_view_getOwner(int64_t view) {
  int64_t p = view_path(view);
  int64_t opts = view_follow(view) ? 0 : (int64_t)(intptr_t)jc_newarray(jc_class_for_name("[Ljava/nio/file/LinkOption;"), 1, 8);
  if (!view_follow(view)) {
    jc_array *a = FA(opts);
    *(int64_t *)a->data = jc_fs_enum(0);
  }
  return jc_files_getOwner(p, opts);
}

void jc_fs_view_setDos(int64_t view, int32_t value, int32_t which) {
#if !JC_HAVE_DOS_ATTRS
  (void)view; (void)value; (void)which;
  fs_throw_unsupported("dos attributes not supported");
#else
  int64_t p = view_path(view);
  char *path = path_cstr(p);
  int follow = view_follow(view);
  struct stat st;
  if (fs_path_stat(path, follow, &st) != 0) {
    fs_throw_nofile(path);
    return;
  }
  int bit = 1;
  if (which == 1) bit = 2;
  else if (which == 2) bit = 8;
  else if (which == 3) bit = 4;
  int flags = fs_read_dos_flags(path, follow);
  if (value) flags |= bit; else flags &= ~bit;
  if (fs_write_dos_flags(path, flags, follow) != 0)
    fs_throw_io("cannot set dos attributes");
#endif
}

int64_t jc_fs_enum_values(int32_t group) {
  int32_t first = 0, count = 0;
  const char *arr = "[Ljava/lang/Object;";
  switch (group) {
    case 0: first = 0; count = 1; arr = "[Ljava/nio/file/LinkOption;"; break;
    case 1: first = 1; count = 3; arr = "[Ljava/nio/file/StandardCopyOption;"; break;
    case 2: first = 4; count = 10; arr = "[Ljava/nio/file/StandardOpenOption;"; break;
    case 3: first = 14; count = 1; arr = "[Ljava/nio/file/FileVisitOption;"; break;
    case 4: first = 19; count = 9; arr = "[Ljava/nio/file/attribute/PosixFilePermission;"; break;
    case 5: first = 28; count = 3; arr = "[Ljava/nio/file/AccessMode;"; break;
    default: return 0;
  }
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name(arr), count, 8);
  for (int32_t i = 0; i < count; i++)
    *(int64_t *)(a->data + (size_t)i * 8) = jc_fs_enum(first + i);
  return (int64_t)(intptr_t)a;
}

int64_t jc_fs_enum_valueOf(int64_t str, int32_t group) {
  if (str == 0) jc_throw_null();
  int32_t first = 0, count = 0;
  switch (group) {
    case 0: first = 0; count = 1; break;
    case 1: first = 1; count = 3; break;
    case 2: first = 4; count = 10; break;
    case 3: first = 14; count = 1; break;
    case 4: first = 19; count = 9; break;
    case 5: first = 28; count = 3; break;
    default: return 0;
  }
  for (int32_t i = 0; i < count; i++) {
    int64_t e = jc_fs_enum(first + i);
    int64_t n = jc_enum_name(e);
    if (n != 0 && jc_str_equals(n, str)) return e;
  }
  fs_throw_illegal("no enum constant");
  return 0;
}

/* ----------------------------------------------------------- PathMatcher */

static int glob_match_rec(const char *pat, const char *text, int ci);

static int glob_char_eq(char a, char b, int ci) {
  if (ci) {
    a = (char)tolower((unsigned char)a);
    b = (char)tolower((unsigned char)b);
  }
  return a == b;
}

static int glob_match_class(const char *pat, const char **next_pat, char c, int ci) {
  const char *p = pat + 1; /* after '[' */
  int neg = 0;
  if (*p == '!') { neg = 1; p++; }
  int hit = 0;
  int first = 1;
  while (*p && (*p != ']' || first)) {
    first = 0;
    char lo;
    if (*p == '\\' && p[1]) { p++; lo = *p++; }
    else lo = *p++;
    if (*p == '-' && p[1] && p[1] != ']') {
      p++;
      char hi;
      if (*p == '\\' && p[1]) { p++; hi = *p++; }
      else hi = *p++;
      char cc = ci ? (char)tolower((unsigned char)c) : c;
      char l = ci ? (char)tolower((unsigned char)lo) : lo;
      char h = ci ? (char)tolower((unsigned char)hi) : hi;
      if (cc >= l && cc <= h) hit = 1;
    } else {
      if (glob_char_eq(lo, c, ci)) hit = 1;
    }
  }
  if (*p == ']') p++;
  *next_pat = p;
  if (c == '/') return 0;
  return neg ? !hit : hit;
}

static int glob_validate(const char *pat) {
  for (const char *p = pat; *p; p++) {
    if (*p == '\\') {
      if (!p[1]) return 0;
      p++;
      continue;
    }
    if (*p == '[') {
      p++;
      if (*p == '!') p++;
      if (*p == ']') p++;
      while (*p && *p != ']') {
        if (*p == '\\') {
          if (!p[1]) return 0;
          p += 2;
          continue;
        }
        p++;
      }
      if (!*p) return 0;
      continue;
    }
    if (*p == '{') {
      p++;
      int in_class = 0;
      while (*p && (*p != '}' || in_class)) {
        if (*p == '\\') {
          if (!p[1]) return 0;
          p += 2;
          continue;
        }
        if (in_class) {
          if (*p == ']') in_class = 0;
          p++;
          continue;
        }
        if (*p == '{') return 0;
        if (*p == '[') {
          in_class = 1;
          p++;
          if (*p == '!') p++;
          if (*p == ']') p++;
          continue;
        }
        p++;
      }
      if (!*p) return 0;
      continue;
    }
  }
  return 1;
}

static int glob_match_rec(const char *pat, const char *text, int ci) {
  while (*pat) {
    char c = *pat;
    if (c == '*') {
      int doublestar = pat[1] == '*';
      const char *rest = pat + (doublestar ? 2 : 1);
      for (const char *t = text;; t++) {
        if (glob_match_rec(rest, t, ci)) return 1;
        if (*t == 0) return 0;
        if (!doublestar && *t == '/') return 0;
      }
    }
    if (c == '{') {
      const char *p = pat + 1;
      const char *close = NULL;
      while (*p) {
        if (*p == '\\' && p[1]) { p += 2; continue; }
        if (*p == '[') {
          p++;
          if (*p == '!') p++;
          if (*p == ']') p++;
          while (*p && *p != ']') {
            if (*p == '\\' && p[1]) p += 2;
            else p++;
          }
          if (*p == ']') p++;
          continue;
        }
        if (*p == '{') return 0;
        if (*p == '}') { close = p; break; }
        p++;
      }
      if (!close) return 0;
      const char *seg = pat + 1;
      const char *q = seg;
      while (1) {
        if (q >= close) {
          sbuf b;
          sb_init(&b);
          sb_putn(&b, seg, (size_t)(q - seg));
          sb_puts(&b, close + 1);
          if (glob_match_rec(b.p, text, ci)) return 1;
          break;
        }
        if (*q == '\\' && q + 1 < close) { q += 2; continue; }
        if (*q == '[') {
          q++;
          if (q < close && *q == '!') q++;
          if (q < close && *q == ']') q++;
          while (q < close && *q != ']') {
            if (*q == '\\' && q + 1 < close) q += 2;
            else q++;
          }
          if (q < close && *q == ']') q++;
          continue;
        }
        if (*q == ',') {
          sbuf b;
          sb_init(&b);
          sb_putn(&b, seg, (size_t)(q - seg));
          sb_puts(&b, close + 1);
          if (glob_match_rec(b.p, text, ci)) return 1;
          seg = q + 1;
        }
        q++;
      }
      return 0;
    }
    if (c == '?') {
      if (*text == 0 || *text == '/') return 0;
      pat++;
      text++;
      continue;
    }
    if (c == '[') {
      if (*text == 0) return 0;
      const char *next = NULL;
      int ok = glob_match_class(pat, &next, *text, ci);
      if (!ok) return 0;
      pat = next;
      text++;
      continue;
    }
    if (c == '\\' && pat[1]) {
      pat++;
      c = *pat;
    }
    if (*text == 0 || !glob_char_eq(c, *text, ci)) return 0;
    pat++;
    text++;
  }
  return *text == 0;
}

int64_t jc_filesystem_getPathMatcher(int64_t fs, int64_t syntaxObj) {
  (void)fs;
  if (syntaxObj == 0) jc_throw_null();
  char *syntax = fs_to_utf8(syntaxObj);
  const char *pat = syntax;
  int is_glob = 0;
  if (strncmp(pat, "glob:", 5) == 0) {
    is_glob = 1;
    pat += 5;
    if (!glob_validate(pat))
      fs_throw("java/util/regex/PatternSyntaxException", "invalid glob pattern");
  } else if (strncmp(pat, "regex:", 6) == 0) {
    pat += 6;
  } else {
    fs_throw_illegal("unsupported path matcher syntax");
    return 0;
  }
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/nio/file/PathMatcher"));
  *(int64_t *)((char *)o + 8) = fs_str(pat);
  *(int32_t *)((char *)o + 16) = is_glob;
  *(int64_t *)((char *)o + 24) = jc_zipfs_fs_is_zip(fs) ? fs : 0;
  return (int64_t)(intptr_t)o;
}

int32_t jc_pathmatcher_matches(int64_t m, int64_t p) {
  if (m == 0 || p == 0) jc_throw_null();
  int64_t patObj = *(int64_t *)((char *)(intptr_t)m + 8);
  int is_glob = *(int32_t *)((char *)(intptr_t)m + 16);
  char *pattern = fs_to_utf8(patObj);
  char *target = path_cstr(p);
  int64_t mfs = *(int64_t *)((char *)(intptr_t)m + 24);
#ifdef _WIN32
  if (!jc_zipfs_fs_is_zip(mfs))
    for (char *q = target; *q; q++) if (*q == '\\') *q = '/';
#endif
  int ci = 0;
#ifdef _WIN32
  if (!jc_zipfs_fs_is_zip(mfs)) ci = 1;
#endif
  if (is_glob) return glob_match_rec(pattern, target, ci) ? 1 : 0;
  int32_t flags = ci ? 2 : 0;
  int64_t pat = jc_pattern_compile_flags(patObj, flags);
  int64_t matcher = jc_pattern_matcher(pat, fs_str(target));
  return jc_matcher_matches(matcher);
}

/* ----------------------------------------------------------- FileSystem */

int64_t jc_filesystem_default(void) {
  static int64_t cached;
  if (cached == 0) {
    jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/nio/file/FileSystem"));
    *(int64_t *)((char *)o + 8) = 0;
    *(int32_t *)((char *)o + 16) = 0;
    cached = (int64_t)(intptr_t)o;
  }
  return cached;
}

int32_t jc_fs_separator_char(void) { return (int32_t)(unsigned char)JC_SEP; }
int64_t jc_fs_separator(void) {
  char buf[2] = {JC_SEP, 0};
  return fs_str(buf);
}
int32_t jc_fs_path_separator_char(void) {
#ifdef _WIN32
  return ';';
#else
  return ':';
#endif
}
int64_t jc_fs_path_separator(void) {
#ifdef _WIN32
  return fs_str(";");
#else
  return fs_str(":");
#endif
}

int64_t jc_file_get_separator(int64_t f) {
  (void)f;
  return jc_fs_separator();
}
int32_t jc_file_get_separator_char(int64_t f) {
  (void)f;
  return jc_fs_separator_char();
}
int64_t jc_file_get_pathSeparator(int64_t f) {
  (void)f;
  return jc_fs_path_separator();
}
int32_t jc_file_get_pathSeparator_char(int64_t f) {
  (void)f;
  return jc_fs_path_separator_char();
}

int64_t jc_filesystem_provider(int64_t fs) {
  if (fs == 0) jc_throw_null();
  return jc_zipfs_provider_for_fs(fs);
}

int64_t jc_filesystem_getSeparator(int64_t fs) {
  if (jc_zipfs_fs_is_zip(fs)) return jc_zipfs_getSeparator(fs);
  (void)fs;
  return jc_fs_separator();
}

int64_t jc_filesystem_getPath(int64_t fs, int64_t first, int64_t more) {
  if (jc_zipfs_fs_is_zip(fs)) return jc_zipfs_getPath(fs, first, more);
  (void)fs;
  return jc_paths_get(first, more);
}

int32_t jc_filesystem_isOpen(int64_t fs) {
  if (jc_zipfs_fs_is_zip(fs)) return jc_zipfs_isOpen(fs);
  (void)fs;
  return 1;
}
int32_t jc_filesystem_isReadOnly(int64_t fs) {
  if (jc_zipfs_fs_is_zip(fs)) return jc_zipfs_isReadOnly(fs);
  (void)fs;
  return 0;
}
void jc_filesystem_close(int64_t fs) {
  if (jc_zipfs_fs_is_zip(fs)) { jc_zipfs_close(fs); return; }
  (void)fs;
}

int64_t jc_filesystem_getFileStores(int64_t fs) {
  if (jc_zipfs_fs_is_zip(fs)) return jc_zipfs_getFileStores(fs);
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  int64_t store = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/nio/file/FileStore"));
  *(int64_t *)((char *)(intptr_t)store + 8) = fs_str("jc");
  *(int64_t *)((char *)(intptr_t)store + 16) = fs_str("basic");
  jc_list_add(list, store);
  return list;
}

int64_t jc_filesystem_getUserPrincipalLookupService(int64_t fs) {
  if (jc_zipfs_fs_is_zip(fs)) return jc_zipfs_getUserPrincipalLookupService(fs);
  (void)fs;
  return 0;
}

int64_t jc_filesystem_supportedViews(int64_t fs) {
  if (jc_zipfs_fs_is_zip(fs)) return jc_zipfs_supportedViews(fs);
  (void)fs;
  int64_t set = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/LinkedHashSet"));
  jc_hashset_init(set);
  jc_set_add(set, fs_str("basic"));
#ifdef _WIN32
  jc_set_add(set, fs_str("dos"));
#else
  jc_set_add(set, fs_str("posix"));
  jc_set_add(set, fs_str("unix"));
#if defined(__linux__)
  jc_set_add(set, fs_str("dos"));
#endif
#endif
  jc_set_add(set, fs_str("owner"));
  return set;
}

int64_t jc_filesystem_getRootDirectories(int64_t fs) {
  if (jc_zipfs_fs_is_zip(fs)) return jc_zipfs_getRootDirectories(fs);
  (void)fs;
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
#ifdef _WIN32
  jc_list_add(list, new_path_raw("C:\\"));
#else
  jc_list_add(list, new_path_raw("/"));
#endif
  return list;
}

/* ----------------------------------------------------------- WatchService */

typedef struct watch_entry {
  char *name;
  int32_t isdir;
  int64_t size;
  int64_t mtime_ns;
} watch_entry;

typedef struct watch_event {
  int32_t kind; /* 0 overflow, 1 create, 2 delete, 3 modify */
  int64_t name;
} watch_event;

typedef struct watch_dir {
  struct watch_service *service;
  int64_t path_obj;
  char *path;
  int32_t mask;
  int64_t key_obj;
  int32_t valid;
  int32_t ready;
  watch_entry *entries;
  int32_t count;
  watch_event *events;
  int32_t ecount, ecap;
  struct watch_dir *next;
} watch_dir;

typedef struct watch_service {
  int32_t closed;
  watch_dir *dirs;
} watch_service;

static int64_t stat_mtime_ns(const struct stat *st) {
#ifdef _WIN32
  return (int64_t)st->st_mtime * 1000000000LL;
#elif defined(__APPLE__)
  return (int64_t)st->st_mtimespec.tv_sec * 1000000000LL + st->st_mtimespec.tv_nsec;
#else
  return (int64_t)st->st_mtim.tv_sec * 1000000000LL + st->st_mtim.tv_nsec;
#endif
}

static void watch_snapshot(const char *path, watch_entry **out, int32_t *count) {
  *out = NULL;
  *count = 0;
  DIR *d = opendir(path);
  if (d == NULL) return;
  int32_t cap = 8, n = 0;
  watch_entry *items = (watch_entry *)GC_MALLOC((size_t)cap * sizeof(watch_entry));
  struct dirent *e;
  while ((e = readdir(d)) != NULL) {
    if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
    size_t plen = strlen(path) + strlen(e->d_name) + 2;
    char *full = (char *)GC_MALLOC(plen);
    snprintf(full, plen, "%s%c%s", path, JC_SEP, e->d_name);
    struct stat st;
    if (fs_path_stat(full, 1, &st) != 0) {
      if (fs_path_stat(full, 0, &st) != 0) continue;
    }
    if (n == cap) {
      cap *= 2;
      watch_entry *ni = (watch_entry *)GC_MALLOC((size_t)cap * sizeof(watch_entry));
      memcpy(ni, items, (size_t)n * sizeof(watch_entry));
      items = ni;
    }
    items[n].name = fs_strdup(e->d_name);
    items[n].isdir = S_ISDIR(st.st_mode) ? 1 : 0;
    items[n].size = (int64_t)st.st_size;
    items[n].mtime_ns = stat_mtime_ns(&st);
    n++;
  }
  closedir(d);
  if (n > 1) {
    for (int32_t i = 1; i < n; i++) {
      watch_entry key = items[i];
      int32_t j = i - 1;
      while (j >= 0 && strcmp(items[j].name, key.name) > 0) {
        items[j + 1] = items[j];
        j--;
      }
      items[j + 1] = key;
    }
  }
  *out = items;
  *count = n;
}

static watch_entry *snapshot_find(watch_entry *items, int32_t n, const char *name) {
  for (int32_t i = 0; i < n; i++)
    if (strcmp(items[i].name, name) == 0) return &items[i];
  return NULL;
}

static void watch_add_event(watch_dir *wd, int32_t kind, const char *name) {
  if (kind == 0 || !(wd->mask & (1 << kind))) return;
  if (wd->ecount == wd->ecap) {
    int32_t ncap = wd->ecap ? wd->ecap * 2 : 4;
    watch_event *ne = (watch_event *)GC_MALLOC((size_t)ncap * sizeof(watch_event));
    if (wd->ecount) memcpy(ne, wd->events, (size_t)wd->ecount * sizeof(watch_event));
    wd->events = ne;
    wd->ecap = ncap;
  }
  wd->events[wd->ecount].kind = kind;
  wd->events[wd->ecount].name = fs_str(name);
  wd->ecount++;
  wd->ready = 1;
}

static void watch_scan(watch_dir *wd) {
  watch_entry *nitems = NULL;
  int32_t ncount = 0;
  watch_snapshot(wd->path, &nitems, &ncount);
  for (int32_t i = 0; i < wd->count; i++) {
    if (snapshot_find(nitems, ncount, wd->entries[i].name) == NULL)
      watch_add_event(wd, 2, wd->entries[i].name);
  }
  for (int32_t i = 0; i < ncount; i++) {
    watch_entry *old = snapshot_find(wd->entries, wd->count, nitems[i].name);
    if (old == NULL) {
      watch_add_event(wd, 1, nitems[i].name);
    } else if (old->size != nitems[i].size || old->mtime_ns != nitems[i].mtime_ns ||
               old->isdir != nitems[i].isdir) {
      watch_add_event(wd, 3, nitems[i].name);
    }
  }
  wd->entries = nitems;
  wd->count = ncount;
}

static watch_service *watch_service_of(int64_t ws) {
  if (ws == 0) jc_throw_null();
  watch_service *s = *(watch_service **)((char *)(intptr_t)ws + 8);
  if (s == NULL) jc_throw_null();
  return s;
}

static watch_dir *watch_dir_of_key(int64_t key) {
  if (key == 0) jc_throw_null();
  return *(watch_dir **)((char *)(intptr_t)key + 8);
}

int64_t jc_filesystem_newWatchService(int64_t fs) {
  if (jc_zipfs_fs_is_zip(fs)) return jc_zipfs_newWatchService(fs);
  (void)fs;
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/nio/file/WatchService"));
  watch_service *s = (watch_service *)GC_MALLOC(sizeof(watch_service));
  s->closed = 0;
  s->dirs = NULL;
  *(watch_service **)((char *)o + 8) = s;
  return (int64_t)(intptr_t)o;
}

int64_t jc_path_register(int64_t p, int64_t ws, int64_t kinds, int64_t mods) {
  if (p != 0 && jc_zipfs_path_is_zip(p)) return jc_zipfs_path_register(p, ws, kinds, mods);
  (void)mods;
  if (p == 0 || ws == 0 || kinds == 0) jc_throw_null();
  watch_service *s = watch_service_of(ws);
  if (s->closed) {
    fs_throw("java/nio/file/ClosedWatchServiceException", "watch service closed");
    return 0;
  }
  char *path = path_cstr(p);
  struct stat st;
  if (fs_path_stat(path, 1, &st) != 0) {
    fs_throw_nofile(path);
    return 0;
  }
  if (!S_ISDIR(st.st_mode)) {
    fs_throw_notdir(path);
    return 0;
  }
  watch_dir *wd = (watch_dir *)GC_MALLOC(sizeof(watch_dir));
  wd->service = s;
  wd->path_obj = p;
  wd->path = fs_strdup(path);
  wd->valid = 1;
  wd->ready = 0;
  wd->mask = 0;
  jc_array *ka = FA(kinds);
  for (int32_t i = 0; i < ka->length; i++) {
    int64_t k = *(int64_t *)(ka->data + (size_t)i * 8);
    if (k == 0) continue;
    int32_t ord = jc_fs_opt_ordinal(k);
    if (ord >= 1 && ord <= 3) wd->mask |= (1 << ord);
    else if (ord == 0) wd->mask |= (1 << 0);
  }
  watch_snapshot(wd->path, &wd->entries, &wd->count);
  jc_object *key = (jc_object *)jc_alloc(jc_class_for_name("java/nio/file/WatchKey"));
  *(watch_dir **)((char *)key + 8) = wd;
  wd->key_obj = (int64_t)(intptr_t)key;
  wd->next = s->dirs;
  s->dirs = wd;
  return wd->key_obj;
}

int64_t jc_watchservice_poll_now(watch_service *s) {
  if (s->closed) {
    fs_throw("java/nio/file/ClosedWatchServiceException", "watch service closed");
    return 0;
  }
  for (watch_dir *wd = s->dirs; wd != NULL; wd = wd->next) {
    if (wd->valid && wd->ready) {
      wd->ready = 0;
      return wd->key_obj;
    }
  }
  for (watch_dir *wd = s->dirs; wd != NULL; wd = wd->next) {
    if (!wd->valid) continue;
    watch_scan(wd);
    if (wd->ready) {
      wd->ready = 0;
      return wd->key_obj;
    }
  }
  return 0;
}

int64_t jc_watchservice_poll(int64_t wsObj) {
  watch_service *s = watch_service_of(wsObj);
  return jc_watchservice_poll_now(s);
}

int64_t jc_watchservice_poll_timeout(int64_t wsObj, int64_t timeout, int64_t unit) {
  watch_service *s = watch_service_of(wsObj);
  if (s->closed) {
    fs_throw("java/nio/file/ClosedWatchServiceException", "watch service closed");
    return 0;
  }
  if (timeout < 0) {
    fs_throw_illegal("negative timeout");
    return 0;
  }
  int64_t ms = unit == 0 ? timeout : jc_timeunit_toMillis(unit, timeout);
  if (ms < 0) ms = 0;
  int64_t start = jc_system_nanoTime() / 1000000;
  for (;;) {
    int64_t key = jc_watchservice_poll_now(s);
    if (key != 0) return key;
    int64_t now = jc_system_nanoTime() / 1000000;
    int64_t elapsed = now - start;
    if (elapsed >= ms) return 0;
    int64_t remain = ms - elapsed;
    jc_thread_sleep(remain < 10 ? remain : 10);
  }
}

int64_t jc_watchservice_take(int64_t wsObj) {
  watch_service *s = watch_service_of(wsObj);
  for (;;) {
    if (s->closed) {
      fs_throw("java/nio/file/ClosedWatchServiceException", "watch service closed");
      return 0;
    }
    int64_t key = jc_watchservice_poll_now(s);
    if (key != 0) return key;
    jc_thread_sleep(5);
  }
}

void jc_watchservice_close(int64_t wsObj) {
  watch_service *s = watch_service_of(wsObj);
  if (s->closed) return;
  s->closed = 1;
  for (watch_dir *wd = s->dirs; wd != NULL; wd = wd->next) wd->valid = 0;
}

int32_t jc_watchkey_isValid(int64_t key) {
  watch_dir *wd = watch_dir_of_key(key);
  return wd->valid;
}

int64_t jc_watchkey_pollEvents(int64_t key) {
  watch_dir *wd = watch_dir_of_key(key);
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  int32_t n = wd->ecount;
  wd->ecount = 0;
  for (int32_t i = 0; i < n; i++) {
    jc_object *ev = (jc_object *)jc_alloc(jc_class_for_name("java/nio/file/WatchEvent"));
    int32_t kind = wd->events[i].kind;
    *(int64_t *)((char *)ev + 8) = jc_fs_enum(15 + kind);
    *(int32_t *)((char *)ev + 16) = 1;
    *(int64_t *)((char *)ev + 24) = kind == 0 ? 0 : new_path_raw(fs_to_utf8(wd->events[i].name));
    jc_list_add(list, (int64_t)(intptr_t)ev);
  }
  return list;
}

int32_t jc_watchkey_reset(int64_t key) {
  watch_dir *wd = watch_dir_of_key(key);
  if (!wd->valid) return 0;
  wd->ready = wd->ecount > 0 ? 1 : 0;
  return 1;
}

void jc_watchkey_cancel(int64_t key) {
  watch_dir *wd = watch_dir_of_key(key);
  wd->valid = 0;
  wd->ready = 0;
}

int64_t jc_watchkey_watchable(int64_t key) {
  watch_dir *wd = watch_dir_of_key(key);
  return wd->path_obj;
}

int64_t jc_watchevent_kind(int64_t ev) {
  if (ev == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)ev + 8);
}
int32_t jc_watchevent_count(int64_t ev) {
  if (ev == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)ev + 16);
}
int64_t jc_watchevent_context(int64_t ev) {
  if (ev == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)ev + 24);
}

/* ------------------------------------------------------- walks and streams */

static int64_t new_path_list(void) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init((int64_t)(intptr_t)o);
  return (int64_t)(intptr_t)o;
}

static int follow_opts_array(int64_t opts) {
  if (opts == 0) return 0;
  jc_array *a = FA(opts);
  for (int32_t i = 0; i < a->length; i++) {
    int64_t v = *(int64_t *)(a->data + (size_t)i * 8);
    if (v == 0) continue;
    jc_class *k = jc_class_of(v);
    if (k != NULL && strcmp(k->name, "java/nio/file/FileVisitOption") == 0 &&
        jc_fs_opt_ordinal(v) == 0)
      return 1;
  }
  return 0;
}

static int set_has_follow_links(int64_t set) {
  if (set == 0) return 0;
  int64_t it = jc_set_iterator(set);
  while (jc_iter_hasNext(it)) {
    int64_t v = jc_iter_next(it);
    if (v == 0) continue;
    jc_class *k = jc_class_of(v);
    if (k != NULL && strcmp(k->name, "java/nio/file/FileVisitOption") == 0 &&
        jc_fs_opt_ordinal(v) == 0)
      return 1;
  }
  return 0;
}

static int64_t child_path(int64_t parent, const char *name) {
  int64_t nameObj = fs_str(name);
  return jc_path_resolve_str(parent, nameObj);
}

static void walk_collect(int64_t out, int64_t path, int follow, int depth, int maxDepth) {
  if (depth > maxDepth) return;
  jc_list_add(out, path);
  char *cpath = path_cstr(path);
  struct stat st;
  if (fs_path_stat(cpath, follow, &st) != 0) return;
  if (!S_ISDIR(st.st_mode)) return;
  DIR *d = opendir(cpath);
  if (d == NULL) return;
  struct dirent *e;
  while ((e = readdir(d)) != NULL) {
    if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
    int64_t child = child_path(path, e->d_name);
    walk_collect(out, child, follow, depth + 1, maxDepth);
  }
  closedir(d);
}

int64_t jc_files_list_paths(int64_t path) {
  if (path == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(path)) return jc_zipfs_list_paths(path);
  char *cpath = path_cstr(path);
  struct stat st;
  if (fs_path_stat(cpath, 1, &st) != 0) {
    fs_throw_nofile(cpath);
    return 0;
  }
  if (!S_ISDIR(st.st_mode)) {
    fs_throw_notdir(cpath);
    return 0;
  }
  int64_t list = new_path_list();
  DIR *d = opendir(cpath);
  if (d != NULL) {
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
      if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
      jc_list_add(list, child_path(path, e->d_name));
    }
    closedir(d);
  }
  return list;
}

int64_t jc_files_list(int64_t path) {
  if (path == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(path)) return jc_zipfs_list(path);
  return jc_stream_new(jc_files_list_paths(path), 0);
}

int64_t jc_files_newDirectoryStream(int64_t p) {
  return jc_new_directory_stream(jc_files_list_paths(p));
}

int64_t jc_files_newDirectoryStream_glob(int64_t p, int64_t glob) {
  if (glob == 0) jc_throw_null();
  int64_t list = jc_files_list_paths(p);
  char *pattern = fs_to_utf8(glob);
  int64_t filtered = new_path_list();
  int32_t n = jc_list_size(list);
  int64_t fs = jc_path_getFileSystem(p);
  size_t plen = strlen(pattern);
  char *gp = (char *)GC_MALLOC(plen + 6);
  snprintf(gp, plen + 6, "glob:%s", pattern);
  int64_t m = jc_filesystem_getPathMatcher(fs, fs_str(gp));
  for (int32_t i = 0; i < n; i++) {
    int64_t item = jc_list_get(list, i);
    if (jc_pathmatcher_matches(m, item)) jc_list_add(filtered, item);
  }
  return jc_new_directory_stream(filtered);
}

int64_t jc_files_newDirectoryStream_filter(int64_t p, int64_t filter) {
  if (filter == 0) jc_throw_null();
  int64_t list = jc_files_list_paths(p);
  int64_t filtered = new_path_list();
  jc_class *iface = jc_class_for_name("java/nio/file/DirectoryStream$Filter");
  void *accept = jc_itab_lookup_opt(jc_class_of(filter), iface, "accept",
                                    "(Ljava/lang/Object;)Z");
  if (accept == NULL) fs_throw_unsupported("DirectoryStream filter is not implemented");
  int32_t n = jc_list_size(list);
  for (int32_t i = 0; i < n; i++) {
    int64_t item = jc_list_get(list, i);
    if (((int32_t (*)(int64_t, int64_t))accept)(filter, item)) jc_list_add(filtered, item);
  }
  return jc_new_directory_stream(filtered);
}

int64_t jc_files_walk(int64_t path, int64_t opts) {
  if (path == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(path)) return jc_zipfs_walk(path, opts);
  int64_t list = new_path_list();
  int follow = follow_opts_array(opts);
  walk_collect(list, path, follow, 0, INT_MAX);
  return jc_stream_new(list, 0);
}

int64_t jc_files_walk_depth(int64_t path, int32_t maxDepth, int64_t opts) {
  if (path == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(path)) return jc_zipfs_walk_depth(path, maxDepth, opts);
  if (maxDepth < 0) {
    fs_throw_illegal("maxDepth is negative");
    return 0;
  }
  int64_t list = new_path_list();
  int follow = follow_opts_array(opts);
  walk_collect(list, path, follow, 0, maxDepth);
  return jc_stream_new(list, 0);
}

static int64_t attrs_for_path_or_zero(int64_t path, int follow) {
  char *cpath = path_cstr(path);
  struct stat st;
  if (fs_path_stat(cpath, follow, &st) != 0) return 0;
  return attrs_for_path(cpath, follow, NULL);
}

static int32_t find_match(int64_t pred, int64_t p, int64_t attrs) {
  jc_class *iface = jc_class_for_name("java/util/function/BiPredicate");
  void *test = jc_itab_lookup_opt(jc_class_of(pred), iface, "test",
                                  "(Ljava/lang/Object;Ljava/lang/Object;)Z");
  if (test == NULL) return 0;
  return ((int32_t (*)(int64_t, int64_t, int64_t))test)(pred, p, attrs) != 0;
}

static void find_collect(int64_t out, int64_t path, int depth, int maxDepth,
                         int follow, int64_t pred) {
  if (depth > maxDepth) return;
  int64_t attrs = attrs_for_path_or_zero(path, follow);
  if (attrs != 0 && find_match(pred, path, attrs)) jc_list_add(out, path);
  if (attrs == 0) return;
  if (!jc_attrs_isDirectory(attrs)) return;
  char *cpath = path_cstr(path);
  DIR *d = opendir(cpath);
  if (d == NULL) return;
  struct dirent *e;
  while ((e = readdir(d)) != NULL) {
    if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
    int64_t child = child_path(path, e->d_name);
    find_collect(out, child, depth + 1, maxDepth, follow, pred);
  }
  closedir(d);
}

int64_t jc_files_find(int64_t path, int32_t maxDepth, int64_t pred) {
  if (path != 0 && jc_zipfs_path_is_zip(path)) return jc_zipfs_find(path, maxDepth, pred);
  return jc_files_find_opts(path, maxDepth, pred, 0);
}

int64_t jc_files_find_opts(int64_t path, int32_t maxDepth, int64_t pred, int64_t opts) {
  if (path == 0 || pred == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(path)) return jc_zipfs_find_opts(path, maxDepth, pred, opts);
  if (maxDepth < 0) {
    fs_throw_illegal("maxDepth is negative");
    return 0;
  }
  int64_t list = new_path_list();
  find_collect(list, path, 0, maxDepth, follow_opts_array(opts), pred);
  return jc_stream_new(list, 0);
}

int64_t jc_files_readAllLines_cs(int64_t p, int64_t cs) {
  int64_t bytes = jc_files_readAllBytes(p);
  jc_array *a = FA(bytes);
  int64_t text = jc_charset_decode_bytes_obj((const uint8_t *)a->data, a->length, cs);
  jc_string *str = (jc_string *)(intptr_t)text;
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  int32_t start = 0;
  for (int32_t i = 0; i <= str->length; i++) {
    if (i == str->length || str->chars[i] == '\n') {
      int32_t end = i;
      if (end > start && str->chars[end - 1] == '\r') end--;
      if (i == str->length && end == start) break;
      jc_string *out = (jc_string *)jc_alloc(jc_class_for_name("java/lang/String"));
      int32_t len = end - start;
      out->length = len;
      out->hash = 0;
      out->chars = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(len > 0 ? len : 1));
      if (len > 0) memcpy(out->chars, str->chars + start, sizeof(uint16_t) * (size_t)len);
      jc_list_add(list, (int64_t)(intptr_t)out);
      start = i + 1;
    }
  }
  return list;
}

int64_t jc_files_readAllLines(int64_t p) {
  return jc_files_readAllLines_cs(p, 0);
}

int64_t jc_files_lines(int64_t p) { return jc_stream_new(jc_files_readAllLines(p), 0); }
int64_t jc_files_lines_cs(int64_t p, int64_t cs) {
  return jc_stream_new(jc_files_readAllLines_cs(p, cs), 0);
}

int64_t jc_files_newBufferedReader_cs(int64_t p, int64_t cs) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_newBufferedReader_cs(p, cs);
  int64_t r = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/io/BufferedReader"));
  jc_reader_open_file_cs(r, path_str_obj(p), cs);
  return r;
}

int64_t jc_files_newBufferedReader(int64_t p) {
  return jc_files_newBufferedReader_cs(p, 0);
}

static int open_opts_has(int64_t opts, int32_t ord) { return opts_has(opts, ord); }

int64_t jc_files_newBufferedWriter_cs(int64_t p, int64_t cs, int64_t opts) {
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_newBufferedWriter_cs(p, cs, opts);
  int append = open_opts_has(opts, 2);
  int64_t w = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/io/BufferedWriter"));
  jc_writer_file_init_cs(w, path_str_obj(p), cs, append);
  return w;
}

int64_t jc_files_newBufferedWriter(int64_t p, int64_t opts) {
  return jc_files_newBufferedWriter_cs(p, 0, opts);
}

int64_t jc_files_newInputStream(int64_t p, int64_t opts) {
  if (p == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_newInputStream(p, opts);
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/io/FileInputStream"));
  jc_is_init_file(o, path_str_obj(p));
  return o;
}

int64_t jc_files_newOutputStream(int64_t p, int64_t opts) {
  if (p == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(p)) return jc_zipfs_newOutputStream(p, opts);
  char *path = path_cstr(p);
  int append = open_opts_has(opts, 2);
  int create_new = open_opts_has(opts, 5);
  if (create_new && fs_exists_cstr(path, 0)) {
    fs_throw_exists(path);
    return 0;
  }
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/io/FileOutputStream"));
  jc_os_init_file(o, path_str_obj(p), append);
  return o;
}

/* ------------------------------------------------------- walkFileTree */

static int64_t g_fvr[4];

int64_t jc_fvr(int32_t kind) {
  if (kind < 0 || kind > 3) kind = 0;
  if (g_fvr[kind] == 0) {
    jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/nio/file/FileVisitResult"));
    *(int32_t *)((char *)o + 8) = kind;
    g_fvr[kind] = (int64_t)(intptr_t)o;
  }
  return g_fvr[kind];
}

int32_t jc_fvr_ordinal(int64_t o) {
  if (o == 0) return -1;
  return *(int32_t *)((char *)(intptr_t)o + 8);
}

static int32_t call_visitor(int64_t visitor, const char *name, int64_t p1, int64_t p2) {
  jc_class *iface = jc_class_for_name("java/nio/file/FileVisitor");
  void *fn = jc_itab_lookup_opt(jc_class_of(visitor), iface, name,
                                "(Ljava/nio/file/Path;Ljava/nio/file/attribute/BasicFileAttributes;)Ljava/nio/file/FileVisitResult;");
  if (fn == NULL) {
    const char *d2 = "(Ljava/nio/file/Path;Ljava/io/IOException;)Ljava/nio/file/FileVisitResult;";
    fn = jc_itab_lookup_opt(jc_class_of(visitor), iface, name, d2);
  }
  if (fn == NULL) return -1;
  int64_t r = ((int64_t (*)(int64_t, int64_t, int64_t))fn)(visitor, p1, p2);
  return jc_fvr_ordinal(r);
}

static int32_t walk_result(int32_t r) {
  if (r == 1) return 1;
  if (r == 3) return 3;
  return 0;
}

static int32_t walk_path(int64_t path, int64_t visitor, int follow, int depth, int maxDepth) {
  if (depth > maxDepth) return 0;
  char *cpath = path_cstr(path);
  struct stat st;
  int stat_follow = follow;
  if (fs_path_stat(cpath, stat_follow, &st) != 0) {
    return walk_result(call_visitor(visitor, "visitFileFailed", path, 0));
  }
  int is_link = S_ISLNK(st.st_mode) ? 1 : 0;
  int is_dir = S_ISDIR(st.st_mode) && !is_link;
  int64_t attrs = attrs_for_path(cpath, follow, NULL);
  if (is_dir) {
    int32_t r = call_visitor(visitor, "preVisitDirectory", path, attrs);
    if (r == 1) return 1;
    if (r == 3) return 3;
    if (r != 2) {
      DIR *d = opendir(cpath);
      if (d != NULL) {
        struct dirent *e;
        while ((e = readdir(d)) != NULL) {
          if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
          int64_t child = child_path(path, e->d_name);
          int32_t cr = walk_path(child, visitor, follow, depth + 1, maxDepth);
          if (cr == 1) {
            closedir(d);
            return 1;
          }
          if (cr == 3) break;
        }
        closedir(d);
      }
    }
    r = call_visitor(visitor, "postVisitDirectory", path, 0);
    return walk_result(r);
  }
  return walk_result(call_visitor(visitor, "visitFile", path, attrs));
}

int64_t jc_files_walkFileTree(int64_t path, int64_t visitor) {
  if (path == 0 || visitor == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(path)) return jc_zipfs_walkFileTree(path, visitor);
  walk_path(path, visitor, 0, 0, INT_MAX);
  return path;
}

int64_t jc_files_walkFileTree_opts(int64_t path, int64_t optsSet, int32_t maxDepth, int64_t visitor) {
  if (path == 0 || visitor == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(path)) return jc_zipfs_walkFileTree_opts(path, optsSet, maxDepth, visitor);
  if (maxDepth < 0) {
    fs_throw_illegal("maxDepth is negative");
    return path;
  }
  walk_path(path, visitor, set_has_follow_links(optsSet), 0, maxDepth);
  return path;
}

void jc_fs_view_setGroup(int64_t view, int64_t group) {
  (void)view; (void)group;
}
