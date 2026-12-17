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

typedef struct jar_manifest_entry {
  int64_t name;
  int64_t attrs;
} jar_manifest_entry;

typedef struct jar_manifest {
  int64_t mainAttrs;
  jar_manifest_entry *entries;
  int32_t entryCount;
  int32_t entryCap;
  int64_t entriesMap;
} jar_manifest;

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

static void throw_io(const char *msg) {
  jc_class *k = jc_class_for_name("java/io/IOException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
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

static int32_t attrs_find(jar_attrs *a, int64_t name) {
  for (int32_t i = 0; i < a->count; i++) {
    if (name == 0) {
      if (a->items[i].name == 0) return i;
    } else if (a->items[i].name != 0 && str_case_eq(a->items[i].name, name)) {
      return i;
    }
  }
  return -1;
}

static void attrs_set(jar_attrs *a, int64_t name, int64_t value) {
  int32_t idx = attrs_find(a, name);
  if (idx >= 0) {
    a->items[idx].value = value;
    return;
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
  int32_t idx = attrs_find(a, name);
  return idx >= 0 ? a->items[idx].value : 0;
}

static int64_t attrs_del(jar_attrs *a, int64_t name) {
  int32_t idx = attrs_find(a, name);
  if (idx < 0) return 0;
  int64_t old = a->items[idx].value;
  for (int32_t j = idx + 1; j < a->count; j++) a->items[j - 1] = a->items[j];
  a->count--;
  return old;
}

static int32_t is_name_obj(int64_t key) {
  if (key == 0) return 0;
  jc_class *k = jc_class_of(key);
  return k != NULL && k->name != NULL &&
         strcmp(k->name, "java/util/jar/Attributes$Name") == 0;
}

static int32_t is_string_obj(int64_t v) {
  if (v == 0) return 0;
  jc_class *k = jc_class_of(v);
  return k != NULL && k->name != NULL && strcmp(k->name, "java/lang/String") == 0;
}

static int64_t attr_name_obj_string(int64_t key) {
  if (key == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)key + 8);
}

static void validate_attr_name_str(int64_t name) {
  if (name == 0) jc_throw_null();
  jc_string *s = (jc_string *)(intptr_t)name;
  if (s->length == 0 || s->length > 70) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "invalid name");
  }
  for (int32_t i = 0; i < s->length; i++) {
    uint32_t c = s->chars[i];
    int ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
             (c >= '0' && c <= '9') || c == '_' || c == '-';
    if (!ok) {
      jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "invalid name");
    }
  }
}

static int64_t attrs_collect_keys(jar_attrs *a) {
  jc_map *m = (jc_map *)jc_alloc(jc_class_for_name("java/util/HashMap"));
  jc_map_init((int64_t)(intptr_t)m);
  jc_class *nk = jc_class_for_name("java/util/jar/Attributes$Name");
  for (int32_t i = 0; i < a->count; i++) {
    int64_t nameObj = 0;
    if (a->items[i].name != 0) {
      nameObj = (int64_t)(intptr_t)jc_alloc(nk);
      jc_jattr_name_init(nameObj, a->items[i].name);
    }
    jc_map_put((int64_t)(intptr_t)m, nameObj, a->items[i].value);
  }
  return (int64_t)(intptr_t)m;
}

int64_t jc_jattrs_getValue(int64_t o, int64_t key) {
  if (key != 0 && !is_name_obj(key)) return 0;
  return attrs_get(attrs_of(o), key == 0 ? 0 : attr_name_obj_string(key));
}

int64_t jc_jattrs_getValue_str(int64_t o, int64_t key) {
  if (key == 0) jc_throw_null();
  validate_attr_name_str(key);
  return attrs_get(attrs_of(o), key);
}

int64_t jc_jattrs_put(int64_t o, int64_t key, int64_t value) {
  if ((key != 0 && !is_name_obj(key)) || (value != 0 && !is_string_obj(value))) {
    jc_throw_class(jc_class_for_name("java/lang/ClassCastException"), "attributes require Name/String");
  }
  jar_attrs *a = attrs_of(o);
  int64_t k = key == 0 ? 0 : attr_name_obj_string(key);
  int64_t old = attrs_del(a, k);
  attrs_set(a, k, value);
  return old;
}

int64_t jc_jattrs_putValue(int64_t o, int64_t key, int64_t value) {
  if (key == 0) jc_throw_null();
  validate_attr_name_str(key);
  jar_attrs *a = attrs_of(o);
  int64_t old = attrs_del(a, key);
  attrs_set(a, key, value);
  return old;
}

