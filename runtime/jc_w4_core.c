/* W4 core helper breadth: Arrays, Collections helpers, StringBuffer/String,
 * UUID, StringJoiner, StringTokenizer, Stack, text/logging/time basics. */
#include "jc.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* --------------------------------------------------------------- helpers */

static int32_t w4_is_array(int64_t o) {
  return o != 0 && jc_class_of(o) != NULL && jc_class_of(o)->kind == JC_KIND_ARRAY;
}

static jc_array *w4_array(int64_t a) {
  if (a == 0) jc_throw_null();
  return (jc_array *)(intptr_t)a;
}


static int32_t w4_array_kind(jc_array *a) {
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

static int64_t w4_elem_get(jc_array *a, int32_t i, int32_t kind) {
  char *p = a->data + (size_t)i * (size_t)a->elem_size;
  switch (kind) {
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

static void w4_elem_set(jc_array *a, int32_t i, int64_t v, int32_t kind) {
  char *p = a->data + (size_t)i * (size_t)a->elem_size;
  switch (kind) {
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

static int32_t w4_is_nan_f(uint32_t u) { float f; memcpy(&f, &u, 4); return isnan(f) ? 1 : 0; }
static int32_t w4_is_nan_d(uint64_t u) { double d; memcpy(&d, &u, 8); return isnan(d) ? 1 : 0; }
static uint32_t w4_canon_f(uint32_t u) { return w4_is_nan_f(u) ? 0x7fc00000u : u; }
static uint64_t w4_canon_d(uint64_t u) { return w4_is_nan_d(u) ? 0x7ff8000000000000ULL : u; }

/* ------------------------------------------------------------ Arrays */

int32_t jc_arrays_equals(int64_t a, int64_t b, int32_t kind) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_array *x = w4_array(a), *y = w4_array(b);
  if (x->length != y->length) return 0;
  for (int32_t i = 0; i < x->length; i++) {
    int64_t va = w4_elem_get(x, i, kind), vb = w4_elem_get(y, i, kind);
    switch (kind) {
      case JC_EL_REF:
        if (!jc_obj_equals(va, vb)) return 0;
        break;
      case JC_EL_FLOAT:
        if (w4_canon_f((uint32_t)va) != w4_canon_f((uint32_t)vb)) return 0;
        break;
      case JC_EL_DOUBLE:
        if (w4_canon_d((uint64_t)va) != w4_canon_d((uint64_t)vb)) return 0;
        break;
      default:
        if (va != vb) return 0;
        break;
    }
  }
  return 1;
}

int32_t jc_arrays_hashCode(int64_t a, int32_t kind) {
  if (a == 0) return 0;
  jc_array *arr = w4_array(a);
  int32_t h = 1;
  for (int32_t i = 0; i < arr->length; i++) {
    int64_t v = w4_elem_get(arr, i, kind);
    int32_t e;
    switch (kind) {
      case JC_EL_REF: e = v == 0 ? 0 : jc_obj_hashCode(v); break;
      case JC_EL_BOOLEAN: e = v ? 1231 : 1237; break;
      case JC_EL_LONG: e = (int32_t)((uint64_t)v ^ ((uint64_t)v >> 32)); break;
      case JC_EL_FLOAT: e = (int32_t)w4_canon_f((uint32_t)v); break;
      case JC_EL_DOUBLE: {
        uint64_t u = w4_canon_d((uint64_t)v);
        e = (int32_t)(u ^ (u >> 32));
        break;
      }
      default: e = (int32_t)v; break;
    }
    h = 31 * h + e;
  }
  return h;
}

static int32_t w4_deep_eq(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  if (!w4_is_array(a) || !w4_is_array(b)) return jc_obj_equals(a, b);
  jc_array *x = w4_array(a), *y = w4_array(b);
  if (x->length != y->length) return 0;
  int32_t kx = w4_array_kind(x), ky = w4_array_kind(y);
  if (kx == JC_EL_REF && ky != JC_EL_REF) return 0;
  if (ky == JC_EL_REF && kx != JC_EL_REF) return 0;
  if (kx != JC_EL_REF) {
    if (kx != ky) return 0;
    for (int32_t i = 0; i < x->length; i++) {
      int64_t va = w4_elem_get(x, i, kx), vb = w4_elem_get(y, i, kx);
      if (kx == JC_EL_FLOAT) {
        if (w4_canon_f((uint32_t)va) != w4_canon_f((uint32_t)vb)) return 0;
      } else if (kx == JC_EL_DOUBLE) {
        if (w4_canon_d((uint64_t)va) != w4_canon_d((uint64_t)vb)) return 0;
      } else if (va != vb) return 0;
    }
    return 1;
  }
  for (int32_t i = 0; i < x->length; i++) {
    if (!w4_deep_eq(w4_elem_get(x, i, JC_EL_REF), w4_elem_get(y, i, JC_EL_REF))) return 0;
  }
  return 1;
}

int32_t jc_arrays_deep_equals(int64_t a, int64_t b) { return w4_deep_eq(a, b); }

static void w4_deep_str_into(int64_t a, int64_t sb, int64_t *seen, int32_t nseen, int32_t depth) {
  if (a == 0) { jc_sb_append_str(sb, jc_string_from_utf8("null", 4)); return; }
  if (!w4_is_array(a)) { jc_sb_append_obj(sb, a); return; }
  if (depth > 64) { jc_sb_append_str(sb, jc_string_from_utf8("[...]", 5)); return; }
  for (int32_t i = 0; i < nseen; i++) {
    if (seen[i] == a) { jc_sb_append_str(sb, jc_string_from_utf8("[...]", 5)); return; }
  }
  if (nseen < 64) seen[nseen++] = a;
  jc_array *arr = w4_array(a);
  int32_t k = w4_array_kind(arr);
  if (k != JC_EL_REF) {
    int64_t s;
    switch (k) {
      case JC_EL_INT: s = jc_arrays_to_string_int(a); break;
      case JC_EL_LONG: s = jc_arrays_to_string_long(a); break;
      case JC_EL_SHORT: s = jc_arrays_to_string_short(a); break;
      case JC_EL_BYTE: s = jc_arrays_to_string_byte(a); break;
      case JC_EL_CHAR: s = jc_arrays_to_string_char(a); break;
      case JC_EL_BOOLEAN: s = jc_arrays_to_string_boolean(a); break;
      case JC_EL_FLOAT: s = jc_arrays_to_string_float(a); break;
      default: s = jc_arrays_to_string_double(a); break;
    }
    jc_sb_append_str(sb, s);
    return;
  }
  jc_sb_append_char(sb, '[');
  for (int32_t i = 0; i < arr->length; i++) {
    if (i > 0) jc_sb_append_str(sb, jc_string_from_utf8(", ", 2));
    int64_t v = w4_elem_get(arr, i, JC_EL_REF);
    if (v != 0 && w4_is_array(v)) {
      /* nested arrays do not share the cycle stack beyond this point */
      w4_deep_str_into(v, sb, seen, nseen, depth + 1);
    } else {
      jc_sb_append_obj(sb, v);
    }
  }
  jc_sb_append_char(sb, ']');
}

int64_t jc_arrays_deep_to_string(int64_t a) {
  int64_t sb = jc_sb_new();
  int64_t seen[64];
  w4_deep_str_into(a, sb, seen, 0, 0);
  return jc_sb_to_string(sb);
}

void jc_arrays_fill_range(void *a, int32_t from, int32_t to, int64_t v, int32_t kind) {
  if (a == NULL) jc_throw_null();
  jc_array *arr = (jc_array *)a;
  if (from > to) {
    char msg[96];
    snprintf(msg, sizeof msg, "fromIndex(%d) > toIndex(%d)", from, to);
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), msg);
  }
  if (from < 0 || to > arr->length) {
    jc_throw_class(jc_class_for_name("java/lang/ArrayIndexOutOfBoundsException"), "range");
  }
  for (int32_t i = from; i < to; i++) w4_elem_set(arr, i, v, kind);
}

static int32_t w4_cmp_prim(int64_t a, int64_t b, int32_t kind) {
  switch (kind) {
    case JC_EL_BYTE: {
      int8_t x = (int8_t)a, y = (int8_t)b;
      return x < y ? -1 : (x > y ? 1 : 0);
    }
    case JC_EL_CHAR: {
      uint16_t x = (uint16_t)a, y = (uint16_t)b;
      return x < y ? -1 : (x > y ? 1 : 0);
    }
    case JC_EL_SHORT: {
      int16_t x = (int16_t)a, y = (int16_t)b;
      return x < y ? -1 : (x > y ? 1 : 0);
    }
    case JC_EL_INT: {
      int32_t x = (int32_t)a, y = (int32_t)b;
      return x < y ? -1 : (x > y ? 1 : 0);
    }
    case JC_EL_LONG: return a < b ? -1 : (a > b ? 1 : 0);
    case JC_EL_FLOAT: return jc_float_compare(a, b);
    case JC_EL_DOUBLE: return jc_double_compare(a, b);
    default: return a < b ? -1 : (a > b ? 1 : 0);
  }
}

int32_t jc_arrays_binary_search(int64_t arr, int32_t from, int32_t to, int64_t key, int64_t cmp, int32_t kind) {
  jc_array *a = w4_array(arr);
  if (from < 0 || to > a->length || from > to) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "fromIndex out of range");
  }
  int32_t lo = from, hi = to - 1;
  while (lo <= hi) {
    int32_t mid = (int32_t)(((uint32_t)lo + (uint32_t)hi) >> 1);
    int64_t mv = w4_elem_get(a, mid, kind);
    int32_t c;
    if (kind == JC_EL_REF) {
      if (cmp != 0) {
        void *fn = jc_itab_lookup(jc_class_of(cmp), jc_class_for_name("java/util/Comparator"),
                                  "compare", "(Ljava/lang/Object;Ljava/lang/Object;)I");
        c = ((int32_t (*)(int64_t, int64_t, int64_t))fn)(cmp, mv, key);
      } else {
        c = jc_natural_compare(mv, key);
      }
    } else if (cmp != 0) {
      c = w4_cmp_prim(mv, key, kind);
    } else {
      c = w4_cmp_prim(mv, key, kind);
    }
    if (c < 0) lo = mid + 1;
    else if (c > 0) hi = mid - 1;
    else return mid;
  }
  return -lo - 1;
}

