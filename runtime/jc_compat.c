/* Compatibility surface added from the popular-JAR check report. */
#include "jc.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static jc_string *cs_str(int64_t s) {
  if (s == 0) jc_throw_null();
  return (jc_string *)(intptr_t)s;
}

static int64_t cs_str_new(const char *b, int32_t n) { return jc_string_from_utf8(b, n); }
static int64_t cs_str_cstr(const char *b) { return cs_str_new(b, (int32_t)strlen(b)); }

static char *cs_utf8(int64_t s) {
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
  out[n] = '\0';
  return out;
}

static int64_t cs_new_obj(const char *name) {
  jc_class *k = jc_class_for_name(name);
  if (k == NULL) return 0;
  return (int64_t)(intptr_t)jc_alloc(k);
}

static void cs_throw(const char *cls, const char *msg) {
  jc_throw_class(jc_class_for_name(cls), msg);
}

static void cs_throw_sioobe(const char *msg) {
  cs_throw("java/lang/StringIndexOutOfBoundsException", msg);
}

/* --------------------------------------------------------------- Enum/Class */

int32_t jc_builtin_enum_constants(jc_class *k, int64_t *out, int32_t max) {
  if (k == NULL || k->name == NULL) return 0;
  const char *name = k->name;
  int64_t (*make)(int32_t) = NULL;
  int32_t count = 0;
  int32_t which_anno = -1;
  if (strcmp(name, "java/time/Month") == 0) { make = jc_month_of; count = 12; }
  else if (strcmp(name, "java/time/DayOfWeek") == 0) { make = jc_dow_of; count = 7; }
  else if (strcmp(name, "java/time/temporal/ChronoField") == 0) { make = jc_chronofield_of; count = 30; }
  else if (strcmp(name, "java/time/temporal/ChronoUnit") == 0) { make = jc_chronounit_of; count = 16; }
  else if (strcmp(name, "java/util/Locale$Category") == 0) { make = jc_locale_category; count = 2; }
  else if (strcmp(name, "java/nio/file/LinkOption") == 0) { make = jc_fs_enum; count = 1; }
  else if (strcmp(name, "java/nio/file/StandardCopyOption") == 0) { make = jc_fs_enum; count = 3; }
  else if (strcmp(name, "java/nio/file/StandardOpenOption") == 0) { make = jc_fs_enum; count = 10; }
  else if (strcmp(name, "java/nio/file/FileVisitOption") == 0) { make = jc_fs_enum; count = 1; }
  else if (strcmp(name, "java/nio/file/attribute/PosixFilePermission") == 0) { make = jc_fs_enum; count = 9; }
  else if (strcmp(name, "java/lang/annotation/RetentionPolicy") == 0) { which_anno = 0; count = 3; }
  else if (strcmp(name, "java/lang/annotation/ElementType") == 0) { which_anno = 1; count = 12; }
  if (make == NULL && which_anno < 0) return 0;
  int32_t base = 0;
  if (strcmp(name, "java/nio/file/StandardCopyOption") == 0) base = 1;
  else if (strcmp(name, "java/nio/file/StandardOpenOption") == 0) base = 4;
  else if (strcmp(name, "java/nio/file/FileVisitOption") == 0) base = 14;
  else if (strcmp(name, "java/nio/file/attribute/PosixFilePermission") == 0) base = 19;
  for (int32_t i = 0; i < count; i++) {
    if (out != NULL && i < max) {
      out[i] = which_anno >= 0 ? jc_anno_enum_of(which_anno, i) : make(base + i);
    }
  }
  return count;
}

int64_t jc_enum_valueOf(int64_t cls, int64_t name) {
  if (cls == 0 || name == 0) jc_throw_null();
  if (!jc_class_isEnum(cls)) {
    cs_throw("java/lang/IllegalArgumentException", "not an enum class");
    return 0;
  }
  jc_class *k = (jc_class *)(intptr_t)cls;
  int32_t n = jc_reflect_enum_constants(k, NULL, 0);
  if (n > 0) {
    int64_t *vals = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)n);
    jc_reflect_enum_constants(k, vals, n);
    for (int32_t i = 0; i < n; i++) {
      if (jc_str_equals(jc_enum_name(vals[i]), name)) return vals[i];
    }
  }
  cs_throw("java/lang/IllegalArgumentException", "No enum constant");
  return 0;
}

int64_t jc_class_getEnumConstants(int64_t cls) {
  if (cls == 0) jc_throw_null();
  if (!jc_class_isEnum(cls)) return 0;
  jc_class *k = (jc_class *)(intptr_t)cls;
  int32_t n = jc_reflect_enum_constants(k, NULL, 0);
  char an[512];
  snprintf(an, sizeof an, "[L%s;", k->name);
  jc_class *ak = jc_class_for_name(an);
  if (ak == NULL) ak = jc_class_for_name("[Ljava/lang/Object;");
  jc_array *a = (jc_array *)jc_newarray(ak, n, 8);
  if (n > 0) jc_reflect_enum_constants(k, (int64_t *)a->data, n);
  return (int64_t)(intptr_t)a;
}

int64_t jc_class_cast(int64_t cls, int64_t obj) {
  if (cls == 0) jc_throw_null();
  if (obj != 0 && !jc_instanceof(obj, (jc_class *)(intptr_t)cls)) {
    cs_throw("java/lang/ClassCastException", "cannot cast object");
  }
  return obj;
}

static int64_t cs_concat_str(int64_t a, const char *b) {
  jc_string *as = (jc_string *)(intptr_t)a;
  size_t bl = strlen(b);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, a);
  jc_sb_append_str(sb, cs_str_new(b, (int32_t)bl));
  return jc_sb_to_string(sb);
}

static int64_t cs_canonical_name(jc_class *k) {
  if (k == NULL) return 0;
  if (k->kind == JC_KIND_PRIMITIVE) {
    const char *n = k->name ? k->name : "";
    return cs_str_new(n, (int32_t)strlen(n));
  }
  if (k->kind == JC_KIND_ARRAY) {
    if (k->component == NULL) return 0;
    int64_t base = cs_canonical_name(k->component);
    if (base == 0) return 0;
    return cs_concat_str(base, "[]");
  }
  if (k->has_inner) {
    if (k->inner_name == NULL || k->inner_name[0] == '\0') return 0;
    if (k->has_enclosing_method) return 0;
    if (k->outer_class != NULL && k->outer_class[0] != '\0') {
      jc_class *oc = jc_class_for_name(k->outer_class);
      int64_t outer = oc != NULL ? cs_canonical_name(oc) : 0;
      if (outer == 0) {
        const char *n = k->outer_class;
        char buf[512];
        size_t o = 0;
        for (size_t i = 0; n[i] && o + 1 < sizeof buf; i++)
          buf[o++] = (n[i] == '/' || n[i] == '$') ? '.' : n[i];
        buf[o] = '\0';
        outer = cs_str_new(buf, (int32_t)o);
      }
      int64_t outerDot = cs_concat_str(outer, ".");
      return cs_concat_str(outerDot, k->inner_name);
    }
  }
  if (k->has_enclosing_method) return 0;
  const char *n = k->name ? k->name : "";
  char buf[512];
  size_t o = 0;
  for (size_t i = 0; n[i] && o + 1 < sizeof buf; i++) {
    char c = n[i];
    if (c == '/' || c == '$') c = '.';
    buf[o++] = c;
  }
  buf[o] = '\0';
  return cs_str_new(buf, (int32_t)o);
}

int64_t jc_class_getCanonicalName(int64_t cls) {
  if (cls == 0) jc_throw_null();
  return cs_canonical_name((jc_class *)(intptr_t)cls);
}

int64_t jc_reflect_classloader_loadClass(int64_t loader, int64_t name) {
  return jc_reflect_forName_init(name, 0, loader);
}
int64_t jc_reflect_classloader_loadClass2(int64_t loader, int64_t name, int32_t init) {
  return jc_reflect_forName_init(name, init, loader);
}

int32_t jc_system_identityHashCode(int64_t o) {
  if (o == 0) return 0;
  uint64_t p = (uint64_t)o;
  return (int32_t)(p ^ (p >> 32));
}
int64_t jc_system_lineSeparator(void) {
#ifdef _WIN32
  return cs_str_new("\r\n", 2);
#else
  return cs_str_new("\n", 1);
#endif
}
void jc_system_setSecurityManager(int64_t o) { (void)o; }

int64_t jc_access_doPrivileged(int64_t action) {
  if (action == 0) jc_throw_null();
  jc_class *k = jc_class_of(action);
  jc_class *iface = jc_class_for_name("java/security/PrivilegedAction");
  void *fn = NULL;
  if (iface != NULL) fn = jc_itab_lookup_opt(k, iface, "run", "()Ljava/lang/Object;");
  if (fn == NULL) {
    iface = jc_class_for_name("java/security/PrivilegedExceptionAction");
    if (iface != NULL) fn = jc_itab_lookup_opt(k, iface, "run", "()Ljava/lang/Object;");
  }
  if (fn == NULL) {
    cs_throw("java/lang/IllegalArgumentException", "not a privileged action");
    return 0;
  }
  return ((int64_t (*)(int64_t))fn)(action);
}
int64_t jc_access_doPrivileged2(int64_t action, int64_t ctx) {
  (void)ctx;
  return jc_access_doPrivileged(action);
}

/* ------------------------------------------------------- String / builders */

void jc_str_getChars(int64_t s, int32_t srcBegin, int32_t srcEnd, int64_t arr, int32_t dstBegin) {
  jc_string *str = cs_str(s);
  if (srcBegin < 0 || srcEnd > str->length || srcBegin > srcEnd) cs_throw_sioobe("string index out of range");
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (dstBegin < 0 || dstBegin + (srcEnd - srcBegin) > a->length) jc_throw_aioobe();
  if (srcEnd > srcBegin) {
    memcpy(a->data + (size_t)dstBegin * 2, str->chars + srcBegin,
           sizeof(uint16_t) * (size_t)(srcEnd - srcBegin));
  }
}

static int32_t cs_cp_count(const uint16_t *chars, int32_t n) {
  int32_t c = 0;
  for (int32_t i = 0; i < n; i++) {
    uint32_t ch = chars[i];
    if (ch >= 0xD800 && ch <= 0xDBFF && i + 1 < n &&
        chars[i + 1] >= 0xDC00 && chars[i + 1] <= 0xDFFF) {
      i++;
    }
    c++;
  }
  return c;
}

int32_t jc_str_codePointCount(int64_t s, int32_t begin, int32_t end) {
  jc_string *str = cs_str(s);
  if (begin < 0 || end > str->length || begin > end) jc_throw_aioobe();
  return cs_cp_count(str->chars + begin, end - begin);
}

int32_t jc_str_regionMatches(int64_t s, int32_t ignore, int32_t toff,
                             int64_t other, int32_t ooff, int32_t len) {
  jc_string *a = cs_str(s);
  jc_string *b = cs_str(other);
  if (toff < 0 || ooff < 0 || len < 0 || toff + len > a->length || ooff + len > b->length)
    return 0;
  for (int32_t i = 0; i < len; i++) {
    uint32_t ca = a->chars[toff + i], cb = b->chars[ooff + i];
    if (ca == cb) continue;
    if (ignore && jc_unicode_fold((int32_t)ca) == jc_unicode_fold((int32_t)cb)) continue;
    return 0;
  }
  return 1;
}
int32_t jc_str_regionMatches_noignore(int64_t s, int32_t toff, int64_t other, int32_t ooff, int32_t len) {
  return jc_str_regionMatches(s, 0, toff, other, ooff, len);
}

