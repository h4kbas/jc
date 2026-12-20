/* FileSystemProvider API, default/jar providers and the in-memory ZipFS. */
#include "jc.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef _WIN32
#include <direct.h>
#endif

#ifndef S_ISDIR
#define S_ISDIR(m) (((m) & S_IFMT) == S_IFDIR)
#endif
#ifndef S_ISREG
#define S_ISREG(m) (((m) & S_IFMT) == S_IFREG)
#endif

typedef struct {
  char *p;
  size_t len, cap;
} zbuf;

static void zb_init(zbuf *b) {
  b->cap = 128;
  b->p = (char *)GC_MALLOC(b->cap);
  b->p[0] = 0;
  b->len = 0;
}
static void zb_reserve(zbuf *b, size_t extra) {
  if (b->len + extra + 1 <= b->cap) return;
  size_t cap = b->cap * 2;
  while (cap < b->len + extra + 1) cap *= 2;
  char *np = (char *)GC_MALLOC(cap);
  if (b->len) memcpy(np, b->p, b->len);
  np[b->len] = 0;
  b->p = np;
  b->cap = cap;
}
static void zb_putn(zbuf *b, const char *s, size_t n) {
  zb_reserve(b, n);
  memcpy(b->p + b->len, s, n);
  b->len += n;
  b->p[b->len] = 0;
}
static void zb_puts(zbuf *b, const char *s) { zb_putn(b, s, strlen(s)); }
static void zb_putc(zbuf *b, char c) { zb_putn(b, &c, 1); }

static char *z_utf8(int64_t v) {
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
    if (c < 0x80) out[n++] = (char)c;
    else if (c < 0x800) {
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

static int64_t z_str(const char *s) {
  return jc_string_from_utf8(s ? s : "", (int32_t)(s ? strlen(s) : 0));
}

static void z_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/io/IOException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg ? msg : cls);
}
static void z_io(const char *msg) { z_throw("java/io/IOException", msg); }
static void z_nofile(const char *path) { z_throw("java/nio/file/NoSuchFileException", path); }
static void z_exists(const char *path) { z_throw("java/nio/file/FileAlreadyExistsException", path); }
static void z_notdir(const char *path) { z_throw("java/nio/file/NotDirectoryException", path); }
static void z_dnotempty(const char *path) { z_throw("java/nio/file/DirectoryNotEmptyException", path); }
static void z_closed(void) { z_throw("java/nio/file/ClosedFileSystemException", "FileSystem is closed"); }
static void z_mismatch(void) { z_throw("java/nio/file/ProviderMismatchException", "Provider mismatch"); }
static void z_unsupported(const char *msg) { z_throw("java/lang/UnsupportedOperationException", msg); }
static void z_illegal(const char *msg) { z_throw("java/lang/IllegalArgumentException", msg); }
static void z_fsnotfound(const char *msg) { z_throw("java/nio/file/FileSystemNotFoundException", msg); }
static void z_providernotfound(const char *msg) { z_throw("java/nio/file/ProviderNotFoundException", msg); }
static void z_alreadyexists(const char *msg) { z_throw("java/nio/file/FileSystemAlreadyExistsException", msg); }
static void z_security(const char *msg) { z_throw("java/nio/file/AccessDeniedException", msg); }

static int64_t z_now_ms(void) { return jc_system_currentTimeMillis(); }

/* ----------------------------------------------------------- path helpers */

typedef struct {
  char **parts;
  int32_t n;
  int32_t abs;
  int32_t empty;
} zparts;

static void zparts_free(zparts *p) { (void)p; }

static void z_parse(const char *raw, zparts *out) {
  memset(out, 0, sizeof *out);
  if (raw == NULL) raw = "";
  size_t len = strlen(raw);
  if (len == 0) {
    out->empty = 1;
    return;
  }
  const char *p = raw;
  if (*p == '/') {
    out->abs = 1;
    while (*p == '/') p++;
  }
  int32_t cap = 8;
  char **arr = (char **)GC_MALLOC(sizeof(char *) * (size_t)cap);
  int32_t n = 0;
  while (*p) {
    const char *q = p;
    while (*q && *q != '/') q++;
    if (q > p) {
      if (n == cap) {
        cap *= 2;
        char **grown = (char **)GC_MALLOC(sizeof(char *) * (size_t)cap);
        memcpy(grown, arr, sizeof(char *) * (size_t)n);
        arr = grown;
      }
      size_t pl = (size_t)(q - p);
      char *part = (char *)GC_MALLOC(pl + 1);
      memcpy(part, p, pl);
      part[pl] = 0;
      arr[n++] = part;
    }
    if (*q == 0) break;
    p = q + 1;
    while (*p == '/') p++;
  }
  out->parts = arr;
  out->n = n;
}

static char *z_join(const char *prefix, char **parts, int32_t n) {
  zbuf b;
  zb_init(&b);
  if (prefix) zb_puts(&b, prefix);
  for (int32_t i = 0; i < n; i++) {
    if (b.len > 0 && b.p[b.len - 1] != '/') zb_putc(&b, '/');
    zb_puts(&b, parts[i]);
  }
  return b.p;
}

static char *z_norm_input(const char *in) {
  if (in == NULL) in = "";
  if (in[0] == 0) return (char *)"";
  zbuf b;
  zb_init(&b);
  size_t i = 0;
  size_t n = strlen(in);
  if (in[0] == '/') {
    zb_putc(&b, '/');
    while (i < n && in[i] == '/') i++;
  }
  int last = 0;
  for (; i < n; i++) {
    char c = in[i];
    if (c == '/') {
      if (last) continue;
      zb_putc(&b, '/');
      last = 1;
    } else {
      zb_putc(&b, c);
      last = 0;
    }
  }
  if (b.len > 1 && b.p[b.len - 1] == '/') b.p[--b.len] = 0;
  return b.p;
}

static char *z_normalize_abs_key(const char *key) {
  zparts pp;
  z_parse(key, &pp);
  char **stack = (char **)GC_MALLOC(sizeof(char *) * (size_t)(pp.n + 1));
  int32_t n = 0;
  for (int32_t i = 0; i < pp.n; i++) {
    char *part = pp.parts[i];
    if (strcmp(part, ".") == 0) continue;
    if (strcmp(part, "..") == 0) {
      if (n > 0) n--;
    } else {
      stack[n++] = part;
    }
  }
  zparts_free(&pp);
  if (!pp.abs && n == 0) return (char *)"/";
  char *j = z_join("/", stack, n);
  if (j[0] == 0) return (char *)"/";
  return j;
}

static char *z_path_key(int64_t p) {
  int64_t s = *(int64_t *)((char *)(intptr_t)p + 8);
  char *raw = z_utf8(s);
  if (raw == NULL) raw = (char *)"";
  if (raw[0] == '/') return z_normalize_abs_key(raw);
  zbuf b;
  zb_init(&b);
  zb_putc(&b, '/');
  zb_puts(&b, raw);
  return z_normalize_abs_key(b.p);
}

static char *z_path_raw(int64_t p) {
  if (p == 0) jc_throw_null();
  int64_t s = *(int64_t *)((char *)(intptr_t)p + 8);
  if (s == 0) jc_throw_null();
  return z_utf8(s);
}

int32_t jc_zipfs_path_is_zip(int64_t p) {
  if (p == 0) return 0;
  return *(int64_t *)((char *)(intptr_t)p + 16) != 0;
}

static int64_t z_path_fs(int64_t p) {
  if (p == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)p + 16);
}

static int64_t z_new_path_cstr(int64_t fs, const char *raw) {
  jc_class *k = jc_class_for_name("jdk/nio/zipfs/ZipPath");
  if (k == NULL) k = jc_class_for_name("java/nio/file/Path");
  jc_object *o = (jc_object *)jc_alloc(k);
  char *norm = z_norm_input(raw);
  *(int64_t *)((char *)o + 8) = z_str(norm);
  *(int64_t *)((char *)o + 16) = fs;
  return (int64_t)(intptr_t)o;
}

/* ------------------------------------------------------------ zipfs state */

typedef struct znode {
  char *path; /* absolute normalized key, "/" for root */
  int32_t is_dir;
  uint8_t *data;
  int32_t len;
  int64_t mtime;
} znode;

typedef struct zfs {
  char *archive;
  int32_t open;
  int32_t readonly;
  znode *nodes;
  int32_t count;
  int32_t cap;
  int64_t fs_obj;
  struct zfs *next;
} zfs;

static zfs *g_open_fs;

int32_t jc_zipfs_fs_is_zip(int64_t fs) {
  if (fs == 0) return 0;
  return *(int32_t *)((char *)(intptr_t)fs + 16) == 1;
}

static zfs *zfs_of(int64_t fs) {
  if (fs == 0) jc_throw_null();
  if (!jc_zipfs_fs_is_zip(fs)) {
    z_mismatch();
    return NULL;
  }
  return *(zfs **)((char *)(intptr_t)fs + 8);
}

static void zfs_check_open(zfs *z) {
  if (z == NULL) jc_throw_null();
  if (!z->open) z_closed();
}

static char *z_dup(const char *s) {
  if (s == NULL) s = "";
  size_t n = strlen(s);
  char *o = (char *)GC_MALLOC(n + 1);
  memcpy(o, s, n + 1);
  return o;
}

static char *z_cwd(void) {
  char buf[4096];
#ifdef _WIN32
  if (_getcwd(buf, sizeof buf) == NULL) return z_dup(".");
#else
  if (getcwd(buf, sizeof buf) == NULL) return z_dup(".");
#endif
  return z_dup(buf);
}