int32_t jc_arrays_binary_search_all(int64_t arr, int64_t key, int64_t cmp, int32_t kind) {
  jc_array *a = w4_array(arr);
  return jc_arrays_binary_search(arr, 0, a->length, key, cmp, kind);
}

/* ------------------------------------------------------------ Collections */

int32_t jc_collections_addAll(int64_t coll, int64_t arr) {
  if (coll == 0 || arr == 0) jc_throw_null();
  jc_array *a = w4_array(arr);
  int32_t changed = 0;
  for (int32_t i = 0; i < a->length; i++) {
    if (jc_coll_add(coll, w4_elem_get(a, i, JC_EL_REF))) changed = 1;
  }
  return changed;
}

int64_t jc_collections_singleton_set(int64_t v) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/HashSet"));
  jc_hashset_init((int64_t)(intptr_t)o);
  jc_set_add((int64_t)(intptr_t)o, v);
  return jc_collections_unmodifiable_set((int64_t)(intptr_t)o);
}

int64_t jc_collections_singleton_map(int64_t k, int64_t v) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/HashMap"));
  jc_map_init((int64_t)(intptr_t)o);
  jc_map_put((int64_t)(intptr_t)o, k, v);
  return jc_collections_unmodifiable_map((int64_t)(intptr_t)o);
}

int64_t jc_collections_empty_iterator(void) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init((int64_t)(intptr_t)o);
  return jc_list_iterator((int64_t)(intptr_t)o);
}

/* ------------------------------------------------------------ Enum / Class / System */

int64_t jc_enum_valueOf(int64_t cls, int64_t name) {
  if (cls == 0 || name == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  jc_ensure_class(k);
  int32_t n = jc_reflect_enum_constants(k, NULL, 0);
  if (n > 0) {
    int64_t *vals = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)n);
    jc_reflect_enum_constants(k, vals, n);
    for (int32_t i = 0; i < n; i++) {
      if (jc_str_equals(jc_enum_name(vals[i]), name)) return vals[i];
    }
  }
  jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "No enum constant");
  return 0;
}

int64_t jc_class_cast(jc_class *k, int64_t o) {
  if (o == 0) return 0;
  if (jc_instanceof(o, k)) return o;
  jc_throw_class(jc_class_for_name("java/lang/ClassCastException"), "cannot cast object");
  return 0;
}

int64_t jc_class_getCanonicalName(int64_t cls) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (k->kind == JC_KIND_ARRAY) {
    int64_t comp = k->component ? jc_class_getCanonicalName((int64_t)(intptr_t)k->component)
                                : jc_string_from_utf8("", 0);
    int64_t sb = jc_sb_new();
    jc_sb_append_str(sb, comp);
    jc_sb_append_str(sb, jc_string_from_utf8("[]", 2));
    return jc_sb_to_string(sb);
  }
  if (k->kind == JC_KIND_PRIMITIVE) {
    return jc_string_from_utf8(k->name, (int32_t)strlen(k->name));
  }
  const char *n = k->name;
  size_t len = strlen(n);
  char *buf = (char *)GC_MALLOC(len + 1);
  int32_t out = 0;
  for (size_t i = 0; i < len; i++) buf[out++] = (n[i] == '/' || n[i] == '$') ? '.' : n[i];
  return jc_string_from_utf8(buf, out);
}

int32_t jc_system_identityHashCode(int64_t o) {
  if (o == 0) return 0;
  return (int32_t)((uint64_t)o >> 4);
}

int64_t jc_system_lineSeparator(void) {
#ifdef _WIN32
  return jc_string_from_utf8("\r\n", 2);
#else
  return jc_string_from_utf8("\n", 1);
#endif
}

/* ------------------------------------------------------------ Objects / Optional */

int32_t jc_objects_hashCode(int64_t o) { return o == 0 ? 0 : jc_obj_hashCode(o); }

static void w4_check_index_fail(int32_t index, int32_t length) {
  char buf[96];
  snprintf(buf, sizeof buf, "Index %d out of bounds for length %d", index, length);
  jc_throw_class(jc_class_for_name("java/lang/IndexOutOfBoundsException"), buf);
}

int32_t jc_objects_checkIndex(int32_t index, int32_t length) {
  if (length < 0) w4_check_index_fail(index, length);
  if (index < 0 || index >= length) w4_check_index_fail(index, length);
  return index;
}

int32_t jc_objects_checkFromToIndex(int32_t from, int32_t to, int32_t length) {
  if (length < 0) w4_check_index_fail(from, length);
  if (from < 0 || from > to || to > length) w4_check_index_fail(from, length);
  return from;
}

int32_t jc_objects_checkFromIndexSize(int32_t from, int32_t size, int32_t length) {
  if (length < 0) w4_check_index_fail(from, length);
  if (from < 0 || size < 0 || (int64_t)from + (int64_t)size > length) w4_check_index_fail(from, length);
  return from;
}

int64_t jc_function_identity(void) {
  return (int64_t)(intptr_t)jc_alloc(jc_class_for_name("jc/FunctionIdentity"));
}

int64_t jc_optional_map(int64_t o, int64_t fn) {
  if (o == 0) jc_throw_null();
  if (fn == 0) jc_throw_null();
  int64_t v = *(int64_t *)((char *)(intptr_t)o + 8);
  if (v == 0) return jc_optional_empty();
  void *f = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/Function"),
                           "apply", "(Ljava/lang/Object;)Ljava/lang/Object;");
  int64_t r = ((int64_t (*)(int64_t, int64_t))f)(fn, v);
  return jc_optional_of_nullable(r);
}

int64_t jc_optional_filter(int64_t o, int64_t pred) {
  if (o == 0) jc_throw_null();
  if (pred == 0) jc_throw_null();
  int64_t v = *(int64_t *)((char *)(intptr_t)o + 8);
  if (v == 0) return o;
  void *f = jc_itab_lookup(jc_class_of(pred), jc_class_for_name("java/util/function/Predicate"),
                           "test", "(Ljava/lang/Object;)Z");
  int32_t ok = ((int32_t (*)(int64_t, int64_t))f)(pred, v) != 0;
  return ok ? o : jc_optional_empty();
}

/* ------------------------------------------------------------ StringJoiner */

typedef struct jc_sj {
  int64_t delim;
  int64_t prefix;
  int64_t suffix;
  int64_t empty_value;
  int64_t sb;
  int32_t has_value;
  int32_t _pad;
} jc_sj;

static jc_sj *sj_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_sj *s = *(jc_sj **)((char *)(intptr_t)o + 8);
  if (s == NULL) jc_throw_null();
  return s;
}

void jc_sj_init(int64_t o, int64_t delim) {
  if (delim == 0) jc_throw_null();
  jc_sj *s = (jc_sj *)GC_MALLOC(sizeof(jc_sj));
  memset(s, 0, sizeof *s);
  s->delim = delim;
  s->prefix = jc_string_from_utf8("", 0);
  s->suffix = jc_string_from_utf8("", 0);
  s->sb = jc_sb_new();
  *(jc_sj **)((char *)(intptr_t)o + 8) = s;
}

