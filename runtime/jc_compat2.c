/* Second compatibility wave driven by the re-run popular-JAR matrix. */
#include "jc.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
extern char **_environ;
#define c2_environ _environ
#else
extern char **environ;
#define c2_environ environ
#endif

int32_t jc_bigint_compareTo(int64_t a, int64_t b);
void jc_bigdec_init(int64_t o, int64_t s);
void jc_bigdec_set_long(int64_t o, int64_t v);

/* ------------------------------------------------------------ helpers */

static jc_array *c2_arr(int64_t a) {
  if (a == 0) jc_throw_null();
  return (jc_array *)(intptr_t)a;
}

static jc_string *c2_str(int64_t s) {
  if (s == 0) jc_throw_null();
  return (jc_string *)(intptr_t)s;
}

static int32_t c2_kind(jc_array *a) {
  if (a == NULL || a->klass == NULL || a->klass->name == NULL) return JC_EL_REF;
  const char *n = a->klass->name;
  if (n[0] != '[') return JC_EL_REF;
  switch (n[1]) {
    case 'B': return JC_EL_BYTE;
    case 'C': return JC_EL_CHAR;
    case 'S': return JC_EL_SHORT;
    case 'I': return JC_EL_INT;
    case 'J': return JC_EL_LONG;
    case 'Z': return JC_EL_BOOLEAN;
    case 'F': return JC_EL_FLOAT;
    case 'D': return JC_EL_DOUBLE;
    default: return JC_EL_REF;
  }
}

static int64_t c2_get(jc_array *a, int32_t i) {
  int32_t k = c2_kind(a);
  char *p = a->data + (size_t)i * (size_t)a->elem_size;
  switch (k) {
    case JC_EL_BOOLEAN: return *(uint8_t *)p != 0;
    case JC_EL_BYTE: return *(int8_t *)p;
    case JC_EL_CHAR: return *(uint16_t *)p;
    case JC_EL_SHORT: return *(int16_t *)p;
    case JC_EL_INT: return *(int32_t *)p;
    case JC_EL_LONG: return *(int64_t *)p;
    case JC_EL_REF: return *(int64_t *)p;
    case JC_EL_FLOAT: return (int64_t)(uint32_t)(*(uint32_t *)p);
    case JC_EL_DOUBLE: return *(int64_t *)p;
  }
  return 0;
}

static void c2_set(jc_array *a, int32_t i, int64_t v) {
  int32_t k = c2_kind(a);
  char *p = a->data + (size_t)i * (size_t)a->elem_size;
  switch (k) {
    case JC_EL_BOOLEAN: *(uint8_t *)p = (uint8_t)(v != 0); break;
    case JC_EL_BYTE: *(int8_t *)p = (int8_t)v; break;
    case JC_EL_CHAR: *(uint16_t *)p = (uint16_t)v; break;
    case JC_EL_SHORT: *(int16_t *)p = (int16_t)v; break;
    case JC_EL_INT: *(int32_t *)p = (int32_t)v; break;
    case JC_EL_LONG: *(int64_t *)p = v; break;
    case JC_EL_REF: *(int64_t *)p = v; break;
    case JC_EL_FLOAT: *(uint32_t *)p = (uint32_t)v; break;
    case JC_EL_DOUBLE: *(int64_t *)p = v; break;
  }
}

static void c2_iob(int32_t from, int32_t to, int32_t len) {
  char buf[128];
  snprintf(buf, sizeof buf, "range [%d, %d) out of bounds for length %d", from, to, len);
  jc_throw_class(jc_class_for_name("java/lang/IndexOutOfBoundsException"), buf);
}

static int32_t c2_cmp(int64_t a, int64_t b, int32_t kind, int32_t uns) {
  switch (kind) {
    case JC_EL_BYTE: {
      if (uns) { uint8_t x = (uint8_t)a, y = (uint8_t)b; return (int32_t)x - (int32_t)y; }
      int8_t x = (int8_t)a, y = (int8_t)b;
      return (int32_t)x - (int32_t)y;
    }
    case JC_EL_CHAR: {
      uint16_t x = (uint16_t)a, y = (uint16_t)b;
      return (int32_t)x - (int32_t)y;
    }
    case JC_EL_SHORT: {
      if (uns) { uint16_t x = (uint16_t)a, y = (uint16_t)b; return (int32_t)x - (int32_t)y; }
      int16_t x = (int16_t)a, y = (int16_t)b;
      return (int32_t)x - (int32_t)y;
    }
    case JC_EL_INT: {
      if (uns) { uint32_t x = (uint32_t)a, y = (uint32_t)b; return x < y ? -1 : (x > y ? 1 : 0); }
      int32_t x = (int32_t)a, y = (int32_t)b;
      return x < y ? -1 : (x > y ? 1 : 0);
    }
    case JC_EL_LONG: {
      if (uns) { uint64_t x = (uint64_t)a, y = (uint64_t)b; return x < y ? -1 : (x > y ? 1 : 0); }
      return a < b ? -1 : (a > b ? 1 : 0);
    }
    case JC_EL_FLOAT: return jc_float_compare(a, b);
    case JC_EL_DOUBLE: return jc_double_compare(a, b);
    case JC_EL_BOOLEAN: return a == b ? 0 : (a ? 1 : -1);
    default: return jc_natural_compare(a, b);
  }
}

int32_t jc_arrays_equals_range(int64_t ar1, int32_t f1, int32_t t1,
                               int64_t ar2, int32_t f2, int32_t t2, int32_t kind) {
  jc_array *a = c2_arr(ar1), *b = c2_arr(ar2);
  if (f1 < 0 || t1 > a->length || f1 > t1) c2_iob(f1, t1, a->length);
  if (f2 < 0 || t2 > b->length || f2 > t2) c2_iob(f2, t2, b->length);
  int32_t n = t1 - f1;
  if (n != t2 - f2) return 0;
  for (int32_t i = 0; i < n; i++) {
    int64_t x = c2_get(a, f1 + i), y = c2_get(b, f2 + i);
    if (kind == JC_EL_REF) {
      if (!jc_obj_equals(x, y)) return 0;
    } else if (c2_cmp(x, y, kind, 0) != 0) {
      return 0;
    }
  }
  return 1;
}

int32_t jc_arrays_compare_range(int64_t ar1, int32_t f1, int32_t t1,
                                int64_t ar2, int32_t f2, int32_t t2, int32_t kind, int32_t uns) {
  jc_array *a = c2_arr(ar1), *b = c2_arr(ar2);
  if (f1 < 0 || t1 > a->length || f1 > t1) c2_iob(f1, t1, a->length);
  if (f2 < 0 || t2 > b->length || f2 > t2) c2_iob(f2, t2, b->length);
  int32_t n1 = t1 - f1, n2 = t2 - f2, n = n1 < n2 ? n1 : n2;
  for (int32_t i = 0; i < n; i++) {
    int64_t x = c2_get(a, f1 + i), y = c2_get(b, f2 + i);
    int32_t c = c2_cmp(x, y, kind, uns);
    if (c != 0) return c;
  }
  return n1 < n2 ? -1 : (n1 > n2 ? 1 : 0);
}

int32_t jc_arrays_mismatch_range(int64_t ar1, int32_t f1, int32_t t1,
                                 int64_t ar2, int32_t f2, int32_t t2, int32_t kind) {
  jc_array *a = c2_arr(ar1), *b = c2_arr(ar2);
  if (f1 < 0 || t1 > a->length || f1 > t1) c2_iob(f1, t1, a->length);
  if (f2 < 0 || t2 > b->length || f2 > t2) c2_iob(f2, t2, b->length);
  int32_t n1 = t1 - f1, n2 = t2 - f2, n = n1 < n2 ? n1 : n2;
  for (int32_t i = 0; i < n; i++) {
    int64_t x = c2_get(a, f1 + i), y = c2_get(b, f2 + i);
    int32_t same;
    if (kind == JC_EL_REF) same = jc_obj_equals(x, y);
    else same = c2_cmp(x, y, kind, 0) == 0;
    if (!same) return i;
  }
  return n1 == n2 ? -1 : n;
}