static char *z_abs_host(const char *path) {
  if (path == NULL) path = "";
  char *raw = z_dup(path);
  if (raw[0] != '/') {
#ifdef _WIN32
    if (!(raw[0] && raw[1] == ':')) {
#else
    {
#endif
      zbuf b;
      zb_init(&b);
      zb_puts(&b, z_cwd());
      zb_putc(&b, '/');
      zb_puts(&b, raw);
      raw = b.p;
    }
  }
  /* lexical normalize . and .. */
  zparts pp;
  z_parse(raw, &pp);
  char **stack = (char **)GC_MALLOC(sizeof(char *) * (size_t)(pp.n + 1));
  int32_t n = 0;
  for (int32_t i = 0; i < pp.n; i++) {
    char *part = pp.parts[i];
    if (strcmp(part, ".") == 0) continue;
    if (strcmp(part, "..") == 0) {
      if (n > 0) n--;
    } else {
      stack[n++] = part;
    }
  }
  const char *prefix = pp.abs ? "/" : "";
  char *joined = z_join(prefix, stack, n);
  if (joined[0] == 0) return z_dup("/");
  return joined;
}

static znode *zf_find(zfs *z, const char *key) {
  for (int32_t i = 0; i < z->count; i++) {
    if (strcmp(z->nodes[i].path, key) == 0) return &z->nodes[i];
  }
  return NULL;
}

static znode *zf_add(zfs *z, const char *key, int32_t is_dir) {
  znode *e = zf_find(z, key);
  if (e != NULL) return e;
  if (z->count == z->cap) {
    int32_t cap = z->cap ? z->cap * 2 : 16;
    znode *grown = (znode *)GC_MALLOC(sizeof(znode) * (size_t)cap);
    if (z->count > 0) memcpy(grown, z->nodes, sizeof(znode) * (size_t)z->count);
    z->nodes = grown;
    z->cap = cap;
  }
  znode *n = &z->nodes[z->count++];
  memset(n, 0, sizeof *n);
  n->path = z_dup(key);
  n->is_dir = is_dir;
  n->mtime = z_now_ms();
  return n;
}

static int32_t zf_parent_key(const char *key, char *out, size_t n) {
  if (strcmp(key, "/") == 0 || key[0] != '/') return 0;
  const char *slash = strrchr(key, '/');
  if (slash == key) {
    snprintf(out, n, "/");
    return 1;
  }
  size_t len = (size_t)(slash - key);
  if (len >= n) len = n - 1;
  memcpy(out, key, len);
  out[len] = 0;
  return 1;
}

static void zf_ensure_parents(zfs *z, const char *key, int64_t mtime) {
  if (strcmp(key, "/") == 0) return;
  const char *p = key;
  int32_t first = 1;
  while (*p) {
    if (*p == '/' && !first) {
      size_t len = (size_t)(p - key);
      char *prefix = (char *)GC_MALLOC(len + 1);
      memcpy(prefix, key, len);
      prefix[len] = 0;
      znode *e = zf_add(z, prefix, 1);
      if (!e->is_dir) z_throw("java/nio/file/FileSystemException", "Not a directory");
      if (mtime > 0 && e->mtime == 0) e->mtime = mtime;
    }
    first = 0;
    p++;
  }
}

static znode *zf_require_parent_dir(zfs *z, const char *key, const char *display) {
  char parent[8192];
  if (!zf_parent_key(key, parent, sizeof parent)) {
    z_nofile(display);
    return NULL;
  }
  znode *p = zf_find(z, parent);
  if (p == NULL) {
    z_nofile(display);
    return NULL;
  }
  if (!p->is_dir) {
    z_throw("java/nio/file/FileSystemException", "Not a directory");
    return NULL;
  }
  return p;
}

static void zf_remove_at(zfs *z, int32_t idx) {
  for (int32_t i = idx; i + 1 < z->count; i++) z->nodes[i] = z->nodes[i + 1];
  z->count--;
}

static void zf_delete_node(zfs *z, znode *n) {
  int32_t idx = (int32_t)(n - z->nodes);
  if (idx >= 0 && idx < z->count) zf_remove_at(z, idx);
}

static int zf_cmp_path_obj(const void *a, const void *b) {
  int64_t pa = *(const int64_t *)a;
  int64_t pb = *(const int64_t *)b;
  char *sa = z_path_key(pa);
  char *sb = z_path_key(pb);
  return strcmp(sa, sb);
}

static void zf_sort_list(int64_t list) {
  int32_t n = jc_list_size(list);
  if (n <= 1) return;
  int64_t *vals = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)n);
  for (int32_t i = 0; i < n; i++) vals[i] = jc_list_get(list, i);
  qsort(vals, (size_t)n, sizeof(int64_t), zf_cmp_path_obj);
  /* ArrayList layout: +8 data pointer, +16 length? use jc_list_set public */
  for (int32_t i = 0; i < n; i++) jc_list_set(list, i, vals[i]);
}

static void zf_load(zfs *z, const char *archive) {
  zf_add(z, "/", 1);
  struct stat st;
  if (stat(archive, &st) != 0) return;
  jc_zipfs_entry *entries = NULL;
  int32_t count = 0;
  int32_t rc = jc_zipfs_read_archive(archive, &entries, &count);
  if (rc == -2) z_throw("java/util/zip/ZipException", "Invalid zip file");
  if (rc != 0) z_io("Cannot read zip archive");
  for (int32_t i = 0; i < count; i++) {
    const char *raw = entries[i].name ? entries[i].name : "";
    while (*raw == '/') raw++;
    size_t len = strlen(raw);
    while (len > 0 && raw[len - 1] == '/') len--;
    if (len == 0) continue;
    char *key = (char *)GC_MALLOC(len + 2);
    key[0] = '/';
    memcpy(key + 1, raw, len);
    key[len + 1] = 0;
    key = z_normalize_abs_key(key);
    if (strcmp(key, "/") == 0) continue;
    zf_ensure_parents(z, key, entries[i].mtime);
    znode *n = zf_add(z, key, entries[i].is_dir || entries[i].name[strlen(entries[i].name) - 1] == '/');
    if (!n->is_dir) {
      n->data = entries[i].data;
      n->len = entries[i].len;
    }
    n->mtime = entries[i].mtime > 0 ? entries[i].mtime : z_now_ms();
  }
}

static void zf_save(zfs *z) {
  int32_t n = 0;
  for (int32_t i = 0; i < z->count; i++) {
    if (strcmp(z->nodes[i].path, "/") != 0) n++;
  }
  jc_zipfs_entry *entries = (jc_zipfs_entry *)GC_MALLOC(sizeof(jc_zipfs_entry) * (size_t)(n > 0 ? n : 1));
  int32_t k = 0;
  for (int32_t i = 0; i < z->count; i++) {
    znode *node = &z->nodes[i];
    if (strcmp(node->path, "/") == 0) continue;
    entries[k].name = node->path;
    entries[k].data = node->data;
    entries[k].len = node->len;
    entries[k].mtime = node->mtime;
    entries[k].is_dir = node->is_dir;
    k++;
  }
  if (jc_zipfs_write_archive(z->archive, entries, k) != 0)
    z_io("Cannot write zip archive");
}

static zfs *zf_find_open(const char *archive_abs) {
  for (zfs *z = g_open_fs; z != NULL; z = z->next) {
    if (z->open && strcmp(z->archive, archive_abs) == 0) return z;
  }
  return NULL;
}

static int32_t zf_env_create(int64_t env) {
  if (env == 0) return 0;
  int64_t key = z_str("create");
  int64_t v = jc_map_get(env, key);
  if (v == 0) return 0;
  jc_class *k = jc_class_of(v);
  int64_t s = (k != NULL && strcmp(k->name, "java/lang/String") == 0) ? v : jc_obj_toString(v);
  if (s == 0) return 0;
  char *cs = z_utf8(s);
  if (cs == NULL) return 0;
  for (char *p = cs; *p; p++) {
    if (*p >= 'A' && *p <= 'Z') *p = (char)(*p - 'A' + 'a');
  }
  return strcmp(cs, "true") == 0;
}

static int64_t zf_create_fs_from_archive(const char *archive_raw, int64_t env) {
  char *archive = z_abs_host(archive_raw);
  zfs *existing = zf_find_open(archive);
  if (existing != NULL) z_alreadyexists(archive);
  struct stat st;
  int exists = stat(archive, &st) == 0;
  int32_t create = zf_env_create(env);
  if (!exists && !create) {
    z_nofile(archive);
    return 0;
  }
  if (exists && !S_ISREG(st.st_mode)) {
    z_io("Not a regular file");
    return 0;
  }
  zfs *z = (zfs *)GC_MALLOC(sizeof(zfs));
  memset(z, 0, sizeof *z);
  z->archive = archive;
  z->open = 1;
  z->readonly = 0;
  if (exists) zf_load(z, archive);
  else zf_add(z, "/", 1);
  jc_class *fk = jc_class_for_name("jdk/nio/zipfs/ZipFileSystem");
  if (fk == NULL) fk = jc_class_for_name("java/nio/file/FileSystem");
  jc_object *fs = (jc_object *)jc_alloc(fk);
  *(zfs **)((char *)fs + 8) = z;
  *(int32_t *)((char *)fs + 16) = 1;
  z->fs_obj = (int64_t)(intptr_t)fs;
  z->next = g_open_fs;
  g_open_fs = z;
  return z->fs_obj;
}

static char *z_uri_string(int64_t uri) {
  if (uri == 0) jc_throw_null();
  return z_utf8(jc_uri_toString(uri));
}

/* Extract the host archive path from a jar:file:...!/entry URI. */
static char *z_jar_uri_archive(int64_t uri, char **outInner) {
  char *u = z_uri_string(uri);
  if (strncmp(u, "jar:", 4) != 0) z_mismatch();
  char *p = u + 4;
  char *bang = strstr(p, "!/");
  char *archive_part;
  if (bang != NULL) {
    size_t n = (size_t)(bang - p);
    archive_part = (char *)GC_MALLOC(n + 1);
    memcpy(archive_part, p, n);
    archive_part[n] = 0;
    if (outInner) *outInner = z_dup(bang + 1);
  } else {
    archive_part = z_dup(p);
    if (outInner) *outInner = z_dup("/");
  }
  if (strncmp(archive_part, "file:", 5) != 0)
    z_throw("java/lang/IllegalArgumentException", "URI scheme is not file");
  int64_t furi = jc_uri_parse_new(z_str(archive_part));
  int64_t path = jc_paths_get_uri(furi);
  return z_path_raw(path);
}

static char *z_jar_uri_archive_noinner(int64_t uri) { return z_jar_uri_archive(uri, NULL); }

/* ---------------------------------------------------------- zip path API */

static int32_t z_cmp_parts(int64_t p, int64_t other, int ends) {
  char *ps = z_path_raw(p);
  char *os = z_path_raw(other);
  zparts pp, op;
  z_parse(ps, &pp);
  z_parse(os, &op);
  if (pp.empty && op.empty) return 1;
  if (ends) {
    if (op.abs) return strcmp(ps, os) == 0;
    if (op.n > pp.n) return 0;
    int32_t off = pp.n - op.n;
    for (int32_t i = 0; i < op.n; i++) {
      if (strcmp(pp.parts[off + i], op.parts[i]) != 0) return 0;
    }
    return 1;
  }
  if (pp.abs != op.abs) return 0;
  if (op.n > pp.n) return 0;
  for (int32_t i = 0; i < op.n; i++) {
    if (strcmp(pp.parts[i], op.parts[i]) != 0) return 0;
  }
  return 1;
}

static int64_t z_resolve_str(int64_t p, char *other_cstr) {
  if (other_cstr == NULL) jc_throw_null();
  int64_t fs = z_path_fs(p);
  char *on = z_norm_input(other_cstr);
  zparts op;
  z_parse(on, &op);
  if (op.abs) return z_new_path_cstr(fs, on);
  char *ps = z_path_raw(p);
  if (ps[0] == 0) return z_new_path_cstr(fs, on);
  if (on[0] == 0) return z_new_path_cstr(fs, ps);
  zbuf b;
  zb_init(&b);
  zb_puts(&b, ps);
  if (b.p[b.len - 1] != '/') zb_putc(&b, '/');
  zb_puts(&b, on);
  return z_new_path_cstr(fs, b.p);
}

int64_t jc_zipfs_path_getRoot(int64_t p) {
  char *raw = z_path_raw(p);
  if (raw[0] == '/') return z_new_path_cstr(z_path_fs(p), "/");
  return 0;
}

int32_t jc_zipfs_path_isAbsolute(int64_t p) {
  char *raw = z_path_raw(p);
  return raw[0] == '/';
}

int64_t jc_zipfs_path_getFileName(int64_t p) {
  char *raw = z_path_raw(p);
  int64_t fs = z_path_fs(p);
  zparts pp;
  z_parse(raw, &pp);
  if (pp.empty) return z_new_path_cstr(fs, "");
  if (pp.n == 0) return 0;
  return z_new_path_cstr(fs, pp.parts[pp.n - 1]);
}

int64_t jc_zipfs_path_getParent(int64_t p) {
  char *raw = z_path_raw(p);
  int64_t fs = z_path_fs(p);
  zparts pp;
  z_parse(raw, &pp);
  if (pp.empty || pp.n == 0) return 0;
  if (pp.n == 1) {
    if (pp.abs) return z_new_path_cstr(fs, "/");
    return 0;
  }
  char *joined = z_join(pp.abs ? "/" : NULL, pp.parts, pp.n - 1);
  return z_new_path_cstr(fs, joined);
}

