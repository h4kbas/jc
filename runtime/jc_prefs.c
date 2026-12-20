/* java.util.prefs: preference trees with XML file backing, system and user
   roots, node/preference change listeners, and flush/sync semantics. */
#include "jc.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#ifndef _WIN32
#include <dirent.h>
#include <unistd.h>
#else
#include <direct.h>
#include <io.h>
#define mkdir(p, m) _mkdir(p)
#define rmdir(p) _rmdir(p)
#endif

#ifndef S_ISDIR
#define S_ISDIR(m) (((m) & S_IFMT) == S_IFDIR)
#endif

#define PREF_MAX_NAME 80
#define PREF_MAX_KEY 80
#define PREF_MAX_VALUE 8192

/* --------------------------------------------------------------- helpers */

static int64_t pstr_new(const char *b, int32_t n) { return jc_string_from_utf8(b, n); }
static int64_t pstr_cstr(const char *s) { return pstr_new(s ? s : "", s ? (int32_t)strlen(s) : 0); }

static char *pdup(const char *s) {
  if (!s) return NULL;
  size_t n = strlen(s);
  char *p = (char *)GC_MALLOC(n + 1);
  memcpy(p, s, n + 1);
  return p;
}

static char *pdup_n(const char *s, size_t n) {
  char *p = (char *)GC_MALLOC(n + 1);
  if (n) memcpy(p, s, n);
  p[n] = 0;
  return p;
}

static char *p_to_utf8(int64_t s) {
  if (s == 0) return NULL;
  jc_string *str = (jc_string *)(intptr_t)s;
  char *out = (char *)GC_MALLOC((size_t)str->length * 3 + 1);
  size_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c < 0x80) {
      out[n++] = (char)c;
    } else if (c < 0x800) {
      out[n++] = (char)(0xC0 | (c >> 6));
      out[n++] = (char)(0x80 | (c & 0x3F));
    } else {
      out[n++] = (char)(0xE0 | (c >> 12));
      out[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
      out[n++] = (char)(0x80 | (c & 0x3F));
    }
  }
  out[n] = 0;
  return out;
}

static void prefs_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg ? msg : "");
}

static int64_t prefs_new_obj(const char *name) {
  jc_class *k = jc_class_for_name(name);
  if (k == NULL) return 0;
  return (int64_t)(intptr_t)jc_alloc(k);
}

static int prefs_str_len(int64_t s) {
  if (s == 0) return 0;
  return ((jc_string *)(intptr_t)s)->length;
}

/* --------------------------------------------------------------- buffers */

typedef struct pbuf {
  char *p;
  size_t len, cap;
} pbuf;

static void pb_reserve(pbuf *b, size_t extra) {
  if (b->len + extra + 1 <= b->cap) return;
  size_t cap = b->cap ? b->cap : 256;
  while (cap < b->len + extra + 1) cap *= 2;
  char *np = (char *)GC_MALLOC(cap);
  if (b->p && b->len) memcpy(np, b->p, b->len);
  b->p = np;
  b->cap = cap;
}

static void pb_put(pbuf *b, const char *s, size_t n) {
  if (n == 0) return;
  pb_reserve(b, n);
  memcpy(b->p + b->len, s, n);
  b->len += n;
  b->p[b->len] = 0;
}

static void pb_puts(pbuf *b, const char *s) { pb_put(b, s ? s : "", s ? strlen(s) : 0); }
static void pb_putc(pbuf *b, char c) { pb_put(b, &c, 1); }

static void pb_escape(pbuf *b, const char *s) {
  if (!s) return;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    switch (*p) {
      case '&': pb_puts(b, "&amp;"); break;
      case '<': pb_puts(b, "&lt;"); break;
      case '>': pb_puts(b, "&gt;"); break;
      case '"': pb_puts(b, "&quot;"); break;
      case '\'': pb_puts(b, "&apos;"); break;
      default: pb_putc(b, (char)*p); break;
    }
  }
}

