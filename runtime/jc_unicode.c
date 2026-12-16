/* Full Unicode support for java.lang.Character, java.lang.String,
   java.text.Normalizer and string case conversion. */
#include "jc.h"
#include "jc_unicode_data.h"
#include "jc_unicode_norm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------- helpers */

static jc_string *as_str(int64_t s) {
  if (s == 0) jc_throw_null();
  return (jc_string *)(intptr_t)s;
}

static void throw_sioobe(const char *msg) {
  jc_class *k = jc_class_for_name("java/lang/StringIndexOutOfBoundsException");
  if (k == NULL) k = jc_class_for_name("java/lang/IndexOutOfBoundsException");
  if (k == NULL) k = jc_class_for_name("java/lang/ArrayIndexOutOfBoundsException");
  jc_throw_class(k, msg);
}

static void throw_iae(const char *msg) {
  jc_class *k = jc_class_for_name("java/lang/IllegalArgumentException");
  jc_throw_class(k, msg);
}

static jc_string *str_new_u16(const uint16_t *chars, int32_t len) {
  jc_string *s = (jc_string *)GC_MALLOC(sizeof(jc_string));
  s->klass = jc_class_for_name("java/lang/String");
  s->length = len;
  s->hash = 0;
  s->chars = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(len + 1));
  if (len > 0) memcpy(s->chars, chars, sizeof(uint16_t) * (size_t)len);
  s->chars[len] = 0;
  return s;
}

static void sb_append_cp(jc_sb *sb, uint32_t cp) {
  if (cp > 0xFFFF) {
    cp -= 0x10000;
    jc_sb_append_char((int64_t)(intptr_t)sb, (int32_t)(0xD800 + (cp >> 10)));
    jc_sb_append_char((int64_t)(intptr_t)sb, (int32_t)(0xDC00 + (cp & 0x3FF)));
  } else {
    jc_sb_append_char((int64_t)(intptr_t)sb, (int32_t)cp);
  }
}

static int64_t str_from_cps(const uint32_t *cps, int len) {
  int64_t sb = jc_sb_new();
  for (int i = 0; i < len; i++) sb_append_cp((jc_sb *)(intptr_t)sb, cps[i]);
  return jc_sb_to_string(sb);
}

/* Views a CharSequence as a jc_string. Falls back to toString() for
   non-String CharSequence implementations. */
static jc_string *charseq_string(int64_t obj) {
  if (obj == 0) jc_throw_null();
  jc_class *k = jc_class_of(obj);
  if (k != NULL && strcmp(k->name, "java/lang/String") == 0)
    return (jc_string *)(intptr_t)obj;
  if (k != NULL && (strcmp(k->name, "java/lang/StringBuilder") == 0 ||
                    strcmp(k->name, "java/lang/StringBuffer") == 0)) {
    jc_sb *sb = (jc_sb *)(intptr_t)obj;
    return str_new_u16(sb->data, sb->len);
  }
  int64_t s = jc_obj_toString(obj);
  return as_str(s);
}

typedef struct {
  uint32_t *p;
  int len, cap;
} u32buf;

static void b_init(u32buf *b) { b->p = NULL; b->len = 0; b->cap = 0; }

static void b_reserve(u32buf *b, int extra) {
  if (b->len + extra <= b->cap) return;
  int cap = b->cap > 0 ? b->cap : 16;
  while (cap < b->len + extra) cap *= 2;
  uint32_t *np = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)cap);
  if (b->p != NULL && b->len > 0) memcpy(np, b->p, sizeof(uint32_t) * (size_t)b->len);
  b->p = np;
  b->cap = cap;
}

static void b_push(u32buf *b, uint32_t cp) {
  b_reserve(b, 1);
  b->p[b->len++] = cp;
}

static uint32_t decode_one(const uint16_t *s, int n, int *i) {
  uint32_t c = s[*i];
  (*i)++;
  if (c >= 0xD800 && c <= 0xDBFF && *i < n) {
    uint32_t d = s[*i];
    if (d >= 0xDC00 && d <= 0xDFFF) {
      (*i)++;
      return 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00);
    }
  }
  return c;
}

static void decode_u16(const uint16_t *s, int n, u32buf *out) {
  for (int i = 0; i < n;) b_push(out, decode_one(s, n, &i));
}

/* ------------------------------------------------------------- data lookup */

static const UniInfo *info_of(uint32_t cp) {
  static const UniInfo unknown = {0, 0, 0, 0, 0};
  if (cp > 0x10FFFF) return &unknown;
  int lo = 0, hi = uni_info_count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) >> 1;
    if (cp < uni_info[mid].lo) hi = mid - 1;
    else if (cp > uni_info[mid].hi) lo = mid + 1;
    else return &uni_info[mid];
  }
  return &unknown;
}

static int has_prop(uint32_t cp, int bit) {
  return (info_of(cp)->props & (1u << bit)) != 0;
}