int32_t jc_zipfs_path_getNameCount(int64_t p) {
  char *raw = z_path_raw(p);
  zparts pp;
  z_parse(raw, &pp);
  if (pp.empty) return 1;
  return pp.n;
}

int64_t jc_zipfs_path_getName(int64_t p, int32_t idx) {
  char *raw = z_path_raw(p);
  zparts pp;
  z_parse(raw, &pp);
  int32_t count = pp.empty ? 1 : pp.n;
  if (idx < 0 || idx >= count) {
    z_illegal("name index out of range");
    return 0;
  }
  if (pp.empty) return z_new_path_cstr(z_path_fs(p), "");
  return z_new_path_cstr(z_path_fs(p), pp.parts[idx]);
}

int64_t jc_zipfs_path_subpath(int64_t p, int32_t begin, int32_t end) {
  char *raw = z_path_raw(p);
  zparts pp;
  z_parse(raw, &pp);
  int32_t count = pp.empty ? 1 : pp.n;
  if (begin < 0 || end > count || begin > end) {
    z_illegal("subpath range");
    return 0;
  }
  if (pp.empty) return z_new_path_cstr(z_path_fs(p), "");
  char *joined = z_join(NULL, pp.parts + begin, end - begin);
  return z_new_path_cstr(z_path_fs(p), joined);
}

int64_t jc_zipfs_path_normalize(int64_t p) {
  char *raw = z_path_raw(p);
  zparts pp;
  z_parse(raw, &pp);
  char **stack = (char **)GC_MALLOC(sizeof(char *) * (size_t)(pp.n + 1));
  int32_t n = 0;
  for (int32_t i = 0; i < pp.n; i++) {
    char *part = pp.parts[i];
    if (strcmp(part, ".") == 0) continue;
    if (strcmp(part, "..") == 0) {
      if (n > 0 && strcmp(stack[n - 1], "..") != 0) n--;
      else if (!pp.abs) stack[n++] = part;
    } else {
      stack[n++] = part;
    }
  }
  if (pp.abs && n == 0) return z_new_path_cstr(z_path_fs(p), "/");
  char *joined = z_join(pp.abs ? "/" : NULL, stack, n);
  return z_new_path_cstr(z_path_fs(p), joined);
}

int64_t jc_zipfs_path_resolve_str(int64_t p, int64_t other) {
  if (other == 0) jc_throw_null();
  return z_resolve_str(p, z_utf8(other));
}

int64_t jc_zipfs_path_resolve_path(int64_t p, int64_t other) {
  if (other == 0) jc_throw_null();
  if (!jc_zipfs_path_is_zip(other) || z_path_fs(other) != z_path_fs(p)) z_mismatch();
  return z_resolve_str(p, z_path_raw(other));
}

int64_t jc_zipfs_path_resolveSibling_str(int64_t p, int64_t other) {
  if (other == 0) jc_throw_null();
  int64_t parent = jc_zipfs_path_getParent(p);
  if (parent == 0) return z_resolve_str(z_new_path_cstr(z_path_fs(p), ""), z_utf8(other));
  return z_resolve_str(parent, z_utf8(other));
}

int64_t jc_zipfs_path_resolveSibling_path(int64_t p, int64_t other) {
  if (other == 0) jc_throw_null();
  if (!jc_zipfs_path_is_zip(other) || z_path_fs(other) != z_path_fs(p)) z_mismatch();
  return jc_zipfs_path_resolveSibling_str(p, *(int64_t *)((char *)(intptr_t)other + 8));
}

int64_t jc_zipfs_path_relativize(int64_t base, int64_t other) {
  if (base == 0 || other == 0) jc_throw_null();
  if (!jc_zipfs_path_is_zip(other) || z_path_fs(other) != z_path_fs(base)) z_mismatch();
  char *bs = z_path_raw(base);
  char *os = z_path_raw(other);
  zparts bp, op;
  z_parse(bs, &bp);
  z_parse(os, &op);
  if (bp.abs != op.abs) {
    z_illegal("both paths must be absolute or both relative");
    return 0;
  }
  int32_t common = 0;
  while (common < bp.n && common < op.n && strcmp(bp.parts[common], op.parts[common]) == 0) common++;
  int32_t up = bp.n - common;
  int32_t down = op.n - common;
  char **out = (char **)GC_MALLOC(sizeof(char *) * (size_t)(up + down + 1));
  int32_t k = 0;
  for (int32_t i = 0; i < up; i++) out[k++] = "..";
  for (int32_t i = 0; i < down; i++) out[k++] = op.parts[common + i];
  if (k == 0) return z_new_path_cstr(z_path_fs(base), "");
  return z_new_path_cstr(z_path_fs(base), z_join(NULL, out, k));
}

int32_t jc_zipfs_path_startsWith_path(int64_t p, int64_t other) {
  if (p == 0 || other == 0) jc_throw_null();
  if (!jc_zipfs_path_is_zip(other) || z_path_fs(other) != z_path_fs(p)) z_mismatch();
  return z_cmp_parts(p, other, 0);
}

int32_t jc_zipfs_path_startsWith_str(int64_t p, int64_t other) {
  if (other == 0) jc_throw_null();
  return z_cmp_parts(p, z_new_path_cstr(z_path_fs(p), z_utf8(other)), 0);
}

int32_t jc_zipfs_path_endsWith_path(int64_t p, int64_t other) {
  if (p == 0 || other == 0) jc_throw_null();
  if (!jc_zipfs_path_is_zip(other) || z_path_fs(other) != z_path_fs(p)) z_mismatch();
  return z_cmp_parts(p, other, 1);
}

int32_t jc_zipfs_path_endsWith_str(int64_t p, int64_t other) {
  if (other == 0) jc_throw_null();
  return z_cmp_parts(p, z_new_path_cstr(z_path_fs(p), z_utf8(other)), 1);
}

int32_t jc_zipfs_path_equals(int64_t p, int64_t other) {
  if (p == 0 || other == 0) return 0;
  if (p == other) return 1;
  jc_class *k = jc_class_of(other);
  if (k == NULL) return 0;
  if (strcmp(k->name, "java/nio/file/Path") != 0 &&
      strcmp(k->name, "jdk/nio/zipfs/ZipPath") != 0) return 0;
  if (!jc_zipfs_path_is_zip(other)) return 0;
  if (z_path_fs(p) != z_path_fs(other)) return 0;
  return strcmp(z_path_raw(p), z_path_raw(other)) == 0;
}

int32_t jc_zipfs_path_hashCode(int64_t p) {
  const char *s = z_path_raw(p);
  uint32_t h = 0;
  for (; *s; s++) h = h * 31u + (unsigned char)*s;
  return (int32_t)h;
}

int32_t jc_zipfs_path_compareTo(int64_t p, int64_t other) {
  if (p == 0 || other == 0) jc_throw_null();
  if (!jc_zipfs_path_is_zip(other) || z_path_fs(other) != z_path_fs(p)) z_mismatch();
  return strcmp(z_path_raw(p), z_path_raw(other));
}

int64_t jc_zipfs_path_iterator(int64_t p) {
  char *raw = z_path_raw(p);
  zparts pp;
  z_parse(raw, &pp);
  int32_t count = pp.empty ? 1 : pp.n;
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  for (int32_t i = 0; i < count; i++) {
    const char *part = pp.empty ? "" : pp.parts[i];
    jc_list_add(list, z_new_path_cstr(z_path_fs(p), part));
  }
  return jc_list_iterator(list);
}

int64_t jc_zipfs_path_toAbsolutePath(int64_t p) {
  char *raw = z_path_raw(p);
  if (raw[0] == '/') return z_new_path_cstr(z_path_fs(p), raw);
  if (raw[0] == 0) return z_new_path_cstr(z_path_fs(p), "/");
  zbuf b;
  zb_init(&b);
  zb_putc(&b, '/');
  zb_puts(&b, raw);
  return z_new_path_cstr(z_path_fs(p), b.p);
}

int64_t jc_zipfs_path_toRealPath(int64_t p, int64_t opts) {
  (void)opts;
  zfs *z = zfs_of(z_path_fs(p));
  zfs_check_open(z);
  char *key = z_path_key(p);
  if (zf_find(z, key) == NULL) {
    z_nofile(z_path_raw(p));
    return 0;
  }
  return jc_zipfs_path_normalize(jc_zipfs_path_toAbsolutePath(p));
}

int64_t jc_zipfs_path_toFile(int64_t p) {
  (void)p;
  z_unsupported("toFile is not supported by the zip filesystem");
  return 0;
}

int64_t jc_zipfs_path_register(int64_t p, int64_t ws, int64_t kinds, int64_t mods) {
  (void)p; (void)ws; (void)kinds; (void)mods;
  z_unsupported("watch service is not supported by the zip filesystem");
  return 0;
}

static int z_unreserved(unsigned char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
         (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_' || c == '~' || c == '/';
}

static char *z_uri_encode(const char *s) {
  static const char hex[] = "0123456789ABCDEF";
  zbuf b;
  zb_init(&b);
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    if (z_unreserved(*p)) {
      zb_putc(&b, (char)*p);
    } else {
      zb_putc(&b, '%');
      zb_putc(&b, hex[*p >> 4]);
      zb_putc(&b, hex[*p & 15]);
    }
  }
  return b.p;
}

int64_t jc_zipfs_path_toUri(int64_t p) {
  zfs *z = zfs_of(z_path_fs(p));
  zfs_check_open(z);
  char *archive_enc = z_uri_encode(z->archive);
  char *raw = z_path_raw(p);
  zbuf inner;
  zb_init(&inner);
  if (raw[0] != '/') zb_putc(&inner, '/');
  zb_puts(&inner, raw);
  char *enc = z_uri_encode(inner.p);
  zbuf spec;
  zb_init(&spec);
  zb_puts(&spec, "jar:file://");
  if (archive_enc[0] != '/') zb_puts(&spec, "/");
  zb_puts(&spec, archive_enc);
  zb_puts(&spec, "!/");
  if (enc[0] == '/') zb_puts(&spec, enc + 1);
  else zb_puts(&spec, enc);
  return jc_uri_parse_new(z_str(spec.p));
}

/* ---------------------------------------------------------- filesystem API */

int64_t jc_zipfs_getPath(int64_t fs, int64_t first, int64_t more) {
  if (first == 0) jc_throw_null();
  char *head = z_utf8(first);
  zbuf b;
  zb_init(&b);
  zb_puts(&b, head);
  if (more != 0) {
    jc_array *a = (jc_array *)(intptr_t)more;
    int64_t *slots = (int64_t *)a->data;
    for (int32_t i = 0; i < a->length; i++) {
      if (slots[i] == 0) jc_throw_null();
      char *part = z_utf8(slots[i]);
      if (b.len > 0 && b.p[b.len - 1] != '/') zb_putc(&b, '/');
      zb_puts(&b, part);
    }
  }
  return z_new_path_cstr(fs, b.p);
}

int64_t jc_zipfs_getSeparator(int64_t fs) { (void)fs; return z_str("/"); }

int64_t jc_zipfs_getRootDirectories(int64_t fs) {
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  jc_list_add(list, z_new_path_cstr(fs, "/"));
  return list;
}

int64_t jc_zipfs_supportedViews(int64_t fs) {
  (void)fs;
  int64_t set = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/LinkedHashSet"));
  jc_hashset_init(set);
  jc_set_add(set, z_str("basic"));
  jc_set_add(set, z_str("zip"));
  return set;
}