static void pb_utf8_cp(pbuf *b, uint32_t cp) {
  char tmp[4];
  int n = 0;
  if (cp < 0x80) {
    tmp[n++] = (char)cp;
  } else if (cp < 0x800) {
    tmp[n++] = (char)(0xC0 | (cp >> 6));
    tmp[n++] = (char)(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    tmp[n++] = (char)(0xE0 | (cp >> 12));
    tmp[n++] = (char)(0x80 | ((cp >> 6) & 0x3F));
    tmp[n++] = (char)(0x80 | (cp & 0x3F));
  } else {
    tmp[n++] = (char)(0xF0 | (cp >> 18));
    tmp[n++] = (char)(0x80 | ((cp >> 12) & 0x3F));
    tmp[n++] = (char)(0x80 | ((cp >> 6) & 0x3F));
    tmp[n++] = (char)(0x80 | (cp & 0x3F));
  }
  pb_put(b, tmp, (size_t)n);
}

/* --------------------------------------------------------- XML tokenizer */

typedef struct xp {
  const char *s;
  size_t len, pos;
} xp;

/* Returns malloc/GC string containing tag body without < > or NULL at EOF.
   trailing '/' for self-closing tags is stripped and reported via selfclose. */
static char *xp_next_tag(xp *p, int *closing, int *selfclose) {
  *closing = 0;
  *selfclose = 0;
  while (p->pos < p->len) {
    const char *lt = (const char *)memchr(p->s + p->pos, '<', p->len - p->pos);
    if (!lt) { p->pos = p->len; return NULL; }
    size_t start = (size_t)(lt - p->s) + 1;
    if (start >= p->len) { p->pos = p->len; return NULL; }
    if (p->s[start] == '?') {
      const char *e = (const char *)memchr(p->s + start, '>', p->len - start);
      if (!e) { p->pos = p->len; return NULL; }
      p->pos = (size_t)(e - p->s) + 1;
      continue;
    }
    if (p->s[start] == '!') {
      if (start + 2 < p->len && p->s[start + 1] == '-' && p->s[start + 2] == '-') {
        const char *e = strstr(p->s + start + 3, "-->");
        if (!e) { p->pos = p->len; return NULL; }
        p->pos = (size_t)(e - p->s) + 3;
        continue;
      }
      /* DOCTYPE or other declaration; simple scan to matching '>' */
      const char *e = (const char *)memchr(p->s + start, '>', p->len - start);
      if (!e) { p->pos = p->len; return NULL; }
      p->pos = (size_t)(e - p->s) + 1;
      continue;
    }
    const char *gt = NULL;
    char quote = 0;
    for (size_t i = start; i < p->len; i++) {
      char c = p->s[i];
      if (quote) {
        if (c == quote) quote = 0;
      } else if (c == '"' || c == '\'') {
        quote = c;
      } else if (c == '>') {
        gt = p->s + i;
        break;
      }
    }
    if (!gt) { p->pos = p->len; return NULL; }
    size_t end = (size_t)(gt - p->s);
    p->pos = end + 1;
    size_t a = start, b = end;
    while (a < b && isspace((unsigned char)p->s[a])) a++;
    while (b > a && isspace((unsigned char)p->s[b - 1])) b--;
    if (a < b && p->s[a] == '/') { *closing = 1; a++; }
    if (b > a && p->s[b - 1] == '/') { *selfclose = 1; b--; }
    while (b > a && isspace((unsigned char)p->s[b - 1])) b--;
    while (a < b && isspace((unsigned char)p->s[a])) a++;
    return pdup_n(p->s + a, b - a);
  }
  return NULL;
}

static char *xml_unescape(const char *s, size_t n) {
  pbuf b;
  memset(&b, 0, sizeof b);
  for (size_t i = 0; i < n; i++) {
    if (s[i] != '&') { pb_putc(&b, s[i]); continue; }
    size_t semi = i + 1;
    while (semi < n && s[semi] != ';' && semi - i < 16) semi++;
    if (semi >= n || s[semi] != ';') { pb_putc(&b, s[i]); continue; }
    size_t elen = semi - i - 1;
    const char *ent = s + i + 1;
    uint32_t cp = 0;
    int have = 0;
    if (elen == 3 && memcmp(ent, "amp", 3) == 0) { cp = '&'; have = 1; }
    else if (elen == 2 && memcmp(ent, "lt", 2) == 0) { cp = '<'; have = 1; }
    else if (elen == 2 && memcmp(ent, "gt", 2) == 0) { cp = '>'; have = 1; }
    else if (elen == 4 && memcmp(ent, "quot", 4) == 0) { cp = '"'; have = 1; }
    else if (elen == 4 && memcmp(ent, "apos", 4) == 0) { cp = '\''; have = 1; }
    else if (elen >= 2 && ent[0] == '#') {
      char tmp[16];
      if (elen - 1 < sizeof tmp) {
        memcpy(tmp, ent + 1, elen - 1);
        tmp[elen - 1] = 0;
        if (tmp[0] == 'x' || tmp[0] == 'X') cp = (uint32_t)strtoul(tmp + 1, NULL, 16);
        else cp = (uint32_t)strtoul(tmp, NULL, 10);
        have = 1;
      }
    }
    if (have) { pb_utf8_cp(&b, cp); i = semi; }
    else pb_putc(&b, s[i]);
  }
  if (!b.p) return pdup("");
  b.p[b.len] = 0;
  return b.p;
}

static int tag_name_is(const char *tag, const char *name) {
  if (!tag) return 0;
  size_t n = strlen(name);
  if (strncmp(tag, name, n) != 0) return 0;
  char c = tag[n];
  return c == 0 || isspace((unsigned char)c);
}

static char *xml_attr(const char *tag, const char *want) {
  if (!tag) return NULL;
  size_t wantLen = strlen(want);
  const char *p = tag;
  while (*p && !isspace((unsigned char)*p)) p++;
  while (*p) {
    while (*p && isspace((unsigned char)*p)) p++;
    if (!*p) break;
    const char *ns = p;
    while (*p && !isspace((unsigned char)*p) && *p != '=') p++;
    size_t nl = (size_t)(p - ns);
    while (*p && isspace((unsigned char)*p)) p++;
    if (*p != '=') break;
    p++;
    while (*p && isspace((unsigned char)*p)) p++;
    if (*p != '"' && *p != '\'') break;
    char q = *p++;
    const char *vs = p;
    while (*p && *p != q) p++;
    const char *ve = p;
    if (*p == q) p++;
    if (nl == wantLen && strncmp(ns, want, nl) == 0)
      return xml_unescape(vs, (size_t)(ve - vs));
  }
  return NULL;
}

/* ----------------------------------------------------------- node state */

typedef struct prefs_entry {
  char *key;
  char *val;
} prefs_entry;

typedef struct prefs_node {
  struct prefs_node *next;
  int is_system;
  int removed;
  char *path;
  int64_t obj;
  prefs_entry *entries;
  int nentries, capentries;
  int64_t *pcl;
  int npcl, cappcl;
  int64_t *ncl;
  int nncl, capncl;
} prefs_node;

static prefs_node *g_nodes;
static char *g_user_base;
static char *g_system_base;
static prefs_node *g_user_root;
static prefs_node *g_system_root;

static char *prefs_default_base(int is_system) {
  int64_t v = jc_system_getProperty(pstr_cstr(is_system ? "java.util.prefs.systemRoot"
                                                         : "java.util.prefs.userRoot"));
  char *p = v ? p_to_utf8(v) : NULL;
  if (!p || !p[0]) {
    if (is_system) {
      p = pdup("/etc/.java/.systemPrefs");
    } else {
      int64_t hv = jc_system_getProperty(pstr_cstr("user.home"));
      char *home = hv ? p_to_utf8(hv) : NULL;
      if (!home || !home[0]) {
        const char *env = getenv("HOME");
        home = pdup(env && env[0] ? env : ".");
      }
      size_t n = strlen(home) + 32;
      p = (char *)GC_MALLOC(n);
      snprintf(p, n, "%s/.java/.userPrefs", home);
    }
  }
  size_t n = strlen(p);
  while (n > 1 && p[n - 1] == '/') p[--n] = 0;
  return p;
}

static void prefs_bases(void) {
  if (!g_user_base) g_user_base = prefs_default_base(0);
  if (!g_system_base) g_system_base = prefs_default_base(1);
}

static char *prefs_join_path(const char *a, const char *b) {
  size_t na = strlen(a), nb = strlen(b);
  char *out = (char *)GC_MALLOC(na + nb + 2);
  memcpy(out, a, na);
  memcpy(out + na, b, nb + 1);
  return out;
}

static char *prefs_node_dir(prefs_node *n) {
  prefs_bases();
  const char *base = n->is_system ? g_system_base : g_user_base;
  if (strcmp(n->path, "/") == 0) return pdup(base);
  return prefs_join_path(base, n->path);
}

static char *prefs_node_file(prefs_node *n) {
  char *dir = prefs_node_dir(n);
  return prefs_join_path(dir, "/prefs.xml");
}

static int prefs_is_dir(const char *path) {
  struct stat st;
  if (stat(path, &st) != 0) return 0;
  return S_ISDIR(st.st_mode) ? 1 : 0;
}

static int prefs_mkdir_one(const char *p) {
  if (mkdir(p, 0777) == 0 || errno == EEXIST) return 0;
  if (prefs_is_dir(p)) return 0;
  return -1;
}

static int prefs_mkdirs(const char *path) {
  char *tmp = pdup(path);
  size_t len = strlen(tmp);
  for (size_t i = 1; i < len; i++) {
    if (tmp[i] != '/') continue;
    tmp[i] = 0;
    if (tmp[0] && prefs_mkdir_one(tmp) != 0) { return -1; }
    tmp[i] = '/';
  }
  if (len && prefs_mkdir_one(tmp) != 0) return -1;
  return 0;
}

static prefs_node *prefs_find_node(int is_system, const char *path) {
  for (prefs_node *n = g_nodes; n; n = n->next) {
    if (!n->removed && n->is_system == is_system && strcmp(n->path, path) == 0) return n;
  }
  return NULL;
}

static int prefs_entries_find(prefs_node *n, const char *key) {
  for (int i = 0; i < n->nentries; i++) {
    if (strcmp(n->entries[i].key, key) == 0) return i;
  }
  return -1;
}

static void prefs_entry_append(prefs_node *n, char *key, char *val) {
  if (n->nentries == n->capentries) {
    int cap = n->capentries ? n->capentries * 2 : 8;
    prefs_entry *ne = (prefs_entry *)GC_MALLOC(sizeof(prefs_entry) * (size_t)cap);
    if (n->nentries) memcpy(ne, n->entries, sizeof(prefs_entry) * (size_t)n->nentries);
    n->entries = ne;
    n->capentries = cap;
  }
  n->entries[n->nentries].key = pdup(key);
  n->entries[n->nentries].val = pdup(val);
  n->nentries++;
}

static void prefs_set_raw(prefs_node *n, const char *key, const char *val) {
  int idx = prefs_entries_find(n, key);
  if (idx >= 0) { n->entries[idx].val = pdup(val); return; }
  prefs_entry_append(n, (char *)key, (char *)val);
}

static char *prefs_get_raw(prefs_node *n, const char *key) {
  int idx = prefs_entries_find(n, key);
  return idx >= 0 ? n->entries[idx].val : NULL;
}

static int prefs_remove_raw(prefs_node *n, const char *key) {
  int idx = prefs_entries_find(n, key);
  if (idx < 0) return 0;
  for (int i = idx + 1; i < n->nentries; i++) n->entries[i - 1] = n->entries[i];
  n->nentries--;
  return 1;
}

static void prefs_clear_entries(prefs_node *n) {
  n->nentries = 0;
}

static int prefs_load_file(prefs_node *n, int replace);

static prefs_node *prefs_make_node(int is_system, const char *path) {
  prefs_node *n = (prefs_node *)GC_MALLOC(sizeof(prefs_node));
  memset(n, 0, sizeof *n);
  n->is_system = is_system;
  n->path = pdup(path);
  n->obj = prefs_new_obj("java/util/prefs/Preferences");
  if (n->obj) *(prefs_node **)((char *)(intptr_t)n->obj + 8) = n;
  n->next = g_nodes;
  g_nodes = n;
  prefs_load_file(n, 0);
  return n;
}

static prefs_node *prefs_root_node(int is_system) {
  prefs_bases();
  if (is_system) {
    if (!g_system_root) g_system_root = prefs_make_node(1, "/");
    return g_system_root;
  }
  if (!g_user_root) g_user_root = prefs_make_node(0, "/");
  return g_user_root;
}

/* ------------------------------------------------------------- listeners */

static void prefs_add_ref(int64_t **arr, int *count, int *cap, int64_t v) {
  if (*count == *cap) {
    int nc = *cap ? *cap * 2 : 4;
    int64_t *na = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)nc);
    if (*count) memcpy(na, *arr, sizeof(int64_t) * (size_t)*count);
    *arr = na;
    *cap = nc;
  }
  (*arr)[(*count)++] = v;
}