static const UniSimpleCase *simple_case_of(uint32_t cp) {
  int lo = 0, hi = uni_simple_case_count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) >> 1;
    if (cp < uni_simple_case[mid].cp) hi = mid - 1;
    else if (cp > uni_simple_case[mid].cp) lo = mid + 1;
    else return &uni_simple_case[mid];
  }
  return NULL;
}

static const UniCaseMap *case_map_of(const UniCaseMap *arr, int count, uint32_t cp) {
  int lo = 0, hi = count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) >> 1;
    if (cp < arr[mid].cp) hi = mid - 1;
    else if (cp > arr[mid].cp) lo = mid + 1;
    else return &arr[mid];
  }
  return NULL;
}

static const UniNum *num_of(uint32_t cp) {
  int lo = 0, hi = uni_num_count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) >> 1;
    if (cp < uni_num[mid].cp) hi = mid - 1;
    else if (cp > uni_num[mid].cp) lo = mid + 1;
    else return &uni_num[mid];
  }
  return NULL;
}

static uint8_t ccc_of(uint32_t cp) {
  int lo = 0, hi = uni_ccc_count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) >> 1;
    if (cp < uni_ccc[mid].cp) hi = mid - 1;
    else if (cp > uni_ccc[mid].cp) lo = mid + 1;
    else return uni_ccc[mid].ccc;
  }
  return 0;
}

/* ------------------------------------------------------- Character query */

int32_t jc_char_isDigit(int32_t c) { return has_prop((uint32_t)c, 0); }
int32_t jc_char_isLetter(int32_t c) { return has_prop((uint32_t)c, 1); }
int32_t jc_char_isLetterOrDigit(int32_t c) { return has_prop((uint32_t)c, 2); }
int32_t jc_char_isJavaIdentifierStart(int32_t c) { return has_prop((uint32_t)c, 3); }
int32_t jc_char_isJavaIdentifierPart(int32_t c) { return has_prop((uint32_t)c, 4); }
int32_t jc_char_isUnicodeIdentifierStart(int32_t c) { return has_prop((uint32_t)c, 5); }
int32_t jc_char_isUnicodeIdentifierPart(int32_t c) { return has_prop((uint32_t)c, 6); }
int32_t jc_char_isIdentifierIgnorable(int32_t c) { return has_prop((uint32_t)c, 7); }
int32_t jc_char_isISOControl(int32_t c) { return has_prop((uint32_t)c, 8); }
int32_t jc_char_isSpaceChar(int32_t c) { return has_prop((uint32_t)c, 9); }
int32_t jc_char_isWhitespace(int32_t c) { return has_prop((uint32_t)c, 10); }
int32_t jc_char_isUpperCase(int32_t c) { return has_prop((uint32_t)c, 11); }
int32_t jc_char_isLowerCase(int32_t c) { return has_prop((uint32_t)c, 12); }
int32_t jc_char_isTitleCase(int32_t c) { return has_prop((uint32_t)c, 13); }
int32_t jc_char_isAlphabetic(int32_t c) { return has_prop((uint32_t)c, 14); }
int32_t jc_char_isIdeographic(int32_t c) { return has_prop((uint32_t)c, 15); }
int32_t jc_char_isMirrored(int32_t c) { return has_prop((uint32_t)c, 16); }
int32_t jc_char_isEmoji(int32_t c) { return has_prop((uint32_t)c, 17); }
int32_t jc_char_isEmojiComponent(int32_t c) { return has_prop((uint32_t)c, 18); }
int32_t jc_char_isEmojiModifier(int32_t c) { return has_prop((uint32_t)c, 19); }
int32_t jc_char_isEmojiModifierBase(int32_t c) { return has_prop((uint32_t)c, 20); }
int32_t jc_char_isEmojiPresentation(int32_t c) { return has_prop((uint32_t)c, 21); }
int32_t jc_char_isExtendedPictographic(int32_t c) { return has_prop((uint32_t)c, 22); }
int32_t jc_char_isDefined(int32_t c) { return info_of((uint32_t)c)->cat != 0; }
int32_t jc_char_isSpace(int32_t c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\f' || c == '\r';
}
int32_t jc_char_isJavaLetter(int32_t c) { return jc_char_isJavaIdentifierStart(c); }
int32_t jc_char_isJavaLetterOrDigit(int32_t c) { return jc_char_isJavaIdentifierPart(c); }

int32_t jc_char_getType(int32_t c) { return (int32_t)info_of((uint32_t)c)->cat; }
int32_t jc_char_getDirectionality(int32_t c) {
  return (int32_t)info_of((uint32_t)c)->dir - 1;
}

int32_t jc_char_digit(int32_t c, int32_t radix) {
  if (radix < 2 || radix > 36) return -1;
  const UniNum *n = num_of((uint32_t)c);
  if (n == NULL || n->digit < 0 || n->digit >= radix) return -1;
  return n->digit;
}

int32_t jc_char_getNumericValue(int32_t c) {
  const UniNum *n = num_of((uint32_t)c);
  return n != NULL ? n->numeric : -1;
}

int32_t jc_char_forDigit(int32_t digit, int32_t radix) {
  if (radix < 2 || radix > 36 || digit < 0 || digit >= radix) return 0;
  if (digit < 10) return '0' + digit;
  return 'a' + digit - 10;
}

