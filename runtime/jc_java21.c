/* Java 21 helper surface: functional combinators, HexFormat, StackWalker,
   StampedLock, sequenced views and Objects additions. */
#include "jc.h"

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static jc_class *j21_class(const char *name) {
  jc_class *k = jc_class_for_name(name);
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  return k;
}

static int64_t j21_alloc(const char *name) {
  return (int64_t)(intptr_t)jc_alloc(j21_class(name));
}

static char *j21_utf8(int64_t s) {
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

static int64_t j21_str(const char *s) {
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

static int64_t j21_seq_str(int64_t seq) {
  if (seq == 0) jc_throw_null();
  jc_class *k = jc_class_of(seq);
  if (k != NULL && k->name != NULL && strcmp(k->name, "java/lang/String") == 0)
    return seq;
  return jc_obj_toString(seq);
}

static void j21_throw(const char *cls, const char *msg) {
  jc_throw_class(j21_class(cls), msg);
}

static void *j21_iface_fn(int64_t obj, const char *iface, const char *name,
                          const char *desc) {
  if (obj == 0) jc_throw_null();
  jc_class *k = jc_class_of(obj);
  void *fn = jc_itab_lookup_opt(k, jc_class_for_name(iface), name, desc);
  if (fn == NULL) j21_throw("java/lang/UnsupportedOperationException", name);
  return fn;
}

/* -------------------------------------------------- Objects / Optional */

int64_t jc_objects_requireNonNullElse(int64_t obj, int64_t def) {
  if (obj != 0) return obj;
  if (def == 0) jc_throw_null_msg("defaultObj");
  return def;
}

int64_t jc_objects_requireNonNullElseGet(int64_t obj, int64_t supplier) {
  if (obj != 0) return obj;
  if (supplier == 0) jc_throw_null_msg("supplier");
  void *fn = j21_iface_fn(supplier, "java/util/function/Supplier", "get",
                          "()Ljava/lang/Object;");
  int64_t v = ((int64_t (*)(int64_t))fn)(supplier);
  if (v == 0) jc_throw_null_msg("supplier.get()");
  return v;
}

int64_t jc_optional_stream(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t v = *(int64_t *)((char *)(intptr_t)o + 8);
  return jc_stream_of_nullable(v);
}

/* ------------------------------------------------ functional combinators */

static int64_t j21_helper_new(const char *cls, int64_t a, int64_t b) {
  int64_t o = j21_alloc(cls);
  *(int64_t *)((char *)(intptr_t)o + 8) = a;
  *(int64_t *)((char *)(intptr_t)o + 16) = b;
  return o;
}

static int64_t j21_field(int64_t o, int off) {
  return *(int64_t *)((char *)(intptr_t)o + off);
}

static int64_t j21_fn_apply(int64_t fn, int64_t arg) {
  void *f = j21_iface_fn(fn, "java/util/function/Function", "apply",
                         "(Ljava/lang/Object;)Ljava/lang/Object;");
  return ((int64_t (*)(int64_t, int64_t))f)(fn, arg);
}

int64_t jc_fn_andthen_apply(int64_t self, int64_t arg) {
  int64_t first = j21_field(self, 8);
  int64_t second = j21_field(self, 16);
  return j21_fn_apply(second, j21_fn_apply(first, arg));
}

int64_t jc_fn_compose_apply(int64_t self, int64_t arg) {
  int64_t before = j21_field(self, 8);
  int64_t after = j21_field(self, 16);
  return j21_fn_apply(after, j21_fn_apply(before, arg));
}

int64_t jc_function_andThen(int64_t self, int64_t after) {
  if (after == 0) jc_throw_null();
  return j21_helper_new("jc/FunctionAndThen", self, after);
}

int64_t jc_function_compose(int64_t self, int64_t before) {
  if (before == 0) jc_throw_null();
  return j21_helper_new("jc/FunctionCompose", before, self);
}

int64_t jc_unary_identity(void) {
  return j21_alloc("jc/UnaryIdentity");
}

int64_t jc_consumer_andThen(int64_t self, int64_t after) {
  if (after == 0) jc_throw_null();
  return j21_helper_new("jc/ConsumerAndThen", self, after);
}

void jc_consumer_andthen_accept(int64_t self, int64_t arg) {
  int64_t first = j21_field(self, 8);
  int64_t second = j21_field(self, 16);
  void *f1 = j21_iface_fn(first, "java/util/function/Consumer", "accept",
                          "(Ljava/lang/Object;)V");
  ((void (*)(int64_t, int64_t))f1)(first, arg);
  void *f2 = j21_iface_fn(second, "java/util/function/Consumer", "accept",
                          "(Ljava/lang/Object;)V");
  ((void (*)(int64_t, int64_t))f2)(second, arg);
}

static int32_t j21_pred_test(int64_t pred, int64_t arg) {
  void *f = j21_iface_fn(pred, "java/util/function/Predicate", "test",
                         "(Ljava/lang/Object;)Z");
  return ((int32_t (*)(int64_t, int64_t))f)(pred, arg) != 0;
}

int64_t jc_predicate_and(int64_t self, int64_t other) {
  if (other == 0) jc_throw_null();
  return j21_helper_new("jc/PredicateAnd", self, other);
}

int64_t jc_predicate_or(int64_t self, int64_t other) {
  if (other == 0) jc_throw_null();
  return j21_helper_new("jc/PredicateOr", self, other);
}

int64_t jc_predicate_negate(int64_t self) {
  return j21_helper_new("jc/PredicateNegate", self, 0);
}

int64_t jc_predicate_not(int64_t target) {
  if (target == 0) jc_throw_null();
  return jc_predicate_negate(target);
}

int64_t jc_predicate_isEqual(int64_t target) {
  return j21_helper_new("jc/PredicateIsEqual", target, 0);
}

int32_t jc_pred_and_test(int64_t self, int64_t arg) {
  int32_t a = j21_pred_test(j21_field(self, 8), arg);
  if (!a) return 0;
  return j21_pred_test(j21_field(self, 16), arg);
}

int32_t jc_pred_or_test(int64_t self, int64_t arg) {
  int32_t a = j21_pred_test(j21_field(self, 8), arg);
  if (a) return 1;
  return j21_pred_test(j21_field(self, 16), arg);
}

int32_t jc_pred_negate_test(int64_t self, int64_t arg) {
  return j21_pred_test(j21_field(self, 8), arg) ? 0 : 1;
}

int32_t jc_pred_isequal_test(int64_t self, int64_t arg) {
  int64_t target = j21_field(self, 8);
  if (target == 0) return arg == 0;
  if (arg == 0) return 0;
  return jc_obj_equals(target, arg);
}

/* ------------------------------------------------------------ HexFormat */

typedef struct j21_hex {
  int64_t delim;
  int64_t prefix;
  int64_t suffix;
  int32_t upper;
  int32_t pad;
} j21_hex;

static j21_hex *hex_of(int64_t o) {
  if (o == 0) jc_throw_null();
  j21_hex *h = *(j21_hex **)((char *)(intptr_t)o + 8);
  if (h == NULL) jc_throw_null();
  return h;
}

static int hex_digit(int v, int upper) {
  v &= 0xf;
  return v < 10 ? '0' + v : (upper ? 'A' : 'a') + (v - 10);
}

static int hex_value(int c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

static int64_t hex_new(int64_t delim, int64_t prefix, int64_t suffix, int32_t upper) {
  int64_t o = j21_alloc("java/util/HexFormat");
  j21_hex *h = (j21_hex *)GC_MALLOC(sizeof(j21_hex));
  h->delim = delim;
  h->prefix = prefix;
  h->suffix = suffix;
  h->upper = upper ? 1 : 0;
  *(j21_hex **)((char *)(intptr_t)o + 8) = h;
  return o;
}

int64_t jc_hex_of(void) {
  return hex_new(j21_str(""), j21_str(""), j21_str(""), 0);
}

int64_t jc_hex_ofDelimiter(int64_t delim) {
  if (delim == 0) jc_throw_null();
  return hex_new(delim, j21_str(""), j21_str(""), 0);
}

int64_t jc_hex_withDelimiter(int64_t o, int64_t delim) {
  if (delim == 0) jc_throw_null();
  j21_hex *h = hex_of(o);
  return hex_new(delim, h->prefix, h->suffix, h->upper);
}

int64_t jc_hex_withPrefix(int64_t o, int64_t prefix) {
  if (prefix == 0) jc_throw_null();
  j21_hex *h = hex_of(o);
  return hex_new(h->delim, prefix, h->suffix, h->upper);
}

int64_t jc_hex_withSuffix(int64_t o, int64_t suffix) {
  if (suffix == 0) jc_throw_null();
  j21_hex *h = hex_of(o);
  return hex_new(h->delim, h->prefix, suffix, h->upper);
}

int64_t jc_hex_withUpperCase(int64_t o) {
  j21_hex *h = hex_of(o);
  return hex_new(h->delim, h->prefix, h->suffix, 1);
}

int64_t jc_hex_withLowerCase(int64_t o) {
  j21_hex *h = hex_of(o);
  return hex_new(h->delim, h->prefix, h->suffix, 0);
}

int64_t jc_hex_delimiter(int64_t o) { return hex_of(o)->delim; }
int64_t jc_hex_prefix(int64_t o) { return hex_of(o)->prefix; }
int64_t jc_hex_suffix(int64_t o) { return hex_of(o)->suffix; }
int32_t jc_hex_isUpperCase(int64_t o) { return hex_of(o)->upper != 0; }

static void hex_bounds(int32_t from, int32_t to, int32_t len) {
  if (from < 0 || to < from || to > len) {
    char buf[96];
    snprintf(buf, sizeof buf, "range [%d, %d) out of bounds for length %d", from, to, len);
    j21_throw("java/lang/IndexOutOfBoundsException", buf);
  }
}

static int64_t hex_format_range(int64_t o, int64_t arr, int32_t from, int32_t to) {
  j21_hex *h = hex_of(o);
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  hex_bounds(from, to, a->length);
  char *delim = j21_utf8(h->delim);
  char *prefix = j21_utf8(h->prefix);
  char *suffix = j21_utf8(h->suffix);
  size_t dl = strlen(delim), pl = strlen(prefix), sl = strlen(suffix);
  size_t n = (size_t)(to - from);
  size_t cap = n * (pl + 2 + sl) + (n > 1 ? (n - 1) * dl : 0) + 1;
  char *out = (char *)GC_MALLOC(cap);
  size_t pos = 0;
  uint8_t *data = (uint8_t *)(a->data + (size_t)from * (size_t)a->elem_size);
  for (size_t i = 0; i < n; i++) {
    if (i > 0) { memcpy(out + pos, delim, dl); pos += dl; }
    memcpy(out + pos, prefix, pl); pos += pl;
    out[pos++] = (char)hex_digit(data[i] >> 4, h->upper);
    out[pos++] = (char)hex_digit(data[i] & 0xf, h->upper);
    memcpy(out + pos, suffix, sl); pos += sl;
  }
  out[pos] = '\0';
  return jc_string_from_utf8(out, (int32_t)pos);
}

int64_t jc_hex_formatHex(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  return hex_format_range(o, arr, 0, ((jc_array *)(intptr_t)arr)->length);
}

int64_t jc_hex_formatHex_range(int64_t o, int64_t arr, int32_t from, int32_t to) {
  return hex_format_range(o, arr, from, to);
}

static int hex_match_at(const uint16_t *chars, int32_t len, int32_t pos, const char *lit) {
  size_t n = strlen(lit);
  if ((size_t)(len - pos) < n) return 0;
  for (size_t i = 0; i < n; i++) if (chars[pos + (int32_t)i] != (uint8_t)lit[i]) return 0;
  return 1;
}

int64_t jc_hex_parseHex_range(int64_t o, int64_t seq, int32_t from, int32_t to);
int64_t jc_hex_parseHex(int64_t o, int64_t seq) {
  j21_hex *h = hex_of(o);
  int64_t str = j21_seq_str(seq);
  jc_string *s = (jc_string *)(intptr_t)str;
  return jc_hex_parseHex_range(o, str, 0, s->length);
}

int64_t jc_hex_parseHex_range(int64_t o, int64_t seq, int32_t from, int32_t to) {
  j21_hex *h = hex_of(o);
  int64_t str = j21_seq_str(seq);
  jc_string *s = (jc_string *)(intptr_t)str;
  hex_bounds(from, to, s->length);
  char *delim = j21_utf8(h->delim);
  char *prefix = j21_utf8(h->prefix);
  char *suffix = j21_utf8(h->suffix);
  size_t dl = strlen(delim);
  const uint16_t *ch = s->chars;
  int32_t cap = (to - from) / 2 + 1;
  jc_array *a = (jc_array *)jc_newarray(j21_class("[B"), cap, 1);
  int32_t count = 0;
  int32_t pos = from;
  if (dl == 0) {
    int32_t n = to - from;
    if (n % 2 != 0) j21_throw("java/lang/NumberFormatException", "Odd number of digits");
    for (int32_t i = 0; i < n; i += 2) {
      int hi = hex_value(ch[pos + i]), lo = hex_value(ch[pos + i + 1]);
      if (hi < 0 || lo < 0) j21_throw("java/lang/NumberFormatException", "Contains non-hex digits");
      ((uint8_t *)a->data)[count++] = (uint8_t)((hi << 4) | lo);
    }
  } else {
    while (pos < to) {
      if (count > 0) {
        if (!hex_match_at(ch, to, pos, delim)) j21_throw("java/lang/NumberFormatException", "Expected delimiter");
        pos += (int32_t)dl;
      }
      size_t pl = strlen(prefix);
      if (pl && !hex_match_at(ch, to, pos, prefix)) j21_throw("java/lang/NumberFormatException", "Expected prefix");
      pos += (int32_t)pl;
      if (to - pos < 2) j21_throw("java/lang/NumberFormatException", "Contains non-hex digits");
      int hi = hex_value(ch[pos]), lo = hex_value(ch[pos + 1]);
      if (hi < 0 || lo < 0) j21_throw("java/lang/NumberFormatException", "Contains non-hex digits");
      pos += 2;
      size_t sl = strlen(suffix);
      if (sl && !hex_match_at(ch, to, pos, suffix)) j21_throw("java/lang/NumberFormatException", "Expected suffix");
      pos += (int32_t)sl;
      ((uint8_t *)a->data)[count++] = (uint8_t)((hi << 4) | lo);
    }
  }
  jc_array *out = (jc_array *)jc_newarray(j21_class("[B"), count, 1);
  if (count > 0) memcpy(out->data, a->data, (size_t)count);
  return (int64_t)(intptr_t)out;
}

int64_t jc_hex_parseHex_chars(int64_t o, int64_t arr, int32_t from, int32_t to) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  hex_bounds(from, to, a->length);
  int64_t sb = jc_sb_new();
  uint16_t *data = (uint16_t *)a->data;
  for (int32_t i = from; i < to; i++) jc_sb_append_char(sb, data[i]);
  return jc_hex_parseHex_range(o, jc_sb_to_string(sb), 0, to - from);
}

int32_t jc_hex_toLowHexDigit(int64_t o, int32_t value) {
  return (int32_t)(uint16_t)hex_digit(value, hex_of(o)->upper);
}

int32_t jc_hex_toHighHexDigit(int64_t o, int32_t value) {
  return (int32_t)(uint16_t)hex_digit((value >> 4) & 0xf, hex_of(o)->upper);
}

static int64_t hex_to_digits(int64_t o, uint64_t value, int digits) {
  j21_hex *h = hex_of(o);
  if (digits < 1 || digits > 16)
    j21_throw("java/lang/IllegalArgumentException", "digits");
  char *out = (char *)GC_MALLOC((size_t)digits + 1);
  size_t pos = 0;
  for (int i = digits - 1; i >= 0; i--) {
    out[pos++] = (char)hex_digit((int)((value >> (i * 4)) & 0xf), h->upper);
  }
  out[pos] = '\0';
  return jc_string_from_utf8(out, (int32_t)pos);
}

int64_t jc_hex_toHexDigits_byte(int64_t o, int32_t v) { return hex_to_digits(o, (uint8_t)v, 2); }
int64_t jc_hex_toHexDigits_char(int64_t o, int32_t v) { return hex_to_digits(o, (uint16_t)v, 4); }
int64_t jc_hex_toHexDigits_short(int64_t o, int32_t v) { return hex_to_digits(o, (uint16_t)v, 4); }
int64_t jc_hex_toHexDigits_int(int64_t o, int32_t v) { return hex_to_digits(o, (uint32_t)v, 8); }
int64_t jc_hex_toHexDigits_long(int64_t o, int64_t v) { return hex_to_digits(o, (uint64_t)v, 16); }
int64_t jc_hex_toHexDigits_long_digits(int64_t o, int64_t v, int32_t digits) {
  if (digits < 1 || digits > 16) j21_throw("java/lang/IllegalArgumentException", "digits");
  return hex_to_digits(o, (uint64_t)v, digits);
}

int32_t jc_hex_isHexDigit(int32_t ch) {
  return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F');
}

int32_t jc_hex_fromHexDigit(int32_t ch) {
  int v = hex_value(ch);
  if (v < 0) j21_throw("java/lang/NumberFormatException", "Contains non-hex digits");
  return v;
}

int64_t jc_hex_fromHexDigitsToLong_range(int64_t seq, int32_t from, int32_t to);
int32_t jc_hex_fromHexDigits(int64_t seq) {
  int64_t str = j21_seq_str(seq);
  jc_string *s = (jc_string *)(intptr_t)str;
  return (int32_t)(uint32_t)jc_hex_fromHexDigitsToLong_range(seq, 0, s->length);
}

int32_t jc_hex_fromHexDigits_range(int64_t seq, int32_t from, int32_t to) {
  return (int32_t)(uint32_t)jc_hex_fromHexDigitsToLong_range(seq, from, to);
}

int64_t jc_hex_fromHexDigitsToLong(int64_t seq) {
  int64_t str = j21_seq_str(seq);
  jc_string *s = (jc_string *)(intptr_t)str;
  return jc_hex_fromHexDigitsToLong_range(seq, 0, s->length);
}

int64_t jc_hex_fromHexDigitsToLong_range(int64_t seq, int32_t from, int32_t to) {
  int64_t str = j21_seq_str(seq);
  jc_string *s = (jc_string *)(intptr_t)str;
  hex_bounds(from, to, s->length);
  int32_t n = to - from;
  if (n > 16) j21_throw("java/lang/NumberFormatException", "Too many digits");
  uint64_t v = 0;
  for (int32_t i = 0; i < n; i++) {
    int d = hex_value(s->chars[from + i]);
    if (d < 0) j21_throw("java/lang/NumberFormatException", "Contains non-hex digits");
    v = (v << 4) | (uint64_t)d;
  }
  return (int64_t)v;
}

int32_t jc_hex_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (o == 0 || other == 0) return 0;
  jc_class *k = jc_class_of(other);
  if (k == NULL || k->name == NULL || strcmp(k->name, "java/util/HexFormat") != 0) return 0;
  j21_hex *a = hex_of(o), *b = hex_of(other);
  return a->upper == b->upper && jc_str_equals(a->delim, b->delim) &&
         jc_str_equals(a->prefix, b->prefix) && jc_str_equals(a->suffix, b->suffix);
}

int32_t jc_hex_hashCode(int64_t o) {
  j21_hex *h = hex_of(o);
  int32_t x = jc_obj_hashCode(h->delim);
  x = 31 * x + jc_obj_hashCode(h->prefix);
  x = 31 * x + jc_obj_hashCode(h->suffix);
  x = 31 * x + (h->upper ? 1 : 0);
  return x;
}

int64_t jc_hex_toString(int64_t o) {
  j21_hex *h = hex_of(o);
  char *d = j21_utf8(h->delim), *p = j21_utf8(h->prefix), *s = j21_utf8(h->suffix);
  size_t cap = strlen(d) + strlen(p) + strlen(s) + 160;
  char *buf = (char *)GC_MALLOC(cap);
  snprintf(buf, cap, "HexFormat[delimiter=\"%s\", prefix=\"%s\", suffix=\"%s\", uppercase=%s]",
           d, p, s, h->upper ? "true" : "false");
  return j21_str(buf);
}

/* ---------------------------------------------------------- StackWalker */

int64_t jc_stackwalker_option_const(int32_t idx) {
  static const char *names[3] = {"RETAIN_CLASS_REFERENCE", "SHOW_REFLECT_FRAMES", "SHOW_HIDDEN_FRAMES"};
  if (idx < 0 || idx > 2) idx = 0;
  static int64_t cache[3];
  if (cache[idx] == 0) {
    int64_t o = j21_alloc("java/lang/StackWalker$Option");
    jc_enum_init(o, j21_str(names[idx]), idx);
    cache[idx] = o;
  }
  return cache[idx];
}

static const char *j21_name_of(int64_t o) {
  jc_class *k = o != 0 ? jc_class_of(o) : NULL;
  return (k != NULL && k->name != NULL) ? k->name : "";
}

static int32_t j21_sw_retain(int64_t opts) {
  if (opts == 0) return 0;
  if (strcmp(j21_name_of(opts), "java/lang/StackWalker$Option") == 0)
    return jc_enum_ordinal(opts) == 0;
  return jc_set_contains(opts, jc_stackwalker_option_const(0));
}

int64_t jc_stackwalker_getInstance_opts(int64_t opts, int32_t est) {
  if (opts == 0) jc_throw_null();
  if (est < 0)
    jc_throw_class(j21_class("java/lang/IllegalArgumentException"), "estimateDepth < 0");
  int64_t o = j21_alloc("java/lang/StackWalker");
  *(int64_t *)((char *)(intptr_t)o + 8) = j21_sw_retain(opts) ? 1 : 0;
  return o;
}

static int64_t j21_dotted_class(const char *cls) {
  char buf[512];
  size_t n = 0;
  if (cls == NULL) cls = "?";
  for (; cls[n] != 0 && n + 1 < sizeof buf; n++)
    buf[n] = cls[n] == '/' ? '.' : cls[n];
  buf[n] = '\0';
  return j21_str(buf);
}

static int64_t j21_frame_file_name(const char *cls, const char *source) {
  if (source != NULL && source[0] != 0) return j21_str(source);
  const char *base = (cls != NULL) ? cls : "?";
  for (const char *p = base; *p != 0; p++)
    if (*p == '/') base = p + 1;
  const char *dollar = strchr(base, '$');
  size_t n = (dollar != NULL && dollar > base) ? (size_t)(dollar - base) : strlen(base);
  if (n > 200) n = 200;
  char buf[256];
  memcpy(buf, base, n);
  memcpy(buf + n, ".java", 5);
  return j21_str(buf);
}

static int64_t j21_make_stackframe(const char *cls, const char *method,
                                   const char *file, int32_t line, int32_t bci) {
  int64_t o = j21_alloc("jc/StackFrameImpl");
  jc_class *decl = jc_class_for_name(cls);
  if (decl == NULL) decl = j21_class("java/lang/Object");
  *(int64_t *)((char *)(intptr_t)o + 8) = (int64_t)(intptr_t)decl;
  *(int64_t *)((char *)(intptr_t)o + 16) = j21_dotted_class(cls);
  *(int64_t *)((char *)(intptr_t)o + 24) = j21_str(method != NULL ? method : "?");
  *(int64_t *)((char *)(intptr_t)o + 32) = j21_frame_file_name(cls, file);
  *(int32_t *)((char *)(intptr_t)o + 40) = line;
  *(int32_t *)((char *)(intptr_t)o + 44) = bci >= 0 ? bci : -1;
  *(int32_t *)((char *)(intptr_t)o + 48) = line == -2 ? 1 : 0;
  *(int32_t *)((char *)(intptr_t)o + 52) = 0;
  return o;
}

static int64_t j21_frames_array(int32_t skip) {
  jc_class *arrk = jc_class_for_name("[Ljava/lang/Object;");
  if (arrk == NULL) arrk = j21_class("[Ljava/lang/Object;");
  int32_t count = 0, seen = 0;
  for (jc_frame *f = jc_frames_get_current(); f != NULL; f = f->prev) {
    if (f->cls == NULL || f->method == NULL) continue;
    if (seen++ < skip) continue;
    count++;
  }
  int64_t arr = (int64_t)(intptr_t)jc_newarray(arrk, count, 8);
  jc_array *a = (jc_array *)(intptr_t)arr;
  int32_t i = 0;
  seen = 0;
  for (jc_frame *f = jc_frames_get_current(); f != NULL && i < count; f = f->prev) {
    if (f->cls == NULL || f->method == NULL) continue;
    if (seen++ < skip) continue;
    int64_t fr = j21_make_stackframe(f->cls, f->method, f->file, f->line, f->pc);
    *(int64_t *)(a->data + (size_t)i * 8) = fr;
    i++;
  }
  return arr;
}

int64_t jc_stackwalker_walk(int64_t o, int64_t fn) {
  if (o == 0 || fn == 0) jc_throw_null();
  int64_t stream = jc_stream_of_array(j21_frames_array(0));
  jc_class *iface = jc_class_for_name("java/util/function/Function");
  void *f = jc_itab_lookup_opt(jc_class_of(fn), iface, "apply",
                               "(Ljava/lang/Object;)Ljava/lang/Object;");
  if (f == NULL) {
    jc_throw_class(jc_class_for_name("java/lang/UnsupportedOperationException"), "Function.apply");
  }
  return ((int64_t (*)(int64_t, int64_t))f)(fn, stream);
}

void jc_stackwalker_foreach(int64_t o, int64_t consumer) {
  if (o == 0 || consumer == 0) jc_throw_null();
  int64_t arr = j21_frames_array(0);
  jc_array *a = (jc_array *)(intptr_t)arr;
  jc_class *iface = jc_class_for_name("java/util/function/Consumer");
  void *f = jc_itab_lookup_opt(jc_class_of(consumer), iface, "accept",
                               "(Ljava/lang/Object;)V");
  if (f == NULL) {
    jc_throw_class(jc_class_for_name("java/lang/UnsupportedOperationException"), "Consumer.accept");
  }
  for (int32_t i = 0; i < a->length; i++) {
    int64_t fr = *(int64_t *)(a->data + (size_t)i * 8);
    ((void (*)(int64_t, int64_t))f)(consumer, fr);
  }
}

int64_t jc_stackwalker_getCallerClass(int64_t o) {
  if (o == 0) jc_throw_null();
  if (*(int64_t *)((char *)(intptr_t)o + 8) == 0) {
    jc_throw_class(j21_class("java/lang/UnsupportedOperationException"),
                   "This stack walker does not have RETAIN_CLASS_REFERENCE access");
  }
  int32_t skipped = 0;
  for (jc_frame *f = jc_frames_get_current(); f != NULL; f = f->prev) {
    if (f->cls == NULL || f->method == NULL) continue;
    if (skipped++ == 0) continue;
    jc_class *k = jc_class_for_name(f->cls);
    if (k != NULL) return (int64_t)(intptr_t)k;
  }
  jc_throw_class(j21_class("java/lang/IllegalCallerException"), "no caller frame");
  return 0;
}

int32_t jc_stackframe_getLineNumber(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + 40);
}
int64_t jc_stackframe_getMethodName(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 24);
}
int64_t jc_stackframe_getFileName(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 32);
}
int32_t jc_stackframe_isNativeMethod(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + 48);
}
int32_t jc_stackframe_getByteCodeIndex(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + 44);
}
int64_t jc_stackframe_getClassName(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 16);
}
int64_t jc_stackframe_getDeclaringClass(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}
int64_t jc_stackframe_toStackTraceElement(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t e = j21_alloc("java/lang/StackTraceElement");
  jc_ste_init(e,
              *(int64_t *)((char *)(intptr_t)o + 16),
              *(int64_t *)((char *)(intptr_t)o + 24),
              *(int64_t *)((char *)(intptr_t)o + 32),
              *(int32_t *)((char *)(intptr_t)o + 40));
  return e;
}

