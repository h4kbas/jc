/* Standard charsets, Charset/Encoder/Decoder, CharBuffer and CharsetProvider. */
#include "jc.h"
#include "jc_charset_tables.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct jc_charset_info {
  const jc_charset_table_entry *t;
  uint16_t *single_enc;
} jc_charset_info;

static jc_charset_info g_infos[JC_CHARSET_TABLE_LEN];
static int32_t g_infos_ready;
static int64_t g_charset_cache[JC_CHARSET_TABLE_LEN];

static void init_infos(void) {
  if (g_infos_ready) return;
  for (int32_t i = 0; i < JC_CHARSET_TABLE_LEN; i++) {
    g_infos[i].t = &JC_CHARSET_TABLE[i];
    g_infos[i].single_enc = NULL;
  }
  g_infos_ready = 1;
}

static char lower_ascii(char c) {
  return (c >= 'A' && c <= 'Z') ? (char)(c + ('a' - 'A')) : c;
}

static int eq_icase(const char *a, const char *b, size_t n) {
  for (size_t i = 0; i < n; i++) {
    if (a[i] == '\0' || b[i] == '\0') return 0;
    if (lower_ascii(a[i]) != lower_ascii(b[i])) return 0;
  }
  return 1;
}

static int streq_icase(const char *a, const char *b, size_t blen) {
  size_t alen = strlen(a);
  if (alen != blen) return 0;
  return eq_icase(a, b, alen);
}

static jc_charset_info *find_info(const char *name) {
  init_infos();
  if (name == NULL) return NULL;
  for (int32_t i = 0; i < JC_CHARSET_TABLE_LEN; i++) {
    const jc_charset_table_entry *t = &JC_CHARSET_TABLE[i];
    if (streq_icase(name, t->name, strlen(t->name))) return &g_infos[i];
    const char *p = t->aliases;
    while (p != NULL && *p != '\0') {
      const char *comma = strchr(p, ',');
      size_t len = comma != NULL ? (size_t)(comma - p) : strlen(p);
      if (streq_icase(name, p, len)) return &g_infos[i];
      p = comma != NULL ? comma + 1 : NULL;
    }
  }
  return NULL;
}

static char *str_utf8(int64_t s) {
  if (s == 0) return NULL;
  jc_string *str = (jc_string *)(intptr_t)s;
  char *out = (char *)GC_MALLOC((size_t)str->length * 3 + 1);
  size_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < str->length &&
        str->chars[i + 1] >= 0xDC00 && str->chars[i + 1] <= 0xDFFF) {
      c = 0x10000 + ((c - 0xD800) << 10) + (str->chars[++i] - 0xDC00);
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

static int64_t cstr_str(const char *s) {
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

static int64_t mk_string_u16(const uint16_t *chars, int32_t n) {
  jc_string *s = (jc_string *)jc_alloc(jc_class_for_name("java/lang/String"));
  s->length = n;
  s->hash = 0;
  s->chars = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(n > 0 ? n : 1));
  if (n > 0) memcpy(s->chars, chars, sizeof(uint16_t) * (size_t)n);
  return (int64_t)(intptr_t)s;
}

static int64_t mk_byte_array(const uint8_t *b, int32_t n) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), n, 1);
  if (n > 0) memcpy(a->data, b, (size_t)n);
  return (int64_t)(intptr_t)a;
}

static int64_t mk_char_array(const uint16_t *c, int32_t n) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[C"), n, 2);
  if (n > 0) memcpy(a->data, c, sizeof(uint16_t) * (size_t)n);
  return (int64_t)(intptr_t)a;
}

typedef struct {
  uint8_t *p;
  int32_t n, cap;
} ByteBuf;

typedef struct {
  uint16_t *p;
  int32_t n, cap;
} CharBuf;

static void bbuf_put(ByteBuf *b, uint8_t v) {
  if (b->n == b->cap) {
    int32_t cap = b->cap ? b->cap * 2 : 64;
    b->p = (uint8_t *)realloc(b->p, (size_t)cap);
    b->cap = cap;
  }
  b->p[b->n++] = v;
}

static void cbuf_put(CharBuf *b, uint16_t v) {
  if (b->n == b->cap) {
    int32_t cap = b->cap ? b->cap * 2 : 64;
    b->p = (uint16_t *)realloc(b->p, sizeof(uint16_t) * (size_t)cap);
    b->cap = cap;
  }
  b->p[b->n++] = v;
}

static void cbuf_add(CharBuf *b, const uint16_t *s, int32_t n) {
  for (int32_t i = 0; i < n; i++) cbuf_put(b, s[i]);
}

static uint16_t *single_enc_of(jc_charset_info *ci) {
  if (ci->single_enc == NULL) {
    ci->single_enc = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * 65536);
    for (int32_t i = 0; i < 65536; i++) ci->single_enc[i] = 0xFFFF;
    for (int32_t b = 0; b < 256; b++) {
      uint16_t u = ci->t->single[b];
      if (u != 0xFFFF) ci->single_enc[u] = (uint16_t)b;
    }
    if (strcmp(ci->t->name, "Shift_JIS") == 0) {
      ci->single_enc[0x00A5] = 0x5C;
      ci->single_enc[0x203E] = 0x7E;
    }
  }
  return ci->single_enc;
}

static int32_t dbcs_dec_lookup(const uint32_t *arr, int32_t n, uint16_t pair, uint16_t *out) {
  int32_t lo = 0, hi = n - 1;
  while (lo <= hi) {
    int32_t mid = (lo + hi) / 2;
    uint16_t p = (uint16_t)(arr[mid] & 0xFFFFu);
    if (p == pair) {
      *out = (uint16_t)(arr[mid] >> 16);
      return 1;
    }
    if (p < pair) lo = mid + 1;
    else hi = mid - 1;
  }
  return 0;
}

static int32_t dbcs_enc_lookup(const uint32_t *arr, int32_t n, uint16_t cp, uint16_t *out) {
  int32_t lo = 0, hi = n - 1;
  while (lo <= hi) {
    int32_t mid = (lo + hi) / 2;
    uint16_t u = (uint16_t)(arr[mid] >> 16);
    if (u == cp) {
      *out = (uint16_t)(arr[mid] & 0xFFFFu);
      return 1;
    }
    if (u < cp) lo = mid + 1;
    else hi = mid - 1;
  }
  return 0;
}

static int32_t legal_charset_name(const char *s) {
  if (s == NULL || s[0] == '\0') return 0;
  unsigned char c = (unsigned char)s[0];
  if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) return 0;
  for (const char *p = s + 1; *p != '\0'; p++) {
    unsigned char d = (unsigned char)*p;
    if ((d >= 'A' && d <= 'Z') || (d >= 'a' && d <= 'z') || (d >= '0' && d <= '9') ||
        d == '-' || d == '+' || d == '.' || d == ':' || d == '_') continue;
    return 0;
  }
  return 1;
}

/* ------------------------------------------------------ charset lookup */

static int64_t charset_obj_for_info(jc_charset_info *ci) {
  int32_t id = (int32_t)(ci - g_infos);
  if (g_charset_cache[id] == 0) {
    jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/nio/charset/Charset"));
    *(int64_t *)((char *)o + 8) = cstr_str(ci->t->name);
    *(jc_charset_info **)((char *)o + 16) = ci;
    *(int64_t *)((char *)o + 24) = 0;
    g_charset_cache[id] = (int64_t)(intptr_t)o;
  }
  return g_charset_cache[id];
}

int64_t jc_charset(int32_t id) {
  static const char *std_names[6] = {"UTF-8", "UTF-16", "ISO-8859-1", "US-ASCII",
                                     "UTF-16BE", "UTF-16LE"};
  if (id < 0 || id > 5) id = 0;
  jc_charset_info *ci = find_info(std_names[id]);
  if (ci == NULL) return 0;
  return charset_obj_for_info(ci);
}

static jc_charset_info *info_of(int64_t cs) {
  if (cs == 0) return NULL;
  return *(jc_charset_info **)((char *)(intptr_t)cs + 16);
}

int64_t jc_charset_name(int64_t cs) {
  if (cs == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)cs + 8);
}

void *jc_charset_info_from_obj(int64_t cs) {
  if (cs == 0) return NULL;
  jc_charset_info *ci = info_of(cs);
  if (ci != NULL) return ci;
  /* A custom charset might still use a built-in name. */
  int64_t name = *(int64_t *)((char *)(intptr_t)cs + 8);
  if (name != 0) {
    char *s = str_utf8(name);
    ci = find_info(s);
    if (ci != NULL) return ci;
  }
  return NULL;
}

void *jc_charset_default_info(void) {
  return find_info("UTF-8");
}

int64_t jc_charset_info_name(void *info) {
  jc_charset_info *ci = (jc_charset_info *)info;
  if (ci == NULL) return cstr_str("UTF8");
  if (strcmp(ci->t->name, "UTF-8") == 0) return cstr_str("UTF8");
  return cstr_str(ci->t->name);
}

static void throw_null_charset_name(void) {
  jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"),
                 "Null charset name");
}

static int64_t provider_charset_forName(int64_t nameStr);
static void load_providers(void);

int64_t jc_charset_forName(int64_t name) {
  if (name == 0) { throw_null_charset_name(); return 0; }
  char *nm = str_utf8(name);
  if (!legal_charset_name(nm)) {
    jc_throw_class(jc_class_for_name("java/nio/charset/IllegalCharsetNameException"), nm);
    return 0;
  }
  jc_charset_info *ci = find_info(nm);
  if (ci != NULL) return charset_obj_for_info(ci);
  int64_t custom = provider_charset_forName(name);
  if (custom != 0) return custom;
  jc_throw_class(jc_class_for_name("java/nio/charset/UnsupportedCharsetException"), nm);
  return 0;
}

int64_t jc_charset_forName_or(int64_t name, int64_t fallback) {
  if (name == 0) { throw_null_charset_name(); return 0; }
  char *nm = str_utf8(name);
  if (!legal_charset_name(nm)) return fallback;
  jc_charset_info *ci = find_info(nm);
  if (ci != NULL) return charset_obj_for_info(ci);
  int64_t custom = provider_charset_forName(name);
  return custom != 0 ? custom : fallback;
}

int32_t jc_charset_isSupported(int64_t name) {
  if (name == 0) { throw_null_charset_name(); return 0; }
  char *nm = str_utf8(name);
  if (!legal_charset_name(nm)) {
    jc_throw_class(jc_class_for_name("java/nio/charset/IllegalCharsetNameException"), nm);
    return 0;
  }
  if (find_info(nm) != NULL) return 1;
  return provider_charset_forName(name) != 0;
}

int64_t jc_charset_default(void) { return jc_charset(0); }

void jc_charset_init(int64_t o, int64_t name, int64_t aliases) {
  if (o == 0 || name == 0) jc_throw_null();
  char *nm = str_utf8(name);
  if (!legal_charset_name(nm)) {
    jc_throw_class(jc_class_for_name("java/nio/charset/IllegalCharsetNameException"), nm);
    return;
  }
  *(int64_t *)((char *)(intptr_t)o + 8) = name;
  *(jc_charset_info **)((char *)(intptr_t)o + 16) = NULL;
  *(int64_t *)((char *)(intptr_t)o + 24) = aliases;
}