void jc_sj_init3(int64_t o, int64_t delim, int64_t prefix, int64_t suffix) {
  if (delim == 0 || prefix == 0 || suffix == 0) jc_throw_null();
  jc_sj_init(o, delim);
  jc_sj *s = sj_of(o);
  s->prefix = prefix;
  s->suffix = suffix;
}

void jc_sj_add(int64_t o, int64_t seq) {
  jc_sj *s = sj_of(o);
  if (s->has_value) jc_sb_append_str(s->sb, s->delim);
  if (seq == 0) jc_sb_append_str(s->sb, 0);
  else jc_sb_append_obj(s->sb, seq);
  s->has_value = 1;
}

int64_t jc_sj_toString(int64_t o) {
  jc_sj *s = sj_of(o);
  if (!s->has_value && s->empty_value != 0) return s->empty_value;
  int64_t out = jc_sb_new();
  jc_sb_append_str(out, s->prefix);
  if (s->has_value) jc_sb_append_str(out, jc_sb_to_string(s->sb));
  jc_sb_append_str(out, s->suffix);
  return jc_sb_to_string(out);
}

int32_t jc_sj_length(int64_t o) {
  int64_t str = jc_sj_toString(o);
  return jc_str_length(str);
}

void jc_sj_setEmptyValue(int64_t o, int64_t seq) {
  if (seq == 0) jc_throw_null();
  sj_of(o)->empty_value = seq;
}

void jc_sj_merge(int64_t o, int64_t other) {
  jc_sj *b = sj_of(other);
  sj_of(o);
  if (b->has_value) {
    jc_sj_add(o, jc_sb_to_string(b->sb));
  }
}

/* ------------------------------------------------------------ UUID */

#define UUID_OFF_MSB 8
#define UUID_OFF_LSB 16

static int w4_hexval(uint16_t c) {
  if (c >= '0' && c <= '9') return (int)(c - '0');
  if (c >= 'a' && c <= 'f') return (int)(c - 'a' + 10);
  if (c >= 'A' && c <= 'F') return (int)(c - 'A' + 10);
  return -1;
}

void jc_uuid_init(int64_t o, int64_t msb, int64_t lsb) {
  if (o == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)o + UUID_OFF_MSB) = msb;
  *(int64_t *)((char *)(intptr_t)o + UUID_OFF_LSB) = lsb;
}

static int64_t uuid_new(int64_t msb, int64_t lsb) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/UUID"));
  jc_uuid_init((int64_t)(intptr_t)o, msb, lsb);
  return (int64_t)(intptr_t)o;
}

int64_t jc_uuid_random(void) {
  uint8_t b[16];
  memset(b, 0, sizeof b);
  int ok = 0;
#ifndef _WIN32
  FILE *f = fopen("/dev/urandom", "rb");
  if (f != NULL) {
    ok = fread(b, 1, sizeof b, f) == sizeof b;
    fclose(f);
  }
#endif
  if (!ok) {
    static uint64_t state;
    if (state == 0) state = (uint64_t)time(NULL) ^ ((uint64_t)clock() << 32) ^ 0x9e3779b97f4a7c15ULL;
    for (int i = 0; i < 16; i++) {
      state ^= state << 13; state ^= state >> 7; state ^= state << 17;
      b[i] = (uint8_t)(state >> 24);
    }
  }
  uint64_t msb = 0, lsb = 0;
  for (int i = 0; i < 8; i++) msb = (msb << 8) | b[i];
  for (int i = 8; i < 16; i++) lsb = (lsb << 8) | b[i];
  msb = (msb & 0xFFFFFFFFFFFF0FFFULL) | 0x0000000000004000ULL;
  lsb = (lsb & 0x3FFFFFFFFFFFFFFFULL) | 0x8000000000000000ULL;
  return uuid_new((int64_t)msb, (int64_t)lsb);
}

int64_t jc_uuid_fromString(int64_t s) {
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  if (str->length != 36 || str->chars[8] != '-' || str->chars[13] != '-' ||
      str->chars[18] != '-' || str->chars[23] != '-') {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "Invalid UUID string");
    return 0;
  }
  uint64_t msb = 0, lsb = 0;
  int ni = 0;
  for (int32_t i = 0; i < 36; i++) {
    if (str->chars[i] == '-') continue;
    int v = w4_hexval(str->chars[i]);
    if (v < 0 || ni >= 32) {
      jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "Invalid UUID string");
      return 0;
    }
    if (ni < 16) msb = (msb << 4) | (uint64_t)v;
    else lsb = (lsb << 4) | (uint64_t)v;
    ni++;
  }
  return uuid_new((int64_t)msb, (int64_t)lsb);
}

int64_t jc_uuid_getMost(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + UUID_OFF_MSB);
}
int64_t jc_uuid_getLeast(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + UUID_OFF_LSB);
}

int64_t jc_uuid_toString(int64_t o) {
  if (o == 0) jc_throw_null();
  uint64_t msb = (uint64_t)*(int64_t *)((char *)(intptr_t)o + UUID_OFF_MSB);
  uint64_t lsb = (uint64_t)*(int64_t *)((char *)(intptr_t)o + UUID_OFF_LSB);
  static const char *hex = "0123456789abcdef";
  char buf[37];
  int p = 0;
  for (int i = 60; i >= 32; i -= 4) buf[p++] = hex[(msb >> i) & 0xf];
  buf[p++] = '-';
  for (int i = 28; i >= 16; i -= 4) buf[p++] = hex[(msb >> i) & 0xf];
  buf[p++] = '-';
  for (int i = 12; i >= 0; i -= 4) buf[p++] = hex[(msb >> i) & 0xf];
  buf[p++] = '-';
  for (int i = 60; i >= 48; i -= 4) buf[p++] = hex[(lsb >> i) & 0xf];
  buf[p++] = '-';
  for (int i = 44; i >= 0; i -= 4) buf[p++] = hex[(lsb >> i) & 0xf];
  buf[p] = 0;
  return jc_string_from_utf8(buf, p);
}

int32_t jc_uuid_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  if (strcmp(jc_class_of(a)->name, "java/util/UUID") != 0 ||
      strcmp(jc_class_of(b)->name, "java/util/UUID") != 0) return 0;
  return jc_uuid_getMost(a) == jc_uuid_getMost(b) && jc_uuid_getLeast(a) == jc_uuid_getLeast(b);
}

int32_t jc_uuid_hashCode(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t m = jc_uuid_getMost(o), l = jc_uuid_getLeast(o);
  return (int32_t)((m ^ (int32_t)((uint64_t)m >> 32)) ^ (l ^ (int32_t)((uint64_t)l >> 32)));
}

int32_t jc_uuid_compareTo(int64_t a, int64_t b) {
  if (a == 0 || b == 0) jc_throw_null();
  int64_t am = jc_uuid_getMost(a), bm = jc_uuid_getMost(b);
  if (am != bm) return am < bm ? -1 : 1;
  int64_t al = jc_uuid_getLeast(a), bl = jc_uuid_getLeast(b);
  if (al != bl) return al < bl ? -1 : 1;
  return 0;
}

int32_t jc_uuid_version(int64_t o) { return (int32_t)(((uint64_t)jc_uuid_getMost(o) >> 12) & 0xf); }
int32_t jc_uuid_variant(int64_t o) {
  uint64_t l = (uint64_t)jc_uuid_getLeast(o);
  if ((l & 0x8000000000000000ULL) == 0) return 0;
  if ((l & 0x4000000000000000ULL) == 0) return 2;
  if ((l & 0x2000000000000000ULL) == 0) return 6;
  return 7;
}

/* ------------------------------------------------------------ StringTokenizer */

typedef struct jc_tok {
  int64_t str;
  int64_t delim;
  int32_t pos;
  int32_t ret_delims;
} jc_tok;

static jc_tok *tok_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_tok *t = *(jc_tok **)((char *)(intptr_t)o + 8);
  if (t == NULL) jc_throw_null();
  return t;
}

void jc_stringtokenizer_init(int64_t o, int64_t str, int64_t delim, int32_t ret) {
  if (str == 0) jc_throw_null();
  if (delim == 0) delim = jc_string_from_utf8(" \t\n\r\f", 6);
  jc_tok *t = (jc_tok *)GC_MALLOC(sizeof(jc_tok));
  t->str = str;
  t->delim = delim;
  t->pos = 0;
  t->ret_delims = ret != 0;
  *(jc_tok **)((char *)(intptr_t)o + 8) = t;
}