/* ---------------------------------------------------------- StampedLock */

typedef struct j21_stamped {
  pthread_mutex_t mu;
  pthread_cond_t cv;
  int64_t stamp;
  int32_t write;
  int32_t readers;
} j21_stamped;

static j21_stamped *sl_of(int64_t o) {
  if (o == 0) jc_throw_null();
  j21_stamped *s = *(j21_stamped **)((char *)(intptr_t)o + 8);
  if (s == NULL) jc_throw_null();
  return s;
}

void jc_stampedlock_init(int64_t o) {
  if (o == 0) jc_throw_null();
  j21_stamped *s = (j21_stamped *)GC_MALLOC(sizeof(j21_stamped));
  memset(s, 0, sizeof *s);
  pthread_mutex_init(&s->mu, NULL);
  pthread_cond_init(&s->cv, NULL);
  s->stamp = 2;
  *(j21_stamped **)((char *)(intptr_t)o + 8) = s;
  *(int64_t *)((char *)(intptr_t)o + 16) = 0;
  *(int64_t *)((char *)(intptr_t)o + 24) = 0;
  *(int64_t *)((char *)(intptr_t)o + 32) = 0;
}

int64_t jc_stampedlock_writeLock(int64_t o) {
  j21_stamped *s = sl_of(o);
  pthread_mutex_lock(&s->mu);
  while (s->write || s->readers > 0) pthread_cond_wait(&s->cv, &s->mu);
  s->write = 1;
  s->stamp += 2;
  int64_t st = s->stamp | 1;
  pthread_mutex_unlock(&s->mu);
  return st;
}