int32_t jc_char_hashCode(int32_t c) { return c; }
int32_t jc_char_reverseBytes(int32_t c) {
  uint32_t u = (uint32_t)c & 0xFFFF;
  return (int32_t)(((u & 0xFF) << 8) | ((u >> 8) & 0xFF));
}

/* ------------------------------------------------------- simple case maps */

int32_t jc_char_toUpperCase(int32_t c) {
  const UniSimpleCase *s = simple_case_of((uint32_t)c);
  return s != NULL ? (int32_t)s->upper : c;
}
int32_t jc_char_toLowerCase(int32_t c) {
  const UniSimpleCase *s = simple_case_of((uint32_t)c);
  return s != NULL ? (int32_t)s->lower : c;
}
int32_t jc_char_toTitleCase(int32_t c) {
  const UniSimpleCase *s = simple_case_of((uint32_t)c);
  return s != NULL ? (int32_t)s->title : c;
}

/* ---------------------------------------------------- code point ranges */

int32_t jc_char_isValidCodePoint(int32_t cp) { return cp >= 0 && cp <= 0x10FFFF; }
int32_t jc_char_isBMPCodePoint(int32_t cp) { return cp >= 0 && cp <= 0xFFFF; }
int32_t jc_char_isSupplementaryCodePoint(int32_t cp) { return cp >= 0x10000 && cp <= 0x10FFFF; }
int32_t jc_char_isHighSurrogate(int32_t c) { return c >= 0xD800 && c <= 0xDBFF; }
int32_t jc_char_isLowSurrogate(int32_t c) { return c >= 0xDC00 && c <= 0xDFFF; }
int32_t jc_char_isSurrogate(int32_t c) { return c >= 0xD800 && c <= 0xDFFF; }
int32_t jc_char_isSurrogatePair(int32_t hi, int32_t lo) {
  return jc_char_isHighSurrogate(hi) && jc_char_isLowSurrogate(lo);
}
int32_t jc_char_toCodePoint(int32_t hi, int32_t lo) {
  return 0x10000 + ((hi - 0xD800) << 10) + (lo - 0xDC00);
}
int32_t jc_char_charCount(int32_t cp) { return cp >= 0x10000 ? 2 : 1; }
int32_t jc_char_highSurrogate(int32_t cp) { return 0xD800 + ((cp - 0x10000) >> 10); }
int32_t jc_char_lowSurrogate(int32_t cp) { return 0xDC00 + ((cp - 0x10000) & 0x3FF); }

int64_t jc_char_toString_cp(int32_t cp) {
  if (!jc_char_isValidCodePoint(cp)) throw_iae("invalid code point");
  uint32_t u = (uint32_t)cp;
  return str_from_cps(&u, 1);
}

int64_t jc_char_toChars(int32_t cp) {
  if (!jc_char_isValidCodePoint(cp)) throw_iae("invalid code point");
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[C"), cp >= 0x10000 ? 2 : 1, 2);
  uint16_t *out = (uint16_t *)a->data;
  if (cp >= 0x10000) {
    out[0] = (uint16_t)jc_char_highSurrogate(cp);
    out[1] = (uint16_t)jc_char_lowSurrogate(cp);
  } else {
    out[0] = (uint16_t)cp;
  }
  return (int64_t)(intptr_t)a;
}

int32_t jc_char_toChars_into(int32_t cp, int64_t arr, int32_t idx) {
  if (!jc_char_isValidCodePoint(cp)) throw_iae("invalid code point");
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  int n = cp >= 0x10000 ? 2 : 1;
  if (idx < 0 || idx + n > a->length) jc_throw_aioobe();
  uint16_t *out = (uint16_t *)a->data;
  if (n == 2) {
    out[idx] = (uint16_t)jc_char_highSurrogate(cp);
    out[idx + 1] = (uint16_t)jc_char_lowSurrogate(cp);
  } else {
    out[idx] = (uint16_t)cp;
  }
  return n;
}

static int32_t cp_at_units(const uint16_t *u, int32_t len, int32_t i, int32_t limit) {
  if (limit < 0 || limit > len) limit = len;
  if (i < 0 || i >= limit) throw_sioobe("index out of range");
  uint32_t c = u[i];
  if (c >= 0xD800 && c <= 0xDBFF && i + 1 < limit) {
    uint32_t d = u[i + 1];
    if (d >= 0xDC00 && d <= 0xDFFF) return (int32_t)(0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00));
  }
  return (int32_t)c;
}

static int32_t cp_before_units(const uint16_t *u, int32_t len, int32_t i, int32_t start) {
  if (start < 0) start = 0;
  if (i <= start || i > len) throw_sioobe("index out of range");
  uint32_t c = u[i - 1];
  if (c >= 0xDC00 && c <= 0xDFFF && i - 2 >= start) {
    uint32_t h = u[i - 2];
    if (h >= 0xD800 && h <= 0xDBFF) return (int32_t)(0x10000 + ((h - 0xD800) << 10) + (c - 0xDC00));
  }
  return (int32_t)c;
}