int32_t jc_string_lastIndexOf_char_from(int64_t s, int32_t ch, int32_t from) {
  jc_string *str = cs_str(s);
  if (from < 0 || ch < 0 || ch > 0x10FFFF) return -1;
  if (ch <= 0xFFFF) {
    if (from >= str->length) from = str->length - 1;
    for (int32_t i = from; i >= 0; i--) {
      if (str->chars[i] == (uint16_t)ch) return i;
    }
    return -1;
  }
  uint16_t hi = (uint16_t)(0xD800 + ((ch - 0x10000) >> 10));
  uint16_t lo = (uint16_t)(0xDC00 + ((ch - 0x10000) & 0x3FF));
  if (from > str->length - 2) from = str->length - 2;
  for (int32_t i = from; i >= 0; i--) {
    if (str->chars[i] == hi && str->chars[i + 1] == lo) return i;
  }
  return -1;
}
int32_t jc_string_lastIndexOf_str_from(int64_t s, int64_t sub, int32_t from) {
  jc_string *str = cs_str(s);
  jc_string *t = cs_str(sub);
  if (from < 0) return -1;
  if (t->length == 0) return from > str->length ? str->length : from;
  if (from > str->length - t->length) from = str->length - t->length;
  for (int32_t i = from; i >= 0; i--) {
    int32_t j = 0;
    while (j < t->length && str->chars[i + j] == t->chars[j]) j++;
    if (j == t->length) return i;
  }
  return -1;
}
int32_t jc_str_compareToIgnoreCase(int64_t a, int64_t b) {
  jc_string *x = cs_str(a), *y = cs_str(b);
  int32_t n = x->length < y->length ? x->length : y->length;
  for (int32_t i = 0; i < n; i++) {
    uint32_t ca = x->chars[i], cb = y->chars[i];
    if (ca != cb) {
      int64_t fa = jc_unicode_fold((int32_t)ca);
      int64_t fb = jc_unicode_fold((int32_t)cb);
      if (fa != fb) return (int32_t)(fa - fb);
    }
  }
  return x->length - y->length;
}

static int32_t cs_seq_length(int64_t seq) {
  if (seq == 0) return 4;
  jc_class *k = jc_class_of(seq);
  if (k && (strcmp(k->name, "java/lang/StringBuilder") == 0 ||
            strcmp(k->name, "java/lang/StringBuffer") == 0)) {
    return ((jc_sb *)(intptr_t)seq)->len;
  }
  return jc_str_length(jc_obj_toString(seq));
}
static const uint16_t *cs_seq_chars(int64_t seq, int32_t *out_len) {
  if (seq == 0) { *out_len = 4; return u"null"; }
  jc_class *k = jc_class_of(seq);
  if (k && (strcmp(k->name, "java/lang/StringBuilder") == 0 ||
            strcmp(k->name, "java/lang/StringBuffer") == 0)) {
    jc_sb *b = (jc_sb *)(intptr_t)seq;
    *out_len = b->len;
    return b->data;
  }
  jc_string *s = (jc_string *)(intptr_t)jc_obj_toString(seq);
  *out_len = s->length;
  return s->chars;
}

void jc_sb_append_seq_range(int64_t sb, int64_t seq, int32_t start, int32_t end) {
  int32_t n = 0;
  const uint16_t *c = cs_seq_chars(seq, &n);
  if (start < 0 || end > n || start > end) jc_throw_aioobe();
  jc_sb *b = (jc_sb *)(intptr_t)sb;
  if (b->len + (end - start) + 1 > b->cap) {
    int32_t cap = b->cap ? b->cap : 16;
    while (cap < b->len + (end - start) + 1) cap *= 2;
    uint16_t *nd = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)cap);
    if (b->data && b->len) memcpy(nd, b->data, sizeof(uint16_t) * (size_t)b->len);
    b->data = nd;
    b->cap = cap;
  }
  if (end > start) memcpy(b->data + b->len, c + start, sizeof(uint16_t) * (size_t)(end - start));
  b->len += end - start;
  b->data[b->len] = 0;
}

void jc_sb_append_codepoint(int64_t sb, int32_t cp) {
  if (cp < 0 || cp > 0x10FFFF) {
    cs_throw("java/lang/IllegalArgumentException", "invalid code point");
    return;
  }
  if (cp >= 0x10000) {
    cp -= 0x10000;
    jc_sb_append_char(sb, 0xD800 + (cp >> 10));
    jc_sb_append_char(sb, 0xDC00 + (cp & 0x3FF));
  } else {
    jc_sb_append_char(sb, cp);
  }
}

void jc_sb_get_chars(int64_t sb, int32_t srcBegin, int32_t srcEnd, int64_t arr, int32_t dstBegin) {
  jc_sb *b = (jc_sb *)(intptr_t)sb;
  if (srcBegin < 0 || srcEnd > b->len || srcBegin > srcEnd) cs_throw_sioobe("string index out of range");
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (dstBegin < 0 || dstBegin + (srcEnd - srcBegin) > a->length) jc_throw_aioobe();
  if (srcEnd > srcBegin) {
    memcpy(a->data + (size_t)dstBegin * 2, b->data + srcBegin,
           sizeof(uint16_t) * (size_t)(srcEnd - srcBegin));
  }
}

int32_t jc_sb_last_index_of_str_from(int64_t sb, int64_t s, int32_t from) {
  jc_sb *b = (jc_sb *)(intptr_t)sb;
  if (s == 0) return -1;
  jc_string *t = (jc_string *)(intptr_t)s;
  if (from < 0) return -1;
  if (t->length == 0) return from > b->len ? b->len : from;
  if (from > b->len - t->length) from = b->len - t->length;
  for (int32_t i = from; i >= 0; i--) {
    int32_t j = 0;
    while (j < t->length && b->data[i + j] == t->chars[j]) j++;
    if (j == t->length) return i;
  }
  return -1;
}
int32_t jc_sb_code_point_count(int64_t sb, int32_t begin, int32_t end) {
  jc_sb *b = (jc_sb *)(intptr_t)sb;
  if (begin < 0 || end > b->len || begin > end) jc_throw_aioobe();
  return cs_cp_count(b->data + begin, end - begin);
}

void jc_sb_insert_chars(int64_t sb, int32_t at, int64_t arr) {
  if (arr == 0) { cs_throw("java/lang/NullPointerException", "null char[]"); return; }
  jc_array *a = (jc_array *)(intptr_t)arr;
  jc_sb *b = (jc_sb *)(intptr_t)sb;
  if (at < 0 || at > b->len) cs_throw_sioobe("insert index out of range");
  int32_t n = a->length;
  // Reuse insertion by creating a temporary Java string slice is expensive;
  // shift directly.
  if (b->len + n + 1 > b->cap) {
    int32_t cap = b->cap ? b->cap : 16;
    while (cap < b->len + n + 1) cap *= 2;
    uint16_t *nd = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)cap);
    if (b->data && b->len) memcpy(nd, b->data, sizeof(uint16_t) * (size_t)b->len);
    b->data = nd;
    b->cap = cap;
  }
  memmove(b->data + at + n, b->data + at, sizeof(uint16_t) * (size_t)(b->len - at));
  if (n > 0) memcpy(b->data + at, a->data, sizeof(uint16_t) * (size_t)n);
  b->len += n;
  b->data[b->len] = 0;
}
void jc_sb_insert_chars_range(int64_t sb, int32_t at, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) { cs_throw("java/lang/NullPointerException", "null char[]"); return; }
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  jc_sb *b = (jc_sb *)(intptr_t)sb;
  if (at < 0 || at > b->len) cs_throw_sioobe("insert index out of range");
  if (b->len + len + 1 > b->cap) {
    int32_t cap = b->cap ? b->cap : 16;
    while (cap < b->len + len + 1) cap *= 2;
    uint16_t *nd = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)cap);
    if (b->data && b->len) memcpy(nd, b->data, sizeof(uint16_t) * (size_t)b->len);
    b->data = nd;
    b->cap = cap;
  }
  memmove(b->data + at + len, b->data + at, sizeof(uint16_t) * (size_t)(b->len - at));
  if (len > 0) memcpy(b->data + at, a->data + (size_t)off * 2, sizeof(uint16_t) * (size_t)len);
  b->len += len;
  b->data[b->len] = 0;
}
void jc_sb_insert_bool(int64_t sb, int32_t at, int32_t v) {
  jc_sb_insert_str(sb, at, cs_str_cstr(v ? "true" : "false"));
}
void jc_sb_insert_float(int64_t sb, int32_t at, int64_t bits) {
  int64_t tsb = jc_sb_new();
  jc_sb_append_float(tsb, bits);
  jc_sb_insert_str(sb, at, jc_sb_to_string(tsb));
}
void jc_sb_insert_double(int64_t sb, int32_t at, int64_t bits) {
  int64_t tsb = jc_sb_new();
  jc_sb_append_double(tsb, bits);
  jc_sb_insert_str(sb, at, jc_sb_to_string(tsb));
}
void jc_sb_insert_seq_range(int64_t sb, int32_t at, int64_t seq, int32_t start, int32_t end) {
  int32_t n = 0;
  const uint16_t *c = cs_seq_chars(seq, &n);
  if (start < 0 || end > n || start > end) jc_throw_aioobe();
  // Build the slice in a temporary char array.
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[C"), end - start, 2);
  if (end > start) memcpy(a->data, c + start, sizeof(uint16_t) * (size_t)(end - start));
  // Insert directly via a temporary string built from the slice.
  jc_class *sk = jc_class_for_name("java/lang/String");
  jc_string *ts = (jc_string *)GC_MALLOC(sizeof(jc_string));
  ts->klass = sk;
  ts->length = end - start;
  ts->chars = (uint16_t *)a->data;
  jc_sb_insert_str(sb, at, (int64_t)(intptr_t)ts);
}

/* ------------------------------------------------ Character / boxed helpers */

int32_t jc_char_isHighSurrogate(int32_t c) { return c >= 0xD800 && c <= 0xDBFF; }
int32_t jc_char_isLowSurrogate(int32_t c) { return c >= 0xDC00 && c <= 0xDFFF; }
int32_t jc_char_isSurrogate(int32_t c) { return c >= 0xD800 && c <= 0xDFFF; }
int32_t jc_char_isSurrogatePair(int32_t h, int32_t l) {
  return jc_char_isHighSurrogate(h) && jc_char_isLowSurrogate(l);
}
int32_t jc_char_toCodePoint(int32_t h, int32_t l) {
  if (!jc_char_isSurrogatePair(h, l)) return h;
  return 0x10000 + ((h - 0xD800) << 10) + (l - 0xDC00);
}
int32_t jc_char_charCount(int32_t cp) {
  if (cp < 0 || cp > 0x10FFFF) {
    cs_throw("java/lang/IllegalArgumentException", "invalid code point");
    return 0;
  }
  return cp >= 0x10000 ? 2 : 1;
}
int64_t jc_char_toChars(int32_t cp) {
  if (cp < 0 || cp > 0x10FFFF) {
    cs_throw("java/lang/IllegalArgumentException", "invalid code point");
    return 0;
  }
  jc_class *ak = jc_class_for_name("[C");
  int32_t n = cp >= 0x10000 ? 2 : 1;
  jc_array *a = (jc_array *)jc_newarray(ak, n, 2);
  uint16_t *out = (uint16_t *)a->data;
  if (n == 2) {
    cp -= 0x10000;
    out[0] = (uint16_t)(0xD800 + (cp >> 10));
    out[1] = (uint16_t)(0xDC00 + (cp & 0x3FF));
  } else {
    out[0] = (uint16_t)cp;
  }
  return (int64_t)(intptr_t)a;
}
int32_t jc_char_digit(int32_t c, int32_t radix) {
  if (radix < 2 || radix > 36) return -1;
  int32_t v = -1;
  if (c >= '0' && c <= '9') v = c - '0';
  else if (c >= 'a' && c <= 'z') v = c - 'a' + 10;
  else if (c >= 'A' && c <= 'Z') v = c - 'A' + 10;
  return v >= 0 && v < radix ? v : -1;
}
int32_t jc_char_forDigit(int32_t d, int32_t radix) {
  if (radix < 2 || radix > 36 || d < 0 || d >= radix) return 0;
  return d < 10 ? '0' + d : 'a' + (d - 10);
}
int32_t jc_char_getNumericValue(int32_t c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'z') return c - 'a' + 10;
  if (c >= 'A' && c <= 'Z') return c - 'A' + 10;
  return -1;
}
int32_t jc_char_isISOControl(int32_t c) {
  return (c >= 0 && c <= 0x1F) || (c >= 0x7F && c <= 0x9F);
}
int32_t jc_char_isDefined(int32_t c) {
  return c >= 0 && c <= 0x10FFFF && !(c >= 0xD800 && c <= 0xDFFF);
}