int64_t jc_stampedlock_readLock(int64_t o) {
  j21_stamped *s = sl_of(o);
  pthread_mutex_lock(&s->mu);
  while (s->write) pthread_cond_wait(&s->cv, &s->mu);
  s->readers++;
  int64_t st = s->stamp & ~1LL;
  pthread_mutex_unlock(&s->mu);
  return st;
}

int64_t jc_stampedlock_tryWriteLock(int64_t o) {
  j21_stamped *s = sl_of(o);
  pthread_mutex_lock(&s->mu);
  if (s->write || s->readers > 0) { pthread_mutex_unlock(&s->mu); return 0; }
  s->write = 1;
  s->stamp += 2;
  int64_t st = s->stamp | 1;
  pthread_mutex_unlock(&s->mu);
  return st;
}

int64_t jc_stampedlock_tryReadLock(int64_t o) {
  j21_stamped *s = sl_of(o);
  pthread_mutex_lock(&s->mu);
  if (s->write) { pthread_mutex_unlock(&s->mu); return 0; }
  s->readers++;
  int64_t st = s->stamp & ~1LL;
  pthread_mutex_unlock(&s->mu);
  return st;
}

int64_t jc_stampedlock_tryWriteLock_timeout(int64_t o, int64_t time, int64_t unit) {
  (void)time; (void)unit;
  return jc_stampedlock_tryWriteLock(o);
}
int64_t jc_stampedlock_tryReadLock_timeout(int64_t o, int64_t time, int64_t unit) {
  (void)time; (void)unit;
  return jc_stampedlock_tryReadLock(o);
}