static int64_t new_hashset(void) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/HashSet"));
  jc_hashset_init((int64_t)(intptr_t)o);
  return (int64_t)(intptr_t)o;
}

int64_t jc_charset_aliases(int64_t cs) {
  if (cs == 0) jc_throw_null();
  jc_charset_info *ci = info_of(cs);
  if (ci != NULL) {
    int64_t cached = *(int64_t *)((char *)(intptr_t)cs + 24);
    if (cached != 0) return cached;
    int64_t set = new_hashset();
    const char *p = ci->t->aliases;
    while (p != NULL && *p != '\0') {
      const char *comma = strchr(p, ',');
      int32_t len = comma != NULL ? (int32_t)(comma - p) : (int32_t)strlen(p);
      char buf[256];
      if (len > 250) len = 250;
      memcpy(buf, p, (size_t)len);
      buf[len] = '\0';
      jc_set_add(set, cstr_str(buf));
      p = comma != NULL ? comma + 1 : NULL;
    }
    *(int64_t *)((char *)(intptr_t)cs + 24) = set;
    return set;
  }
  int64_t set = new_hashset();
  int64_t arr = *(int64_t *)((char *)(intptr_t)cs + 24);
  if (arr != 0) {
    jc_array *a = (jc_array *)(intptr_t)arr;
    int64_t *slots = (int64_t *)a->data;
    for (int32_t i = 0; i < a->length; i++) jc_set_add(set, slots[i]);
  }
  return set;
}

int32_t jc_charset_isRegistered(int64_t cs) {
  (void)cs;
  return 1;
}

static int32_t name_eq(int64_t a, int64_t b) {
  if (a == 0 || b == 0) return 0;
  char *x = str_utf8(a);
  char *y = str_utf8(b);
  return streq_icase(x, y, strlen(y));
}

int32_t jc_charset_contains(int64_t cs, int64_t other) {
  if (cs == 0 || other == 0) jc_throw_null();
  jc_charset_info *ci = info_of(cs);
  void *fn = jc_reflect_method_fn(jc_class_of(cs), "contains", "(Ljava/nio/charset/Charset;)Z");
  if (ci == NULL && fn != NULL && jc_class_of(cs) != jc_class_for_name("java/nio/charset/Charset")) {
    return ((int32_t (*)(int64_t, int64_t))fn)(cs, other) != 0 ? 1 : 0;
  }
  int64_t n1 = jc_charset_name(cs);
  int64_t n2 = jc_charset_name(other);
  if (name_eq(n1, n2)) return 1;
  char *a = str_utf8(n1);
  char *b = str_utf8(n2);
  int32_t r = 0;
  if (streq_icase(a, "UTF-8", 5)) {
    r = streq_icase(b, "US-ASCII", 8) || streq_icase(b, "ISO-8859-1", 10);
  } else if (streq_icase(a, "ISO-8859-1", 10)) {
    r = streq_icase(b, "US-ASCII", 8);
  }
  return r;
}

int32_t jc_charset_compareTo(int64_t cs, int64_t other) {
  if (cs == 0 || other == 0) jc_throw_null();
  char *a = str_utf8(jc_charset_name(cs));
  char *b = str_utf8(jc_charset_name(other));
  for (;; a++, b++) {
    int ca = (unsigned char)*a, cb = (unsigned char)*b;
    int la = (ca >= 'A' && ca <= 'Z') ? ca + 32 : ca;
    int lb = (cb >= 'A' && cb <= 'Z') ? cb + 32 : cb;
    if (la != lb) return la < lb ? -1 : 1;
    if (la == 0) return 0;
  }
}

int32_t jc_charset_hashCode(int64_t cs) {
  if (cs == 0) jc_throw_null();
  return jc_str_hashCode(jc_charset_name(cs));
}

int32_t jc_charset_equals(int64_t cs, int64_t other) {
  if (cs == 0) jc_throw_null();
  if (other == 0) return 0;
  if (cs == other) return 1;
  jc_class *k = jc_class_of(other);
  if (k == NULL || (strcmp(k->name, "java/nio/charset/Charset") != 0 && info_of(other) == NULL)) {
    /* custom Charset subclasses also compare by canonical name */
  }
  return name_eq(jc_charset_name(cs), jc_charset_name(other));
}

/* --------------------------------------------------------- conversion */

static void put_utf8(ByteBuf *out, uint32_t cp) {
  if (cp < 0x80) {
    bbuf_put(out, (uint8_t)cp);
  } else if (cp < 0x800) {
    bbuf_put(out, (uint8_t)(0xC0 | (cp >> 6)));
    bbuf_put(out, (uint8_t)(0x80 | (cp & 0x3F)));
  } else if (cp < 0x10000) {
    bbuf_put(out, (uint8_t)(0xE0 | (cp >> 12)));
    bbuf_put(out, (uint8_t)(0x80 | ((cp >> 6) & 0x3F)));
    bbuf_put(out, (uint8_t)(0x80 | (cp & 0x3F)));
  } else {
    bbuf_put(out, (uint8_t)(0xF0 | (cp >> 18)));
    bbuf_put(out, (uint8_t)(0x80 | ((cp >> 12) & 0x3F)));
    bbuf_put(out, (uint8_t)(0x80 | ((cp >> 6) & 0x3F)));
    bbuf_put(out, (uint8_t)(0x80 | (cp & 0x3F)));
  }
}

static void put_repl_bytes(ByteBuf *out, const uint8_t *repl, int32_t replLen) {
  if (repl != NULL && replLen > 0) {
    for (int32_t i = 0; i < replLen; i++) bbuf_put(out, repl[i]);
  } else {
    bbuf_put(out, '?');
  }
}

static void put_repl_chars(CharBuf *out, const uint16_t *repl, int32_t replLen) {
  if (repl != NULL && replLen > 0) cbuf_add(out, repl, replLen);
  else cbuf_put(out, 0xFFFD);
}

/* encode_units converts UTF-16 code units. Returns 0 on success, or 1
 * (malformed input) / 2 (unmappable character) when an action is REPORT. */
static int32_t encode_units(const uint16_t *chars, int32_t n, jc_charset_info *ci,
                            int32_t malformedAction, int32_t unmappableAction,
                            const uint8_t *repl, int32_t replLen,
                            int32_t writeBom, ByteBuf *out) {
  if (ci->t->kind == 5 && writeBom) {
    bbuf_put(out, 0xFE);
    bbuf_put(out, 0xFF);
  }
  for (int32_t i = 0; i < n; i++) {
    uint16_t c = chars[i];
    uint32_t cp = c;
    int32_t units = 1;
    if (c >= 0xD800 && c <= 0xDBFF) {
      if (i + 1 < n && chars[i + 1] >= 0xDC00 && chars[i + 1] <= 0xDFFF) {
        cp = 0x10000u + ((uint32_t)(c - 0xD800) << 10) + (uint32_t)(chars[i + 1] - 0xDC00);
        units = 2;
      } else {
        if (malformedAction == 2) return 1;
        if (malformedAction == 1) put_repl_bytes(out, repl, replLen);
        i += units - 1;
        continue;
      }
    } else if (c >= 0xDC00 && c <= 0xDFFF) {
      if (malformedAction == 2) return 1;
      if (malformedAction == 1) put_repl_bytes(out, repl, replLen);
      continue;
    }

    int32_t ok = 0;
    switch (ci->t->kind) {
      case 2: /* UTF-8 */
        put_utf8(out, cp);
        ok = 1;
        break;
      case 3: /* UTF-16BE */
      case 4: /* UTF-16LE */
      case 5: /* UTF-16 (BOM written above, big endian) */ {
        int32_t le = ci->t->kind == 4;
        if (cp >= 0x10000) {
          uint16_t hi = (uint16_t)(0xD800 + ((cp - 0x10000) >> 10));
          uint16_t lo = (uint16_t)(0xDC00 + ((cp - 0x10000) & 0x3FF));
          if (le) {
            bbuf_put(out, (uint8_t)(hi & 0xFF)); bbuf_put(out, (uint8_t)(hi >> 8));
            bbuf_put(out, (uint8_t)(lo & 0xFF)); bbuf_put(out, (uint8_t)(lo >> 8));
          } else {
            bbuf_put(out, (uint8_t)(hi >> 8)); bbuf_put(out, (uint8_t)(hi & 0xFF));
            bbuf_put(out, (uint8_t)(lo >> 8)); bbuf_put(out, (uint8_t)(lo & 0xFF));
          }
        } else {
          if (le) {
            bbuf_put(out, (uint8_t)(cp & 0xFF)); bbuf_put(out, (uint8_t)(cp >> 8));
          } else {
            bbuf_put(out, (uint8_t)(cp >> 8)); bbuf_put(out, (uint8_t)(cp & 0xFF));
          }
        }
        ok = 1;
        break;
      }
      case 0: /* single byte */
        if (cp <= 0xFFFF) {
          uint16_t b = single_enc_of(ci)[cp];
          if (b != 0xFFFF) {
            bbuf_put(out, (uint8_t)b);
            ok = 1;
          }
        }
        break;
      case 1: /* DBCS */
        if (cp <= 0xFFFF) {
          uint16_t b = single_enc_of(ci)[cp];
          if (b != 0xFFFF) {
            bbuf_put(out, (uint8_t)b);
            ok = 1;
          } else {
            uint16_t pair = 0;
            if (dbcs_enc_lookup(ci->t->enc, ci->t->enc_len, (uint16_t)cp, &pair)) {
              bbuf_put(out, (uint8_t)(pair >> 8));
              bbuf_put(out, (uint8_t)(pair & 0xFF));
              ok = 1;
            }
          }
        }
        break;
    }
    if (!ok) {
      if (unmappableAction == 2) return 2;
      if (unmappableAction == 1) put_repl_bytes(out, repl, replLen);
    }
    i += units - 1;
  }
  return 0;
}

/* decode_bytes converts a byte buffer into UTF-16 code units. Returns 0 or 1
 * when malformed input action is REPORT. */