static int32_t cs_bit_count32(uint32_t v) {
  int32_t n = 0;
  while (v) { v &= v - 1; n++; }
  return n;
}
static int32_t cs_bit_count64(uint64_t v) {
  int32_t n = 0;
  while (v) { v &= v - 1; n++; }
  return n;
}
int32_t jc_int_numberOfLeadingZeros(int32_t v) {
  uint32_t u = (uint32_t)v;
  if (u == 0) return 32;
  int32_t n = 0;
  while ((u & 0x80000000u) == 0) { n++; u <<= 1; }
  return n;
}
int32_t jc_int_numberOfTrailingZeros(int32_t v) {
  uint32_t u = (uint32_t)v;
  if (u == 0) return 32;
  int32_t n = 0;
  while ((u & 1u) == 0) { n++; u >>= 1; }
  return n;
}
int32_t jc_int_bitCount(int32_t v) { return cs_bit_count32((uint32_t)v); }
int32_t jc_int_highestOneBit(int32_t v) {
  uint32_t u = (uint32_t)v;
  if (u == 0) return 0;
  u |= u >> 1; u |= u >> 2; u |= u >> 4; u |= u >> 8; u |= u >> 16;
  return (int32_t)(u - (u >> 1));
}
int32_t jc_int_lowestOneBit(int32_t v) { return (int32_t)((uint32_t)v & (0u - (uint32_t)v)); }
int32_t jc_int_rotateLeft(int32_t v, int32_t d) {
  uint32_t u = (uint32_t)v;
  int32_t s = d & 31;
  return (int32_t)((u << s) | (u >> ((32 - s) & 31)));
}
int32_t jc_int_rotateRight(int32_t v, int32_t d) {
  uint32_t u = (uint32_t)v;
  int32_t s = d & 31;
  return (int32_t)((u >> s) | (u << ((32 - s) & 31)));
}
int32_t jc_int_reverse(int32_t v) {
  uint32_t u = (uint32_t)v, r = 0;
  for (int i = 0; i < 32; i++) { r = (r << 1) | (u & 1); u >>= 1; }
  return (int32_t)r;
}
int32_t jc_int_reverseBytes(int32_t v) {
  uint32_t u = (uint32_t)v;
  return (int32_t)(((u & 0xff) << 24) | ((u & 0xff00) << 8) | ((u >> 8) & 0xff00) | (u >> 24));
}
int32_t jc_int_signum(int32_t v) { return v > 0 ? 1 : (v < 0 ? -1 : 0); }
int32_t jc_int_compareUnsigned(int32_t a, int32_t b) {
  uint32_t x = (uint32_t)a, y = (uint32_t)b;
  return x < y ? -1 : (x > y ? 1 : 0);
}
int32_t jc_int_divideUnsigned(int32_t a, int32_t b) {
  uint32_t x = (uint32_t)a, y = (uint32_t)b;
  if (y == 0) jc_throw_arith();
  return (int32_t)(x / y);
}
int32_t jc_int_remainderUnsigned(int32_t a, int32_t b) {
  uint32_t x = (uint32_t)a, y = (uint32_t)b;
  if (y == 0) jc_throw_arith();
  return (int32_t)(x % y);
}
int64_t jc_int_toUnsignedLong(int32_t v) { return (int64_t)(uint64_t)(uint32_t)v; }

int32_t jc_long_numberOfLeadingZeros(int64_t v) {
  uint64_t u = (uint64_t)v;
  if (u == 0) return 64;
  int32_t n = 0;
  while ((u & 0x8000000000000000ULL) == 0) { n++; u <<= 1; }
  return n;
}
int32_t jc_long_numberOfTrailingZeros(int64_t v) {
  uint64_t u = (uint64_t)v;
  if (u == 0) return 64;
  int32_t n = 0;
  while ((u & 1ULL) == 0) { n++; u >>= 1; }
  return n;
}
int32_t jc_long_bitCount(int64_t v) { return cs_bit_count64((uint64_t)v); }
int64_t jc_long_highestOneBit(int64_t v) {
  uint64_t u = (uint64_t)v;
  if (u == 0) return 0;
  u |= u >> 1; u |= u >> 2; u |= u >> 4; u |= u >> 8; u |= u >> 16; u |= u >> 32;
  return (int64_t)(u - (u >> 1));
}
int64_t jc_long_lowestOneBit(int64_t v) { return (int64_t)((uint64_t)v & (0ULL - (uint64_t)v)); }
int64_t jc_long_rotateLeft(int64_t v, int32_t d) {
  uint64_t u = (uint64_t)v;
  int32_t s = d & 63;
  return (int64_t)((u << s) | (u >> ((64 - s) & 63)));
}
int64_t jc_long_rotateRight(int64_t v, int32_t d) {
  uint64_t u = (uint64_t)v;
  int32_t s = d & 63;
  return (int64_t)((u >> s) | (u << ((64 - s) & 63)));
}
int64_t jc_long_reverse(int64_t v) {
  uint64_t u = (uint64_t)v, r = 0;
  for (int i = 0; i < 64; i++) { r = (r << 1) | (u & 1); u >>= 1; }
  return (int64_t)r;
}
int64_t jc_long_reverseBytes(int64_t v) {
  uint64_t u = (uint64_t)v, r = 0;
  for (int i = 0; i < 8; i++) { r = (r << 8) | (u & 0xff); u >>= 8; }
  return (int64_t)r;
}
int32_t jc_long_signum(int64_t v) { return v > 0 ? 1 : (v < 0 ? -1 : 0); }
int32_t jc_long_compareUnsigned(int64_t a, int64_t b) {
  uint64_t x = (uint64_t)a, y = (uint64_t)b;
  return x < y ? -1 : (x > y ? 1 : 0);
}
int64_t jc_long_divideUnsigned(int64_t a, int64_t b) {
  uint64_t x = (uint64_t)a, y = (uint64_t)b;
  if (y == 0) jc_throw_arith();
  return (int64_t)(x / y);
}
int64_t jc_long_remainderUnsigned(int64_t a, int64_t b) {
  uint64_t x = (uint64_t)a, y = (uint64_t)b;
  if (y == 0) jc_throw_arith();
  return (int64_t)(x % y);
}

static int64_t cs_int_to_radix(int64_t value, int32_t radix, int is_long, int is_unsigned) {
  if (radix < 2 || radix > 36) {
    cs_throw("java/lang/IllegalArgumentException", "radix out of range");
    return 0;
  }
  char buf[80];
  char *p = buf + sizeof buf;
  *--p = 0;
  int neg = 0;
  uint64_t u;
  if (is_long) {
    long long sv = (long long)value;
    if (!is_unsigned && sv < 0) { neg = 1; u = (uint64_t)(-(sv + 1)) + 1; }
    else u = (uint64_t)value;
  } else {
    int32_t sv = (int32_t)value;
    if (!is_unsigned && sv < 0) { neg = 1; u = (uint64_t)(uint32_t)(-sv); }
    else u = (uint32_t)value;
  }
  if (u == 0) *--p = '0';
  while (u) {
    int d = (int)(u % (uint64_t)radix);
    *--p = (char)(d < 10 ? '0' + d : 'a' + d - 10);
    u /= (uint64_t)radix;
  }
  if (neg) *--p = '-';
  return cs_str_cstr(p);
}
int64_t jc_int_toStringRadix(int32_t v, int32_t radix) { return cs_int_to_radix(v, radix, 0, 0); }
int64_t jc_long_toStringRadix(int64_t v, int32_t radix) { return cs_int_to_radix(v, radix, 1, 0); }
int64_t jc_int_toUnsignedString(int32_t v) { return cs_int_to_radix(v, 10, 0, 1); }
int64_t jc_long_toUnsignedString(int64_t v) { return cs_int_to_radix(v, 10, 1, 1); }
int64_t jc_int_toUnsignedStringRadix(int32_t v, int32_t radix) { return cs_int_to_radix(v, radix, 0, 1); }
int64_t jc_long_toUnsignedStringRadix(int64_t v, int32_t radix) { return cs_int_to_radix(v, radix, 1, 1); }

static int64_t cs_parse_int_range(int64_t s, int32_t radix, int32_t min, int32_t max) {
  if (s == 0) jc_throw_null();
  if (radix < 2 || radix > 36) {
    cs_throw("java/lang/NumberFormatException", "radix out of range");
    return 0;
  }
  char *text = cs_utf8(s);
  char *end = NULL;
  errno = 0;
  long long v = strtoll(text, &end, radix);
  if (errno != 0 || end == text || *end != '\0' || v < min || v > max) {
    cs_throw("java/lang/NumberFormatException", text);
    return 0;
  }
  return v;
}
int32_t jc_byte_parseByte(int64_t s) { return (int32_t)cs_parse_int_range(s, 10, -128, 127); }
int32_t jc_byte_parseByte_radix(int64_t s, int32_t r) { return (int32_t)cs_parse_int_range(s, r, -128, 127); }
int32_t jc_short_parseShort(int64_t s) { return (int32_t)cs_parse_int_range(s, 10, -32768, 32767); }
int32_t jc_short_parseShort_radix(int64_t s, int32_t r) { return (int32_t)cs_parse_int_range(s, r, -32768, 32767); }