static void prefs_remove_ref(int64_t *arr, int *count, int64_t v) {
  int k = 0;
  for (int i = 0; i < *count; i++) {
    if (arr[i] != v) arr[k++] = arr[i];
  }
  *count = k;
}

static void prefs_call_listener(int64_t listener, const char *iface, const char *method,
                                const char *desc, int64_t evt) {
  if (!listener) return;
  jc_class *ik = jc_class_for_name(iface);
  if (!ik) return;
  void *fn = jc_itab_lookup_opt(jc_class_of(listener), ik, method, desc);
  if (!fn) fn = jc_reflect_method_fn(jc_class_of(listener), method, desc);
  if (!fn) return;
  ((void (*)(int64_t, int64_t))fn)(listener, evt);
}

static int64_t prefs_make_pce(int64_t node, int64_t key, int64_t newval) {
  int64_t e = prefs_new_obj("java/util/prefs/PreferenceChangeEvent");
  if (!e) return 0;
  *(int64_t *)((char *)(intptr_t)e + 8) = node;
  *(int64_t *)((char *)(intptr_t)e + 16) = key;
  *(int64_t *)((char *)(intptr_t)e + 24) = newval;
  return e;
}

static int64_t prefs_make_nce(int64_t parent, int64_t child) {
  int64_t e = prefs_new_obj("java/util/prefs/NodeChangeEvent");
  if (!e) return 0;
  *(int64_t *)((char *)(intptr_t)e + 8) = parent;
  *(int64_t *)((char *)(intptr_t)e + 16) = child;
  return e;
}

static void prefs_fire_pcl(prefs_node *n, int64_t key, int64_t newval) {
  if (n->npcl <= 0) return;
  int count = n->npcl;
  int64_t *ls = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)count);
  memcpy(ls, n->pcl, sizeof(int64_t) * (size_t)count);
  int64_t evt = prefs_make_pce(n->obj, key, newval);
  for (int i = 0; i < count; i++) {
    prefs_call_listener(ls[i], "java/util/prefs/PreferenceChangeListener",
                        "preferenceChange",
                        "(Ljava/util/prefs/PreferenceChangeEvent;)V", evt);
  }
}

static void prefs_fire_ncl(prefs_node *parent, prefs_node *child, int added) {
  if (!parent || parent->nncl <= 0) return;
  int count = parent->nncl;
  int64_t *ls = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)count);
  memcpy(ls, parent->ncl, sizeof(int64_t) * (size_t)count);
  int64_t evt = prefs_make_nce(parent->obj, child->obj);
  for (int i = 0; i < count; i++) {
    prefs_call_listener(ls[i], "java/util/prefs/NodeChangeListener",
                        added ? "childAdded" : "childRemoved",
                        "(Ljava/util/prefs/NodeChangeEvent;)V", evt);
  }
}

/* -------------------------------------------------------- path handling */

static void prefs_validate_segment(const char *s, size_t n) {
  if (n == 0) prefs_throw("java/lang/IllegalArgumentException", "Empty path component");
  if (n > PREF_MAX_NAME) prefs_throw("java/lang/IllegalArgumentException", "Node name too long");
  if ((n == 1 && s[0] == '.') || (n == 2 && s[0] == '.' && s[1] == '.'))
    prefs_throw("java/lang/IllegalArgumentException", "Invalid node name");
  for (size_t i = 0; i < n; i++) {
    if ((unsigned char)s[i] < 0x20)
      prefs_throw("java/lang/IllegalArgumentException", "Invalid node name");
  }
}

static char *prefs_canonical_path(prefs_node *cur, const char *path) {
  if (!path || !path[0]) {
    prefs_throw("java/lang/IllegalArgumentException", "Invalid path");
    return NULL;
  }
  size_t maxlen = strlen(cur->path) + strlen(path) + 3;
  char *out = (char *)GC_MALLOC(maxlen);
  size_t olen = 0;
  const char *p;
  if (path[0] == '/') {
    if (strcmp(path, "/") == 0) { out[0] = '/'; out[1] = 0; return out; }
    out[olen++] = '/';
    p = path + 1;
  } else {
    const char *base = cur->path;
    size_t bl = strlen(base);
    memcpy(out, base, bl);
    olen = bl;
    if (!(olen == 1 && out[0] == '/')) out[olen++] = '/';
    p = path;
  }
  while (*p) {
    const char *slash = strchr(p, '/');
    size_t n = slash ? (size_t)(slash - p) : strlen(p);
    prefs_validate_segment(p, n);
    memcpy(out + olen, p, n);
    olen += n;
    if (slash) {
      if (slash[1] == 0) {
        prefs_throw("java/lang/IllegalArgumentException", "Invalid path");
        return NULL;
      }
      out[olen++] = '/';
      p = slash + 1;
    } else {
      p += n;
    }
  }
  out[olen] = 0;
  return out;
}