int64_t jc_arrays_copy_of_range_class(int64_t arr, int32_t from, int32_t to, int64_t cls) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (from < 0 || from > to || from > a->length) jc_throw_aioobe();
  jc_class *k = a->klass;
  if (cls != 0) {
    jc_class *nk = (jc_class *)(intptr_t)cls;
    if (nk->kind == JC_KIND_ARRAY) k = nk;
  }
  jc_array *out = (jc_array *)jc_newarray(k, to - from, a->elem_size);
  int32_t n = (to < a->length ? to : a->length) - from;
  if (n > 0) memcpy(out->data, (char *)a->data + (size_t)from * (size_t)a->elem_size,
                    (size_t)n * (size_t)a->elem_size);
  return (int64_t)(intptr_t)out;
}

/* --------------------------------------------------------- strings/errors */

void jc_sioobe_init(int64_t o, int32_t idx) {
  char buf[80];
  snprintf(buf, sizeof buf, "String index out of range: %d", idx);
  jc_throwable_init(o, jc_string_from_utf8(buf, (int32_t)strlen(buf)));
}

int64_t jc_string_intern(int64_t s) { return s; }

void jc_str_init_bytes_hibyte(int64_t o, int64_t arr, int32_t hibyte, int32_t off, int32_t count) {
  if (o == 0 || arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || count < 0 || off + count > a->length) jc_throw_aioobe();
  jc_string *dst = (jc_string *)(intptr_t)o;
  uint16_t *chars = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(count + 1));
  uint8_t *src = (uint8_t *)a->data;
  for (int32_t i = 0; i < count; i++) chars[i] = (uint16_t)(((hibyte & 0xff) << 8) | src[off + i]);
  chars[count] = 0;
  dst->length = count;
  dst->hash = 0;
  dst->chars = chars;
}

void jc_throwable_setStackTrace(int64_t o, int64_t arr) { (void)o; (void)arr; }
int64_t jc_throwable_getLocalizedMessage(int64_t o) { return jc_throwable_getMessage(o); }

int64_t jc_thread_getStackTrace(void) {
  return (int64_t)(intptr_t)jc_newarray(jc_class_for_name("[Ljava/lang/StackTraceElement;"), 0, 8);
}

int64_t jc_thread_getAllStackTraces(void) {
  jc_class *k = jc_class_for_name("java/util/HashMap");
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_map_init((int64_t)(intptr_t)o);
  return (int64_t)(intptr_t)o;
}

int64_t jc_reflect_toGenericString(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_class *k = jc_class_of(o);
  const char *n = k && k->name ? k->name : "";
  if (strcmp(n, "java/lang/Class") == 0 || strcmp(n, "java/lang/reflect/Method") == 0 ||
      strcmp(n, "java/lang/reflect/Constructor") == 0 || strcmp(n, "java/lang/reflect/Field") == 0 ||
      strcmp(n, "java/lang/reflect/Executable") == 0) {
    if (strcmp(n, "java/lang/Class") == 0) {
      int64_t cname = jc_class_getName((jc_class *)(intptr_t)o);
      return cname ? cname : jc_string_from_utf8("", 0);
    }
    int64_t name = jc_reflect_member_name(o);
    if (name) return name;
  }
  return jc_obj_toString(o);
}

/* ---------------------------------------------------------- boxed helpers */

int32_t jc_byte_compare(int32_t a, int32_t b) {
  int8_t x = (int8_t)a, y = (int8_t)b;
  return (int32_t)x - (int32_t)y;
}
int32_t jc_short_compare(int32_t a, int32_t b) {
  int16_t x = (int16_t)a, y = (int16_t)b;
  return (int32_t)x - (int32_t)y;
}
int32_t jc_boolean_compare(int32_t a, int32_t b) {
  int x = a != 0, y = b != 0;
  return x == y ? 0 : (x ? 1 : -1);
}
int32_t jc_character_compare(int32_t a, int32_t b) {
  uint16_t x = (uint16_t)a, y = (uint16_t)b;
  return (int32_t)x - (int32_t)y;
}

int32_t jc_boxed_compareTo_int(int64_t a, int64_t b) {
  int64_t x = jc_unbox(a), y = jc_unbox(b);
  return x < y ? -1 : (x > y ? 1 : 0);
}
int32_t jc_floatbox_compareTo(int64_t a, int64_t b) {
  return jc_float_compare(jc_unbox(a), jc_unbox(b));
}
int32_t jc_doublebox_compareTo(int64_t a, int64_t b) {
  return jc_double_compare(jc_unbox(a), jc_unbox(b));
}

int32_t jc_byte_toUnsignedInt(int32_t b) { return (int32_t)(uint8_t)b; }
int64_t jc_byte_toUnsignedLong(int32_t b) { return (int64_t)(uint64_t)(uint8_t)b; }
int32_t jc_short_toUnsignedInt(int32_t s) { return (int32_t)(uint16_t)s; }
int64_t jc_short_toUnsignedLong(int32_t s) { return (int64_t)(uint64_t)(uint16_t)s; }
int32_t jc_short_reverseBytes(int32_t s) {
  uint16_t u = (uint16_t)s;
  return (int32_t)(uint16_t)((u >> 8) | (u << 8));
}

int32_t jc_byte_hashCode(int32_t v) { return (int32_t)(int8_t)v; }
int32_t jc_short_hashCode(int32_t v) { return (int32_t)(uint16_t)v; }
int32_t jc_character_hashCode(int32_t v) { return (int32_t)(uint16_t)v; }
int32_t jc_integer_hashCode(int32_t v) { return v; }
int32_t jc_boolean_hashCode(int32_t v) { return v ? 1231 : 1237; }
int32_t jc_float_hashCode(int64_t bits) {
  uint32_t u = (uint32_t)jc_float_bits(bits);
  float f;
  memcpy(&f, &u, 4);
  if (isnan(f)) u = 0x7fc00000u;
  return (int32_t)u;
}
int32_t jc_double_hashCode(int64_t bits) {
  uint64_t u = (uint64_t)jc_double_bits(bits);
  double d;
  memcpy(&d, &u, 8);
  if (isnan(d)) u = 0x7ff8000000000000ULL;
  return (int32_t)(u ^ (u >> 32));
}

int32_t jc_boolean_getBoolean(int64_t name) {
  if (name == 0) jc_throw_null();
  int64_t v = jc_system_getProperty(name);
  return v == 0 ? 0 : jc_boolean_parse(v);
}

static int64_t c2_parse_decode(int64_t s, int32_t bits) {
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  int32_t pos = 0, neg = 0, radix = 10;
  if (str->length == 0) goto bad;
  if (str->chars[0] == '-') { neg = 1; pos++; }
  else if (str->chars[0] == '+') { pos++; }
  if (pos >= str->length) goto bad;
  if (str->chars[pos] == '#') { radix = 16; pos++; }
  else if (pos + 1 < str->length && str->chars[pos] == '0') {
    uint16_t c = str->chars[pos + 1];
    if (c == 'x' || c == 'X') { radix = 16; pos += 2; }
    else if (str->length - pos > 1) { radix = 8; pos++; }
  }
  if (pos >= str->length) goto bad;
  uint64_t v = 0;
  for (; pos < str->length; pos++) {
    uint16_t c = str->chars[pos];
    int d = -1;
    if (c >= '0' && c <= '9') d = c - '0';
    else if (c >= 'a' && c <= 'z') d = c - 'a' + 10;
    else if (c >= 'A' && c <= 'Z') d = c - 'A' + 10;
    if (d < 0 || d >= radix) goto bad;
    v = v * (uint64_t)radix + (uint64_t)d;
    if (v > (1ULL << 32)) goto bad;
  }
  int64_t r = neg ? -(int64_t)v : (int64_t)v;
  if (bits == 8 && (r < -128 || r > 127)) goto bad;
  if (bits == 16 && (r < -32768 || r > 32767)) goto bad;
  return r;
bad:
  jc_throw_class(jc_class_for_name("java/lang/NumberFormatException"), "invalid number");
  return 0;
}

int64_t jc_byte_decode(int64_t s) {
  int64_t v = c2_parse_decode(s, 8);
  return jc_box(jc_class_for_name("java/lang/Byte"), v);
}
int64_t jc_short_decode(int64_t s) {
  int64_t v = c2_parse_decode(s, 16);
  return jc_box(jc_class_for_name("java/lang/Short"), v);
}

int32_t jc_int_parse_seq_range(int64_t seq, int32_t begin, int32_t end, int32_t radix) {
  if (seq == 0) jc_throw_null();
  jc_class *k = jc_class_of(seq);
  int64_t s = seq;
  if (k == NULL || k->name == NULL || strcmp(k->name, "java/lang/String") != 0)
    s = jc_obj_toString(seq);
  jc_string *str = c2_str(s);
  if (begin < 0 || end > str->length || begin > end) {
    jc_throw_class(jc_class_for_name("java/lang/IndexOutOfBoundsException"), "range");
    return 0;
  }
  int64_t sub = jc_str_substring(s, begin, end);
  return jc_string_to_int_radix(sub, radix);
}