int64_t jc_jattrs_get(int64_t o, int64_t key) {
  if (key != 0 && !is_name_obj(key)) return 0;
  return attrs_get(attrs_of(o), key == 0 ? 0 : attr_name_obj_string(key));
}

int32_t jc_jattrs_containsKey(int64_t o, int64_t key) {
  if (key != 0 && !is_name_obj(key)) return 0;
  return attrs_find(attrs_of(o), key == 0 ? 0 : attr_name_obj_string(key)) >= 0;
}

int64_t jc_jattrs_remove(int64_t o, int64_t key) {
  if (key != 0 && !is_name_obj(key)) return 0;
  return attrs_del(attrs_of(o), key == 0 ? 0 : attr_name_obj_string(key));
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
  buf[0] = 0;
  if (a->count > 0) {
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
  }
  buf[len] = 0;
  return (int64_t)(intptr_t)jc_string_from_utf8(buf, (int32_t)len);
}

int32_t jc_jattrs_containsValue(int64_t o, int64_t value) {
  jar_attrs *a = attrs_of(o);
  for (int32_t i = 0; i < a->count; i++) {
    if (jc_obj_equals(a->items[i].value, value)) return 1;
  }
  return 0;
}

void jc_jattrs_putAll(int64_t o, int64_t other) {
  if (other == 0) jc_throw_null();
  jc_class *k = jc_class_of(other);
  if (k == NULL || k->name == NULL || strcmp(k->name, "java/util/jar/Attributes") != 0) {
    jc_throw_class(jc_class_for_name("java/lang/ClassCastException"), "not Attributes");
  }
  jar_attrs *sa = attrs_of(other);
  jar_attrs *da = attrs_of(o);
  for (int32_t i = 0; i < sa->count; i++) attrs_set(da, sa->items[i].name, sa->items[i].value);
}

int64_t jc_jattrs_keySet(int64_t o) {
  return jc_map_keySet(attrs_collect_keys(attrs_of(o)));
}

int64_t jc_jattrs_values(int64_t o) {
  return jc_map_values(attrs_collect_keys(attrs_of(o)));
}

int64_t jc_jattrs_entrySet(int64_t o) {
  return jc_map_entrySet(attrs_collect_keys(attrs_of(o)));
}

int32_t jc_jattrs_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (o == 0 || other == 0) return 0;
  jc_class *ok = jc_class_of(other);
  if (ok == NULL || ok->name == NULL || strcmp(ok->name, "java/util/jar/Attributes") != 0) return 0;
  jar_attrs *a = attrs_of(o);
  jar_attrs *b = attrs_of(other);
  if (a->count != b->count) return 0;
  for (int32_t i = 0; i < a->count; i++) {
    int32_t bi = attrs_find(b, a->items[i].name);
    if (bi < 0 || !jc_obj_equals(a->items[i].value, b->items[bi].value)) return 0;
  }
  return 1;
}

