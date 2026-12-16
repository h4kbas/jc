/* java.util.jar Manifest/Attributes/JarEntry helpers. */
#include "jc.h"

#include <stdint.h>
#include <string.h>

typedef struct jar_attr {
  int64_t name;
  int64_t value;
} jar_attr;

typedef struct jar_attrs {
  jar_attr *items;
  int32_t count;
  int32_t cap;
} jar_attrs;

typedef struct jar_manifest {
  int64_t mainAttrs;
  struct jar_manifest_entry *entries;
  int32_t entryCount;
  int32_t entryCap;
  int64_t entriesMap;
} jar_manifest;

typedef struct jar_manifest_entry {
  int64_t name;
  int64_t attrs;
} jar_manifest_entry;

static char *jstr_utf8(int64_t s, int32_t *outLen) {
  if (s == 0) {
    if (outLen) *outLen = 0;
    return "";
  }
  jc_string *str = (jc_string *)(intptr_t)s;
  char *out = (char *)GC_MALLOC((size_t)str->length * 3 + 1);
  int32_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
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
  if (outLen) *outLen = n;
  return out;
}

static uint32_t lower_ascii(uint32_t c) {
  if (c >= 'A' && c <= 'Z') return c + 32;
  return c;
}

static int32_t str_case_eq(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_string *sa = (jc_string *)(intptr_t)a;
  jc_string *sb = (jc_string *)(intptr_t)b;
  if (sa->length != sb->length) return 0;
  for (int32_t i = 0; i < sa->length; i++) {
    if (lower_ascii(sa->chars[i]) != lower_ascii(sb->chars[i])) return 0;
  }
  return 1;
}

static int32_t utf8_case_eq(const uint8_t *p, int32_t n, const char *want) {
  int32_t wl = (int32_t)strlen(want);
  if (n != wl) return 0;
  for (int32_t i = 0; i < n; i++) {
    uint32_t c = p[i];
    uint32_t w = (uint8_t)want[i];
    if (c >= 'A' && c <= 'Z') c += 32;
    if (w >= 'A' && w <= 'Z') w += 32;
    if (c != w) return 0;
  }
  return 1;
}

static jar_attrs *attrs_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jar_attrs *a = *(jar_attrs **)((char *)(intptr_t)o + 8);
  if (a == NULL) jc_throw_null();
  return a;
}

void jc_jattrs_init(int64_t o) {
  if (o == 0) jc_throw_null();
  jar_attrs *a = (jar_attrs *)GC_MALLOC(sizeof(jar_attrs));
  memset(a, 0, sizeof *a);
  *(jar_attrs **)((char *)(intptr_t)o + 8) = a;
}

void jc_jattrs_init_cap(int64_t o, int32_t cap) {
  (void)cap;
  jc_jattrs_init(o);
}

static void attrs_set(jar_attrs *a, int64_t name, int64_t value) {
  for (int32_t i = 0; i < a->count; i++) {
    if (str_case_eq(a->items[i].name, name)) {
      a->items[i].value = value;
      return;
    }
  }
  if (a->count == a->cap) {
    int32_t cap = a->cap ? a->cap * 2 : 8;
    jar_attr *grown = (jar_attr *)GC_MALLOC(sizeof(jar_attr) * (size_t)cap);
    if (a->count > 0) memcpy(grown, a->items, sizeof(jar_attr) * (size_t)a->count);
    a->items = grown;
    a->cap = cap;
  }
  a->items[a->count].name = name;
  a->items[a->count].value = value;
  a->count++;
}

static int64_t attrs_get(jar_attrs *a, int64_t name) {
  for (int32_t i = 0; i < a->count; i++) {
    if (str_case_eq(a->items[i].name, name)) return a->items[i].value;
  }
  return 0;
}