static char *prefs_parent_path(const char *path) {
  if (!path || strcmp(path, "/") == 0) return NULL;
  const char *slash = strrchr(path, '/');
  if (!slash) return pdup("/");
  if (slash == path) return pdup("/");
  return pdup_n(path, (size_t)(slash - path));
}

static const char *prefs_node_name(const char *path) {
  if (strcmp(path, "/") == 0) return "";
  const char *slash = strrchr(path, '/');
  return slash ? slash + 1 : path;
}

static prefs_node *prefs_get_node(int is_system, const char *path) {
  prefs_node *n = prefs_find_node(is_system, path);
  if (n) return n;
  return prefs_make_node(is_system, path);
}

static prefs_node *prefs_ensure_path(prefs_node *start, const char *path, int notify) {
  prefs_node *root = prefs_root_node(start->is_system);
  char *canon = prefs_canonical_path(start, path);
  if (strcmp(canon, "/") == 0) return root;
  prefs_node *cur = root;
  const char *p = canon + 1;
  char *prefix = (char *)GC_MALLOC(strlen(canon) + 2);
  size_t plen = 0;
  prefix[0] = 0;
  while (*p) {
    const char *slash = strchr(p, '/');
    size_t n = slash ? (size_t)(slash - p) : strlen(p);
    if (plen > 0) prefix[plen++] = '/';
    memcpy(prefix + plen, p, n);
    plen += n;
    prefix[plen] = 0;
    char *childpath = (char *)GC_MALLOC(plen + 2);
    childpath[0] = '/';
    memcpy(childpath + 1, prefix, plen + 1);
    prefs_node *child = prefs_find_node(start->is_system, childpath);
    int existed = child != NULL;
    if (!child) {
      /* Determine whether the backing directory already existed before create. */
      prefs_bases();
      const char *base = start->is_system ? g_system_base : g_user_base;
      char *candidate = prefs_join_path(base, childpath);
      existed = prefs_is_dir(candidate);
      child = prefs_make_node(start->is_system, childpath);
      if (notify && !existed) prefs_fire_ncl(cur, child, 1);
    }
    cur = child;
    if (slash) p = slash + 1;
    else break;
  }
  return cur;
}

static int prefs_path_exists(prefs_node *start, const char *path) {
  char *canon = prefs_canonical_path(start, path);
  if (strcmp(canon, "/") == 0) return 1;
  prefs_node *n = prefs_find_node(start->is_system, canon);
  if (n) return 1;
  prefs_bases();
  const char *base = start->is_system ? g_system_base : g_user_base;
  char *dir = prefs_join_path(base, canon);
  return prefs_is_dir(dir);
}

/* --------------------------------------------------------- XML file I/O */

static int prefs_load_file(prefs_node *n, int replace) {
  char *file = prefs_node_file(n);
  FILE *f = jc_sys_fopen(file, "rb");
  if (!f) return 0;
  fseek(f, 0, SEEK_END);
  long sz = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (sz < 0 || sz > 64 * 1024 * 1024) { fclose(f); return 0; }
  char *buf = (char *)GC_MALLOC((size_t)sz + 1);
  size_t got = sz > 0 ? fread(buf, 1, (size_t)sz, f) : 0;
  fclose(f);
  buf[got] = 0;
  if (replace) prefs_clear_entries(n);
  xp x = {buf, got, 0};
  int closing = 0, selfclose = 0;
  while (1) {
    char *tag = xp_next_tag(&x, &closing, &selfclose);
    if (!tag) break;
    if (!closing && tag_name_is(tag, "entry")) {
      char *k = xml_attr(tag, "key");
      char *v = xml_attr(tag, "value");
      if (k && v) prefs_set_raw(n, k, v);
      else if (k) prefs_set_raw(n, k, "");
    }
  }
  return 1;
}

static int prefs_write_file(prefs_node *n) {
  char *dir = prefs_node_dir(n);
  if (prefs_mkdirs(dir) != 0) return -1;
  pbuf b;
  memset(&b, 0, sizeof b);
  pb_puts(&b, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"no\"?>\n");
  pb_puts(&b, "<!DOCTYPE preferences SYSTEM \"http://java.sun.com/dtd/preferences.dtd\">\n");
  pb_puts(&b, "<preferences EXTERNAL_XML_VERSION=\"1.0\">\n  <root type=\"");
  pb_puts(&b, n->is_system ? "system" : "user");
  pb_puts(&b, "\">\n    <map>\n");
  for (int i = 0; i < n->nentries; i++) {
    pb_puts(&b, "      <entry key=\"");
    pb_escape(&b, n->entries[i].key);
    pb_puts(&b, "\" value=\"");
    pb_escape(&b, n->entries[i].val);
    pb_puts(&b, "\"/>\n");
  }
  pb_puts(&b, "    </map>\n  </root>\n</preferences>\n");
  char *file = prefs_node_file(n);
  size_t fl = strlen(file);
  char *tmp = (char *)GC_MALLOC(fl + 5);
  memcpy(tmp, file, fl);
  memcpy(tmp + fl, ".tmp", 5);
  FILE *f = jc_sys_fopen(tmp, "wb");
  if (!f) return -1;
  size_t wr = b.len ? fwrite(b.p, 1, b.len, f) : 0;
  int ok = (wr == b.len) && (fflush(f) == 0);
  fclose(f);
  if (!ok) { remove(tmp); return -1; }
#ifdef _WIN32
  remove(file);
#endif
  if (rename(tmp, file) != 0) { remove(tmp); return -1; }
  return 0;
}

static int prefs_path_under(const char *path, const char *root) {
  if (strcmp(root, "/") == 0) return strcmp(path, "/") != 0 && path[0] == '/';
  size_t rl = strlen(root);
  return strncmp(path, root, rl) == 0 && path[rl] == '/' && path[rl + 1] != 0;
}

static int prefs_flush_tree(prefs_node *root) {
  int rc = 0;
  for (prefs_node *n = g_nodes; n; n = n->next) {
    if (n->removed || n->is_system != root->is_system) continue;
    if (strcmp(n->path, root->path) == 0 || prefs_path_under(n->path, root->path)) {
      if (prefs_write_file(n) != 0) rc = -1;
    }
  }
  return rc;
}

static void prefs_sync_tree(prefs_node *root) {
  for (prefs_node *n = g_nodes; n; n = n->next) {
    if (n->removed || n->is_system != root->is_system) continue;
    if (strcmp(n->path, root->path) == 0 || prefs_path_under(n->path, root->path)) {
      prefs_load_file(n, 1);
    }
  }
}

static void prefs_rm_rf(const char *path) {
  if (!prefs_is_dir(path)) { remove(path); return; }
#ifndef _WIN32
  DIR *d = opendir(path);
  if (d) {
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
      if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
      size_t n = strlen(path) + strlen(de->d_name) + 2;
      char *child = (char *)GC_MALLOC(n);
      snprintf(child, n, "%s/%s", path, de->d_name);
      prefs_rm_rf(child);
    }
    closedir(d);
  }