int64_t jc_stampedlock_tryOptimisticRead(int64_t o) {
  j21_stamped *s = sl_of(o);
  pthread_mutex_lock(&s->mu);
  int64_t st = s->write ? 0 : (s->stamp & ~1LL);
  pthread_mutex_unlock(&s->mu);
  return st;
}

int32_t jc_stampedlock_validate(int64_t o, int64_t st) {
  j21_stamped *s = sl_of(o);
  pthread_mutex_lock(&s->mu);
  int64_t cur = s->write ? (s->stamp | 1) : (s->stamp & ~1LL);
  int32_t ok = st != 0 && st == cur;
  pthread_mutex_unlock(&s->mu);
  return ok;
}

void jc_stampedlock_unlockWrite(int64_t o, int64_t st) {
  (void)st;
  j21_stamped *s = sl_of(o);
  pthread_mutex_lock(&s->mu);
  s->write = 0;
  pthread_cond_broadcast(&s->cv);
  pthread_mutex_unlock(&s->mu);
}

void jc_stampedlock_unlockRead(int64_t o, int64_t st) {
  (void)st;
  j21_stamped *s = sl_of(o);
  pthread_mutex_lock(&s->mu);
  if (s->readers > 0) s->readers--;
  if (s->readers == 0) pthread_cond_broadcast(&s->cv);
  pthread_mutex_unlock(&s->mu);
}