void jc_assertionerror_init_i(int64_t o, int32_t v) {
  jc_throwable_init(o, jc_int_to_string(v));
}
void jc_assertionerror_init_l(int64_t o, int64_t v) {
  jc_throwable_init(o, jc_long_to_string(v));
}
void jc_assertionerror_init_z(int64_t o, int32_t v) {
  jc_throwable_init(o, jc_bool_to_string(v));
}
void jc_assertionerror_init_c(int64_t o, int32_t v) {
  jc_throwable_init(o, jc_char_to_string(v));
}

/* ----------------------------------------------------------- Runtime.Version */

static int64_t c2_version_new(int64_t s) {
  jc_class *k = jc_class_for_name("java/lang/Runtime$Version");
  jc_object *o = (jc_object *)jc_alloc(k);
  *(int64_t *)((char *)o + 8) = s;
  return (int64_t)(intptr_t)o;
}

int64_t jc_runtime_version(void) {
  return c2_version_new(jc_string_from_utf8("21.0.0", 6));
}
int64_t jc_runtime_version_parse(int64_t s) {
  if (s == 0) jc_throw_null();
  return c2_version_new(s);
}
static jc_string *c2_version_str(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t s = *(int64_t *)((char *)(intptr_t)o + 8);
  return s ? (jc_string *)(intptr_t)s : (jc_string *)(intptr_t)jc_string_from_utf8("", 0);
}
int32_t jc_runtime_version_feature(int64_t o) {
  jc_string *s = c2_version_str(o);
  int32_t i = 0, v = 0;
  while (i < s->length && s->chars[i] >= '0' && s->chars[i] <= '9') {
    v = v * 10 + (int32_t)(s->chars[i] - '0');
    i++;
  }
  return v;
}
int64_t jc_runtime_version_toString(int64_t o) { return (int64_t)(intptr_t)c2_version_str(o); }
int32_t jc_runtime_version_compareTo(int64_t a, int64_t b) {
  if (a == 0 || b == 0) jc_throw_null();
  return jc_str_equals((int64_t)(intptr_t)c2_version_str(a), (int64_t)(intptr_t)c2_version_str(b)) ? 0 :
         (jc_runtime_version_feature(a) < jc_runtime_version_feature(b) ? -1 : 1);
}
int32_t jc_runtime_version_compareToIgnoreOptional(int64_t a, int64_t b) {
  return jc_runtime_version_compareTo(a, b);
}

/* ------------------------------------------------------------- ClassValue */

typedef struct c2_cv_entry { int64_t key, val; } c2_cv_entry;
typedef struct c2_cv {
  c2_cv_entry *entries;
  int32_t n, cap;
} c2_cv;

static c2_cv *c2_cv_of(int64_t o) {
  if (o == 0) jc_throw_null();
  c2_cv *cv = *(c2_cv **)((char *)(intptr_t)o + 8);
  if (cv == NULL) {
    cv = (c2_cv *)GC_MALLOC(sizeof(c2_cv));
    *(c2_cv **)((char *)(intptr_t)o + 8) = cv;
  }
  return cv;
}

int64_t jc_classvalue_get(int64_t o, int64_t cls) {
  if (o == 0 || cls == 0) jc_throw_null();
  c2_cv *cv = c2_cv_of(o);
  for (int32_t i = 0; i < cv->n; i++) if (cv->entries[i].key == cls) return cv->entries[i].val;
  void *fn = jc_itab_lookup_opt(jc_class_of(o), jc_class_for_name("java/lang/ClassValue"),
                                "computeValue", "(Ljava/lang/Class;)Ljava/lang/Object;");
  int64_t v = 0;
  if (fn != NULL) v = ((int64_t (*)(int64_t, int64_t))fn)(o, cls);
  if (cv->n == cv->cap) {
    int32_t nc = cv->cap ? cv->cap * 2 : 4;
    c2_cv_entry *ne = (c2_cv_entry *)GC_MALLOC(sizeof(c2_cv_entry) * (size_t)nc);
    if (cv->entries && cv->n) memcpy(ne, cv->entries, sizeof(c2_cv_entry) * (size_t)cv->n);
    cv->entries = ne;
    cv->cap = nc;
  }
  cv->entries[cv->n].key = cls;
  cv->entries[cv->n].val = v;
  cv->n++;
  return v;
}

void jc_classvalue_remove(int64_t o, int64_t cls) {
  if (o == 0) jc_throw_null();
  c2_cv *cv = c2_cv_of(o);
  for (int32_t i = 0; i < cv->n; i++) {
    if (cv->entries[i].key == cls) {
      cv->entries[i] = cv->entries[cv->n - 1];
      cv->n--;
      return;
    }
  }
}

/* ---------------------------------------------------- Collections / lists */

int32_t jc_collections_binary_search_list(int64_t list, int64_t key, int64_t cmp) {
  if (list == 0) jc_throw_null();
  int32_t lo = 0, hi = jc_list_size(list) - 1;
  while (lo <= hi) {
    int32_t mid = (int32_t)(((uint32_t)lo + (uint32_t)hi) >> 1);
    int64_t mv = jc_list_get(list, mid);
    int32_t c;
    if (cmp != 0) {
      void *fn = jc_itab_lookup(jc_class_of(cmp), jc_class_for_name("java/util/Comparator"),
                                "compare", "(Ljava/lang/Object;Ljava/lang/Object;)I");
      c = ((int32_t (*)(int64_t, int64_t, int64_t))fn)(cmp, mv, key);
    } else {
      c = jc_natural_compare(mv, key);
    }
    if (c < 0) lo = mid + 1;
    else if (c > 0) hi = mid - 1;
    else return mid;
  }
  return -lo - 1;
}

int32_t jc_collections_disjoint(int64_t c1, int64_t c2) {
  if (c1 == 0 || c2 == 0) jc_throw_null();
  int64_t it = jc_coll_iterator(c1);
  while (jc_iter_hasNext(it)) {
    if (jc_coll_contains(c2, jc_iter_next(it))) return 0;
  }
  return 1;
}

void jc_collections_shuffle(int64_t list, int64_t rnd) {
  if (list == 0 || rnd == 0) jc_throw_null();
  int32_t n = jc_coll_size(list);
  for (int32_t i = n; i > 1; i--) {
    int32_t j = jc_random_nextIntBound(rnd, i);
    int64_t a = jc_list_get(list, i - 1);
    int64_t b = jc_list_get(list, j);
    jc_list_set(list, i - 1, b);
    jc_list_set(list, j, a);
  }
}

int64_t jc_list_subList(int64_t list, int32_t from, int32_t to) {
  if (list == 0) jc_throw_null();
  int32_t n = jc_coll_size(list);
  if (from < 0 || to > n || from > to) c2_iob(from, to, n);
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init((int64_t)(intptr_t)o);
  for (int32_t i = from; i < to; i++) jc_list_add((int64_t)(intptr_t)o, jc_list_get(list, i));
  return (int64_t)(intptr_t)o;
}

int64_t jc_list_listIterator(int64_t list) { return jc_list_iterator(list); }

void jc_collections_empty_sorted_map(int64_t unused) { (void)unused; }
int64_t jc_collections_empty_sorted_map_new(void) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/TreeMap"));
  jc_map_init((int64_t)(intptr_t)o);
  return (int64_t)(intptr_t)o;
}

/* ----------------------------------------------------- Map / Set views */

int64_t jc_map_entrySet_or_empty(int64_t m) { return jc_map_entrySet(m); }
void jc_map_forEach_generic(int64_t m, int64_t fn) { jc_map_forEach(m, fn); }

int64_t jc_collection_forEach_generic(int64_t coll, int64_t fn) {
  if (coll == 0 || fn == 0) jc_throw_null();
  int64_t it = jc_coll_iterator(coll);
  void *apply = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/Consumer"),
                               "accept", "(Ljava/lang/Object;)V");
  while (jc_iter_hasNext(it)) {
    int64_t v = jc_iter_next(it);
    ((void (*)(int64_t, int64_t))apply)(fn, v);
  }
  return 0;
}