#endif
  rmdir(path);
}

/* ------------------------------------------------------- import/export */

static void prefs_xml_write_map(pbuf *b, prefs_node *n, const char *indent) {
  if (n->nentries == 0) {
    pb_puts(b, indent);
    pb_puts(b, "<map/>\n");
    return;
  }
  pb_puts(b, indent);
  pb_puts(b, "<map>\n");
  for (int i = 0; i < n->nentries; i++) {
    pb_puts(b, indent);
    pb_puts(b, "  <entry key=\"");
    pb_escape(b, n->entries[i].key);
    pb_puts(b, "\" value=\"");
    pb_escape(b, n->entries[i].val);
    pb_puts(b, "\"/>\n");
  }
  pb_puts(b, indent);
  pb_puts(b, "</map>\n");
}

typedef struct pnames {
  char **v;
  int n, cap;
} pnames;

static void pnames_add(pnames *a, const char *s) {
  for (int i = 0; i < a->n; i++) if (strcmp(a->v[i], s) == 0) return;
  if (a->n == a->cap) {
    int nc = a->cap ? a->cap * 2 : 8;
    char **nv = (char **)GC_MALLOC(sizeof(char *) * (size_t)nc);
    if (a->n) memcpy(nv, a->v, sizeof(char *) * (size_t)a->n);
    a->v = nv;
    a->cap = nc;
  }
  a->v[a->n++] = pdup(s);
}

static int pnames_cmp(const void *a, const void *b) {
  return strcmp(*(char *const *)a, *(char *const *)b);
}

static pnames prefs_child_names(prefs_node *n, int instantiate) {
  pnames a;
  memset(&a, 0, sizeof a);
  for (prefs_node *m = g_nodes; m; m = m->next) {
    if (m->removed || m->is_system != n->is_system) continue;
    if (!prefs_path_under(m->path, n->path)) continue;
    char *pp = prefs_parent_path(m->path);
    if (pp && strcmp(pp, n->path) == 0) pnames_add(&a, prefs_node_name(m->path));
  }
#ifndef _WIN32
  char *dir = prefs_node_dir(n);
  DIR *d = opendir(dir);
  if (d) {
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
      if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
      size_t sz = strlen(dir) + strlen(de->d_name) + 2;
      char *child = (char *)GC_MALLOC(sz);
      snprintf(child, sz, "%s/%s", dir, de->d_name);
      if (!prefs_is_dir(child)) continue;
      pnames_add(&a, de->d_name);
      if (instantiate) {
        size_t pl = strlen(n->path), nl = strlen(de->d_name);
        char *p = (char *)GC_MALLOC(pl + nl + 2);
        if (strcmp(n->path, "/") == 0) snprintf(p, pl + nl + 2, "/%s", de->d_name);
        else snprintf(p, pl + nl + 2, "%s/%s", n->path, de->d_name);
        prefs_get_node(n->is_system, p);
      }
    }
    closedir(d);
  }
#endif
  if (a.n > 1) qsort(a.v, (size_t)a.n, sizeof(char *), pnames_cmp);
  return a;
}

static void prefs_write_subtree_children(pbuf *b, prefs_node *n, const char *indent) {
  pnames names = prefs_child_names(n, 1);
  for (int i = 0; i < names.n; i++) {
    const char *nm = names.v[i];
    size_t pl = strlen(n->path), nl = strlen(nm);
    char *cp = (char *)GC_MALLOC(pl + nl + 2);
    if (strcmp(n->path, "/") == 0) snprintf(cp, pl + nl + 2, "/%s", nm);
    else snprintf(cp, pl + nl + 2, "%s/%s", n->path, nm);
    prefs_node *child = prefs_find_node(n->is_system, cp);
    if (!child) continue;
    pb_puts(b, indent);
    pb_puts(b, "<node name=\"");
    pb_escape(b, nm);
    pb_puts(b, "\">\n");
    char *ci = (char *)GC_MALLOC(strlen(indent) + 3);
    snprintf(ci, strlen(indent) + 3, "%s  ", indent);
    prefs_xml_write_map(b, child, ci);
    prefs_write_subtree_children(b, child, ci);
    pb_puts(b, indent);
    pb_puts(b, "</node>\n");
  }
}

static void prefs_export_impl(prefs_node *n, int64_t out, int subtree) {
  if (out == 0) { jc_throw_null(); return; }
  pbuf b;
  memset(&b, 0, sizeof b);
  pb_puts(&b, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"no\"?>\n");
  pb_puts(&b, "<!DOCTYPE preferences SYSTEM \"http://java.sun.com/dtd/preferences.dtd\">\n");
  pb_puts(&b, "<preferences EXTERNAL_XML_VERSION=\"1.0\">\n  <root type=\"");
  pb_puts(&b, n->is_system ? "system" : "user");
  pb_puts(&b, "\">\n");
  if (strcmp(n->path, "/") == 0) {
    prefs_xml_write_map(&b, n, "    ");
    if (subtree) prefs_write_subtree_children(&b, n, "    ");
  } else {
    /* Emit ancestor chain with empty maps so import restores the same path. */
    pnames segs;
    memset(&segs, 0, sizeof segs);
    const char *p = n->path + 1;
    while (*p) {
      const char *slash = strchr(p, '/');
      size_t len = slash ? (size_t)(slash - p) : strlen(p);
      pnames_add(&segs, pdup_n(p, len));
      if (!slash) break;
      p = slash + 1;
    }
    pnames chain;
    memset(&chain, 0, sizeof chain);
    char *acc = pdup("");
    for (int i = 0; i < segs.n; i++) {
      size_t al = strlen(acc);
      char *na = (char *)GC_MALLOC(al + strlen(segs.v[i]) + 2);
      snprintf(na, al + strlen(segs.v[i]) + 2, "%s/%s", acc, segs.v[i]);
      acc = na;
      pnames_add(&chain, acc);
    }
    int depth = chain.n;
    for (int i = 0; i < depth; i++) {
      for (int k = 0; k < i + 1; k++) pb_puts(&b, "  ");
      pb_puts(&b, "<node name=\"");
      pb_escape(&b, segs.v[i]);
      pb_puts(&b, "\">\n");
      if (i == depth - 1) {
        char *ind = (char *)GC_MALLOC((size_t)(i + 3) * 2 + 4);
        ind[0] = 0;
        for (int k = 0; k < i + 2; k++) strcat(ind, "  ");
        prefs_xml_write_map(&b, n, ind);
        if (subtree) prefs_write_subtree_children(&b, n, ind);
      } else {
        for (int k = 0; k < i + 2; k++) pb_puts(&b, "  ");
        pb_puts(&b, "<map/>\n");
      }
    }
    for (int i = depth - 1; i >= 0; i--) {
      for (int k = 0; k < i + 1; k++) pb_puts(&b, "  ");
      pb_puts(&b, "</node>\n");
    }
  }
  pb_puts(&b, "  </root>\n</preferences>\n");
  jc_out_write_bytes_any(out, (const uint8_t *)b.p, (int32_t)b.len);
}