void jc_stampedlock_unlock(int64_t o, int64_t st) {
  j21_stamped *s = sl_of(o);
  pthread_mutex_lock(&s->mu);
  int32_t wasWrite = s->write && (st & 1);
  pthread_mutex_unlock(&s->mu);
  if (wasWrite) jc_stampedlock_unlockWrite(o, st);
  else jc_stampedlock_unlockRead(o, st);
}

int32_t jc_stampedlock_isWriteLocked(int64_t o) {
  j21_stamped *s = sl_of(o);
  pthread_mutex_lock(&s->mu);
  int32_t v = s->write;
  pthread_mutex_unlock(&s->mu);
  return v;
}

int32_t jc_stampedlock_isReadLocked(int64_t o) {
  j21_stamped *s = sl_of(o);
  pthread_mutex_lock(&s->mu);
  int32_t v = s->readers > 0;
  pthread_mutex_unlock(&s->mu);
  return v;
}

int32_t jc_stampedlock_getReadLockCount(int64_t o) {
  j21_stamped *s = sl_of(o);
  pthread_mutex_lock(&s->mu);
  int32_t v = s->readers;
  pthread_mutex_unlock(&s->mu);
  return v;
}

int32_t jc_stampedlock_tryUnlockWrite(int64_t o) {
  j21_stamped *s = sl_of(o);
  pthread_mutex_lock(&s->mu);
  int32_t ok = s->write;
  if (ok) { s->write = 0; pthread_cond_broadcast(&s->cv); }
  pthread_mutex_unlock(&s->mu);
  return ok;
}
int32_t jc_stampedlock_tryUnlockRead(int64_t o) {
  j21_stamped *s = sl_of(o);
  pthread_mutex_lock(&s->mu);
  int32_t ok = s->readers > 0;
  if (ok) { s->readers--; if (s->readers == 0) pthread_cond_broadcast(&s->cv); }
  pthread_mutex_unlock(&s->mu);
  return ok;
}
int32_t jc_stampedlock_isWriteLockStamp(int64_t st) { return (st & 1) != 0; }
int32_t jc_stampedlock_isReadLockStamp(int64_t st) { return st != 0 && (st & 1) == 0; }
int32_t jc_stampedlock_isLockStamp(int64_t st) { return st != 0; }
int32_t jc_stampedlock_isOptimisticReadStamp(int64_t st) { return st != 0 && (st & 1) == 0; }
int64_t jc_stampedlock_toString(int64_t o) {
  j21_stamped *s = sl_of(o);
  pthread_mutex_lock(&s->mu);
  char buf[96];
  snprintf(buf, sizeof buf, "StampedLock[write=%d, readers=%d]", s->write, s->readers);
  pthread_mutex_unlock(&s->mu);
  return j21_str(buf);
}
int64_t jc_stampedlock_convertToWriteLock(int64_t o, int64_t st) {
  j21_stamped *s = sl_of(o);
  pthread_mutex_lock(&s->mu);
  if (s->write) { int64_t r = s->stamp | 1; pthread_mutex_unlock(&s->mu); return r; }
  if (s->readers == 1) { s->readers = 0; s->write = 1; s->stamp += 2; int64_t r = s->stamp | 1; pthread_mutex_unlock(&s->mu); return r; }
  pthread_mutex_unlock(&s->mu);
  return st;
}
int64_t jc_stampedlock_convertToReadLock(int64_t o, int64_t st) {
  j21_stamped *s = sl_of(o);
  pthread_mutex_lock(&s->mu);
  if (s->write) { s->write = 0; s->readers++; s->stamp += 2; }
  int64_t r = s->stamp & ~1LL;
  pthread_mutex_unlock(&s->mu);
  return r;
}
int64_t jc_stampedlock_convertToOptimisticRead(int64_t o, int64_t st) {
  j21_stamped *s = sl_of(o);
  pthread_mutex_lock(&s->mu);
  if (s->write) { s->write = 0; }
  int64_t r = s->stamp & ~1LL;
  pthread_mutex_unlock(&s->mu);
  return r;
}