static int32_t tok_is_delim(jc_tok *t, uint16_t c) {
  jc_string *d = (jc_string *)(intptr_t)t->delim;
  for (int32_t i = 0; i < d->length; i++) if (d->chars[i] == c) return 1;
  return 0;
}

static int32_t tok_has_more(jc_tok *t) {
  jc_string *s = (jc_string *)(intptr_t)t->str;
  if (t->ret_delims) return t->pos < s->length;
  while (t->pos < s->length && tok_is_delim(t, s->chars[t->pos])) t->pos++;
  return t->pos < s->length;
}

int32_t jc_stringtokenizer_hasMoreTokens(int64_t o) { return tok_has_more(tok_of(o)); }

static int64_t tok_next(jc_tok *t) {
  jc_string *s = (jc_string *)(intptr_t)t->str;
  if (!tok_has_more(t)) {
    jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "No more tokens");
    return 0;
  }
  int32_t start = t->pos;
  if (t->ret_delims && tok_is_delim(t, s->chars[t->pos])) {
    t->pos++;
    return jc_str_substring(t->str, start, start + 1);
  }
  while (t->pos < s->length && !tok_is_delim(t, s->chars[t->pos])) t->pos++;
  return jc_str_substring(t->str, start, t->pos);
}

int64_t jc_stringtokenizer_nextToken(int64_t o) { return tok_next(tok_of(o)); }

int64_t jc_stringtokenizer_nextTokenDelim(int64_t o, int64_t delim) {
  jc_tok *t = tok_of(o);
  if (delim == 0) delim = jc_string_from_utf8("", 0);
  t->delim = delim;
  return tok_next(t);
}

int32_t jc_stringtokenizer_countTokens(int64_t o) {
  jc_tok *t = tok_of(o);
  jc_tok copy = *t;
  int32_t n = 0;
  jc_string *s = (jc_string *)(intptr_t)copy.str;
  while (1) {
    if (!tok_has_more(&copy)) break;
    if (copy.ret_delims && tok_is_delim(&copy, s->chars[copy.pos])) {
      copy.pos++;
    } else {
      while (copy.pos < s->length && !tok_is_delim(&copy, s->chars[copy.pos])) copy.pos++;
    }
    n++;
  }
  return n;
}

/* ------------------------------------------------------------ Stack */

int64_t jc_stack_push(int64_t li, int64_t v) {
  if (li == 0) jc_throw_null();
  jc_list_add(li, v);
  return v;
}

static void stack_empty_error(void) {
  jc_throw_class(jc_class_for_name("java/util/EmptyStackException"), "empty stack");
}

int64_t jc_stack_pop(int64_t li) {
  if (li == 0) jc_throw_null();
  int32_t n = jc_list_size(li);
  if (n <= 0) { stack_empty_error(); return 0; }
  return jc_list_remove_at(li, n - 1);
}

int64_t jc_stack_peek(int64_t li) {
  if (li == 0) jc_throw_null();
  int32_t n = jc_list_size(li);
  if (n <= 0) { stack_empty_error(); return 0; }
  return jc_list_get(li, n - 1);
}

int32_t jc_stack_empty(int64_t li) { return jc_list_isEmpty(li); }

int32_t jc_stack_search(int64_t li, int64_t v) {
  if (li == 0) jc_throw_null();
  int32_t n = jc_list_size(li);
  for (int32_t i = n - 1; i >= 0; i--) {
    if (jc_obj_equals(jc_list_get(li, i), v)) return n - i;
  }
  return -1;
}

/* ------------------------------------------------------- String / StringBuilder */

static void w4_throw_sioobe(const char *msg) {
  jc_throw_class(jc_class_for_name("java/lang/StringIndexOutOfBoundsException"), msg);
}

void jc_str_getChars(int64_t s, int32_t srcBegin, int32_t srcEnd, int64_t dst, int32_t dstBegin) {
  if (s == 0 || dst == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  jc_array *a = (jc_array *)(intptr_t)dst;
  if (srcBegin < 0 || srcEnd > str->length || srcBegin > srcEnd) w4_throw_sioobe("range");
  int32_t n = srcEnd - srcBegin;
  if (dstBegin < 0 || dstBegin > a->length - n) w4_throw_sioobe("range");
  uint16_t *out = (uint16_t *)a->data;
  for (int32_t i = 0; i < n; i++) out[dstBegin + i] = str->chars[srcBegin + i];
}

static uint16_t w4_cp_high(int32_t ch) { return (uint16_t)(0xD800 + ((ch - 0x10000) >> 10)); }
static uint16_t w4_cp_low(int32_t ch) { return (uint16_t)(0xDC00 + ((ch - 0x10000) & 0x3FF)); }

int32_t jc_str_lastIndexOf_char_from(int64_t s, int32_t ch, int32_t from) {
  if (s == 0) jc_throw_null();
  if (ch < 0 || ch > 0x10FFFF || from < 0) return -1;
  jc_string *str = (jc_string *)(intptr_t)s;
  if (ch >= 0x10000) {
    uint16_t hi = w4_cp_high(ch), lo = w4_cp_low(ch);
    int32_t start = str->length - 2;
    if (from < start) start = from;
    for (int32_t i = start; i >= 0; i--) {
      if (str->chars[i] == hi && str->chars[i + 1] == lo) return i;
    }
    return -1;
  }
  uint16_t c = (uint16_t)ch;
  int32_t start = str->length - 1;
  if (from < start) start = from;
  for (int32_t i = start; i >= 0; i--) if (str->chars[i] == c) return i;
  return -1;
}

int32_t jc_str_lastIndexOf_str_from(int64_t s, int64_t sub, int32_t from) {
  if (s == 0 || sub == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  jc_string *t = (jc_string *)(intptr_t)sub;
  if (t->length == 0) return from < 0 ? -1 : (from > str->length ? str->length : from);
  if (from < 0) return -1;
  int32_t start = str->length - t->length;
  if (from < start) start = from;
  for (int32_t i = start; i >= 0; i--) {
    int32_t j = 0;
    while (j < t->length && str->chars[i + j] == t->chars[j]) j++;
    if (j == t->length) return i;
  }
  return -1;
}

static int32_t w4_case_equal(uint16_t a, uint16_t b) {
  if (a == b) return 1;
  uint32_t ua = jc_unicode_upper(a), ub = jc_unicode_upper(b);
  if (ua == ub) return 1;
  return jc_unicode_lower(ua) == jc_unicode_lower(ub);
}

static int32_t w4_region_same(jc_string *x, int32_t toff, jc_string *y, int32_t ooff, int32_t len, int32_t ignore) {
  if (toff < 0 || ooff < 0 || len < 0 || toff > x->length - len || ooff > y->length - len) return 0;
  for (int32_t i = 0; i < len; i++) {
    uint16_t a = x->chars[toff + i], b = y->chars[ooff + i];
    if (a == b) continue;
    if (ignore && w4_case_equal(a, b)) continue;
    return 0;
  }
  return 1;
}

int32_t jc_str_regionMatches(int64_t s, int32_t ignore, int32_t toff, int64_t other, int32_t ooff, int32_t len) {
  if (s == 0 || other == 0) jc_throw_null();
  return w4_region_same((jc_string *)(intptr_t)s, toff, (jc_string *)(intptr_t)other, ooff, len, ignore);
}

int32_t jc_str_regionMatches_plain(int64_t s, int32_t toff, int64_t other, int32_t ooff, int32_t len) {
  return jc_str_regionMatches(s, 0, toff, other, ooff, len);
}

int32_t jc_str_codePointCount(int64_t s, int32_t begin, int32_t end) {
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  if (begin < 0 || end > str->length || begin > end) jc_throw_aioobe();
  int32_t n = 0;
  for (int32_t i = begin; i < end;) {
    uint16_t c = str->chars[i++];
    if (c >= 0xD800 && c <= 0xDBFF && i < end) {
      uint16_t d = str->chars[i];
      if (d >= 0xDC00 && d <= 0xDFFF) i++;
    }
    n++;
  }
  return n;
}

int32_t jc_str_compareToIgnoreCase(int64_t a, int64_t b) {
  if (a == 0 || b == 0) jc_throw_null();
  jc_string *x = (jc_string *)(intptr_t)a, *y = (jc_string *)(intptr_t)b;
  int32_t n = x->length < y->length ? x->length : y->length;
  for (int32_t i = 0; i < n; i++) {
    uint16_t ca = x->chars[i], cb = y->chars[i];
    if (ca != cb && !w4_case_equal(ca, cb)) {
      uint32_t ua = jc_unicode_upper(ca), ub = jc_unicode_upper(cb);
      if (ua == ub) continue;
      ua = jc_unicode_lower(ua);
      ub = jc_unicode_lower(ub);
      if (ua != ub) return (int32_t)ua - (int32_t)ub;
    }
  }
  return x->length - y->length;
}

static void w4_sb_reserve(jc_sb *b, int32_t extra) {
  if (b->len + extra + 1 <= b->cap) return;
  int32_t cap = b->cap ? b->cap : 16;
  while (cap < b->len + extra + 1) cap *= 2;
  uint16_t *data = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)cap);
  if (b->data && b->len) memcpy(data, b->data, sizeof(uint16_t) * (size_t)b->len);
  b->data = data;
  b->cap = cap;
}