static int64_t z_new_filestore(const char *name, const char *type) {
  jc_class *k = jc_class_for_name("java/nio/file/FileStore");
  if (k == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  *(int64_t *)((char *)o + 8) = z_str(name);
  *(int64_t *)((char *)o + 16) = z_str(type);
  return (int64_t)(intptr_t)o;
}

int64_t jc_zipfs_getFileStores(int64_t fs) {
  zfs *z = zfs_of(fs);
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  jc_list_add(list, z_new_filestore(z->archive, "zipfs"));
  return list;
}

int64_t jc_zipfs_getUserPrincipalLookupService(int64_t fs) {
  (void)fs;
  z_unsupported("user principal lookup is not supported by the zip filesystem");
  return 0;
}

int32_t jc_zipfs_isOpen(int64_t fs) {
  if (fs == 0) return 0;
  if (!jc_zipfs_fs_is_zip(fs)) return 1;
  zfs *z = *(zfs **)((char *)(intptr_t)fs + 8);
  return z != NULL && z->open;
}

int32_t jc_zipfs_isReadOnly(int64_t fs) {
  if (fs == 0) return 0;
  if (!jc_zipfs_fs_is_zip(fs)) return 0;
  zfs *z = *(zfs **)((char *)(intptr_t)fs + 8);
  return z != NULL && z->readonly;
}

void jc_zipfs_close(int64_t fs) {
  zfs *z = zfs_of(fs);
  if (z == NULL || !z->open) return;
  zf_save(z);
  z->open = 0;
}

int64_t jc_zipfs_newWatchService(int64_t fs) {
  (void)fs;
  z_unsupported("watch service is not supported by the zip filesystem");
  return 0;
}

/* ------------------------------------------------------------- file ops */

static znode *zf_node_for(int64_t p, zfs **outZ, int32_t must_exist) {
  int64_t fs = z_path_fs(p);
  zfs *z = zfs_of(fs);
  zfs_check_open(z);
  char *key = z_path_key(p);
  znode *n = zf_find(z, key);
  if (n == NULL && must_exist) z_nofile(z_path_raw(p));
  if (outZ) *outZ = z;
  return n;
}

static int64_t z_filetime_new(int64_t ms) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/nio/file/attribute/FileTime"));
  *(int64_t *)((char *)o + 8) = ms;
  return (int64_t)(intptr_t)o;
}

static int64_t z_filetime_ms(int64_t ft) {
  if (ft == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)ft + 8);
}

int64_t jc_zipfs_readAllBytes(int64_t p) {
  zfs *z = NULL;
  znode *n = zf_node_for(p, &z, 1);
  if (n->is_dir) z_io("Is a directory");
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), n->len, 1);
  if (n->len > 0) memcpy(a->data, n->data, (size_t)n->len);
  return (int64_t)(intptr_t)a;
}

static int z_opts_has(int64_t opts, int32_t ord) {
  if (opts == 0) return 0;
  jc_array *a = (jc_array *)(intptr_t)opts;
  for (int32_t i = 0; i < a->length; i++) {
    int64_t v = *(int64_t *)(a->data + (size_t)i * 8);
    if (v != 0 && jc_fs_opt_ordinal(v) == ord) return 1;
  }
  return 0;
}

static znode *zf_prepare_write(int64_t p, int64_t opts, int32_t default_create) {
  zfs *z = NULL;
  znode *n = zf_node_for(p, &z, 0);
  int append = z_opts_has(opts, 2);
  int truncate = z_opts_has(opts, 3);
  int create = z_opts_has(opts, 4);
  int create_new = z_opts_has(opts, 5);
  if (opts == 0 && default_create) create = 1;
  char *key = z_path_key(p);
  if (n != NULL) {
    if (create_new) {
      z_exists(z_path_raw(p));
      return NULL;
    }
    if (n->is_dir) {
      z_io("Is a directory");
      return NULL;
    }
    if (!append && !truncate) {
      /* default Files.write/newOutputStream truncates */
      n->len = 0;
      n->data = NULL;
      n->mtime = z_now_ms();
    }
    return n;
  }
  if (!create && !create_new) {
    if (!default_create) {
      z_nofile(z_path_raw(p));
      return NULL;
    }
  }
  zf_require_parent_dir(z, key, z_path_raw(p));
  n = zf_add(z, key, 0);
  n->data = NULL;
  n->len = 0;
  n->mtime = z_now_ms();
  return n;
}

int64_t jc_zipfs_write(int64_t p, int64_t arr, int64_t opts) {
  if (arr == 0) jc_throw_null();
  zfs *z = NULL;
  znode *n = zf_node_for(p, &z, 0);
  if (n != NULL) {
    if (n->is_dir) z_io("Is a directory");
    if (z_opts_has(opts, 5)) z_exists(z_path_raw(p));
  } else {
    char *key = z_path_key(p);
    zf_require_parent_dir(z, key, z_path_raw(p));
    n = zf_add(z, key, 0);
  }
  jc_array *a = (jc_array *)(intptr_t)arr;
  int append = z_opts_has(opts, 2);
  int32_t oldLen = append ? n->len : 0;
  uint8_t *data = (uint8_t *)GC_MALLOC((size_t)(oldLen + a->length + 1));
  if (oldLen > 0 && n->data != NULL) memcpy(data, n->data, (size_t)oldLen);
  if (a->length > 0) memcpy(data + oldLen, a->data, (size_t)a->length);
  n->data = data;
  n->len = oldLen + a->length;
  n->mtime = z_now_ms();
  return p;
}

int32_t jc_zipfs_exists(int64_t p, int64_t opts) {
  (void)opts;
  zfs *z = NULL;
  znode *n = zf_node_for(p, &z, 0);
  return n != NULL;
}
int32_t jc_zipfs_notExists(int64_t p, int64_t opts) { return !jc_zipfs_exists(p, opts); }
int32_t jc_zipfs_isDirectory(int64_t p, int64_t opts) {
  (void)opts;
  zfs *z = NULL;
  znode *n = zf_node_for(p, &z, 0);
  return n != NULL && n->is_dir;
}
int32_t jc_zipfs_isRegularFile(int64_t p, int64_t opts) {
  (void)opts;
  zfs *z = NULL;
  znode *n = zf_node_for(p, &z, 0);
  return n != NULL && !n->is_dir;
}
int32_t jc_zipfs_isSymbolicLink(int64_t p) {
  zfs *z = NULL;
  znode *n = zf_node_for(p, &z, 0);
  (void)n;
  return 0;
}
int32_t jc_zipfs_isHidden(int64_t p) {
  zfs *z = NULL;
  znode *n = zf_node_for(p, &z, 0);
  if (n == NULL) return 0;
  char *raw = z_path_raw(p);
  const char *base = strrchr(raw, '/');
  base = base ? base + 1 : raw;
  return base[0] == '.' && base[1] != 0 && strcmp(base, ".") != 0 && strcmp(base, "..") != 0;
}
int32_t jc_zipfs_isReadable(int64_t p) {
  zfs *z = NULL;
  return zf_node_for(p, &z, 0) != NULL;
}
int32_t jc_zipfs_isWritable(int64_t p) {
  zfs *z = NULL;
  return zf_node_for(p, &z, 0) != NULL;
}
int32_t jc_zipfs_isExecutable(int64_t p) {
  zfs *z = NULL;
  return zf_node_for(p, &z, 0) != NULL;
}
int64_t jc_zipfs_size(int64_t p) {
  zfs *z = NULL;
  znode *n = zf_node_for(p, &z, 1);
  return n->is_dir ? 0 : n->len;
}
int64_t jc_zipfs_getLastModifiedTime(int64_t p, int64_t opts) {
  (void)opts;
  zfs *z = NULL;
  znode *n = zf_node_for(p, &z, 1);
  return z_filetime_new(n->mtime);
}
int64_t jc_zipfs_setLastModifiedTime(int64_t p, int64_t ft) {
  zfs *z = NULL;
  znode *n = zf_node_for(p, &z, 1);
  n->mtime = z_filetime_ms(ft);
  return p;
}

int64_t jc_zipfs_createDirectories(int64_t p, int64_t attrs) {
  (void)attrs;
  char *raw = z_path_raw(p);
  if (raw[0] == 0) z_io("empty path");
  zfs *z = NULL;
  zf_node_for(p, &z, 0);
  char *key = z_path_key(p);
  zparts pp;
  z_parse(key, &pp);
  char **stack = (char **)GC_MALLOC(sizeof(char *) * (size_t)(pp.n + 1));
  int32_t n = 0;
  for (int32_t i = 0; i < pp.n; i++) {
    char *part = pp.parts[i];
    if (strcmp(part, ".") == 0) continue;
    if (strcmp(part, "..") == 0) {
      if (n > 0) n--;
      continue;
    }
    stack[n++] = part;
    char *prefix = z_join("/", stack, n);
    znode *e = zf_find(z, prefix);
    if (e == NULL) {
      zf_add(z, prefix, 1);
    } else if (!e->is_dir) {
      if (i == pp.n - 1) z_exists(raw);
      z_throw("java/nio/file/FileSystemException", "Not a directory");
    }
  }
  return p;
}

int64_t jc_zipfs_createDirectory(int64_t p, int64_t attrs) {
  (void)attrs;
  zfs *z = NULL;
  znode *n = zf_node_for(p, &z, 0);
  if (n != NULL) {
    z_exists(z_path_raw(p));
    return p;
  }
  char *key = z_path_key(p);
  zf_require_parent_dir(z, key, z_path_raw(p));
  zf_add(z, key, 1);
  return p;
}

int64_t jc_zipfs_createFile(int64_t p, int64_t attrs) {
  (void)attrs;
  zfs *z = NULL;
  znode *n = zf_node_for(p, &z, 0);
  if (n != NULL) {
    z_exists(z_path_raw(p));
    return p;
  }
  char *key = z_path_key(p);
  zf_require_parent_dir(z, key, z_path_raw(p));
  znode *e = zf_add(z, key, 0);
  e->data = NULL;
  e->len = 0;
  e->mtime = z_now_ms();
  return p;
}

int64_t jc_zipfs_createSymbolicLink(int64_t link, int64_t target, int64_t attrs) {
  (void)link; (void)target; (void)attrs;
  z_unsupported("symbolic links are not supported by the zip filesystem");
  return 0;
}
int64_t jc_zipfs_createLink(int64_t link, int64_t existing) {
  (void)link; (void)existing;
  z_unsupported("links are not supported by the zip filesystem");
  return 0;
}
int64_t jc_zipfs_readSymbolicLink(int64_t p) {
  (void)p;
  z_unsupported("symbolic links are not supported by the zip filesystem");
  return 0;
}

void jc_zipfs_delete(int64_t p) {
  zfs *z = NULL;
  znode *n = zf_node_for(p, &z, 1);
  if (strcmp(n->path, "/") == 0) z_dnotempty("/");
  if (n->is_dir) {
    size_t len = strlen(n->path);
    for (int32_t i = 0; i < z->count; i++) {
      if (&z->nodes[i] == n) continue;
      if (strncmp(z->nodes[i].path, n->path, len) == 0 &&
          z->nodes[i].path[len] == '/') {
        z_dnotempty(z_path_raw(p));
        return;
      }
    }
  }
  zf_delete_node(z, n);
}