static int32_t cp_count_units(const uint16_t *u, int32_t len, int32_t begin, int32_t end) {
  if (begin < 0 || end > len || begin > end) throw_sioobe("range out of bounds");
  int32_t n = 0;
  for (int32_t i = begin; i < end; i++) {
    uint16_t c = u[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < end) {
      uint16_t d = u[i + 1];
      if (d >= 0xDC00 && d <= 0xDFFF) i++;
    }
    n++;
  }
  return n;
}

static int32_t offset_units(const uint16_t *u, int32_t len, int32_t index, int32_t off) {
  if (index < 0 || index > len) throw_sioobe("index out of range");
  int32_t i = index;
  if (off >= 0) {
    while (off-- > 0) {
      if (i >= len) throw_sioobe("offset out of range");
      if (u[i] >= 0xD800 && u[i] <= 0xDBFF && i + 1 < len &&
          u[i + 1] >= 0xDC00 && u[i + 1] <= 0xDFFF) i += 2;
      else i++;
    }
  } else {
    while (off++ < 0) {
      if (i <= 0) throw_sioobe("offset out of range");
      if (i >= 2 && u[i - 1] >= 0xDC00 && u[i - 1] <= 0xDFFF &&
          u[i - 2] >= 0xD800 && u[i - 2] <= 0xDBFF) i -= 2;
      else i--;
    }
  }
  return i;
}

int32_t jc_char_codePointAt_seq(int64_t seq, int32_t i) {
  jc_string *s = charseq_string(seq);
  return cp_at_units(s->chars, s->length, i, s->length);
}
int32_t jc_char_codePointBefore_seq(int64_t seq, int32_t i) {
  jc_string *s = charseq_string(seq);
  return cp_before_units(s->chars, s->length, i, 0);
}
int32_t jc_char_codePointCount_seq(int64_t seq, int32_t begin, int32_t end) {
  jc_string *s = charseq_string(seq);
  return cp_count_units(s->chars, s->length, begin, end);
}
int32_t jc_char_offsetByCodePoints_seq(int64_t seq, int32_t index, int32_t off) {
  jc_string *s = charseq_string(seq);
  return offset_units(s->chars, s->length, index, off);
}

static jc_array *char_array_of(int64_t arr) {
  if (arr == 0) jc_throw_null();
  return (jc_array *)(intptr_t)arr;
}

int32_t jc_char_codePointAt_arr(int64_t arr, int32_t i) {
  jc_array *a = char_array_of(arr);
  return cp_at_units((const uint16_t *)a->data, a->length, i, a->length);
}
int32_t jc_char_codePointAt_arr_range(int64_t arr, int32_t start, int32_t limit) {
  jc_array *a = char_array_of(arr);
  if (start < 0 || limit > a->length || start > limit) throw_sioobe("range out of bounds");
  return cp_at_units((const uint16_t *)a->data, a->length, start, limit);
}
int32_t jc_char_codePointBefore_arr(int64_t arr, int32_t i) {
  jc_array *a = char_array_of(arr);
  return cp_before_units((const uint16_t *)a->data, a->length, i, 0);
}
int32_t jc_char_codePointBefore_arr_range(int64_t arr, int32_t start, int32_t limit) {
  jc_array *a = char_array_of(arr);
  if (start < 0 || limit > a->length || start > limit) throw_sioobe("range out of bounds");
  return cp_before_units((const uint16_t *)a->data, a->length, limit, start);
}
int32_t jc_char_codePointCount_arr(int64_t arr, int32_t start, int32_t limit) {
  jc_array *a = char_array_of(arr);
  return cp_count_units((const uint16_t *)a->data, a->length, start, limit);
}
int32_t jc_char_offsetByCodePoints_arr(int64_t arr, int32_t start, int32_t count,
                                       int32_t index, int32_t off) {
  jc_array *a = char_array_of(arr);
  if (start < 0 || count < 0 || start + count > a->length) throw_sioobe("range out of bounds");
  int32_t end = start + count;
  if (index < start || index > end) throw_sioobe("index out of range");
  int32_t rel = offset_units((const uint16_t *)a->data + start, count, index - start, off);
  return start + rel;
}

/* --------------------------------------------------------- String helpers */

int32_t jc_str_codePointAt(int64_t s, int32_t i) {
  jc_string *str = as_str(s);
  if (i < 0 || i >= str->length) jc_throw_sioobe_index(i, str->length);
  return cp_at_units(str->chars, str->length, i, str->length);
}
int32_t jc_str_codePointBefore(int64_t s, int32_t i) {
  jc_string *str = as_str(s);
  return cp_before_units(str->chars, str->length, i, 0);
}
int32_t jc_str_codePointCount(int64_t s, int32_t begin, int32_t end) {
  jc_string *str = as_str(s);
  return cp_count_units(str->chars, str->length, begin, end);
}
int32_t jc_str_offsetByCodePoints(int64_t s, int32_t index, int32_t off) {
  jc_string *str = as_str(s);
  return offset_units(str->chars, str->length, index, off);
}