int32_t jc_stampedlock_view_kind(int64_t o) {
  const char *n = j21_name_of(o);
  if (strcmp(n, "jc/StampedLockReadLock") == 0) return 0;
  if (strcmp(n, "jc/StampedLockWriteLock") == 0) return 1;
  return -1;
}

int64_t jc_stampedlock_asReadLock(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t v = *(int64_t *)((char *)(intptr_t)o + 16);
  if (v == 0) {
    v = j21_alloc("jc/StampedLockReadLock");
    *(int64_t *)((char *)(intptr_t)v + 8) = o;
    *(int64_t *)((char *)(intptr_t)v + 16) = 0;
    *(int64_t *)((char *)(intptr_t)o + 16) = v;
  }
  return v;
}

int64_t jc_stampedlock_asWriteLock(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t v = *(int64_t *)((char *)(intptr_t)o + 24);
  if (v == 0) {
    v = j21_alloc("jc/StampedLockWriteLock");
    *(int64_t *)((char *)(intptr_t)v + 8) = o;
    *(int64_t *)((char *)(intptr_t)v + 16) = 0;
    *(int64_t *)((char *)(intptr_t)o + 24) = v;
  }
  return v;
}

int64_t jc_stampedlock_asReadWriteLock(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t v = *(int64_t *)((char *)(intptr_t)o + 32);
  if (v == 0) {
    v = j21_alloc("jc/StampedLockReadWriteLock");
    *(int64_t *)((char *)(intptr_t)v + 8) = o;
    *(int64_t *)((char *)(intptr_t)o + 32) = v;
  }
  return v;
}