static int64_t cs_parse_unsigned(int64_t s, int32_t radix, int is_long) {
  if (s == 0) jc_throw_null();
  if (radix < 2 || radix > 36) {
    cs_throw("java/lang/NumberFormatException", "radix out of range");
    return 0;
  }
  char *text = cs_utf8(s);
  if (text[0] == '+') text++;
  if (text[0] == '-') { cs_throw("java/lang/NumberFormatException", text); return 0; }
  char *end = NULL;
  errno = 0;
  unsigned long long v = strtoull(text, &end, radix);
  if (errno != 0 || end == text || *end != '\0') {
    cs_throw("java/lang/NumberFormatException", text);
    return 0;
  }
  if (is_long) return (int64_t)v;
  if (v > 0xFFFFFFFFULL) { cs_throw("java/lang/NumberFormatException", text); return 0; }
  return (int32_t)(uint32_t)v;
}
int32_t jc_int_parseUnsigned(int64_t s) { return (int32_t)cs_parse_unsigned(s, 10, 0); }
int32_t jc_int_parseUnsigned_radix(int64_t s, int32_t r) { return (int32_t)cs_parse_unsigned(s, r, 0); }
int64_t jc_long_parseUnsigned(int64_t s) { return cs_parse_unsigned(s, 10, 1); }
int64_t jc_long_parseUnsigned_radix(int64_t s, int32_t r) { return cs_parse_unsigned(s, r, 1); }

static int64_t cs_decode(int64_t s, int is_long) {
  if (s == 0) jc_throw_null();
  char *text = cs_utf8(s);
  char *p = text;
  int neg = 0;
  if (*p == '-' || *p == '+') { neg = *p == '-'; p++; }
  int radix = 10;
  if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) { radix = 16; p += 2; }
  else if (p[0] == '#') { radix = 16; p++; }
  else if (p[0] == '0' && p[1] != '\0') { radix = 8; p++; }
  char *end = NULL;
  errno = 0;
  unsigned long long mag = strtoull(p, &end, radix);
  if (errno != 0 || end == p || *end != '\0') {
    cs_throw("java/lang/NumberFormatException", text);
    return 0;
  }
  if (is_long) {
    int64_t v = neg ? -(int64_t)mag : (int64_t)mag;
    return jc_box(jc_class_for_name("java/lang/Long"), v);
  }
  int32_t v = neg ? -(int32_t)mag : (int32_t)mag;
  return jc_box(jc_class_for_name("java/lang/Integer"), v);
}
int64_t jc_int_decode(int64_t s) { return cs_decode(s, 0); }
int64_t jc_long_decode(int64_t s) { return cs_decode(s, 1); }

/* ------------------------------------------------------- Arrays / Collections */

static int cs_elem_size(int32_t kind) {
  switch (kind) {
    case 0: case 8: return 1;
    case 1: case 2: return 2;
    case 3: case 6: return 4;
    default: return 8;
  }
}
static int32_t cs_arr_len(int64_t arr) { return ((jc_array *)(intptr_t)arr)->length; }

int32_t jc_arrays_equals(int64_t a, int64_t b, int32_t kind) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_array *x = (jc_array *)(intptr_t)a, *y = (jc_array *)(intptr_t)b;
  if (x->length != y->length) return 0;
  for (int32_t i = 0; i < x->length; i++) {
    switch (kind) {
      case 0:
        if (((int8_t *)x->data)[i] != ((int8_t *)y->data)[i]) return 0;
        break;
      case 8:
        if (((uint8_t *)x->data)[i] != ((uint8_t *)y->data)[i]) return 0;
        break;
      case 1:
        if (((uint16_t *)x->data)[i] != ((uint16_t *)y->data)[i]) return 0;
        break;
      case 2:
        if (((int16_t *)x->data)[i] != ((int16_t *)y->data)[i]) return 0;
        break;
      case 3:
        if (((int32_t *)x->data)[i] != ((int32_t *)y->data)[i]) return 0;
        break;
      case 4:
        if (((int64_t *)x->data)[i] != ((int64_t *)y->data)[i]) return 0;
        break;
      case 5:
        if (!jc_obj_equals(((int64_t *)x->data)[i], ((int64_t *)y->data)[i])) return 0;
        break;
      case 6: {
        float fx, fy;
        uint32_t bx = ((uint32_t *)x->data)[i], by = ((uint32_t *)y->data)[i];
        memcpy(&fx, &bx, 4); memcpy(&fy, &by, 4);
        if (isnan(fx) && isnan(fy)) break;
        if (bx != by) return 0;
        break;
      }
      case 7: {
        double dx, dy;
        int64_t bx = ((int64_t *)x->data)[i], by = ((int64_t *)y->data)[i];
        memcpy(&dx, &bx, 8); memcpy(&dy, &by, 8);
        if (isnan(dx) && isnan(dy)) break;
        if (bx != by) return 0;
        break;
      }
    }
  }
  return 1;
}

int32_t jc_arrays_hash(int64_t arr, int32_t kind) {
  if (arr == 0) return 0;
  jc_array *a = (jc_array *)(intptr_t)arr;
  int32_t h = 1;
  for (int32_t i = 0; i < a->length; i++) {
    int32_t v = 0;
    switch (kind) {
      case 0: v = ((int8_t *)a->data)[i]; break;
      case 8: v = ((uint8_t *)a->data)[i] ? 1231 : 1237; break;
      case 1: v = ((uint16_t *)a->data)[i]; break;
      case 2: v = ((int16_t *)a->data)[i]; break;
      case 3: v = ((int32_t *)a->data)[i]; break;
      case 4: {
        int64_t x = ((int64_t *)a->data)[i];
        v = (int32_t)(x ^ ((uint64_t)x >> 32));
        break;
      }
      case 5: {
        int64_t o = ((int64_t *)a->data)[i];
        v = o == 0 ? 0 : jc_obj_hashCode(o);
        break;
      }
      case 6: {
        uint32_t bits = ((uint32_t *)a->data)[i];
        float f; memcpy(&f, &bits, 4);
        if (isnan(f)) v = 0x7fc00000; else v = (int32_t)bits;
        break;
      }
      case 7: {
        int64_t bits = ((int64_t *)a->data)[i];
        double d; memcpy(&d, &bits, 8);
        if (isnan(d)) v = 0x7ff80000;
        else v = (int32_t)(bits ^ ((uint64_t)bits >> 32));
        break;
      }
    }
    h = 31 * h + v;
  }
  return h;
}

void jc_arrays_fill_range(int64_t arr, int32_t from, int32_t to, int64_t val, int32_t kind) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (from > to) cs_throw("java/lang/IllegalArgumentException", "fromIndex > toIndex");
  if (from < 0 || to > a->length) jc_throw_aioobe();
  if (kind == 5) {
    int64_t *p = (int64_t *)a->data;
    for (int32_t i = from; i < to; i++) p[i] = val;
    return;
  }
  int32_t v = (int32_t)val;
  for (int32_t i = from; i < to; i++) {
    switch (kind) {
      case 0: ((int8_t *)a->data)[i] = (int8_t)v; break;
      case 8: ((uint8_t *)a->data)[i] = (uint8_t)v; break;
      case 1: ((uint16_t *)a->data)[i] = (uint16_t)v; break;
      case 2: ((int16_t *)a->data)[i] = (int16_t)v; break;
      case 3: ((int32_t *)a->data)[i] = v; break;
      case 4: ((int64_t *)a->data)[i] = val; break;
      case 6: ((uint32_t *)a->data)[i] = (uint32_t)v; break;
      case 7: ((int64_t *)a->data)[i] = val; break;
    }
  }
}

static void cs_swap_elem(jc_array *a, int32_t i, int32_t j, int32_t kind) {
  int sz = cs_elem_size(kind);
  char tmp[16];
  char *pi = a->data + (size_t)i * (size_t)sz;
  char *pj = a->data + (size_t)j * (size_t)sz;
  memcpy(tmp, pi, (size_t)sz);
  memcpy(pi, pj, (size_t)sz);
  memcpy(pj, tmp, (size_t)sz);
}

static int64_t cs_natural_compare(int64_t a, int64_t b) {
  if (a == b) return 0;
  if (a == 0) return -1;
  if (b == 0) return 1;
  jc_class *ka = jc_class_of(a), *kb = jc_class_of(b);
  if (ka != NULL && kb != NULL && ka->name != NULL && kb->name != NULL) {
    if (strcmp(ka->name, "java/lang/String") == 0 && strcmp(kb->name, "java/lang/String") == 0)
      return jc_str_compareTo(a, b);
    if (strcmp(ka->name, kb->name) == 0) {
      if (strcmp(ka->name, "java/lang/Double") == 0)
        return jc_double_compare(jc_number_double(a), jc_number_double(b));
      if (strcmp(ka->name, "java/lang/Float") == 0)
        return jc_float_compare(jc_number_float(a), jc_number_float(b));
      if (strcmp(ka->name, "java/lang/Boolean") == 0 ||
          strcmp(ka->name, "java/lang/Integer") == 0 ||
          strcmp(ka->name, "java/lang/Long") == 0 ||
          strcmp(ka->name, "java/lang/Short") == 0 ||
          strcmp(ka->name, "java/lang/Byte") == 0 ||
          strcmp(ka->name, "java/lang/Character") == 0) {
        int64_t x = jc_number_long(a), y = jc_number_long(b);
        return x < y ? -1 : (x > y ? 1 : 0);
      }
    }
  }
  jc_class *iface = jc_class_for_name("java/lang/Comparable");
  if (iface != NULL) {
    void *fn = jc_itab_lookup_opt(ka, iface, "compareTo", "(Ljava/lang/Object;)I");
    if (fn) return ((int32_t (*)(int64_t, int64_t))fn)(a, b);
  }
  return jc_obj_equals(a, b) ? 0 : 1;
}

void jc_arrays_sort_range_cmp(int64_t arr, int32_t from, int32_t to, int64_t cmp) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (from < 0 || from > to || to > a->length) jc_throw_aioobe();
  jc_class *iface = jc_class_for_name("java/util/Comparator");
  void *fn = jc_itab_lookup_opt(jc_class_of(cmp), iface, "compare", "(Ljava/lang/Object;Ljava/lang/Object;)I");
  int64_t *p = (int64_t *)a->data;
  for (int32_t i = from + 1; i < to; i++) {
    int64_t v = p[i];
    int32_t j = i - 1;
    while (j >= from && ((int32_t (*)(int64_t, int64_t, int64_t))fn)(cmp, v, p[j]) < 0) {
      p[j + 1] = p[j];
      j--;
    }
    p[j + 1] = v;
  }
}