int64_t jc_set_toArray(int64_t set, int64_t arr) {
  if (set == 0) jc_throw_null();
  int32_t n = jc_coll_size(set);
  int64_t it = jc_coll_iterator(set);
  int32_t i = 0;
  if (arr != 0) {
    jc_array *a = (jc_array *)(intptr_t)arr;
    while (jc_iter_hasNext(it) && i < a->length) c2_set(a, i++, jc_iter_next(it));
    if (i < a->length) c2_set(a, i, 0);
    return arr;
  }
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljava/lang/Object;"), n, 8);
  while (jc_iter_hasNext(it) && i < n) *(int64_t *)(a->data + (size_t)i++ * 8) = jc_iter_next(it);
  return (int64_t)(intptr_t)a;
}

int64_t jc_properties_entrySet(int64_t p) { return jc_map_entrySet(p); }
void jc_properties_forEach(int64_t p, int64_t fn) { jc_map_forEach(p, fn); }

int64_t jc_dictionary_get(int64_t d, int64_t key) { return jc_map_get(d, key); }
int64_t jc_dictionary_put(int64_t d, int64_t k, int64_t v) { return jc_map_put(d, k, v); }
int32_t jc_dictionary_size(int64_t d) { return jc_map_size(d); }
int64_t jc_dictionary_keys(int64_t d) {
  if (d == 0) jc_throw_null();
  return jc_collections_enumeration(jc_map_keySet(d));
}

int64_t jc_properties_propertyNames(int64_t p) {
  if (p == 0) jc_throw_null();
  return jc_collections_enumeration(jc_map_keySet(p));
}

void jc_hashtable_init_map(int64_t o, int64_t other) {
  if (o == 0) jc_throw_null();
  jc_map_init((int64_t)(intptr_t)o);
  if (other != 0) jc_map_put_all((int64_t)(intptr_t)o, other);
}

void jc_noop_i64(int64_t o) { (void)o; }

int64_t jc_timeunit_values(void) {
  int32_t n = 7;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljava/util/concurrent/TimeUnit;"), n, 8);
  for (int32_t i = 0; i < n; i++) *(int64_t *)(a->data + (size_t)i * 8) = jc_timeunit_of(i);
  return (int64_t)(intptr_t)a;
}

int64_t jc_duration_of_unit(int64_t amount, int64_t unit) {
  if (unit == 0) jc_throw_null();
  int32_t ord = jc_enum_ordinal(unit);
  jc_class *k = jc_class_of(unit);
  const char *n = k && k->name ? k->name : "";
  if (strcmp(n, "java/time/temporal/ChronoUnit") == 0) {
    switch (ord) {
      case 0: return jc_duration_ofSeconds(amount / 1000000000LL);
      case 1: return jc_duration_ofSeconds(amount / 1000000LL);
      case 2: return jc_duration_ofMillis(amount);
      case 3: return jc_duration_ofSeconds(amount);
      case 4: return jc_duration_ofMinutes(amount);
      case 5: return jc_duration_ofHours(amount);
      case 6: return jc_duration_ofHours(amount * 12);
      case 7: return jc_duration_ofDays(amount);
      case 8: return jc_duration_ofDays(amount * 7);
      default: break;
    }
  } else if (strcmp(n, "java/util/concurrent/TimeUnit") == 0) {
    switch (ord) {
      case 0: return jc_duration_ofSeconds(amount / 1000000000LL);
      case 1: return jc_duration_ofSeconds(amount / 1000000LL);
      case 2: return jc_duration_ofMillis(amount);
      case 3: return jc_duration_ofSeconds(amount);
      case 4: return jc_duration_ofMinutes(amount);
      case 5: return jc_duration_ofHours(amount);
      case 6: return jc_duration_ofDays(amount);
      default: break;
    }
  }
  jc_throw_class(jc_class_for_name("java/lang/UnsupportedOperationException"), "unsupported Duration unit");
  return 0;
}



/* --------------------------------------------------------- Math helpers */

int32_t jc_math_getExponent(int64_t bits) {
  uint64_t u = (uint64_t)bits;
  int32_t exp = (int32_t)((u >> 52) & 0x7ff);
  if (exp == 0x7ff) return 1024;
  if (exp == 0) return -1023;
  return exp - 1023;
}

int64_t jc_math_nextUp_d(int64_t bits) {
  double d;
  memcpy(&d, &bits, 8);
  if (isnan(d) || d == INFINITY) return bits;
  uint64_t u = (uint64_t)bits;
  if (d == 0.0 && (u >> 63)) return 1; /* -0.0 -> MIN_VALUE */
  if (d >= 0) u++;
  else u--;
  return (int64_t)u;
}

int64_t jc_math_nextDown_d(int64_t bits) {
  double d;
  memcpy(&d, &bits, 8);
  if (isnan(d) || d == -INFINITY) return bits;
  uint64_t u = (uint64_t)bits;
  if (d == 0.0 && !(u >> 63)) return (int64_t)0x8000000000000001ULL;
  if (d > 0) u--;
  else u++;
  return (int64_t)u;
}

int64_t jc_math_nextUp_f(int64_t bits) {
  float f;
  uint32_t u = (uint32_t)bits;
  memcpy(&f, &u, 4);
  if (isnan(f) || f == INFINITY) return (int64_t)u;
  if (f == 0.0f && (u >> 31)) return 1;
  if (f >= 0) u++;
  else u--;
  return (int64_t)u;
}

int64_t jc_math_nextDown_f(int64_t bits) {
  float f;
  uint32_t u = (uint32_t)bits;
  memcpy(&f, &u, 4);
  if (isnan(f) || f == -INFINITY) return (int64_t)u;
  if (f == 0.0f && !(u >> 31)) return (int64_t)0x80000001U;
  if (f > 0) u--;
  else u++;
  return (int64_t)u;
}

int64_t jc_math_scalb(int64_t bits, int32_t scale) {
  double d;
  memcpy(&d, &bits, 8);
  double r = d * ldexp(1.0, scale);
  int64_t out;
  memcpy(&out, &r, 8);
  return out;
}

int64_t jc_math_fma_f(int64_t a, int64_t b, int64_t c) {
  float fa, fb, fc;
  uint32_t ua = (uint32_t)a, ub = (uint32_t)b, uc = (uint32_t)c;
  memcpy(&fa, &ua, 4); memcpy(&fb, &ub, 4); memcpy(&fc, &uc, 4);
  float r = fmaf(fa, fb, fc);
  uint32_t ur;
  memcpy(&ur, &r, 4);
  return (int64_t)ur;
}

int32_t jc_charsequence_compare(int64_t a, int64_t b) {
  if (a == 0 || b == 0) jc_throw_null();
  int64_t sa = a, sb = b;
  jc_class *ka = jc_class_of(a), *kb = jc_class_of(b);
  if (!ka || !ka->name || strcmp(ka->name, "java/lang/String") != 0) sa = jc_obj_toString(a);
  if (!kb || !kb->name || strcmp(kb->name, "java/lang/String") != 0) sb = jc_obj_toString(b);
  jc_string *x = (jc_string *)(intptr_t)sa, *y = (jc_string *)(intptr_t)sb;
  int32_t n = x->length < y->length ? x->length : y->length;
  for (int32_t i = 0; i < n; i++) {
    if (x->chars[i] != y->chars[i]) return x->chars[i] < y->chars[i] ? -1 : 1;
  }
  return x->length < y->length ? -1 : (x->length > y->length ? 1 : 0);
}

int64_t jc_math_addExact_l(int64_t a, int64_t b) {
  int64_t r;
  if (__builtin_add_overflow(a, b, &r)) {
    jc_throw_class(jc_class_for_name("java/lang/ArithmeticException"), "long overflow");
    return 0;
  }
  return r;
}
int64_t jc_math_multiplyExact_ji(int64_t a, int32_t b) {
  int64_t r;
  if (__builtin_mul_overflow(a, (int64_t)b, &r)) {
    jc_throw_class(jc_class_for_name("java/lang/ArithmeticException"), "long overflow");
    return 0;
  }
  return r;
}

/* -------------------------------------------------------- Object helpers */