void jc_str_init_codepoints(int64_t s, int64_t arr, int32_t off, int32_t count) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || count < 0 || off + count > a->length) throw_sioobe("range out of bounds");
  const int32_t *cps = (const int32_t *)a->data;
  int64_t sb = jc_sb_new();
  for (int32_t i = 0; i < count; i++) {
    int32_t cp = cps[off + i];
    if (!jc_char_isValidCodePoint(cp)) throw_iae("invalid code point");
    sb_append_cp((jc_sb *)(intptr_t)sb, (uint32_t)cp);
  }
  jc_string *out = (jc_string *)(intptr_t)jc_sb_to_string(sb);
  jc_string *dst = (jc_string *)(intptr_t)s;
  dst->length = out->length;
  dst->hash = 0;
  dst->chars = out->chars;
}

void jc_str_init_seq(int64_t s, int64_t seq) {
  jc_string *src = charseq_string(seq);
  jc_string *dst = (jc_string *)(intptr_t)s;
  dst->length = src->length;
  dst->hash = 0;
  dst->chars = src->chars;
}

void jc_str_getChars(int64_t s, int32_t srcBegin, int32_t srcEnd, int64_t arr, int32_t dstBegin) {
  jc_string *str = as_str(s);
  if (srcBegin < 0 || srcEnd > str->length || srcBegin > srcEnd)
    throw_sioobe("range out of bounds");
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (dstBegin < 0 || dstBegin + (srcEnd - srcBegin) > a->length)
    throw_sioobe("range out of bounds");
  uint16_t *dst = (uint16_t *)a->data;
  if (srcEnd > srcBegin)
    memcpy(dst + dstBegin, str->chars + srcBegin,
           sizeof(uint16_t) * (size_t)(srcEnd - srcBegin));
}

int32_t jc_str_contentEquals(int64_t s, int64_t other) {
  jc_string *a = as_str(s);
  jc_string *b = charseq_string(other);
  if (a->length != b->length) return 0;
  return memcmp(a->chars, b->chars, sizeof(uint16_t) * (size_t)a->length) == 0;
}

int32_t jc_str_indexOf_codePoint(int64_t s, int32_t ch, int32_t from) {
  jc_string *str = as_str(s);
  if (ch < 0 || ch > 0x10FFFF) return -1;
  if (from < 0) from = 0;
  if (from > str->length) return -1;
  if (ch <= 0xFFFF) {
    for (int32_t i = from; i < str->length; i++)
      if (str->chars[i] == (uint16_t)ch) return i;
    return -1;
  }
  uint16_t hi = (uint16_t)jc_char_highSurrogate(ch);
  uint16_t lo = (uint16_t)jc_char_lowSurrogate(ch);
  for (int32_t i = from; i + 1 < str->length; i++)
    if (str->chars[i] == hi && str->chars[i + 1] == lo) return i;
  return -1;
}

int32_t jc_str_lastIndexOf_codePoint(int64_t s, int32_t ch, int32_t from) {
  jc_string *str = as_str(s);
  if (ch < 0 || ch > 0x10FFFF) return -1;
  if (from < 0) return -1;
  if (from >= str->length) from = str->length - 1;
  if (ch <= 0xFFFF) {
    for (int32_t i = from; i >= 0; i--)
      if (str->chars[i] == (uint16_t)ch) return i;
    return -1;
  }
  uint16_t hi = (uint16_t)jc_char_highSurrogate(ch);
  uint16_t lo = (uint16_t)jc_char_lowSurrogate(ch);
  if (from > str->length - 2) from = str->length - 2;
  for (int32_t i = from; i >= 0; i--)
    if (str->chars[i] == hi && str->chars[i + 1] == lo) return i;
  return -1;
}