static int32_t decode_bytes(const uint8_t *data, int32_t n, jc_charset_info *ci,
                            int32_t malformedAction, const uint16_t *repl, int32_t replLen,
                            CharBuf *out) {
  int32_t i = 0;
  if (ci->t->kind == 3 || ci->t->kind == 4 || ci->t->kind == 5) {
    int le = ci->t->kind == 4;
    if (ci->t->kind == 5) {
      if (n >= 2) {
        if (data[0] == 0xFE && data[1] == 0xFF) {
          i = 2;
        } else if (data[0] == 0xFF && data[1] == 0xFE) {
          i = 2;
          le = 1;
        }
      }
    }
    while (i < n) {
      if (i + 1 >= n) {
        if (malformedAction == 2) return 1;
        if (malformedAction == 1) put_repl_chars(out, repl, replLen);
        i = n;
        break;
      }
      uint16_t u = le ? (uint16_t)(data[i] | (data[i + 1] << 8))
                      : (uint16_t)((data[i] << 8) | data[i + 1]);
      if (u >= 0xD800 && u <= 0xDBFF) {
        if (i + 3 < n) {
          uint16_t v = le ? (uint16_t)(data[i + 2] | (data[i + 3] << 8))
                          : (uint16_t)((data[i + 2] << 8) | data[i + 3]);
          if (v >= 0xDC00 && v <= 0xDFFF) {
            cbuf_put(out, u);
            cbuf_put(out, v);
          } else {
            if (malformedAction == 2) return 1;
            if (malformedAction == 1) put_repl_chars(out, repl, replLen);
          }
          i += 4;
        } else {
          if (malformedAction == 2) return 1;
          if (malformedAction == 1) put_repl_chars(out, repl, replLen);
          i = n;
        }
        continue;
      }
      if (u >= 0xDC00 && u <= 0xDFFF) {
        if (malformedAction == 2) return 1;
        if (malformedAction == 1) put_repl_chars(out, repl, replLen);
        i += 2;
        continue;
      }
      cbuf_put(out, u);
      i += 2;
    }
    return 0;
  }
  if (ci->t->kind == 2) { /* UTF-8 */
    while (i < n) {
      uint8_t b0 = data[i];
      if (b0 < 0x80) {
        cbuf_put(out, b0);
        i++;
        continue;
      }
      int32_t need = 0;
      uint32_t cp = 0;
      uint8_t lo = 0x80, hi = 0xBF;
      if (b0 >= 0xC2 && b0 <= 0xDF) {
        need = 1; cp = b0 & 0x1F;
      } else if (b0 == 0xE0) {
        need = 2; cp = b0 & 0x0F; lo = 0xA0;
      } else if (b0 >= 0xE1 && b0 <= 0xEF) {
        need = 2; cp = b0 & 0x0F;
      } else if (b0 == 0xF0) {
        need = 3; cp = b0 & 0x07; lo = 0x90;
      } else if (b0 >= 0xF1 && b0 <= 0xF3) {
        need = 3; cp = b0 & 0x07;
      } else if (b0 == 0xF4) {
        need = 3; cp = b0 & 0x07; hi = 0x8F;
      }
      int32_t consumed = 1;
      int32_t valid = need > 0;
      if (valid) {
        if (i + 1 >= n || data[i + 1] < lo || data[i + 1] > hi) {
          valid = 0;
        } else {
          cp = (cp << 6) | (data[i + 1] & 0x3F);
          consumed = 2;
          for (int32_t k = 2; k <= need; k++) {
            if (i + consumed >= n) break;
            uint8_t b = data[i + consumed];
            if (b < 0x80 || b > 0xBF) break;
            cp = (cp << 6) | (b & 0x3F);
            consumed++;
          }
          if (consumed < need + 1) valid = 0;
        }
      }
      if (valid && cp >= 0xD800 && cp <= 0xDFFF) valid = 0;
      if (!valid) {
        if (malformedAction == 2) return 1;
        if (malformedAction == 1) put_repl_chars(out, repl, replLen);
        i += consumed;
        continue;
      }
      if (cp >= 0x10000) {
        cp -= 0x10000;
        cbuf_put(out, (uint16_t)(0xD800 + (cp >> 10)));
        cbuf_put(out, (uint16_t)(0xDC00 + (cp & 0x3FF)));
      } else {
        cbuf_put(out, (uint16_t)cp);
      }
      i += consumed;
    }
    return 0;
  }
  if (ci->t->kind == 0) { /* single byte */
    for (; i < n; i++) {
      uint16_t u = ci->t->single[data[i]];
      if (u == 0xFFFF) {
        if (malformedAction == 2) return 1;
        if (malformedAction == 1) put_repl_chars(out, repl, replLen);
      } else {
        cbuf_put(out, u);
      }
    }
    return 0;
  }
  /* DBCS */
  while (i < n) {
    uint8_t b1 = data[i];
    uint16_t u = ci->t->single[b1];
    if (u != 0xFFFF) {
      cbuf_put(out, u);
      i++;
      continue;
    }
    if (i + 1 < n) {
      uint16_t pair = (uint16_t)(((uint16_t)b1 << 8) | data[i + 1]);
      uint16_t outu = 0;
      if (dbcs_dec_lookup(ci->t->dec, ci->t->dec_len, pair, &outu)) {
        cbuf_put(out, outu);
        i += 2;
        continue;
      }
    }
    if (malformedAction == 2) return 1;
    if (malformedAction == 1) put_repl_chars(out, repl, replLen);
    i++;
  }
  return 0;
}

static int64_t decode_to_string_obj(const uint8_t *data, int32_t n, jc_charset_info *ci,
                                    int32_t action, const uint16_t *repl, int32_t replLen) {
  CharBuf out = {0};
  int32_t err = decode_bytes(data, n, ci, action, repl, replLen, &out);
  if (err == 1) {
    free(out.p);
    jc_throw_class(jc_class_for_name("java/nio/charset/MalformedInputException"), "malformed input");
    return 0;
  }
  int64_t s = mk_string_u16(out.p, out.n);
  free(out.p);
  return s;
}

static int64_t encode_to_byte_array(const uint16_t *chars, int32_t n, jc_charset_info *ci,
                                    int32_t malformedAction, int32_t unmappableAction,
                                    const uint8_t *repl, int32_t replLen, int32_t writeBom,
                                    int32_t throwOnError) {
  ByteBuf out = {0};
  int32_t err = encode_units(chars, n, ci, malformedAction, unmappableAction,
                             repl, replLen, writeBom, &out);
  if (err != 0) {
    free(out.p);
    if (throwOnError) {
      if (err == 1) jc_throw_class(jc_class_for_name("java/nio/charset/MalformedInputException"), "malformed input");
      else jc_throw_class(jc_class_for_name("java/nio/charset/UnmappableCharacterException"), "unmappable character");
      return 0;
    }
  }
  int64_t arr = mk_byte_array(out.p, out.n);
  free(out.p);
  return arr;
}

static int64_t bb_remaining_to_byte_array(int64_t bb) {
  int32_t pos = jc_bb_position(bb);
  int32_t lim = jc_bb_limit(bb);
  jc_array *a = (jc_array *)(intptr_t)jc_bb_array(bb);
  int32_t n = lim - pos;
  if (n < 0) n = 0;
  jc_array *out = (jc_array *)jc_newarray(jc_class_for_name("[B"), n, 1);
  if (n > 0) memcpy(out->data, (uint8_t *)a->data + pos, (size_t)n);
  return (int64_t)(intptr_t)out;
}

/* Public conversion helpers used by String, Files and reader/writer. */
int64_t jc_charset_decode_bytes_obj(const uint8_t *data, int32_t n, int64_t csObj) {
  jc_charset_info *ci = jc_charset_info_from_obj(csObj) != NULL
                             ? (jc_charset_info *)jc_charset_info_from_obj(csObj)
                             : NULL;
  if (ci != NULL) {
    uint16_t repl = 0xFFFD;
    return decode_to_string_obj(data, n, ci, 1, &repl, 1);
  }
  if (csObj != 0) {
    int64_t dec = jc_charset_newDecoder(csObj);
    jc_decoder_onMalformed(dec, jc_coding_action(1));
    jc_decoder_onUnmappable(dec, jc_coding_action(1));
    int64_t arr = mk_byte_array(data, n);
    int64_t bb = jc_bb_wrap(arr);
    int64_t cb = jc_decoder_decode(dec, bb);
    return jc_cb_toString(cb);
  }
  ci = find_info("UTF-8");
  uint16_t repl = 0xFFFD;
  return decode_to_string_obj(data, n, ci, 1, &repl, 1);
}

int64_t jc_charset_decode_string_cs(int64_t s, int64_t csObj) {
  if (s == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)s;
  return jc_charset_decode_bytes_obj((const uint8_t *)a->data, a->length, csObj);
}

int64_t jc_str_getbytes_cs(int64_t s, int64_t cs) {
  if (s == 0) jc_throw_null();
  jc_charset_info *ci = (jc_charset_info *)jc_charset_info_from_obj(cs);
  if (ci == NULL) {
    int64_t enc = jc_charset_newEncoder(cs);
    jc_encoder_onMalformed(enc, jc_coding_action(1));
    jc_encoder_onUnmappable(enc, jc_coding_action(1));
    int64_t cb = jc_cb_wrap_seq(s);
    int64_t bb = jc_encoder_encode(enc, cb);
    return bb_remaining_to_byte_array(bb);
  }
  jc_string *str = (jc_string *)(intptr_t)s;
  uint8_t q = '?';
  return encode_to_byte_array(str->chars, str->length, ci, 1, 1, &q, 1, 1, 0);
}

void jc_str_init_bytes_cs(int64_t o, int64_t arr, int64_t cs) {
  if (o == 0 || arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t v = jc_charset_decode_bytes_obj((const uint8_t *)a->data, a->length, cs);
  jc_string *dst = (jc_string *)(intptr_t)o;
  jc_string *src = (jc_string *)(intptr_t)v;
  dst->length = src->length;
  dst->hash = 0;
  dst->chars = src->chars;
}

void jc_str_init_bytes_range(int64_t o, int64_t arr, int32_t off, int32_t len) {
  jc_str_init_bytes_range_cs(o, arr, off, len, jc_charset(0));
}

void jc_str_init_bytes_range_cs(int64_t o, int64_t arr, int32_t off, int32_t len, int64_t cs) {
  if (o == 0 || arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  int64_t v = jc_charset_decode_bytes_obj((const uint8_t *)a->data + off, len, cs);
  jc_string *dst = (jc_string *)(intptr_t)o;
  jc_string *src = (jc_string *)(intptr_t)v;
  dst->length = src->length;
  dst->hash = 0;
  dst->chars = src->chars;
}

static jc_charset_info *lookup_name_or_null(int64_t name, int32_t *bad) {
  if (name == 0) jc_throw_null();
  char *nm = str_utf8(name);
  if (!legal_charset_name(nm)) {
    if (bad != NULL) *bad = 1;
    return NULL;
  }
  jc_charset_info *ci = find_info(nm);
  if (ci != NULL) return ci;
  /* Check installed providers via Charset.forName-style lookup. */
  int64_t custom = provider_charset_forName(name);
  if (custom != 0) {
    ci = info_of(custom);
    if (ci != NULL) return ci;
    if (bad != NULL) *bad = 2;
    return NULL;
  }
  if (bad != NULL) *bad = 1;
  return NULL;
}

static int64_t lookup_charset_obj_by_name_io(int64_t name, const char *excClass) {
  int32_t bad = 0;
  jc_charset_info *ci = lookup_name_or_null(name, &bad);
  if (ci == NULL) {
    if (bad == 2) {
      /* provider supplied a custom charset; return its object for callers that
         need one, else fall back to a fresh lookup through the provider. */
      int64_t custom = provider_charset_forName(name);
      if (custom != 0) return custom;
    }
    jc_throw_class(jc_class_for_name(excClass), str_utf8(name));
    return 0;
  }
  return charset_obj_for_info(ci);
}

int64_t jc_charset_forName_io(int64_t name) {
  return lookup_charset_obj_by_name_io(name, "java/io/UnsupportedEncodingException");
}

int64_t jc_str_getbytes_charset(int64_t s, int64_t charset) {
  if (s == 0 || charset == 0) jc_throw_null();
  int64_t cs = lookup_charset_obj_by_name_io(charset, "java/io/UnsupportedEncodingException");
  return jc_str_getbytes_cs(s, cs);
}

void jc_str_init_bytes_charset(int64_t o, int64_t arr, int64_t charset) {
  if (!o || !arr) jc_throw_null();
  int64_t cs = lookup_charset_obj_by_name_io(charset, "java/io/UnsupportedEncodingException");
  jc_str_init_bytes_cs(o, arr, cs);
}

void jc_str_init_bytes_range_name(int64_t o, int64_t arr, int32_t off, int32_t len, int64_t name) {
  if (!o || !arr) jc_throw_null();
  int64_t cs = lookup_charset_obj_by_name_io(name, "java/io/UnsupportedEncodingException");
  jc_str_init_bytes_range_cs(o, arr, off, len, cs);
}

int32_t jc_charset_encode_units_ex(void *info, const uint16_t *chars, int32_t n,
                                     int32_t writeBom, uint8_t **out, int32_t *outLen) {
  jc_charset_info *ci = (jc_charset_info *)info;
  if (ci == NULL) ci = find_info("UTF-8");
  ByteBuf b = {0};
  uint8_t q = '?';
  encode_units(chars, n, ci, 1, 1, &q, 1, writeBom, &b);
  *out = b.p;
  *outLen = b.n;
  return 0;
}

int32_t jc_charset_encode_units(void *info, const uint16_t *chars, int32_t n,
                                 uint8_t **out, int32_t *outLen) {
  return jc_charset_encode_units_ex(info, chars, n, 0, out, outLen);
}

int32_t jc_charset_needs_bom(void *info) {
  jc_charset_info *ci = (jc_charset_info *)info;
  return ci != NULL && ci->t->kind == 5;
}

/* ------------------------------------------------------ CharBuffer */

typedef struct jc_cb {
  int64_t arr; /* char[] */
  int32_t off;
  int32_t pos;
  int32_t limit;
  int32_t cap;
  int32_t mark;
  int32_t readOnly;
} jc_cb;

static jc_cb *cb_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_cb *b = *(jc_cb **)((char *)(intptr_t)o + 8);
  if (b == NULL) jc_throw_null();
  return b;
}

static int64_t new_cb(int64_t arr, int32_t off, int32_t cap, int32_t limit) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/nio/CharBuffer"));
  jc_cb *b = (jc_cb *)GC_MALLOC(sizeof(jc_cb));
  b->arr = arr;
  b->off = off;
  b->pos = 0;
  b->limit = limit;
  b->cap = cap;
  b->mark = -1;
  b->readOnly = 0;
  *(jc_cb **)((char *)o + 8) = b;
  return (int64_t)(intptr_t)o;
}