static void prefs_import_children(xp *x, prefs_node *parent) {
  for (;;) {
    int closing = 0, selfclose = 0;
    char *tag = xp_next_tag(x, &closing, &selfclose);
    if (!tag) return;
    if (closing && (tag_name_is(tag, "node") || tag_name_is(tag, "root"))) return;
    if (closing) continue;
    if (tag_name_is(tag, "map")) {
      if (selfclose) continue;
      for (;;) {
        int c2 = 0, sc2 = 0;
        char *t2 = xp_next_tag(x, &c2, &sc2);
        if (!t2) return;
        if (c2 && tag_name_is(t2, "map")) break;
        if (c2) continue;
        if (tag_name_is(t2, "entry")) {
          char *k = xml_attr(t2, "key");
          char *v = xml_attr(t2, "value");
          if (k) prefs_set_raw(parent, k, v ? v : "");
        }
      }
      continue;
    }
    if (tag_name_is(tag, "node")) {
      char *name = xml_attr(tag, "name");
      if (!name || !name[0]) continue;
      size_t pl = strlen(parent->path), nl = strlen(name);
      char *childpath = (char *)GC_MALLOC(pl + nl + 2);
      if (strcmp(parent->path, "/") == 0) snprintf(childpath, pl + nl + 2, "/%s", name);
      else snprintf(childpath, pl + nl + 2, "%s/%s", parent->path, name);
      prefs_node *child = prefs_ensure_path(parent, childpath, 0);
      if (!selfclose) prefs_import_children(x, child);
      continue;
    }
  }
}

int64_t jc_prefs_userRoot(void) { return prefs_root_node(0)->obj; }
int64_t jc_prefs_systemRoot(void) { return prefs_root_node(1)->obj; }

int64_t jc_prefs_nodeForPackage(int64_t clsObj, int32_t system) {
  jc_class *k = (jc_class *)(intptr_t)clsObj;
  char *path;
  if (!k || !k->name) path = pdup("/");
  else {
    const char *slash = strrchr(k->name, '/');
    if (!slash) path = pdup("/");
    else path = pdup_n(k->name, (size_t)(slash - k->name));
    if (slash) {
      /* Convert internal package name into an absolute preferences path. */
      char *tmp = (char *)GC_MALLOC(strlen(k->name) + 2);
      tmp[0] = '/';
      memcpy(tmp + 1, k->name, (size_t)(slash - k->name));
      tmp[1 + (size_t)(slash - k->name)] = 0;
      path = tmp;
    }
  }
  prefs_node *root = prefs_root_node(system != 0);
  return prefs_ensure_path(root, path, 1)->obj;
}

/* ------------------------------------------------------ Preferences API */

static prefs_node *prefs_node_of(int64_t o) {
  if (o == 0) { jc_throw_null(); return NULL; }
  prefs_node *n = *(prefs_node **)((char *)(intptr_t)o + 8);
  if (!n) {
    prefs_throw("java/lang/IllegalStateException", "Uninitialized preferences node");
    return NULL;
  }
  return n;
}

static prefs_node *prefs_valid(int64_t o) {
  prefs_node *n = prefs_node_of(o);
  if (n && n->removed) {
    prefs_throw("java/lang/IllegalStateException", "Node has been removed.");
    return NULL;
  }
  return n;
}

static char *prefs_key_cstr(int64_t keyObj) {
  if (keyObj == 0) {
    prefs_throw("java/lang/NullPointerException", "key");
    return NULL;
  }
  if (prefs_str_len(keyObj) > PREF_MAX_KEY) {
    prefs_throw("java/lang/IllegalArgumentException", "Key too long");
    return NULL;
  }
  return p_to_utf8(keyObj);
}

static char *prefs_val_cstr(int64_t valObj) {
  if (valObj == 0) {
    prefs_throw("java/lang/NullPointerException", "value");
    return NULL;
  }
  if (prefs_str_len(valObj) > PREF_MAX_VALUE) {
    prefs_throw("java/lang/IllegalArgumentException", "Value too long");
    return NULL;
  }
  return p_to_utf8(valObj);
}

static void prefs_put_impl(prefs_node *n, int64_t keyObj, int64_t valObj) {
  char *key = prefs_key_cstr(keyObj);
  char *val = prefs_val_cstr(valObj);
  if (!key || !val) return;
  prefs_set_raw(n, key, val);
  prefs_fire_pcl(n, keyObj, valObj);
}

int64_t jc_prefs_node(int64_t o, int64_t pathObj) {
  prefs_node *n = prefs_valid(o);
  if (!n) return 0;
  if (pathObj == 0) { jc_throw_null(); return 0; }
  char *path = p_to_utf8(pathObj);
  return prefs_ensure_path(n, path, 1)->obj;
}

int32_t jc_prefs_nodeExists(int64_t o, int64_t pathObj) {
  prefs_node *n = prefs_valid(o);
  if (!n) return 0;
  if (pathObj == 0) { jc_throw_null(); return 0; }
  char *path = p_to_utf8(pathObj);
  return prefs_path_exists(n, path) ? 1 : 0;
}

void jc_prefs_removeNode(int64_t o) {
  prefs_node *n = prefs_valid(o);
  if (!n) return;
  if (strcmp(n->path, "/") == 0) {
    prefs_throw("java/lang/UnsupportedOperationException", "Can't remove the root!");
    return;
  }
  char *parent_path = prefs_parent_path(n->path);
  prefs_node *parent = prefs_find_node(n->is_system, parent_path);
  char *dir = prefs_node_dir(n);
  prefs_rm_rf(dir);
  for (prefs_node *m = g_nodes; m; m = m->next) {
    if (m->is_system != n->is_system) continue;
    if (strcmp(m->path, n->path) == 0 || prefs_path_under(m->path, n->path)) m->removed = 1;
  }
  if (parent) prefs_fire_ncl(parent, n, 0);
}

int64_t jc_prefs_name(int64_t o) {
  prefs_node *n = prefs_node_of(o);
  if (!n) return 0;
  return pstr_cstr(prefs_node_name(n->path));
}

int64_t jc_prefs_absolutePath(int64_t o) {
  prefs_node *n = prefs_node_of(o);
  if (!n) return 0;
  return pstr_cstr(n->path);
}

int64_t jc_prefs_parent(int64_t o) {
  prefs_node *n = prefs_valid(o);
  if (!n) return 0;
  if (strcmp(n->path, "/") == 0) return 0;
  char *pp = prefs_parent_path(n->path);
  prefs_node *p = prefs_find_node(n->is_system, pp);
  if (!p) p = prefs_make_node(n->is_system, pp);
  return p->obj;
}

int32_t jc_prefs_isUserNode(int64_t o) {
  prefs_node *n = prefs_node_of(o);
  return n && !n->is_system ? 1 : 0;
}

static int64_t prefs_string_array(pnames names) {
  jc_class *k = jc_class_for_name("[Ljava/lang/String;");
  jc_array *a = (jc_array *)jc_newarray(k, names.n, 8);
  for (int i = 0; i < names.n; i++) {
    ((int64_t *)a->data)[i] = pstr_cstr(names.v[i]);
  }
  return (int64_t)(intptr_t)a;
}

int64_t jc_prefs_childrenNames(int64_t o) {
  prefs_node *n = prefs_valid(o);
  if (!n) return 0;
  pnames names = prefs_child_names(n, 1);
  return prefs_string_array(names);
}