int32_t jc_string_lastIndexOf_str_from(int64_t s, int64_t sub, int32_t from) {
  jc_string *str = as_str(s);
  jc_string *t = as_str(sub);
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

/* --------------------------------------------------------- case mapping */

static int locale_lang_is(int64_t loc, const char *want) {
  if (loc == 0) {
    /* Default locale is only materialised when java.util.Locale is in the
       compiled world; otherwise fall back to root case rules. */
    if (jc_class_for_name("java/util/Locale") == NULL) return 0;
    loc = jc_locale_getDefault();
  }
  if (loc == 0) return 0;
  int64_t ls = jc_locale_getLanguage(loc);
  if (ls == 0) return 0;
  jc_string *s = as_str(ls);
  char buf[8];
  int n = s->length < 7 ? s->length : 7;
  for (int i = 0; i < n; i++) {
    uint16_t c = s->chars[i];
    if (c >= 'A' && c <= 'Z') c = (uint16_t)(c + 32);
    buf[i] = c < 128 ? (char)c : '?';
  }
  buf[n] = 0;
  return strcmp(buf, want) == 0;
}

static int is_tr_az(int64_t loc) {
  return locale_lang_is(loc, "tr") || locale_lang_is(loc, "az");
}
static int is_lt(int64_t loc) { return locale_lang_is(loc, "lt"); }

static void append_mapped(jc_sb *sb, uint32_t cp, int upper) {
  const UniCaseMap *m = upper ? case_map_of(uni_upper_map, uni_upper_map_count, cp)
                              : case_map_of(uni_lower_map, uni_lower_map_count, cp);
  if (m == NULL) {
    sb_append_cp(sb, cp);
    return;
  }
  for (int i = 0; i < m->len; i++) sb_append_cp(sb, uni_case_pool[m->off + i]);
}

static int is_case_ignorable(uint32_t cp) {
  int cat = info_of(cp)->cat;
  /* Mn, Me, Cf, Lm, Sk plus apostrophe-like case-ignorable chars. */
  if (cat == 6 || cat == 7 || cat == 16 || cat == 4 || cat == 23) return 1;
  return cp == 0x0027 || cp == 0x00AD || cp == 0x2019;
}

static int is_cased(uint32_t cp) {
  return jc_char_isLowerCase((int32_t)cp) || jc_char_isUpperCase((int32_t)cp) ||
         jc_char_isTitleCase((int32_t)cp);
}

static int final_sigma(const uint32_t *cps, int len, int i) {
  int j = i - 1;
  while (j >= 0 && is_case_ignorable(cps[j])) j--;
  if (j < 0 || !is_cased(cps[j])) return 0;
  j = i + 1;
  while (j < len && is_case_ignorable(cps[j])) j++;
  if (j < len && is_cased(cps[j])) return 0;
  return 1;
}

static int nfd_base_has_more_above(uint32_t cp, uint32_t *base) {
  int lo = 0, hi = uni_decomp_count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) >> 1;
    if (cp < uni_decomp[mid].cp) hi = mid - 1;
    else if (cp > uni_decomp[mid].cp) lo = mid + 1;
    else {
      if (uni_decomp[mid].nfdLen < 2) return 0;
      uint32_t first = uni_norm_pool[uni_decomp[mid].nfdOff];
      if (first != 'I' && first != 'J' && first != 0x12E) return 0;
      int second = uni_norm_pool[uni_decomp[mid].nfdOff + 1];
      if (ccc_of(second) == 230) { *base = first; return 1; }
      return 0;
    }
  }
  return 0;
}

static int64_t str_case_map(int64_t s, int64_t loc, int upper) {
  jc_string *str = as_str(s);
  int tr = is_tr_az(loc);
  int lt = is_lt(loc);
  u32buf cps;
  b_init(&cps);
  decode_u16(str->chars, str->length, &cps);
  int64_t out = jc_sb_new();
  jc_sb *sb = (jc_sb *)(intptr_t)out;
  for (int i = 0; i < cps.len; i++) {
    uint32_t cp = cps.p[i];
    uint32_t next = i + 1 < cps.len ? cps.p[i + 1] : 0;
    if (upper) {
      if (tr && cp == 'i') { sb_append_cp(sb, 0x130); continue; }
      if (lt && cp == 0x0307 && i > 0) {
        uint32_t prev = cps.p[i - 1];
        if (prev == 'i' || prev == 'j' || prev == 0x12F || prev == 0x131 || prev == 0x1F0) continue;
      }
      append_mapped(sb, cp, 1);
    } else {
      if (tr) {
        if (cp == 'I') {
          if (next == 0x0307) { sb_append_cp(sb, 'i'); i++; }
          else sb_append_cp(sb, 0x131);
          continue;
        }
        if (cp == 0x130) { sb_append_cp(sb, 'i'); continue; }
      }
      if (cp == 0x03A3 && final_sigma(cps.p, cps.len, i)) {
        sb_append_cp(sb, 0x3C2);
        continue;
      }
      if (lt) {
        uint32_t base = 0;
        if ((cp == 'I' || cp == 'J' || cp == 0x12E) && ccc_of(next) == 230) {
          append_mapped(sb, cp, 0);
          sb_append_cp(sb, 0x0307);
          continue;
        }
        if (nfd_base_has_more_above(cp, &base)) {
          append_mapped(sb, base, 0);
          sb_append_cp(sb, 0x0307);
          /* append the remaining NFD marks after the base */
          int lo = 0, hi = uni_decomp_count - 1;
          while (lo <= hi) {
            int mid = (lo + hi) >> 1;
            if (cp < uni_decomp[mid].cp) hi = mid - 1;
            else if (cp > uni_decomp[mid].cp) lo = mid + 1;
            else {
              for (int k = 1; k < uni_decomp[mid].nfdLen; k++)
                append_mapped(sb, uni_norm_pool[uni_decomp[mid].nfdOff + k], 0);
              break;
            }
          }
          continue;
        }
      }
      append_mapped(sb, cp, 0);
    }
  }
  return jc_sb_to_string(out);
}

int64_t jc_str_toLowerCase(int64_t s) { return str_case_map(s, 0, 0); }
int64_t jc_str_toUpperCase(int64_t s) { return str_case_map(s, 0, 1); }
int64_t jc_str_toLowerCase_locale(int64_t s, int64_t loc) {
  if (loc == 0) jc_throw_null();
  return str_case_map(s, loc, 0);
}
int64_t jc_str_toUpperCase_locale(int64_t s, int64_t loc) {
  if (loc == 0) jc_throw_null();
  return str_case_map(s, loc, 1);
}