static jc_sb *w4_sb(int64_t o) {
  if (o == 0) jc_throw_null();
  return (jc_sb *)(intptr_t)o;
}

static void w4_sb_check(jc_sb *b, int32_t at, int32_t max) {
  if (at < 0 || at > max) {
    jc_throw_class(jc_class_for_name("java/lang/StringIndexOutOfBoundsException"), "index");
  }
}

static void w4_sb_check_offset(jc_sb *b, int32_t at) {
  if (at < 0 || at > b->len) jc_throw_sioobe_range(at, b->len, b->len);
}

void jc_sb_init_seq(int64_t o, int64_t seq) {
  if (seq == 0) jc_throw_null();
  jc_sb_init(o);
  jc_sb_append_seq(o, seq);
}

static uint16_t *w4_seq_copy(int64_t seq, int32_t *lenOut) {
  if (seq == 0) {
    *lenOut = 4;
    uint16_t *buf = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * 5);
    buf[0] = 'n'; buf[1] = 'u'; buf[2] = 'l'; buf[3] = 'l'; buf[4] = 0;
    return buf;
  }
  jc_class *k = jc_class_of(seq);
  const char *name = k ? k->name : "";
  if (strcmp(name, "java/lang/String") == 0) {
    jc_string *s = (jc_string *)(intptr_t)seq;
    *lenOut = s->length;
    uint16_t *buf = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(s->length + 1));
    if (s->length > 0) memcpy(buf, s->chars, sizeof(uint16_t) * (size_t)s->length);
    buf[s->length] = 0;
    return buf;
  }
  if (strcmp(name, "java/lang/StringBuilder") == 0 || strcmp(name, "java/lang/StringBuffer") == 0) {
    jc_sb *s = (jc_sb *)(intptr_t)seq;
    *lenOut = s->len;
    uint16_t *buf = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(s->len + 1));
    if (s->len > 0) memcpy(buf, s->data, sizeof(uint16_t) * (size_t)s->len);
    buf[s->len] = 0;
    return buf;
  }
  void *lf = jc_itab_lookup_opt(k, jc_class_for_name("java/lang/CharSequence"), "length", "()I");
  if (lf != NULL) {
    int32_t n = ((int32_t (*)(int64_t))lf)(seq);
    uint16_t *buf = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(n + 1));
    void *cf = jc_itab_lookup_opt(k, jc_class_for_name("java/lang/CharSequence"), "charAt", "(I)C");
    for (int32_t i = 0; i < n && cf != NULL; i++) {
      buf[i] = (uint16_t)((int32_t (*)(int64_t, int32_t))cf)(seq, i);
    }
    buf[n] = 0;
    *lenOut = n;
    return buf;
  }
  int64_t s = jc_obj_toString(seq);
  return w4_seq_copy(s, lenOut);
}

void jc_sb_append_seq_range(int64_t o, int64_t seq, int32_t start, int32_t end) {
  jc_sb *b = w4_sb(o);
  int32_t n;
  uint16_t *buf = w4_seq_copy(seq, &n);
  if (start < 0 || end > n || start > end) jc_throw_aioobe();
  int32_t len = end - start;
  w4_sb_reserve(b, len);
  if (len > 0) memcpy(b->data + b->len, buf + start, sizeof(uint16_t) * (size_t)len);
  b->len += len;
  b->data[b->len] = 0;
}

void jc_sb_append_code_point(int64_t o, int32_t cp) {
  if (cp < 0 || cp > 0x10FFFF) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "codePoint");
  }
  if (cp < 0x10000) {
    jc_sb_append_char(o, cp);
  } else {
    cp -= 0x10000;
    jc_sb_append_char(o, 0xD800 + (cp >> 10));
    jc_sb_append_char(o, 0xDC00 + (cp & 0x3FF));
  }
}

void jc_sb_get_chars(int64_t o, int32_t begin, int32_t end, int64_t dst, int32_t dstBegin) {
  jc_sb *b = w4_sb(o);
  if (dst == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)dst;
  if (begin < 0 || end > b->len || begin > end) {
    jc_throw_class(jc_class_for_name("java/lang/IndexOutOfBoundsException"), "range");
  }
  int32_t n = end - begin;
  if (dstBegin < 0 || dstBegin > a->length - n) {
    jc_throw_class(jc_class_for_name("java/lang/IndexOutOfBoundsException"), "range");
  }
  uint16_t *out = (uint16_t *)a->data;
  for (int32_t i = 0; i < n; i++) out[dstBegin + i] = b->data[begin + i];
}

int32_t jc_sb_code_point_before(int64_t o, int32_t idx) {
  jc_sb *b = w4_sb(o);
  w4_sb_check(b, idx - 1, b->len - 1);
  uint16_t c = b->data[idx - 1];
  if (c >= 0xDC00 && c <= 0xDFFF && idx >= 2) {
    uint16_t hi = b->data[idx - 2];
    if (hi >= 0xD800 && hi <= 0xDBFF) return 0x10000 + ((hi - 0xD800) << 10) + (c - 0xDC00);
  }
  return c;
}

int32_t jc_sb_code_point_count(int64_t o, int32_t begin, int32_t end) {
  jc_sb *b = w4_sb(o);
  if (begin < 0 || end > b->len || begin > end) jc_throw_aioobe();
  int32_t n = 0;
  for (int32_t i = begin; i < end;) {
    uint16_t c = b->data[i++];
    if (c >= 0xD800 && c <= 0xDBFF && i < end) {
      uint16_t d = b->data[i];
      if (d >= 0xDC00 && d <= 0xDFFF) i++;
    }
    n++;
  }
  return n;
}

int32_t jc_sb_offset_by_code_points(int64_t o, int32_t idx, int32_t offset) {
  jc_sb *b = w4_sb(o);
  if (idx < 0 || idx > b->len) {
    jc_throw_class(jc_class_for_name("java/lang/IndexOutOfBoundsException"), "index");
  }
  int32_t x = idx;
  if (offset >= 0) {
    int32_t i;
    for (i = 0; x < b->len && i < offset; i++) {
      uint16_t c = b->data[x++];
      if (c >= 0xD800 && c <= 0xDBFF && x < b->len) {
        uint16_t d = b->data[x];
        if (d >= 0xDC00 && d <= 0xDFFF) x++;
      }
    }
    if (i < offset) {
      jc_throw_class(jc_class_for_name("java/lang/IndexOutOfBoundsException"), "offset");
    }
  } else {
    int32_t i;
    for (i = offset; x > 0 && i < 0; i++) {
      uint16_t c = b->data[--x];
      if (c >= 0xDC00 && c <= 0xDFFF && x > 0) {
        uint16_t h = b->data[x - 1];
        if (h >= 0xD800 && h <= 0xDBFF) x--;
      }
    }
    if (i < 0) {
      jc_throw_class(jc_class_for_name("java/lang/IndexOutOfBoundsException"), "offset");
    }
  }
  return x;
}

int32_t jc_sb_index_of_char(int64_t o, int32_t ch, int32_t from) {
  jc_sb *b = w4_sb(o);
  if (ch < 0 || ch > 0x10FFFF) return -1;
  if (from < 0) from = 0;
  if (ch >= 0x10000) {
    uint16_t hi = w4_cp_high(ch), lo = w4_cp_low(ch);
    for (int32_t i = from; i + 1 < b->len; i++) {
      if (b->data[i] == hi && b->data[i + 1] == lo) return i;
    }
    return -1;
  }
  for (int32_t i = from; i < b->len; i++) if (b->data[i] == (uint16_t)ch) return i;
  return -1;
}