static void throw_read_only(void) {
  jc_throw_class(jc_class_for_name("java/nio/ReadOnlyBufferException"),
                 "Read-only buffer");
}

int64_t jc_cb_allocate(int32_t n) {
  if (n < 0) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "negative capacity");
    return 0;
  }
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[C"), n, 2);
  return new_cb((int64_t)(intptr_t)a, 0, n, n);
}

int64_t jc_cb_wrap_chars_range(int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  return new_cb(arr, off, len, len);
}

int64_t jc_cb_wrap_chars(int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  return new_cb(arr, 0, a->length, a->length);
}

static int64_t seq_to_string_copy(int64_t seq) {
  if (seq == 0) jc_throw_null();
  jc_class *k = jc_class_of(seq);
  if (k != NULL && strcmp(k->name, "java/lang/String") == 0) return seq;
  if (k != NULL && (strcmp(k->name, "java/lang/StringBuilder") == 0 ||
                    strcmp(k->name, "java/lang/StringBuffer") == 0)) {
    return jc_sb_to_string(seq);
  }
  if (k != NULL && strcmp(k->name, "java/nio/CharBuffer") == 0) {
    jc_cb *b = cb_of(seq);
    jc_array *a = (jc_array *)(intptr_t)b->arr;
    uint16_t *src = (uint16_t *)a->data + b->off + b->pos;
    return mk_string_u16(src, b->limit - b->pos);
  }
  return jc_obj_toString(seq);
}

int64_t jc_cb_wrap_seq(int64_t seq) {
  int64_t s = seq_to_string_copy(seq);
  jc_string *str = (jc_string *)(intptr_t)s;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[C"), str->length, 2);
  if (str->length > 0) memcpy(a->data, str->chars, sizeof(uint16_t) * (size_t)str->length);
  int64_t r = new_cb((int64_t)(intptr_t)a, 0, str->length, str->length);
  cb_of(r)->readOnly = 1;
  return r;
}

int64_t jc_cb_wrap_seq_range(int64_t seq, int32_t start, int32_t end) {
  int64_t s = seq_to_string_copy(seq);
  jc_string *str = (jc_string *)(intptr_t)s;
  if (start < 0 || end < start || end > str->length) jc_throw_aioobe();
  int32_t n = end - start;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[C"), n, 2);
  if (n > 0) memcpy(a->data, str->chars + start, sizeof(uint16_t) * (size_t)n);
  int64_t r = new_cb((int64_t)(intptr_t)a, 0, n, n);
  cb_of(r)->readOnly = 1;
  return r;
}

int64_t jc_cb_array(int64_t o) {
  jc_cb *b = cb_of(o);
  if (b->readOnly) {
    jc_throw_class(jc_class_for_name("java/lang/UnsupportedOperationException"),
                   "Read-only buffer");
  }
  return b->arr;
}
int32_t jc_cb_arrayOffset(int64_t o) { return cb_of(o)->off; }
int32_t jc_cb_hasArray(int64_t o) { return !cb_of(o)->readOnly; }
int64_t jc_cb_compact(int64_t o) {
  jc_cb *b = cb_of(o);
  if (b->readOnly) throw_read_only();
  int32_t rem = b->limit - b->pos;
  jc_array *a = (jc_array *)(intptr_t)b->arr;
  uint16_t *data = (uint16_t *)a->data + b->off;
  if (rem > 0 && b->pos > 0) memmove(data, data + b->pos, sizeof(uint16_t) * (size_t)rem);
  b->pos = rem;
  b->limit = b->cap;
  return o;
}
int64_t jc_cb_duplicate(int64_t o) {
  jc_cb *s = cb_of(o);
  jc_class *k = jc_class_for_name("java/nio/CharBuffer");
  jc_object *obj = (jc_object *)jc_alloc(k);
  jc_cb *b = (jc_cb *)GC_MALLOC(sizeof(jc_cb));
  *b = *s;
  *(jc_cb **)((char *)obj + 8) = b;
  return (int64_t)(intptr_t)obj;
}
int32_t jc_cb_capacity(int64_t o) { return cb_of(o)->cap; }
int32_t jc_cb_position(int64_t o) { return cb_of(o)->pos; }
int32_t jc_cb_limit(int64_t o) { return cb_of(o)->limit; }
int32_t jc_cb_remaining(int64_t o) { jc_cb *b = cb_of(o); return b->limit - b->pos; }
int32_t jc_cb_hasRemaining(int64_t o) { jc_cb *b = cb_of(o); return b->pos < b->limit; }

int64_t jc_cb_position_set(int64_t o, int32_t v) {
  jc_cb *b = cb_of(o);
  if (v < 0 || v > b->limit) jc_throw_aioobe();
  b->pos = v;
  return o;
}
int64_t jc_cb_limit_set(int64_t o, int32_t v) {
  jc_cb *b = cb_of(o);
  if (v < 0 || v > b->cap) jc_throw_aioobe();
  b->limit = v;
  if (b->pos > v) b->pos = v;
  return o;
}
int64_t jc_cb_flip(int64_t o) {
  jc_cb *b = cb_of(o);
  b->limit = b->pos;
  b->pos = 0;
  return o;
}
int64_t jc_cb_clear(int64_t o) {
  jc_cb *b = cb_of(o);
  b->pos = 0;
  b->limit = b->cap;
  return o;
}
int64_t jc_cb_rewind(int64_t o) { cb_of(o)->pos = 0; return o; }

int32_t jc_cb_get(int64_t o) {
  jc_cb *b = cb_of(o);
  if (b->pos >= b->limit) {
    jc_throw_class(jc_class_for_name("java/nio/BufferUnderflowException"), "underflow");
    return 0;
  }
  jc_array *a = (jc_array *)(intptr_t)b->arr;
  return ((uint16_t *)a->data)[b->off + b->pos++];
}
int32_t jc_cb_get_at(int64_t o, int32_t idx) {
  jc_cb *b = cb_of(o);
  if (idx < 0 || idx >= b->limit) jc_throw_aioobe();
  jc_array *a = (jc_array *)(intptr_t)b->arr;
  return ((uint16_t *)a->data)[b->off + idx];
}
int64_t jc_cb_put(int64_t o, int32_t c) {
  jc_cb *b = cb_of(o);
  if (b->readOnly) { throw_read_only(); return o; }
  if (b->pos >= b->limit) {
    jc_throw_class(jc_class_for_name("java/nio/BufferOverflowException"), "overflow");
    return o;
  }
  jc_array *a = (jc_array *)(intptr_t)b->arr;
  ((uint16_t *)a->data)[b->off + b->pos++] = (uint16_t)c;
  return o;
}
int64_t jc_cb_put_at(int64_t o, int32_t idx, int32_t c) {
  jc_cb *b = cb_of(o);
  if (b->readOnly) { throw_read_only(); return o; }
  if (idx < 0 || idx >= b->limit) jc_throw_aioobe();
  jc_array *a = (jc_array *)(intptr_t)b->arr;
  ((uint16_t *)a->data)[b->off + idx] = (uint16_t)c;
  return o;
}
int64_t jc_cb_get_arr(int64_t o, int64_t arr, int32_t off, int32_t len) {
  jc_cb *b = cb_of(o);
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  int32_t avail = b->limit - b->pos;
  if (len > avail) len = avail;
  jc_array *src = (jc_array *)(intptr_t)b->arr;
  if (len > 0) memcpy((uint16_t *)a->data + off,
                      (uint16_t *)src->data + b->off + b->pos,
                      sizeof(uint16_t) * (size_t)len);
  b->pos += len;
  return o;
}
int64_t jc_cb_get_arr_all(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  return jc_cb_get_arr(o, arr, 0, ((jc_array *)(intptr_t)arr)->length);
}
int64_t jc_cb_put_arr(int64_t o, int64_t arr, int32_t off, int32_t len) {
  jc_cb *b = cb_of(o);
  if (b->readOnly) { throw_read_only(); return o; }
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  int32_t avail = b->limit - b->pos;
  if (len > avail) len = avail;
  jc_array *dst = (jc_array *)(intptr_t)b->arr;
  if (len > 0) memcpy((uint16_t *)dst->data + b->off + b->pos,
                      (uint16_t *)a->data + off,
                      sizeof(uint16_t) * (size_t)len);
  b->pos += len;
  return o;
}
int64_t jc_cb_put_arr_all(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  return jc_cb_put_arr(o, arr, 0, ((jc_array *)(intptr_t)arr)->length);
}
int64_t jc_cb_put_str(int64_t o, int64_t s, int32_t start, int32_t end) {
  jc_cb *b = cb_of(o);
  if (b->readOnly) { throw_read_only(); return o; }
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  if (start < 0 || end < start || end > str->length) jc_throw_aioobe();
  int32_t avail = b->limit - b->pos;
  int32_t n = end - start;
  if (n > avail) n = avail;
  jc_array *dst = (jc_array *)(intptr_t)b->arr;
  if (n > 0) memcpy((uint16_t *)dst->data + b->off + b->pos,
                    str->chars + start, sizeof(uint16_t) * (size_t)n);
  b->pos += n;
  return o;
}
int64_t jc_cb_put_str_all(int64_t o, int64_t s) {
  if (s == 0) jc_throw_null();
  return jc_cb_put_str(o, s, 0, ((jc_string *)(intptr_t)s)->length);
}
int64_t jc_cb_toString(int64_t o) {
  jc_cb *b = cb_of(o);
  jc_array *a = (jc_array *)(intptr_t)b->arr;
  return mk_string_u16((uint16_t *)a->data + b->off + b->pos, b->limit - b->pos);
}
int32_t jc_cb_length(int64_t o) {
  jc_cb *b = cb_of(o);
  return b->limit - b->pos;
}
int32_t jc_cb_charAt(int64_t o, int32_t idx) {
  jc_cb *b = cb_of(o);
  int32_t n = b->limit - b->pos;
  if (idx < 0 || idx >= n) jc_throw_aioobe();
  jc_array *a = (jc_array *)(intptr_t)b->arr;
  return ((uint16_t *)a->data)[b->off + b->pos + idx];
}
int32_t jc_cb_isEmpty(int64_t o) {
  jc_cb *b = cb_of(o);
  return b->limit <= b->pos;
}
int64_t jc_cb_subSequence(int64_t o, int32_t start, int32_t end) {
  jc_cb *b = cb_of(o);
  int32_t n = b->limit - b->pos;
  if (start < 0 || end < start || end > n) {
    jc_throw_class(jc_class_for_name("java/lang/IndexOutOfBoundsException"), "subSequence");
    return 0;
  }
  int32_t len = end - start;
  int64_t copy = jc_cb_allocate(len);
  jc_cb *cb = cb_of(copy);
  jc_array *src = (jc_array *)(intptr_t)b->arr;
  jc_array *dst = (jc_array *)(intptr_t)cb->arr;
  if (len > 0) memcpy(dst->data, (uint16_t *)src->data + b->off + b->pos + start,
                      sizeof(uint16_t) * (size_t)len);
  if (b->readOnly) cb->readOnly = 1;
  return copy;
}

/* java.nio.Buffer inherited-method dispatch for CharBuffer/ByteBuffer. */
static int32_t buffer_is_bb(int64_t o) {
  jc_class *k = jc_class_of(o);
  return k != NULL && strcmp(k->name, "java/nio/ByteBuffer") == 0;
}
int32_t jc_buffer_capacity(int64_t o) {
  return buffer_is_bb(o) ? jc_bb_capacity(o) : jc_cb_capacity(o);
}
int32_t jc_buffer_position(int64_t o) {
  return buffer_is_bb(o) ? jc_bb_position(o) : jc_cb_position(o);
}
int32_t jc_buffer_limit(int64_t o) {
  return buffer_is_bb(o) ? jc_bb_limit(o) : jc_cb_limit(o);
}
int32_t jc_buffer_remaining(int64_t o) {
  return buffer_is_bb(o) ? jc_bb_remaining(o) : jc_cb_remaining(o);
}
int32_t jc_buffer_hasRemaining(int64_t o) {
  return buffer_is_bb(o) ? jc_bb_hasRemaining(o) : jc_cb_hasRemaining(o);
}
int64_t jc_buffer_position_set(int64_t o, int32_t v) {
  return buffer_is_bb(o) ? jc_bb_position_set(o, v) : jc_cb_position_set(o, v);
}
int64_t jc_buffer_limit_set(int64_t o, int32_t v) {
  return buffer_is_bb(o) ? jc_bb_limit_set(o, v) : jc_cb_limit_set(o, v);
}
int64_t jc_buffer_flip(int64_t o) {
  return buffer_is_bb(o) ? jc_bb_flip(o) : jc_cb_flip(o);
}
int64_t jc_buffer_clear(int64_t o) {
  return buffer_is_bb(o) ? jc_bb_clear(o) : jc_cb_clear(o);
}
int64_t jc_buffer_rewind(int64_t o) {
  return buffer_is_bb(o) ? jc_bb_rewind(o) : jc_cb_rewind(o);
}

/* ------------------------------------------------------ CoderResult */

int64_t jc_coder_result(int32_t kind, int32_t length) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/nio/charset/CoderResult"));
  *(int32_t *)((char *)o + 8) = kind;
  *(int32_t *)((char *)o + 12) = length;
  return (int64_t)(intptr_t)o;
}

int64_t jc_coder_result_underflow(void) {
  static int64_t v;
  if (!v) v = jc_coder_result(0, 0);
  return v;
}
int64_t jc_coder_result_overflow(void) {
  static int64_t v;
  if (!v) v = jc_coder_result(1, 0);
  return v;
}
int64_t jc_coder_result_malformed(int32_t len) { return jc_coder_result(2, len); }
int64_t jc_coder_result_unmappable(int32_t len) { return jc_coder_result(3, len); }

static int32_t cr_kind(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + 8);
}
int32_t jc_coder_result_isUnderflow(int64_t o) { return cr_kind(o) == 0; }
int32_t jc_coder_result_isOverflow(int64_t o) { return cr_kind(o) == 1; }
int32_t jc_coder_result_isError(int64_t o) { int32_t k = cr_kind(o); return k >= 2; }
int32_t jc_coder_result_isMalformed(int64_t o) { return cr_kind(o) == 2; }
int32_t jc_coder_result_isUnmappable(int64_t o) { return cr_kind(o) == 3; }
int32_t jc_coder_result_length(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + 12);
}
int64_t jc_coder_result_toString(int64_t o) {
  int32_t k = cr_kind(o);
  if (k == 0) return cstr_str("UNDERFLOW");
  if (k == 1) return cstr_str("OVERFLOW");
  char buf[64];
  snprintf(buf, sizeof buf, "%s[%d]", k == 2 ? "MALFORMED" : "UNMAPPABLE",
           jc_coder_result_length(o));
  return cstr_str(buf);
}
void jc_coder_result_throwException(int64_t o) {
  int32_t k = cr_kind(o);
  if (k == 2) jc_throw_class(jc_class_for_name("java/nio/charset/MalformedInputException"), "malformed input");
  else if (k == 3) jc_throw_class(jc_class_for_name("java/nio/charset/UnmappableCharacterException"), "unmappable character");
}