int32_t jc_str_equalsIgnoreCase(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_string *x = as_str(a), *y = as_str(b);
  u32buf ba, bb;
  b_init(&ba); b_init(&bb);
  decode_u16(x->chars, x->length, &ba);
  decode_u16(y->chars, y->length, &bb);
  if (ba.len != bb.len) return 0;
  for (int i = 0; i < ba.len; i++) {
    uint32_t c1 = ba.p[i], c2 = bb.p[i];
    if (c1 == c2) continue;
    uint32_t u1 = (uint32_t)jc_char_toUpperCase((int32_t)c1);
    uint32_t u2 = (uint32_t)jc_char_toUpperCase((int32_t)c2);
    if (u1 == u2) continue;
    if ((uint32_t)jc_char_toLowerCase((int32_t)u1) ==
        (uint32_t)jc_char_toLowerCase((int32_t)u2)) continue;
    return 0;
  }
  return 1;
}

int32_t jc_str_compareToIgnoreCase(int64_t a, int64_t b) {
  jc_string *x = as_str(a), *y = as_str(b);
  u32buf ba, bb;
  b_init(&ba); b_init(&bb);
  decode_u16(x->chars, x->length, &ba);
  decode_u16(y->chars, y->length, &bb);
  int n = ba.len < bb.len ? ba.len : bb.len;
  for (int i = 0; i < n; i++) {
    uint32_t c1 = ba.p[i], c2 = bb.p[i];
    if (c1 == c2) continue;
    c1 = (uint32_t)jc_char_toLowerCase(jc_char_toUpperCase((int32_t)c1));
    c2 = (uint32_t)jc_char_toLowerCase(jc_char_toUpperCase((int32_t)c2));
    if (c1 != c2) return c1 < c2 ? -1 : 1;
  }
  return ba.len - bb.len;
}

static int region_matches(int64_t s, int32_t toff, int64_t other, int32_t ooff,
                          int32_t len, int ignoreCase) {
  jc_string *a = as_str(s), *b = as_str(other);
  if (toff < 0 || ooff < 0 || len < 0 || toff + len > a->length || ooff + len > b->length)
    return 0;
  if (!ignoreCase)
    return memcmp(a->chars + toff, b->chars + ooff, sizeof(uint16_t) * (size_t)len) == 0;
  u32buf ba, bb;
  b_init(&ba); b_init(&bb);
  decode_u16(a->chars + toff, len, &ba);
  decode_u16(b->chars + ooff, len, &bb);
  if (ba.len != bb.len) return 0;
  for (int i = 0; i < ba.len; i++) {
    uint32_t c1 = ba.p[i], c2 = bb.p[i];
    if (c1 == c2) continue;
    uint32_t u1 = (uint32_t)jc_char_toUpperCase((int32_t)c1);
    uint32_t u2 = (uint32_t)jc_char_toUpperCase((int32_t)c2);
    if (u1 == u2) continue;
    if ((uint32_t)jc_char_toLowerCase((int32_t)u1) ==
        (uint32_t)jc_char_toLowerCase((int32_t)u2)) continue;
    return 0;
  }
  return 1;
}

int32_t jc_str_regionMatches(int64_t s, int32_t ignoreCase, int32_t toff,
                             int64_t other, int32_t ooff, int32_t len) {
  return region_matches(s, toff, other, ooff, len, ignoreCase != 0);
}
int32_t jc_str_regionMatches_nc(int64_t s, int32_t toff, int64_t other,
                                int32_t ooff, int32_t len) {
  return region_matches(s, toff, other, ooff, len, 0);
}

/* ------------------------------------------------------------ Normalizer */

/* Form ordinals follow java.text.Normalizer.Form: NFD=0, NFC=1, NFKD=2, NFKC=3 */
static int is_hangul_syllable(uint32_t cp) { return cp >= 0xAC00 && cp <= 0xD7A3; }

static void decomp_append(uint32_t cp, int compat, u32buf *out) {
  if (is_hangul_syllable(cp)) {
    uint32_t s = cp - 0xAC00;
    b_push(out, 0x1100 + s / 588);
    b_push(out, 0x1161 + (s % 588) / 28);
    uint32_t t = s % 28;
    if (t != 0) b_push(out, 0x11A7 + t);
    return;
  }
  int lo = 0, hi = uni_decomp_count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) >> 1;
    if (cp < uni_decomp[mid].cp) hi = mid - 1;
    else if (cp > uni_decomp[mid].cp) lo = mid + 1;
    else {
      const UniDecomp *d = &uni_decomp[mid];
      if (compat && d->nfkdLen > 0) {
        for (int i = 0; i < d->nfkdLen; i++) b_push(out, uni_norm_pool[d->nfkdOff + i]);
        return;
      }
      if (!compat && d->nfdLen > 0) {
        for (int i = 0; i < d->nfdLen; i++) b_push(out, uni_norm_pool[d->nfdOff + i]);
        return;
      }
      break;
    }
  }
  b_push(out, cp);
}