void jc_arrays_sort_range(int64_t arr, int32_t from, int32_t to, int32_t kind, jc_class *comparable) {
  (void)comparable;
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (from < 0 || from > to || to > a->length) jc_throw_aioobe();
  if (kind == 5) {
    int64_t *p = (int64_t *)a->data;
    for (int32_t i = from + 1; i < to; i++) {
      int64_t v = p[i];
      int32_t j = i - 1;
      while (j >= from && cs_natural_compare(v, p[j]) < 0) { p[j + 1] = p[j]; j--; }
      p[j + 1] = v;
    }
    return;
  }
  for (int32_t i = from + 1; i < to; i++) {
    int32_t j = i - 1;
    while (j >= from) {
      int cmp = 0;
      switch (kind) {
        case 0: cmp = ((int8_t *)a->data)[j] > ((int8_t *)a->data)[i] ? 1 : 0; break;
        case 8: cmp = (((uint8_t *)a->data)[j] & 1) > (((uint8_t *)a->data)[i] & 1) ? 1 : 0; break;
        case 1: cmp = ((uint16_t *)a->data)[j] > ((uint16_t *)a->data)[i] ? 1 : 0; break;
        case 2: cmp = ((int16_t *)a->data)[j] > ((int16_t *)a->data)[i] ? 1 : 0; break;
        case 3: cmp = ((int32_t *)a->data)[j] > ((int32_t *)a->data)[i] ? 1 : 0; break;
        case 4: cmp = ((int64_t *)a->data)[j] > ((int64_t *)a->data)[i] ? 1 : 0; break;
        case 6: {
          float x, y;
          uint32_t bx = ((uint32_t *)a->data)[j], by = ((uint32_t *)a->data)[i];
          memcpy(&x, &bx, 4); memcpy(&y, &by, 4);
          cmp = x > y || (isnan(x) && !isnan(y)) ? 1 : 0;
          break;
        }
        case 7: {
          double x, y;
          int64_t bx = ((int64_t *)a->data)[j], by = ((int64_t *)a->data)[i];
          memcpy(&x, &bx, 8); memcpy(&y, &by, 8);
          cmp = x > y || (isnan(x) && !isnan(y)) ? 1 : 0;
          break;
        }
      }
      if (!cmp) break;
      j--;
    }
    if (j + 1 != i) {
      // rotate element i down to j+1
      int32_t k = i;
      while (k > j + 1) {
        cs_swap_elem(a, k, k - 1, kind);
        k--;
      }
    }
  }
}

int32_t jc_arrays_binarySearch(int64_t arr, int64_t key, int32_t kind, jc_class *comparable) {
  (void)comparable;
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  int32_t lo = 0, hi = a->length - 1;
  while (lo <= hi) {
    int32_t mid = lo + ((hi - lo) >> 1);
    int cmp = 0;
    switch (kind) {
      case 0: { int32_t v = ((int8_t *)a->data)[mid]; cmp = v < (int32_t)key ? -1 : (v > (int32_t)key ? 1 : 0); break; }
      case 1: { int32_t v = ((uint16_t *)a->data)[mid]; cmp = v < (int32_t)key ? -1 : (v > (int32_t)key ? 1 : 0); break; }
      case 2: { int32_t v = ((int16_t *)a->data)[mid]; cmp = v < (int32_t)key ? -1 : (v > (int32_t)key ? 1 : 0); break; }
      case 3: { int32_t v = ((int32_t *)a->data)[mid]; cmp = v < (int32_t)key ? -1 : (v > (int32_t)key ? 1 : 0); break; }
      case 4: { int64_t v = ((int64_t *)a->data)[mid]; cmp = v < key ? -1 : (v > key ? 1 : 0); break; }
      case 5: { int64_t v = ((int64_t *)a->data)[mid]; cmp = (int)cs_natural_compare(v, key); break; }
      case 6: {
        float x, y; uint32_t bx = ((uint32_t *)a->data)[mid], by = (uint32_t)key;
        memcpy(&x, &bx, 4); memcpy(&y, &by, 4);
        cmp = x < y ? -1 : (x > y ? 1 : 0); break;
      }
      case 7: {
        double x, y; int64_t bx = ((int64_t *)a->data)[mid];
        memcpy(&x, &bx, 8); memcpy(&y, &key, 8);
        cmp = x < y ? -1 : (x > y ? 1 : 0); break;
      }
    }
    if (cmp < 0) lo = mid + 1;
    else if (cmp > 0) hi = mid - 1;
    else return mid;
  }
  return -(lo + 1);
}

static void cs_deep_to_string(int64_t arr, int64_t sb, int depth);

static int32_t cs_is_primitive_array(jc_class *k, int32_t *kind) {
  if (!k || !k->name || k->name[0] != '[' || k->name[1] == '[' || k->name[1] == 'L') return 0;
  switch (k->name[1]) {
    case 'B': *kind = 0; return 1;
    case 'C': *kind = 1; return 1;
    case 'S': *kind = 2; return 1;
    case 'I': *kind = 3; return 1;
    case 'J': *kind = 4; return 1;
    case 'F': *kind = 6; return 1;
    case 'D': *kind = 7; return 1;
    case 'Z': *kind = 8; return 1;
  }
  return 0;
}

static void cs_append_prim_array(int64_t arr, int64_t sb, int32_t kind) {
  jc_array *a = (jc_array *)(intptr_t)arr;
  jc_sb_append_char(sb, '[');
  char buf[64];
  for (int32_t i = 0; i < a->length; i++) {
    if (i) jc_sb_append_str(sb, cs_str_cstr(", "));
    switch (kind) {
      case 0: snprintf(buf, sizeof buf, "%d", ((int8_t *)a->data)[i]); break;
      case 8: snprintf(buf, sizeof buf, "%s", ((uint8_t *)a->data)[i] ? "true" : "false"); break;
      case 1: snprintf(buf, sizeof buf, "%u", ((uint16_t *)a->data)[i]); break;
      case 2: snprintf(buf, sizeof buf, "%d", ((int16_t *)a->data)[i]); break;
      case 3: snprintf(buf, sizeof buf, "%d", ((int32_t *)a->data)[i]); break;
      case 4: snprintf(buf, sizeof buf, "%lld", (long long)((int64_t *)a->data)[i]); break;
      case 6: { float f; uint32_t b = ((uint32_t *)a->data)[i]; memcpy(&f, &b, 4);
        int64_t fsb = jc_sb_new(); jc_sb_append_float(fsb, b); jc_sb_append_str(sb, jc_sb_to_string(fsb)); continue; }
      case 7: { int64_t b = ((int64_t *)a->data)[i];
        int64_t fsb = jc_sb_new(); jc_sb_append_double(fsb, b); jc_sb_append_str(sb, jc_sb_to_string(fsb)); continue; }
    }
    jc_sb_append_str(sb, cs_str_cstr(buf));
  }
  jc_sb_append_char(sb, ']');
}

static void cs_deep_to_string(int64_t arr, int64_t sb, int depth) {
  if (arr == 0) { jc_sb_append_str(sb, cs_str_cstr("null")); return; }
  if (depth > 32) { jc_sb_append_str(sb, cs_str_cstr("[...]")); return; }
  jc_array *a = (jc_array *)(intptr_t)arr;
  jc_class *k = jc_class_of(arr);
  int32_t kind = 0;
  if (cs_is_primitive_array(k, &kind)) { cs_append_prim_array(arr, sb, kind); return; }
  jc_sb_append_char(sb, '[');
  int64_t *p = (int64_t *)a->data;
  for (int32_t i = 0; i < a->length; i++) {
    if (i) jc_sb_append_str(sb, cs_str_cstr(", "));
    int64_t v = p[i];
    if (v == 0) { jc_sb_append_str(sb, cs_str_cstr("null")); continue; }
    jc_class *vk = jc_class_of(v);
    if (vk && vk->name && vk->name[0] == '[') cs_deep_to_string(v, sb, depth + 1);
    else jc_sb_append_obj(sb, v);
  }
  jc_sb_append_char(sb, ']');
}

int64_t jc_arrays_deepToString(int64_t arr) {
  int64_t sb = jc_sb_new();
  cs_deep_to_string(arr, sb, 0);
  return jc_sb_to_string(sb);
}

static int32_t cs_deep_equals(int64_t a, int64_t b, int depth) {
  if (a == b) return 1;
  if (a == 0 || b == 0 || depth > 32) return 0;
  jc_array *x = (jc_array *)(intptr_t)a, *y = (jc_array *)(intptr_t)b;
  if (x->length != y->length) return 0;
  jc_class *ka = jc_class_of(a), *kb = jc_class_of(b);
  int32_t kind = 0;
  if (cs_is_primitive_array(ka, &kind)) {
    if (!cs_is_primitive_array(kb, &kind)) return 0;
    return jc_arrays_equals(a, b, kind);
  }
  int64_t *px = (int64_t *)x->data, *py = (int64_t *)y->data;
  for (int32_t i = 0; i < x->length; i++) {
    int64_t va = px[i], vb = py[i];
    if (va == vb) continue;
    if (va == 0 || vb == 0) return 0;
    jc_class *vka = jc_class_of(va), *vkb = jc_class_of(vb);
    if (vka && vka->name && vka->name[0] == '[') {
      if (!cs_deep_equals(va, vb, depth + 1)) return 0;
    } else if (!jc_obj_equals(va, vb)) return 0;
  }
  return 1;
}
int32_t jc_arrays_deepEquals(int64_t a, int64_t b) { return cs_deep_equals(a, b, 0); }