/* ------------------------------------------------- CodingErrorAction */

int64_t jc_coding_action(int32_t kind) {
  static int64_t cache[3];
  if (kind < 0 || kind > 2) kind = 1;
  if (cache[kind] == 0) {
    jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/nio/charset/CodingErrorAction"));
    *(int32_t *)((char *)o + 8) = kind;
    cache[kind] = (int64_t)(intptr_t)o;
  }
  return cache[kind];
}

static int32_t coding_kind(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + 8);
}

int64_t jc_coding_action_toString(int64_t o) {
  int32_t k = coding_kind(o);
  return cstr_str(k == 0 ? "IGNORE" : k == 2 ? "REPORT" : "REPLACE");
}

/* ------------------------------------------------- CharsetEncoder/Decoder */

typedef struct jc_encoder {
  int64_t charset;
  jc_charset_info *info;
  int32_t malformed;
  int32_t unmappable;
  int64_t repl_arr;
  int64_t avgBits;
  int64_t maxBits;
  int32_t bomDone;
} jc_encoder;

typedef struct jc_decoder {
  int64_t charset;
  jc_charset_info *info;
  int32_t malformed;
  int32_t unmappable;
  int64_t repl_str;
  int64_t avgBits;
  int64_t maxBits;
} jc_decoder;

static jc_encoder *enc_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_encoder *e = *(jc_encoder **)((char *)(intptr_t)o + 8);
  if (e == NULL) jc_throw_null();
  return e;
}
static jc_decoder *dec_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_decoder *d = *(jc_decoder **)((char *)(intptr_t)o + 8);
  if (d == NULL) jc_throw_null();
  return d;
}

static int64_t str_from_float(float f) {
  int32_t bits;
  memcpy(&bits, &f, sizeof bits);
  return (int64_t)(uint32_t)bits;
}

static float float_from_bits(int64_t bits) {
  int32_t b = (int32_t)(uint32_t)bits;
  float f;
  memcpy(&f, &b, sizeof f);
  return f;
}

static int64_t float_bits(double d) {
  float f = (float)d;
  return str_from_float(f);
}

void jc_encoder_init(int64_t o, int64_t cs, int64_t avgBits, int64_t maxBits) {
  if (o == 0) jc_throw_null();
  jc_encoder *e = (jc_encoder *)GC_MALLOC(sizeof(jc_encoder));
  e->charset = cs;
  e->info = cs != 0 ? (jc_charset_info *)jc_charset_info_from_obj(cs) : NULL;
  if (e->info == NULL) e->info = find_info("UTF-8");
  e->malformed = 1;
  e->unmappable = 1;
  e->malformed = 2;
  e->unmappable = 2;
  e->repl_arr = mk_byte_array((const uint8_t *)"?", 1);
  e->avgBits = avgBits;
  e->maxBits = maxBits;
  e->bomDone = 0;
  *(jc_encoder **)((char *)(intptr_t)o + 8) = e;
}

void jc_encoder_init_repl(int64_t o, int64_t cs, int64_t avgBits, int64_t maxBits, int64_t repl) {
  jc_encoder_init(o, cs, avgBits, maxBits);
  if (repl != 0) {
    jc_array *a = (jc_array *)(intptr_t)repl;
    if (a->length > 0) enc_of(o)->repl_arr = repl;
  }
}

int64_t jc_encoder_charset(int64_t o) { return enc_of(o)->charset; }

int64_t jc_encoder_replacement(int64_t o) {
  jc_encoder *e = enc_of(o);
  jc_array *src = (jc_array *)(intptr_t)e->repl_arr;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), src->length, 1);
  if (src->length > 0) memcpy(a->data, src->data, (size_t)src->length);
  return (int64_t)(intptr_t)a;
}

static int32_t encoder_replacement_legal(jc_encoder *e, int64_t arr) {
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (a->length <= 0) return 0;
  double max = (double)float_from_bits(e->maxBits);
  if ((double)a->length > max) return 0;
  if (e->info == NULL) return 1;
  CharBuf chars = {0};
  int32_t err = decode_bytes((const uint8_t *)a->data, a->length, e->info, 2,
                             NULL, 0, &chars);
  if (err != 0) { free(chars.p); return 0; }
  ByteBuf out = {0};
  err = encode_units(chars.p, chars.n, e->info, 2, 2, NULL, 0, 0, &out);
  int32_t ok = err == 0 && out.n == a->length &&
               (a->length == 0 || memcmp(out.p, a->data, (size_t)a->length) == 0);
  free(chars.p);
  free(out.p);
  return ok;
}

int64_t jc_encoder_replaceWith(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_encoder *e = enc_of(o);
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (a->length == 0) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "empty replacement");
    return o;
  }
  double max = (double)float_from_bits(e->maxBits);
  if ((double)a->length > max) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "Replacement too long");
    return o;
  }
  if (!encoder_replacement_legal(e, arr)) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "Illegal replacement");
    return o;
  }
  e->repl_arr = arr;
  return o;
}

int32_t jc_encoder_isLegalReplacement(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_encoder *e = enc_of(o);
  return encoder_replacement_legal(e, arr);
}