int32_t jc_sb_last_index_of_char(int64_t o, int32_t ch, int32_t from) {
  jc_sb *b = w4_sb(o);
  if (ch < 0 || ch > 0x10FFFF || from < 0) return -1;
  if (ch >= 0x10000) {
    uint16_t hi = w4_cp_high(ch), lo = w4_cp_low(ch);
    int32_t start = b->len - 2;
    if (from < start) start = from;
    for (int32_t i = start; i >= 0; i--) {
      if (b->data[i] == hi && b->data[i + 1] == lo) return i;
    }
    return -1;
  }
  int32_t start = b->len - 1;
  if (from < start) start = from;
  for (int32_t i = start; i >= 0; i--) if (b->data[i] == (uint16_t)ch) return i;
  return -1;
}

int32_t jc_sb_last_index_of_str_from(int64_t o, int64_t s, int32_t from) {
  jc_sb *b = w4_sb(o);
  if (s == 0) return -1;
  jc_string *t = (jc_string *)(intptr_t)s;
  if (t->length == 0) return from < 0 ? -1 : (from > b->len ? b->len : from);
  if (from < 0) return -1;
  int32_t start = b->len - t->length;
  if (from < start) start = from;
  for (int32_t i = start; i >= 0; i--) {
    int32_t j = 0;
    while (j < t->length && b->data[i + j] == t->chars[j]) j++;
    if (j == t->length) return i;
  }
  return -1;
}

void jc_sb_insert_chars(int64_t o, int32_t at, int64_t arr, int32_t off, int32_t len) {
  jc_sb *b = w4_sb(o);
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  w4_sb_check_offset(b, at);
  w4_sb_reserve(b, len);
  if (len > 0) {
    memmove(b->data + at + len, b->data + at, sizeof(uint16_t) * (size_t)(b->len - at));
    memcpy(b->data + at, (uint16_t *)a->data + off, sizeof(uint16_t) * (size_t)len);
    b->len += len;
    b->data[b->len] = 0;
  }
}

void jc_sb_insert_seq(int64_t o, int32_t at, int64_t seq) {
  jc_sb *b = w4_sb(o);
  w4_sb_check_offset(b, at);
  int32_t n;
  uint16_t *buf = w4_seq_copy(seq, &n);
  jc_sb *tmp = (jc_sb *)GC_MALLOC(sizeof(jc_sb));
  memset(tmp, 0, sizeof *tmp);
  tmp->klass = b->klass;
  tmp->data = buf;
  tmp->len = n;
  tmp->cap = n + 1;
  /* insert via temporary string */
  (void)tmp;
  w4_sb_reserve(b, n);
  memmove(b->data + at + n, b->data + at, sizeof(uint16_t) * (size_t)(b->len - at));
  if (n > 0) memcpy(b->data + at, buf, sizeof(uint16_t) * (size_t)n);
  b->len += n;
  b->data[b->len] = 0;
}

void jc_sb_insert_seq_range(int64_t o, int32_t at, int64_t seq, int32_t start, int32_t end) {
  jc_sb *b = w4_sb(o);
  w4_sb_check_offset(b, at);
  int32_t n;
  uint16_t *buf = w4_seq_copy(seq, &n);
  if (start < 0 || end > n || start > end) jc_throw_aioobe();
  int32_t len = end - start;
  w4_sb_reserve(b, len);
  memmove(b->data + at + len, b->data + at, sizeof(uint16_t) * (size_t)(b->len - at));
  if (len > 0) memcpy(b->data + at, buf + start, sizeof(uint16_t) * (size_t)len);
  b->len += len;
  b->data[b->len] = 0;
}

void jc_sb_insert_bool(int64_t o, int32_t at, int32_t v) {
  jc_sb_insert_str(o, at, jc_bool_to_string(v));
}
void jc_sb_insert_float(int64_t o, int32_t at, int64_t bits) {
  jc_sb_insert_str(o, at, jc_float_to_string(bits));
}
void jc_sb_insert_double(int64_t o, int32_t at, int64_t bits) {
  jc_sb_insert_str(o, at, jc_double_to_string(bits));
}

int32_t jc_sb_compareTo(int64_t a, int64_t b) {
  if (a == 0 || b == 0) jc_throw_null();
  int64_t sa = jc_sb_to_string(a), sb = jc_sb_to_string(b);
  return jc_str_compareTo(sa, sb);
}

int64_t jc_sb_chars(int64_t o) { return jc_str_chars(jc_sb_to_string(o)); }
int64_t jc_sb_code_points(int64_t o) { return jc_str_code_points(jc_sb_to_string(o)); }

/* ------------------------------------------------------------ java.io */

void jc_chararray_reader_init(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  int64_t s = jc_string_from_chars_range(arr, off, len);
  jc_reader_init(o, s);
}

/* ------------------------------------------------------------ java.text */

#define PP_INDEX_OFF 8
#define PP_ERROR_OFF 16

void jc_parse_position_init(int64_t o, int32_t index) {
  if (o == 0) jc_throw_null();
  *(int32_t *)((char *)(intptr_t)o + PP_INDEX_OFF) = index;
  *(int32_t *)((char *)(intptr_t)o + PP_ERROR_OFF) = -1;
}

int32_t jc_parse_position_getIndex(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + PP_INDEX_OFF);
}
void jc_parse_position_setIndex(int64_t o, int32_t i) {
  if (o == 0) jc_throw_null();
  *(int32_t *)((char *)(intptr_t)o + PP_INDEX_OFF) = i;
}
int32_t jc_parse_position_getErrorIndex(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + PP_ERROR_OFF);
}
void jc_parse_position_setErrorIndex(int64_t o, int32_t i) {
  if (o == 0) jc_throw_null();
  *(int32_t *)((char *)(intptr_t)o + PP_ERROR_OFF) = i;
}
int64_t jc_parse_position_toString(int64_t o) {
  if (o == 0) jc_throw_null();
  char buf[96];
  snprintf(buf, sizeof buf, "java.text.ParsePosition[index=%d,errorIndex=%d]",
           jc_parse_position_getIndex(o), jc_parse_position_getErrorIndex(o));
  return jc_string_from_utf8(buf, (int32_t)strlen(buf));
}

#define PE_OFFSET 40

void jc_parse_exception_init(int64_t o, int64_t msg, int32_t off) {
  if (o == 0) jc_throw_null();
  jc_throwable_init(o, msg);
  *(int32_t *)((char *)(intptr_t)o + PE_OFFSET) = off;
}

int32_t jc_parse_exception_getErrorOffset(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + PE_OFFSET);
}

/* ------------------------------------------------------------ logging */

typedef struct jc_level {
  int64_t name;
  int32_t value;
  int64_t rbname;
} jc_level;

static const char *w4_level_names[9] = {
  "OFF", "SEVERE", "WARNING", "INFO", "CONFIG", "FINE", "FINER", "FINEST", "ALL"
};
static const int32_t w4_level_values[9] = {
  2147483647, 1000, 900, 800, 700, 500, 400, 300, -2147483648
};

static jc_level *level_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_level *l = *(jc_level **)((char *)(intptr_t)o + 8);
  if (l == NULL) jc_throw_null();
  return l;
}

void jc_level_init(int64_t o, int64_t name, int32_t value) {
  if (o == 0 || name == 0) jc_throw_null();
  jc_level *l = (jc_level *)GC_MALLOC(sizeof(jc_level));
  l->name = name;
  l->value = value;
  l->rbname = 0;
  *(jc_level **)((char *)(intptr_t)o + 8) = l;
}

void jc_level_init3(int64_t o, int64_t name, int32_t value, int64_t rbname) {
  jc_level_init(o, name, value);
  level_of(o)->rbname = rbname;
}

int64_t jc_level_const(int32_t idx) {
  static int64_t cache[9];
  if (idx < 0 || idx > 8) idx = 3;
  if (cache[idx] == 0) {
    int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/logging/Level"));
    jc_level **slot = (jc_level **)((char *)(intptr_t)o + 8);
    jc_level *l = (jc_level *)GC_MALLOC(sizeof(jc_level));
    l->name = jc_string_from_utf8(w4_level_names[idx], (int32_t)strlen(w4_level_names[idx]));
    l->value = w4_level_values[idx];
    l->rbname = 0;
    *slot = l;
    cache[idx] = o;
  }
  return cache[idx];
}

int64_t jc_level_getName(int64_t o) { return level_of(o)->name; }
int64_t jc_level_getLocalizedName(int64_t o) { return level_of(o)->name; }
int64_t jc_level_getResourceBundleName(int64_t o) { return level_of(o)->rbname; }
int32_t jc_level_intValue(int64_t o) { return level_of(o)->value; }
int64_t jc_level_toString(int64_t o) { return level_of(o)->name; }
int32_t jc_level_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  if (strcmp(jc_class_of(a)->name, "java/util/logging/Level") != 0 ||
      strcmp(jc_class_of(b)->name, "java/util/logging/Level") != 0) return 0;
  jc_level *x = level_of(a), *y = level_of(b);
  return x->value == y->value && jc_str_equals(x->name, y->name);
}
int32_t jc_level_hashCode(int64_t o) { return level_of(o)->value; }
int32_t jc_level_compareTo(int64_t a, int64_t b) {
  int32_t x = level_of(a)->value, y = level_of(b)->value;
  return x < y ? -1 : (x > y ? 1 : 0);
}