int32_t jc_zipfs_deleteIfExists(int64_t p) {
  zfs *z = NULL;
  znode *n = zf_node_for(p, &z, 0);
  if (n == NULL) return 0;
  jc_zipfs_delete(p);
  return 1;
}

static int z_copy_opts(int64_t opts, int32_t ord) {
  if (opts == 0) return 0;
  jc_array *a = (jc_array *)(intptr_t)opts;
  for (int32_t i = 0; i < a->length; i++) {
    int64_t v = *(int64_t *)(a->data + (size_t)i * 8);
    if (v == 0) continue;
    jc_class *k = jc_class_of(v);
    if (k == NULL) continue;
    if (strcmp(k->name, "java/nio/file/StandardCopyOption") == 0 &&
        jc_fs_opt_ordinal(v) == ord) return 1;
  }
  return 0;
}

int64_t jc_zipfs_copy(int64_t from, int64_t to, int64_t opts) {
  if (!jc_zipfs_path_is_zip(from) || !jc_zipfs_path_is_zip(to)) z_mismatch();
  zfs *z1 = NULL, *z2 = NULL;
  znode *src = zf_node_for(from, &z1, 1);
  zf_node_for(to, &z2, 0);
  if (z1 != z2) z_mismatch();
  int replace = z_copy_opts(opts, 0);
  char *dstKey = z_path_key(to);
  znode *dst = zf_find(z2, dstKey);
  if (dst != NULL) {
    if (!replace) z_exists(z_path_raw(to));
    if (dst->is_dir && !src->is_dir) z_exists(z_path_raw(to));
    if (!dst->is_dir && src->is_dir) z_exists(z_path_raw(to));
    if (src->is_dir) return to; /* existing directory copy is a no-op */
    zf_delete_node(z2, dst);
  } else {
    zf_require_parent_dir(z2, dstKey, z_path_raw(to));
  }
  znode *n = zf_add(z2, dstKey, src->is_dir);
  n->mtime = src->mtime;
  if (!src->is_dir) {
    n->len = src->len;
    if (src->len > 0) {
      n->data = (uint8_t *)GC_MALLOC((size_t)src->len);
      memcpy(n->data, src->data, (size_t)src->len);
    }
  }
  return to;
}

int64_t jc_zipfs_move(int64_t from, int64_t to, int64_t opts) {
  if (!jc_zipfs_path_is_zip(from) || !jc_zipfs_path_is_zip(to)) z_mismatch();
  zfs *z1 = NULL, *z2 = NULL;
  znode *src = zf_node_for(from, &z1, 1);
  zf_node_for(to, &z2, 0);
  if (z1 != z2) z_mismatch();
  char *srcKey = z_dup(src->path);
  char *dstKey = z_path_key(to);
  if (strcmp(srcKey, dstKey) == 0) return to;
  int replace = z_copy_opts(opts, 0);
  znode *dst = zf_find(z2, dstKey);
  if (dst != NULL) {
    if (!replace) z_exists(z_path_raw(to));
    if (dst->is_dir && !src->is_dir) z_exists(z_path_raw(to));
    if (!dst->is_dir && src->is_dir) z_exists(z_path_raw(to));
    zf_delete_node(z2, dst);
  } else {
    zf_require_parent_dir(z2, dstKey, z_path_raw(to));
  }
  if (src->is_dir) {
    size_t sl = strlen(srcKey);
    int32_t oldCount = z2->count;
    for (int32_t i = 0; i < oldCount; i++) {
      char *np = z2->nodes[i].path;
      if (strcmp(np, srcKey) == 0) {
        z2->nodes[i].path = z_dup(dstKey);
      } else if (strncmp(np, srcKey, sl) == 0 && np[sl] == '/') {
        zbuf b;
        zb_init(&b);
        zb_puts(&b, dstKey);
        zb_puts(&b, np + sl);
        z2->nodes[i].path = b.p;
      }
    }
  } else {
    znode *n = zf_find(z2, srcKey);
    if (n != NULL) n->path = z_dup(dstKey);
  }
  return to;
}

int32_t jc_zipfs_isSameFile(int64_t a, int64_t b) {
  if (!jc_zipfs_path_is_zip(a) || !jc_zipfs_path_is_zip(b)) return 0;
  zfs *za = NULL, *zb = NULL;
  zf_node_for(a, &za, 1);
  zf_node_for(b, &zb, 1);
  if (za != zb) return 0;
  return strcmp(z_path_key(a), z_path_key(b)) == 0;
}

/* ------------------------------------------------------------ attributes */

#define ZATTR_SIZE 8
#define ZATTR_KIND 16
#define ZATTR_PERM 20
#define ZATTR_MTIME 24
#define ZATTR_ATIME 32
#define ZATTR_CTIME 40
#define ZATTR_DOS 48
#define ZATTR_DEV 56
#define ZATTR_INO 64
#define ZATTR_MODE 72
#define ZATTR_UID 80
#define ZATTR_GID 88

static int64_t z_attrs_for(znode *n, const char *cls) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/nio/file/attribute/BasicFileAttributes");
  jc_object *o = (jc_object *)jc_alloc(k);
  memset((char *)o + 8, 0, 88);
  *(int64_t *)((char *)o + ZATTR_SIZE) = n->is_dir ? 0 : n->len;
  *(int32_t *)((char *)o + ZATTR_KIND) = n->is_dir ? 1 : 0;
  *(int32_t *)((char *)o + ZATTR_PERM) = n->is_dir ? 0755 : 0644;
  *(int64_t *)((char *)o + ZATTR_MTIME) = n->mtime;
  *(int64_t *)((char *)o + ZATTR_ATIME) = n->mtime;
  *(int64_t *)((char *)o + ZATTR_CTIME) = n->mtime;
  *(int64_t *)((char *)o + ZATTR_DEV) = 0;
  *(int64_t *)((char *)o + ZATTR_INO) = 0;
  *(int64_t *)((char *)o + ZATTR_MODE) = n->is_dir ? 0040755 : 0100644;
  return (int64_t)(intptr_t)o;
}

int64_t jc_zipfs_readAttributes(int64_t p, int64_t typeClass, int64_t opts) {
  (void)opts;
  const char *want = "java/nio/file/attribute/BasicFileAttributes";
  if (typeClass != 0) {
    jc_class *k = (jc_class *)(intptr_t)typeClass;
    want = k->name;
    if (strcmp(want, "java/nio/file/attribute/PosixFileAttributes") == 0 ||
        strcmp(want, "java/nio/file/attribute/DosFileAttributes") == 0) {
      z_unsupported("attribute view not supported by the zip filesystem");
      return 0;
    }
  }
  zfs *z = NULL;
  znode *n = zf_node_for(p, &z, 1);
  return z_attrs_for(n, want);
}

static int64_t z_attr_value(znode *n, const char *view, const char *name) {
  int64_t attrs = 0;
  if (strcmp(name, "size") == 0) {
    return jc_box(jc_class_for_name("java/lang/Long"), n->is_dir ? 0 : n->len);
  }
  if (strcmp(name, "isDirectory") == 0) return n->is_dir ? jc_box_true() : jc_box_false();
  if (strcmp(name, "isRegularFile") == 0) return n->is_dir ? jc_box_false() : jc_box_true();
  if (strcmp(name, "isSymbolicLink") == 0 || strcmp(name, "isOther") == 0) return jc_box_false();
  if (strcmp(name, "lastModifiedTime") == 0 ||
      strcmp(name, "lastAccessTime") == 0 || strcmp(name, "creationTime") == 0)
    return z_filetime_new(n->mtime);
  if (strcmp(name, "fileKey") == 0) {
    attrs = z_attrs_for(n, "java/nio/file/attribute/BasicFileAttributes");
    return jc_attrs_fileKey(attrs);
  }
  if ((strcmp(view, "basic") == 0 || strcmp(view, "zip") == 0) &&
      (strcmp(name, "permissions") == 0 || strcmp(name, "owner") == 0 ||
       strcmp(name, "group") == 0)) z_unsupported("attribute not supported");
  return 0;
}

int64_t jc_zipfs_readAttributesMap(int64_t p, int64_t pattern, int64_t opts) {
  (void)opts;
  if (pattern == 0) jc_throw_null();
  char *pat = z_utf8(pattern);
  char *colon = strchr(pat, ':');
  char *view = "basic";
  char *names = pat;
  if (colon) {
    *colon = 0;
    view = pat;
    names = colon + 1;
  }
  if (strcmp(view, "basic") != 0 && strcmp(view, "zip") != 0) {
    z_unsupported("attribute view not supported");
    return 0;
  }
  zfs *z = NULL;
  znode *n = zf_node_for(p, &z, 1);
  int64_t map = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/HashMap"));
  jc_map_init(map);
  static const char *basic_names[] = {"size", "isDirectory", "isRegularFile", "isSymbolicLink",
                                     "isOther", "lastModifiedTime", "lastAccessTime",
                                     "creationTime", "fileKey", NULL};
  int all = strcmp(names, "*") == 0;
  for (int i = 0; basic_names[i]; i++) {
    if (!all) {
      int found = 0;
      const char *q = names;
      while (*q) {
        const char *comma = strchr(q, ',');
        size_t len = comma ? (size_t)(comma - q) : strlen(q);
        if (strlen(basic_names[i]) == len && strncmp(basic_names[i], q, len) == 0) {
          found = 1;
          break;
        }
        if (!comma) break;
        q = comma + 1;
      }
      if (!found) continue;
    }
    int64_t v = z_attr_value(n, view, basic_names[i]);
    if (v) jc_map_put(map, z_str(basic_names[i]), v);
  }
  return map;
}

int64_t jc_zipfs_getAttribute(int64_t p, int64_t nameObj, int64_t opts) {
  (void)opts;
  if (nameObj == 0) jc_throw_null();
  char *attr = z_utf8(nameObj);
  char *colon = strchr(attr, ':');
  char *view = "basic";
  char *name = attr;
  if (colon) {
    *colon = 0;
    view = attr;
    name = colon + 1;
  }
  if (strcmp(view, "basic") != 0 && strcmp(view, "zip") != 0) {
    z_unsupported("attribute view not supported");
    return 0;
  }
  zfs *z = NULL;
  znode *n = zf_node_for(p, &z, 1);
  int64_t v = z_attr_value(n, view, name);
  if (v == 0) z_unsupported("unknown attribute");
  return v;
}

int64_t jc_zipfs_setAttribute(int64_t p, int64_t nameObj, int64_t value, int64_t opts) {
  (void)opts;
  if (nameObj == 0) jc_throw_null();
  char *attr = z_utf8(nameObj);
  char *colon = strchr(attr, ':');
  char *view = "basic";
  char *name = attr;
  if (colon) {
    *colon = 0;
    view = attr;
    name = colon + 1;
  }
  if (strcmp(view, "basic") != 0 || (strcmp(name, "lastModifiedTime") != 0 &&
                                     strcmp(name, "lastAccessTime") != 0)) {
    z_unsupported("attribute not supported");
    return p;
  }
  zfs *z = NULL;
  znode *n = zf_node_for(p, &z, 1);
  n->mtime = z_filetime_ms(value);
  return p;
}

int64_t jc_zipfs_getPosixFilePermissions(int64_t p, int64_t opts) {
  (void)p; (void)opts;
  z_unsupported("posix attributes not supported by the zip filesystem");
  return 0;
}
int64_t jc_zipfs_setPosixFilePermissions(int64_t p, int64_t set) {
  (void)p; (void)set;
  z_unsupported("posix attributes not supported by the zip filesystem");
  return 0;
}
int64_t jc_zipfs_getOwner(int64_t p, int64_t opts) {
  (void)p; (void)opts;
  z_unsupported("owner not supported by the zip filesystem");
  return 0;
}
int64_t jc_zipfs_setOwner(int64_t p, int64_t owner) {
  (void)p; (void)owner;
  z_unsupported("owner not supported by the zip filesystem");
  return 0;
}