typedef struct c2_entry { int64_t map, key, val; } c2_entry;
static c2_entry *c2_entry_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(c2_entry **)((char *)(intptr_t)o + 8);
}
static void c2_entry_store(int64_t o, int64_t k, int64_t v) {
  if (o == 0) jc_throw_null();
  c2_entry *e = (c2_entry *)GC_MALLOC(sizeof(c2_entry));
  e->map = 0; e->key = k; e->val = v;
  *(c2_entry **)((char *)(intptr_t)o + 8) = e;
}
void jc_simpleentry_new(int64_t o, int64_t k, int64_t v) {
  c2_entry_store(o, k, v);
}
void jc_simpleentry_new_entry(int64_t o, int64_t entry) {
  if (entry == 0) jc_throw_null();
  void *gk = jc_itab_lookup_opt(jc_class_of(entry), jc_class_for_name("java/util/Map$Entry"),
                                "getKey", "()Ljava/lang/Object;");
  void *gv = jc_itab_lookup_opt(jc_class_of(entry), jc_class_for_name("java/util/Map$Entry"),
                                "getValue", "()Ljava/lang/Object;");
  int64_t k = gk ? ((int64_t (*)(int64_t))gk)(entry) : 0;
  int64_t v = gv ? ((int64_t (*)(int64_t))gv)(entry) : 0;
  c2_entry_store(o, k, v);
}
void jc_simpleimmutableentry_new(int64_t o, int64_t k, int64_t v) {
  c2_entry_store(o, k, v);
}
void jc_simpleimmutableentry_new_entry(int64_t o, int64_t entry) {
  jc_simpleentry_new_entry(o, entry);
}
int64_t jc_simpleentry_getKey(int64_t o) { return c2_entry_of(o)->key; }
int64_t jc_simpleentry_getValue(int64_t o) { return c2_entry_of(o)->val; }
int64_t jc_simpleentry_setValue(int64_t o, int64_t v) {
  c2_entry *e = c2_entry_of(o);
  int64_t old = e->val;
  e->val = v;
  return old;
}
int32_t jc_simpleentry_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  c2_entry *x = c2_entry_of(a), *y = c2_entry_of(b);
  return jc_obj_equals(x->key, y->key) && jc_obj_equals(x->val, y->val);
}
int32_t jc_simpleentry_hashCode(int64_t o) {
  c2_entry *e = c2_entry_of(o);
  int64_t hk = e->key ? jc_obj_hashCode(e->key) : 0;
  int64_t hv = e->val ? jc_obj_hashCode(e->val) : 0;
  return (int32_t)(hk ^ hv);
}
int64_t jc_simpleentry_toString(int64_t o) {
  c2_entry *e = c2_entry_of(o);
  int64_t sb = jc_sb_new();
  jc_sb_append_obj(sb, e->key);
  jc_sb_append_char(sb, '=');
  jc_sb_append_obj(sb, e->val);
  return jc_sb_to_string(sb);
}

int64_t jc_collections_emptySortedMap(void) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/TreeMap"));
  jc_map_init((int64_t)(intptr_t)o);
  return (int64_t)(intptr_t)o;
}

/* --------------------------------------------------------- Reflection API */

int32_t jc_boxed_compareTo_byte(int64_t a, int64_t b) { return jc_byte_compare((int32_t)jc_unbox(a), (int32_t)jc_unbox(b)); }
int32_t jc_boxed_compareTo_short(int64_t a, int64_t b) { return jc_short_compare((int32_t)jc_unbox(a), (int32_t)jc_unbox(b)); }
int32_t jc_boxed_compareTo_char(int64_t a, int64_t b) { return jc_character_compare((int32_t)jc_unbox(a), (int32_t)jc_unbox(b)); }
int32_t jc_boxed_compareTo_bool(int64_t a, int64_t b) { return jc_boolean_compare((int32_t)jc_unbox(a), (int32_t)jc_unbox(b)); }

/* ------------------------------------------------------- typed buffers */

typedef struct c2_tbuf {
  int64_t keep;
  uint8_t *base;
  int32_t cap;
  int32_t pos;
  int32_t limit;
  int32_t es;
  int32_t kind; /* 0=int, 1=long, 2=float */
  int32_t le;
  int32_t ro;
  int32_t _pad;
} c2_tbuf;

static c2_tbuf *c2_tbuf_of(int64_t o) {
  if (o == 0) jc_throw_null();
  c2_tbuf *t = *(c2_tbuf **)((char *)(intptr_t)o + 8);
  if (t == NULL) jc_throw_null();
  return t;
}

static int64_t c2_tbuf_new(const char *cls, int64_t keep, uint8_t *base,
                           int32_t cap, int32_t es, int32_t kind, int32_t le, int32_t ro) {
  jc_class *k = jc_class_for_name(cls);
  jc_object *o = (jc_object *)jc_alloc(k);
  c2_tbuf *t = (c2_tbuf *)GC_MALLOC(sizeof(c2_tbuf));
  memset(t, 0, sizeof *t);
  t->keep = keep;
  t->base = base;
  t->cap = cap;
  t->limit = cap;
  t->es = es;
  t->kind = kind;
  t->le = le;
  t->ro = ro;
  *(c2_tbuf **)((char *)o + 8) = t;
  return (int64_t)(intptr_t)o;
}

static int64_t c2_bb_view(int64_t bb, const char *cls, int32_t es, int32_t kind) {
  if (bb == 0) jc_throw_null();
  int32_t pos = jc_bb_position(bb), lim = jc_bb_limit(bb);
  int32_t rem = lim - pos;
  int32_t n = rem > 0 ? rem / es : 0;
  uint8_t *base = (uint8_t *)jc_bb_data(bb) + pos;
  return c2_tbuf_new(cls, bb, base, n, es, kind, jc_bb_le(bb), jc_bb_isReadOnly(bb));
}

int64_t jc_bb_asIntBuffer(int64_t o) { return c2_bb_view(o, "java/nio/IntBuffer", 4, 0); }
int64_t jc_bb_asLongBuffer(int64_t o) { return c2_bb_view(o, "java/nio/LongBuffer", 8, 1); }
int64_t jc_bb_asFloatBuffer(int64_t o) { return c2_bb_view(o, "java/nio/FloatBuffer", 4, 2); }

static int64_t c2_tbuf_alloc(const char *cls, int32_t n, int32_t es, int32_t kind) {
  if (n < 0) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "negative capacity");
    return 0;
  }
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), n * es, 1);
  return c2_tbuf_new(cls, (int64_t)(intptr_t)a, (uint8_t *)a->data, n, es, kind, 0, 0);
}
int64_t jc_intbuffer_allocate(int32_t n) { return c2_tbuf_alloc("java/nio/IntBuffer", n, 4, 0); }
int64_t jc_longbuffer_allocate(int32_t n) { return c2_tbuf_alloc("java/nio/LongBuffer", n, 8, 1); }
int64_t jc_floatbuffer_allocate(int32_t n) { return c2_tbuf_alloc("java/nio/FloatBuffer", n, 4, 2); }

int32_t jc_tbuf_capacity(int64_t o) { return c2_tbuf_of(o)->cap; }
int32_t jc_tbuf_position(int64_t o) { return c2_tbuf_of(o)->pos; }
int32_t jc_tbuf_limit(int64_t o) { return c2_tbuf_of(o)->limit; }
int32_t jc_tbuf_remaining(int64_t o) { c2_tbuf *t = c2_tbuf_of(o); return t->limit - t->pos; }
int32_t jc_tbuf_hasRemaining(int64_t o) { c2_tbuf *t = c2_tbuf_of(o); return t->pos < t->limit; }
int64_t jc_tbuf_position_set(int64_t o, int32_t v) {
  c2_tbuf *t = c2_tbuf_of(o);
  if (v < 0 || v > t->limit) jc_throw_aioobe();
  t->pos = v;
  return o;
}
int64_t jc_tbuf_limit_set(int64_t o, int32_t v) {
  c2_tbuf *t = c2_tbuf_of(o);
  if (v < 0 || v > t->cap) jc_throw_aioobe();
  t->limit = v;
  if (t->pos > v) t->pos = v;
  return o;
}
int64_t jc_tbuf_flip(int64_t o) {
  c2_tbuf *t = c2_tbuf_of(o);
  t->limit = t->pos;
  t->pos = 0;
  return o;
}
int64_t jc_tbuf_clear(int64_t o) {
  c2_tbuf *t = c2_tbuf_of(o);
  t->pos = 0;
  t->limit = t->cap;
  return o;
}
int64_t jc_tbuf_rewind(int64_t o) {
  c2_tbuf_of(o)->pos = 0;
  return o;
}
int64_t jc_tbuf_duplicate(int64_t o) {
  c2_tbuf *s = c2_tbuf_of(o);
  const char *cls = "java/nio/IntBuffer";
  if (s->kind == 1) cls = "java/nio/LongBuffer";
  else if (s->kind == 2) cls = "java/nio/FloatBuffer";
  int64_t r = c2_tbuf_new(cls, s->keep, s->base, s->cap, s->es, s->kind, s->le, s->ro);
  c2_tbuf *t = c2_tbuf_of(r);
  t->pos = s->pos;
  t->limit = s->limit;
  return r;
}