int32_t jc_collections_addAll(int64_t coll, int64_t arr) {
  if (coll == 0 || arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t *p = (int64_t *)a->data;
  int32_t changed = 0;
  for (int32_t i = 0; i < a->length; i++) {
    if (jc_coll_add(coll, p[i])) changed = 1;
  }
  return changed;
}
int64_t jc_collections_singleton(int64_t v) {
  int64_t s = cs_new_obj("java/util/HashSet");
  jc_hashset_init(s);
  jc_set_add(s, v);
  return jc_collections_unmodifiable_set(s);
}
int64_t jc_collections_singletonMap(int64_t k, int64_t v) {
  int64_t m = cs_new_obj("java/util/HashMap");
  jc_map_init(m);
  jc_map_put(m, k, v);
  return jc_collections_unmodifiable_map(m);
}
int64_t jc_collections_emptyIterator(void) {
  int64_t l = cs_new_obj("java/util/ArrayList");
  jc_list_init(l);
  return jc_list_iterator(l);
}
int64_t jc_collections_nCopies(int32_t n, int64_t v) {
  if (n < 0) { cs_throw("java/lang/IllegalArgumentException", "n < 0"); return 0; }
  int64_t l = cs_new_obj("java/util/ArrayList");
  jc_list_init_cap(l, n);
  for (int32_t i = 0; i < n; i++) jc_list_add(l, v);
  return jc_collections_unmodifiable_list(l);
}
void jc_collections_fill(int64_t list, int64_t v) {
  int32_t n = jc_list_size(list);
  for (int32_t i = 0; i < n; i++) jc_list_set(list, i, v);
}
void jc_collections_copy(int64_t dst, int64_t src) {
  int32_t n = jc_list_size(src);
  int32_t dn = jc_list_size(dst);
  if (n > dn) {
    cs_throw("java/lang/IndexOutOfBoundsException", "Source does not fit in dest");
    return;
  }
  for (int32_t i = 0; i < n; i++) jc_list_set(dst, i, jc_list_get(src, i));
}
int64_t jc_stack_push(int64_t self, int64_t v) {
  jc_list_add(self, v);
  return v;
}

/* ----------------------------------------------------- Objects / Optional */

int32_t jc_objects_checkIndex(int32_t index, int32_t length) {
  if (index < 0 || index >= length) {
    cs_throw("java/lang/IndexOutOfBoundsException", "Index out of bounds");
    return 0;
  }
  return index;
}
int32_t jc_objects_checkFromIndexSize(int32_t from, int32_t size, int32_t length) {
  if (from < 0 || size < 0 || (int64_t)from + (int64_t)size > length || from > length) {
    cs_throw("java/lang/IndexOutOfBoundsException", "Range out of bounds");
    return 0;
  }
  return from;
}
int64_t jc_objects_requireNonNull_supplier(int64_t o, int64_t supplier) {
  if (o != 0) return o;
  jc_class *iface = jc_class_for_name("java/util/function/Supplier");
  void *fn = jc_itab_lookup_opt(jc_class_of(supplier), iface, "get", "()Ljava/lang/Object;");
  if (fn) ((void (*)(int64_t))fn)(supplier);
  jc_throw_null();
  return 0;
}
int64_t jc_objects_toString(int64_t o) {
  return o == 0 ? cs_str_cstr("null") : jc_obj_toString(o);
}
int64_t jc_objects_toString_null(int64_t o, int64_t n) {
  return o == 0 ? n : jc_obj_toString(o);
}

static int64_t cs_opt_val(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}
int64_t jc_optional_map(int64_t o, int64_t fn) {
  int64_t v = cs_opt_val(o);
  if (fn == 0) jc_throw_null();
  if (v == 0) return jc_optional_empty();
  jc_class *iface = jc_class_for_name("java/util/function/Function");
  void *f = jc_itab_lookup_opt(jc_class_of(fn), iface, "apply", "(Ljava/lang/Object;)Ljava/lang/Object;");
  int64_t r = ((int64_t (*)(int64_t, int64_t))f)(fn, v);
  return r == 0 ? jc_optional_empty() : jc_optional_of(r);
}
int64_t jc_optional_flatMap(int64_t o, int64_t fn) {
  int64_t v = cs_opt_val(o);
  if (fn == 0) jc_throw_null();
  if (v == 0) return jc_optional_empty();
  jc_class *iface = jc_class_for_name("java/util/function/Function");
  void *f = jc_itab_lookup_opt(jc_class_of(fn), iface, "apply", "(Ljava/lang/Object;)Ljava/lang/Object;");
  int64_t r = ((int64_t (*)(int64_t, int64_t))f)(fn, v);
  if (r == 0) jc_throw_null();
  return r;
}
int64_t jc_optional_filter(int64_t o, int64_t pred) {
  int64_t v = cs_opt_val(o);
  if (pred == 0) jc_throw_null();
  if (v == 0) return o;
  jc_class *iface = jc_class_for_name("java/util/function/Predicate");
  void *f = jc_itab_lookup_opt(jc_class_of(pred), iface, "test", "(Ljava/lang/Object;)Z");
  return ((int32_t (*)(int64_t, int64_t))f)(pred, v) ? o : jc_optional_empty();
}
int64_t jc_optional_or(int64_t o, int64_t supplier) {
  int64_t v = cs_opt_val(o);
  if (supplier == 0) jc_throw_null();
  if (v != 0) return o;
  jc_class *iface = jc_class_for_name("java/util/function/Supplier");
  void *f = jc_itab_lookup_opt(jc_class_of(supplier), iface, "get", "()Ljava/lang/Object;");
  int64_t r = ((int64_t (*)(int64_t))f)(supplier);
  if (r == 0) jc_throw_null();
  return r;
}
void jc_optional_ifPresentOrElse(int64_t o, int64_t consumer, int64_t runnable) {
  int64_t v = cs_opt_val(o);
  if (consumer == 0 || runnable == 0) jc_throw_null();
  if (v != 0) {
    jc_class *iface = jc_class_for_name("java/util/function/Consumer");
    void *f = jc_itab_lookup_opt(jc_class_of(consumer), iface, "accept", "(Ljava/lang/Object;)V");
    ((void (*)(int64_t, int64_t))f)(consumer, v);
  } else {
    jc_class *iface = jc_class_for_name("java/lang/Runnable");
    void *f = jc_itab_lookup_opt(jc_class_of(runnable), iface, "run", "()V");
    ((void (*)(int64_t))f)(runnable);
  }
}
int64_t jc_function_identity(void) {
  jc_class *k = jc_class_for_name("jc/FunctionIdentity");
  return (int64_t)(intptr_t)jc_alloc(k);
}

/* ------------------------------------------------------------ java.io adds */

void jc_uncheckedio_init(int64_t o, int64_t msg, int64_t cause) {
  jc_throwable_init_cause(o, msg, cause);
}

/* ---------------------------------------------------------- java.text adds */

void jc_parseexception_init(int64_t o, int64_t msg, int32_t offset) {
  jc_throwable_init(o, msg);
  *(int32_t *)((char *)(intptr_t)o + 40) = offset;
}
int32_t jc_parseexception_getErrorOffset(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + 40);
}
void jc_parseposition_init(int64_t o, int32_t index) {
  if (o == 0) jc_throw_null();
  *(int32_t *)((char *)(intptr_t)o + 8) = index;
  *(int32_t *)((char *)(intptr_t)o + 12) = -1;
}
int32_t jc_parseposition_getIndex(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + 8);
}
void jc_parseposition_setIndex(int64_t o, int32_t v) {
  if (o == 0) jc_throw_null();
  *(int32_t *)((char *)(intptr_t)o + 8) = v;
}
int32_t jc_parseposition_getErrorIndex(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + 12);
}
void jc_parseposition_setErrorIndex(int64_t o, int32_t v) {
  if (o == 0) jc_throw_null();
  *(int32_t *)((char *)(intptr_t)o + 12) = v;
}
int64_t jc_sdf_toPattern(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t *p = *(int64_t **)((char *)(intptr_t)o + 8);
  if (p == NULL) jc_throw_null();
  return p[0];
}
typedef struct cs_sdf {
  int64_t pattern;
  int64_t zone;
  int64_t locale;
  int32_t lenient;
  int32_t _pad;
} cs_sdf;
void jc_sdf_setLenient(int64_t o, int32_t v) {
  if (o == 0) jc_throw_null();
  cs_sdf *s = *(cs_sdf **)((char *)(intptr_t)o + 8);
  if (s) s->lenient = v ? 1 : 0;
}
int32_t jc_sdf_isLenient(int64_t o) {
  if (o == 0) jc_throw_null();
  cs_sdf *s = *(cs_sdf **)((char *)(intptr_t)o + 8);
  return s ? s->lenient : 1;
}

/* ------------------------------------------------------ java.util.logging */

static const char *cs_level_names[9] = {"OFF", "SEVERE", "WARNING", "INFO", "CONFIG", "FINE", "FINER", "FINEST", "ALL"};
static const int32_t cs_level_values[9] = {2147483647, 1000, 900, 800, 700, 500, 400, 300, -2147483648};

static int64_t cs_level_obj(int idx) {
  int64_t o = cs_new_obj("java/util/logging/Level");
  if (o == 0) return 0;
  *(int64_t *)((char *)(intptr_t)o + 8) = cs_str_cstr(cs_level_names[idx]);
  *(int32_t *)((char *)(intptr_t)o + 16) = cs_level_values[idx];
  return o;
}
int64_t jc_log_level_of(int32_t idx) {
  if (idx < 0 || idx > 8) idx = 3;
  return cs_level_obj(idx);
}
int64_t jc_log_level_getName(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}
int32_t jc_log_level_intValue(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + 16);
}
int64_t jc_log_level_parse(int64_t name) {
  if (name == 0) jc_throw_null();
  for (int i = 0; i < 9; i++) {
    if (jc_str_equals(name, cs_str_cstr(cs_level_names[i]))) return cs_level_obj(i);
  }
  cs_throw("java/lang/IllegalArgumentException", "bad level name");
  return 0;
}

typedef struct cs_logger_entry {
  int64_t name;
  int64_t obj;
  struct cs_logger_entry *next;
} cs_logger_entry;
static cs_logger_entry *cs_loggers;

static int64_t cs_logger_for(int64_t name) {
  if (name == 0) jc_throw_null();
  for (cs_logger_entry *e = cs_loggers; e; e = e->next) {
    if (jc_str_equals(e->name, name)) return e->obj;
  }
  int64_t o = cs_new_obj("java/util/logging/Logger");
  *(int64_t *)((char *)(intptr_t)o + 8) = name;
  *(int64_t *)((char *)(intptr_t)o + 16) = cs_level_obj(3);
  cs_logger_entry *e = (cs_logger_entry *)GC_MALLOC(sizeof(cs_logger_entry));
  e->name = name;
  e->obj = o;
  e->next = cs_loggers;
  cs_loggers = e;
  return o;
}
int64_t jc_logger_getLogger(int64_t name) { return cs_logger_for(name); }
int64_t jc_logger_getLogger2(int64_t name, int64_t bundle) { (void)bundle; return cs_logger_for(name); }
int64_t jc_logger_getName(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}
void jc_logger_log(int64_t o, int64_t level, int64_t msg) {
  (void)o; (void)level;
  char *m = cs_utf8(msg);
  fprintf(stderr, "%s\n", m ? m : "null");
}
void jc_logger_log_plain(int64_t o, int64_t msg) {
  (void)o; (void)msg;
  char *m = cs_utf8(msg);
  fprintf(stderr, "%s\n", m ? m : "null");
}
int32_t jc_logger_isLoggable(int64_t o, int64_t level) {
  if (o == 0 || level == 0) jc_throw_null();
  int64_t cur = *(int64_t *)((char *)(intptr_t)o + 16);
  if (cur == 0) return 0;
  int32_t lv = *(int32_t *)((char *)(intptr_t)level + 16);
  int32_t cv = *(int32_t *)((char *)(intptr_t)cur + 16);
  if (lv == 2147483647) return 0;
  return lv >= cv ? 1 : 0;
}
int64_t jc_logger_getLevel(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 16);
}
void jc_logger_setLevel(int64_t o, int64_t level) {
  if (o == 0 || level == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)o + 16) = level;
}
void jc_logger_addHandler(int64_t o, int64_t h) { (void)o; (void)h; }
void jc_logger_removeHandler(int64_t o, int64_t h) { (void)o; (void)h; }
void jc_handler_setLevel(int64_t o, int64_t l) { (void)o; (void)l; }
void jc_handler_setFormatter(int64_t o, int64_t f) { (void)o; (void)f; }
int64_t jc_logmanager_get(void) { return cs_new_obj("java/util/logging/LogManager"); }

/* ------------------------------------------------------------- java.time */