static int64_t attrs_del(jar_attrs *a, int64_t name) {
  for (int32_t i = 0; i < a->count; i++) {
    if (str_case_eq(a->items[i].name, name)) {
      int64_t old = a->items[i].value;
      for (int32_t j = i + 1; j < a->count; j++) a->items[j - 1] = a->items[j];
      a->count--;
      return old;
    }
  }
  return 0;
}

static int64_t attr_key_string(int64_t key) {
  if (key == 0) jc_throw_null();
  jc_class *k = jc_class_of(key);
  if (k != NULL && strcmp(k->name, "java/util/jar/Attributes$Name") == 0) {
    return *(int64_t *)((char *)(intptr_t)key + 8);
  }
  return key;
}

int64_t jc_jattrs_getValue(int64_t o, int64_t key) {
  return attrs_get(attrs_of(o), attr_key_string(key));
}

int64_t jc_jattrs_put(int64_t o, int64_t key, int64_t value) {
  if (value == 0) jc_throw_null();
  jar_attrs *a = attrs_of(o);
  int64_t k = attr_key_string(key);
  int64_t old = attrs_del(a, k);
  attrs_set(a, k, value);
  return old;
}

int64_t jc_jattrs_putValue(int64_t o, int64_t key, int64_t value) {
  return jc_jattrs_put(o, key, value);
}

int64_t jc_jattrs_get(int64_t o, int64_t key) {
  return attrs_get(attrs_of(o), attr_key_string(key));
}

int32_t jc_jattrs_containsKey(int64_t o, int64_t key) {
  return attrs_get(attrs_of(o), attr_key_string(key)) != 0;
}

int64_t jc_jattrs_remove(int64_t o, int64_t key) {
  return attrs_del(attrs_of(o), attr_key_string(key));
}

int32_t jc_jattrs_size(int64_t o) { return attrs_of(o)->count; }
void jc_jattrs_init_copy(int64_t o, int64_t src) {
  jc_jattrs_init(o);
  if (src == 0) return;
  jar_attrs *sa = attrs_of(src);
  jar_attrs *da = attrs_of(o);
  for (int32_t i = 0; i < sa->count; i++) attrs_set(da, sa->items[i].name, sa->items[i].value);
}
int32_t jc_jattrs_isEmpty(int64_t o) { return attrs_of(o)->count == 0; }
void jc_jattrs_clear(int64_t o) { attrs_of(o)->count = 0; }

int64_t jc_jattrs_toString(int64_t o) {
  jar_attrs *a = attrs_of(o);
  char *buf = (char *)GC_MALLOC(1024);
  size_t len = 0;
  for (int32_t i = 0; i < a->count && len < 900; i++) {
    int32_t nl = 0, vl = 0;
    char *ns = jstr_utf8(a->items[i].name, &nl);
    char *vs = jstr_utf8(a->items[i].value, &vl);
    if (len + nl + vl + 4 < 1024) {
      memcpy(buf + len, ns, (size_t)nl);
      len += (size_t)nl;
      buf[len++] = '=';
      memcpy(buf + len, vs, (size_t)vl);
      len += (size_t)vl;
      if (i + 1 < a->count) buf[len++] = ',';
    }
  }
  buf[len] = 0;
  return (int64_t)(intptr_t)jc_string_from_utf8(buf, (int32_t)len);
}

/* Attributes.Name */
void jc_jattr_name_init(int64_t o, int64_t name) {
  if (o == 0 || name == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)o + 8) = name;
}

int64_t jc_jattr_name_toString(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}

int32_t jc_jattr_name_equals(int64_t o, int64_t other) {
  if (o == 0 || other == 0) return 0;
  jc_class *k = jc_class_of(other);
  if (k == NULL || strcmp(k->name, "java/util/jar/Attributes$Name") != 0) return 0;
  int64_t a = *(int64_t *)((char *)(intptr_t)o + 8);
  int64_t b = *(int64_t *)((char *)(intptr_t)other + 8);
  return str_case_eq(a, b);
}