static void c2_tbuf_writable(c2_tbuf *t) {
  if (t->ro) jc_throw_class(jc_class_for_name("java/nio/ReadOnlyBufferException"), "read-only buffer");
}

static uint64_t c2_tbuf_read(c2_tbuf *t, int32_t idx) {
  if (idx < 0 || idx >= t->limit) jc_throw_aioobe();
  uint8_t *p = t->base + (size_t)idx * (size_t)t->es;
  uint64_t v = 0;
  if (t->le) for (int32_t i = t->es - 1; i >= 0; i--) v = (v << 8) | p[i];
  else for (int32_t i = 0; i < t->es; i++) v = (v << 8) | p[i];
  return v;
}

static void c2_tbuf_write(c2_tbuf *t, int32_t idx, uint64_t v) {
  c2_tbuf_writable(t);
  if (idx < 0 || idx >= t->limit) jc_throw_aioobe();
  uint8_t *p = t->base + (size_t)idx * (size_t)t->es;
  if (t->le) {
    for (int32_t i = 0; i < t->es; i++) { p[i] = (uint8_t)(v & 0xff); v >>= 8; }
  } else {
    for (int32_t i = t->es - 1; i >= 0; i--) { p[i] = (uint8_t)(v & 0xff); v >>= 8; }
  }
}

static uint64_t c2_tbuf_take(c2_tbuf *t) {
  if (t->pos >= t->limit) jc_throw_aioobe();
  uint64_t v = c2_tbuf_read(t, t->pos);
  t->pos++;
  return v;
}

static int64_t c2_tbuf_put(c2_tbuf *t, uint64_t v) {
  c2_tbuf_writable(t);
  if (t->pos >= t->limit) jc_throw_aioobe();
  c2_tbuf_write(t, t->pos, v);
  t->pos++;
  return 0;
}

int32_t jc_tbuf_get_int(int64_t o) { return (int32_t)c2_tbuf_take(c2_tbuf_of(o)); }
int64_t jc_tbuf_get_long(int64_t o) { return (int64_t)c2_tbuf_take(c2_tbuf_of(o)); }
int64_t jc_tbuf_get_float(int64_t o) { return (int64_t)c2_tbuf_take(c2_tbuf_of(o)); }
int32_t jc_tbuf_get_int_at(int64_t o, int32_t i) { return (int32_t)c2_tbuf_read(c2_tbuf_of(o), i); }
int64_t jc_tbuf_get_long_at(int64_t o, int32_t i) { return (int64_t)c2_tbuf_read(c2_tbuf_of(o), i); }
int64_t jc_tbuf_get_float_at(int64_t o, int32_t i) { return (int64_t)c2_tbuf_read(c2_tbuf_of(o), i); }
int64_t jc_tbuf_put_int(int64_t o, int32_t v) { c2_tbuf_put(c2_tbuf_of(o), (uint32_t)v); return o; }
int64_t jc_tbuf_put_long(int64_t o, int64_t v) { c2_tbuf_put(c2_tbuf_of(o), (uint64_t)v); return o; }
int64_t jc_tbuf_put_float(int64_t o, int64_t v) { c2_tbuf_put(c2_tbuf_of(o), (uint64_t)v); return o; }
int64_t jc_tbuf_put_int_at(int64_t o, int32_t i, int32_t v) { c2_tbuf_write(c2_tbuf_of(o), i, (uint32_t)v); return o; }
int64_t jc_tbuf_put_long_at(int64_t o, int32_t i, int64_t v) { c2_tbuf_write(c2_tbuf_of(o), i, (uint64_t)v); return o; }
int64_t jc_tbuf_put_float_at(int64_t o, int32_t i, int64_t v) { c2_tbuf_write(c2_tbuf_of(o), i, (uint64_t)v); return o; }

int64_t jc_tbuf_get_array(int64_t o, int64_t arr, int32_t off, int32_t len) {
  c2_tbuf *t = c2_tbuf_of(o);
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  int32_t rem = t->limit - t->pos;
  if (len < 0) len = rem < a->length - off ? rem : a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) c2_iob(off, off + len, a->length);
  if (len > rem) jc_throw_class(jc_class_for_name("java/nio/BufferUnderflowException"), "underflow");
  for (int32_t i = 0; i < len; i++) {
    uint64_t v = c2_tbuf_take(t);
    if (t->kind == 0) c2_set(a, off + i, (int32_t)v);
    else if (t->kind == 1) c2_set(a, off + i, (int64_t)v);
    else c2_set(a, off + i, (int64_t)(uint32_t)v);
  }
  return o;
}

int64_t jc_tbuf_put_array(int64_t o, int64_t arr, int32_t off, int32_t len) {
  c2_tbuf *t = c2_tbuf_of(o);
  c2_tbuf_writable(t);
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  int32_t rem = t->limit - t->pos;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) c2_iob(off, off + len, a->length);
  if (len > rem) jc_throw_class(jc_class_for_name("java/nio/BufferOverflowException"), "overflow");
  for (int32_t i = 0; i < len; i++) {
    uint64_t v = (uint64_t)c2_get(a, off + i);
    if (t->kind == 2) v &= 0xffffffffULL;
    c2_tbuf_put(t, v);
  }
  return o;
}

int64_t jc_tbuf_get_array_all(int64_t o, int64_t arr) {
  return jc_tbuf_get_array(o, arr, 0, -1);
}
int64_t jc_tbuf_put_array_all(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  return jc_tbuf_put_array(o, arr, 0, a->length);
}

/* ---------------------------------------------------------- batch 3 helpers */

int64_t jc_bigint_min_obj(int64_t a, int64_t b) {
  return jc_bigint_compareTo(a, b) <= 0 ? a : b;
}
int64_t jc_bigint_max_obj(int64_t a, int64_t b) {
  return jc_bigint_compareTo(a, b) >= 0 ? a : b;
}
void jc_pq_init_cap_cmp(int64_t o, int32_t cap, int64_t cmp) {
  (void)cap;
  jc_pq_init_cmp(o, cmp);
}
void jc_bigdec_init_chars(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  uint16_t *src = (uint16_t *)a->data + off;
  jc_string *tmp = (jc_string *)GC_MALLOC(sizeof(jc_string));
  tmp->klass = jc_class_for_name("java/lang/String");
  tmp->length = len;
  tmp->hash = 0;
  tmp->chars = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(len + 1));
  if (len > 0) memcpy(tmp->chars, src, sizeof(uint16_t) * (size_t)len);
  tmp->chars[len] = 0;
  jc_bigdec_init(o, (int64_t)(intptr_t)tmp);
}
int64_t jc_patternsyntax_getDescription(int64_t o) { return jc_throwable_getMessage(o); }
int64_t jc_self(int64_t o) { return o; }

int64_t jc_list_listIterator_from(int64_t list, int32_t idx) {
  int64_t it = jc_list_iterator(list);
  for (int32_t i = 0; i < idx && jc_iter_hasNext(it); i++) jc_iter_next(it);
  return it;
}

int64_t jc_file_listRoots(void) {
  return (int64_t)(intptr_t)jc_newarray(jc_class_for_name("[Ljava/io/File;"), 0, 8);
}

int64_t jc_executors_new_single_factory(int64_t tf) {
  (void)tf;
  return jc_exec_new_single();
}

int32_t jc_arrays_deepHashCode(int64_t arr) {
  if (arr == 0) return 0;
  jc_array *a = c2_arr(arr);
  int32_t kind = c2_kind(a);
  if (kind != JC_EL_REF) return jc_arrays_hashCode(arr, kind);
  int32_t h = 1;
  for (int32_t i = 0; i < a->length; i++) {
    int64_t v = c2_get(a, i);
    int32_t e = 0;
    if (v != 0) {
      jc_class *k = jc_class_of(v);
      if (k != NULL && k->kind == JC_KIND_ARRAY) {
        jc_array *sub = (jc_array *)(intptr_t)v;
        int32_t sk = c2_kind(sub);
        e = sk == JC_EL_REF ? jc_arrays_deepHashCode(v) : jc_arrays_hashCode(v, sk);
      } else {
        e = jc_obj_hashCode(v);
      }
    }
    h = 31 * h + e;
  }
  return h;
}