int64_t jc_prefs_keys(int64_t o) {
  prefs_node *n = prefs_valid(o);
  if (!n) return 0;
  pnames ks;
  memset(&ks, 0, sizeof ks);
  for (int i = 0; i < n->nentries; i++) pnames_add(&ks, n->entries[i].key);
  if (ks.n > 1) qsort(ks.v, (size_t)ks.n, sizeof(char *), pnames_cmp);
  return prefs_string_array(ks);
}

int64_t jc_prefs_get(int64_t o, int64_t keyObj, int64_t defObj) {
  prefs_node *n = prefs_valid(o);
  if (!n) return 0;
  char *key = prefs_key_cstr(keyObj);
  if (!key) return 0;
  char *v = prefs_get_raw(n, key);
  if (!v) return defObj;
  return pstr_cstr(v);
}

void jc_prefs_put(int64_t o, int64_t keyObj, int64_t valObj) {
  prefs_node *n = prefs_valid(o);
  if (!n) return;
  prefs_put_impl(n, keyObj, valObj);
}

void jc_prefs_remove(int64_t o, int64_t keyObj) {
  prefs_node *n = prefs_valid(o);
  if (!n) return;
  char *key = prefs_key_cstr(keyObj);
  if (!key) return;
  if (prefs_remove_raw(n, key)) prefs_fire_pcl(n, keyObj, 0);
}

void jc_prefs_clear(int64_t o) {
  prefs_node *n = prefs_valid(o);
  if (!n) return;
  pnames ks;
  memset(&ks, 0, sizeof ks);
  for (int i = 0; i < n->nentries; i++) pnames_add(&ks, n->entries[i].key);
  prefs_clear_entries(n);
  for (int i = 0; i < ks.n; i++) prefs_fire_pcl(n, pstr_cstr(ks.v[i]), 0);
}

void jc_prefs_flush(int64_t o) {
  prefs_node *n = prefs_valid(o);
  if (!n) return;
  if (prefs_flush_tree(n) != 0)
    prefs_throw("java/util/prefs/BackingStoreException", "Unable to flush preferences");
}

void jc_prefs_sync(int64_t o) {
  prefs_node *n = prefs_valid(o);
  if (!n) return;
  prefs_sync_tree(n);
}

void jc_prefs_addPreferenceChangeListener(int64_t o, int64_t l) {
  prefs_node *n = prefs_valid(o);
  if (!n) return;
  if (l == 0) { prefs_throw("java/lang/NullPointerException", "listener"); return; }
  prefs_add_ref(&n->pcl, &n->npcl, &n->cappcl, l);
}

void jc_prefs_removePreferenceChangeListener(int64_t o, int64_t l) {
  prefs_node *n = prefs_valid(o);
  if (!n) return;
  prefs_remove_ref(n->pcl, &n->npcl, l);
}

void jc_prefs_addNodeChangeListener(int64_t o, int64_t l) {
  prefs_node *n = prefs_valid(o);
  if (!n) return;
  if (l == 0) { prefs_throw("java/lang/NullPointerException", "listener"); return; }
  prefs_add_ref(&n->ncl, &n->nncl, &n->capncl, l);
}

void jc_prefs_removeNodeChangeListener(int64_t o, int64_t l) {
  prefs_node *n = prefs_valid(o);
  if (!n) return;
  prefs_remove_ref(n->ncl, &n->nncl, l);
}

int64_t jc_prefs_toString(int64_t o) {
  prefs_node *n = prefs_node_of(o);
  if (!n) return 0;
  pbuf b;
  memset(&b, 0, sizeof b);
  pb_puts(&b, n->is_system ? "System Preference Node: " : "User Preference Node: ");
  pb_puts(&b, n->path);
  return pstr_new(b.p ? b.p : "", b.p ? (int32_t)b.len : 0);
}

/* -------------------------------------------------------- typed methods */

static int prefs_eq_ci(const char *a, const char *b) {
  while (*a && *b) {
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    a++; b++;
  }
  return *a == 0 && *b == 0;
}

int32_t jc_prefs_getBoolean(int64_t o, int64_t keyObj, int32_t def) {
  prefs_node *n = prefs_valid(o);
  if (!n) return def;
  char *key = prefs_key_cstr(keyObj);
  if (!key) return def;
  char *v = prefs_get_raw(n, key);
  if (!v) return def;
  if (prefs_eq_ci(v, "true")) return 1;
  if (prefs_eq_ci(v, "false")) return 0;
  return def;
}

static int prefs_parse_i32(const char *s, int32_t *out) {
  if (!s || !*s) return 0;
  errno = 0;
  char *end = NULL;
  long long v = strtoll(s, &end, 10);
  if (errno != 0 || end == s || *end != 0 || v < -2147483648LL || v > 2147483647LL) return 0;
  *out = (int32_t)v;
  return 1;
}

static int prefs_parse_i64(const char *s, int64_t *out) {
  if (!s || !*s) return 0;
  errno = 0;
  char *end = NULL;
  long long v = strtoll(s, &end, 10);
  if (errno != 0 || end == s || *end != 0) return 0;
  *out = (int64_t)v;
  return 1;
}

int32_t jc_prefs_getInt(int64_t o, int64_t keyObj, int32_t def) {
  prefs_node *n = prefs_valid(o);
  if (!n) return def;
  char *key = prefs_key_cstr(keyObj);
  if (!key) return def;
  char *v = prefs_get_raw(n, key);
  int32_t out;
  return v && prefs_parse_i32(v, &out) ? out : def;
}

int64_t jc_prefs_getLong(int64_t o, int64_t keyObj, int64_t def) {
  prefs_node *n = prefs_valid(o);
  if (!n) return def;
  char *key = prefs_key_cstr(keyObj);
  if (!key) return def;
  char *v = prefs_get_raw(n, key);
  int64_t out;
  return v && prefs_parse_i64(v, &out) ? out : def;
}

int64_t jc_prefs_getFloat(int64_t o, int64_t keyObj, int64_t defBits) {
  prefs_node *n = prefs_valid(o);
  if (!n) return defBits;
  char *key = prefs_key_cstr(keyObj);
  if (!key) return defBits;
  char *v = prefs_get_raw(n, key);
  if (!v) return defBits;
  char *end = NULL;
  errno = 0;
  float f = strtof(v, &end);
  if (end == v || *end != 0) return defBits;
  uint32_t u;
  memcpy(&u, &f, 4);
  return (int64_t)u;
}

int64_t jc_prefs_getDouble(int64_t o, int64_t keyObj, int64_t defBits) {
  prefs_node *n = prefs_valid(o);
  if (!n) return defBits;
  char *key = prefs_key_cstr(keyObj);
  if (!key) return defBits;
  char *v = prefs_get_raw(n, key);
  if (!v) return defBits;
  char *end = NULL;
  errno = 0;
  double d = strtod(v, &end);
  if (end == v || *end != 0) return defBits;
  int64_t bits;
  memcpy(&bits, &d, 8);
  return bits;
}