int64_t jc_level_parse(int64_t s) {
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  for (int i = 0; i < 9; i++) {
    int64_t nm = jc_string_from_utf8(w4_level_names[i], (int32_t)strlen(w4_level_names[i]));
    if (jc_str_equals(s, nm)) return jc_level_const(i);
  }
  int ok = str->length > 0;
  int64_t val = 0;
  for (int32_t i = 0; i < str->length; i++) {
    if (str->chars[i] < '0' || str->chars[i] > '9') { ok = 0; break; }
    val = val * 10 + (str->chars[i] - '0');
    if (val > 2147483647LL) { ok = 0; break; }
  }
  if (!ok) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "Bad level");
    return 0;
  }
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/logging/Level"));
  jc_level_init(o, s, (int32_t)val);
  return o;
}

typedef struct jc_logger {
  int64_t name;
  int64_t level;
  int64_t parent;
  int32_t use_parent;
  int32_t _pad;
} jc_logger;

static jc_logger *logger_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_logger *l = *(jc_logger **)((char *)(intptr_t)o + 8);
  if (l == NULL) jc_throw_null();
  return l;
}

typedef struct jc_logger_entry {
  int64_t name;
  int64_t logger;
} jc_logger_entry;
static jc_logger_entry g_loggers[128];
static int32_t g_logger_count;
static int64_t g_root_logger;

static int64_t logger_new_internal(int64_t name, int64_t parent) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/logging/Logger"));
  jc_logger *l = (jc_logger *)GC_MALLOC(sizeof(jc_logger));
  memset(l, 0, sizeof *l);
  l->name = name;
  l->level = 0;
  l->parent = parent;
  l->use_parent = 1;
  *(jc_logger **)((char *)(intptr_t)o + 8) = l;
  return o;
}

static int64_t logger_root(void) {
  if (g_root_logger == 0) {
    g_root_logger = logger_new_internal(jc_string_from_utf8("", 0), 0);
  }
  return g_root_logger;
}

int64_t jc_logger_getLogger(int64_t name) {
  if (name == 0) jc_throw_null();
  for (int32_t i = 0; i < g_logger_count; i++) {
    if (jc_str_equals(g_loggers[i].name, name)) return g_loggers[i].logger;
  }
  int64_t o = logger_new_internal(name, logger_root());
  if (g_logger_count < 128) {
    g_loggers[g_logger_count].name = name;
    g_loggers[g_logger_count].logger = o;
    g_logger_count++;
  }
  return o;
}

int64_t jc_logger_getLogger2(int64_t name, int64_t rb) {
  (void)rb;
  return jc_logger_getLogger(name);
}

int64_t jc_logger_anonymous(int64_t rb) {
  (void)rb;
  return logger_new_internal(0, logger_root());
}

int64_t jc_logger_global(void) { return jc_logger_getLogger(jc_string_from_utf8("global", 6)); }
int64_t jc_logger_getName(int64_t o) { return logger_of(o)->name; }
int64_t jc_logger_getLevel(int64_t o) { return logger_of(o)->level; }
void jc_logger_setLevel(int64_t o, int64_t lv) { logger_of(o)->level = lv; }
int64_t jc_logger_getParent(int64_t o) { return logger_of(o)->parent; }
void jc_logger_setParent(int64_t o, int64_t p) { logger_of(o)->parent = p; }
int32_t jc_logger_getUseParentHandlers(int64_t o) { return logger_of(o)->use_parent; }
void jc_logger_setUseParentHandlers(int64_t o, int32_t v) { logger_of(o)->use_parent = v != 0; }

int32_t jc_logger_isLoggable(int64_t o, int64_t lv) {
  if (lv == 0) return 0;
  jc_logger *l = logger_of(o);
  int32_t threshold;
  if (l->level != 0) threshold = level_of(l->level)->value;
  else threshold = 800; /* INFO */
  return level_of(lv)->value >= threshold;
}

static void w4_utf8_put(char *out, size_t cap, size_t *n, int64_t s) {
  if (s == 0) return;
  jc_string *str = (jc_string *)(intptr_t)s;
  for (int32_t i = 0; i < str->length && *n + 4 < cap; i++) {
    uint32_t c = str->chars[i];
    if (c < 0x80) out[(*n)++] = (char)c;
    else if (c < 0x800) {
      out[(*n)++] = (char)(0xC0 | (c >> 6));
      out[(*n)++] = (char)(0x80 | (c & 0x3F));
    } else {
      out[(*n)++] = (char)(0xE0 | (c >> 12));
      out[(*n)++] = (char)(0x80 | ((c >> 6) & 0x3F));
      out[(*n)++] = (char)(0x80 | (c & 0x3F));
    }
  }
  out[*n] = 0;
}

static int64_t w4_format_message(int64_t fmt, int64_t args) {
  if (args == 0) return fmt;
  jc_array *a = w4_array(args);
  if (a->length == 0) return fmt;
  jc_string *f = (jc_string *)(intptr_t)fmt;
  int64_t sb = jc_sb_new();
  for (int32_t i = 0; i < f->length; i++) {
    if (f->chars[i] == '{' && i + 1 < f->length && f->chars[i + 1] >= '0' && f->chars[i + 1] <= '9') {
      int32_t idx = f->chars[i + 1] - '0';
      int32_t j = i + 2;
      while (j < f->length && f->chars[j] >= '0' && f->chars[j] <= '9') {
        idx = idx * 10 + (f->chars[j] - '0');
        j++;
      }
      if (j < f->length && f->chars[j] == '}' && idx >= 0 && idx < a->length) {
        jc_sb_append_obj(sb, w4_elem_get(a, idx, JC_EL_REF));
        i = j;
        continue;
      }
    }
    jc_sb_append_char(sb, f->chars[i]);
  }
  return jc_sb_to_string(sb);
}

void jc_logger_log(int64_t o, int64_t lv, int64_t msg) {
  if (o == 0 || lv == 0) jc_throw_null();
  if (!jc_logger_isLoggable(o, lv)) return;
  char level[64], name[256], body[2048];
  memset(level, 0, sizeof level); memset(name, 0, sizeof name); memset(body, 0, sizeof body);
  size_t n = 0;
  w4_utf8_put(level, sizeof level, &n, level_of(lv)->name);
  n = 0;
  w4_utf8_put(name, sizeof name, &n, logger_of(o)->name);
  n = 0;
  w4_utf8_put(body, sizeof body, &n, msg == 0 ? jc_string_from_utf8("null", 4) : msg);
  fprintf(stderr, "%s: %s: %s\n", level, name, body);
}

void jc_logger_log_arg(int64_t o, int64_t lv, int64_t fmt, int64_t arg) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljava/lang/Object;"), 1, 8);
  w4_elem_set(a, 0, arg, JC_EL_REF);
  jc_logger_log(o, lv, w4_format_message(fmt, (int64_t)(intptr_t)a));
}

void jc_logger_log_args(int64_t o, int64_t lv, int64_t fmt, int64_t args) {
  jc_logger_log(o, lv, w4_format_message(fmt, args));
}

void jc_logger_log_throw(int64_t o, int64_t lv, int64_t msg, int64_t th) {
  int64_t text = msg;
  if (th != 0) {
    int64_t sb = jc_sb_new();
    if (msg != 0) jc_sb_append_str(sb, msg);
    else jc_sb_append_str(sb, jc_string_from_utf8("", 0));
    jc_sb_append_str(sb, jc_string_from_utf8(": ", 2));
    jc_sb_append_obj(sb, th);
    text = jc_sb_to_string(sb);
  }
  jc_logger_log(o, lv, text);
}

void jc_logger_log_simple(int64_t o, int64_t msg, int32_t levelIdx) {
  jc_logger_log(o, jc_level_const(levelIdx), msg);
}

int64_t jc_logger_toString(int64_t o) {
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, jc_string_from_utf8("Logger[", 7));
  if (logger_of(o)->name != 0) jc_sb_append_str(sb, logger_of(o)->name);
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}

/* ------------------------------------------------------------ java.time temporal */