int64_t jc_zipfs_getFileAttributeView(int64_t p, int64_t typeClass, int64_t opts) {
  (void)opts;
  if (typeClass == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)typeClass;
  if (strcmp(k->name, "java/nio/file/attribute/BasicFileAttributeView") != 0) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  *(int64_t *)((char *)o + 8) = p;
  *(int32_t *)((char *)o + 16) = 1;
  return (int64_t)(intptr_t)o;
}

/* ------------------------------------------------------------- streams */

typedef struct zout_ctx {
  zfs *z;
  char *key;
  int32_t open;
} zout_ctx;

static void zout_write(void *ctx, const void *src, int32_t n) {
  zout_ctx *c = (zout_ctx *)ctx;
  if (c == NULL || !c->open) z_io("Stream closed");
  zfs_check_open(c->z);
  znode *node = zf_find(c->z, c->key);
  if (node == NULL) z_nofile(c->key);
  if (node->is_dir) z_io("Is a directory");
  uint8_t *data = (uint8_t *)GC_MALLOC((size_t)(node->len + n + 1));
  if (node->len > 0 && node->data) memcpy(data, node->data, (size_t)node->len);
  if (n > 0) memcpy(data + node->len, src, (size_t)n);
  node->data = data;
  node->len += n;
  node->mtime = z_now_ms();
}

static void zout_flush(void *ctx) { (void)ctx; }
static void zout_close(void *ctx) {
  zout_ctx *c = (zout_ctx *)ctx;
  if (c != NULL) c->open = 0;
}

int64_t jc_zipfs_newOutputStream(int64_t p, int64_t opts) {
  znode *n = zf_prepare_write(p, opts, 1);
  if (n == NULL) return 0;
  zfs *z = NULL;
  zf_node_for(p, &z, 1);
  zout_ctx *c = (zout_ctx *)GC_MALLOC(sizeof(zout_ctx));
  c->z = z;
  c->key = z_path_key(p);
  c->open = 1;
  return jc_output_stream_callback(c, zout_write, zout_flush, zout_close);
}

int64_t jc_zipfs_newInputStream(int64_t p, int64_t opts) {
  (void)opts;
  int64_t arr = jc_zipfs_readAllBytes(p);
  jc_array *a = (jc_array *)(intptr_t)arr;
  uint8_t *copy = (uint8_t *)GC_MALLOC((size_t)(a->length > 0 ? a->length : 1));
  if (a->length > 0) memcpy(copy, a->data, (size_t)a->length);
  return jc_input_stream_bytes(copy, a->length);
}

int64_t jc_zipfs_newBufferedReader_cs(int64_t p, int64_t cs) {
  int64_t in = jc_zipfs_newInputStream(p, 0);
  int64_t r = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/io/BufferedReader"));
  jc_reader_wrap_stream_cs(r, in, cs);
  return r;
}

int64_t jc_zipfs_newBufferedWriter_cs(int64_t p, int64_t cs, int64_t opts) {
  int64_t out = jc_zipfs_newOutputStream(p, opts);
  int64_t w = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/io/BufferedWriter"));
  jc_writer_stream_init_flush_cs(w, out, 0, cs);
  return w;
}

/* --------------------------------------------------------------- walks */

static int64_t z_list_paths(int64_t p) {
  zfs *z = NULL;
  znode *n = zf_node_for(p, &z, 1);
  if (!n->is_dir) z_notdir(z_path_raw(p));
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  char *parentKey = z_dup(n->path);
  size_t plen = strlen(parentKey);
  int64_t fsObj = z_path_fs(p);
  for (int32_t i = 0; i < z->count; i++) {
    char *np = z->nodes[i].path;
    if (strcmp(np, parentKey) == 0) continue;
    if (plen == 1) {
      if (np[0] == '/' && np[1] != 0 && strchr(np + 1, '/') == NULL)
        jc_list_add(list, z_new_path_cstr(fsObj, np));
    } else if (strncmp(np, parentKey, plen) == 0 && np[plen] == '/' &&
               strchr(np + plen + 1, '/') == NULL) {
      jc_list_add(list, z_new_path_cstr(fsObj, np));
    }
  }
  zf_sort_list(list);
  return list;
}

int64_t jc_zipfs_list_paths(int64_t p) { return z_list_paths(p); }

int64_t jc_zipfs_list(int64_t p) {
  int64_t list = z_list_paths(p);
  return jc_stream_new(list, 0);
}

static void z_walk_collect(int64_t out, int64_t p, int32_t depth, int32_t maxDepth) {
  if (depth > maxDepth) return;
  jc_list_add(out, p);
  zfs *z = NULL;
  znode *n = zf_node_for(p, &z, 1);
  if (!n->is_dir) return;
  char *parentKey = z_dup(n->path);
  size_t plen = strlen(parentKey);
  int64_t children = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(children);
  int64_t fsObj = z_path_fs(p);
  for (int32_t i = 0; i < z->count; i++) {
    char *np = z->nodes[i].path;
    if (strcmp(np, parentKey) == 0) continue;
    int direct = 0;
    if (plen == 1) direct = np[0] == '/' && np[1] != 0 && strchr(np + 1, '/') == NULL;
    else direct = strncmp(np, parentKey, plen) == 0 && np[plen] == '/' &&
                  strchr(np + plen + 1, '/') == NULL;
    if (direct) jc_list_add(children, z_new_path_cstr(fsObj, np));
  }
  zf_sort_list(children);
  int32_t cn = jc_list_size(children);
  for (int32_t i = 0; i < cn; i++) {
    z_walk_collect(out, jc_list_get(children, i), depth + 1, maxDepth);
  }
}

int64_t jc_zipfs_walk(int64_t p, int64_t opts) {
  (void)opts;
  if (p == 0) jc_throw_null();
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  z_walk_collect(list, p, 0, 0x7fffffff);
  return jc_stream_new(list, 0);
}

int64_t jc_zipfs_walk_depth(int64_t p, int32_t maxDepth, int64_t opts) {
  (void)opts;
  if (p == 0) jc_throw_null();
  if (maxDepth < 0) {
    z_illegal("maxDepth is negative");
    return 0;
  }
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  z_walk_collect(list, p, 0, maxDepth);
  return jc_stream_new(list, 0);
}

static int32_t z_find_match(int64_t pred, int64_t p, int64_t attrs) {
  jc_class *iface = jc_class_for_name("java/util/function/BiPredicate");
  void *test = jc_itab_lookup_opt(jc_class_of(pred), iface, "test",
                                  "(Ljava/lang/Object;Ljava/lang/Object;)Z");
  if (test == NULL) return 0;
  return ((int32_t (*)(int64_t, int64_t, int64_t))test)(pred, p, attrs) != 0;
}

static void z_find_collect(int64_t out, int64_t p, int32_t depth, int32_t maxDepth, int64_t pred) {
  if (depth > maxDepth) return;
  zfs *z = NULL;
  znode *n = zf_node_for(p, &z, 1);
  int64_t attrs = z_attrs_for(n, "java/nio/file/attribute/BasicFileAttributes");
  if (z_find_match(pred, p, attrs)) jc_list_add(out, p);
  if (!n->is_dir) return;
  int64_t children = z_list_paths(p);
  int32_t cn = jc_list_size(children);
  for (int32_t i = 0; i < cn; i++)
    z_find_collect(out, jc_list_get(children, i), depth + 1, maxDepth, pred);
}

int64_t jc_zipfs_find(int64_t p, int32_t maxDepth, int64_t pred) {
  return jc_zipfs_find_opts(p, maxDepth, pred, 0);
}

int64_t jc_zipfs_find_opts(int64_t p, int32_t maxDepth, int64_t pred, int64_t opts) {
  (void)opts;
  if (p == 0 || pred == 0) jc_throw_null();
  if (maxDepth < 0) {
    z_illegal("maxDepth is negative");
    return 0;
  }
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  z_find_collect(list, p, 0, maxDepth, pred);
  return jc_stream_new(list, 0);
}

static int32_t z_call_visitor(int64_t visitor, const char *name, int64_t p1, int64_t p2) {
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

static int32_t z_walk_visitor(int64_t p, int64_t visitor, int32_t depth, int32_t maxDepth) {
  if (depth > maxDepth) return 0;
  zfs *z = NULL;
  znode *n = zf_node_for(p, &z, 1);
  int64_t attrs = z_attrs_for(n, "java/nio/file/attribute/BasicFileAttributes");
  if (n->is_dir) {
    int32_t r = z_call_visitor(visitor, "preVisitDirectory", p, attrs);
    if (r == 1) return 1;
    if (r == 3) return 3;
    if (r != 2) {
      int64_t children = z_list_paths(p);
      int32_t cn = jc_list_size(children);
      for (int32_t i = 0; i < cn; i++) {
        int32_t cr = z_walk_visitor(jc_list_get(children, i), visitor, depth + 1, maxDepth);
        if (cr == 1) return 1;
        if (cr == 3) break;
      }
    }
    r = z_call_visitor(visitor, "postVisitDirectory", p, 0);
    return r == 1 ? 1 : (r == 3 ? 3 : 0);
  }
  int32_t r = z_call_visitor(visitor, "visitFile", p, attrs);
  return r == 1 ? 1 : (r == 3 ? 3 : 0);
}

int64_t jc_zipfs_walkFileTree(int64_t p, int64_t visitor) {
  if (p == 0 || visitor == 0) jc_throw_null();
  z_walk_visitor(p, visitor, 0, 0x7fffffff);
  return p;
}

int64_t jc_zipfs_walkFileTree_opts(int64_t p, int64_t optsSet, int32_t maxDepth, int64_t visitor) {
  (void)optsSet;
  if (p == 0 || visitor == 0) jc_throw_null();
  if (maxDepth < 0) {
    z_illegal("maxDepth is negative");
    return p;
  }
  z_walk_visitor(p, visitor, 0, maxDepth);
  return p;
}

/* --------------------------------------------------------- providers / FS */

static int64_t g_provider_file;
static int64_t g_provider_jar;

static int64_t z_new_provider(const char *cls, int32_t kind, const char *scheme) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/nio/file/spi/FileSystemProvider");
  jc_object *o = (jc_object *)jc_alloc(k);
  *(int64_t *)((char *)o + 8) = z_str(scheme);
  *(int32_t *)((char *)o + 16) = kind;
  return (int64_t)(intptr_t)o;
}

int64_t jc_zipfs_provider_default(void) {
  if (g_provider_file == 0)
    g_provider_file = z_new_provider("java/nio/file/spi/FileSystemProvider", 0, "file");
  return g_provider_file;
}

int64_t jc_zipfs_provider_jar(void) {
  if (g_provider_jar == 0)
    g_provider_jar = z_new_provider("jdk/nio/zipfs/ZipFileSystemProvider", 1, "jar");
  return g_provider_jar;
}

int64_t jc_zipfs_provider_for_fs(int64_t fs) {
  return jc_zipfs_fs_is_zip(fs) ? jc_zipfs_provider_jar() : jc_zipfs_provider_default();
}

static int32_t z_provider_kind(int64_t p) {
  if (p == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)p + 16);
}