void jc_stampedlock_view_lock(int64_t o) {
  int32_t kind = jc_stampedlock_view_kind(o);
  if (kind < 0) jc_throw_null();
  int64_t stamp = *(int64_t *)((char *)(intptr_t)o + 16);
  if (stamp != 0)
    jc_throw_class(j21_class("java/lang/IllegalMonitorStateException"), "StampedLock view already locked");
  int64_t parent = *(int64_t *)((char *)(intptr_t)o + 8);
  int64_t st = kind == 1 ? jc_stampedlock_writeLock(parent) : jc_stampedlock_readLock(parent);
  *(int64_t *)((char *)(intptr_t)o + 16) = st;
}

void jc_stampedlock_view_unlock(int64_t o) {
  int32_t kind = jc_stampedlock_view_kind(o);
  if (kind < 0) jc_throw_null();
  int64_t stamp = *(int64_t *)((char *)(intptr_t)o + 16);
  if (stamp == 0)
    jc_throw_class(j21_class("java/lang/IllegalMonitorStateException"), "StampedLock view not locked");
  int64_t parent = *(int64_t *)((char *)(intptr_t)o + 8);
  *(int64_t *)((char *)(intptr_t)o + 16) = 0;
  if (kind == 1) jc_stampedlock_unlockWrite(parent, stamp);
  else jc_stampedlock_unlockRead(parent, stamp);
}