int64_t jc_encoder_malformedAction(int64_t o) { return jc_coding_action(enc_of(o)->malformed); }
int64_t jc_encoder_unmappableAction(int64_t o) { return jc_coding_action(enc_of(o)->unmappable); }

int64_t jc_encoder_onMalformed(int64_t o, int64_t action) {
  enc_of(o)->malformed = coding_kind(action);
  return o;
}
int64_t jc_encoder_onUnmappable(int64_t o, int64_t action) {
  enc_of(o)->unmappable = coding_kind(action);
  return o;
}
int64_t jc_encoder_avg(int64_t o) { return enc_of(o)->avgBits; }
int64_t jc_encoder_max(int64_t o) { return enc_of(o)->maxBits; }

int64_t jc_decoder_init_x(int64_t o, int64_t cs, int64_t avgBits, int64_t maxBits, int32_t set) {
  if (o == 0) jc_throw_null();
  if (!set) return o;
  jc_decoder *d = (jc_decoder *)GC_MALLOC(sizeof(jc_decoder));
  d->charset = cs;
  d->info = cs != 0 ? (jc_charset_info *)jc_charset_info_from_obj(cs) : NULL;
  if (d->info == NULL) d->info = find_info("UTF-8");
  d->malformed = 2;
  d->unmappable = 2;
  uint16_t r = 0xFFFD;
  d->repl_str = mk_string_u16(&r, 1);
  d->avgBits = avgBits;
  d->maxBits = maxBits;
  *(jc_decoder **)((char *)(intptr_t)o + 8) = d;
  return o;
}
void jc_decoder_init(int64_t o, int64_t cs, int64_t avgBits, int64_t maxBits) {
  jc_decoder_init_x(o, cs, avgBits, maxBits, 1);
}

int64_t jc_decoder_charset(int64_t o) { return dec_of(o)->charset; }
int64_t jc_decoder_replacement(int64_t o) { return dec_of(o)->repl_str; }
int64_t jc_decoder_replaceWith(int64_t o, int64_t str) {
  if (str == 0) jc_throw_null();
  dec_of(o)->repl_str = str;
  return o;
}
int64_t jc_decoder_malformedAction(int64_t o) { return jc_coding_action(dec_of(o)->malformed); }
int64_t jc_decoder_unmappableAction(int64_t o) { return jc_coding_action(dec_of(o)->unmappable); }
int64_t jc_decoder_onMalformed(int64_t o, int64_t action) {
  dec_of(o)->malformed = coding_kind(action);
  return o;
}
int64_t jc_decoder_onUnmappable(int64_t o, int64_t action) {
  dec_of(o)->unmappable = coding_kind(action);
  return o;
}
int64_t jc_decoder_avg(int64_t o) { return dec_of(o)->avgBits; }
int64_t jc_decoder_max(int64_t o) { return dec_of(o)->maxBits; }

static void encoder_repl(jc_encoder *e, const uint8_t **p, int32_t *n) {
  jc_array *a = (jc_array *)(intptr_t)e->repl_arr;
  *p = (const uint8_t *)a->data;
  *n = a->length;
}

static void decoder_repl(jc_decoder *d, const uint16_t **p, int32_t *n) {
  jc_string *s = (jc_string *)(intptr_t)d->repl_str;
  *p = s->chars;
  *n = s->length;
}

static void *encoder_loop8(int64_t o) {
  return jc_reflect_method_fn(jc_class_of(o), "encodeLoop",
      "(Ljava/nio/CharBuffer;Ljava/nio/CharBuffer;)Ljava/nio/charset/CoderResult;");
}
static void *encoder_loop21(int64_t o) {
  return jc_reflect_method_fn(jc_class_of(o), "encodeLoop",
      "(Ljava/nio/CharBuffer;Ljava/nio/ByteBuffer;)Ljava/nio/charset/CoderResult;");
}
static void *decoder_loop_fn(int64_t o) {
  return jc_reflect_method_fn(jc_class_of(o), "decodeLoop",
      "(Ljava/nio/ByteBuffer;Ljava/nio/CharBuffer;)Ljava/nio/charset/CoderResult;");
}

static int64_t custom_encode(jc_encoder *e, int64_t encObj, int64_t cbIn, ByteBuf *out) {
  void *fn8 = encoder_loop8(encObj);
  void *fn21 = encoder_loop21(encObj);
  jc_cb *in = cb_of(cbIn);
  while (in->pos < in->limit) {
    int64_t res = 0;
    if (fn8 != NULL) {
      int32_t cap = (in->limit - in->pos) * 2 + 32;
      int64_t tmpObj = jc_cb_allocate(cap);
      res = ((int64_t (*)(int64_t, int64_t, int64_t))fn8)(encObj, cbIn, tmpObj);
      jc_cb *tb = cb_of(tmpObj);
      jc_array *ta = (jc_array *)(intptr_t)tb->arr;
      for (int32_t i = 0; i < tb->pos; i++) {
        uint16_t ch = ((uint16_t *)ta->data)[i];
        bbuf_put(out, (uint8_t)(ch & 0xFF));
      }
    } else if (fn21 != NULL) {
      int32_t cap = (in->limit - in->pos) * 2 + 32;
      int64_t bbObj = jc_bb_allocate(cap);
      res = ((int64_t (*)(int64_t, int64_t, int64_t))fn21)(encObj, cbIn, bbObj);
      jc_array *ba = (jc_array *)(intptr_t)jc_bb_array(bbObj);
      int32_t n = jc_bb_position(bbObj);
      for (int32_t i = 0; i < n; i++) bbuf_put(out, ((uint8_t *)ba->data)[i]);
    } else {
      return 0;
    }
    int32_t kind = cr_kind(res);
    if (kind == 0) break; /* underflow: all input consumed or need more */
    if (kind == 1) continue; /* overflow: loop with fresh output */
    int32_t len = jc_coder_result_length(res);
    if (len <= 0) len = 1;
    int32_t action = kind == 2 ? e->malformed : e->unmappable;
    if (action == 2) {
      /* leave positions untouched for REPORT callers */
      return res;
    }
    if (action == 1) {
      const uint8_t *rp = NULL; int32_t rn = 0;
      encoder_repl(e, &rp, &rn);
      put_repl_bytes(out, rp, rn);
    }
    if (in->pos + len > in->limit) in->pos = in->limit;
    else in->pos += len;
  }
  return jc_coder_result_underflow();
}

static int64_t custom_decode(jc_decoder *d, int64_t decObj, int64_t bbIn, CharBuf *out) {
  void *fn = decoder_loop_fn(decObj);
  if (fn == NULL) return jc_coder_result_underflow();
  int32_t pos = jc_bb_position(bbIn);
  int32_t lim = jc_bb_limit(bbIn);
  jc_array *ba = (jc_array *)(intptr_t)jc_bb_array(bbIn);
  const uint8_t *data = (const uint8_t *)ba->data;
  while (pos < lim) {
    int32_t cap = (lim - pos) * 2 + 64;
    int64_t tmpObj = jc_cb_allocate(cap);
    int64_t res = ((int64_t (*)(int64_t, int64_t, int64_t))fn)(decObj, bbIn, tmpObj);
    jc_cb *tb = cb_of(tmpObj);
    jc_array *ta = (jc_array *)(intptr_t)tb->arr;
    for (int32_t i = 0; i < tb->pos; i++) cbuf_put(out, ((uint16_t *)ta->data)[i]);
    int32_t kind = cr_kind(res);
    if (kind == 0) break;
    if (kind == 1) continue;
    int32_t len = jc_coder_result_length(res);
    if (len <= 0) len = 1;
    if (d->malformed == 2) {
      jc_bb_position_set(bbIn, pos);
      return res;
    }
    if (d->malformed == 1) {
      const uint16_t *rp = NULL; int32_t rn = 0;
      decoder_repl(d, &rp, &rn);
      cbuf_add(out, rp, rn);
    }
    pos += len;
    if (pos > lim) pos = lim;
    jc_bb_position_set(bbIn, pos);
  }
  (void)data;
  return jc_coder_result_underflow();
}

int64_t jc_encoder_encode_loop(int64_t o, int64_t cbIn, int64_t bbOut, int32_t end) {
  (void)end;
  jc_encoder *e = enc_of(o);
  if (encoder_loop8(o) != NULL || encoder_loop21(o) != NULL) {
    /* call the subclass loop directly against the supplied buffers */
    int64_t res = 0;
    void *fn21 = encoder_loop21(o);
    jc_cb *in = cb_of(cbIn);
    int32_t oldInPos = in->pos;
    int32_t oldOutPos = jc_bb_position(bbOut);
    if (fn21 != NULL) {
      res = ((int64_t (*)(int64_t, int64_t, int64_t))fn21)(o, cbIn, bbOut);
    } else {
      void *fn8 = encoder_loop8(o);
      int32_t cap = jc_bb_remaining(bbOut);
      int64_t tmpObj = jc_cb_allocate(cap);
      res = ((int64_t (*)(int64_t, int64_t, int64_t))fn8)(o, cbIn, tmpObj);
      jc_cb *tb = cb_of(tmpObj);
      jc_array *ta = (jc_array *)(intptr_t)tb->arr;
      jc_array *da = (jc_array *)(intptr_t)jc_bb_array(bbOut);
      for (int32_t i = 0; i < tb->pos && i < cap; i++) {
        ((uint8_t *)da->data)[oldOutPos + i] = (uint8_t)((uint16_t *)ta->data)[i];
      }
      jc_bb_position_set(bbOut, oldOutPos + (tb->pos < cap ? tb->pos : cap));
    }
    if (cr_kind(res) >= 2) {
      /* restore input for a REPLACE call handled by the caller */
      in->pos = oldInPos;
    }
    return res;
  }
  jc_cb *in = cb_of(cbIn);
  jc_array *inArr = (jc_array *)(intptr_t)in->arr;
  const uint16_t *chars = (uint16_t *)inArr->data + in->off + in->pos;
  int32_t n = in->limit - in->pos;
  const uint8_t *rp = NULL; int32_t rn = 0;
  encoder_repl(e, &rp, &rn);
  ByteBuf out = {0};
  int32_t wb = (e->info->t->kind == 5 && !e->bomDone);
  int32_t err = encode_units(chars, n, e->info, e->malformed, e->unmappable, rp, rn, wb, &out);
  if (err != 0) {
    free(out.p);
    return err == 1 ? jc_coder_result_malformed(1) : jc_coder_result_unmappable(1);
  }
  if (wb) e->bomDone = 1;
  int32_t avail = jc_bb_remaining(bbOut);
  if (out.n > avail) {
    free(out.p);
    return jc_coder_result_overflow();
  }
  if (out.n > 0) {
    int64_t dst = mk_byte_array(out.p, out.n);
    int32_t pos = jc_bb_position(bbOut);
    jc_array *da = (jc_array *)(intptr_t)jc_bb_array(bbOut);
    if (out.n > 0) memcpy((uint8_t *)da->data + pos, out.p, (size_t)out.n);
    jc_bb_position_set(bbOut, pos + out.n);
    (void)dst;
  }
  in->pos = in->limit;
  free(out.p);
  return jc_coder_result_underflow();
}