static const char *w4_cf_names[] = {
  "NANO_OF_SECOND", "NANO_OF_DAY", "MICRO_OF_SECOND", "MICRO_OF_DAY",
  "MILLI_OF_SECOND", "MILLI_OF_DAY", "SECOND_OF_MINUTE", "SECOND_OF_DAY",
  "MINUTE_OF_HOUR", "MINUTE_OF_DAY", "HOUR_OF_AMPM", "CLOCK_HOUR_OF_AMPM",
  "HOUR_OF_DAY", "CLOCK_HOUR_OF_DAY", "AMPM_OF_DAY", "DAY_OF_WEEK",
  "ALIGNED_DAY_OF_WEEK_IN_MONTH", "ALIGNED_DAY_OF_WEEK_IN_YEAR", "DAY_OF_MONTH",
  "DAY_OF_YEAR", "EPOCH_DAY", "ALIGNED_WEEK_OF_MONTH", "ALIGNED_WEEK_OF_YEAR",
  "MONTH_OF_YEAR", "PROLEPTIC_MONTH", "YEAR_OF_ERA", "YEAR", "ERA",
  "INSTANT_SECONDS", "OFFSET_SECONDS"
};
#define W4_CF_COUNT ((int32_t)(sizeof(w4_cf_names) / sizeof(w4_cf_names[0])))

static const char *w4_cu_names[] = {
  "NANOS", "MICROS", "MILLIS", "SECONDS", "MINUTES", "HOURS", "HALF_DAYS",
  "DAYS", "WEEKS", "MONTHS", "YEARS", "DECADES", "CENTURIES", "MILLENNIA",
  "ERAS", "FOREVER"
};
#define W4_CU_COUNT ((int32_t)(sizeof(w4_cu_names) / sizeof(w4_cu_names[0])))

int64_t jc_chronofield_of(int32_t idx) {
  static int64_t cache[30];
  if (idx < 0) idx = 0;
  if (idx >= W4_CF_COUNT) idx = W4_CF_COUNT - 1;
  if (cache[idx] == 0) {
    int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/time/temporal/ChronoField"));
    jc_enum_init(o, jc_string_from_utf8(w4_cf_names[idx], (int32_t)strlen(w4_cf_names[idx])), idx);
    cache[idx] = o;
  }
  return cache[idx];
}

int64_t jc_chronounit_of(int32_t idx) {
  static int64_t cache[16];
  if (idx < 0) idx = 0;
  if (idx >= W4_CU_COUNT) idx = W4_CU_COUNT - 1;
  if (cache[idx] == 0) {
    int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/time/temporal/ChronoUnit"));
    jc_enum_init(o, jc_string_from_utf8(w4_cu_names[idx], (int32_t)strlen(w4_cu_names[idx])), idx);
    cache[idx] = o;
  }
  return cache[idx];
}

int64_t jc_chronofield_values(void) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljava/time/temporal/ChronoField;"), W4_CF_COUNT, 8);
  for (int32_t i = 0; i < W4_CF_COUNT; i++) w4_elem_set(a, i, jc_chronofield_of(i), JC_EL_REF);
  return (int64_t)(intptr_t)a;
}

int64_t jc_chronounit_values(void) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljava/time/temporal/ChronoUnit;"), W4_CU_COUNT, 8);
  for (int32_t i = 0; i < W4_CU_COUNT; i++) w4_elem_set(a, i, jc_chronounit_of(i), JC_EL_REF);
  return (int64_t)(intptr_t)a;
}

int64_t jc_chronofield_valueOf(int64_t name) {
  if (name == 0) jc_throw_null();
  for (int32_t i = 0; i < W4_CF_COUNT; i++) {
    int64_t n = jc_string_from_utf8(w4_cf_names[i], (int32_t)strlen(w4_cf_names[i]));
    if (jc_str_equals(name, n)) return jc_chronofield_of(i);
  }
  jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "No enum constant");
  return 0;
}

int64_t jc_chronounit_valueOf(int64_t name) {
  if (name == 0) jc_throw_null();
  for (int32_t i = 0; i < W4_CU_COUNT; i++) {
    int64_t n = jc_string_from_utf8(w4_cu_names[i], (int32_t)strlen(w4_cu_names[i]));
    if (jc_str_equals(name, n)) return jc_chronounit_of(i);
  }
  jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "No enum constant");
  return 0;
}

/* ChronoField base/range units: seconds-based fields use SECONDS/NANOS,
 * date fields use DAYS/MONTHS/YEARS, era/year fields use YEARS/ERAS. */
static const int32_t w4_cf_base[30] = {
  0,0,1,1,2,2,3,3,4,4,5,5,5,5,6,7,7,7,7,7,7,8,8,9,9,10,10,14,3,3
};
static const int32_t w4_cf_range[30] = {
  3,7,3,7,3,7,4,7,5,7,6,6,7,7,7,8,8,8,9,10,15,9,10,10,15,15,15,15,15,15
};
int64_t jc_chronofield_baseUnit(int64_t o) {
  int32_t ord = jc_enum_ordinal(o);
  if (ord < 0 || ord >= 30) ord = 0;
  return jc_chronounit_of(w4_cf_base[ord]);
}

int64_t jc_chronofield_rangeUnit(int64_t o) {
  int32_t ord = jc_enum_ordinal(o);
  if (ord < 0 || ord >= 30) ord = 0;
  return jc_chronounit_of(w4_cf_range[ord]);
}

int32_t jc_chronofield_isDateBased(int64_t o) {
  int32_t ord = jc_enum_ordinal(o);
  return ord >= 15 && ord <= 27;
}
int32_t jc_chronofield_isTimeBased(int64_t o) {
  int32_t ord = jc_enum_ordinal(o);
  return ord <= 14;
}
int64_t jc_chronofield_checkValidValue(int64_t o, int64_t v) { (void)o; return v; }
int32_t jc_chronofield_checkValidIntValue(int64_t o, int64_t v) { (void)o; return (int32_t)v; }
static const char *w4_cu_display[16] = {
  "Nanos", "Micros", "Millis", "Seconds", "Minutes", "Hours", "HalfDays",
  "Days", "Weeks", "Months", "Years", "Decades", "Centuries", "Millennia",
  "Eras", "Forever"
};
int64_t jc_chronounit_toString(int64_t o) {
  int32_t ord = jc_enum_ordinal(o);
  if (ord < 0 || ord >= 16) ord = 0;
  return jc_string_from_utf8(w4_cu_display[ord], (int32_t)strlen(w4_cu_display[ord]));
}

int32_t jc_chronounit_isDateBased(int64_t o) {
  int32_t ord = jc_enum_ordinal(o);
  return ord >= 7 && ord <= 14;
}
int32_t jc_chronounit_isTimeBased(int64_t o) {
  int32_t ord = jc_enum_ordinal(o);
  return ord >= 0 && ord <= 6;
}

/* ------------------------------------------------------------ java.time extras */

int64_t jc_zone_short_ids(void) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/HashMap"));
  jc_map_init((int64_t)(intptr_t)o);
  int64_t m = (int64_t)(intptr_t)o;
  static const char *pairs[][2] = {
    {"ACT", "Australia/Darwin"}, {"AET", "Australia/Sydney"},
    {"AGT", "America/Argentina/Buenos_Aires"}, {"ART", "Africa/Cairo"},
    {"AST", "America/Anchorage"}, {"BET", "America/Sao_Paulo"},
    {"BST", "Asia/Dhaka"}, {"CAT", "Africa/Harare"},
    {"CNT", "America/St_Johns"}, {"CST", "America/Chicago"},
    {"CTT", "Asia/Shanghai"}, {"EAT", "Africa/Addis_Ababa"},
    {"ECT", "Europe/Paris"}, {"EST", "-05:00"}, {"HST", "-10:00"},
    {"IET", "America/Indiana/Indianapolis"},
    {"IST", "Asia/Kolkata"}, {"JST", "Asia/Tokyo"},
    {"MIT", "Pacific/Apia"}, {"MST", "-07:00"}, {"NET", "Asia/Yerevan"},
    {"NST", "Pacific/Auckland"}, {"PLT", "Asia/Karachi"},
    {"PNT", "America/Phoenix"}, {"PRT", "America/Puerto_Rico"},
    {"PST", "America/Los_Angeles"}, {"SST", "Pacific/Guadalcanal"},
    {"VST", "Asia/Ho_Chi_Minh"}
  };
  for (size_t i = 0; i < sizeof(pairs) / sizeof(pairs[0]); i++) {
    int64_t k = jc_string_from_utf8(pairs[i][0], (int32_t)strlen(pairs[i][0]));
    int64_t v = jc_string_from_utf8(pairs[i][1], (int32_t)strlen(pairs[i][1]));
    jc_map_put(m, k, v);
  }
  return jc_collections_unmodifiable_map(m);
}