int64_t jc_arrays_copyOf_class(int64_t arr, int32_t len, int64_t cls) {
  if (arr == 0) jc_throw_null();
  if (len < 0) jc_throw_class(jc_class_for_name("java/lang/NegativeArraySizeException"), "negative length");
  jc_array *a = (jc_array *)(intptr_t)arr;
  jc_class *k = a->klass;
  if (cls != 0) {
    jc_class *nk = (jc_class *)(intptr_t)cls;
    if (nk->kind == JC_KIND_ARRAY) k = nk;
  }
  jc_array *out = (jc_array *)jc_newarray(k, len, a->elem_size);
  int32_t n = len < a->length ? len : a->length;
  if (n > 0) memcpy(out->data, a->data, (size_t)n * (size_t)a->elem_size);
  return (int64_t)(intptr_t)out;
}

void jc_random_nextBytes(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  for (int32_t i = 0; i < a->length; i++) ((int8_t *)a->data)[i] = (int8_t)(jc_random_nextInt(o) & 0xff);
}

int32_t jc_tlr_nextInt_range(int64_t o, int32_t origin, int32_t bound) {
  if (origin >= bound) jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "bound must be greater than origin");
  return origin + jc_tlr_nextIntBound(o, bound - origin);
}
int64_t jc_tlr_nextLong_bound(int64_t o, int64_t bound) {
  if (bound <= 0) jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "bound must be positive");
  uint64_t r = (uint64_t)jc_tlr_nextLong(o);
  return (int64_t)(r % (uint64_t)bound);
}
int64_t jc_tlr_nextLong_range(int64_t o, int64_t origin, int64_t bound) {
  if (origin >= bound) jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "bound must be greater than origin");
  uint64_t r = (uint64_t)jc_tlr_nextLong(o);
  return origin + (int64_t)(r % (uint64_t)(bound - origin));
}
int64_t jc_tlr_nextDouble_bound(int64_t o, int64_t boundBits) {
  double bound;
  memcpy(&bound, &boundBits, 8);
  if (!(bound > 0.0)) jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "bound must be positive");
  double r;
  int64_t bits = jc_tlr_nextDouble(o);
  memcpy(&r, &bits, 8);
  double v = r * bound;
  int64_t out;
  memcpy(&out, &v, 8);
  return out;
}

int64_t jc_math_nextAfter_d(int64_t a, int64_t b) {
  double x, y;
  memcpy(&x, &a, 8); memcpy(&y, &b, 8);
  double r = nextafter(x, y);
  int64_t out;
  memcpy(&out, &r, 8);
  return out;
}
int64_t jc_math_nextAfter_f(int64_t a, int64_t bBits) {
  float x;
  uint32_t ua = (uint32_t)a;
  memcpy(&x, &ua, 4);
  double y;
  memcpy(&y, &bBits, 8);
  float r = (float)nextafter((double)x, y);
  uint32_t ur;
  memcpy(&ur, &r, 4);
  return (int64_t)ur;
}
int64_t jc_math_ulp_f(int64_t bits) {
  float x;
  uint32_t u = (uint32_t)bits;
  memcpy(&x, &u, 4);
  float r = nextafterf(x, fabsf(x) == INFINITY ? x : (x >= 0 ? INFINITY : -INFINITY)) - x;
  if (isnan(r)) r = fabsf(x);
  uint32_t ur;
  memcpy(&ur, &r, 4);
  return (int64_t)ur;
}
int64_t jc_math_signum_f(int64_t bits) {
  float x;
  uint32_t u = (uint32_t)bits;
  memcpy(&x, &u, 4);
  float r = isnan(x) ? x : (x == 0 ? x : (x > 0 ? 1.0f : -1.0f));
  uint32_t ur;
  memcpy(&ur, &r, 4);
  return (int64_t)ur;
}
int64_t jc_math_copySign_f(int64_t a, int64_t b) {
  float x, y;
  uint32_t ua = (uint32_t)a, ub = (uint32_t)b;
  memcpy(&x, &ua, 4); memcpy(&y, &ub, 4);
  float r = copysignf(x, y);
  uint32_t ur;
  memcpy(&ur, &r, 4);
  return (int64_t)ur;
}
int64_t jc_math_cosh_64(int64_t bits) {
  double x; memcpy(&x, &bits, 8);
  double r = cosh(x);
  int64_t out; memcpy(&out, &r, 8); return out;
}
int64_t jc_math_sinh_64(int64_t bits) {
  double x; memcpy(&x, &bits, 8);
  double r = sinh(x);
  int64_t out; memcpy(&out, &r, 8); return out;
}
int64_t jc_math_tanh_64(int64_t bits) {
  double x; memcpy(&x, &bits, 8);
  double r = tanh(x);
  int64_t out; memcpy(&out, &r, 8); return out;
}

void jc_bq_init_cap_coll(int64_t o, int32_t cap, int32_t fair, int64_t coll) {
  (void)fair;
  jc_bq_init(o, cap);
  if (coll != 0) {
    int64_t it = jc_coll_iterator(coll);
    while (jc_iter_hasNext(it)) jc_bq_put(o, jc_iter_next(it));
  }
}
void jc_bigdec_init_long_mc(int64_t o, int64_t v, int64_t mc) {
  (void)mc;
  jc_bigdec_set_long(o, v);
}

int64_t jc_locale_builder_setExtension(int64_t o, int32_t ext, int64_t v) {
  (void)ext; (void)v;
  return o;
}

void jc_spliter_abstract_init(int64_t o, int64_t est, int32_t chars) {
  if (o == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)o + 8) = est;
  *(int32_t *)((char *)(intptr_t)o + 16) = chars;
}
int64_t jc_spliter_abstract_estimate(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}
void jc_stringwriter_init_cap(int64_t o, int32_t cap) {
  (void)cap;
  jc_writer_init(o);
}
void jc_bq_init_cap_fair(int64_t o, int32_t cap, int32_t fair) {
  (void)fair;
  jc_bq_init(o, cap);
}

/* ------------------------------------------------ channel/xml helpers */

int64_t jc_channels_newChannel_os(int64_t os) {
  if (os == 0) jc_throw_null();
  jc_class *k = jc_class_for_name("jc/OutputStreamChannel");
  jc_object *o = (jc_object *)jc_alloc(k);
  *(int64_t *)((char *)o + 8) = os;
  return (int64_t)(intptr_t)o;
}
int32_t jc_outchan_write(int64_t ch, int64_t bb) {
  if (ch == 0 || bb == 0) jc_throw_null();
  int64_t os = *(int64_t *)((char *)(intptr_t)ch + 8);
  int32_t pos = jc_bb_position(bb), lim = jc_bb_limit(bb);
  int32_t n = lim - pos;
  if (n <= 0) return 0;
  const uint8_t *p = (const uint8_t *)jc_bb_data(bb) + pos;
  jc_os_write_raw(os, p, n);
  jc_bb_position_set(bb, lim);
  return n;
}
int32_t jc_outchan_isOpen(int64_t ch) { (void)ch; return 1; }
void jc_outchan_close(int64_t ch) {
  if (ch == 0) return;
  int64_t os = *(int64_t *)((char *)(intptr_t)ch + 8);
  if (os != 0) jc_os_close(os);
}

int64_t jc_datatype_newInstance(void) {
  return (int64_t)(intptr_t)jc_alloc(jc_class_for_name("javax/xml/datatype/DatatypeFactory"));
}
int64_t jc_datatype_newDuration(int64_t s) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("javax/xml/datatype/Duration"));
  *(int64_t *)((char *)o + 8) = s;
  return (int64_t)(intptr_t)o;
}
int64_t jc_datatype_newXMLGregorianCalendar(int64_t s) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("javax/xml/datatype/XMLGregorianCalendar"));
  *(int64_t *)((char *)o + 8) = s;
  return (int64_t)(intptr_t)o;
}
int64_t jc_xmlgreg_toGregorianCalendar(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t v = *(int64_t *)((char *)(intptr_t)o + 8);
  if (v != 0) {
    jc_class *k = jc_class_of(v);
    if (k != NULL && k->name != NULL &&
        (strstr(k->name, "Calendar") != NULL)) return v;
  }
  return jc_calendar_getInstance();
}