int64_t jc_encoder_encode(int64_t o, int64_t cbIn) {
  jc_encoder *e = enc_of(o);
  jc_cb *in = cb_of(cbIn);
  if (encoder_loop8(o) != NULL || encoder_loop21(o) != NULL) {
    ByteBuf out = {0};
    int64_t res = custom_encode(e, o, cbIn, &out);
    if (cr_kind(res) >= 2 && (e->malformed == 2 || e->unmappable == 2)) {
      int32_t kind = cr_kind(res);
      free(out.p);
      jc_throw_class(jc_class_for_name(kind == 2 ? "java/nio/charset/MalformedInputException"
                                                 : "java/nio/charset/UnmappableCharacterException"),
                     kind == 2 ? "malformed input" : "unmappable character");
      return 0;
    }
    int64_t arr = mk_byte_array(out.p, out.n);
    free(out.p);
    return jc_bb_wrap(arr);
  }
  jc_array *inArr = (jc_array *)(intptr_t)in->arr;
  const uint16_t *chars = (uint16_t *)inArr->data + in->off + in->pos;
  int32_t n = in->limit - in->pos;
  const uint8_t *rp = NULL; int32_t rn = 0;
  encoder_repl(e, &rp, &rn);
  int32_t wb = (e->info->t->kind == 5 && !e->bomDone);
  int64_t arr = encode_to_byte_array(chars, n, e->info, e->malformed, e->unmappable,
                                     rp, rn, wb, 1);
  if (arr != 0) {
    if (wb) e->bomDone = 1;
    in->pos = in->limit;
  }
  return jc_bb_wrap(arr);
}

int64_t jc_encoder_flush(int64_t o, int64_t bbOut) {
  (void)o; (void)bbOut;
  return jc_coder_result_underflow();
}
int64_t jc_encoder_reset(int64_t o) { enc_of(o)->bomDone = 0; return o; }

static int32_t enc_can_encode_unit(jc_encoder *e, const uint16_t *chars, int32_t n) {
  uint8_t q = '?';
  ByteBuf tmp = {0};
  int32_t err = encode_units(chars, n, e->info, 2, 2, &q, 1, 0, &tmp);
  free(tmp.p);
  return err == 0;
}

int32_t jc_encoder_canEncode_char(int64_t o, int32_t c) {
  jc_encoder *e = enc_of(o);
  uint16_t u = (uint16_t)c;
  return enc_can_encode_unit(e, &u, 1);
}
int32_t jc_encoder_canEncode_seq(int64_t o, int64_t seq) {
  jc_encoder *e = enc_of(o);
  if (seq == 0) jc_throw_null();
  int64_t s = seq_to_string_copy(seq);
  jc_string *str = (jc_string *)(intptr_t)s;
  return enc_can_encode_unit(e, str->chars, str->length);
}

int64_t jc_decoder_decode_loop(int64_t o, int64_t bbIn, int64_t cbOut, int32_t end) {
  (void)end;
  jc_decoder *d = dec_of(o);
  void *dfn = decoder_loop_fn(o);
  if (dfn != NULL) {
    return ((int64_t (*)(int64_t, int64_t, int64_t))dfn)(o, bbIn, cbOut);
  }
  int32_t pos = jc_bb_position(bbIn);
  int32_t lim = jc_bb_limit(bbIn);
  jc_array *ba = (jc_array *)(intptr_t)jc_bb_array(bbIn);
  const uint8_t *data = (const uint8_t *)ba->data + pos;
  int32_t n = lim - pos;
  const uint16_t *rp = NULL; int32_t rn = 0;
  decoder_repl(d, &rp, &rn);
  CharBuf out = {0};
  int32_t err = decode_bytes(data, n, d->info, d->malformed, rp, rn, &out);
  if (err != 0) {
    free(out.p);
    return jc_coder_result_malformed(1);
  }
  jc_cb *cb = cb_of(cbOut);
  int32_t avail = cb->limit - cb->pos;
  if (out.n > avail) {
    free(out.p);
    return jc_coder_result_overflow();
  }
  jc_array *dst = (jc_array *)(intptr_t)cb->arr;
  if (out.n > 0) memcpy((uint16_t *)dst->data + cb->off + cb->pos, out.p,
                        sizeof(uint16_t) * (size_t)out.n);
  cb->pos += out.n;
  jc_bb_position_set(bbIn, lim);
  free(out.p);
  return jc_coder_result_underflow();
}

int64_t jc_decoder_decode(int64_t o, int64_t bbIn) {
  jc_decoder *d = dec_of(o);
  if (decoder_loop_fn(o) != NULL) {
    CharBuf out = {0};
    int64_t res = custom_decode(d, o, bbIn, &out);
    if (cr_kind(res) >= 2 && d->malformed == 2) {
      free(out.p);
      jc_throw_class(jc_class_for_name("java/nio/charset/MalformedInputException"), "malformed input");
      return 0;
    }
    int64_t arr = mk_char_array(out.p, out.n);
    int64_t cb = new_cb(arr, 0, out.n, out.n);
    free(out.p);
    return cb;
  }
  int32_t pos = jc_bb_position(bbIn);
  int32_t lim = jc_bb_limit(bbIn);
  jc_array *ba = (jc_array *)(intptr_t)jc_bb_array(bbIn);
  const uint8_t *data = (const uint8_t *)ba->data + pos;
  int32_t n = lim - pos;
  const uint16_t *rp = NULL; int32_t rn = 0;
  decoder_repl(d, &rp, &rn);
  CharBuf out = {0};
  int32_t err = decode_bytes(data, n, d->info, d->malformed, rp, rn, &out);
  if (err != 0) {
    free(out.p);
    jc_throw_class(jc_class_for_name("java/nio/charset/MalformedInputException"), "malformed input");
    return 0;
  }
  jc_bb_position_set(bbIn, lim);
  int64_t arr = mk_char_array(out.p, out.n);
  free(out.p);
  return new_cb(arr, 0, out.n, out.n);
}

int64_t jc_decoder_flush(int64_t o, int64_t cbOut) {
  (void)o; (void)cbOut;
  return jc_coder_result_underflow();
}
int64_t jc_decoder_reset(int64_t o) { return o; }
int32_t jc_decoder_isAutoDetecting(int64_t o) { (void)o; return 0; }
int32_t jc_decoder_isCharsetDetected(int64_t o) { (void)o; return 0; }
int64_t jc_decoder_detectedCharset(int64_t o) { (void)o; return 0; }

/* Charset convenience methods */
static int64_t builtin_encoder_for(int64_t cs, jc_charset_info *ci) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/nio/charset/CharsetEncoder"));
  double avg = 1.0, max = 1.0;
  if (ci != NULL) {
    if (ci->t->kind == 2) { avg = 1.1; max = 3.0; }
    else if (ci->t->kind == 1) { avg = 1.0; max = 2.0; }
    else if (ci->t->kind >= 3) { avg = 2.0; max = 4.0; }
  }
  jc_encoder_init((int64_t)(intptr_t)o, cs, float_bits(avg), float_bits(max));
  return (int64_t)(intptr_t)o;
}

static int64_t builtin_decoder_for(int64_t cs, jc_charset_info *ci) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/nio/charset/CharsetDecoder"));
  double avg = 1.0, max = 1.0;
  if (ci != NULL) {
    if (ci->t->kind == 1) { avg = 0.5; max = 1.0; }
    else if (ci->t->kind >= 3) { avg = 0.5; max = 1.0; }
  }
  jc_decoder_init((int64_t)(intptr_t)o, cs, float_bits(avg), float_bits(max));
  return (int64_t)(intptr_t)o;
}

int64_t jc_charset_newEncoder(int64_t cs) {
  if (cs == 0) jc_throw_null();
  jc_charset_info *ci = info_of(cs);
  if (ci != NULL) return builtin_encoder_for(cs, ci);
  void *fn = jc_reflect_method_fn(jc_class_of(cs), "newEncoder", "()Ljava/nio/charset/CharsetEncoder;");
  if (fn != NULL) return ((int64_t (*)(int64_t))fn)(cs);
  return builtin_encoder_for(cs, find_info("UTF-8"));
}

int64_t jc_charset_newDecoder(int64_t cs) {
  if (cs == 0) jc_throw_null();
  jc_charset_info *ci = info_of(cs);
  if (ci != NULL) return builtin_decoder_for(cs, ci);
  void *fn = jc_reflect_method_fn(jc_class_of(cs), "newDecoder", "()Ljava/nio/charset/CharsetDecoder;");
  if (fn != NULL) return ((int64_t (*)(int64_t))fn)(cs);
  return builtin_decoder_for(cs, find_info("UTF-8"));
}

int32_t jc_charset_canEncode(int64_t cs) {
  if (cs == 0) jc_throw_null();
  if (info_of(cs) != NULL) return 1;
  void *fn = jc_reflect_method_fn(jc_class_of(cs), "canEncode", "()Z");
  if (fn != NULL) return ((int32_t (*)(int64_t))fn)(cs) != 0;
  return 1;
}