int32_t jc_stampedlock_view_tryLock(int64_t o) {
  int32_t kind = jc_stampedlock_view_kind(o);
  if (kind < 0) jc_throw_null();
  if (*(int64_t *)((char *)(intptr_t)o + 16) != 0) return 0;
  int64_t parent = *(int64_t *)((char *)(intptr_t)o + 8);
  int64_t st = kind == 1 ? jc_stampedlock_tryWriteLock(parent) : jc_stampedlock_tryReadLock(parent);
  if (st == 0) return 0;
  *(int64_t *)((char *)(intptr_t)o + 16) = st;
  return 1;
}

/* ------------------------------------------------------- Sequenced views */

int64_t jc_sequenced_map_firstEntry(int64_t m) {
  if (m == 0) jc_throw_null();
  int64_t it = jc_coll_iterator(jc_map_keySet(m));
  if (!jc_iter_hasNext(it)) return 0;
  int64_t k = jc_iter_next(it);
  return jc_map_entry_fixed(k, jc_map_get(m, k));
}

int64_t jc_sequenced_map_lastEntry(int64_t m) {
  if (m == 0) jc_throw_null();
  int64_t it = jc_coll_iterator(jc_map_keySet(m));
  int64_t k = 0;
  int32_t found = 0;
  while (jc_iter_hasNext(it)) { k = jc_iter_next(it); found = 1; }
  if (!found) return 0;
  return jc_map_entry_fixed(k, jc_map_get(m, k));
}

int64_t jc_sequenced_map_pollFirstEntry(int64_t m) {
  if (m == 0) jc_throw_null();
  int64_t it = jc_coll_iterator(jc_map_keySet(m));
  if (!jc_iter_hasNext(it)) return 0;
  int64_t k = jc_iter_next(it);
  int64_t e = jc_map_entry_fixed(k, jc_map_get(m, k));
  jc_map_remove(m, k);
  return e;
}

int64_t jc_sequenced_map_pollLastEntry(int64_t m) {
  if (m == 0) jc_throw_null();
  int64_t it = jc_coll_iterator(jc_map_keySet(m));
  int64_t k = 0;
  int32_t found = 0;
  while (jc_iter_hasNext(it)) { k = jc_iter_next(it); found = 1; }
  if (!found) return 0;
  int64_t e = jc_map_entry_fixed(k, jc_map_get(m, k));
  jc_map_remove(m, k);
  return e;
}

int64_t jc_sequenced_map_putFirst(int64_t m, int64_t k, int64_t v) {
  return jc_map_put(m, k, v);
}
int64_t jc_sequenced_map_putLast(int64_t m, int64_t k, int64_t v) {
  return jc_map_put(m, k, v);
}
int64_t jc_sequenced_self(int64_t o) { return o; }

int64_t jc_sequenced_coll_first(int64_t c) {
  int64_t it = jc_coll_iterator(c);
  if (!jc_iter_hasNext(it)) j21_throw("java/util/NoSuchElementException", "empty");
  return jc_iter_next(it);
}
int64_t jc_sequenced_coll_last(int64_t c) {
  int64_t it = jc_coll_iterator(c);
  int64_t v = 0;
  int32_t found = 0;
  while (jc_iter_hasNext(it)) { v = jc_iter_next(it); found = 1; }
  if (!found) j21_throw("java/util/NoSuchElementException", "empty");
  return v;
}
int64_t jc_sequenced_coll_removeFirst(int64_t c) {
  int64_t v = jc_sequenced_coll_first(c);
  jc_list_remove_obj(c, v);
  return v;
}
int64_t jc_sequenced_coll_removeLast(int64_t c) {
  int64_t v = jc_sequenced_coll_last(c);
  jc_list_remove_obj(c, v);
  return v;
}