static int32_t attr_name_hash(int64_t s) {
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

int32_t jc_jattrs_hashCode(int64_t o) {
  jar_attrs *a = attrs_of(o);
  int32_t h = 0;
  for (int32_t i = 0; i < a->count; i++) {
    int32_t kh = attr_name_hash(a->items[i].name);
    int32_t vh = a->items[i].value ? jc_str_hashCode(a->items[i].value) : 0;
    h += kh ^ vh;
  }
  return h;
}

int64_t jc_jattrs_clone(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_class *k = jc_class_for_name("java/util/jar/Attributes");
  int64_t n = (int64_t)(intptr_t)jc_alloc(k);
  jc_jattrs_init_copy(n, o);
  return n;
}

/* Attributes.Name */
void jc_jattr_name_init(int64_t o, int64_t name) {
  if (o == 0) jc_throw_null();
  validate_attr_name_str(name);
  *(int64_t *)((char *)(intptr_t)o + 8) = name;
}

int64_t jc_jattr_name_toString(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}

int32_t jc_jattr_name_equals(int64_t o, int64_t other) {
  if (o == 0 || other == 0) return 0;
  jc_class *k = jc_class_of(other);
  if (k == NULL || k->name == NULL || strcmp(k->name, "java/util/jar/Attributes$Name") != 0) return 0;
  int64_t a = *(int64_t *)((char *)(intptr_t)o + 8);
  int64_t b = *(int64_t *)((char *)(intptr_t)other + 8);
  return str_case_eq(a, b);
}

int32_t jc_jattr_name_hashCode(int64_t o) {
  if (o == 0) return 0;
  int64_t s = *(int64_t *)((char *)(intptr_t)o + 8);
  return attr_name_hash(s);
}

static const char *g_attr_name_order[] = {
    "Manifest-Version", "Main-Class", "Signature-Version", "Class-Path",
    "Implementation-Title", "Implementation-Version", "Implementation-Vendor",
    "Specification-Title", "Specification-Version", "Specification-Vendor",
    "Sealed", "Content-Type", "Created-By", "Built-By", "Automatic-Module-Name",
    "Multi-Release", "Extension-List", "Extension-Name",
    "Extension-Installation", "Implementation-Vendor-Id", "Implementation-URL"};
#define ATTR_NAME_COUNT 21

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
    if (jc_str_equals(m->entries[i].name, name)) return m->entries[i].attrs;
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

static int32_t manifest_name_valid(const uint8_t *p, int32_t len) {
  if (len <= 0 || len > 70) return 0;
  for (int32_t i = 0; i < len; i++) {
    uint8_t c = p[i];
    int32_t ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                 (c >= '0' && c <= '9') || c == '_' || c == '-';
    if (!ok) return 0;
  }
  return 1;
}

static void manifest_process_line(jar_manifest *m, const uint8_t *line, int32_t llen,
                                  int32_t *state, int64_t *currentAttrs) {
  int32_t colon = -1;
  for (int32_t k = 0; k < llen; k++) {
    if (line[k] == ':') { colon = k; break; }
  }
  if (colon < 0) throw_io("invalid header field");
  if (!manifest_name_valid(line, colon)) throw_io("invalid header field name");
  int32_t kl = colon;
  int32_t vo = kl + 1;
  while (vo < llen && (line[vo] == ' ' || line[vo] == '\t')) vo++;
  while (llen > vo && (line[llen - 1] == ' ' || line[llen - 1] == '\t')) llen--;
  int32_t vlen = llen > vo ? llen - vo : 0;
  int64_t key = manifest_bytes_to_jstr(line, kl);
  int64_t val = manifest_bytes_to_jstr(line + vo, vlen);
  if (*state == 1) {
    if (!utf8_case_eq(line, kl, "Name")) throw_io("invalid manifest format");
    if (vlen == 0) throw_io("invalid manifest format");
    *currentAttrs = manifest_new_entry_attrs(m, val);
    *state = 2;
    return;
  }
  if (*state == 2 && utf8_case_eq(line, kl, "Name")) {
    if (vlen == 0) throw_io("invalid manifest format");
    *currentAttrs = manifest_new_entry_attrs(m, val);
    return;
  }
  attrs_set(attrs_of(*currentAttrs), key, val);
}

static void manifest_parse_bytes(jar_manifest *m, const uint8_t *data, int32_t len) {
  int32_t pos = 0;
  int32_t state = 0; /* 0=main attrs, 1=expect entry Name, 2=entry attrs */
  int64_t currentAttrs = m->mainAttrs;
  char *line = (char *)GC_MALLOC((size_t)len + 2);
  int32_t llen = 0;
  int32_t hasLine = 0;

  while (pos < len) {
    int32_t start = pos;
    while (pos < len && data[pos] != '\n' && data[pos] != '\r') pos++;
    int32_t end = pos;
    if (pos < len) {
      if (data[pos] == '\r') {
        pos++;
        if (pos < len && data[pos] == '\n') pos++;
      } else {
        pos++;
      }
    }
    int32_t plen = end - start;
    if (plen == 0) {
      if (hasLine) {
        manifest_process_line(m, (const uint8_t *)line, llen, &state, &currentAttrs);
        hasLine = 0;
        llen = 0;
      }
      state = 1;
      currentAttrs = m->mainAttrs;
      continue;
    }
    if (data[start] == ' ') {
      if (!hasLine) throw_io("misplaced continuation line");
      if (llen + plen - 1 <= len) {
        memcpy(line + llen, data + start + 1, (size_t)(plen - 1));
        llen += plen - 1;
      }
      continue;
    }
    if (hasLine) {
      manifest_process_line(m, (const uint8_t *)line, llen, &state, &currentAttrs);
    }
    memcpy(line, data + start, (size_t)plen);
    llen = plen;
    hasLine = 1;
  }
  if (hasLine) {
    manifest_process_line(m, (const uint8_t *)line, llen, &state, &currentAttrs);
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
  jar_manifest *sm = manifest_of(src);
  jar_manifest *dm = manifest_of(o);
  jc_jattrs_init_copy(dm->mainAttrs, sm->mainAttrs);
  int64_t map = (sm->entriesMap != 0) ? sm->entriesMap : 0;
  if (map != 0) {
    jc_map *em = (jc_map *)(intptr_t)map;
    for (int32_t i = 0; i < em->size; i++) {
      int64_t k = em->keys[i];
      int64_t attrs = manifest_new_entry_attrs(dm, k);
      jc_jattrs_init_copy(attrs, em->vals[i]);
    }
  } else {
    for (int32_t i = 0; i < sm->entryCount; i++) {
      int64_t attrs = manifest_new_entry_attrs(dm, sm->entries[i].name);
      jc_jattrs_init_copy(attrs, sm->entries[i].attrs);
    }
  }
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
  if (name == 0) return 0;
  if (m->entriesMap != 0) return jc_map_get(m->entriesMap, name);
  for (int32_t i = 0; i < m->entryCount; i++) {
    if (jc_str_equals(m->entries[i].name, name)) return m->entries[i].attrs;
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

static int64_t manifest_entries_map(jar_manifest *m) {
  if (m->entriesMap != 0) return m->entriesMap;
  jc_class *mk = jc_class_for_name("java/util/HashMap");
  int64_t map = (int64_t)(intptr_t)jc_alloc(mk);
  jc_map_init(map);
  for (int32_t i = 0; i < m->entryCount; i++)
    jc_map_put(map, m->entries[i].name, m->entries[i].attrs);
  return map;
}

int32_t jc_manifest_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (o == 0 || other == 0) return 0;
  jc_class *ok = jc_class_of(other);
  if (ok == NULL || ok->name == NULL || strcmp(ok->name, "java/util/jar/Manifest") != 0) return 0;
  jar_manifest *a = manifest_of(o);
  jar_manifest *b = manifest_of(other);
  if (!jc_jattrs_equals(a->mainAttrs, b->mainAttrs)) return 0;
  int64_t amap = manifest_entries_map(a);
  int64_t bmap = manifest_entries_map(b);
  jc_map *ma = (jc_map *)(intptr_t)amap;
  jc_map *mb = (jc_map *)(intptr_t)bmap;
  if (ma->size != mb->size) return 0;
  for (int32_t i = 0; i < ma->size; i++) {
    int64_t bv = jc_map_get(bmap, ma->keys[i]);
    if (bv == 0 || !jc_jattrs_equals(ma->vals[i], bv)) return 0;
  }
  return 1;
}

int32_t jc_manifest_hashCode(int64_t o) {
  jar_manifest *m = manifest_of(o);
  int32_t h = jc_jattrs_hashCode(m->mainAttrs);
  int64_t map = manifest_entries_map(m);
  jc_map *em = (jc_map *)(intptr_t)map;
  for (int32_t i = 0; i < em->size; i++) {
    int32_t kh = em->keys[i] ? jc_str_hashCode(em->keys[i]) : 0;
    h += kh ^ jc_jattrs_hashCode(em->vals[i]);
  }
  return h;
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

static void mb_wrapped(mbuf *b, const uint8_t *p, int32_t n) {
  if (n <= 0) {
    mb_put(b, "\r\n", 2);
    return;
  }
  int32_t pos = 0;
  int32_t first = 1;
  while (pos < n) {
    int32_t max = first ? 72 : 71;
    int32_t take = n - pos;
    if (take > max) take = max;
    while (take > 0 && pos + take < n && ((p[pos + take] & 0xC0) == 0x80)) take--;
    if (take <= 0) take = max;
    if (!first) mb_put(b, " ", 1);
    mb_put(b, (const char *)(p + pos), take);
    mb_put(b, "\r\n", 2);
    pos += take;
    first = 0;
  }
}

static void mb_line(mbuf *b, int64_t name, int64_t value) {
  if (name == 0) jc_throw_null();
  int32_t nl = 0, vl = 0;
  char *ns = jstr_utf8(name, &nl);
  const char *vs = value == 0 ? "null" : jstr_utf8(value, &vl);
  if (value == 0) vl = 4;
  int32_t total = nl + 2 + vl;
  uint8_t *line = (uint8_t *)GC_MALLOC((size_t)(total > 0 ? total : 1));
  if (nl > 0) memcpy(line, ns, (size_t)nl);
  if (total >= nl + 2) {
    line[nl] = ':';
    line[nl + 1] = ' ';
  }
  if (vl > 0) memcpy(line + nl + 2, vs, (size_t)vl);
  mb_wrapped(b, line, total);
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