int32_t jc_jattr_name_hashCode(int64_t o) {
  if (o == 0) return 0;
  int64_t s = *(int64_t *)((char *)(intptr_t)o + 8);
  if (s == 0) return 0;
  jc_string *str = (jc_string *)(intptr_t)s;
  int32_t h = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c >= 'a' && c <= 'z') c -= 32;
    h = 31 * h + (int32_t)c;
  }
  return h;
}

static const char *g_attr_name_order[] = {
    "Manifest-Version", "Main-Class", "Signature-Version", "Class-Path",
    "Implementation-Title", "Implementation-Version", "Implementation-Vendor",
    "Specification-Title", "Specification-Version", "Specification-Vendor",
    "Sealed", "Content-Type", "Created-By", "Built-By", "Automatic-Module-Name",
    "Multi-Release"};
#define ATTR_NAME_COUNT 16

static int64_t attr_name_from_cstr(const char *s) {
  int32_t n = (int32_t)strlen(s);
  jc_class *k = jc_class_for_name("java/util/jar/Attributes$Name");
  if (k == NULL) jc_throw_null();
  int64_t obj = (int64_t)(intptr_t)jc_alloc(k);
  int64_t str = (int64_t)(intptr_t)jc_string_from_utf8(s, n);
  jc_jattr_name_init(obj, str);
  return obj;
}

int64_t jc_jattr_name_const(int32_t kind) {
  if (kind < 0 || kind >= ATTR_NAME_COUNT) return 0;
  return attr_name_from_cstr(g_attr_name_order[kind]);
}

/* Manifest */
static jar_manifest *manifest_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jar_manifest *m = *(jar_manifest **)((char *)(intptr_t)o + 8);
  if (m == NULL) jc_throw_null();
  return m;
}

static void manifest_struct_init(int64_t o) {
  jar_manifest *m = (jar_manifest *)GC_MALLOC(sizeof(jar_manifest));
  memset(m, 0, sizeof *m);
  jc_class *ak = jc_class_for_name("java/util/jar/Attributes");
  int64_t attrs = (int64_t)(intptr_t)jc_alloc(ak);
  jc_jattrs_init(attrs);
  m->mainAttrs = attrs;
  *(jar_manifest **)((char *)(intptr_t)o + 8) = m;
}

void jc_manifest_init(int64_t o) {
  if (o == 0) jc_throw_null();
  manifest_struct_init(o);
}

static int64_t manifest_new_entry_attrs(jar_manifest *m, int64_t name) {
  for (int32_t i = 0; i < m->entryCount; i++) {
    if (str_case_eq(m->entries[i].name, name)) return m->entries[i].attrs;
  }
  jc_class *ak = jc_class_for_name("java/util/jar/Attributes");
  int64_t attrs = (int64_t)(intptr_t)jc_alloc(ak);
  jc_jattrs_init(attrs);
  if (m->entryCount == m->entryCap) {
    int32_t cap = m->entryCap ? m->entryCap * 2 : 8;
    jar_manifest_entry *grown =
        (jar_manifest_entry *)GC_MALLOC(sizeof(jar_manifest_entry) * (size_t)cap);
    if (m->entryCount > 0) memcpy(grown, m->entries, sizeof(jar_manifest_entry) * (size_t)m->entryCount);
    m->entries = grown;
    m->entryCap = cap;
  }
  m->entries[m->entryCount].name = name;
  m->entries[m->entryCount].attrs = attrs;
  m->entryCount++;
  return attrs;
}

static int64_t manifest_bytes_to_jstr(const uint8_t *p, int32_t n) {
  return (int64_t)(intptr_t)jc_string_from_utf8((const char *)p, n);
}