static const char *cs_chronofield_names[] = {
  "NANO_OF_SECOND", "NANO_OF_DAY", "MICRO_OF_SECOND", "MICRO_OF_DAY",
  "MILLI_OF_SECOND", "MILLI_OF_DAY", "SECOND_OF_MINUTE", "SECOND_OF_DAY",
  "MINUTE_OF_HOUR", "MINUTE_OF_DAY", "HOUR_OF_AMPM", "CLOCK_HOUR_OF_AMPM",
  "HOUR_OF_DAY", "CLOCK_HOUR_OF_DAY", "AMPM_OF_DAY", "DAY_OF_WEEK",
  "ALIGNED_DAY_OF_WEEK_IN_MONTH", "ALIGNED_DAY_OF_WEEK_IN_YEAR", "DAY_OF_MONTH",
  "DAY_OF_YEAR", "EPOCH_DAY", "ALIGNED_WEEK_OF_MONTH", "ALIGNED_WEEK_OF_YEAR",
  "MONTH_OF_YEAR", "PROLEPTIC_MONTH", "YEAR_OF_ERA", "YEAR", "ERA",
  "INSTANT_SECONDS", "OFFSET_SECONDS"
};
int64_t jc_chronofield_of(int32_t idx) {
  int n = (int)(sizeof(cs_chronofield_names) / sizeof(cs_chronofield_names[0]));
  if (idx < 0 || idx >= n) idx = 0;
  jc_class *k = jc_class_for_name("java/time/temporal/ChronoField");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  jc_enum_init(o, cs_str_cstr(cs_chronofield_names[idx]), idx);
  return o;
}
static const char *cs_chronounit_names[] = {
  "NANOS", "MICROS", "MILLIS", "SECONDS", "MINUTES", "HOURS", "HALF_DAYS",
  "DAYS", "WEEKS", "MONTHS", "YEARS", "DECADES", "CENTURIES", "MILLENNIA",
  "ERAS", "FOREVER"
};
int64_t jc_chronounit_of(int32_t idx) {
  int n = (int)(sizeof(cs_chronounit_names) / sizeof(cs_chronounit_names[0]));
  if (idx < 0 || idx >= n) idx = 0;
  jc_class *k = jc_class_for_name("java/time/temporal/ChronoUnit");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  jc_enum_init(o, cs_str_cstr(cs_chronounit_names[idx]), idx);
  return o;
}
int64_t jc_localdate_min(void) { return jc_localdate_of(-999999999, 1, 1); }
int64_t jc_localdate_max(void) { return jc_localdate_of(999999999, 12, 31); }
int64_t jc_localtime_min(void) { return jc_localtime_of_hm(0, 0); }
int64_t jc_localtime_max(void) { return jc_localtime_of_hmsn(23, 59, 59, 999999999); }
int64_t jc_instant_min(void) { return jc_instant_ofEpochSecond(-31557014167219200LL); }
int64_t jc_instant_max(void) { return jc_instant_ofEpochSecond(31556889864403199LL); }
int64_t jc_zoneoffset_ofHours(int32_t h) { return jc_zoneoffset_of_hours(h); }
int64_t jc_zoneoffset_ofTotalSeconds(int32_t s) {
  // construct via fixed offset zone string like +HH:MM
  char buf[32];
  int sign = s < 0 ? -1 : 1;
  int a = s < 0 ? -s : s;
  if (a % 60 == 0) snprintf(buf, sizeof buf, "%c%02d:%02d", sign < 0 ? '-' : '+', a / 3600, (a % 3600) / 60);
  else snprintf(buf, sizeof buf, "%c%02d:%02d:%02d", sign < 0 ? '-' : '+', a / 3600, (a % 3600) / 60, a % 60);
  return jc_zoneoffset_of(cs_str_cstr(buf));
}
int64_t jc_zone_short_ids(void) {
  int64_t m = cs_new_obj("java/util/HashMap");
  if (m == 0) return 0;
  jc_map_init(m);
  static const char *kv[][2] = {
    {"EST", "-05:00"}, {"HST", "-10:00"}, {"MST", "-07:00"}, {"ACT", "Australia/Darwin"},
    {"AET", "Australia/Sydney"}, {"AGT", "America/Argentina/Buenos_Aires"},
    {"ART", "Africa/Cairo"}, {"AST", "America/Anchorage"}, {"BET", "America/Sao_Paulo"},
    {"BST", "Asia/Dhaka"}, {"CAT", "Africa/Harare"}, {"CNT", "America/St_Johns"},
    {"CST", "America/Chicago"}, {"CTT", "Asia/Shanghai"}, {"EAT", "Africa/Addis_Ababa"},
    {"ECT", "Europe/Paris"}, {"IET", "America/Indiana/Indianapolis"}, {"IST", "Asia/Kolkata"},
    {"JST", "Asia/Tokyo"}, {"MIT", "Pacific/Apia"}, {"NET", "Asia/Yerevan"},
    {"NST", "Pacific/Auckland"}, {"PLT", "Asia/Karachi"}, {"PNT", "America/Phoenix"},
    {"PRT", "America/Puerto_Rico"}, {"PST", "America/Los_Angeles"}, {"SST", "Pacific/Guadalcanal"},
    {"VST", "Asia/Ho_Chi_Minh"}, {"CET", "CET"}, {"EET", "EET"}, {"MET", "MET"},
    {"WET", "WET"}, {"UTC", "UTC"}, {"GMT", "GMT"}
  };
  for (size_t i = 0; i < sizeof(kv) / sizeof(kv[0]); i++) {
    jc_map_put(m, cs_str_cstr(kv[i][0]), cs_str_cstr(kv[i][1]));
  }
  return m;
}

/* -------------------------------------------------- StringJoiner / UUID etc */

typedef struct cs_joiner {
  int64_t delim, prefix, suffix, empty;
  int64_t sb;
  int32_t has_value;
  int32_t _pad;
} cs_joiner;
static cs_joiner *cs_joiner_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(cs_joiner **)((char *)(intptr_t)o + 8);
}
void jc_stringjoiner_init(int64_t o, int64_t delim, int64_t prefix, int64_t suffix) {
  if (o == 0 || delim == 0 || prefix == 0 || suffix == 0) jc_throw_null();
  cs_joiner *j = (cs_joiner *)GC_MALLOC(sizeof(cs_joiner));
  j->delim = delim;
  j->prefix = prefix;
  j->suffix = suffix;
  j->empty = 0;
  j->has_value = 0;
  j->sb = jc_sb_new();
  *(cs_joiner **)((char *)(intptr_t)o + 8) = j;
}
void jc_stringjoiner_init1(int64_t o, int64_t delim) {
  if (o == 0 || delim == 0) jc_throw_null();
  jc_stringjoiner_init(o, delim, cs_str_cstr(""), cs_str_cstr(""));
}
void jc_stringjoiner_add(int64_t o, int64_t s) {
  cs_joiner *j = cs_joiner_of(o);
  if (j->has_value) jc_sb_append_str(j->sb, j->delim);
  jc_sb_append_str(j->sb, s == 0 ? cs_str_cstr("null") : s);
  j->has_value = 1;
}
int64_t jc_stringjoiner_toString(int64_t o) {
  cs_joiner *j = cs_joiner_of(o);
  if (!j->has_value && j->empty != 0) return j->empty;
  int64_t out = jc_sb_new();
  jc_sb_append_str(out, j->prefix);
  jc_sb_append_str(out, jc_sb_to_string(j->sb));
  jc_sb_append_str(out, j->suffix);
  return jc_sb_to_string(out);
}
int32_t jc_stringjoiner_length(int64_t o) {
  cs_joiner *j = cs_joiner_of(o);
  if (!j->has_value && j->empty != 0) return jc_str_length(j->empty);
  return jc_str_length(j->prefix) + jc_sb_length(j->sb) + jc_str_length(j->suffix);
}
void jc_stringjoiner_setEmptyValue(int64_t o, int64_t v) {
  if (v == 0) jc_throw_null();
  cs_joiner_of(o)->empty = v;
}
void jc_stringjoiner_merge(int64_t o, int64_t other) {
  cs_joiner_of(o);
  cs_joiner *k = cs_joiner_of(other);
  if (k->has_value) jc_stringjoiner_add(o, jc_sb_to_string(k->sb));
}

typedef struct cs_uuid {
  int64_t msb, lsb;
} cs_uuid;
int64_t jc_uuid_randomUUID(void) {
  int64_t o = cs_new_obj("java/util/UUID");
  static uint64_t state = 0x9e3779b97f4a7c15ULL;
  if (state == 0x9e3779b97f4a7c15ULL) state ^= (uint64_t)time(NULL) ^ (uint64_t)(uintptr_t)&state;
  state ^= state << 13; state ^= state >> 7; state ^= state << 17;
  uint64_t a = state;
  state ^= state << 13; state ^= state >> 7; state ^= state << 17;
  uint64_t b = state;
  a = (a & ~0xF000ULL) | 0x4000ULL;
  b = (b & ~(0xC000000000000000ULL)) | 0x8000000000000000ULL;
  *(int64_t *)((char *)(intptr_t)o + 8) = (int64_t)a;
  *(int64_t *)((char *)(intptr_t)o + 16) = (int64_t)b;
  return o;
}
int64_t jc_uuid_fromString(int64_t s) {
  char *t = cs_utf8(s);
  if (strlen(t) != 36 || t[8] != '-' || t[13] != '-' || t[18] != '-' || t[23] != '-') {
    cs_throw("java/lang/IllegalArgumentException", "Invalid UUID string");
    return 0;
  }
  uint64_t v[2] = {0, 0};
  int out = 0;
  for (int i = 0; i < 36 && out < 32; i++) {
    if (t[i] == '-') continue;
    int d = jc_char_digit((unsigned char)t[i], 16);
    if (d < 0) { cs_throw("java/lang/IllegalArgumentException", "Invalid UUID string"); return 0; }
    v[out / 16] = (v[out / 16] << 4) | (uint64_t)d;
    out++;
  }
  int64_t o = cs_new_obj("java/util/UUID");
  *(int64_t *)((char *)(intptr_t)o + 8) = (int64_t)v[0];
  *(int64_t *)((char *)(intptr_t)o + 16) = (int64_t)v[1];
  return o;
}
int64_t jc_uuid_toString(int64_t o) {
  if (o == 0) jc_throw_null();
  uint64_t a = (uint64_t)*(int64_t *)((char *)(intptr_t)o + 8);
  uint64_t b = (uint64_t)*(int64_t *)((char *)(intptr_t)o + 16);
  char buf[40];
  snprintf(buf, sizeof buf, "%08llx-%04llx-%04llx-%04llx-%012llx",
           (unsigned long long)(a >> 32), (unsigned long long)((a >> 16) & 0xffff),
           (unsigned long long)(a & 0xffff), (unsigned long long)(b >> 48),
           (unsigned long long)(b & 0xffffffffffffULL));
  return cs_str_cstr(buf);
}
int64_t jc_uuid_msb(int64_t o) { if (o == 0) jc_throw_null(); return *(int64_t *)((char *)(intptr_t)o + 8); }
int64_t jc_uuid_lsb(int64_t o) { if (o == 0) jc_throw_null(); return *(int64_t *)((char *)(intptr_t)o + 16); }
int32_t jc_uuid_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  return jc_uuid_msb(a) == jc_uuid_msb(b) && jc_uuid_lsb(a) == jc_uuid_lsb(b);
}
int32_t jc_uuid_hashCode(int64_t o) {
  int64_t a = jc_uuid_msb(o), b = jc_uuid_lsb(o);
  return (int32_t)((a ^ (a >> 32)) ^ (b ^ (b >> 32)));
}