int64_t jc_filesystems_getDefault(void) { return jc_filesystem_default(); }

int64_t jc_fsp_installed(void) {
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  jc_list_add(list, jc_zipfs_provider_default());
  jc_list_add(list, jc_zipfs_provider_jar());
  return list;
}

int64_t jc_fsp_getScheme(int64_t p) {
  if (p == 0) jc_throw_null();
  int64_t s = *(int64_t *)((char *)(intptr_t)p + 8);
  return s != 0 ? s : z_str("file");
}

static int64_t z_fs_from_uri_for_kind(int32_t kind, int64_t uri) {
  char *scheme = z_utf8(jc_uri_getScheme(uri));
  if (scheme == NULL) scheme = (char *)"";
  if (kind == 0) {
    if (strcmp(scheme, "file") != 0) z_mismatch();
    return jc_filesystem_default();
  }
  if (strcmp(scheme, "jar") != 0) z_mismatch();
  char *archive = z_jar_uri_archive(uri, NULL);
  char *abs = z_abs_host(archive);
  zfs *z = zf_find_open(abs);
  if (z == NULL) {
    z_fsnotfound(z_uri_string(uri));
    return 0;
  }
  return z->fs_obj;
}

int64_t jc_fsp_getFileSystem(int64_t p, int64_t uri) {
  return z_fs_from_uri_for_kind(z_provider_kind(p), uri);
}

int64_t jc_fsp_getPath(int64_t p, int64_t uri) {
  int32_t kind = z_provider_kind(p);
  if (kind == 0) {
    char *scheme = z_utf8(jc_uri_getScheme(uri));
    if (scheme == NULL || strcmp(scheme, "file") != 0) z_mismatch();
    return jc_paths_get_uri(uri);
  }
  char *scheme = z_utf8(jc_uri_getScheme(uri));
  if (scheme == NULL || strcmp(scheme, "jar") != 0) z_mismatch();
  char *inner = NULL;
  char *archive = z_jar_uri_archive(uri, &inner);
  char *abs = z_abs_host(archive);
  zfs *z = zf_find_open(abs);
  if (z == NULL) {
    z_fsnotfound(z_uri_string(uri));
    return 0;
  }
  if (inner == NULL) inner = (char *)"/";
  char *decoded = (char *)GC_MALLOC(strlen(inner) * 3 + 2);
  size_t outn = 0;
  for (const char *q = inner; *q; q++) {
    if (*q == '%' && q[1] && q[2]) {
      char hex[3] = {q[1], q[2], 0};
      char *end = NULL;
      long v = strtol(hex, &end, 16);
      if (end && *end == 0) {
        decoded[outn++] = (char)v;
        q += 2;
        continue;
      }
    }
    decoded[outn++] = *q;
  }
  decoded[outn] = 0;
  return z_new_path_cstr(z->fs_obj, decoded);
}

int64_t jc_fsp_newFileSystem_uri(int64_t p, int64_t uri, int64_t env) {
  if (z_provider_kind(p) == 0) {
    z_unsupported("file provider cannot create filesystems");
    return 0;
  }
  char *scheme = z_utf8(jc_uri_getScheme(uri));
  if (scheme == NULL || strcmp(scheme, "jar") != 0) z_mismatch();
  char *archive = z_jar_uri_archive(uri, NULL);
  return zf_create_fs_from_archive(archive, env);
}

int64_t jc_fsp_newFileSystem_uri_cl(int64_t p, int64_t uri, int64_t env, int64_t cl) {
  (void)cl;
  return jc_fsp_newFileSystem_uri(p, uri, env);
}

int64_t jc_fsp_newFileSystem_path(int64_t p, int64_t path, int64_t env) {
  if (z_provider_kind(p) == 0) {
    z_unsupported("file provider cannot create filesystems");
    return 0;
  }
  if (jc_zipfs_path_is_zip(path)) z_mismatch();
  char *archive = z_path_raw(path);
  return zf_create_fs_from_archive(archive, env);
}

int64_t jc_fsp_newFileSystem_path_cl(int64_t p, int64_t path, int64_t env, int64_t cl) {
  (void)cl;
  return jc_fsp_newFileSystem_path(p, path, env);
}

int64_t jc_filesystems_getFileSystem(int64_t uri) {
  char *scheme = z_utf8(jc_uri_getScheme(uri));
  if (scheme == NULL) scheme = (char *)"";
  if (strcmp(scheme, "file") == 0) return jc_filesystem_default();
  if (strcmp(scheme, "jar") == 0) return z_fs_from_uri_for_kind(1, uri);
  z_providernotfound(scheme);
  return 0;
}

int64_t jc_filesystems_newFileSystem_uri(int64_t uri, int64_t env) {
  char *scheme = z_utf8(jc_uri_getScheme(uri));
  if (scheme == NULL) scheme = (char *)"";
  if (strcmp(scheme, "jar") == 0) {
    char *archive = z_jar_uri_archive(uri, NULL);
    return zf_create_fs_from_archive(archive, env);
  }
  if (strcmp(scheme, "file") == 0) z_unsupported("file provider cannot create filesystems");
  z_providernotfound(scheme);
  return 0;
}

int64_t jc_filesystems_newFileSystem_uri_cl(int64_t uri, int64_t env, int64_t cl) {
  (void)cl;
  return jc_filesystems_newFileSystem_uri(uri, env);
}

int64_t jc_filesystems_newFileSystem_path(int64_t path, int64_t env) {
  if (jc_zipfs_path_is_zip(path)) z_mismatch();
  return zf_create_fs_from_archive(z_path_raw(path), env);
}

int64_t jc_filesystems_newFileSystem_path_cl(int64_t path, int64_t env, int64_t cl) {
  (void)cl;
  return jc_filesystems_newFileSystem_path(path, env);
}

int64_t jc_filesystems_newFileSystem_path0(int64_t path) {
  return jc_filesystems_newFileSystem_path(path, 0);
}

int64_t jc_filesystems_newFileSystem_path_cl0(int64_t path, int64_t cl) {
  (void)cl;
  return jc_filesystems_newFileSystem_path(path, 0);
}

int64_t jc_zipfs_path_from_uri(int64_t uri) {
  char *scheme = z_utf8(jc_uri_getScheme(uri));
  if (scheme == NULL || strcmp(scheme, "jar") != 0) {
    z_fsnotfound("URI scheme is not jar");
    return 0;
  }
  return jc_fsp_getPath(jc_zipfs_provider_jar(), uri);
}

/* DirectoryStream helpers. */
int64_t jc_new_directory_stream(int64_t list) {
  jc_class *k = jc_class_for_name("java/nio/file/DirectoryStream");
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  jc_object *o = (jc_object *)jc_alloc(k);
  *(int64_t *)((char *)o + 8) = list;
  return (int64_t)(intptr_t)o;
}

int64_t jc_directory_stream_iterator(int64_t ds) {
  if (ds == 0) jc_throw_null();
  int64_t list = *(int64_t *)((char *)(intptr_t)ds + 8);
  return jc_list_iterator(list);
}

void jc_directory_stream_close(int64_t ds) { (void)ds; }

int64_t jc_fsp_newDirectoryStream(int64_t p, int64_t path, int64_t filter) {
  (void)p;
  int64_t list;
  if (jc_zipfs_path_is_zip(path)) {
    list = z_list_paths(path);
  } else {
    list = jc_files_list_paths(path);
  }
  if (filter != 0) {
    int64_t filtered = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
    jc_list_init(filtered);
    jc_class *iface = jc_class_for_name("java/nio/file/DirectoryStream$Filter");
    void *accept = jc_itab_lookup_opt(jc_class_of(filter), iface, "accept",
                                      "(Ljava/lang/Object;)Z");
    if (accept == NULL) z_unsupported("DirectoryStream filter is not implemented");
    int32_t n = jc_list_size(list);
    for (int32_t i = 0; i < n; i++) {
      int64_t item = jc_list_get(list, i);
      if (((int32_t (*)(int64_t, int64_t))accept)(filter, item))
        jc_list_add(filtered, item);
    }
    list = filtered;
  }
  return jc_new_directory_stream(list);
}

int64_t jc_fsp_newInputStream(int64_t p, int64_t path, int64_t opts) {
  (void)p;
  return jc_files_newInputStream(path, opts);
}
int64_t jc_fsp_newOutputStream(int64_t p, int64_t path, int64_t opts) {
  (void)p;
  return jc_files_newOutputStream(path, opts);
}
int64_t jc_fsp_newByteChannel(int64_t p, int64_t path, int64_t opts, int64_t attrs) {
  (void)p; (void)attrs;
  return jc_sbc_open(path, opts);
}
int64_t jc_files_newByteChannel(int64_t path, int64_t opts, int64_t attrs) {
  return jc_fsp_newByteChannel(0, path, opts, attrs);
}
int64_t jc_fsp_createDirectory(int64_t p, int64_t path, int64_t attrs) {
  (void)p;
  return jc_files_createDirectory(path, attrs);
}
int64_t jc_fsp_createSymbolicLink(int64_t p, int64_t link, int64_t target, int64_t attrs) {
  (void)p;
  return jc_files_createSymbolicLink(link, target, attrs);
}
int64_t jc_fsp_createLink(int64_t p, int64_t link, int64_t existing) {
  (void)p;
  return jc_files_createLink(link, existing);
}
void jc_fsp_delete(int64_t p, int64_t path) {
  (void)p;
  jc_files_delete(path);
}
int32_t jc_fsp_deleteIfExists(int64_t p, int64_t path) {
  (void)p;
  return jc_files_deleteIfExists(path);
}
int64_t jc_fsp_readSymbolicLink(int64_t p, int64_t path) {
  (void)p;
  return jc_files_readSymbolicLink(path);
}
void jc_fsp_copy(int64_t p, int64_t from, int64_t to, int64_t opts) {
  (void)p;
  jc_files_copy(from, to, opts);
}
void jc_fsp_move(int64_t p, int64_t from, int64_t to, int64_t opts) {
  (void)p;
  jc_files_move(from, to, opts);
}
int32_t jc_fsp_isSameFile(int64_t p, int64_t a, int64_t b) {
  (void)p;
  return jc_files_isSameFile(a, b);
}
int32_t jc_fsp_isHidden(int64_t p, int64_t path) {
  (void)p;
  return jc_files_isHidden(path);
}
int64_t jc_fsp_getFileStore(int64_t p, int64_t path) {
  (void)p;
  if (jc_zipfs_path_is_zip(path)) {
    zfs *z = NULL;
    zf_node_for(path, &z, 1);
    return z_new_filestore(z->archive, "zipfs");
  }
  return z_new_filestore(z_path_raw(path), "basic");
}
void jc_fsp_checkAccess(int64_t p, int64_t path, int64_t modes) {
  (void)p;
  if (!jc_files_exists(path, 0)) z_nofile(jc_zipfs_path_is_zip(path) ? z_path_raw(path) : "path");
  if (modes == 0) return;
  jc_array *a = (jc_array *)(intptr_t)modes;
  for (int32_t i = 0; i < a->length; i++) {
    int64_t m = *(int64_t *)(a->data + (size_t)i * 8);
    if (m == 0) continue;
    int32_t ord = jc_fs_opt_ordinal(m);
    int ok = 1;
    if (ord == 0) ok = jc_files_isReadable(path);
    else if (ord == 1) ok = jc_files_isWritable(path);
    else if (ord == 2) ok = jc_files_isExecutable(path);
    if (!ok) z_security("Access denied");
  }
}
int64_t jc_fsp_getFileAttributeView(int64_t p, int64_t path, int64_t typeClass, int64_t opts) {
  (void)p;
  return jc_files_getFileAttributeView(path, typeClass, opts);
}
int64_t jc_fsp_readAttributes_type(int64_t p, int64_t path, int64_t typeClass, int64_t opts) {
  (void)p;
  return jc_files_readAttributes(path, typeClass, opts);
}
int64_t jc_fsp_readAttributes_str(int64_t p, int64_t path, int64_t attr, int64_t opts) {
  (void)p;
  return jc_files_readAttributesMap(path, attr, opts);
}
int64_t jc_fsp_setAttribute(int64_t p, int64_t path, int64_t attr, int64_t value, int64_t opts) {
  (void)p;
  return jc_files_setAttribute(path, attr, value, opts);
}
int32_t jc_fsp_exists(int64_t p, int64_t path, int64_t opts) {
  (void)p;
  return jc_files_exists(path, opts);
}