static void manifest_parse_bytes(jar_manifest *m, const uint8_t *data, int32_t len) {
  int32_t pos = 0;
  int32_t state = 0; /* 0=main attrs, 1=expect entry Name, 2=entry attrs */
  int64_t currentAttrs = m->mainAttrs;
  char *line = (char *)GC_MALLOC((size_t)len + 2);
  int32_t llen = 0;
  int32_t hasLine = 0;

  while (pos <= len) {
    int32_t start = pos;
    while (pos < len && data[pos] != '\n' && data[pos] != '\r') pos++;
    int32_t end = pos;
    if (pos < len && data[pos] == '\r') {
      pos++;
      if (pos < len && data[pos] == '\n') pos++;
    } else if (pos < len && data[pos] == '\n') {
      pos++;
    }
    int32_t plen = end - start;
    if (plen == 0 && pos >= len && hasLine) {
      /* process pending line then finish */
    }
    if (plen == 0) {
      /* blank line: finish pending logical line then section boundary */
      if (hasLine) {
        /* handled below through common path */
      }
      if (hasLine) {
        /* finalize pending line */
        if (state == 1) {
          const char *colon = NULL;
          for (int32_t k = 0; k < llen; k++) if (line[k] == ':') { colon = line + k; break; }
          if (colon) {
            int32_t kl = (int32_t)(colon - line);
            int32_t vo = kl + 1;
            while (vo < llen && (line[vo] == ' ' || line[vo] == '\t')) vo++;
            int64_t key = manifest_bytes_to_jstr((const uint8_t *)line, kl);
            int64_t val = manifest_bytes_to_jstr((const uint8_t *)line + vo, llen - vo);
            if (utf8_case_eq((const uint8_t *)line, kl, "Name")) {
              currentAttrs = manifest_new_entry_attrs(m, val);
              state = 2;
            }
            (void)key;
          }
        } else if (state != 1) {
          const char *colon = NULL;
          for (int32_t k = 0; k < llen; k++) if (line[k] == ':') { colon = line + k; break; }
          if (colon) {
            int32_t kl = (int32_t)(colon - line);
            int32_t vo = kl + 1;
            while (vo < llen && (line[vo] == ' ' || line[vo] == '\t')) vo++;
            while (llen > vo && (line[llen - 1] == ' ' || line[llen - 1] == '\t')) llen--;
            int64_t key = manifest_bytes_to_jstr((const uint8_t *)line, kl);
            int64_t val = manifest_bytes_to_jstr((const uint8_t *)line + vo, llen - vo);
            attrs_set(attrs_of(currentAttrs), key, val);
          }
        }
        hasLine = 0;
        llen = 0;
      }
      if (pos >= len) break;
      state = 1;
      continue;
    }
    /* physical line content data[start..end) */
    if (plen > 0 && data[start] == ' ' && hasLine) {
      if (llen + plen - 1 < len + 1) {
        memcpy(line + llen, data + start + 1, (size_t)(plen - 1));
        llen += plen - 1;
      }
    } else {
      if (hasLine) {
        /* finalize previous logical line */
        if (state == 1) {
          const char *colon = NULL;
          for (int32_t k = 0; k < llen; k++) if (line[k] == ':') { colon = line + k; break; }
          if (colon) {
            int32_t kl = (int32_t)(colon - line);
            int32_t vo = kl + 1;
            while (vo < llen && (line[vo] == ' ' || line[vo] == '\t')) vo++;
            int64_t val = manifest_bytes_to_jstr((const uint8_t *)line + vo, llen - vo);
            if (utf8_case_eq((const uint8_t *)line, kl, "Name")) {
              currentAttrs = manifest_new_entry_attrs(m, val);
              state = 2;
            }
          }
        } else {
          const char *colon = NULL;
          for (int32_t k = 0; k < llen; k++) if (line[k] == ':') { colon = line + k; break; }
          if (colon) {
            int32_t kl = (int32_t)(colon - line);
            int32_t vo = kl + 1;
            while (vo < llen && (line[vo] == ' ' || line[vo] == '\t')) vo++;
            while (llen > vo && (line[llen - 1] == ' ' || line[llen - 1] == '\t')) llen--;
            int64_t key = manifest_bytes_to_jstr((const uint8_t *)line, kl);
            int64_t val = manifest_bytes_to_jstr((const uint8_t *)line + vo, llen - vo);
            attrs_set(attrs_of(currentAttrs), key, val);
          }
        }
      }
      memcpy(line, data + start, (size_t)plen);
      llen = plen;
      hasLine = 1;
    }
    if (pos >= len) {
      /* finalize trailing line */
      if (hasLine) {
        if (state == 1) {
          const char *colon = NULL;
          for (int32_t k = 0; k < llen; k++) if (line[k] == ':') { colon = line + k; break; }
          if (colon) {
            int32_t kl = (int32_t)(colon - line);
            int32_t vo = kl + 1;
            while (vo < llen && (line[vo] == ' ' || line[vo] == '\t')) vo++;
            int64_t val = manifest_bytes_to_jstr((const uint8_t *)line + vo, llen - vo);
            if (utf8_case_eq((const uint8_t *)line, kl, "Name")) {
              currentAttrs = manifest_new_entry_attrs(m, val);
              state = 2;
            }
          }
        } else {
          const char *colon = NULL;
          for (int32_t k = 0; k < llen; k++) if (line[k] == ':') { colon = line + k; break; }
          if (colon) {
            int32_t kl = (int32_t)(colon - line);
            int32_t vo = kl + 1;
            while (vo < llen && (line[vo] == ' ' || line[vo] == '\t')) vo++;
            while (llen > vo && (line[llen - 1] == ' ' || line[llen - 1] == '\t')) llen--;
            int64_t key = manifest_bytes_to_jstr((const uint8_t *)line, kl);
            int64_t val = manifest_bytes_to_jstr((const uint8_t *)line + vo, llen - vo);
            attrs_set(attrs_of(currentAttrs), key, val);
          }
        }
      }
      break;
    }
  }
}