int64_t jc_system_getenv_map(void) {
  jc_class *k = jc_class_for_name("java/util/HashMap");
  jc_object *m = (jc_object *)jc_alloc(k);
  jc_map_init((int64_t)(intptr_t)m);
  for (char **e = c2_environ; e != NULL && *e != NULL; e++) {
    const char *eq = strchr(*e, '=');
    if (eq == NULL) continue;
    jc_string *ks = (jc_string *)jc_class_for_name("java/lang/String");
    (void)ks;
    int64_t key = jc_string_from_utf8(*e, (int32_t)(eq - *e));
    int64_t val = jc_string_from_utf8(eq + 1, (int32_t)strlen(eq + 1));
    jc_map_put((int64_t)(intptr_t)m, key, val);
  }
  return (int64_t)(intptr_t)m;
}
void jc_system_setOut(int64_t o) { (void)o; }
void jc_system_setErr(int64_t o) { (void)o; }

int64_t jc_date_toInstant(int64_t o) {
  if (o == 0) jc_throw_null();
  return jc_instant_ofEpochMilli(jc_date_getTime(o));
}

int64_t jc_dtf_withZone(int64_t o, int64_t zone) {
  (void)zone;
  if (o == 0) jc_throw_null();
  return o;
}

static int c2_hexval(uint16_t c) {
  if (c >= '0' && c <= '9') return (int)(c - '0');
  if (c >= 'a' && c <= 'f') return (int)(c - 'a' + 10);
  if (c >= 'A' && c <= 'F') return (int)(c - 'A' + 10);
  return -1;
}

int64_t jc_urlencoder_encode(int64_t s, int64_t enc) {
  (void)enc;
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  size_t cap = (size_t)str->length * 12 + 1;
  char *out = (char *)GC_MALLOC(cap);
  size_t n = 0;
  static const char *hex = "0123456789ABCDEF";
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
        c == '-' || c == '_' || c == '.' || c == '*') {
      out[n++] = (char)c;
    } else if (c == ' ') {
      out[n++] = '+';
    } else {
      uint8_t buf[4];
      int len = 0;
      if (c < 0x80) { buf[len++] = (uint8_t)c; }
      else if (c < 0x800) {
        buf[len++] = (uint8_t)(0xC0 | (c >> 6));
        buf[len++] = (uint8_t)(0x80 | (c & 0x3F));
      } else if (c >= 0xD800 && c <= 0xDBFF && i + 1 < str->length &&
                 str->chars[i + 1] >= 0xDC00 && str->chars[i + 1] <= 0xDFFF) {
        uint32_t cp = 0x10000 + ((c - 0xD800) << 10) + (str->chars[++i] - 0xDC00);
        buf[len++] = (uint8_t)(0xF0 | (cp >> 18));
        buf[len++] = (uint8_t)(0x80 | ((cp >> 12) & 0x3F));
        buf[len++] = (uint8_t)(0x80 | ((cp >> 6) & 0x3F));
        buf[len++] = (uint8_t)(0x80 | (cp & 0x3F));
      } else {
        buf[len++] = (uint8_t)(0xE0 | (c >> 12));
        buf[len++] = (uint8_t)(0x80 | ((c >> 6) & 0x3F));
        buf[len++] = (uint8_t)(0x80 | (c & 0x3F));
      }
      for (int j = 0; j < len; j++) {
        out[n++] = '%';
        out[n++] = hex[buf[j] >> 4];
        out[n++] = hex[buf[j] & 0xf];
      }
    }
  }
  return jc_string_from_utf8(out, (int32_t)n);
}

int64_t jc_urldecoder_decode(int64_t s, int64_t enc) {
  (void)enc;
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  char *out = (char *)GC_MALLOC((size_t)str->length * 4 + 1);
  size_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint16_t c = str->chars[i];
    if (c == '+') {
      out[n++] = ' ';
    } else if (c == '%' && i + 2 < str->length) {
      int h = c2_hexval(str->chars[i + 1]), l = c2_hexval(str->chars[i + 2]);
      if (h < 0 || l < 0) {
        jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "bad percent encoding");
        return 0;
      }
      out[n++] = (char)((h << 4) | l);
      i += 2;
    } else {
      if (c < 0x80) out[n++] = (char)c;
      else {
        if (c < 0x800) {
          out[n++] = (char)(0xC0 | (c >> 6));
          out[n++] = (char)(0x80 | (c & 0x3F));
        } else {
          out[n++] = (char)(0xE0 | (c >> 12));
          out[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
          out[n++] = (char)(0x80 | (c & 0x3F));
        }
      }
    }
  }
  return jc_string_from_utf8(out, (int32_t)n);
}

typedef struct c2_stackwalker { int32_t dummy; } c2_stackwalker;
int64_t jc_stackwalker_getInstance(void) {
  jc_class *k = jc_class_for_name("java/lang/StackWalker");
  jc_object *o = (jc_object *)jc_alloc(k);
  *(int64_t *)((char *)o + 8) = 1;
  return (int64_t)(intptr_t)o;
}
int64_t jc_stackwalker_walk(int64_t o, int64_t fn) {
  (void)o;
  if (fn == 0) jc_throw_null();
  jc_class *iface = jc_class_for_name("java/util/function/Function");
  void *f = jc_itab_lookup_opt(jc_class_of(fn), iface, "apply",
                               "(Ljava/lang/Object;)Ljava/lang/Object;");
  if (f == NULL) {
    jc_throw_class(jc_class_for_name("java/lang/UnsupportedOperationException"), "Function.apply");
  }
  int64_t stream = jc_stream_of_nullable(0);
  return ((int64_t (*)(int64_t, int64_t))f)(fn, stream);
}

void jc_reader_wrap_stream_decoder(int64_t o, int64_t inner, int64_t dec) {
  jc_reader_wrap_stream_cs(o, inner, jc_decoder_charset(dec));
}

int64_t jc_baos_to_string_cs(int64_t o, int64_t cs) {
  if (o == 0) jc_throw_null();
  int64_t bytes = jc_baos_toByteArray(o);
  if (bytes == 0) return jc_string_from_utf8("", 0);
  jc_array *a = (jc_array *)(intptr_t)bytes;
  return jc_charset_decode_bytes_obj((const uint8_t *)a->data, a->length, cs);
}

void jc_bi_setCharacterIterator(int64_t o, int64_t iter) {
  if (iter == 0) jc_throw_null();
  jc_bi_setText(o, jc_obj_toString(iter));
}

int32_t jc_urlstreamhandler_getDefaultPort(int64_t o) { (void)o; return -1; }
int64_t jc_urlstreamhandler_toExternalForm(int64_t o, int64_t url) {
  (void)o;
  return jc_url_toExternalForm(url);
}
int32_t jc_urlstreamhandler_equals(int64_t o, int64_t u1, int64_t u2) {
  (void)o;
  return jc_str_equals(jc_url_toExternalForm(u1), jc_url_toExternalForm(u2));
}
int32_t jc_urlstreamhandler_hashCode(int64_t o, int64_t url) {
  (void)o;
  return jc_obj_hashCode(jc_url_toExternalForm(url));
}
int32_t jc_urlstreamhandler_hostsEqual(int64_t o, int64_t u1, int64_t u2) {
  (void)o;
  return jc_urlstreamhandler_equals(o, u1, u2);
}
int32_t jc_urlstreamhandler_sameFile(int64_t o, int64_t u1, int64_t u2) {
  (void)o;
  return jc_str_equals(jc_url_getFile(u1), jc_url_getFile(u2));
}
int64_t jc_urlstreamhandler_getHostAddress(int64_t o, int64_t url) {
  (void)o;
  return jc_url_getHost(url);
}

void jc_str_init_bytes_hibyte_all(int64_t o, int64_t arr, int32_t hibyte) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  jc_str_init_bytes_hibyte(o, arr, hibyte, 0, a->length);
}

void jc_collections_shuffle_plain(int64_t list) {
  if (list == 0) jc_throw_null();
  static uint64_t state = 0x9e3779b97f4a7c15ULL;
  int32_t n = jc_coll_size(list);
  for (int32_t i = n; i > 1; i--) {
    state ^= state << 13; state ^= state >> 7; state ^= state << 17;
    int32_t j = (int32_t)(state % (uint64_t)i);
    int64_t a = jc_list_get(list, i - 1);
    int64_t b = jc_list_get(list, j);
    jc_list_set(list, i - 1, b);
    jc_list_set(list, j, a);
  }
}