typedef struct cs_tok {
  int64_t str, delim;
  int32_t pos, return_delims;
} cs_tok;
void jc_stringtokenizer_init(int64_t o, int64_t str, int64_t delim, int32_t ret) {
  if (str == 0) jc_throw_null();
  cs_tok *t = (cs_tok *)GC_MALLOC(sizeof(cs_tok));
  t->str = str;
  t->delim = delim ? delim : cs_str_cstr(" \t\n\r\f");
  t->pos = 0;
  t->return_delims = ret;
  *(cs_tok **)((char *)(intptr_t)o + 8) = t;
}
static cs_tok *cs_tok_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(cs_tok **)((char *)(intptr_t)o + 8);
}
static int cs_is_delim(jc_string *d, uint16_t c) {
  for (int32_t i = 0; i < d->length; i++) if (d->chars[i] == c) return 1;
  return 0;
}
static int32_t cs_tok_has(cs_tok *t) {
  jc_string *s = (jc_string *)(intptr_t)t->str, *d = (jc_string *)(intptr_t)t->delim;
  int32_t p = t->pos;
  while (p < s->length && cs_is_delim(d, s->chars[p])) p++;
  return p < s->length;
}
int32_t jc_stringtokenizer_hasMore(int64_t o) { return cs_tok_has(cs_tok_of(o)); }
int64_t jc_stringtokenizer_next(int64_t o) {
  cs_tok *t = cs_tok_of(o);
  jc_string *s = (jc_string *)(intptr_t)t->str, *d = (jc_string *)(intptr_t)t->delim;
  int32_t p = t->pos;
  while (p < s->length && cs_is_delim(d, s->chars[p])) p++;
  if (p >= s->length) {
    cs_throw("java/util/NoSuchElementException", "no more tokens");
    return 0;
  }
  int32_t start = p;
  if (t->return_delims && cs_is_delim(d, s->chars[p])) {
    p++;
  } else {
    while (p < s->length && !cs_is_delim(d, s->chars[p])) p++;
  }
  t->pos = p;
  return jc_str_substring(t->str, start, p);
}
int32_t jc_stringtokenizer_count(int64_t o) {
  cs_tok *t = cs_tok_of(o);
  cs_tok copy = *t;
  int32_t n = 0;
  while (cs_tok_has(&copy)) {
    jc_string *s = (jc_string *)(intptr_t)copy.str, *d = (jc_string *)(intptr_t)copy.delim;
    int32_t p = copy.pos;
    while (p < s->length && cs_is_delim(d, s->chars[p])) p++;
    if (p >= s->length) break;
    if (copy.return_delims && cs_is_delim(d, s->chars[p])) p++;
    else while (p < s->length && !cs_is_delim(d, s->chars[p])) p++;
    copy.pos = p;
    n++;
  }
  return n;
}

/* -------------------------------------------------------------- java.sql */

void jc_sqlexception_init_state(int64_t o, int64_t msg, int64_t state) {
  jc_throwable_init(o, msg);
  *(int64_t *)((char *)(intptr_t)o + 40) = state;
}
int64_t jc_sqlexception_get_state(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 40);
}

/* ------------------------------------------------------------ extra compat */

int64_t jc_class_asSubclass(int64_t cls, int64_t other) {
  if (cls == 0 || other == 0) jc_throw_null();
  if (!jc_class_isAssignableFrom((jc_class *)(intptr_t)other, (jc_class *)(intptr_t)cls)) {
    cs_throw("java/lang/ClassCastException", "class hierarchy mismatch");
  }
  return cls;
}
typedef struct cs_empty_enum { int64_t klass; int32_t done; } cs_empty_enum;
static int32_t cs_empty_enum_has(int64_t o) { (void)o; return 0; }
static int64_t cs_empty_enum_next(int64_t o) {
  (void)o;
  cs_throw("java/util/NoSuchElementException", "no elements");
  return 0;
}
int64_t jc_classloader_empty_enum(int64_t loader, int64_t name) {
  (void)loader; (void)name;
  int64_t o = cs_new_obj("java/util/Enumeration");
  return o;
}
int64_t jc_dateformat_getDateInstance(int32_t style) {
  (void)style;
  int64_t o = cs_new_obj("java/text/SimpleDateFormat");
  jc_sdf_init(o, cs_str_cstr("yyyy-MM-dd"));
  return o;
}
int64_t jc_dateformat_getDateInstance_locale(int32_t style, int64_t loc) {
  (void)loc;
  int64_t o = cs_new_obj("java/text/SimpleDateFormat");
  jc_sdf_init(o, cs_str_cstr("yyyy-MM-dd"));
  return o;
}
int64_t jc_dateformat_getDateTimeInstance(int32_t d, int32_t t) {
  (void)d; (void)t;
  int64_t o = cs_new_obj("java/text/SimpleDateFormat");
  jc_sdf_init(o, cs_str_cstr("yyyy-MM-dd HH:mm:ss"));
  return o;
}
int64_t jc_dateformat_getDateTimeInstance_locale(int32_t d, int32_t t, int64_t loc) {
  (void)d; (void)t; (void)loc;
  int64_t o = cs_new_obj("java/text/SimpleDateFormat");
  jc_sdf_init(o, cs_str_cstr("yyyy-MM-dd HH:mm:ss"));
  return o;
}
int64_t jc_dateformat_getTimeInstance(int32_t style) {
  (void)style;
  int64_t o = cs_new_obj("java/text/SimpleDateFormat");
  jc_sdf_init(o, cs_str_cstr("HH:mm:ss"));
  return o;
}
int64_t jc_dateformat_getTimeInstance_locale(int32_t style, int64_t loc) {
  (void)style; (void)loc;
  int64_t o = cs_new_obj("java/text/SimpleDateFormat");
  jc_sdf_init(o, cs_str_cstr("HH:mm:ss"));
  return o;
}
int64_t jc_string_case_insensitive_order(void) {
  return cs_new_obj("jc/CaseInsensitiveComparator");
}
int64_t jc_classloader_empty_enum_static(int64_t name) {
  (void)name;
  return cs_new_obj("java/util/Enumeration");
}
void jc_reflect_setAccessible_array(int64_t arr, int32_t flag) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t *p = (int64_t *)a->data;
  for (int32_t i = 0; i < a->length; i++) {
    if (p[i] != 0) jc_reflect_trySetAccessible(p[i]);
  }
  (void)flag;
}

/* ------------------------------------------- more concurrent / SQL helpers */

typedef struct cs_atomicarr {
  jc_class *klass;
  int64_t *data;
  int32_t len;
  int32_t _pad;
} cs_atomicarr;
static cs_atomicarr *cs_aat(int64_t o) {
  if (o == 0) jc_throw_null();
  return (cs_atomicarr *)(intptr_t)o;
}
static void cs_aat_bounds(cs_atomicarr *a, int32_t i) {
  if (i < 0 || i >= a->len) cs_throw("java/lang/IndexOutOfBoundsException", "array index out of bounds");
}
void jc_atomicarray_init(int64_t o, int32_t len) {
  if (len < 0) { cs_throw("java/lang/NegativeArraySizeException", "negative length"); return; }
  cs_atomicarr *a = cs_aat(o);
  a->len = len;
  a->data = len ? (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)len) : NULL;
}
void jc_atomicarray_init_intarr(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *src = (jc_array *)(intptr_t)arr;
  jc_atomicarray_init(o, src->length);
  cs_atomicarr *a = cs_aat(o);
  for (int32_t i = 0; i < a->len; i++) a->data[i] = ((int32_t *)src->data)[i];
}
void jc_atomicarray_init_longarr(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *src = (jc_array *)(intptr_t)arr;
  jc_atomicarray_init(o, src->length);
  cs_atomicarr *a = cs_aat(o);
  for (int32_t i = 0; i < a->len; i++) a->data[i] = ((int64_t *)src->data)[i];
}
void jc_atomicarray_init_objarr(int64_t o, int64_t arr) {
  jc_atomicarray_init_longarr(o, arr);
}
int32_t jc_atomicarray_length(int64_t o) { return cs_aat(o)->len; }
int64_t jc_atomicarray_get(int64_t o, int32_t i) {
  cs_atomicarr *a = cs_aat(o);
  cs_aat_bounds(a, i);
  return a->data[i];
}
void jc_atomicarray_set(int64_t o, int32_t i, int64_t v) {
  cs_atomicarr *a = cs_aat(o);
  cs_aat_bounds(a, i);
  a->data[i] = v;
}
int64_t jc_atomicarray_getAndSet(int64_t o, int32_t i, int64_t v) {
  cs_atomicarr *a = cs_aat(o);
  cs_aat_bounds(a, i);
  int64_t old = a->data[i];
  a->data[i] = v;
  return old;
}
int32_t jc_atomicarray_compareAndSet(int64_t o, int32_t i, int64_t expect, int64_t update) {
  cs_atomicarr *a = cs_aat(o);
  cs_aat_bounds(a, i);
  if (a->data[i] != expect) return 0;
  a->data[i] = update;
  return 1;
}
int64_t jc_atomicarray_addAndGet(int64_t o, int32_t i, int64_t delta) {
  cs_atomicarr *a = cs_aat(o);
  cs_aat_bounds(a, i);
  a->data[i] += delta;
  return a->data[i];
}
int64_t jc_atomicarray_getAndAdd(int64_t o, int32_t i, int64_t delta) {
  cs_atomicarr *a = cs_aat(o);
  cs_aat_bounds(a, i);
  int64_t old = a->data[i];
  a->data[i] += delta;
  return old;
}

void jc_longadder_init(int64_t o) { if (o) *(int64_t *)((char *)(intptr_t)o + 8) = 0; }
void jc_longadder_add(int64_t o, int64_t v) { if (o) *(int64_t *)((char *)(intptr_t)o + 8) += v; }
int64_t jc_longadder_sum(int64_t o) { return o ? *(int64_t *)((char *)(intptr_t)o + 8) : 0; }
void jc_longadder_reset(int64_t o) { if (o) *(int64_t *)((char *)(intptr_t)o + 8) = 0; }
int64_t jc_longadder_sumThenReset(int64_t o) {
  int64_t v = jc_longadder_sum(o);
  jc_longadder_reset(o);
  return v;
}

static uint64_t cs_rand_state = 0x123456789abcdefULL;
static uint64_t cs_next_rand(void) {
  cs_rand_state ^= cs_rand_state << 13;
  cs_rand_state ^= cs_rand_state >> 7;
  cs_rand_state ^= cs_rand_state << 17;
  return cs_rand_state;
}
int64_t jc_tlr_current(void) { return cs_new_obj("java/util/concurrent/ThreadLocalRandom"); }
int32_t jc_tlr_nextInt(int64_t o) { (void)o; return (int32_t)cs_next_rand(); }
int32_t jc_tlr_nextIntBound(int64_t o, int32_t bound) {
  (void)o;
  if (bound <= 0) { cs_throw("java/lang/IllegalArgumentException", "bound must be positive"); return 0; }
  return (int32_t)(cs_next_rand() % (uint64_t)bound);
}
int64_t jc_tlr_nextLong(int64_t o) { (void)o; return (int64_t)cs_next_rand(); }
int64_t jc_tlr_nextDouble(int64_t o) {
  (void)o;
  double d = (double)(cs_next_rand() >> 11) * (1.0 / 9007199254740992.0);
  int64_t bits;
  memcpy(&bits, &d, 8);
  return bits;
}
int32_t jc_tlr_nextBoolean(int64_t o) { (void)o; return (int32_t)(cs_next_rand() & 1); }

void jc_chm_init_if(int64_t o, int32_t cap, int64_t lf) {
  (void)lf;
  jc_map_init_cap(o, cap > 0 ? cap : 16);
}
void jc_chm_init_ifi(int64_t o, int32_t cap, int64_t lf, int32_t concurrency) {
  (void)lf; (void)concurrency;
  jc_map_init_cap(o, cap > 0 ? cap : 16);
}

void jc_driverprop_init(int64_t o, int64_t name, int64_t value) {
  if (o == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)o + 8) = name;
  *(int64_t *)((char *)(intptr_t)o + 16) = value;
  *(int64_t *)((char *)(intptr_t)o + 24) = 0;
  *(int64_t *)((char *)(intptr_t)o + 32) = 0;
  *(int32_t *)((char *)(intptr_t)o + 40) = 0;
}