int64_t jc_manifest_new_bytes(const uint8_t *data, int32_t len) {
  jc_class *k = jc_class_for_name("java/util/jar/Manifest");
  if (k == NULL) return 0;
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  manifest_struct_init(o);
  if (data != NULL && len > 0) manifest_parse_bytes(manifest_of(o), data, len);
  return o;
}

void jc_manifest_init_manifest(int64_t o, int64_t src) {
  if (o == 0 || src == 0) jc_throw_null();
  manifest_struct_init(o);
  int32_t len = 0;
  uint8_t *p = jc_manifest_to_bytes(src, &len);
  if (p != NULL && len > 0) manifest_parse_bytes(manifest_of(o), p, len);
}

void jc_manifest_init_stream(int64_t o, int64_t in) {
  if (o == 0 || in == 0) jc_throw_null();
  manifest_struct_init(o);
  int32_t len = 0;
  char *p = jc_stream_slurp(in, &len);
  if (p != NULL && len > 0) manifest_parse_bytes(manifest_of(o), (const uint8_t *)p, len);
}

int64_t jc_manifest_getMainAttributes(int64_t o) {
  return manifest_of(o)->mainAttrs;
}

void jc_manifest_clear(int64_t o) {
  jar_manifest *m = manifest_of(o);
  jc_class *ak = jc_class_for_name("java/util/jar/Attributes");
  int64_t attrs = (int64_t)(intptr_t)jc_alloc(ak);
  jc_jattrs_init(attrs);
  m->mainAttrs = attrs;
  m->entryCount = 0;
  m->entriesMap = 0;
}

void jc_manifest_read(int64_t o, int64_t in) {
  if (o == 0 || in == 0) jc_throw_null();
  jc_manifest_clear(o);
  int32_t len = 0;
  char *p = jc_stream_slurp(in, &len);
  if (p != NULL && len > 0) manifest_parse_bytes(manifest_of(o), (const uint8_t *)p, len);
}