/* FileStore accessors. */
int64_t jc_filestore_name(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}
int64_t jc_filestore_type(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 16);
}
int32_t jc_filestore_isReadOnly(int64_t o) { (void)o; return 0; }

int64_t jc_zipfs_fs_toString(int64_t fs) {
  zfs *z = zfs_of(fs);
  if (z == NULL) return z_str("");
  return z_str(z->archive);
}

/* Needed by jc_fs.c for paths created lazily without an FS pointer. */
int64_t jc_zipfs_is_zip_fs(int64_t fs) { return jc_zipfs_fs_is_zip(fs); }

/* --------------------------------------------------- SeekableByteChannel */

typedef struct zchan {
  int32_t kind; /* 0 host file, 1 zip entry */
  int32_t open;
  int32_t append;
  int32_t read;
  int32_t write;
  FILE *fp;
  zfs *z;
  char *key;
  int64_t pos;
} zchan;

typedef struct zsbc_opts {
  int32_t read, write, append, trunc, create, create_new;
} zsbc_opts;

static void zsbc_add_opt(zsbc_opts *o, int64_t v) {
  if (v == 0) return;
  int32_t ord = jc_fs_opt_ordinal(v);
  if (ord == 0) o->read = 1;
  else if (ord == 1) o->write = 1;
  else if (ord == 2) { o->append = 1; o->write = 1; }
  else if (ord == 3) o->trunc = 1;
  else if (ord == 4) o->create = 1;
  else if (ord == 5) { o->create_new = 1; o->create = 1; }
}

static void zsbc_parse_opts(int64_t opts, zsbc_opts *o) {
  memset(o, 0, sizeof *o);
  if (opts != 0) {
    jc_class *k = jc_class_of(opts);
    if (k != NULL && k->name[0] == '[') {
      jc_array *a = (jc_array *)(intptr_t)opts;
      for (int32_t i = 0; i < a->length; i++) {
        int64_t v = *(int64_t *)(a->data + (size_t)i * 8);
        zsbc_add_opt(o, v);
      }
    } else {
      int64_t it = 0;
      if (k != NULL && strstr(k->name, "Set") != NULL) it = jc_set_iterator(opts);
      while (it != 0 && jc_iter_hasNext(it)) zsbc_add_opt(o, jc_iter_next(it));
    }
  }
  if (!o->read && !o->write) o->read = 1;
}

static zchan *zchan_of(int64_t o) {
  if (o == 0) jc_throw_null();
  zchan *c = *(zchan **)((char *)(intptr_t)o + 8);
  if (c == NULL) z_io("Stream closed");
  return c;
}

static void zchan_check(zchan *c) {
  if (c == NULL || !c->open) z_io("Stream closed");
}

int64_t jc_sbc_open(int64_t path, int64_t opts) {
  if (path == 0) jc_throw_null();
  zsbc_opts o;
  zsbc_parse_opts(opts, &o);
  if (o.append && o.trunc) z_illegal("APPEND + TRUNCATE_EXISTING not allowed");
  zchan *c = (zchan *)GC_MALLOC(sizeof(zchan));
  memset(c, 0, sizeof *c);
  c->open = 1;
  c->read = o.read;
  c->write = o.write;
  c->append = o.append;
  if (jc_zipfs_path_is_zip(path)) {
    c->read = 1;
    zfs *z = NULL;
    znode *n = zf_node_for(path, &z, 0);
    char *key = z_path_key(path);
    if (n != NULL) {
      if (n->is_dir) z_io("Is a directory");
      if (o.create_new) z_exists(z_path_raw(path));
      /* jdk.zipfs replaces an existing entry on any write open except APPEND. */
      if (o.write && !o.append) {
        n->len = 0;
        n->data = NULL;
        n->mtime = z_now_ms();
      }
      c->pos = o.append ? n->len : 0;
    } else {
      if (o.create_new || !o.create) {
        if (o.create_new && o.write) {
          zf_require_parent_dir(z, key, z_path_raw(path));
          n = zf_add(z, key, 0);
        } else if (o.read && !o.write) {
          z_nofile(z_path_raw(path));
        } else {
          z_nofile(z_path_raw(path));
        }
      } else {
        zf_require_parent_dir(z, key, z_path_raw(path));
        n = zf_add(z, key, 0);
      }
      c->pos = 0;
    }
    c->kind = 1;
    c->z = z;
    c->key = key;
  } else {
    char *host = z_path_raw(path);
    struct stat st;
    int exists = stat(host, &st) == 0;
    if (exists && S_ISDIR(st.st_mode)) z_io("Is a directory");
    if (o.create_new && exists) z_exists(host);
    if (!exists && !o.create) z_nofile(host);
    int need_trunc = o.trunc && o.write;
    const char *mode;
    if (o.write || o.append) {
      if (!exists || need_trunc || (o.create && !exists)) mode = "w+b";
      else if (o.append) mode = "a+b";
      else mode = "r+b";
    } else {
      mode = "rb";
    }
    FILE *fp = jc_sys_fopen(host, mode);
    if (fp == NULL) {
      if (!exists) z_nofile(host);
      z_io("Cannot open file");
    }
    c->kind = 0;
    c->fp = fp;
    if (o.append) {
      fseek(fp, 0, SEEK_END);
      c->pos = ftell(fp);
    } else {
      c->pos = 0;
    }
  }
  jc_class *k = jc_class_for_name("jc/MemChannel");
  if (k == NULL) k = jc_class_for_name("java/nio/channels/SeekableByteChannel");
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  jc_object *obj = (jc_object *)jc_alloc(k);
  *(zchan **)((char *)obj + 8) = c;
  return (int64_t)(intptr_t)obj;
}

int32_t jc_sbc_read(int64_t o, int64_t bb) {
  if (bb == 0) jc_throw_null();
  zchan *c = zchan_of(o);
  zchan_check(c);
  if (!c->read) z_io("Non-readable channel");
  int32_t max = 0;
  uint8_t *dst = (uint8_t *)jc_bb_write_ptr(bb, &max);
  if (max <= 0) return 0;
  if (c->kind == 1) {
    zfs_check_open(c->z);
    znode *n = zf_find(c->z, c->key);
    if (n == NULL) z_nofile(c->key);
    int64_t avail = (int64_t)n->len - c->pos;
    int32_t k = avail <= 0 ? 0 : (avail < max ? (int32_t)avail : max);
    if (k <= 0) return -1;
    memcpy(dst, n->data + c->pos, (size_t)k);
    c->pos += k;
    jc_bb_commit_write(bb, k);
    return k;
  }
  if (fseek(c->fp, (long)c->pos, SEEK_SET) != 0) z_io("seek failed");
  size_t got = fread(dst, 1, (size_t)max, c->fp);
  if (got == 0) return feof(c->fp) ? -1 : 0;
  c->pos += (int64_t)got;
  jc_bb_commit_write(bb, (int32_t)got);
  return (int32_t)got;
}

int32_t jc_sbc_write(int64_t o, int64_t bb) {
  if (bb == 0) jc_throw_null();
  zchan *c = zchan_of(o);
  zchan_check(c);
  if (!c->write) z_io("Non-writable channel");
  int32_t max = 0;
  uint8_t *src = (uint8_t *)jc_bb_read_ptr(bb, &max);
  if (max <= 0) return 0;
  if (c->kind == 1) {
    zfs_check_open(c->z);
    znode *n = zf_find(c->z, c->key);
    if (n == NULL) z_nofile(c->key);
    if (n->is_dir) z_io("Is a directory");
    if (c->append) c->pos = n->len;
    int64_t end = c->pos + max;
    if (end > n->len) {
      uint8_t *data = (uint8_t *)GC_MALLOC((size_t)end + 1);
      if (n->len > 0 && n->data) memcpy(data, n->data, (size_t)n->len);
      if (end > n->len) memset(data + n->len, 0, (size_t)(end - n->len));
      n->data = data;
      n->len = (int32_t)end;
    }
    memcpy(n->data + c->pos, src, (size_t)max);
    c->pos += max;
    n->mtime = z_now_ms();
    jc_bb_commit_write(bb, max);
    return max;
  }
  if (c->append) {
    fseek(c->fp, 0, SEEK_END);
    c->pos = ftell(c->fp);
  } else if (fseek(c->fp, (long)c->pos, SEEK_SET) != 0) {
    z_io("seek failed");
  }
  size_t put = fwrite(src, 1, (size_t)max, c->fp);
  fflush(c->fp);
  c->pos += (int64_t)put;
  jc_bb_commit_write(bb, (int32_t)put);
  return (int32_t)put;
}

int64_t jc_sbc_position(int64_t o) {
  zchan *c = zchan_of(o);
  zchan_check(c);
  return c->pos;
}

int64_t jc_sbc_position_set(int64_t o, int64_t pos) {
  zchan *c = zchan_of(o);
  zchan_check(c);
  if (pos < 0) z_illegal("negative position");
  c->pos = pos;
  return o;
}

int64_t jc_sbc_size(int64_t o) {
  zchan *c = zchan_of(o);
  zchan_check(c);
  if (c->kind == 1) {
    zfs_check_open(c->z);
    znode *n = zf_find(c->z, c->key);
    if (n == NULL) z_nofile(c->key);
    return n->is_dir ? 0 : n->len;
  }
  long cur = ftell(c->fp);
  fseek(c->fp, 0, SEEK_END);
  long end = ftell(c->fp);
  fseek(c->fp, cur, SEEK_SET);
  return (int64_t)end;
}

int64_t jc_sbc_truncate(int64_t o, int64_t size) {
  zchan *c = zchan_of(o);
  zchan_check(c);
  if (size < 0) z_illegal("negative size");
  if (c->kind == 1) {
    z_unsupported("truncate is not supported by the zip filesystem channel");
    return o;
  }
  fflush(c->fp);
#ifdef _WIN32
  if (_chsize_s(_fileno(c->fp), (long long)size) != 0) z_io("truncate failed");
#else
  if (ftruncate(fileno(c->fp), (off_t)size) != 0) z_io("truncate failed");
#endif
  if (c->pos > size) c->pos = size;
  return o;
}

int32_t jc_sbc_isOpen(int64_t o) {
  zchan *c = zchan_of(o);
  return c != NULL && c->open;
}

void jc_sbc_close(int64_t o) {
  if (o == 0) return;
  zchan *c = *(zchan **)((char *)(intptr_t)o + 8);
  if (c == NULL || !c->open) return;
  c->open = 0;
  if (c->kind == 0 && c->fp != NULL) {
    fclose(c->fp);
    c->fp = NULL;
  }
}