int64_t jc_charset_encode_str(int64_t cs, int64_t s) {
  if (cs == 0 || s == 0) jc_throw_null();
  jc_charset_info *ci = info_of(cs);
  if (ci == NULL) ci = (jc_charset_info *)jc_charset_info_from_obj(cs);
  if (ci == NULL) {
    int64_t enc = jc_charset_newEncoder(cs);
    jc_encoder_onMalformed(enc, jc_coding_action(1));
    jc_encoder_onUnmappable(enc, jc_coding_action(1));
    jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/nio/CharBuffer"));
    jc_cb *b = (jc_cb *)GC_MALLOC(sizeof(jc_cb));
    jc_string *str = (jc_string *)(intptr_t)s;
    jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[C"), str->length, 2);
    if (str->length > 0) memcpy(a->data, str->chars, sizeof(uint16_t) * (size_t)str->length);
    b->arr = (int64_t)(intptr_t)a; b->off = 0; b->pos = 0; b->limit = str->length;
    b->cap = str->length; b->mark = -1; b->readOnly = 0;
    *(jc_cb **)((char *)o + 8) = b;
    return jc_encoder_encode(enc, (int64_t)(intptr_t)o);
  }
  jc_string *str = (jc_string *)(intptr_t)s;
  uint8_t q = '?';
  int64_t arr = encode_to_byte_array(str->chars, str->length, ci, 1, 1, &q, 1, 1, 0);
  return jc_bb_wrap(arr);
}

int64_t jc_charset_encode_cb(int64_t cs, int64_t cbIn) {
  if (cs == 0 || cbIn == 0) jc_throw_null();
  jc_charset_info *ci = info_of(cs);
  if (ci == NULL) ci = (jc_charset_info *)jc_charset_info_from_obj(cs);
  if (ci != NULL) {
    jc_cb *in = cb_of(cbIn);
    jc_array *inArr = (jc_array *)(intptr_t)in->arr;
    uint16_t *chars = (uint16_t *)inArr->data + in->off + in->pos;
    int32_t n = in->limit - in->pos;
    uint8_t q = '?';
    int64_t arr = encode_to_byte_array(chars, n, ci, 1, 1, &q, 1, 1, 0);
    in->pos = in->limit;
    return jc_bb_wrap(arr);
  }
  int64_t enc = jc_charset_newEncoder(cs);
  jc_encoder_onMalformed(enc, jc_coding_action(1));
  jc_encoder_onUnmappable(enc, jc_coding_action(1));
  return jc_encoder_encode(enc, cbIn);
}

static int64_t charbuffer_from_string(int64_t s) {
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[C"), str->length, 2);
  if (str->length > 0) memcpy(a->data, str->chars, sizeof(uint16_t) * (size_t)str->length);
  return new_cb((int64_t)(intptr_t)a, 0, str->length, str->length);
}

int64_t jc_charset_decode_bb(int64_t cs, int64_t bbIn) {
  if (cs == 0 || bbIn == 0) jc_throw_null();
  jc_charset_info *ci = info_of(cs);
  if (ci == NULL) ci = (jc_charset_info *)jc_charset_info_from_obj(cs);
  if (ci != NULL) {
    int32_t pos = jc_bb_position(bbIn);
    int32_t lim = jc_bb_limit(bbIn);
    jc_array *ba = (jc_array *)(intptr_t)jc_bb_array(bbIn);
    const uint8_t *data = (const uint8_t *)ba->data + pos;
    int32_t n = lim - pos;
    uint16_t r = 0xFFFD;
    CharBuf out = {0};
    decode_bytes(data, n, ci, 1, &r, 1, &out);
    jc_bb_position_set(bbIn, lim);
    int64_t s = mk_string_u16(out.p, out.n);
    free(out.p);
    return charbuffer_from_string(s);
  }
  int64_t dec = jc_charset_newDecoder(cs);
  jc_decoder_onMalformed(dec, jc_coding_action(1));
  jc_decoder_onUnmappable(dec, jc_coding_action(1));
  return jc_decoder_decode(dec, bbIn);
}

/* ----------------------------------------------------- CharsetProvider */

static int64_t *g_providers;
static int32_t g_provider_count;
static int32_t g_providers_loaded;

static void load_providers(void) {
  if (g_providers_loaded) return;
  g_providers_loaded = 1;
  int32_t len = 0;
  const char *data = jc_find_resource("META-INF/services/java.nio.charset.spi.CharsetProvider", &len);
  if (data == NULL) return;
  int32_t start = 0;
  for (int32_t i = 0; i <= len; i++) {
    if (i < len && data[i] != '\n') continue;
    int32_t end = i;
    while (end > start && (data[end - 1] == '\r' || data[end - 1] == ' ' || data[end - 1] == '\t')) end--;
    int32_t s2 = start;
    while (s2 < end && (data[s2] == ' ' || data[s2] == '\t')) s2++;
    start = i + 1;
    if (s2 >= end || data[s2] == '#') continue;
    char name[512];
    int32_t k = 0;
    for (int32_t j = s2; j < end && k + 1 < (int32_t)sizeof name; j++) {
      name[k++] = data[j] == '.' ? '/' : data[j];
    }
    name[k] = '\0';
    jc_class *impl = jc_class_for_name(name);
    if (impl == NULL) continue;
    int64_t obj = jc_reflect_class_newInstance((int64_t)(intptr_t)impl);
    if (obj == 0) continue;
    g_providers = (int64_t *)realloc(g_providers, sizeof(int64_t) * (size_t)(g_provider_count + 1));
    g_providers[g_provider_count++] = obj;
  }
}

int64_t jc_provider_charsets(int64_t o) {
  if (o == 0) jc_throw_null();
  void *fn = jc_reflect_method_fn(jc_class_of(o), "charsets", "()Ljava/util/Iterator;");
  if (fn == NULL) return 0;
  return ((int64_t (*)(int64_t))fn)(o);
}

int64_t jc_provider_charsetForName(int64_t o, int64_t name) {
  if (o == 0 || name == 0) jc_throw_null();
  void *fn = jc_reflect_method_fn(jc_class_of(o), "charsetForName",
                                  "(Ljava/lang/String;)Ljava/nio/charset/Charset;");
  if (fn == NULL) return 0;
  return ((int64_t (*)(int64_t, int64_t))fn)(o, name);
}

static int64_t provider_charset_forName(int64_t nameStr) {
  load_providers();
  for (int32_t i = 0; i < g_provider_count; i++) {
    int64_t p = g_providers[i];
    void *fn = jc_reflect_method_fn(jc_class_of(p), "charsetForName",
                                    "(Ljava/lang/String;)Ljava/nio/charset/Charset;");
    if (fn == NULL) continue;
    int64_t cs = ((int64_t (*)(int64_t, int64_t))fn)(p, nameStr);
    if (cs != 0) return cs;
  }
  return 0;
}

static int32_t object_hasNext(int64_t it) {
  jc_class *k = jc_class_of(it);
  if (k != NULL && strcmp(k->name, "java/util/Iterator") == 0) return jc_iter_hasNext(it);
  void *fn = jc_reflect_method_fn(k, "hasNext", "()Z");
  if (fn != NULL) return ((int32_t (*)(int64_t))fn)(it) != 0;
  return jc_iter_hasNext(it);
}

static int64_t object_next(int64_t it) {
  jc_class *k = jc_class_of(it);
  if (k != NULL && strcmp(k->name, "java/util/Iterator") == 0) return jc_iter_next(it);
  void *fn = jc_reflect_method_fn(k, "next", "()Ljava/lang/Object;");
  if (fn != NULL) return ((int64_t (*)(int64_t))fn)(it);
  return jc_iter_next(it);
}

int64_t jc_charset_available(void) {
  jc_object *mapObj = (jc_object *)jc_alloc(jc_class_for_name("java/util/TreeMap"));
  int64_t map = (int64_t)(intptr_t)mapObj;
  jc_tree_init(map);
  init_infos();
  for (int32_t i = 0; i < JC_CHARSET_TABLE_LEN; i++) {
    int64_t cs = charset_obj_for_info(&g_infos[i]);
    jc_tree_put(map, cstr_str(g_infos[i].t->name), cs);
  }
  load_providers();
  for (int32_t i = 0; i < g_provider_count; i++) {
    int64_t p = g_providers[i];
    void *fn = jc_reflect_method_fn(jc_class_of(p), "charsets", "()Ljava/util/Iterator;");
    if (fn == NULL) continue;
    int64_t it = ((int64_t (*)(int64_t))fn)(p);
    if (it == 0) continue;
    while (object_hasNext(it)) {
      int64_t cs = object_next(it);
      if (cs == 0) continue;
      int64_t nm = jc_charset_name(cs);
      if (nm == 0) continue;
      char *n = str_utf8(nm);
      if (!legal_charset_name(n)) continue;
      jc_tree_put(map, nm, cs);
    }
  }
  return map;
}

/* --------------------------------------------------- reader/writer hooks */

int32_t jc_charset_read_char(void *info, int (*get)(void *), void *ctx,
                              int32_t *pending, int32_t *bomState) {
  jc_charset_info *ci = (jc_charset_info *)info;
  if (ci == NULL) ci = find_info("UTF-8");
  if (pending != NULL && *pending) {
    int32_t c = *pending;
    *pending = 0;
    return c;
  }
  if (ci->t->kind >= 3) {
    int le = ci->t->kind == 4;
    if (ci->t->kind == 5) {
      if (bomState != NULL && *bomState == 0) {
        int b0 = get(ctx);
        if (b0 < 0) return -1;
        int b1 = get(ctx);
        if (b1 < 0) return 0xFFFD;
        if (b0 == 0xFE && b1 == 0xFF) { le = 0; *bomState = 1; }
        else if (b0 == 0xFF && b1 == 0xFE) { le = 1; *bomState = 2; }
        else {
          *bomState = 1;
          return le ? (int32_t)((uint8_t)b0 | ((uint8_t)b1 << 8))
                    : (int32_t)(((uint8_t)b0 << 8) | (uint8_t)b1);
        }
      } else if (bomState != NULL && *bomState == 2) {
        le = 1;
      }
    }
    int b0 = get(ctx);
    if (b0 < 0) return -1;
    int b1 = get(ctx);
    if (b1 < 0) return 0xFFFD;
    uint16_t u = le ? (uint16_t)((uint8_t)b0 | ((uint8_t)b1 << 8))
                    : (uint16_t)(((uint8_t)b0 << 8) | (uint8_t)b1);
    if (u >= 0xD800 && u <= 0xDBFF) {
      int c0 = get(ctx);
      if (c0 < 0) return 0xFFFD;
      int c1 = get(ctx);
      if (c1 < 0) return 0xFFFD;
      uint16_t v = le ? (uint16_t)((uint8_t)c0 | ((uint8_t)c1 << 8))
                      : (uint16_t)(((uint8_t)c0 << 8) | (uint8_t)c1);
      if (v >= 0xDC00 && v <= 0xDFFF) {
        if (pending != NULL) *pending = (int32_t)v;
        return (int32_t)u;
      }
      return 0xFFFD;
    }
    if (u >= 0xDC00 && u <= 0xDFFF) return 0xFFFD;
    return (int32_t)u;
  }
  if (ci->t->kind == 2) { /* UTF-8 */
    int b0 = get(ctx);
    if (b0 < 0) return -1;
    if (b0 < 0x80) return b0;
    int need = 0;
    uint32_t cp = 0;
    uint8_t lo = 0x80, hi = 0xBF;
    if (b0 >= 0xC2 && b0 <= 0xDF) { need = 1; cp = b0 & 0x1F; }
    else if (b0 == 0xE0) { need = 2; cp = b0 & 0x0F; lo = 0xA0; }
    else if (b0 >= 0xE1 && b0 <= 0xEF) { need = 2; cp = b0 & 0x0F; }
    else if (b0 == 0xF0) { need = 3; cp = b0 & 0x07; lo = 0x90; }
    else if (b0 >= 0xF1 && b0 <= 0xF3) { need = 3; cp = b0 & 0x07; }
    else if (b0 == 0xF4) { need = 3; cp = b0 & 0x07; hi = 0x8F; }
    else return 0xFFFD;
    for (int i = 0; i < need; i++) {
      int b = get(ctx);
      if (b < 0) return 0xFFFD;
      if (i == 0) {
        if (b < lo || b > hi) return 0xFFFD;
      } else if (b < 0x80 || b > 0xBF) {
        return 0xFFFD;
      }
      cp = (cp << 6) | ((uint32_t)b & 0x3F);
    }
    if (cp >= 0xD800 && cp <= 0xDFFF) return 0xFFFD;
    if (cp >= 0x10000) {
      cp -= 0x10000;
      if (pending != NULL) *pending = (int32_t)(0xDC00 + (cp & 0x3FF));
      return (int32_t)(0xD800 + (cp >> 10));
    }
    return (int32_t)cp;
  }
  if (ci->t->kind == 0) {
    int b = get(ctx);
    if (b < 0) return -1;
    uint16_t u = ci->t->single[(uint8_t)b];
    return u == 0xFFFF ? 0xFFFD : (int32_t)u;
  }
  int b1 = get(ctx);
  if (b1 < 0) return -1;
  uint16_t u = ci->t->single[(uint8_t)b1];
  if (u != 0xFFFF) return (int32_t)u;
  int b2 = get(ctx);
  if (b2 < 0) return 0xFFFD;
  uint16_t pair = (uint16_t)(((uint16_t)(uint8_t)b1 << 8) | (uint8_t)b2);
  uint16_t outu = 0;
  if (dbcs_dec_lookup(ci->t->dec, ci->t->dec_len, pair, &outu)) return (int32_t)outu;
  return 0xFFFD;
}