static void canonical_order(u32buf *b) {
  for (int i = 1; i < b->len; i++) {
    uint8_t c = ccc_of(b->p[i]);
    if (c == 0) continue;
    int j = i;
    while (j > 0) {
      uint8_t pc = ccc_of(b->p[j - 1]);
      if (pc <= c) break;
      uint32_t tmp = b->p[j];
      b->p[j] = b->p[j - 1];
      b->p[j - 1] = tmp;
      j--;
    }
  }
}

static uint32_t compose_pair(uint32_t a, uint32_t b) {
  if (a >= 0x1100 && a <= 0x1112 && b >= 0x1161 && b <= 0x1175) {
    return 0xAC00 + ((a - 0x1100) * 21 + (b - 0x1161)) * 28;
  }
  if (a >= 0xAC00 && a <= 0xD7A3 && ((a - 0xAC00) % 28) == 0 &&
      b >= 0x11A8 && b <= 0x11C2) {
    return a + (b - 0x11A7);
  }
  uint64_t key = ((uint64_t)a << 21) | b;
  int lo = 0, hi = uni_comp_count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) >> 1;
    if (key < uni_comp[mid].key) hi = mid - 1;
    else if (key > uni_comp[mid].key) lo = mid + 1;
    else return uni_comp[mid].cp;
  }
  return 0;
}

static void compose_buf(u32buf *in, u32buf *out) {
  int starter = -1;
  uint8_t last_ccc = 0;
  for (int i = 0; i < in->len; i++) {
    uint32_t cp = in->p[i];
    uint8_t ccc = ccc_of(cp);
    if (starter >= 0 && (last_ccc < ccc || last_ccc == 0)) {
      uint32_t combined = compose_pair(out->p[starter], cp);
      if (combined != 0) {
        out->p[starter] = combined;
        continue;
      }
    }
    if (ccc == 0) {
      starter = out->len;
      last_ccc = 0;
    } else {
      last_ccc = ccc;
    }
    b_push(out, cp);
  }
}

static int64_t normalize_string(jc_string *src, int formOrd) {
  int compat = (formOrd == 2 || formOrd == 3);
  int compose = (formOrd == 1 || formOrd == 3);
  u32buf in, decomp, comp, ordered;
  b_init(&in); b_init(&decomp); b_init(&comp); b_init(&ordered);
  decode_u16(src->chars, src->length, &in);
  for (int i = 0; i < in.len; i++) decomp_append(in.p[i], compat, &decomp);
  canonical_order(&decomp);
  if (compose) {
    compose_buf(&decomp, &comp);
    return str_from_cps(comp.p, comp.len);
  }
  return str_from_cps(decomp.p, decomp.len);
}

int64_t jc_normalizer_normalize(int64_t seq, int64_t form) {
  if (seq == 0 || form == 0) jc_throw_null();
  jc_string *src = charseq_string(seq);
  int ord = jc_enum_ordinal(form);
  return normalize_string(src, ord);
}

int32_t jc_normalizer_isNormalized(int64_t seq, int64_t form) {
  if (seq == 0 || form == 0) jc_throw_null();
  jc_string *src = charseq_string(seq);
  int ord = jc_enum_ordinal(form);
  int64_t norm = normalize_string(src, ord);
  return jc_str_equals((int64_t)(intptr_t)src, norm);
}

static int64_t form_cache[4];
static const char *const form_names[4] = {"NFD", "NFC", "NFKD", "NFKC"};

int64_t jc_normalizer_form(int32_t ord) {
  if (ord < 0 || ord > 3) return 0;
  if (form_cache[ord] != 0) return form_cache[ord];
  jc_class *k = jc_class_for_name("java/text/Normalizer$Form");
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_enum_init((int64_t)(intptr_t)o,
               jc_string_from_utf8(form_names[ord], (int32_t)strlen(form_names[ord])), ord);
  form_cache[ord] = (int64_t)(intptr_t)o;
  return form_cache[ord];
}

int64_t jc_normalizer_form_values(void) {
  jc_class *k = jc_class_for_name("[Ljava/text/Normalizer$Form;");
  jc_array *a = (jc_array *)jc_newarray(k, 4, 8);
  for (int i = 0; i < 4; i++)
    *(int64_t *)(a->data + (size_t)i * 8) = jc_normalizer_form(i);
  return (int64_t)(intptr_t)a;
}

int64_t jc_normalizer_form_valueOf(int64_t str) {
  if (str == 0) jc_throw_null();
  jc_string *s = as_str(str);
  for (int i = 0; i < 4; i++) {
    jc_string *n = (jc_string *)(intptr_t)jc_enum_name(jc_normalizer_form(i));
    if (n->length == s->length &&
        memcmp(n->chars, s->chars, sizeof(uint16_t) * (size_t)s->length) == 0)
      return jc_normalizer_form(i);
  }
  throw_iae("No enum constant");
  return 0;
}