int64_t jc_manifest_getAttributes(int64_t o, int64_t name) {
  jar_manifest *m = manifest_of(o);
  if (m->entriesMap != 0 && name != 0) {
    jc_map *map = (jc_map *)(intptr_t)m->entriesMap;
    for (int32_t i = 0; i < map->size; i++) {
      if (str_case_eq(map->keys[i], name)) return map->vals[i];
    }
    return 0;
  }
  for (int32_t i = 0; i < m->entryCount; i++) {
    if (str_case_eq(m->entries[i].name, name)) return m->entries[i].attrs;
  }
  return 0;
}

int64_t jc_manifest_getEntries(int64_t o) {
  jar_manifest *m = manifest_of(o);
  if (m->entriesMap == 0) {
    jc_class *mk = jc_class_for_name("java/util/HashMap");
    int64_t map = (int64_t)(intptr_t)jc_alloc(mk);
    jc_map_init(map);
    for (int32_t i = 0; i < m->entryCount; i++)
      jc_map_put(map, m->entries[i].name, m->entries[i].attrs);
    m->entriesMap = map;
  }
  return m->entriesMap;
}

/* Byte buffer for Manifest.write. */
typedef struct {
  uint8_t *p;
  int32_t len;
  int32_t cap;
} mbuf;

static void mb_put(mbuf *b, const char *s, int32_t n) {
  if (b->len + n > b->cap) {
    int32_t cap = b->cap ? b->cap : 128;
    while (b->len + n > cap) cap *= 2;
    uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)cap);
    if (b->len > 0) memcpy(grown, b->p, (size_t)b->len);
    b->p = grown;
    b->cap = cap;
  }
  if (n > 0) memcpy(b->p + b->len, s, (size_t)n);
  b->len += n;
}

static void mb_line(mbuf *b, int64_t name, int64_t value) {
  int32_t nl = 0, vl = 0;
  char *ns = jstr_utf8(name, &nl);
  char *vs = jstr_utf8(value, &vl);
  mb_put(b, ns, nl);
  mb_put(b, ": ", 2);
  mb_put(b, vs, vl);
  mb_put(b, "\r\n", 2);
}

static void mb_attrs(mbuf *b, jar_attrs *a) {
  for (int32_t i = 0; i < a->count; i++) mb_line(b, a->items[i].name, a->items[i].value);
}

uint8_t *jc_manifest_to_bytes(int64_t manifestObj, int32_t *outLen) {
  mbuf b;
  memset(&b, 0, sizeof b);
  jar_manifest *m = manifest_of(manifestObj);
  mb_attrs(&b, attrs_of(m->mainAttrs));
  mb_put(&b, "\r\n", 2);
  if (m->entriesMap != 0) {
    jc_map *map = (jc_map *)(intptr_t)m->entriesMap;
    for (int32_t i = 0; i < map->size; i++) {
      int64_t ename = map->keys[i];
      int64_t eattrs = map->vals[i];
      if (ename == 0 || eattrs == 0) continue;
      mb_line(&b, (int64_t)(intptr_t)jc_string_from_utf8("Name", 4), ename);
      mb_attrs(&b, attrs_of(eattrs));
      mb_put(&b, "\r\n", 2);
    }
  } else {
    for (int32_t i = 0; i < m->entryCount; i++) {
      mb_line(&b, (int64_t)(intptr_t)jc_string_from_utf8("Name", 4), m->entries[i].name);
      mb_attrs(&b, attrs_of(m->entries[i].attrs));
      mb_put(&b, "\r\n", 2);
    }
  }
  *outLen = b.len;
  return b.p;
}

void jc_manifest_write(int64_t o, int64_t out) {
  int32_t len = 0;
  uint8_t *p = jc_manifest_to_bytes(o, &len);
  jc_stream_write_bytes(out, p, len);
}

int64_t jc_manifest_clone(int64_t srcObj) {
  if (srcObj == 0) return 0;
  int32_t len = 0;
  uint8_t *p = jc_manifest_to_bytes(srcObj, &len);
  return jc_manifest_new_bytes(p, len);
}