static const char b64tab[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static int64_t prefs_b64_encode(int64_t arrObj) {
  if (arrObj == 0) { jc_throw_null(); return 0; }
  jc_array *a = (jc_array *)(intptr_t)arrObj;
  int32_t n = a->length;
  int32_t outLen = ((n + 2) / 3) * 4;
  char *out = (char *)GC_MALLOC((size_t)outLen + 1);
  const uint8_t *src = (const uint8_t *)a->data;
  int32_t k = 0;
  for (int32_t i = 0; i < n; i += 3) {
    uint32_t v = (uint32_t)src[i] << 16;
    if (i + 1 < n) v |= (uint32_t)src[i + 1] << 8;
    if (i + 2 < n) v |= src[i + 2];
    out[k++] = b64tab[(v >> 18) & 0x3F];
    out[k++] = b64tab[(v >> 12) & 0x3F];
    out[k++] = i + 1 < n ? b64tab[(v >> 6) & 0x3F] : '=';
    out[k++] = i + 2 < n ? b64tab[v & 0x3F] : '=';
  }
  return pstr_new(out, k);
}

static int prefs_b64_val(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+' || c == '-') return 62;
  if (c == '/' || c == '_') return 63;
  return -1;
}

static int64_t prefs_b64_decode(const char *s) {
  size_t n = s ? strlen(s) : 0;
  uint8_t *out = (uint8_t *)GC_MALLOC(n / 4 * 3 + 4);
  size_t k = 0;
  uint32_t buf = 0;
  int bits = 0;
  for (size_t i = 0; i < n; i++) {
    if (s[i] == '=') break;
    int v = prefs_b64_val(s[i]);
    if (v < 0) continue;
    buf = (buf << 6) | (uint32_t)v;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out[k++] = (uint8_t)((buf >> bits) & 0xFF);
    }
  }
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), (int32_t)k, 1);
  if (k) memcpy(a->data, out, k);
  return (int64_t)(intptr_t)a;
}

int64_t jc_prefs_getByteArray(int64_t o, int64_t keyObj, int64_t defObj) {
  prefs_node *n = prefs_valid(o);
  if (!n) return defObj;
  char *key = prefs_key_cstr(keyObj);
  if (!key) return defObj;
  char *v = prefs_get_raw(n, key);
  if (!v) return defObj;
  return prefs_b64_decode(v);
}

void jc_prefs_putBoolean(int64_t o, int64_t keyObj, int32_t v) {
  prefs_node *n = prefs_valid(o);
  if (!n) return;
  prefs_put_impl(n, keyObj, pstr_cstr(v ? "true" : "false"));
}

void jc_prefs_putInt(int64_t o, int64_t keyObj, int32_t v) {
  prefs_node *n = prefs_valid(o);
  if (!n) return;
  prefs_put_impl(n, keyObj, jc_int_to_string(v));
}

void jc_prefs_putLong(int64_t o, int64_t keyObj, int64_t v) {
  prefs_node *n = prefs_valid(o);
  if (!n) return;
  prefs_put_impl(n, keyObj, jc_long_to_string(v));
}

void jc_prefs_putFloat(int64_t o, int64_t keyObj, int64_t bits) {
  prefs_node *n = prefs_valid(o);
  if (!n) return;
  prefs_put_impl(n, keyObj, jc_float_to_string(bits));
}

void jc_prefs_putDouble(int64_t o, int64_t keyObj, int64_t bits) {
  prefs_node *n = prefs_valid(o);
  if (!n) return;
  prefs_put_impl(n, keyObj, jc_double_to_string(bits));
}

void jc_prefs_putByteArray(int64_t o, int64_t keyObj, int64_t arrObj) {
  prefs_node *n = prefs_valid(o);
  if (!n) return;
  if (arrObj == 0) { jc_throw_null(); return; }
  prefs_put_impl(n, keyObj, prefs_b64_encode(arrObj));
}

void jc_prefs_exportNode(int64_t o, int64_t out) {
  prefs_node *n = prefs_valid(o);
  if (!n) return;
  prefs_export_impl(n, out, 0);
}

void jc_prefs_exportSubtree(int64_t o, int64_t out) {
  prefs_node *n = prefs_valid(o);
  if (!n) return;
  prefs_export_impl(n, out, 1);
}

void jc_prefs_import(int64_t in) {
  if (in == 0) { jc_throw_null(); return; }
  int32_t len = 0;
  char *data = jc_stream_slurp(in, &len);
  if (!data) {
    prefs_throw("java/util/prefs/InvalidPreferencesFormatException", "Invalid preferences format");
    return;
  }
  xp x = {data, (size_t)len, 0};
  int closing = 0, selfclose = 0;
  char *rootTag = NULL;
  while (1) {
    char *tag = xp_next_tag(&x, &closing, &selfclose);
    if (!tag) break;
    if (!closing && tag_name_is(tag, "root")) { rootTag = tag; break; }
  }
  if (!rootTag) {
    prefs_throw("java/util/prefs/InvalidPreferencesFormatException", "Invalid preferences format");
    return;
  }
  char *type = xml_attr(rootTag, "type");
  int is_system = type && strcmp(type, "system") == 0;
  prefs_node *root = prefs_root_node(is_system);
  if (!selfclose) prefs_import_children(&x, root);
  prefs_flush_tree(root);
}

/* ---------------------------------------------------- listener events */

void jc_prefs_pce_init(int64_t o, int64_t node, int64_t key, int64_t newval) {
  if (o == 0) { jc_throw_null(); return; }
  *(int64_t *)((char *)(intptr_t)o + 8) = node;
  *(int64_t *)((char *)(intptr_t)o + 16) = key;
  *(int64_t *)((char *)(intptr_t)o + 24) = newval;
}
int64_t jc_prefs_pce_getNode(int64_t o) { return o ? *(int64_t *)((char *)(intptr_t)o + 8) : 0; }
int64_t jc_prefs_pce_getKey(int64_t o) { return o ? *(int64_t *)((char *)(intptr_t)o + 16) : 0; }
int64_t jc_prefs_pce_getNewValue(int64_t o) { return o ? *(int64_t *)((char *)(intptr_t)o + 24) : 0; }

void jc_prefs_nce_init(int64_t o, int64_t parent, int64_t child) {
  if (o == 0) { jc_throw_null(); return; }
  *(int64_t *)((char *)(intptr_t)o + 8) = parent;
  *(int64_t *)((char *)(intptr_t)o + 16) = child;
}
int64_t jc_prefs_nce_getParent(int64_t o) { return o ? *(int64_t *)((char *)(intptr_t)o + 8) : 0; }
int64_t jc_prefs_nce_getChild(int64_t o) { return o ? *(int64_t *)((char *)(intptr_t)o + 16) : 0; }

/* java.util.prefs.EventObject constructors */
void jc_prefs_event_init(int64_t o, int64_t source) {
  if (o == 0) { jc_throw_null(); return; }
  *(int64_t *)((char *)(intptr_t)o + 8) = source;
}
int64_t jc_prefs_event_getSource(int64_t o) { return o ? *(int64_t *)((char *)(intptr_t)o + 8) : 0; }

int64_t jc_prefs_evt_toString(int64_t o) {
  if (o == 0) return pstr_cstr("null");
  return jc_obj_toString(o);
}

void jc_prefs_noop(int64_t o) { (void)o; }
void jc_prefs_noop3(int64_t o, int64_t a, int64_t b) { (void)o; (void)a; (void)b; }
