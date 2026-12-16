/* Complete java.text formatting and parsing:
   DecimalFormat/NumberFormat, ChoiceFormat, MessageFormat,
   SimpleDateFormat/DateFormat, ParsePosition, FieldPosition,
   AttributedCharacterIterator/AttributedString and Format.Field values. */
#include "jc.h"
#include "jc_big.h"

#include <ctype.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------- helpers */

static jc_string *as_str(int64_t s) {
  if (s == 0) jc_throw_null();
  return (jc_string *)(intptr_t)s;
}

static int64_t str_new(const char *bytes, int32_t len) { return jc_string_from_utf8(bytes, len); }
static int64_t str_cstr(const char *bytes) { return str_new(bytes, (int32_t)strlen(bytes)); }

static char *to_utf8(int64_t s) {
  if (s == 0) return NULL;
  jc_string *str = as_str(s);
  char *out = (char *)GC_MALLOC((size_t)str->length * 3 + 1);
  size_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < str->length) {
      uint32_t d = str->chars[i + 1];
      if (d >= 0xDC00 && d <= 0xDFFF) {
        c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00);
        i++;
      }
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

static int32_t utf8_cp(int32_t cp, char *out) {
  if (cp < 0x80) { out[0] = (char)cp; return 1; }
  if (cp < 0x800) {
    out[0] = (char)(0xC0 | (cp >> 6)); out[1] = (char)(0x80 | (cp & 0x3F)); return 2;
  }
  if (cp < 0x10000) {
    out[0] = (char)(0xE0 | (cp >> 12)); out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[2] = (char)(0x80 | (cp & 0x3F)); return 3;
  }
  out[0] = (char)(0xF0 | (cp >> 18)); out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
  out[2] = (char)(0x80 | ((cp >> 6) & 0x3F)); out[3] = (char)(0x80 | (cp & 0x3F));
  return 4;
}

/* Buf is a UTF-8 output buffer that also tracks Java (UTF-16) length. */
typedef struct {
  char *p;
  size_t len, cap;
  int32_t u16;
} Buf;

static void buf_init(Buf *b) {
  b->cap = 64;
  b->p = (char *)GC_MALLOC(b->cap);
  b->len = 0;
  b->u16 = 0;
  b->p[0] = '\0';
}

static void buf_reserve(Buf *b, size_t extra) {
  if (b->len + extra + 1 <= b->cap) return;
  size_t cap = b->cap ? b->cap : 64;
  while (cap < b->len + extra + 1) cap *= 2;
  char *np = (char *)GC_MALLOC(cap);
  if (b->p && b->len) memcpy(np, b->p, b->len);
  b->p = np;
  b->cap = cap;
}

static void buf_bytes(Buf *b, const char *s, size_t n) {
  buf_reserve(b, n);
  memcpy(b->p + b->len, s, n);
  b->len += n;
  b->p[b->len] = '\0';
  /* Count UTF-16 code units represented by these bytes. */
  size_t i = 0;
  while (i < n) {
    unsigned char c = (unsigned char)s[i];
    int bytes = c < 0x80 ? 1 : (c < 0xE0 ? 2 : (c < 0xF0 ? 3 : 4));
    int cp = 0;
    if (bytes == 1) cp = c;
    else if (bytes == 2 && i + 1 < n) cp = ((c & 0x1F) << 6) | ((unsigned char)s[i + 1] & 0x3F);
    else if (bytes == 3 && i + 2 < n)
      cp = ((c & 0x0F) << 12) | (((unsigned char)s[i + 1] & 0x3F) << 6) |
           ((unsigned char)s[i + 2] & 0x3F);
    else if (bytes == 4 && i + 3 < n)
      cp = ((c & 0x07) << 18) | (((unsigned char)s[i + 1] & 0x3F) << 12) |
           (((unsigned char)s[i + 2] & 0x3F) << 6) | ((unsigned char)s[i + 3] & 0x3F);
    else bytes = 1;
    if (i + (size_t)bytes > n) bytes = (int)(n - i);
    b->u16 += cp >= 0x10000 ? 2 : 1;
    i += (size_t)bytes;
  }
}

static void buf_cstr(Buf *b, const char *s) { buf_bytes(b, s, strlen(s)); }
static void buf_cp(Buf *b, int32_t cp) {
  char tmp[4];
  int n = utf8_cp(cp, tmp);
  buf_bytes(b, tmp, (size_t)n);
}
static void buf_str(Buf *b, int64_t s) {
  char *u = to_utf8(s);
  if (u) buf_cstr(b, u);
}
static void buf_i64(Buf *b, int64_t v) {
  char tmp[32];
  snprintf(tmp, sizeof tmp, "%lld", (long long)v);
  buf_cstr(b, tmp);
}
static int64_t buf_string(Buf *b) { return str_new(b->p, (int32_t)b->len); }
static void buf_put_str(int64_t sb, int64_t s) {
  if (sb == 0) jc_throw_null();
  if (s == 0) return;
  jc_sb_append_str(sb, s);
}

static int64_t buf_to_sb(Buf *b, int64_t sb) {
  buf_put_str(sb, buf_string(b));
  return sb;
}

static int class_is(jc_class *k, const char *name) {
  for (; k != NULL; k = k->super) {
    if (strcmp(k->name, name) == 0) return 1;
  }
  return 0;
}

static int is_format_class(int64_t o, const char *name) {
  if (o == 0) return 0;
  return class_is(jc_class_of(o), name);
}

static int family_is(int64_t o, const char *name) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  if (class_is(k, name)) return 1;
  if (strcmp(name, "java/text/NumberFormat") == 0 &&
      (class_is(k, "java/text/DecimalFormat") || class_is(k, "java/text/ChoiceFormat")))
    return 1;
  if (strcmp(name, "java/text/DateFormat") == 0 && class_is(k, "java/text/SimpleDateFormat"))
    return 1;
  return 0;
}

static int starts_with(const char *s, size_t len, size_t pos, const char *pat) {
  size_t n = strlen(pat);
  return pos + n <= len && memcmp(s + pos, pat, n) == 0;
}

/* Advance a UTF-8 parse cursor and track the Java UTF-16 index. */
typedef struct {
  const char *s;
  size_t len, pos;
  int32_t u16;
} PCursor;

static int pc_advance(PCursor *c, size_t bytes) {
  if (c->pos + bytes > c->len) return 0;
  size_t end = c->pos + bytes, i = c->pos;
  while (i < end) {
    unsigned char ch = (unsigned char)c->s[i];
    int n = ch < 0x80 ? 1 : (ch < 0xE0 ? 2 : (ch < 0xF0 ? 3 : 4));
    if (i + (size_t)n > end) n = (int)(end - i);
    c->u16 += n == 4 ? 2 : 1;
    i += (size_t)n;
  }
  c->pos = end;
  return 1;
}

static int pc_match(PCursor *c, const char *lit) {
  size_t n = strlen(lit);
  if (c->pos + n > c->len || memcmp(c->s + c->pos, lit, n) != 0) return 0;
  pc_advance(c, n);
  return 1;
}

static size_t utf16_to_utf8_offset(jc_string *s, int32_t u16pos) {
  /* Encode s->chars[0:u16pos] to UTF-8 and return the byte count. */
  size_t n = 0;
  char tmp[4];
  for (int32_t i = 0; i < u16pos && i < s->length; i++) {
    uint32_t c = s->chars[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < s->length) {
      uint32_t d = s->chars[i + 1];
      if (d >= 0xDC00 && d <= 0xDFFF) {
        c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00);
        i++;
      }
    }
    n += (size_t)utf8_cp((int32_t)c, tmp);
  }
  return n;
}

static void throw_parse_exception(int64_t text, int32_t offset, const char *msg) {
  (void)text;
  jc_class *k = jc_class_for_name("java/text/ParseException");
  if (k == NULL) k = jc_class_for_name("java/lang/Exception");
  jc_object *o = (jc_object *)jc_alloc(k);
  int64_t off = offset;
  (void)off;
  int64_t m = str_cstr(msg ? msg : "parse error");
  jc_throwable_init((int64_t)(intptr_t)o, m);
  *(int32_t *)((char *)o + 40) = offset;
  jc_throw((int64_t)(intptr_t)o);
}

static void throw_iae(const char *msg) {
  jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), msg);
}

static void throw_arithmetic(const char *msg) {
  jc_throw_class(jc_class_for_name("java/lang/ArithmeticException"), msg);
}

/* ------------------------------------------- ParsePosition / FieldPosition */

typedef struct {
  int32_t index;
  int32_t error_index;
} jc_pp;

static jc_pp *pp_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_pp *p = *(jc_pp **)((char *)(intptr_t)o + 8);
  if (p == NULL) jc_throw_null();
  return p;
}

void jc_parsepos_init(int64_t o, int32_t index) {
  jc_pp *p = (jc_pp *)GC_MALLOC(sizeof(jc_pp));
  p->index = index;
  p->error_index = -1;
  *(jc_pp **)((char *)(intptr_t)o + 8) = p;
}
int32_t jc_parsepos_getIndex(int64_t o) { return pp_of(o)->index; }
void jc_parsepos_setIndex(int64_t o, int32_t v) { pp_of(o)->index = v; }
int32_t jc_parsepos_getErrorIndex(int64_t o) { return pp_of(o)->error_index; }
void jc_parsepos_setErrorIndex(int64_t o, int32_t v) { pp_of(o)->error_index = v; }

static int64_t make_parse_position(int32_t index) {
  jc_class *k = jc_class_for_name("java/text/ParsePosition");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  jc_parsepos_init(o, index);
  return o;
}

int32_t jc_parsepos_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  if (!is_format_class(a, "java/text/ParsePosition") ||
      !is_format_class(b, "java/text/ParsePosition")) return 0;
  jc_pp *x = pp_of(a), *y = pp_of(b);
  return x->index == y->index && x->error_index == y->error_index;
}
int32_t jc_parsepos_hashCode(int64_t o) {
  jc_pp *p = pp_of(o);
  return p->index + p->error_index * 31;
}
int64_t jc_parsepos_toString(int64_t o) {
  jc_pp *p = pp_of(o);
  char buf[128];
  snprintf(buf, sizeof buf, "java.text.ParsePosition[index=%d,errorIndex=%d]", p->index, p->error_index);
  return str_cstr(buf);
}

typedef struct {
  int64_t attr;
  int32_t field;
  int32_t begin;
  int32_t end;
  int32_t set;
} jc_fp;

static jc_fp *fp_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_fp *p = *(jc_fp **)((char *)(intptr_t)o + 8);
  if (p == NULL) jc_throw_null();
  return p;
}

static void fp_init_common(int64_t o, int64_t attr, int32_t field) {
  jc_fp *p = (jc_fp *)GC_MALLOC(sizeof(jc_fp));
  p->attr = attr;
  p->field = field;
  p->begin = 0;
  p->end = 0;
  p->set = 0;
  *(jc_fp **)((char *)(intptr_t)o + 8) = p;
}
void jc_fieldpos_init_field(int64_t o, int32_t field) { fp_init_common(o, 0, field); }
void jc_fieldpos_init_attr(int64_t o, int64_t attr) { fp_init_common(o, attr, -1); }
void jc_fieldpos_init_attr_field(int64_t o, int64_t attr, int32_t field) {
  fp_init_common(o, attr, field);
}
int64_t jc_fieldpos_getFieldAttribute(int64_t o) { return fp_of(o)->attr; }
int32_t jc_fieldpos_getField(int64_t o) { return fp_of(o)->field; }
int32_t jc_fieldpos_getBeginIndex(int64_t o) { return fp_of(o)->begin; }
int32_t jc_fieldpos_getEndIndex(int64_t o) { return fp_of(o)->end; }
void jc_fieldpos_setBeginIndex(int64_t o, int32_t v) { fp_of(o)->begin = v; }
void jc_fieldpos_setEndIndex(int64_t o, int32_t v) { fp_of(o)->end = v; }

static int attr_equal(int64_t a, int64_t b);

static int fp_matches(jc_fp *fp, int64_t attr, int32_t field) {
  if (fp == NULL) return 0;
  if (fp->attr != 0) {
    if (attr == 0) return 0;
    return fp->attr == attr || attr_equal(fp->attr, attr);
  }
  return field >= 0 && fp->field == field;
}

static void fp_mark(jc_fp *fp, int64_t attr, int32_t field, int32_t start, int32_t end) {
  if (fp == NULL || fp->set) return;
  if (fp_matches(fp, attr, field)) {
    fp->begin = start;
    fp->end = end;
    fp->set = 1;
  }
}

int32_t jc_fieldpos_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  if (!is_format_class(a, "java/text/FieldPosition") ||
      !is_format_class(b, "java/text/FieldPosition")) return 0;
  jc_fp *x = fp_of(a), *y = fp_of(b);
  if (x->field != y->field || x->begin != y->begin || x->end != y->end) return 0;
  if (x->attr == y->attr) return 1;
  return attr_equal(x->attr, y->attr);
}
int32_t jc_fieldpos_hashCode(int64_t o) {
  jc_fp *p = fp_of(o);
  int32_t h = p->field + p->begin * 31 + p->end * 37;
  if (p->attr != 0) h ^= (int32_t)((uint64_t)p->attr >> 4);
  return h;
}
int64_t jc_fieldpos_toString(int64_t o) {
  jc_fp *p = fp_of(o);
  Buf b;
  buf_init(&b);
  buf_cstr(&b, "java.text.FieldPosition[field=");
  buf_i64(&b, p->field);
  buf_cstr(&b, ",attribute=");
  if (p->attr != 0) buf_str(&b, jc_obj_toString(p->attr));
  else buf_cstr(&b, "null");
  buf_cstr(&b, ",beginIndex=");
  buf_i64(&b, p->begin);
  buf_cstr(&b, ",endIndex=");
  buf_i64(&b, p->end);
  buf_cstr(&b, "]");
  return buf_string(&b);
}

void jc_parseexception_init(int64_t o, int64_t msg, int32_t offset) {
  jc_throwable_init(o, msg);
  *(int32_t *)((char *)(intptr_t)o + 40) = offset;
}
int32_t jc_parseexception_getErrorOffset(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + 40);
}

/* ------------------------------------------- Attribute / Format.Field */

typedef struct {
  int64_t name;
  int32_t cal_field;
  int32_t kind;
} jc_attr;

static jc_attr *attr_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_attr *a = *(jc_attr **)((char *)(intptr_t)o + 8);
  if (a == NULL) jc_throw_null();
  return a;
}

void jc_attr_init(int64_t o, int64_t name) {
  if (name == 0) jc_throw_null();
  jc_attr *a = (jc_attr *)GC_MALLOC(sizeof(jc_attr));
  a->name = name;
  a->cal_field = -1;
  a->kind = -1;
  *(jc_attr **)((char *)(intptr_t)o + 8) = a;
}

static const char *attr_kind_name(int kind) {
  switch (kind) {
    case 0: return "language";
    case 1: return "reading";
    case 2: return "input_method_segment";
    case 10: return "era";
    case 11: return "year";
    case 12: return "month";
    case 13: return "day of month";
    case 14: return "hour of day 1";
    case 15: return "hour of day";
    case 16: return "minute";
    case 17: return "second";
    case 18: return "millisecond";
    case 19: return "day of week";
    case 20: return "day of year";
    case 21: return "day of week in month";
    case 22: return "week of year";
    case 23: return "week of month";
    case 24: return "am pm";
    case 25: return "hour 1";
    case 26: return "hour";
    case 27: return "time zone";
    case 30: return "integer";
    case 31: return "fraction";
    case 32: return "exponent";
    case 33: return "decimal separator";
    case 34: return "sign";
    case 35: return "grouping separator";
    case 36: return "exponent symbol";
    case 37: return "percent";
    case 38: return "per mille";
    case 39: return "currency";
    case 40: return "exponent sign";
    case 41: return "prefix";
    case 42: return "suffix";
    case 45: return "message argument field";
    default: return "";
  }
}

static const char *attr_kind_class(int kind) {
  if (kind < 10) return "java/text/AttributedCharacterIterator$Attribute";
  if (kind < 30) return "java/text/DateFormat$Field";
  if (kind < 45) return "java/text/NumberFormat$Field";
  return "java/text/MessageFormat$Field";
}

static int32_t attr_kind_cal(int kind) {
  switch (kind) {
    case 10: return 0;
    case 11: return 1;
    case 12: return 2;
    case 13: return 5;
    case 14: return -1;
    case 15: return 11;
    case 16: return 12;
    case 17: return 13;
    case 18: return 14;
    case 19: return 7;
    case 20: return 6;
    case 21: return 8;
    case 22: return 3;
    case 23: return 4;
    case 24: return 9;
    case 25: return -1;
    case 26: return 10;
    case 27: return -1;
    default: return -1;
  }
}

static int64_t g_attr_cache[64];

int64_t jc_attr_const(int32_t kind) {
  if (kind < 0 || kind >= 64) return 0;
  if (g_attr_cache[kind] != 0) return g_attr_cache[kind];
  const char *cls = attr_kind_class(kind);
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/text/AttributedCharacterIterator$Attribute");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  jc_attr *a = (jc_attr *)GC_MALLOC(sizeof(jc_attr));
  a->name = str_cstr(attr_kind_name(kind));
  a->kind = kind;
  a->cal_field = kind >= 10 && kind < 30 ? attr_kind_cal(kind) : -1;
  *(jc_attr **)((char *)(intptr_t)o + 8) = a;
  g_attr_cache[kind] = o;
  return o;
}

int64_t jc_attr_getName(int64_t o) { return attr_of(o)->name; }

int32_t jc_attr_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_attr *x = attr_of(a), *y = attr_of(b);
  if (jc_class_of(a) != jc_class_of(b)) return 0;
  return jc_str_equals(x->name, y->name);
}

static int attr_equal(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_attr *x = attr_of(a), *y = attr_of(b);
  if (jc_class_of(a) != jc_class_of(b)) return 0;
  return jc_str_equals(x->name, y->name);
}

static int val_equal(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_class *ka = jc_class_of(a), *kb = jc_class_of(b);
  if (ka == kb && strcmp(ka->name, "java/lang/String") == 0) return jc_str_equals(a, b);
  return jc_obj_equals(a, b);
}

int32_t jc_attr_hashCode(int64_t o) {
  jc_attr *a = attr_of(o);
  int32_t h = jc_str_hashCode(a->name);
  jc_class *k = jc_class_of(o);
  int32_t ch = 0;
  for (const char *p = k->name; *p; p++) ch = ch * 31 + (unsigned char)*p;
  return h ^ ch;
}

int64_t jc_attr_toString(int64_t o) {
  jc_attr *a = attr_of(o);
  Buf b;
  buf_init(&b);
  const char *n = jc_class_of(o)->name;
  for (; *n; n++) {
    if (*n == '/') buf_cstr(&b, ".");
    else {
      char t[2] = {*n, 0};
      buf_cstr(&b, t);
    }
  }
  buf_cstr(&b, "(");
  buf_str(&b, a->name);
  buf_cstr(&b, ")");
  return buf_string(&b);
}

int32_t jc_datefield_getCalendarField(int64_t o) {
  if (o == 0) jc_throw_null();
  return attr_of(o)->cal_field;
}

int64_t jc_datefield_ofCalendarField(int32_t f) {
  static const int map[15] = {10, 11, 12, 22, 23, 13, 20, 19, 21, 24, 26, 15, 16, 17, 18};
  if (f < 0 || f >= 15) return 0;
  return jc_attr_const(map[f]);
}

/* ------------------------------------------- AttributedString / Iterator */

typedef struct {
  int64_t key;
  int64_t value;
  int32_t start;
  int32_t end;
} AttrSpan;

typedef struct {
  int64_t text;
  AttrSpan *spans;
  int32_t count;
  int32_t cap;
} AttrStr;

static AttrStr *attrstr_of(int64_t o) {
  if (o == 0) jc_throw_null();
  AttrStr *s = *(AttrStr **)((char *)(intptr_t)o + 8);
  if (s == NULL) jc_throw_null();
  return s;
}

static void attrstr_init_state(int64_t o, int64_t text) {
  if (text == 0) jc_throw_null();
  AttrStr *s = (AttrStr *)GC_MALLOC(sizeof(AttrStr));
  s->text = text;
  s->spans = NULL;
  s->count = 0;
  s->cap = 0;
  *(AttrStr **)((char *)(intptr_t)o + 8) = s;
}

void jc_as_init_str(int64_t o, int64_t text) { attrstr_init_state(o, text); }

void jc_as_init_map(int64_t o, int64_t text, int64_t map) {
  attrstr_init_state(o, text);
  if (map != 0) {
    jc_string *ts = as_str(text);
    jc_as_addAttributes(o, map, 0, ts->length);
  }
}

static void attrstr_add_span(AttrStr *s, int64_t key, int64_t value, int32_t start, int32_t end) {
  if (start >= end) return;
  int32_t n = 0;
  AttrSpan *ns = (AttrSpan *)GC_MALLOC(sizeof(AttrSpan) * (size_t)(s->count + 3));
  for (int32_t i = 0; i < s->count; i++) {
    AttrSpan sp = s->spans[i];
    if (sp.key != key || !attr_equal(sp.key, key)) {
      ns[n++] = sp;
      continue;
    }
    if (sp.end <= start || sp.start >= end) {
      ns[n++] = sp;
      continue;
    }
    if (sp.start < start) {
      AttrSpan left = sp;
      left.end = start;
      ns[n++] = left;
    }
    if (sp.end > end) {
      AttrSpan right = sp;
      right.start = end;
      ns[n++] = right;
    }
  }
  AttrSpan add;
  add.key = key;
  add.value = value;
  add.start = start;
  add.end = end;
  ns[n++] = add;
  s->spans = ns;
  s->count = n;
  s->cap = n;
}

void jc_as_addAttribute_all(int64_t o, int64_t key, int64_t value) {
  if (key == 0 || value == 0) jc_throw_null();
  AttrStr *s = attrstr_of(o);
  jc_string *ts = as_str(s->text);
  attrstr_add_span(s, key, value, 0, ts->length);
}
void jc_as_addAttribute_range(int64_t o, int64_t key, int64_t value, int32_t start, int32_t end) {
  if (key == 0 || value == 0) jc_throw_null();
  AttrStr *s = attrstr_of(o);
  jc_string *ts = as_str(s->text);
  if (start < 0 || end > ts->length || start >= end) throw_iae("invalid attribute range");
  attrstr_add_span(s, key, value, start, end);
}
void jc_as_addAttributes(int64_t o, int64_t map, int32_t start, int32_t end) {
  if (map == 0) jc_throw_null();
  AttrStr *s = attrstr_of(o);
  jc_string *ts = as_str(s->text);
  if (start < 0 || end > ts->length || start >= end) throw_iae("invalid attribute range");
  jc_map *m = (jc_map *)(intptr_t)map;
  for (int32_t i = 0; i < m->size; i++) {
    if (m->keys[i] == 0) continue;
    attrstr_add_span(s, m->keys[i], m->vals[i], start, end);
  }
}

/* Returns the attribute value active at pos for key, or 0 if absent. */
static int64_t attrstr_value_at(AttrStr *s, int32_t pos, int64_t key, int *found) {
  int64_t val = 0;
  *found = 0;
  for (int32_t i = s->count - 1; i >= 0; i--) {
    AttrSpan *sp = &s->spans[i];
    if (sp->start <= pos && pos < sp->end && attr_equal(sp->key, key)) {
      val = sp->value;
      *found = 1;
      return val;
    }
  }
  return 0;
}

static int attrstr_key_seen(AttrSpan *spans, int32_t count, int64_t key) {
  for (int32_t i = 0; i < count; i++) if (attr_equal(spans[i].key, key)) return 1;
  return 0;
}

static int32_t attrstr_run_start(AttrStr *s, int32_t idx, int64_t *keys, int nkeys, int all) {
  if (idx <= 0) return 0;
  int32_t p = idx;
  while (p > 0) {
    int same = 1;
    if (all) {
      for (int32_t i = 0; i < s->count; i++) {
        int f1, f2;
        int64_t k = s->spans[i].key;
        int64_t a = attrstr_value_at(s, p - 1, k, &f1);
        int64_t b = attrstr_value_at(s, p, k, &f2);
        if (f1 != f2 || (f1 && !val_equal(a, b))) { same = 0; break; }
      }
    } else {
      for (int k = 0; k < nkeys; k++) {
        int f1, f2;
        int64_t a = attrstr_value_at(s, p - 1, keys[k], &f1);
        int64_t b = attrstr_value_at(s, p, keys[k], &f2);
        if (f1 != f2 || (f1 && !val_equal(a, b))) { same = 0; break; }
      }
    }
    if (!same) break;
    p--;
  }
  return p;
}

static int32_t attrstr_run_limit(AttrStr *s, int32_t idx, int64_t *keys, int nkeys, int all, int32_t end) {
  int32_t p = idx;
  while (p + 1 < end) {
    int same = 1;
    if (all) {
      for (int32_t i = 0; i < s->count; i++) {
        int f1, f2;
        int64_t k = s->spans[i].key;
        int64_t a = attrstr_value_at(s, p, k, &f1);
        int64_t b = attrstr_value_at(s, p + 1, k, &f2);
        if (f1 != f2 || (f1 && !val_equal(a, b))) { same = 0; break; }
      }
    } else {
      for (int k = 0; k < nkeys; k++) {
        int f1, f2;
        int64_t a = attrstr_value_at(s, p, keys[k], &f1);
        int64_t b = attrstr_value_at(s, p + 1, keys[k], &f2);
        if (f1 != f2 || (f1 && !val_equal(a, b))) { same = 0; break; }
      }
    }
    if (!same) break;
    p++;
  }
  return p + 1 > end ? end : p + 1;
}

typedef struct {
  int64_t text;
  AttrStr *s; /* may be NULL for plain string iterator */
  int32_t index, begin, end;
  int32_t filter_count;
  int64_t *filter_keys;
} AttrIter;

static AttrIter *attriter_of(int64_t o) {
  if (o == 0) jc_throw_null();
  AttrIter *it = *(AttrIter **)((char *)(intptr_t)o + 8);
  if (it == NULL) jc_throw_null();
  return it;
}

static int64_t attriter_new(AttrStr *s, int64_t text, int32_t begin, int32_t end) {
  jc_class *k = jc_class_for_name("jc/AttributedIterator");
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  AttrIter *it = (AttrIter *)GC_MALLOC(sizeof(AttrIter));
  it->s = s;
  it->text = text;
  it->begin = begin;
  it->end = end;
  it->index = begin;
  it->filter_count = 0;
  it->filter_keys = NULL;
  *(AttrIter **)((char *)(intptr_t)o + 8) = it;
  return o;
}

int64_t jc_as_getIterator(int64_t o) {
  AttrStr *s = attrstr_of(o);
  jc_string *ts = as_str(s->text);
  return attriter_new(s, s->text, 0, ts->length);
}

int64_t jc_as_getIterator_filter(int64_t o, int64_t attrs) {
  AttrStr *s = attrstr_of(o);
  jc_string *ts = as_str(s->text);
  int64_t ito = attriter_new(s, s->text, 0, ts->length);
  if (attrs != 0) {
    jc_array *a = (jc_array *)(intptr_t)attrs;
    AttrIter *it = attriter_of(ito);
    it->filter_count = a->length;
    it->filter_keys = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(a->length > 0 ? a->length : 1));
    for (int32_t i = 0; i < a->length; i++) it->filter_keys[i] = ((int64_t *)a->data)[i];
  }
  return ito;
}

int64_t jc_as_getIterator_range(int64_t o, int64_t attrs, int32_t begin, int32_t end) {
  AttrStr *s = attrstr_of(o);
  jc_string *ts = as_str(s->text);
  if (begin < 0 || end > ts->length || begin > end) throw_iae("invalid range");
  int64_t ito = attriter_new(s, s->text, begin, end);
  if (attrs != 0) {
    jc_array *a = (jc_array *)(intptr_t)attrs;
    AttrIter *it = attriter_of(ito);
    it->filter_count = a->length;
    it->filter_keys = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(a->length > 0 ? a->length : 1));
    for (int32_t i = 0; i < a->length; i++) it->filter_keys[i] = ((int64_t *)a->data)[i];
  }
  return ito;
}

static int64_t iter_char_at(AttrIter *it, int32_t pos) {
  jc_string *ts = as_str(it->text);
  if (pos < it->begin || pos >= it->end) return 65535;
  return ts->chars[pos];
}

int32_t jc_attriter_first(int64_t o) {
  AttrIter *it = attriter_of(o);
  it->index = it->begin;
  return (int32_t)iter_char_at(it, it->index);
}
int32_t jc_attriter_last(int64_t o) {
  AttrIter *it = attriter_of(o);
  it->index = it->end - 1;
  return (int32_t)iter_char_at(it, it->index);
}
int32_t jc_attriter_current(int64_t o) {
  AttrIter *it = attriter_of(o);
  return (int32_t)iter_char_at(it, it->index);
}
int32_t jc_attriter_next(int64_t o) {
  AttrIter *it = attriter_of(o);
  if (it->index < it->end) it->index++;
  if (it->index >= it->end) return 65535;
  return (int32_t)iter_char_at(it, it->index);
}
int32_t jc_attriter_previous(int64_t o) {
  AttrIter *it = attriter_of(o);
  if (it->index <= it->begin) return 65535;
  it->index--;
  return (int32_t)iter_char_at(it, it->index);
}
int32_t jc_attriter_previous_real(int64_t o) { return jc_attriter_previous(o); }
int32_t jc_attriter_setIndex(int64_t o, int32_t pos) {
  AttrIter *it = attriter_of(o);
  if (pos < it->begin || pos > it->end) throw_iae("invalid index");
  it->index = pos;
  return (int32_t)iter_char_at(it, it->index);
}
int32_t jc_attriter_getBeginIndex(int64_t o) { return attriter_of(o)->begin; }
int32_t jc_attriter_getEndIndex(int64_t o) { return attriter_of(o)->end; }
int32_t jc_attriter_getIndex(int64_t o) { return attriter_of(o)->index; }
int64_t jc_attriter_clone(int64_t o) {
  AttrIter *it = attriter_of(o);
  jc_class *k = jc_class_for_name("jc/AttributedIterator");
  int64_t r = (int64_t)(intptr_t)jc_alloc(k);
  AttrIter *n = (AttrIter *)GC_MALLOC(sizeof(AttrIter));
  *n = *it;
  if (it->filter_count > 0) {
    n->filter_keys = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)it->filter_count);
    memcpy(n->filter_keys, it->filter_keys, sizeof(int64_t) * (size_t)it->filter_count);
  }
  *(AttrIter **)((char *)(intptr_t)r + 8) = n;
  return r;
}

static int64_t make_hashmap(void) {
  jc_class *k = jc_class_for_name("java/util/HashMap");
  int64_t m = (int64_t)(intptr_t)jc_alloc(k);
  jc_map_init(m);
  return m;
}

int64_t jc_attriter_getAttributes(int64_t o) {
  AttrIter *it = attriter_of(o);
  int64_t m = make_hashmap();
  if (it->s == NULL || it->index >= it->end) return m;
  for (int32_t i = 0; i < it->s->count; i++) {
    int64_t k = it->s->spans[i].key;
    int found = 0;
    int64_t v = attrstr_value_at(it->s, it->index, k, &found);
    if (!found) continue;
    jc_map_put(m, k, v);
  }
  return m;
}

int64_t jc_attriter_getAttribute(int64_t o, int64_t key) {
  AttrIter *it = attriter_of(o);
  if (key == 0) jc_throw_null();
  if (it->s == NULL || it->index >= it->end) return 0;
  int found = 0;
  int64_t v = attrstr_value_at(it->s, it->index, key, &found);
  return found ? v : 0;
}

int64_t jc_attriter_getAllAttributeKeys(int64_t o) {
  AttrIter *it = attriter_of(o);
  int64_t m = make_hashmap();
  if (it->s == NULL || it->index >= it->end) return jc_map_keySet(m);
  for (int32_t i = 0; i < it->s->count; i++) {
    int64_t k = it->s->spans[i].key;
    int found = 0;
    attrstr_value_at(it->s, it->index, k, &found);
    if (!found) continue;
    jc_map_put(m, k, jc_box_true());
  }
  return jc_map_keySet(m);
}

static int keys_from_set(int64_t setv, int64_t **out) {
  *out = NULL;
  if (setv == 0) return 0;
  int32_t n = jc_set_size(setv);
  int64_t *keys = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  int64_t ito = jc_set_iterator(setv);
  int32_t i = 0;
  while (ito != 0 && jc_iter_hasNext(ito) && i < n) {
    keys[i++] = jc_iter_next(ito);
  }
  *out = keys;
  return i;
}

int32_t jc_attriter_getRunStart0(int64_t o) {
  AttrIter *it = attriter_of(o);
  if (it->s == NULL || it->index >= it->end) return it->end;
  return attrstr_run_start(it->s, it->index, NULL, 0, 1);
}
int32_t jc_attriter_getRunStartAttr(int64_t o, int64_t key) {
  AttrIter *it = attriter_of(o);
  if (it->s == NULL || it->index >= it->end) return it->end;
  return attrstr_run_start(it->s, it->index, &key, 1, 0);
}
int32_t jc_attriter_getRunStartSet(int64_t o, int64_t setv) {
  AttrIter *it = attriter_of(o);
  if (it->s == NULL || it->index >= it->end) return it->end;
  int64_t *keys = NULL;
  int n = keys_from_set(setv, &keys);
  return attrstr_run_start(it->s, it->index, keys, n, 0);
}
int32_t jc_attriter_getRunLimit0(int64_t o) {
  AttrIter *it = attriter_of(o);
  if (it->s == NULL || it->index >= it->end) return it->end;
  return attrstr_run_limit(it->s, it->index, NULL, 0, 1, it->end);
}
int32_t jc_attriter_getRunLimitAttr(int64_t o, int64_t key) {
  AttrIter *it = attriter_of(o);
  if (it->s == NULL || it->index >= it->end) return it->end;
  return attrstr_run_limit(it->s, it->index, &key, 1, 0, it->end);
}
int32_t jc_attriter_getRunLimitSet(int64_t o, int64_t setv) {
  AttrIter *it = attriter_of(o);
  if (it->s == NULL || it->index >= it->end) return it->end;
  int64_t *keys = NULL;
  int n = keys_from_set(setv, &keys);
  return attrstr_run_limit(it->s, it->index, keys, n, 0, it->end);
}

/* ------------------------------------------------------ NumberFormat core */

#define NF_DECIMAL 0
#define NF_CHOICE 1

typedef struct {
  int32_t kind;
  /* Common NumberFormat options */
  int32_t parse_integer_only;
  int32_t grouping_used;
  int32_t max_int, min_int, max_frac, min_frac;
  int32_t rounding_mode; /* RoundingMode ordinal: UP, DOWN, CEILING, FLOOR, HALF_UP, HALF_DOWN, HALF_EVEN, UNNECESSARY */
  int64_t currency;
  /* DecimalFormat options */
  int64_t pattern;
  int64_t locale;
  int64_t symbols;
  char pos_prefix[512], pos_suffix[512], neg_prefix[512], neg_suffix[512];
  int32_t has_neg_pattern;
  int32_t multiplier;
  int32_t grouping_size;
  int32_t decimal_always;
  int32_t parse_big_decimal;
  int32_t use_exponent;
  int32_t exp_min_digits;
  int32_t exp_plus;
  int32_t max_int_explicit;
  /* ChoiceFormat options */
  double *limits;
  int64_t *choices;
  int32_t nchoices;
} NfState;

static NfState *nf_of(int64_t o) {
  if (o == 0) jc_throw_null();
  NfState *s = *(NfState **)((char *)(intptr_t)o + 8);
  if (s == NULL) jc_throw_null();
  return s;
}

static void nf_state_init(NfState *s, int32_t kind) {
  memset(s, 0, sizeof *s);
  s->kind = kind;
  s->grouping_used = 1;
  s->max_int = 309;
  s->min_int = 1;
  s->max_frac = 3;
  s->min_frac = 0;
  s->rounding_mode = 6; /* HALF_EVEN */
  s->multiplier = 1;
  s->grouping_size = 3;
  s->locale = jc_locale_getDefault();
}

static int32_t decfs_has_currency(NfState *s) {
  return s->currency != 0;
}

static void nf_ensure_symbols(NfState *s) {
  if (s->symbols == 0) {
    jc_class *k = jc_class_for_name("java/text/DecimalFormatSymbols");
    int64_t o = (int64_t)(intptr_t)jc_alloc(k);
    jc_decfs_init_locale(o, s->locale ? s->locale : jc_locale_getDefault());
    s->symbols = o;
  }
}

static void copy_cstr(char *dst, size_t cap, const char *src) {
  if (cap == 0) return;
  snprintf(dst, cap, "%s", src ? src : "");
}

static void copy_bounded_n(char *dst, size_t cap, const char *src, size_t n) {
  if (cap == 0) return;
  if (n >= cap) n = cap - 1;
  memcpy(dst, src, n);
  dst[n] = '\0';
}

/* ------------------------------------------------------- pattern parsing */

typedef struct {
  int min_int, min_frac, max_frac, grouping_size;
  int grouping_used, multiplier, use_exponent, exp_min_digits, exp_plus;
  char prefix[512], suffix[512];
} SubPat;

/* Affixes are stored with 0x01 markers for pattern-significant characters
   (unquoted -, %, per-mille and currency signs).  Literal characters are
   stored as plain UTF-8 bytes. */
#define AFFIX_MARK 0x01

static void affix_put(char *dst, size_t cap, size_t *k, char c) {
  if (cap > 0 && *k + 1 < cap) dst[*k] = c;
  (*k)++;
}
static void affix_put_mark(char *dst, size_t cap, size_t *k, char kind) {
  affix_put(dst, cap, k, (char)AFFIX_MARK);
  affix_put(dst, cap, k, kind);
}

static void parse_affix_segment(const char *src, size_t n, char *dst, size_t cap,
                                int *multiplier) {
  size_t k = 0;
  int quote = 0;
  for (size_t i = 0; i < n;) {
    unsigned char c = (unsigned char)src[i];
    if (c == '\'') {
      if (i + 1 < n && src[i + 1] == '\'') {
        affix_put(dst, cap, &k, '\'');
        i += 2;
        continue;
      }
      quote = !quote;
      i++;
      continue;
    }
    if (quote) {
      affix_put(dst, cap, &k, (char)c);
      i++;
      continue;
    }
    if (c == '%') {
      if (*multiplier != 1) throw_iae("Too many percent/per mille characters in pattern");
      *multiplier = 100;
      affix_put_mark(dst, cap, &k, 'P');
      i++;
      continue;
    }
    if (c == 0xE2 && i + 2 < n && (unsigned char)src[i + 1] == 0x80 &&
        (unsigned char)src[i + 2] == 0xB0) {
      if (*multiplier != 1) throw_iae("Too many percent/per mille characters in pattern");
      *multiplier = 1000;
      affix_put_mark(dst, cap, &k, 'M');
      i += 3;
      continue;
    }
    if (c == 0xC2 && i + 1 < n && (unsigned char)src[i + 1] == 0xA4) {
      if (i + 3 < n && (unsigned char)src[i + 2] == 0xC2 &&
          (unsigned char)src[i + 3] == 0xA4) {
        affix_put_mark(dst, cap, &k, 'I');
        i += 4;
      } else {
        affix_put_mark(dst, cap, &k, 'C');
        i += 2;
      }
      continue;
    }
    if (c == '-') {
      affix_put_mark(dst, cap, &k, 'S');
      i++;
      continue;
    }
    affix_put(dst, cap, &k, (char)c);
    i++;
  }
  if (quote) throw_iae("Unterminated quote in pattern");
  if (cap > 0) dst[k < cap ? k : cap - 1] = '\0';
}

static void split_subpatterns(const char *pat, char *pos, char *neg, int *has_neg) {
  int q = 0;
  size_t split = (size_t)-1;
  size_t len = strlen(pat);
  for (size_t i = 0; i < len; i++) {
    if (pat[i] == '\'') {
      if (i + 1 < len && pat[i + 1] == '\'') { i++; continue; }
      q = !q;
    } else if (!q && pat[i] == ';') {
      split = i;
      break;
    }
  }
  if (split == (size_t)-1) {
    copy_cstr(pos, 512, pat);
    neg[0] = '\0';
    *has_neg = 0;
  } else {
    copy_bounded_n(pos, 512, pat, split);
    copy_cstr(neg, 512, pat + split + 1);
    *has_neg = 1;
  }
}

static void parse_subpattern(const char *sub, SubPat *sp) {
  memset(sp, 0, sizeof *sp);
  sp->multiplier = 1;
  size_t len = strlen(sub);
  size_t i = 0;
  int q = 0;
  /* Prefix until the first unquoted body character. */
  while (i < len) {
    char c = sub[i];
    if (c == '\'') {
      if (i + 1 < len && sub[i + 1] == '\'') { i += 2; continue; }
      q = !q;
      i++;
      continue;
    }
    if (!q && (c == '#' || c == '0' || c == '.' || c == ',')) break;
    i++;
  }
  parse_affix_segment(sub, i, sp->prefix, sizeof sp->prefix, &sp->multiplier);
  /* Body */
  int seen_dot = 0, seen_exp = 0;
  int frac_places = 0;
  int int_zeros = 0, frac_zeros = 0;
  int has_hash_int = 0;
  int since_comma = 0;
  int saw_comma = 0;
  while (i < len) {
    char c = sub[i];
    if (c == '#' || c == '0') {
      if (seen_exp) {
        sp->exp_min_digits++;
      } else if (seen_dot) {
        frac_places++;
        if (c == '0') frac_zeros++;
        since_comma = 0;
      } else {
        if (c == '0') int_zeros++;
        else has_hash_int = 1;
        since_comma++;
      }
      i++;
      continue;
    }
    if (c == ',') {
      if (!seen_dot && !seen_exp) {
        sp->grouping_used = 1;
        saw_comma = 1;
        since_comma = 0;
      }
      i++;
      continue;
    }
    if (c == '.') {
      if (!seen_dot && !seen_exp) seen_dot = 1;
      i++;
      continue;
    }
    if (c == 'E') {
      seen_exp = 1;
      sp->use_exponent = 1;
      i++;
      if (i < len && (sub[i] == '+' || sub[i] == '-')) {
        sp->exp_plus = sub[i] == '+';
        i++;
      }
      continue;
    }
    break;
  }
  sp->min_int = int_zeros;
  if (sp->min_int == 0 && has_hash_int && seen_dot) sp->min_int = 1;
  sp->min_frac = frac_zeros;
  sp->max_frac = frac_places;
  if (saw_comma) sp->grouping_size = since_comma > 0 ? since_comma : 3;
  if (!sp->grouping_used) sp->grouping_size = 3;
  if (sp->use_exponent && sp->exp_min_digits == 0) sp->exp_min_digits = 1;
  /* Suffix */
  parse_affix_segment(sub + i, len - i, sp->suffix, sizeof sp->suffix, &sp->multiplier);
}

static void nf_apply_pattern(NfState *s, int64_t pattern) {
  if (pattern == 0) jc_throw_null();
  nf_ensure_symbols(s);
  char *pat = to_utf8(pattern);
  char pos[512], neg[512];
  int has_neg = 0;
  split_subpatterns(pat, pos, neg, &has_neg);
  SubPat p, n;
  parse_subpattern(pos, &p);
  if (has_neg) parse_subpattern(neg, &n);
  s->pattern = pattern;
  s->has_neg_pattern = has_neg;
  copy_cstr(s->pos_prefix, sizeof s->pos_prefix, p.prefix);
  copy_cstr(s->pos_suffix, sizeof s->pos_suffix, p.suffix);
  if (has_neg) {
    copy_cstr(s->neg_prefix, sizeof s->neg_prefix, n.prefix);
    copy_cstr(s->neg_suffix, sizeof s->neg_suffix, n.suffix);
  } else {
    size_t pl = strlen(p.prefix);
    if (pl + 3 < sizeof s->neg_prefix) {
      s->neg_prefix[0] = (char)AFFIX_MARK;
      s->neg_prefix[1] = 'S';
      memcpy(s->neg_prefix + 2, p.prefix, pl + 1);
    } else {
      s->neg_prefix[0] = (char)AFFIX_MARK;
      s->neg_prefix[1] = 'S';
      s->neg_prefix[2] = '\0';
    }
    copy_cstr(s->neg_suffix, sizeof s->neg_suffix, p.suffix);
  }
  s->min_int = p.min_int;
  s->max_int = 309;
  s->max_int_explicit = 0;
  s->min_frac = p.min_frac;
  s->max_frac = p.max_frac;
  s->grouping_used = p.grouping_used;
  s->grouping_size = p.grouping_size > 0 ? p.grouping_size : 3;
  s->multiplier = p.multiplier != 1 ? p.multiplier : (has_neg ? n.multiplier : 1);
  s->use_exponent = p.use_exponent;
  s->exp_min_digits = p.exp_min_digits;
  s->exp_plus = p.exp_plus;
  if (s->use_exponent && s->min_int < 1) s->min_int = 1;
  s->decimal_always = 0;
}

/* Substitute affix markers using the live DecimalFormatSymbols. */
static void subst_affix(NfState *s, const char *raw, Buf *out) {
  nf_ensure_symbols(s);
  size_t len = strlen(raw);
  for (size_t i = 0; i < len;) {
    if ((unsigned char)raw[i] == AFFIX_MARK && i + 1 < len) {
      char kind = raw[i + 1];
      i += 2;
      switch (kind) {
        case 'S': buf_cp(out, jc_decfs_getMinusSign(s->symbols)); break;
        case 'P': buf_cp(out, jc_decfs_getPercent(s->symbols)); break;
        case 'M': buf_cp(out, jc_decfs_getPerMill(s->symbols)); break;
        case 'C': buf_str(out, jc_decfs_getCurrencySymbol(s->symbols)); break;
        case 'I': buf_str(out, jc_decfs_getInternationalCurrencySymbol(s->symbols)); break;
        default: break;
      }
      continue;
    }
    buf_bytes(out, raw + i, 1);
    i++;
  }
}

/* ------------------------------------------------------ decimal arithmetic */

typedef struct {
  int neg;
  int nd;
  int exp10; /* exponent of digits[0]: value = d[0].d[1..] * 10^exp10 */
  char digits[400];
} DecNum;

static void dec_trim(DecNum *d) {
  while (d->nd > 0 && d->digits[d->nd - 1] == '0') d->nd--;
  if (d->nd == 0) d->exp10 = 0;
}

static void dec_from_text(DecNum *d, const char *text, int neg) {
  memset(d, 0, sizeof *d);
  d->neg = neg;
  size_t n = strlen(text);
  char all[400];
  int na = 0;
  int dotpos = -1;
  int exp_adj = 0;
  size_t i = 0;
  while (i < n && text[i] != 'e' && text[i] != 'E') {
    char c = text[i++];
    if (c >= '0' && c <= '9') {
      if (na < (int)sizeof all - 1) all[na++] = c;
    } else if (c == '.' && dotpos < 0) {
      dotpos = na;
    }
  }
  if (i < n && (text[i] == 'e' || text[i] == 'E')) exp_adj = atoi(text + i + 1);
  if (dotpos < 0) dotpos = na;
  int first = 0;
  while (first < na && all[first] == '0') first++;
  if (first == na) {
    d->nd = 0;
    d->exp10 = 0;
    return;
  }
  d->exp10 = dotpos - 1 - first + exp_adj;
  int k = 0;
  for (int j = first; j < na && k < (int)sizeof d->digits; j++) d->digits[k++] = all[j];
  d->nd = k;
  dec_trim(d);
}

static void dec_from_long(DecNum *d, int64_t v) {
  memset(d, 0, sizeof *d);
  d->neg = v < 0;
  uint64_t u = v < 0 ? (uint64_t)(-(v + 1)) + 1 : (uint64_t)v;
  if (u == 0) { d->nd = 0; d->exp10 = 0; return; }
  char buf[32];
  int n = snprintf(buf, sizeof buf, "%llu", (unsigned long long)u);
  d->exp10 = n - 1;
  for (int i = 0; i < n; i++) d->digits[i] = buf[i];
  d->nd = n;
  dec_trim(d);
}

static void dec_from_double(DecNum *d, double v) {
  memset(d, 0, sizeof *d);
  d->neg = signbit(v) ? 1 : 0;
  double av = fabs(v);
  if (av == 0.0) return;
  char buf[64];
  snprintf(buf, sizeof buf, "%.17g", av);
  dec_from_text(d, buf, d->neg);
}

/* round to keep significant digits from the left. */
static void dec_round_keep(DecNum *d, int keep, int mode) {
  if (d->nd == 0) return;
  if (keep >= d->nd) return;
  char first_dropped = '0';
  int tail_nonzero = 0;
  int any_dropped = 0;
  if (keep > 0) {
    first_dropped = d->digits[keep];
    for (int i = keep + 1; i < d->nd; i++) if (d->digits[i] != '0') tail_nonzero = 1;
    any_dropped = first_dropped != '0' || tail_nonzero;
  } else if (keep == 0) {
    first_dropped = d->digits[0];
    for (int i = 1; i < d->nd; i++) if (d->digits[i] != '0') tail_nonzero = 1;
    any_dropped = first_dropped != '0' || tail_nonzero;
  } else {
    first_dropped = '0';
    tail_nonzero = d->nd > 0;
    any_dropped = d->nd > 0;
  }
  int round_up = 0;
  switch (mode) {
    case 0: round_up = any_dropped; break; /* UP */
    case 1: round_up = 0; break; /* DOWN */
    case 2: round_up = !d->neg && any_dropped; break; /* CEILING */
    case 3: round_up = d->neg && any_dropped; break; /* FLOOR */
    case 4: round_up = first_dropped >= '5'; break; /* HALF_UP */
    case 5: round_up = first_dropped > '5' || (first_dropped == '5' && tail_nonzero); break;
    case 6: {
      int odd = keep > 0 ? ((d->digits[keep - 1] - '0') & 1) : 0;
      round_up = first_dropped > '5' ||
                 (first_dropped == '5' && (tail_nonzero || odd));
      break;
    }
    case 7:
      if (any_dropped) throw_arithmetic("Rounding necessary");
      round_up = 0;
      break;
    default:
      round_up = first_dropped >= '5';
      break;
  }
  if (!round_up) {
    if (keep <= 0) {
      d->nd = 0;
      d->exp10 = 0;
    } else {
      d->nd = keep;
      dec_trim(d);
    }
    return;
  }
  if (keep <= 0) {
    d->digits[0] = '1';
    d->nd = 1;
    d->exp10 = d->exp10 - keep + 1;
    return;
  }
  d->nd = keep;
  int i = keep - 1;
  while (i >= 0 && d->digits[i] == '9') {
    d->digits[i] = '0';
    i--;
  }
  if (i >= 0) {
    d->digits[i]++;
    dec_trim(d);
  } else {
    d->exp10++;
    d->digits[0] = '1';
    for (int k = 1; k < keep; k++) d->digits[k] = '0';
    d->nd = keep;
    dec_trim(d);
  }
}

static void dec_round_decimals(DecNum *d, int max_frac, int mode) {
  if (d->nd == 0) return;
  int keep = d->exp10 + max_frac + 1;
  dec_round_keep(d, keep, mode);
}

static void dec_truncate_int(DecNum *d, int max_int) {
  if (d->nd == 0 || max_int >= 309) return;
  if (d->exp10 >= max_int) {
    int drop = d->exp10 + 1 - max_int;
    if (drop >= d->nd) {
      d->nd = 0;
      d->exp10 = 0;
      return;
    }
    memmove(d->digits, d->digits + drop, (size_t)(d->nd - drop));
    d->nd -= drop;
    d->exp10 -= drop;
  }
}

/* ---------------------------------------------------- formatted segments */

typedef struct {
  int32_t start, end;
  int64_t attr;
  int64_t value;
} FSeg;

typedef struct {
  FSeg *v;
  int32_t n, cap;
} Segs;

static void segs_add(Segs *segs, int32_t start, int32_t end, int64_t attr, int64_t value) {
  if (segs == NULL || attr == 0 || end <= start) return;
  if (segs->n >= segs->cap) {
    int32_t ncap = segs->cap ? segs->cap * 2 : 8;
    FSeg *nv = (FSeg *)GC_MALLOC(sizeof(FSeg) * (size_t)ncap);
    if (segs->v && segs->n) memcpy(nv, segs->v, sizeof(FSeg) * (size_t)segs->n);
    segs->v = nv;
    segs->cap = ncap;
  }
  FSeg *f = &segs->v[segs->n++];
  f->start = start;
  f->end = end;
  f->attr = attr;
  f->value = value;
}

static void emit_piece(Buf *b, Segs *segs, const char *bytes, size_t n, int64_t attr, int64_t value) {
  int32_t start = b->u16;
  buf_bytes(b, bytes, n);
  segs_add(segs, start, b->u16, attr, value);
}

static void emit_piece_str(Buf *b, Segs *segs, int64_t s, int64_t attr, int64_t value) {
  if (s == 0) return;
  int32_t start = b->u16;
  buf_str(b, s);
  segs_add(segs, start, b->u16, attr, value);
}

static void emit_piece_cp(Buf *b, Segs *segs, int32_t cp, int64_t attr, int64_t value) {
  int32_t start = b->u16;
  buf_cp(b, cp);
  segs_add(segs, start, b->u16, attr, value);
}

static void emit_digit(Buf *b, Segs *segs, NfState *s, int digit, int64_t attr, int64_t value) {
  int32_t zd = jc_decfs_getZeroDigit(s->symbols);
  int32_t cp = zd + (digit < 0 ? 0 : digit > 9 ? 9 : digit);
  emit_piece_cp(b, segs, cp, attr, value);
}

static void apply_field_position(int64_t fpObj, Segs *segs, int32_t default_field) {
  if (fpObj == 0) return;
  jc_fp *fp = fp_of(fpObj);
  for (int32_t i = 0; i < segs->n; i++) {
    if (fp->set) break;
    int64_t attr = segs->v[i].attr;
    int32_t field = default_field;
    int32_t ak = attr != 0 ? attr_of(attr)->kind : -1;
    if (ak == 30) field = 0; /* INTEGER_FIELD */
    else if (ak == 31) field = 1; /* FRACTION_FIELD */
    else field = -1;
    fp_mark(fp, attr, field, segs->v[i].start, segs->v[i].end);
  }
}

static void nf_emit_affix(Buf *out, Segs *segs, NfState *s, const char *raw) {
  nf_ensure_symbols(s);
  size_t len = strlen(raw);
  for (size_t i = 0; i < len;) {
    if ((unsigned char)raw[i] == AFFIX_MARK && i + 1 < len) {
      char kind = raw[i + 1];
      i += 2;
      if (kind == 'S') {
        emit_piece_cp(out, segs, jc_decfs_getMinusSign(s->symbols),
                      jc_attr_const(34), jc_attr_const(34));
      } else if (kind == 'P') {
        emit_piece_cp(out, segs, jc_decfs_getPercent(s->symbols),
                      jc_attr_const(37), jc_attr_const(37));
      } else if (kind == 'M') {
        emit_piece_cp(out, segs, jc_decfs_getPerMill(s->symbols),
                      jc_attr_const(38), jc_attr_const(38));
      } else if (kind == 'C') {
        emit_piece_str(out, segs, jc_decfs_getCurrencySymbol(s->symbols),
                       jc_attr_const(39), jc_attr_const(39));
      } else if (kind == 'I') {
        emit_piece_str(out, segs, jc_decfs_getInternationalCurrencySymbol(s->symbols),
                       jc_attr_const(39), jc_attr_const(39));
      }
      continue;
    }
    size_t j = i;
    while (j < len && !((unsigned char)raw[j] == AFFIX_MARK && j + 1 < len)) j++;
    buf_bytes(out, raw + i, j - i);
    i = j;
  }
}

static void emit_integer_grouped(Buf *out, Segs *segs, NfState *s, const char *intdigits, int len) {
  int g = s->grouping_used && s->grouping_size > 0;
  int32_t whole_start = out->u16;
  int32_t gstarts[64], gends[64];
  int gn = 0;
  for (int i = 0; i < len; i++) {
    if (g && i > 0 && ((len - i) % s->grouping_size) == 0) {
      if (gn < 64) gstarts[gn] = out->u16;
      emit_piece_cp(out, NULL, jc_decfs_getGroupingSeparator(s->symbols), 0, 0);
      if (gn < 64) gends[gn] = out->u16;
      gn++;
    }
    emit_digit(out, NULL, s, intdigits[i] - '0', 0, 0);
  }
  int32_t whole_end = out->u16;
  segs_add(segs, whole_start, whole_end, jc_attr_const(30), jc_attr_const(30));
  for (int i = 0; i < gn && i < 64; i++)
    segs_add(segs, gstarts[i], gends[i], jc_attr_const(35), jc_attr_const(35));
}

static int64_t nf_format_decimal_core(NfState *s, int is_long, int64_t longv, double dval,
                                      Buf *out, Segs *segs) {
  nf_ensure_symbols(s);
  int neg = 0;
  int is_nan = 0, is_inf = 0;
  if (!is_long) {
    if (isnan(dval)) is_nan = 1;
    else if (isinf(dval)) { is_inf = 1; neg = dval < 0; }
    else neg = signbit(dval) ? 1 : 0;
  } else {
    neg = longv < 0;
  }
  const char *raw_pre, *raw_suf;
  if (is_nan) {
    raw_pre = s->pos_prefix;
    raw_suf = s->pos_suffix;
  } else if (neg) {
    raw_pre = s->neg_prefix;
    raw_suf = s->neg_suffix;
  } else {
    raw_pre = s->pos_prefix;
    raw_suf = s->pos_suffix;
  }
  nf_emit_affix(out, segs, s, raw_pre);
  if (is_nan) {
    emit_piece_str(out, segs, jc_decfs_getNaN(s->symbols), jc_attr_const(30), jc_attr_const(30));
    nf_emit_affix(out, segs, s, raw_suf);
    return 0;
  }
  if (is_inf) {
    emit_piece_str(out, segs, jc_decfs_getInfinity(s->symbols), jc_attr_const(30), jc_attr_const(30));
    nf_emit_affix(out, segs, s, raw_suf);
    return 0;
  }
  DecNum dec;
  if (is_long && s->multiplier == 1) {
    dec_from_long(&dec, longv);
  } else {
    double v = is_long ? (double)longv : dval;
    v *= (double)s->multiplier;
    dec_from_double(&dec, v);
  }
  int mode = s->rounding_mode;
  if (s->use_exponent) {
    int intlen = s->min_int > 0 ? s->min_int : 1;
    int maxsig = intlen + s->max_frac;
    if (maxsig < 1) maxsig = 1;
    dec_round_keep(&dec, maxsig, mode);
    int exp = dec.nd == 0 ? 0 : dec.exp10 - (intlen - 1);
    /* Integer mantissa digits. */
    char idig[64];
    if (intlen > (int)sizeof idig) intlen = (int)sizeof idig;
    for (int i = 0; i < intlen; i++) {
      idig[i] = (dec.nd > 0 && i < dec.nd) ? dec.digits[i] : '0';
    }
    int leading = 1;
    int allzero = 1;
    for (int i = 0; i < intlen; i++) if (idig[i] != '0') allzero = 0;
    if (allzero) leading = 0;
    emit_integer_grouped(out, segs, s, leading ? idig : idig, intlen);
    /* Fraction. */
    char fdig[400];
    int fn = 0;
    int maxf = s->max_frac > 399 ? 399 : s->max_frac;
    for (int j = 1; j <= maxf; j++) {
      int idx = intlen - 1 + j;
      fdig[fn++] = (dec.nd > 0 && idx >= 0 && idx < dec.nd) ? dec.digits[idx] : '0';
    }
    while (fn > s->min_frac && fdig[fn - 1] == '0') fn--;
    if (fn > 0 || s->decimal_always) {
      emit_piece_cp(out, segs, jc_decfs_getDecimalSeparator(s->symbols),
                    jc_attr_const(33), jc_attr_const(33));
      int32_t fs = out->u16;
      for (int fi = 0; fi < fn; fi++) emit_digit(out, NULL, s, fdig[fi] - '0', 0, 0);
      segs_add(segs, fs, out->u16, jc_attr_const(31), jc_attr_const(31));
    }
    emit_piece_str(out, segs, jc_decfs_getExponentSeparator(s->symbols),
                   jc_attr_const(36), jc_attr_const(36));
    if (exp < 0 || s->exp_plus) {
      emit_piece_cp(out, segs, exp < 0 ? '-' : '+', jc_attr_const(40), jc_attr_const(40));
    }
    int aexp = exp < 0 ? -exp : exp;
    char ebuf[32];
    int ed = s->exp_min_digits > 0 ? s->exp_min_digits : 1;
    if (ed > 18) ed = 18;
    snprintf(ebuf, sizeof ebuf, "%0*d", ed, aexp);
    int32_t es = out->u16;
    for (int ei = 0; ebuf[ei]; ei++) emit_digit(out, NULL, s, ebuf[ei] - '0', 0, 0);
    segs_add(segs, es, out->u16, jc_attr_const(32), jc_attr_const(32));
  } else {
    dec_round_decimals(&dec, s->max_frac, mode);
    dec_truncate_int(&dec, s->max_int);
    char idig[512];
    int in = 0;
    if (dec.nd > 0 && dec.exp10 >= 0) {
      for (int p = dec.exp10; p >= 0; p--) {
        int idx = dec.exp10 - p;
        char c = (idx >= 0 && idx < dec.nd) ? dec.digits[idx] : '0';
        if (in < (int)sizeof idig - 1) idig[in++] = c;
      }
    } else if (dec.nd > 0 && dec.exp10 < 0) {
      idig[in++] = '0';
    } else {
      idig[in++] = '0';
    }
    while (in > 1 && idig[0] == '0') {
      memmove(idig, idig + 1, (size_t)in);
      in--;
    }
    while (in < s->min_int && in < (int)sizeof idig - 1) {
      memmove(idig + 1, idig, (size_t)in);
      idig[0] = '0';
      in++;
    }
    char fdig[400];
    int fn = 0;
    int maxf = s->max_frac > 399 ? 399 : s->max_frac;
    for (int j = 1; j <= maxf; j++) {
      int idx = dec.exp10 + j;
      fdig[fn++] = (dec.nd > 0 && idx >= 0 && idx < dec.nd) ? dec.digits[idx] : '0';
    }
    while (fn > s->min_frac && fdig[fn - 1] == '0') fn--;
    emit_integer_grouped(out, segs, s, idig, in);
    if (fn > 0 || s->decimal_always) {
      emit_piece_cp(out, segs, jc_decfs_getDecimalSeparator(s->symbols),
                    jc_attr_const(33), jc_attr_const(33));
      int32_t fs = out->u16;
      for (int fi = 0; fi < fn; fi++) emit_digit(out, NULL, s, fdig[fi] - '0', 0, 0);
      segs_add(segs, fs, out->u16, jc_attr_const(31), jc_attr_const(31));
    }
  }
  nf_emit_affix(out, segs, s, raw_suf);
  return 0;
}
/* ---------------------------------------------------- NumberFormat setup */

static int64_t new_decimal_format_with(int64_t pattern, int64_t locale, int64_t symbols, int32_t kind);

static int64_t new_decimal_format_with(int64_t pattern, int64_t locale, int64_t symbols, int32_t kind) {
  jc_class *k = jc_class_for_name(kind == NF_CHOICE ? "java/text/ChoiceFormat" : "java/text/DecimalFormat");
  if (k == NULL) k = jc_class_for_name("java/text/DecimalFormat");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  NfState *s = (NfState *)GC_MALLOC(sizeof(NfState));
  nf_state_init(s, kind);
  if (locale != 0) s->locale = locale;
  if (symbols != 0) {
    s->symbols = symbols;
    s->locale = jc_decfs_getLocale(symbols);
  } else {
    nf_ensure_symbols(s);
  }
  *(NfState **)((char *)(intptr_t)o + 8) = s;
  if (pattern != 0) nf_apply_pattern(s, pattern);
  return o;
}

void jc_df_init(int64_t o, int64_t pattern) {
  if (pattern == 0) jc_throw_null();
  NfState *s = (NfState *)GC_MALLOC(sizeof(NfState));
  nf_state_init(s, NF_DECIMAL);
  s->locale = jc_locale_getDefault();
  nf_ensure_symbols(s);
  *(NfState **)((char *)(intptr_t)o + 8) = s;
  nf_apply_pattern(s, pattern);
}

void jc_df_init_symbols(int64_t o, int64_t pattern, int64_t symbols) {
  if (pattern == 0 || symbols == 0) jc_throw_null();
  NfState *s = (NfState *)GC_MALLOC(sizeof(NfState));
  nf_state_init(s, NF_DECIMAL);
  s->symbols = symbols;
  s->locale = jc_decfs_getLocale(symbols);
  *(NfState **)((char *)(intptr_t)o + 8) = s;
  nf_apply_pattern(s, pattern);
}

void jc_df_init_default(int64_t o) { jc_df_init(o, str_cstr("#,##0.###")); }
void jc_df_init_percent(int64_t o) { jc_df_init(o, str_cstr("#,##0%")); }

void jc_nf_init_default(int64_t o) { jc_df_init(o, str_cstr("#,##0.###")); }

static void locale_lang_country(int64_t locale, char *lang, size_t langcap,
                                char *country, size_t countrycap) {
  lang[0] = country[0] = '\0';
  if (locale == 0) locale = jc_locale_getDefault();
  char *l = to_utf8(jc_locale_getLanguage(locale));
  char *c = to_utf8(jc_locale_getCountry(locale));
  copy_cstr(lang, langcap, l ? l : "");
  copy_cstr(country, countrycap, c ? c : "");
}

static int locale_is_space_affix(const char *lang) {
  return strcmp(lang, "de") == 0 || strcmp(lang, "fr") == 0 || strcmp(lang, "es") == 0 ||
         strcmp(lang, "it") == 0 || strcmp(lang, "pt") == 0 || strcmp(lang, "nl") == 0 ||
         strcmp(lang, "pl") == 0 || strcmp(lang, "ru") == 0 || strcmp(lang, "sv") == 0 ||
         strcmp(lang, "fi") == 0 || strcmp(lang, "nb") == 0 || strcmp(lang, "cs") == 0 ||
         strcmp(lang, "da") == 0 || strcmp(lang, "el") == 0 || strcmp(lang, "tr") == 0;
}

static int64_t nf_factory(int32_t kind, int64_t locale) {
  if (locale == 0) locale = jc_locale_getDefault();
  char lang[16], country[16];
  locale_lang_country(locale, lang, sizeof lang, country, sizeof country);
  char pattern[128];
  if (kind == 0) {
    copy_cstr(pattern, sizeof pattern, "#,##0.###");
  } else if (kind == 1) {
    copy_cstr(pattern, sizeof pattern, "#,##0");
  } else if (kind == 3) {
    if (locale_is_space_affix(lang))
      copy_cstr(pattern, sizeof pattern, "#,##0\xC2\xA0%");
    else
      copy_cstr(pattern, sizeof pattern, "#,##0%");
  } else {
    int64_t cur = jc_currency_getInstance_locale(locale);
    int digits = jc_currency_getDefaultFractionDigits(cur);
    if (digits < 0 || digits > 6) digits = 2;
    char dec[16] = "";
    if (digits > 0) {
      dec[0] = '.';
      for (int i = 0; i < digits; i++) dec[i + 1] = '0';
      dec[digits + 1] = '\0';
    }
    int suffix_cur = locale_is_space_affix(lang) &&
                     !(strcmp(lang, "en") == 0) && !(strcmp(lang, "ja") == 0) &&
                     !(strcmp(lang, "zh") == 0) && !(strcmp(lang, "ko") == 0);
    if (suffix_cur)
      snprintf(pattern, sizeof pattern, "#,##0%s\xC2\xA0\xC2\xA4", dec);
    else
      snprintf(pattern, sizeof pattern, "\xC2\xA4#,##0%s", dec);
    int64_t o = new_decimal_format_with(str_cstr(pattern), locale, 0, NF_DECIMAL);
    nf_of(o)->currency = cur;
    return o;
  }
  int64_t o = new_decimal_format_with(str_cstr(pattern), locale, 0, NF_DECIMAL);
  if (kind == 1) {
    NfState *s = nf_of(o);
    s->parse_integer_only = 1;
    s->max_frac = 0;
    s->min_frac = 0;
  }
  return o;
}

int64_t jc_nf_factory(int32_t kind, int64_t locale) { return nf_factory(kind, locale); }
int64_t jc_numberformat_default(void) { return nf_factory(0, 0); }
int64_t jc_numberformat_percent(void) { return nf_factory(3, 0); }
int64_t jc_numberformat_currency(void) { return nf_factory(2, 0); }
int64_t jc_numberformat_integer(void) { return nf_factory(1, 0); }

static double decode_double_bits(int64_t bits) {
  double v;
  memcpy(&v, &bits, 8);
  return v;
}
static int64_t encode_double_bits(double v) {
  int64_t b;
  memcpy(&b, &v, 8);
  return b;
}

static int64_t jc_choice_format_core_static(NfState *s, double v, Buf *out, Segs *segs);

static int64_t nf_format_value(int64_t o, int is_long, int64_t longv, int64_t doublebits,
                               Buf *out, Segs *segs) {
  NfState *s = nf_of(o);
  if (s->kind == NF_CHOICE) {
    double dv = is_long ? (double)longv : decode_double_bits(doublebits);
    return jc_choice_format_core_static(s, dv, out, segs);
  }
  double dv = decode_double_bits(doublebits);
  return nf_format_decimal_core(s, is_long, longv, dv, out, segs);
}
/* --------------------------------------------- NumberFormat format calls */

static void nf_format_obj_to_buf(int64_t o, int64_t obj, Buf *out, Segs *segs) {
  if (obj == 0) jc_throw_null();
  jc_class *k = jc_class_of(obj);
  const char *n = k && k->name ? k->name : "";
  if (strcmp(n, "java/lang/Double") == 0 || strcmp(n, "java/lang/Float") == 0 ||
      strcmp(n, "java/math/BigDecimal") == 0 || strcmp(n, "java/math/BigInteger") == 0) {
    int64_t bits = jc_number_double(obj);
    nf_format_value(o, 0, 0, bits, out, segs);
    return;
  }
  if (strcmp(n, "java/lang/Long") == 0 || strcmp(n, "java/lang/Integer") == 0 ||
      strcmp(n, "java/lang/Short") == 0 || strcmp(n, "java/lang/Byte") == 0) {
    int64_t v = jc_number_long(obj);
    nf_format_value(o, 1, v, 0, out, segs);
    return;
  }
  throw_iae("Cannot format given Object as a Number");
}

int64_t jc_nf_format_double_str(int64_t o, int64_t bits) {
  Buf b;
  buf_init(&b);
  nf_format_value(o, 0, 0, bits, &b, NULL);
  return buf_string(&b);
}
int64_t jc_nf_format_long_str(int64_t o, int64_t v) {
  Buf b;
  buf_init(&b);
  nf_format_value(o, 1, v, 0, &b, NULL);
  return buf_string(&b);
}
int64_t jc_nf_format_obj_str(int64_t o, int64_t obj) {
  Buf b;
  buf_init(&b);
  nf_format_obj_to_buf(o, obj, &b, NULL);
  return buf_string(&b);
}

static int64_t nf_format_sb_finish(int64_t o, Buf *b, int64_t sb, int64_t fp, Segs *segs, int32_t default_field) {
  if (fp != 0) apply_field_position(fp, segs, default_field);
  return buf_to_sb(b, sb);
}

int64_t jc_nf_format_double_sb(int64_t o, int64_t bits, int64_t sb, int64_t fp) {
  Buf b;
  buf_init(&b);
  Segs segs;
  memset(&segs, 0, sizeof segs);
  nf_format_value(o, 0, 0, bits, &b, fp != 0 ? &segs : NULL);
  return nf_format_sb_finish(o, &b, sb, fp, &segs, 0);
}
int64_t jc_nf_format_long_sb(int64_t o, int64_t v, int64_t sb, int64_t fp) {
  Buf b;
  buf_init(&b);
  Segs segs;
  memset(&segs, 0, sizeof segs);
  nf_format_value(o, 1, v, 0, &b, fp != 0 ? &segs : NULL);
  return nf_format_sb_finish(o, &b, sb, fp, &segs, 0);
}
int64_t jc_nf_format_obj_sb(int64_t o, int64_t obj, int64_t sb, int64_t fp) {
  Buf b;
  buf_init(&b);
  Segs segs;
  memset(&segs, 0, sizeof segs);
  nf_format_obj_to_buf(o, obj, &b, fp != 0 ? &segs : NULL);
  return nf_format_sb_finish(o, &b, sb, fp, &segs, 0);
}

/* ----------------------------------------------------- DecimalFormat parse */

static void ap_append_cp(char *buf, size_t cap, size_t *n, int32_t cp) {
  char tmp[4];
  int k = utf8_cp(cp, tmp);
  if (*n + (size_t)k < cap) {
    memcpy(buf + *n, tmp, (size_t)k);
    *n += (size_t)k;
  }
}

static int pc_match_raw(PCursor *c, const char *s, size_t n) {
  if (c->pos + n > c->len || memcmp(c->s + c->pos, s, n) != 0) return 0;
  pc_advance(c, n);
  return 1;
}

static int match_digit_cp(PCursor *c, int32_t zero_digit, int *digit) {
  if (c->pos >= c->len) return 0;
  unsigned char ch = (unsigned char)c->s[c->pos];
  if (ch >= '0' && ch <= '9') {
    *digit = ch - '0';
    pc_advance(c, 1);
    return 1;
  }
  if (zero_digit == '0') return 0;
  /* Decode one UTF-8 codepoint and test against the locale zero digit. */
  size_t save = c->pos;
  int bytes = ch < 0x80 ? 1 : (ch < 0xE0 ? 2 : (ch < 0xF0 ? 3 : 4));
  if (c->pos + (size_t)bytes > c->len) return 0;
  int cp = 0;
  if (bytes == 1) cp = ch;
  else if (bytes == 2) cp = ((ch & 0x1F) << 6) | ((unsigned char)c->s[c->pos + 1] & 0x3F);
  else if (bytes == 3)
    cp = ((ch & 0x0F) << 12) | (((unsigned char)c->s[c->pos + 1] & 0x3F) << 6) |
         ((unsigned char)c->s[c->pos + 2] & 0x3F);
  else
    cp = ((ch & 0x07) << 18) | (((unsigned char)c->s[c->pos + 1] & 0x3F) << 12) |
         (((unsigned char)c->s[c->pos + 2] & 0x3F) << 6) |
         ((unsigned char)c->s[c->pos + 3] & 0x3F);
  if (cp >= zero_digit && cp <= zero_digit + 9) {
    *digit = cp - zero_digit;
    pc_advance(c, (size_t)bytes);
    return 1;
  }
  c->pos = save;
  return 0;
}

static int64_t nf_parse_decimal_impl(NfState *s, int64_t text, int32_t start,
                                     int32_t *out_index, int32_t *out_error) {
  if (text == 0) jc_throw_null();
  nf_ensure_symbols(s);
  jc_string *ts = as_str(text);
  if (start < 0) start = 0;
  if (start > ts->length) {
    *out_index = start;
    *out_error = start;
    return 0;
  }
  char *utf = to_utf8(text);
  size_t byte_start = utf16_to_utf8_offset(ts, start);
  PCursor c;
  c.s = utf;
  c.len = strlen(utf);
  c.pos = byte_start;
  c.u16 = start;
  Buf pos_pre, neg_pre, pos_suf, neg_suf;
  buf_init(&pos_pre); buf_init(&neg_pre); buf_init(&pos_suf); buf_init(&neg_suf);
  subst_affix(s, s->pos_prefix, &pos_pre);
  subst_affix(s, s->neg_prefix, &neg_pre);
  subst_affix(s, s->pos_suffix, &pos_suf);
  subst_affix(s, s->neg_suffix, &neg_suf);
  int same_neg = pos_pre.len == neg_pre.len &&
                 (pos_pre.len == 0 || memcmp(pos_pre.p, neg_pre.p, pos_pre.len) == 0);
  int neg = 0;
  int matched = 0;
  if (!same_neg && neg_pre.len > 0 && pc_match_raw(&c, neg_pre.p, neg_pre.len)) {
    neg = 1;
    matched = 1;
  } else if (pc_match_raw(&c, pos_pre.p, pos_pre.len)) {
    matched = 1;
    neg = 0;
  }
  if (!matched) {
    *out_index = start;
    *out_error = c.u16;
    return 0;
  }
  const Buf *suf = neg ? &neg_suf : &pos_suf;

  /* NaN / Infinity parsing. */
  int64_t nan_s = jc_decfs_getNaN(s->symbols);
  int64_t inf_s = jc_decfs_getInfinity(s->symbols);
  char *nan_u = to_utf8(nan_s), *inf_u = to_utf8(inf_s);
  if (pc_match(&c, nan_u)) {
    int32_t endidx = c.u16;
    *out_index = endidx;
    *out_error = -1;
    return jc_box(jc_class_for_name("java/lang/Double"), encode_double_bits(NAN));
  }
  if (pc_match(&c, inf_u)) {
    int32_t endidx = c.u16;
    *out_index = endidx;
    *out_error = -1;
    double v = neg ? -INFINITY : INFINITY;
    return jc_box(jc_class_for_name("java/lang/Double"), encode_double_bits(v));
  }

  int32_t zero_digit = jc_decfs_getZeroDigit(s->symbols);
  char decbuf[8], grpbuf[8];
  int declen = utf8_cp(jc_decfs_getDecimalSeparator(s->symbols), decbuf);
  int grplen = utf8_cp(jc_decfs_getGroupingSeparator(s->symbols), grpbuf);
  char expbuf[16];
  int64_t exp_s = jc_decfs_getExponentSeparator(s->symbols);
  char *exp_u = to_utf8(exp_s);
  int explen = (int)strlen(exp_u);
  if (explen <= 0 || explen > 15) { copy_cstr(expbuf, sizeof expbuf, "E"); explen = 1; }
  else { memcpy(expbuf, exp_u, (size_t)explen + 1); }

  char intpart[400], fracpart[400];
  int in = 0, fn = 0;
  int seen_dot = 0, seen_exp = 0, expval = 0, expneg = 0;
  int any_digit = 0;
  while (c.pos < c.len) {
    if (starts_with(c.s, c.len, c.pos, expbuf) && any_digit && !seen_exp) {
      pc_match_raw(&c, expbuf, (size_t)explen);
      seen_exp = 1;
      if (c.pos < c.len && (c.s[c.pos] == '+' || c.s[c.pos] == '-')) {
        expneg = c.s[c.pos] == '-';
        pc_advance(&c, 1);
      }
      int ed = 0;
      int got = 0;
      while (c.pos < c.len) {
        int d;
        if (!match_digit_cp(&c, zero_digit, &d)) break;
        ed = ed * 10 + d;
        got = 1;
        if (ed > 100000) break;
      }
      if (!got) {
        *out_index = start;
        *out_error = c.u16;
        return 0;
      }
      expval = expneg ? -ed : ed;
      break;
    }
    if (!seen_dot && c.pos + (size_t)declen <= c.len &&
        memcmp(c.s + c.pos, decbuf, (size_t)declen) == 0 && !s->parse_integer_only) {
      pc_match_raw(&c, decbuf, (size_t)declen);
      seen_dot = 1;
      continue;
    }
    if (!seen_dot && c.pos + (size_t)grplen <= c.len &&
        memcmp(c.s + c.pos, grpbuf, (size_t)grplen) == 0 && in > 0) {
      pc_match_raw(&c, grpbuf, (size_t)grplen);
      continue;
    }
    int d;
    if (match_digit_cp(&c, zero_digit, &d)) {
      any_digit = 1;
      if (!seen_dot) { if (in < 399) intpart[in++] = (char)('0' + d); }
      else { if (fn < 399) fracpart[fn++] = (char)('0' + d); }
      continue;
    }
    break;
  }
  if (!any_digit) {
    *out_index = start;
    *out_error = c.u16;
    return 0;
  }
  intpart[in] = '\0';
  fracpart[fn] = '\0';
  if (suf->len > 0) {
    if (!pc_match_raw(&c, suf->p, suf->len)) {
      *out_index = start;
      *out_error = c.u16;
      return 0;
    }
  }
  int total_exp = expval;
  if (s->multiplier == 100) total_exp -= 2;
  else if (s->multiplier == 1000) total_exp -= 3;
  char norm[900];
  snprintf(norm, sizeof norm, "%s%s%s%se%d",
           neg ? "-" : "", in ? intpart : "0", fn ? "." : "", fn ? fracpart : "", total_exp);
  if (s->parse_big_decimal) {
    jc_class *bk = jc_class_for_name("java/math/BigDecimal");
    int64_t bo = (int64_t)(intptr_t)jc_alloc(bk);
    jc_bigdec_init(bo, str_cstr(norm));
    *out_index = c.u16;
    *out_error = -1;
    return bo;
  }
  double v = strtod(norm, NULL);
  *out_index = c.u16;
  *out_error = -1;
  if (v == 0.0 && signbit(v)) {
    return jc_box(jc_class_for_name("java/lang/Double"), encode_double_bits(v));
  }
  if (isfinite(v) && v == floor(v) && v >= -9.223372036854775e18 && v < 9.223372036854775e18) {
    int64_t lv = (int64_t)v;
    if ((double)lv == v) {
      return jc_box(jc_class_for_name("java/lang/Long"), lv);
    }
  }
  return jc_box(jc_class_for_name("java/lang/Double"), encode_double_bits(v));
}

/* ------------------------------------------------------ ChoiceFormat core */

static int64_t jc_choice_format_core_static(NfState *s, double v, Buf *out, Segs *segs) {
  if (s->nchoices <= 0) return 0;
  int idx = 0;
  for (int i = 0; i < s->nchoices; i++) {
    if (v >= s->limits[i]) idx = i;
    else break;
  }
  int64_t str = s->choices[idx];
  if (str != 0) emit_piece_str(out, segs, str, jc_attr_const(30), jc_attr_const(30));
  return 0;
}

static void choice_clear(NfState *s) {
  s->limits = NULL;
  s->choices = NULL;
  s->nchoices = 0;
}

static void choice_set(NfState *s, double *limits, int64_t *choices, int32_t n) {
  s->limits = limits;
  s->choices = choices;
  s->nchoices = n;
}

static int choice_split_pattern(const char *pat, double **out_limits, int64_t **out_choices, int32_t *out_n) {
  size_t len = strlen(pat);
  int cap = 8, n = 0;
  double *limits = (double *)GC_MALLOC(sizeof(double) * (size_t)cap);
  int64_t *choices = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)cap);
  size_t segstart = 0;
  int q = 0;
  for (size_t i = 0; i <= len; i++) {
    int at_end = i == len;
    if (!at_end && pat[i] == '\'') {
      if (i + 1 < len && pat[i + 1] == '\'') { i++; continue; }
      q = !q;
      continue;
    }
    if (!at_end && (q || pat[i] != '|')) continue;
    size_t seglen = i - segstart;
    const char *seg = pat + segstart;
    /* find unquoted # or < */
    int sq = 0;
    size_t sep = (size_t)-1;
    int exclusive = 0;
    for (size_t k = 0; k < seglen; k++) {
      if (seg[k] == '\'') {
        if (k + 1 < seglen && seg[k + 1] == '\'') { k++; continue; }
        sq = !sq;
        continue;
      }
      if (!sq && (seg[k] == '#' || seg[k] == '<')) {
        sep = k;
        exclusive = seg[k] == '<';
        break;
      }
    }
    if (sep == (size_t)-1) {
      throw_iae("ChoiceFormat pattern must contain # or <");
    }
    char numbuf[128];
    copy_bounded_n(numbuf, sizeof numbuf, seg, sep);
    double lim = strtod(numbuf, NULL);
    if (exclusive) {
      lim = nextafter(lim, INFINITY);
    }
    char fmt[512];
    size_t fn = 0;
    sq = 0;
    for (size_t k = sep + 1; k < seglen; k++) {
      char ch = seg[k];
      if (ch == '\'') {
        if (k + 1 < seglen && seg[k + 1] == '\'') {
          if (fn + 1 < sizeof fmt) fmt[fn++] = '\'';
          k++;
          continue;
        }
        sq = !sq;
        continue;
      }
      if (!sq && ch == ' ' && fn == 0) continue;
      if (fn + 1 < sizeof fmt) fmt[fn++] = ch;
    }
    fmt[fn] = '\0';
    if (n == cap) {
      double *nl = (double *)GC_MALLOC(sizeof(double) * (size_t)(cap * 2));
      int64_t *nc = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(cap * 2));
      memcpy(nl, limits, sizeof(double) * (size_t)n);
      memcpy(nc, choices, sizeof(int64_t) * (size_t)n);
      limits = nl; choices = nc; cap *= 2;
    }
    limits[n] = lim;
    choices[n] = str_cstr(fmt);
    n++;
    segstart = i + 1;
  }
  *out_limits = limits;
  *out_choices = choices;
  *out_n = n;
  return 1;
}

static void cf_init_state(int64_t o) {
  NfState *s = (NfState *)GC_MALLOC(sizeof(NfState));
  nf_state_init(s, NF_CHOICE);
  s->locale = jc_locale_getDefault();
  nf_ensure_symbols(s);
  *(NfState **)((char *)(intptr_t)o + 8) = s;
}

void jc_cf_init_pattern(int64_t o, int64_t pattern) {
  if (pattern == 0) jc_throw_null();
  cf_init_state(o);
  NfState *s = nf_of(o);
  s->pattern = pattern;
  choice_split_pattern(to_utf8(pattern), &s->limits, &s->choices, &s->nchoices);
}

void jc_cf_init_arrays(int64_t o, int64_t limits, int64_t formats) {
  cf_init_state(o);
  if (limits == 0 || formats == 0) jc_throw_null();
  NfState *s = nf_of(o);
  jc_array *la = (jc_array *)(intptr_t)limits;
  jc_array *fa = (jc_array *)(intptr_t)formats;
  if (la->length != fa->length) throw_iae("ChoiceFormat limit/format length mismatch");
  s->nchoices = la->length;
  s->limits = (double *)GC_MALLOC(sizeof(double) * (size_t)(la->length > 0 ? la->length : 1));
  s->choices = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(fa->length > 0 ? fa->length : 1));
  for (int32_t i = 0; i < la->length; i++) {
    memcpy(&s->limits[i], la->data + (size_t)i * 8, 8);
    s->choices[i] = ((int64_t *)fa->data)[i];
    if (i > 0 && !(s->limits[i] > s->limits[i - 1])) {
      /* JDK allows equal limits? It requires strictly ascending for setChoices. */
      if (s->limits[i] < s->limits[i - 1]) throw_iae("bad ChoiceFormat limits");
    }
  }
}

void jc_cf_setChoices(int64_t o, int64_t limits, int64_t formats) {
  /* Preserve pattern/locale state while replacing choices. */
  NfState *s = nf_of(o);
  if (limits == 0 || formats == 0) jc_throw_null();
  jc_array *la = (jc_array *)(intptr_t)limits;
  jc_array *fa = (jc_array *)(intptr_t)formats;
  if (la->length != fa->length) throw_iae("ChoiceFormat limit/format length mismatch");
  s->nchoices = la->length;
  s->limits = (double *)GC_MALLOC(sizeof(double) * (size_t)(la->length > 0 ? la->length : 1));
  s->choices = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(fa->length > 0 ? fa->length : 1));
  for (int32_t i = 0; i < la->length; i++) {
    memcpy(&s->limits[i], la->data + (size_t)i * 8, 8);
    s->choices[i] = ((int64_t *)fa->data)[i];
  }
}

void jc_cf_applyPattern(int64_t o, int64_t pattern) {
  if (pattern == 0) jc_throw_null();
  NfState *s = nf_of(o);
  s->pattern = pattern;
  choice_split_pattern(to_utf8(pattern), &s->limits, &s->choices, &s->nchoices);
}

static void quote_choice_format(Buf *b, int64_t s) {
  char *u = to_utf8(s);
  int need = strchr(u, '|') != NULL || strchr(u, '<') != NULL ||
             strchr(u, '#') != NULL ||
             strstr(u, "\xE2\x89\xA4") != NULL;
  if (need) buf_cstr(b, "'");
  for (char *p = u; *p; p++) {
    if (*p == '\'') buf_cstr(b, "''");
    else {
      char t[2] = {*p, 0};
      buf_cstr(b, t);
    }
  }
  if (need) buf_cstr(b, "'");
}

int64_t jc_cf_toPattern(int64_t o) {
  NfState *s = nf_of(o);
  Buf b;
  buf_init(&b);
  for (int i = 0; i < s->nchoices; i++) {
    if (i) buf_cstr(&b, "|");
    double lim = s->limits[i];
    double less = nextafter(lim, -INFINITY);
    double try_le = fabs(remainder(lim, 1.0));
    double try_less = fabs(remainder(less, 1.0));
    if (try_le < try_less) {
      buf_str(&b, jc_double_to_string(encode_double_bits(lim)));
      buf_cstr(&b, "#");
    } else {
      if (lim == INFINITY) buf_cstr(&b, "\xE2\x88\x9E");
      else if (lim == -INFINITY) buf_cstr(&b, "-\xE2\x88\x9E");
      else buf_str(&b, jc_double_to_string(encode_double_bits(less)));
      buf_cstr(&b, "<");
    }
    quote_choice_format(&b, s->choices[i]);
  }
  return buf_string(&b);
}

int64_t jc_cf_getLimits(int64_t o) {
  NfState *s = nf_of(o);
  jc_class *ak = jc_class_for_name("[D");
  int64_t arr = (int64_t)(intptr_t)jc_newarray(ak, s->nchoices, 8);
  jc_array *a = (jc_array *)(intptr_t)arr;
  for (int i = 0; i < s->nchoices; i++) memcpy(a->data + (size_t)i * 8, &s->limits[i], 8);
  return arr;
}
int64_t jc_cf_getFormats(int64_t o) {
  NfState *s = nf_of(o);
  jc_class *ak = jc_class_for_name("[Ljava/lang/Object;");
  int64_t arr = (int64_t)(intptr_t)jc_newarray(ak, s->nchoices, 8);
  jc_array *a = (jc_array *)(intptr_t)arr;
  for (int i = 0; i < s->nchoices; i++) ((int64_t *)a->data)[i] = s->choices[i];
  return arr;
}

static int64_t choice_parse_impl(NfState *s, int64_t text, int32_t start,
                                 int32_t *out_index, int32_t *out_error) {
  if (text == 0) jc_throw_null();
  jc_string *ts = as_str(text);
  if (start < 0) start = 0;
  if (start > ts->length) { *out_index = start; *out_error = start; return 0; }
  char *utf = to_utf8(text);
  size_t boff = utf16_to_utf8_offset(ts, start);
  PCursor c;
  c.s = utf; c.len = strlen(utf); c.pos = boff; c.u16 = start;
  for (int i = 0; i < s->nchoices; i++) {
    char *fmt = to_utf8(s->choices[i]);
    size_t fl = strlen(fmt);
    if (fl <= c.len - c.pos && memcmp(c.s + c.pos, fmt, fl) == 0) {
      pc_advance(&c, fl);
      *out_index = c.u16;
      *out_error = -1;
      return jc_box(jc_class_for_name("java/lang/Double"),
                    encode_double_bits(s->limits[i]));
    }
  }
  *out_index = start;
  *out_error = start;
  return jc_box(jc_class_for_name("java/lang/Double"), encode_double_bits(NAN));
}

int64_t jc_cf_format_double_sb(int64_t o, int64_t bits, int64_t sb, int64_t fp) {
  Buf b; buf_init(&b);
  Segs segs; memset(&segs, 0, sizeof segs);
  nf_format_value(o, 0, 0, bits, &b, fp != 0 ? &segs : NULL);
  return nf_format_sb_finish(o, &b, sb, fp, &segs, 0);
}
int64_t jc_cf_format_long_sb(int64_t o, int64_t v, int64_t sb, int64_t fp) {
  Buf b; buf_init(&b);
  Segs segs; memset(&segs, 0, sizeof segs);
  nf_format_value(o, 1, v, 0, &b, fp != 0 ? &segs : NULL);
  return nf_format_sb_finish(o, &b, sb, fp, &segs, 0);
}
int64_t jc_cf_format_double_str(int64_t o, int64_t bits) { return jc_nf_format_double_str(o, bits); }
int64_t jc_cf_format_long_str(int64_t o, int64_t v) { return jc_nf_format_long_str(o, v); }
int64_t jc_cf_format_obj_str(int64_t o, int64_t obj) { return jc_nf_format_obj_str(o, obj); }
int64_t jc_cf_format_obj_sb(int64_t o, int64_t obj, int64_t sb, int64_t fp) {
  return jc_nf_format_obj_sb(o, obj, sb, fp);
}

static int64_t choice_parse_pp(int64_t o, int64_t text, int64_t ppObj) {
  NfState *s = nf_of(o);
  int32_t start = ppObj != 0 ? pp_of(ppObj)->index : 0;
  int32_t end = start, err = -1;
  int64_t r = choice_parse_impl(s, text, start, &end, &err);
  if (ppObj != 0) {
    jc_pp *p = pp_of(ppObj);
    p->index = end;
    p->error_index = (r != 0 && err < 0) ? -1 : err;
  }
  return r;
}

int64_t jc_cf_nextDouble(int64_t bits) {
  double d = decode_double_bits(bits);
  if (isnan(d)) return bits;
  if (isinf(d)) return d > 0 ? bits : encode_double_bits(-DBL_MAX);
  if (d == 0.0) return encode_double_bits(DBL_TRUE_MIN);
  uint64_t u;
  memcpy(&u, &d, 8);
  if (d > 0) u++;
  else u--;
  memcpy(&d, &u, 8);
  return encode_double_bits(d);
}
int64_t jc_cf_nextDouble_dir(int64_t bits, int32_t positive) {
  double d = decode_double_bits(bits);
  if (positive) return jc_cf_nextDouble(bits);
  return encode_double_bits(-decode_double_bits(jc_cf_nextDouble(encode_double_bits(-d))));
}
int64_t jc_cf_previousDouble(int64_t bits) {
  double d = decode_double_bits(bits);
  return encode_double_bits(-decode_double_bits(jc_cf_nextDouble(encode_double_bits(-d))));
}
/* ------------------------------------------ NumberFormat common methods */

int32_t jc_nf_isParseIntegerOnly(int64_t o) { return nf_of(o)->parse_integer_only; }
void jc_nf_setParseIntegerOnly(int64_t o, int32_t v) { nf_of(o)->parse_integer_only = v != 0; }
int32_t jc_nf_isGroupingUsed(int64_t o) { return nf_of(o)->grouping_used; }
void jc_nf_setGroupingUsed(int64_t o, int32_t v) { nf_of(o)->grouping_used = v != 0; }

int32_t jc_nf_getMaximumIntegerDigits(int64_t o) { return nf_of(o)->max_int; }
void jc_nf_setMaximumIntegerDigits(int64_t o, int32_t v) {
  NfState *s = nf_of(o);
  if (v < 0) v = 0;
  if (v > 309) v = 309;
  s->max_int = v;
  s->max_int_explicit = 1;
}
int32_t jc_nf_getMinimumIntegerDigits(int64_t o) { return nf_of(o)->min_int; }
void jc_nf_setMinimumIntegerDigits(int64_t o, int32_t v) {
  NfState *s = nf_of(o);
  if (v < 0) v = 0;
  if (v > 309) v = 309;
  s->min_int = v;
  if (s->min_int > s->max_int) s->min_int = s->max_int;
}
int32_t jc_nf_getMaximumFractionDigits(int64_t o) { return nf_of(o)->max_frac; }
void jc_nf_setMaximumFractionDigits(int64_t o, int32_t v) {
  NfState *s = nf_of(o);
  if (v < 0) v = 0;
  if (v > 340) v = 340;
  s->max_frac = v;
  if (s->min_frac > v) s->min_frac = v;
}
int32_t jc_nf_getMinimumFractionDigits(int64_t o) { return nf_of(o)->min_frac; }
void jc_nf_setMinimumFractionDigits(int64_t o, int32_t v) {
  NfState *s = nf_of(o);
  if (v < 0) v = 0;
  if (v > 340) v = 340;
  s->min_frac = v;
  if (s->max_frac < v) s->max_frac = v;
}

int64_t jc_nf_getCurrency(int64_t o) {
  NfState *s = nf_of(o);
  if (s->currency != 0) return s->currency;
  return jc_currency_getInstance_locale(s->locale ? s->locale : jc_locale_getDefault());
}
void jc_nf_setCurrency(int64_t o, int64_t cur) {
  if (cur == 0) jc_throw_null();
  NfState *s = nf_of(o);
  s->currency = cur;
  if (s->symbols != 0) jc_decfs_setCurrency(s->symbols, cur);
  if (strcmp(jc_class_of(o)->name, "java/text/DecimalFormat") == 0 && s->pattern != 0) {
    /* Re-substitute currency symbols live at format time; no pattern change. */
  }
}
int64_t jc_nf_getRoundingMode(int64_t o) {
  return jc_roundingmode_of(nf_of(o)->rounding_mode);
}
void jc_nf_setRoundingMode(int64_t o, int64_t rm) {
  if (rm == 0) jc_throw_null();
  nf_of(o)->rounding_mode = jc_roundingmode_ordinal(rm);
}

/* -------------------------------------------------- DecimalFormat methods */

static void nf_prefix_string(NfState *s, const char *raw, int64_t *out) {
  Buf b;
  buf_init(&b);
  subst_affix(s, raw, &b);
  *out = buf_string(&b);
}

int64_t jc_df_getPositivePrefix(int64_t o) {
  NfState *s = nf_of(o);
  Buf b; buf_init(&b); subst_affix(s, s->pos_prefix, &b); return buf_string(&b);
}
int64_t jc_df_getPositiveSuffix(int64_t o) {
  NfState *s = nf_of(o);
  Buf b; buf_init(&b); subst_affix(s, s->pos_suffix, &b); return buf_string(&b);
}
int64_t jc_df_getNegativePrefix(int64_t o) {
  NfState *s = nf_of(o);
  Buf b; buf_init(&b); subst_affix(s, s->neg_prefix, &b); return buf_string(&b);
}
int64_t jc_df_getNegativeSuffix(int64_t o) {
  NfState *s = nf_of(o);
  Buf b; buf_init(&b); subst_affix(s, s->neg_suffix, &b); return buf_string(&b);
}
static void df_set_affix(int64_t o, int which, int64_t str) {
  if (str == 0) jc_throw_null();
  NfState *s = nf_of(o);
  char *u = to_utf8(str);
  if (which == 0) copy_cstr(s->pos_prefix, sizeof s->pos_prefix, u);
  else if (which == 1) copy_cstr(s->neg_prefix, sizeof s->neg_prefix, u);
  else if (which == 2) copy_cstr(s->pos_suffix, sizeof s->pos_suffix, u);
  else copy_cstr(s->neg_suffix, sizeof s->neg_suffix, u);
}
void jc_df_setPositivePrefix(int64_t o, int64_t s) { df_set_affix(o, 0, s); }
void jc_df_setNegativePrefix(int64_t o, int64_t s) { df_set_affix(o, 1, s); }
void jc_df_setPositiveSuffix(int64_t o, int64_t s) { df_set_affix(o, 2, s); }
void jc_df_setNegativeSuffix(int64_t o, int64_t s) { df_set_affix(o, 3, s); }

int32_t jc_df_getMultiplier(int64_t o) { return nf_of(o)->multiplier; }
void jc_df_setMultiplier(int64_t o, int32_t v) {
  if (v == 0) throw_iae("multiplier cannot be zero");
  nf_of(o)->multiplier = v;
}
int32_t jc_df_getGroupingSize(int64_t o) { return nf_of(o)->grouping_size; }
void jc_df_setGroupingSize(int64_t o, int32_t v) {
  if (v < 0) v = 0;
  nf_of(o)->grouping_size = v;
}
int32_t jc_df_isDecimalSeparatorAlwaysShown(int64_t o) { return nf_of(o)->decimal_always; }
void jc_df_setDecimalSeparatorAlwaysShown(int64_t o, int32_t v) { nf_of(o)->decimal_always = v != 0; }
int32_t jc_df_isParseBigDecimal(int64_t o) { return nf_of(o)->parse_big_decimal; }
void jc_df_setParseBigDecimal(int64_t o, int32_t v) { nf_of(o)->parse_big_decimal = v != 0; }

void jc_df_applyPattern(int64_t o, int64_t pattern) { nf_apply_pattern(nf_of(o), pattern); }

static int affix_literal_needs_quote(const char *s, size_t n) {
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)s[i];
    if (c == '0' || c == '#' || c == '.' || c == ',' || c == '%' ||
        c == '-' || c == ';')
      return 1;
    if (c == 0xC2 && i + 1 < n && (unsigned char)s[i + 1] == 0xA4) return 1;
    if (c == 0xE2 && i + 2 < n && (unsigned char)s[i + 1] == 0x80 &&
        (unsigned char)s[i + 2] == 0xB0)
      return 1;
  }
  return 0;
}

static void append_affix_literal(Buf *b, const char *s, size_t n) {
  int need = affix_literal_needs_quote(s, n);
  if (need) buf_cstr(b, "'");
  for (size_t i = 0; i < n; i++) {
    if (s[i] == '\'') buf_cstr(b, "''");
    else buf_bytes(b, s + i, 1);
  }
  if (need) buf_cstr(b, "'");
}

static void append_affix_pattern(Buf *b, const char *raw) {
  size_t len = strlen(raw);
  for (size_t i = 0; i < len;) {
    if ((unsigned char)raw[i] == AFFIX_MARK && i + 1 < len) {
      char kind = raw[i + 1];
      i += 2;
      if (kind == 'S') buf_cstr(b, "-");
      else if (kind == 'P') buf_cstr(b, "%");
      else if (kind == 'M') buf_cstr(b, "\xE2\x80\xB0");
      else if (kind == 'C') buf_cstr(b, "\xC2\xA4");
      else if (kind == 'I') buf_cstr(b, "\xC2\xA4\xC2\xA4");
      continue;
    }
    size_t j = i;
    while (j < len && !((unsigned char)raw[j] == AFFIX_MARK && j + 1 < len)) j++;
    append_affix_literal(b, raw + i, j - i);
    i = j;
  }
}

static void df_build_body(NfState *s, Buf *b) {
  if (s->use_exponent) {
    int intlen = s->min_int > 0 ? s->min_int : 1;
    for (int i = 0; i < intlen; i++) buf_cstr(b, "0");
    if (s->max_frac > 0 || s->min_frac > 0) {
      buf_cstr(b, ".");
      for (int i = 0; i < s->max_frac; i++) buf_cstr(b, i < s->min_frac ? "0" : "#");
    }
    buf_cstr(b, "E");
    if (s->exp_plus) buf_cstr(b, "+");
    int ed = s->exp_min_digits > 0 ? s->exp_min_digits : 1;
    for (int i = 0; i < ed; i++) buf_cstr(b, "0");
    return;
  }
  if (s->grouping_used) {
    buf_cstr(b, "#,##");
    if (s->min_int > 0) {
      for (int i = 0; i < s->min_int; i++) buf_cstr(b, "0");
    } else {
      buf_cstr(b, "#");
    }
  } else {
    buf_cstr(b, "#");
    for (int i = 0; i < s->min_int; i++) buf_cstr(b, "0");
  }
  if (s->max_frac > 0 || s->min_frac > 0) {
    buf_cstr(b, ".");
    for (int i = 0; i < s->max_frac; i++) buf_cstr(b, i < s->min_frac ? "0" : "#");
  }
}

int64_t jc_df_toPattern(int64_t o) {
  NfState *s = nf_of(o);
  Buf b;
  buf_init(&b);
  append_affix_pattern(&b, s->pos_prefix);
  df_build_body(s, &b);
  append_affix_pattern(&b, s->pos_suffix);
  if (s->has_neg_pattern) {
    buf_cstr(&b, ";");
    append_affix_pattern(&b, s->neg_prefix);
    df_build_body(s, &b);
    append_affix_pattern(&b, s->neg_suffix);
  }
  return buf_string(&b);
}
static int cp_prefix_bytes(const char *s, size_t pos, int32_t cp, size_t *outlen) {
  char tmp[4];
  int n = utf8_cp(cp, tmp);
  if (pos + (size_t)n <= strlen(s) && memcmp(s + pos, tmp, (size_t)n) == 0) {
    *outlen = (size_t)n;
    return 1;
  }
  return 0;
}

static int64_t df_convert_pattern_syms(NfState *s, int64_t pattern, int to_local) {
  if (pattern == 0) jc_throw_null();
  nf_ensure_symbols(s);
  char *pat = to_utf8(pattern);
  size_t len = strlen(pat);
  int32_t dec_cp = jc_decfs_getDecimalSeparator(s->symbols);
  int32_t grp_cp = jc_decfs_getGroupingSeparator(s->symbols);
  int32_t zero_cp = jc_decfs_getZeroDigit(s->symbols);
  Buf out; buf_init(&out);
  int q = 0;
  for (size_t i = 0; i < len;) {
    char c = pat[i];
    if (c == '\'') {
      if (i + 1 < len && pat[i + 1] == '\'') { buf_bytes(&out, "''", 2); i += 2; continue; }
      q = !q;
      buf_bytes(&out, "'", 1);
      i++;
      continue;
    }
    if (!q && to_local && c == '.') { buf_cp(&out, dec_cp); i++; continue; }
    if (!q && to_local && c == ',') { buf_cp(&out, grp_cp); i++; continue; }
    if (!q && to_local && c >= '0' && c <= '9') {
      buf_cp(&out, zero_cp + (c - '0'));
      i++;
      continue;
    }
    if (!q && !to_local) {
      size_t n = 0;
      if (cp_prefix_bytes(pat, i, dec_cp, &n)) { buf_cstr(&out, "."); i += n; continue; }
      if (cp_prefix_bytes(pat, i, grp_cp, &n)) { buf_cstr(&out, ","); i += n; continue; }
      int converted = 0;
      for (int d = 0; d < 10; d++) {
        if (cp_prefix_bytes(pat, i, zero_cp + d, &n)) {
          char tmp[2] = {(char)('0' + d), 0};
          buf_cstr(&out, tmp);
          i += n;
          converted = 1;
          break;
        }
      }
      if (converted) continue;
    }
    buf_bytes(&out, pat + i, 1);
    i++;
  }
  return buf_string(&out);
}

int64_t jc_df_toLocalizedPattern(int64_t o) {
  NfState *s = nf_of(o);
  int64_t stdpat = jc_df_toPattern(o);
  return df_convert_pattern_syms(s, stdpat, 1);
}
void jc_df_applyLocalizedPattern(int64_t o, int64_t pattern) {
  NfState *s = nf_of(o);
  int64_t stdpat = df_convert_pattern_syms(s, pattern, 0);
  nf_apply_pattern(s, stdpat);
}

int64_t jc_df_getDecimalFormatSymbols(int64_t o) {
  NfState *s = nf_of(o);
  nf_ensure_symbols(s);
  return s->symbols;
}
void jc_df_setDecimalFormatSymbols(int64_t o, int64_t sym) {
  if (sym == 0) jc_throw_null();
  NfState *s = nf_of(o);
  s->symbols = sym;
  s->locale = jc_decfs_getLocale(sym);
}

/* ------------------------------------------- NumberFormat parse methods */

static int64_t nf_parse_dispatch(int64_t o, int64_t text, int32_t start,
                                 int32_t *out_index, int32_t *out_error) {
  NfState *s = nf_of(o);
  if (s->kind == NF_CHOICE) return choice_parse_impl(s, text, start, out_index, out_error);
  return nf_parse_decimal_impl(s, text, start, out_index, out_error);
}

int64_t jc_nf_parse_pp(int64_t o, int64_t text, int64_t ppObj) {
  int32_t start = ppObj != 0 ? pp_of(ppObj)->index : 0;
  int32_t end = start, err = -1;
  int64_t r = nf_parse_dispatch(o, text, start, &end, &err);
  if (ppObj != 0) {
    jc_pp *p = pp_of(ppObj);
    p->index = end;
    p->error_index = (r != 0 && err < 0) ? -1 : err;
  }
  return r;
}

int64_t jc_nf_parse_str(int64_t o, int64_t text) {
  if (text == 0) jc_throw_null();
  int32_t start = 0, end = 0, err = 0;
  int64_t r = nf_parse_dispatch(o, text, 0, &end, &err);
  if (r == 0 || err >= 0) {
    char msg[512];
    char *u = to_utf8(text);
    snprintf(msg, sizeof msg, "Unparseable number: \"%s\"", u ? u : "");
    throw_parse_exception(text, err >= 0 ? err : start, msg);
  }
  return r;
}

int64_t jc_nf_parse_obj_pp(int64_t o, int64_t text, int64_t ppObj) {
  return jc_nf_parse_pp(o, text, ppObj);
}
int64_t jc_nf_parse_obj_str(int64_t o, int64_t text) { return jc_nf_parse_str(o, text); }

/* -------------------------------------------------------- clone / equal */

int64_t jc_nf_clone(int64_t o) {
  NfState *s = nf_of(o);
  const char *cls = s->kind == NF_CHOICE ? "java/text/ChoiceFormat" : "java/text/DecimalFormat";
  jc_class *k = jc_class_for_name(cls);
  int64_t r = (int64_t)(intptr_t)jc_alloc(k);
  NfState *n = (NfState *)GC_MALLOC(sizeof(NfState));
  *n = *s;
  if (s->kind == NF_CHOICE && s->nchoices > 0) {
    n->limits = (double *)GC_MALLOC(sizeof(double) * (size_t)s->nchoices);
    n->choices = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)s->nchoices);
    memcpy(n->limits, s->limits, sizeof(double) * (size_t)s->nchoices);
    memcpy(n->choices, s->choices, sizeof(int64_t) * (size_t)s->nchoices);
  }
  *(NfState **)((char *)(intptr_t)r + 8) = n;
  return r;
}

int32_t jc_nf_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  NfState *x = *(NfState **)((char *)(intptr_t)a + 8);
  NfState *y = *(NfState **)((char *)(intptr_t)b + 8);
  if (x == NULL || y == NULL || x->kind != y->kind) return 0;
  if (x->kind == NF_CHOICE) {
    if (x->nchoices != y->nchoices) return 0;
    for (int i = 0; i < x->nchoices; i++) {
      if (memcmp(&x->limits[i], &y->limits[i], 8) != 0) return 0;
      if (!jc_str_equals(x->choices[i], y->choices[i])) return 0;
    }
    return 1;
  }
  return x->parse_integer_only == y->parse_integer_only &&
         x->grouping_used == y->grouping_used && x->max_int == y->max_int &&
         x->min_int == y->min_int && x->max_frac == y->max_frac &&
         x->min_frac == y->min_frac && x->rounding_mode == y->rounding_mode &&
         x->multiplier == y->multiplier && x->grouping_size == y->grouping_size &&
         x->decimal_always == y->decimal_always && x->parse_big_decimal == y->parse_big_decimal &&
         x->use_exponent == y->use_exponent && x->exp_min_digits == y->exp_min_digits;
}
int32_t jc_nf_hashCode(int64_t o) {
  NfState *s = nf_of(o);
  int32_t h = s->kind * 7 + s->min_int * 31 + s->max_frac * 37 + s->grouping_used * 11;
  if (s->kind == NF_CHOICE) {
    for (int i = 0; i < s->nchoices; i++) {
      h = h * 31 + jc_str_hashCode(s->choices[i]);
    }
  } else {
    h = h * 31 + jc_str_hashCode(s->pattern);
  }
  return h;
}

/* --------------------------------------- formatToCharacterIterator helper */

static int64_t attr_iter_from_segments(int64_t text, Segs *segs) {
  jc_class *k = jc_class_for_name("java/text/AttributedString");
  int64_t aso = (int64_t)(intptr_t)jc_alloc(k);
  jc_as_init_str(aso, text);
  for (int32_t i = 0; i < segs->n; i++) {
    FSeg *f = &segs->v[i];
    if (f->attr == 0 || f->start >= f->end) continue;
    int64_t val = f->value != 0 ? f->value : f->attr;
    jc_as_addAttribute_range(aso, f->attr, val, f->start, f->end);
  }
  return jc_as_getIterator(aso);
}

int64_t jc_nf_formatToCharacterIterator(int64_t o, int64_t obj) {
  Buf b;
  buf_init(&b);
  Segs segs;
  memset(&segs, 0, sizeof segs);
  nf_format_obj_to_buf(o, obj, &b, &segs);
  int64_t text = buf_string(&b);
  return attr_iter_from_segments(text, &segs);
}
/* ------------------------------------------ DateFormat / SimpleDateFormat */

typedef struct {
  int64_t pattern;
  int64_t symbols;
  int64_t timezone;
  int64_t locale;
  int64_t calendar;
  int64_t number_format;
  int64_t two_digit_start;
  int32_t lenient;
} DfState;

static DfState *df_of(int64_t o) {
  if (o == 0) jc_throw_null();
  DfState *s = *(DfState **)((char *)(intptr_t)o + 8);
  if (s == NULL) jc_throw_null();
  return s;
}

static int64_t sdf_symbols(DfState *s) {
  if (s->symbols == 0) s->symbols = jc_dfs_getInstance_locale(s->locale);
  return s->symbols;
}

static void df_state_init(DfState *s, int64_t pattern, int64_t locale, int64_t symbols) {
  memset(s, 0, sizeof *s);
  s->pattern = pattern;
  s->symbols = symbols;
  if (symbols != 0) locale = jc_dfs_getLocale(symbols);
  if (locale == 0) locale = jc_locale_getDefault();
  s->locale = locale;
  s->timezone = 0;
  s->calendar = 0;
  s->number_format = 0;
  s->two_digit_start = 0;
  s->lenient = 1;
}

static int64_t new_sdf_object(int64_t pattern, int64_t locale, int64_t symbols) {
  jc_class *k = jc_class_for_name("java/text/SimpleDateFormat");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  DfState *s = (DfState *)GC_MALLOC(sizeof(DfState));
  df_state_init(s, pattern, locale, symbols);
  *(DfState **)((char *)(intptr_t)o + 8) = s;
  return o;
}

void jc_sdf_init(int64_t o, int64_t pattern) {
  if (pattern == 0) jc_throw_null();
  DfState *s = (DfState *)GC_MALLOC(sizeof(DfState));
  df_state_init(s, pattern, jc_locale_getDefault(), 0);
  *(DfState **)((char *)(intptr_t)o + 8) = s;
}

void jc_sdf_init_locale(int64_t o, int64_t pattern, int64_t locale) {
  if (pattern == 0) jc_throw_null();
  DfState *s = (DfState *)GC_MALLOC(sizeof(DfState));
  df_state_init(s, pattern, locale ? locale : jc_locale_getDefault(), 0);
  *(DfState **)((char *)(intptr_t)o + 8) = s;
}

void jc_sdf_init_symbols(int64_t o, int64_t pattern, int64_t symbols) {
  if (pattern == 0 || symbols == 0) jc_throw_null();
  DfState *s = (DfState *)GC_MALLOC(sizeof(DfState));
  df_state_init(s, pattern, jc_dfs_getLocale(symbols), symbols);
  *(DfState **)((char *)(intptr_t)o + 8) = s;
}

void jc_sdf_setTimeZone(int64_t o, int64_t zone) {
  if (zone == 0) jc_throw_null();
  DfState *s = df_of(o);
  s->timezone = zone;
  if (s->calendar != 0) jc_calendar_setTimeZone(s->calendar, zone);
}
int64_t jc_sdf_getTimeZone(int64_t o) {
  DfState *s = df_of(o);
  if (s->timezone != 0) return s->timezone;
  if (s->calendar != 0) return jc_calendar_getTimeZone(s->calendar);
  return jc_timezone_getDefault();
}
void jc_sdf_applyPattern(int64_t o, int64_t pattern) {
  if (pattern == 0) jc_throw_null();
  df_of(o)->pattern = pattern;
}
int64_t jc_sdf_toPattern(int64_t o) { return df_of(o)->pattern; }
int64_t jc_sdf_toLocalizedPattern(int64_t o) { return df_of(o)->pattern; }
void jc_sdf_applyLocalizedPattern(int64_t o, int64_t pattern) { jc_sdf_applyPattern(o, pattern); }

void jc_sdf_setLenient(int64_t o, int32_t v) { df_of(o)->lenient = v != 0; }
int32_t jc_sdf_isLenient(int64_t o) { return df_of(o)->lenient; }

int64_t jc_sdf_getDateFormatSymbols(int64_t o) {
  DfState *s = df_of(o);
  return sdf_symbols(s);
}
void jc_sdf_setDateFormatSymbols(int64_t o, int64_t symbols) {
  if (symbols == 0) jc_throw_null();
  DfState *s = df_of(o);
  s->symbols = symbols;
  s->locale = jc_dfs_getLocale(symbols);
}
int64_t jc_sdf_get2DigitYearStart(int64_t o) {
  DfState *s = df_of(o);
  int64_t millis = s->two_digit_start;
  if (millis == 0) {
    int64_t now = jc_system_currentTimeMillis();
    /* JDK default: 80 years before now. */
    millis = now - (int64_t)80 * 365 * 24 * 3600 * 1000LL;
  }
  jc_class *dk = jc_class_for_name("java/util/Date");
  int64_t d = (int64_t)(intptr_t)jc_alloc(dk);
  *(int64_t *)((char *)(intptr_t)d + 8) = millis;
  return d;
}
void jc_sdf_set2DigitYearStart(int64_t o, int64_t date) {
  if (date == 0) jc_throw_null();
  DfState *s = df_of(o);
  s->two_digit_start = *(int64_t *)((char *)(intptr_t)date + 8);
}

int64_t jc_sdf_getCalendar(int64_t o) {
  DfState *s = df_of(o);
  if (s->calendar == 0) {
    s->calendar = jc_calendar_getInstance_tz_locale(jc_sdf_getTimeZone(o), s->locale);
  }
  return s->calendar;
}
void jc_sdf_setCalendar(int64_t o, int64_t cal) {
  if (cal == 0) jc_throw_null();
  DfState *s = df_of(o);
  s->calendar = cal;
  s->timezone = jc_calendar_getTimeZone(cal);
}
int64_t jc_sdf_getNumberFormat(int64_t o) {
  DfState *s = df_of(o);
  if (s->number_format == 0) s->number_format = jc_nf_factory(0, s->locale);
  return s->number_format;
}
void jc_sdf_setNumberFormat(int64_t o, int64_t nf) {
  if (nf == 0) jc_throw_null();
  df_of(o)->number_format = nf;
}

/* ------------------------------------------------------ date pattern text */

static int locale_starts(const char *lang, const char *p) {
  return strncmp(lang, p, strlen(p)) == 0;
}

typedef struct {
  const char *tag;
  const char *d[4];
  const char *t[4];
  const char *sep;
} DatePatRow;

static const DatePatRow date_pat_rows[] = {
  {"en-US", {"EEEE, MMMM d, y", "MMMM d, y", "MMM d, y", "M/d/yy"}, {"h:mm:ss\342\200\257a zzzz", "h:mm:ss\342\200\257a z", "h:mm:ss\342\200\257a", "h:mm\342\200\257a"}, ", "},
  {"en-GB", {"EEEE, d MMMM y", "d MMMM y", "d MMM y", "dd/MM/y"}, {"HH:mm:ss zzzz", "HH:mm:ss z", "HH:mm:ss", "HH:mm"}, ", "},
  {"en-CA", {"EEEE, MMMM d, y", "MMMM d, y", "MMM d, y", "y-MM-dd"}, {"h:mm:ss\342\200\257a zzzz", "h:mm:ss\342\200\257a z", "h:mm:ss\342\200\257a", "h:mm\342\200\257a"}, ", "},
  {"en-AU", {"EEEE, d MMMM y", "d MMMM y", "d MMM y", "d/M/yy"}, {"h:mm:ss\342\200\257a zzzz", "h:mm:ss\342\200\257a z", "h:mm:ss\342\200\257a", "h:mm\342\200\257a"}, ", "},
  {"en-IN", {"EEEE, d MMMM, y", "d MMMM y", "dd-MMM-y", "dd/MM/yy"}, {"h:mm:ss\342\200\257a zzzz", "h:mm:ss\342\200\257a z", "h:mm:ss\342\200\257a", "h:mm\342\200\257a"}, ", "},
  {"fr-FR", {"EEEE d MMMM y", "d MMMM y", "d MMM y", "dd/MM/y"}, {"HH:mm:ss zzzz", "HH:mm:ss z", "HH:mm:ss", "HH:mm"}, ", "},
  {"fr-CA", {"EEEE d MMMM y", "d MMMM y", "d MMM y", "y-MM-dd"}, {"HH 'h' mm 'min' ss 's' zzzz", "HH 'h' mm 'min' ss 's' z", "HH 'h' mm 'min' ss 's'", "HH 'h' mm"}, ", "},
  {"de-DE", {"EEEE, d. MMMM y", "d. MMMM y", "dd.MM.y", "dd.MM.yy"}, {"HH:mm:ss zzzz", "HH:mm:ss z", "HH:mm:ss", "HH:mm"}, ", "},
  {"de-AT", {"EEEE, d. MMMM y", "d. MMMM y", "dd.MM.y", "dd.MM.yy"}, {"HH:mm:ss zzzz", "HH:mm:ss z", "HH:mm:ss", "HH:mm"}, ", "},
  {"de-CH", {"EEEE, d. MMMM y", "d. MMMM y", "dd.MM.y", "dd.MM.yy"}, {"HH:mm:ss zzzz", "HH:mm:ss z", "HH:mm:ss", "HH:mm"}, ", "},
  {"es-ES", {"EEEE, d 'de' MMMM 'de' y", "d 'de' MMMM 'de' y", "d MMM y", "d/M/yy"}, {"H:mm:ss (zzzz)", "H:mm:ss z", "H:mm:ss", "H:mm"}, ", "},
  {"es-MX", {"EEEE, d 'de' MMMM 'de' y", "d 'de' MMMM 'de' y", "d MMM y", "dd/MM/yy"}, {"HH:mm:ss zzzz", "HH:mm:ss z", "HH:mm:ss", "HH:mm"}, ", "},
  {"it-IT", {"EEEE d MMMM y", "d MMMM y", "d MMM y", "dd/MM/yy"}, {"HH:mm:ss zzzz", "HH:mm:ss z", "HH:mm:ss", "HH:mm"}, " "},
  {"pt-BR", {"EEEE, d 'de' MMMM 'de' y", "d 'de' MMMM 'de' y", "d 'de' MMM 'de' y", "dd/MM/y"}, {"HH:mm:ss zzzz", "HH:mm:ss z", "HH:mm:ss", "HH:mm"}, " "},
  {"pt-PT", {"EEEE, d 'de' MMMM 'de' y", "d 'de' MMMM 'de' y", "dd/MM/y", "dd/MM/yy"}, {"HH:mm:ss zzzz", "HH:mm:ss z", "HH:mm:ss", "HH:mm"}, ", "},
  {"ja-JP", {"y\345\271\264M\346\234\210d\346\227\245EEEE", "y\345\271\264M\346\234\210d\346\227\245", "y/MM/dd", "y/MM/dd"}, {"H\346\231\202mm\345\210\206ss\347\247\222 zzzz", "H:mm:ss z", "H:mm:ss", "H:mm"}, " "},
  {"zh-CN", {"y\345\271\264M\346\234\210d\346\227\245EEEE", "y\345\271\264M\346\234\210d\346\227\245", "y\345\271\264M\346\234\210d\346\227\245", "y/M/d"}, {"zzzz HH:mm:ss", "z HH:mm:ss", "HH:mm:ss", "HH:mm"}, " "},
  {"zh-TW", {"y\345\271\264M\346\234\210d\346\227\245 EEEE", "y\345\271\264M\346\234\210d\346\227\245", "y\345\271\264M\346\234\210d\346\227\245", "y/M/d"}, {"ah:mm:ss [zzzz]", "ah:mm:ss [z]", "ah:mm:ss", "ah:mm"}, " "},
  {"zh-HK", {"y\345\271\264M\346\234\210d\346\227\245EEEE", "y\345\271\264M\346\234\210d\346\227\245", "y\345\271\264M\346\234\210d\346\227\245", "d/M/y"}, {"ah:mm:ss [zzzz]", "ah:mm:ss [z]", "ah:mm:ss", "ah:mm"}, " "},
  {"ko-KR", {"y\353\205\204 M\354\233\224 d\354\235\274 EEEE", "y\353\205\204 M\354\233\224 d\354\235\274", "y. M. d.", "yy. M. d."}, {"a h\354\213\234 m\353\266\204 s\354\264\210 zzzz", "a h\354\213\234 m\353\266\204 s\354\264\210 z", "a h:mm:ss", "a h:mm"}, " "},
  {"ru-RU", {"EEEE, d MMMM y\342\200\257'\320\263'.", "d MMMM y\342\200\257'\320\263'.", "d MMM y\342\200\257'\320\263'.", "dd.MM.y"}, {"HH:mm:ss zzzz", "HH:mm:ss z", "HH:mm:ss", "HH:mm"}, ", "},
  {"sv-SE", {"EEEE d MMMM y", "d MMMM y", "d MMM y", "y-MM-dd"}, {"HH:mm:ss zzzz", "HH:mm:ss z", "HH:mm:ss", "HH:mm"}, " "},
  {"nl-NL", {"EEEE d MMMM y", "d MMMM y", "d MMM y", "dd-MM-y"}, {"HH:mm:ss zzzz", "HH:mm:ss z", "HH:mm:ss", "HH:mm"}, " "},
  {"nl-BE", {"EEEE d MMMM y", "d MMMM y", "d MMM y", "d/MM/y"}, {"HH:mm:ss zzzz", "HH:mm:ss z", "HH:mm:ss", "HH:mm"}, " "},
  {"tr-TR", {"d MMMM y EEEE", "d MMMM y", "d MMM y", "d.MM.y"}, {"HH:mm:ss zzzz", "HH:mm:ss z", "HH:mm:ss", "HH:mm"}, " "},
  {"ar-SA", {"EEEE\330\214 d MMMM y", "d MMMM y", "dd\342\200\217/MM\342\200\217/y", "d\342\200\217/M\342\200\217/y"}, {"h:mm:ss a zzzz", "h:mm:ss a z", "h:mm:ss a", "h:mm a"}, "\330\214 "},
  {"pl-PL", {"EEEE, d MMMM y", "d MMMM y", "d MMM y", "d.MM.y"}, {"HH:mm:ss zzzz", "HH:mm:ss z", "HH:mm:ss", "HH:mm"}, " "},
  {"cs-CZ", {"EEEE d. MMMM y", "d. MMMM y", "d. M. y", "dd.MM.yy"}, {"H:mm:ss, zzzz", "H:mm:ss z", "H:mm:ss", "H:mm"}, " "},
  {"da-DK", {"EEEE 'den' d. MMMM y", "d. MMMM y", "d. MMM y", "dd.MM.y"}, {"HH.mm.ss zzzz", "HH.mm.ss z", "HH.mm.ss", "HH.mm"}, " "},
  {"nb-NO", {"EEEE d. MMMM y", "d. MMMM y", "d. MMM y", "dd.MM.y"}, {"HH:mm:ss zzzz", "HH:mm:ss z", "HH:mm:ss", "HH:mm"}, ", "},
  {"fi-FI", {"EEEE d. MMMM y", "d. MMMM y", "d.M.y", "d.M.y"}, {"H.mm.ss zzzz", "H.mm.ss z", "H.mm.ss", "H.mm"}, " "},
  {"el-GR", {"EEEE d MMMM y", "d MMMM y", "d MMM y", "d/M/yy"}, {"h:mm:ss\342\200\257a zzzz", "h:mm:ss\342\200\257a z", "h:mm:ss\342\200\257a", "h:mm\342\200\257a"}, " - "},
  {"he-IL", {"EEEE, d \327\221MMMM y", "d \327\221MMMM y", "d \327\221MMM y", "d.M.y"}, {"H:mm:ss zzzz", "H:mm:ss z", "H:mm:ss", "H:mm"}, ", "},
  {"hi-IN", {"EEEE, d MMMM y", "d MMMM y", "d MMM y", "d/M/yy"}, {"h:mm:ss a zzzz", "h:mm:ss a z", "h:mm:ss a", "h:mm a"}, ", "},
  {"th-TH", {"EEEE\340\270\227\340\270\265\340\271\210 d MMMM GGGG y", "d MMMM y", "d MMM y", "d/M/yy"}, {"H \340\270\231\340\270\262\340\270\254\340\270\264\340\270\201\340\270\262 mm \340\270\231\340\270\262\340\270\227\340\270\265 ss \340\270\247\340\270\264\340\270\231\340\270\262\340\270\227\340\270\265 zzzz", "H \340\270\231\340\270\262\340\270\254\340\270\264\340\270\201\340\270\262 mm \340\270\231\340\270\262\340\270\227\340\270\265 ss \340\270\247\340\270\264\340\270\231\340\270\262\340\270\227\340\270\265 z", "HH:mm:ss", "HH:mm"}, " "},
  {"vi-VN", {"EEEE, d MMMM, y", "d MMMM, y", "d MMM, y", "dd/MM/y"}, {"HH:mm:ss zzzz", "HH:mm:ss z", "HH:mm:ss", "HH:mm"}, "E"},
  {"id-ID", {"EEEE, dd MMMM y", "d MMMM y", "d MMM y", "dd/MM/yy"}, {"HH.mm.ss zzzz", "HH.mm.ss z", "HH.mm.ss", "HH.mm"}, " "},
  {"uk-UA", {"EEEE, d MMMM y\342\200\257'\321\200'.", "d MMMM y\342\200\257'\321\200'.", "d MMM y\342\200\257'\321\200'.", "dd.MM.yy"}, {"HH:mm:ss zzzz", "HH:mm:ss z", "HH:mm:ss", "HH:mm"}, ", "},
};

static const DatePatRow *date_pat_find(const char *lang, const char *country) {
  char tag[48];
  if (country && country[0]) snprintf(tag, sizeof tag, "%s-%s", lang, country);
  else snprintf(tag, sizeof tag, "%s", lang);
  for (size_t i = 0; i < sizeof(date_pat_rows) / sizeof(date_pat_rows[0]); i++)
    if (strcmp(date_pat_rows[i].tag, tag) == 0) return &date_pat_rows[i];
  size_t ll = strlen(lang);
  for (size_t i = 0; i < sizeof(date_pat_rows) / sizeof(date_pat_rows[0]); i++) {
    const char *t = date_pat_rows[i].tag;
    if (strncmp(t, lang, ll) == 0 && t[ll] == '-') return &date_pat_rows[i];
  }
  return &date_pat_rows[0];
}

static const char *date_pattern_for(int style, const char *lang, const char *country) {
  if (style < 0 || style > 3) style = 2;
  return date_pat_find(lang, country)->d[style];
}

static const char *time_pattern_for(int style, const char *lang, const char *country) {
  if (style < 0 || style > 3) style = 2;
  return date_pat_find(lang, country)->t[style];
}

static int64_t sdf_factory(int32_t kind, int32_t style1, int32_t style2, int64_t locale) {
  if (locale == 0) locale = jc_locale_getDefault();
  char lang[32], country[32];
  char *l = to_utf8(jc_locale_getLanguage(locale));
  char *c = to_utf8(jc_locale_getCountry(locale));
  copy_cstr(lang, sizeof lang, l ? l : "en");
  copy_cstr(country, sizeof country, c ? c : "");
  if (lang[0] == '\0') copy_cstr(lang, sizeof lang, "en");
  char pat[512];
  if (kind == 0) {
    if (style1 < 0 || style1 > 3) style1 = 2;
    copy_cstr(pat, sizeof pat, date_pattern_for(style1, lang, country));
  } else if (kind == 1) {
    if (style1 < 0 || style1 > 3) style1 = 2;
    copy_cstr(pat, sizeof pat, time_pattern_for(style1, lang, country));
  } else {
    int dstyle = style1 < 0 ? 2 : style1;
    int tstyle = style2 < 0 ? 2 : style2;
    if (kind == 3) { dstyle = 3; tstyle = 3; }
    const char *dp = date_pattern_for(dstyle, lang, country);
    const char *tp = time_pattern_for(tstyle, lang, country);
    const char *sep = date_pat_find(lang, country)->sep;
    snprintf(pat, sizeof pat, "%s%s%s", dp, sep, tp);
  }
  return new_sdf_object(str_cstr(pat), locale, 0);
}

int64_t jc_sdf_factory(int32_t kind, int32_t style1, int32_t style2, int64_t locale) {
  return sdf_factory(kind, style1, style2, locale);
}
/* ---------------------------------------------------- date format helpers */

static void append_padded(Buf *b, int64_t v, int width, Segs *segs, int64_t attr) {
  char tmp[32];
  if (v < 0) {
    snprintf(tmp, sizeof tmp, "%lld", (long long)v);
  } else if (width <= 1) {
    snprintf(tmp, sizeof tmp, "%lld", (long long)v);
  } else {
    snprintf(tmp, sizeof tmp, "%0*lld", width, (long long)v);
  }
  int32_t st = b->u16;
  buf_cstr(b, tmp);
  if (segs && attr) segs_add(segs, st, b->u16, attr, attr);
}

static void append_name(Buf *b, int64_t s, Segs *segs, int64_t attr) {
  int32_t st = b->u16;
  buf_str(b, s);
  if (segs && attr && b->u16 > st) segs_add(segs, st, b->u16, attr, attr);
}

static int month_len(int y, int m) {
  static const int days[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
  if (m < 1 || m > 12) return 30;
  if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
  return days[m - 1];
}

static int mod7(int x) { x %= 7; return x < 0 ? x + 7 : x; }

static void calc_week_fields(int year, int month, int day, int yday, int wday,
                             int first_day, int min_days,
                             int *week_year, int *week_of_year, int *week_of_month) {
  int fd = first_day - 1; /* 0=Sunday */
  int jan1_wday = mod7(wday - (yday - 1));
  int offset = mod7(jan1_wday - fd);
  int week;
  int wy = year;
  if (7 - offset >= min_days) {
    week = (yday - 1 + offset) / 7 + 1;
  } else {
    int start = 7 - offset;
    if (yday - 1 < start) {
      wy = year - 1;
      /* Week number at end of previous year. */
      int py = year - 1;
      int pjan1 = mod7(jan1_wday - 1 - 364 - (month_len(0, 2) == 29 ? 0 : 0));
      (void)pjan1;
      int pdays = 365 + (((py % 4 == 0 && py % 100 != 0) || py % 400 == 0) ? 1 : 0);
      int pyday = pdays + (yday - 1) + 1;
      int poff = mod7(jan1_wday - 1 - pdays);
      int pstart = 7 - poff;
      week = pstart >= min_days ? (pyday - 1 + poff) / 7 + 1 : (pyday - 1 - pstart) / 7 + 1;
      if (week < 1) week = 1;
    } else {
      week = (yday - 1 - start) / 7 + 1;
    }
  }
  if (week < 1) week = 1;
  *week_year = wy;
  *week_of_year = week;
  int first_wday = mod7(wday - (day - 1));
  int moff = mod7(first_wday - fd);
  *week_of_month = (day - 1 + moff) / 7 + 1;
}

static void format_tz_offset(Buf *b, int32_t off, int colon, int zulu_ok, Segs *segs, int64_t attr) {
  int32_t st = b->u16;
  if (off == 0 && zulu_ok) {
    buf_cstr(b, "Z");
  } else {
    char z[32];
    int sign = off < 0 ? -1 : 1;
    int32_t a = off < 0 ? -off : off;
    int h = a / 3600, mi = (a % 3600) / 60, se = a % 60;
    if (colon) snprintf(z, sizeof z, "%c%02d:%02d", sign < 0 ? '-' : '+', h, mi);
    else snprintf(z, sizeof z, "%c%02d%02d", sign < 0 ? '-' : '+', h, mi);
    (void)se;
    buf_cstr(b, z);
  }
  if (segs && attr) segs_add(segs, st, b->u16, attr, attr);
}

static void sdf_format_core(DfState *s, int64_t millis, Buf *out, Segs *segs) {
  int64_t zone = s->timezone;
  if (zone == 0 && s->calendar != 0) zone = jc_calendar_getTimeZone(s->calendar);
  if (zone == 0) zone = jc_timezone_getDefault();
  char *zid = to_utf8(jc_timezone_getID(zone));
  int year, month, day, hour, minute, second, msPart, wday, yday, isdst;
  int32_t off = 0, dst = 0;
  jc_tz_civil_from_millis(millis, zid, &year, &month, &day, &hour, &minute,
                          &second, &msPart, &wday, &yday, &isdst, &off, &dst);
  int first_day = jc_cldr_first_day(s->locale);
  int min_days = jc_cldr_min_days(s->locale);
  int week_year, week_of_year, week_of_month;
  calc_week_fields(year, month, day, yday, wday, first_day, min_days,
                   &week_year, &week_of_year, &week_of_month);
  int hour12 = hour % 12; if (hour12 == 0) hour12 = 12;
  int hour1_12 = hour % 12; if (hour1_12 == 0) hour1_12 = 12;
  int day_of_week_iso = wday == 0 ? 7 : wday;
  int dow_in_month = (day - 1) / 7 + 1;
  char *pat = to_utf8(s->pattern);
  size_t n = strlen(pat);
  for (size_t i = 0; i < n; i++) {
    char c = pat[i];
    if (c == '\'') {
      i++;
      if (i < n && pat[i] == '\'') {
        buf_bytes(out, "'", 1);
        continue;
      }
      while (i < n && pat[i] != '\'') {
        buf_bytes(out, pat + i, 1);
        i++;
      }
      continue;
    }
    if (!isalpha((unsigned char)c)) {
      buf_bytes(out, pat + i, 1);
      continue;
    }
    int count = 1;
    while (i + (size_t)count < n && pat[i + count] == c) count++;
    int64_t attr = 0;
    int32_t fld = -1;
    int32_t start = out->u16;
    switch (c) {
      case 'G':
        attr = jc_attr_const(10);
        append_name(out, jc_dfs_era(sdf_symbols(s), year > 0 ? 1 : 0), segs, attr);
        fld = 0;
        break;
      case 'y':
        attr = jc_attr_const(11);
        if (count == 2) append_padded(out, ((year % 100) + 100) % 100, 2, segs, attr);
        else append_padded(out, year, count, segs, attr);
        fld = 1;
        break;
      case 'Y':
        attr = jc_attr_const(11);
        if (count == 2) append_padded(out, ((week_year % 100) + 100) % 100, 2, segs, attr);
        else append_padded(out, week_year, count, segs, attr);
        fld = 1;
        break;
      case 'M':
      case 'L':
        attr = jc_attr_const(12);
        if (count >= 3) {
          append_name(out, jc_dfs_month_name(sdf_symbols(s), month - 1, count >= 4 ? 2 : 1), segs, attr);
        } else {
          append_padded(out, month, count, segs, attr);
        }
        fld = 2;
        break;
      case 'd':
        attr = jc_attr_const(13);
        append_padded(out, day, count, segs, attr);
        fld = 3;
        break;
      case 'D':
        attr = jc_attr_const(20);
        append_padded(out, yday, count, segs, attr);
        fld = 10;
        break;
      case 'E':
        attr = jc_attr_const(19);
        append_name(out, jc_dfs_weekday_name(sdf_symbols(s), wday, count >= 4 ? 2 : 1), segs, attr);
        fld = 9;
        break;
      case 'F':
        attr = jc_attr_const(21);
        append_padded(out, dow_in_month, count, segs, attr);
        fld = 11;
        break;
      case 'w':
        attr = jc_attr_const(22);
        append_padded(out, week_of_year, count, segs, attr);
        fld = 12;
        break;
      case 'W':
        attr = jc_attr_const(23);
        append_padded(out, week_of_month, count, segs, attr);
        fld = 13;
        break;
      case 'a':
        attr = jc_attr_const(24);
        append_name(out, jc_dfs_ampm(sdf_symbols(s), hour < 12 ? 0 : 1), segs, attr);
        fld = 14;
        break;
      case 'H':
        attr = jc_attr_const(15);
        append_padded(out, hour, count, segs, attr);
        fld = 5;
        break;
      case 'k':
        attr = jc_attr_const(14);
        append_padded(out, hour == 0 ? 24 : hour, count, segs, attr);
        fld = 4;
        break;
      case 'K':
        attr = jc_attr_const(26);
        append_padded(out, hour % 12, count, segs, attr);
        fld = 16;
        break;
      case 'h':
        attr = jc_attr_const(25);
        append_padded(out, hour1_12, count, segs, attr);
        fld = 15;
        break;
      case 'm':
        attr = jc_attr_const(16);
        append_padded(out, minute, count, segs, attr);
        fld = 6;
        break;
      case 's':
        attr = jc_attr_const(17);
        append_padded(out, second, count, segs, attr);
        fld = 7;
        break;
      case 'S': {
        attr = jc_attr_const(18);
        int64_t v = msPart;
        if (count == 1) v = msPart / 100;
        else if (count == 2) v = msPart / 10;
        else if (count > 3) {
          for (int k = 3; k < count; k++) v *= 10;
        }
        append_padded(out, v, count, segs, attr);
        fld = 8;
        break;
      }
      case 'u':
        attr = jc_attr_const(19);
        append_padded(out, day_of_week_iso, count, segs, attr);
        fld = 9;
        break;
      case 'Z': {
        attr = jc_attr_const(27);
        int32_t st = out->u16;
        int sign = off < 0 ? -1 : 1;
        int32_t a = off < 0 ? -off : off;
        char z[32];
        if (count <= 3)
          snprintf(z, sizeof z, "%c%02d%02d", sign < 0 ? '-' : '+', a / 3600, (a % 3600) / 60);
        else
          snprintf(z, sizeof z, "GMT%c%02d:%02d", sign < 0 ? '-' : '+', a / 3600, (a % 3600) / 60);
        buf_cstr(out, z);
        segs_add(segs, st, out->u16, attr, attr);
        fld = 17;
        break;
      }
      case 'z': {
        attr = jc_attr_const(27);
        int32_t st = out->u16;
        char z[128];
        if (count >= 4) {
          int64_t zoneobj = s->timezone;
          if (zoneobj == 0 && s->calendar != 0) zoneobj = jc_calendar_getTimeZone(s->calendar);
          if (zoneobj == 0) zoneobj = jc_timezone_getDefault();
          char *lang = to_utf8(jc_locale_getLanguage(s->locale));
          if ((strcmp(zid, "UTC") == 0 || strcmp(zid, "GMT") == 0) && lang != NULL) {
            if (locale_starts(lang, "fr")) buf_cstr(out, "temps universel coordonn\xC3\xA9");
            else if (locale_starts(lang, "de")) buf_cstr(out, "Koordinierte Weltzeit");
            else {
              int64_t dn = jc_timezone_getDisplayName(zoneobj, isdst ? 1 : 0, 1, s->locale);
              buf_str(out, dn);
            }
          } else {
            int64_t dn = jc_timezone_getDisplayName(zoneobj, isdst ? 1 : 0, 1, s->locale);
            buf_str(out, dn);
          }
        } else {
          jc_tz_abbr_for_id(zid, millis, z, sizeof z);
          buf_cstr(out, z);
        }
        segs_add(segs, st, out->u16, attr, attr);
        fld = 17;
        break;
      }
      case 'X':
      case 'x': {
        attr = jc_attr_const(27);
        int32_t st = out->u16;
        int zulu = c == 'X';
        if (off == 0 && zulu) {
          buf_cstr(out, "Z");
        } else {
          int sign = off < 0 ? -1 : 1;
          int32_t a = off < 0 ? -off : off;
          char z[32];
          int h = a / 3600, mi = (a % 3600) / 60, se = a % 60;
          if (count == 1) snprintf(z, sizeof z, "%c%02d", sign < 0 ? '-' : '+', h);
          else if (count == 2) snprintf(z, sizeof z, "%c%02d%02d", sign < 0 ? '-' : '+', h, mi);
          else if (count == 3) snprintf(z, sizeof z, "%c%02d:%02d", sign < 0 ? '-' : '+', h, mi);
          else if (count == 4) snprintf(z, sizeof z, "%c%02d%02d%02d", sign < 0 ? '-' : '+', h, mi, se);
          else snprintf(z, sizeof z, "%c%02d:%02d:%02d", sign < 0 ? '-' : '+', h, mi, se);
          buf_cstr(out, z);
        }
        segs_add(segs, st, out->u16, attr, attr);
        fld = 17;
        break;
      }
      default:
        for (int k = 0; k < count; k++) buf_bytes(out, &c, 1);
        break;
    }
    (void)fld;
    (void)start;
    i += (size_t)count - 1;
  }
}

static void sdf_apply_fp(int64_t fpObj, Segs *segs) {
  if (fpObj == 0) return;
  jc_fp *fp = fp_of(fpObj);
  static const int kind_to_fld[] = {
    0, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9,
    10, 11, 12, 13, 14, 15, 16, 17
  };
  for (int32_t i = 0; i < segs->n && !fp->set; i++) {
    int64_t attr = segs->v[i].attr;
    int k = attr ? attr_of(attr)->kind : -1;
    int fld = (k >= 0 && k < (int)(sizeof kind_to_fld / sizeof kind_to_fld[0])) ? kind_to_fld[k] : -1;
    fp_mark(fp, attr, fld, segs->v[i].start, segs->v[i].end);
  }
}

int64_t jc_sdf_format_date(int64_t o, int64_t date) {
  if (date == 0) jc_throw_null();
  DfState *s = df_of(o);
  int64_t millis = *(int64_t *)((char *)(intptr_t)date + 8);
  Buf b; buf_init(&b);
  sdf_format_core(s, millis, &b, NULL);
  return buf_string(&b);
}

static int64_t sdf_format_millis_sb(int64_t o, int64_t millis, int64_t sb, int64_t fp) {
  DfState *s = df_of(o);
  Buf b; buf_init(&b);
  Segs segs; memset(&segs, 0, sizeof segs);
  sdf_format_core(s, millis, &b, fp != 0 ? &segs : NULL);
  if (fp != 0) sdf_apply_fp(fp, &segs);
  return buf_to_sb(&b, sb);
}

int64_t jc_sdf_format_date_sb(int64_t o, int64_t date, int64_t sb, int64_t fp) {
  if (date == 0) jc_throw_null();
  int64_t millis = *(int64_t *)((char *)(intptr_t)date + 8);
  return sdf_format_millis_sb(o, millis, sb, fp);
}
int64_t jc_sdf_format_obj_sb(int64_t o, int64_t obj, int64_t sb, int64_t fp) {
  if (obj == 0) jc_throw_null();
  jc_class *k = jc_class_of(obj);
  if (k && k->name && strcmp(k->name, "java/util/Date") == 0) {
    int64_t millis = *(int64_t *)((char *)(intptr_t)obj + 8);
    return sdf_format_millis_sb(o, millis, sb, fp);
  }
  if (k && k->name && (strcmp(k->name, "java/lang/Long") == 0 ||
                       strcmp(k->name, "java/lang/Integer") == 0)) {
    return sdf_format_millis_sb(o, jc_number_long(obj), sb, fp);
  }
  throw_iae("Cannot format given Object as a Date");
  return sb;
}
int64_t jc_sdf_format_obj(int64_t o, int64_t obj) {
  Buf b; buf_init(&b);
  if (obj == 0) jc_throw_null();
  jc_class *k = jc_class_of(obj);
  if (k && k->name && strcmp(k->name, "java/util/Date") == 0) {
    DfState *s = df_of(o);
    sdf_format_core(s, *(int64_t *)((char *)(intptr_t)obj + 8), &b, NULL);
    return buf_string(&b);
  }
  if (k && k->name && (strcmp(k->name, "java/lang/Long") == 0 ||
                       strcmp(k->name, "java/lang/Integer") == 0)) {
    DfState *s = df_of(o);
    sdf_format_core(s, jc_number_long(obj), &b, NULL);
    return buf_string(&b);
  }
  throw_iae("Cannot format given Object as a Date");
  return 0;
}

int64_t jc_sdf_formatToCharacterIterator(int64_t o, int64_t obj) {
  Buf b; buf_init(&b);
  Segs segs; memset(&segs, 0, sizeof segs);
  if (obj == 0) jc_throw_null();
  jc_class *k = jc_class_of(obj);
  int64_t millis;
  if (k && k->name && strcmp(k->name, "java/util/Date") == 0)
    millis = *(int64_t *)((char *)(intptr_t)obj + 8);
  else millis = jc_number_long(obj);
  sdf_format_core(df_of(o), millis, &b, &segs);
  return attr_iter_from_segments(buf_string(&b), &segs);
}
/* ------------------------------------------------ SimpleDateFormat parse */

static int u16_fold(uint16_t c) {
  if (c >= 'a' && c <= 'z') return c - 'a' + 'A';
  return c;
}

static int u16_match_lit(const uint16_t *in, int len, int *pos,
                         const uint16_t *pat, int plen, int ci) {
  if (*pos + plen > len) return 0;
  for (int i = 0; i < plen; i++) {
    uint16_t a = in[*pos + i], b = pat[i];
    if (ci) { a = (uint16_t)u16_fold(a); b = (uint16_t)u16_fold(b); }
    if (a != b) return 0;
  }
  *pos += plen;
  return 1;
}

static int u16_match_str(const uint16_t *in, int len, int *pos, int64_t s, int ci) {
  if (s == 0) return 0;
  jc_string *p = as_str(s);
  return u16_match_lit(in, len, pos, p->chars, p->length, ci);
}

static int u16_match_cstr(const uint16_t *in, int len, int *pos, const char *cstr, int ci) {
  int plen = (int)strlen(cstr);
  if (*pos + plen > len) return 0;
  for (int i = 0; i < plen; i++) {
    uint16_t a = in[*pos + i], b = (unsigned char)cstr[i];
    if (ci) { a = (uint16_t)u16_fold(a); b = (uint16_t)u16_fold(b); }
    if (a != b) return 0;
  }
  *pos += plen;
  return 1;
}

static int read_u16_digits(const uint16_t *in, int len, int *pos, int min_d, int max_d, int *out) {
  int v = 0, got = 0;
  while (*pos < len && got < max_d) {
    uint16_t c = in[*pos];
    if (c < '0' || c > '9') break;
    v = v * 10 + (c - '0');
    (*pos)++;
    got++;
  }
  if (got < min_d) return 0;
  *out = v;
  return 1;
}

static int match_month_name(DfState *s, const uint16_t *in, int len, int *pos, int *out_month) {
  for (int style = 2; style >= 1; style--) {
    for (int m = 0; m < 12; m++) {
      int p = *pos;
      if (u16_match_str(in, len, &p, jc_dfs_month_name(sdf_symbols(s), m, style), 1)) {
        *pos = p;
        *out_month = m + 1;
        return 1;
      }
    }
  }
  return 0;
}

static int match_weekday_name(DfState *s, const uint16_t *in, int len, int *pos) {
  for (int style = 2; style >= 1; style--) {
    for (int d = 0; d < 7; d++) {
      int p = *pos;
      if (u16_match_str(in, len, &p, jc_dfs_weekday_name(sdf_symbols(s), d, style), 1)) {
        *pos = p;
        return 1;
      }
    }
  }
  return 0;
}

static int match_ampm(DfState *s, const uint16_t *in, int len, int *pos, int *pm) {
  for (int i = 0; i < 2; i++) {
    int p = *pos;
    if (u16_match_str(in, len, &p, jc_dfs_ampm(sdf_symbols(s), i), 1)) {
      *pos = p;
      *pm = i;
      return 1;
    }
  }
  int p = *pos;
  if (u16_match_cstr(in, len, &p, "AM", 1)) { *pos = p; *pm = 0; return 1; }
  p = *pos;
  if (u16_match_cstr(in, len, &p, "PM", 1)) { *pos = p; *pm = 1; return 1; }
  return 0;
}

static int tz_abbr_offset(const char *abbr, int32_t *out) {
  struct ZoneAbbr { const char *n; int off; } table[] = {
    {"UTC", 0}, {"GMT", 0}, {"Z", 0}, {"EST", -5 * 3600}, {"EDT", -4 * 3600},
    {"CST", -6 * 3600}, {"CDT", -5 * 3600}, {"MST", -7 * 3600},
    {"MDT", -6 * 3600}, {"PST", -8 * 3600}, {"PDT", -7 * 3600},
    {"CET", 3600}, {"CEST", 2 * 3600}, {"BST", 3600}, {"EET", 2 * 3600},
    {"EEST", 3 * 3600}, {"IST", 5 * 3600 + 1800}, {"JST", 9 * 3600},
    {"AEST", 10 * 3600}, {"AEDT", 11 * 3600}, {NULL, 0}
  };
  for (int i = 0; table[i].n != NULL; i++) {
    if (strcasecmp(abbr, table[i].n) == 0) { *out = table[i].off; return 1; }
  }
  return 0;
}

static int parse_tz_offset_value(const uint16_t *in, int len, int *pos, int32_t *out) {
  int sign = 1;
  int p = *pos;
  if (p < len && (in[p] == '+' || in[p] == '-')) {
    sign = in[p] == '-' ? -1 : 1;
    p++;
  } else {
    return 0;
  }
  int h = 0, m = 0, s = 0;
  int d1, d2;
  if (p + 2 > len || in[p] < '0' || in[p] > '9' || in[p + 1] < '0' || in[p + 1] > '9') return 0;
  d1 = in[p] - '0'; d2 = in[p + 1] - '0';
  h = d1 * 10 + d2;
  p += 2;
  if (p < len && in[p] == ':') p++;
  if (p + 2 <= len && in[p] >= '0' && in[p] <= '9' && in[p + 1] >= '0' && in[p + 1] <= '9') {
    m = (in[p] - '0') * 10 + (in[p + 1] - '0');
    p += 2;
  }
  if (p < len && in[p] == ':') p++;
  if (p + 2 <= len && in[p] >= '0' && in[p] <= '9' && in[p + 1] >= '0' && in[p + 1] <= '9') {
    s = (in[p] - '0') * 10 + (in[p + 1] - '0');
    p += 2;
  }
  *out = sign * (h * 3600 + m * 60 + s);
  *pos = p;
  return 1;
}

static int parse_tz_iso_value(const uint16_t *in, int len, int *pos, int count,
                              int32_t *out, int *fail_pos) {
  int p = *pos;
  if (p >= len) { *fail_pos = p; return 0; }
  int sign;
  if (in[p] == '+') sign = 1;
  else if (in[p] == '-') sign = -1;
  else { *fail_pos = p; return 0; }
  p++;
  int h = 0, hd = 0;
  while (p < len && hd < 2 && in[p] >= '0' && in[p] <= '9') {
    h = h * 10 + (in[p] - '0');
    p++; hd++;
  }
  if (hd != 2) { *fail_pos = p; return 0; }
  if (h > 23) { *fail_pos = p; return 0; }
  int m = 0, sec = 0;
  if (count == 1) {
    *pos = p; *out = sign * h * 3600;
    return 1;
  }
  if (count == 3 || count == 5) {
    if (p >= len || in[p] != ':') { *fail_pos = p; return 0; }
    p++;
  }
  if (p + 2 > len || in[p] < '0' || in[p] > '9' ||
      in[p + 1] < '0' || in[p + 1] > '9') {
    *fail_pos = p; return 0;
  }
  m = (in[p] - '0') * 10 + (in[p + 1] - '0');
  p += 2;
  if (m > 59) { *fail_pos = p; return 0; }
  if (count >= 4) {
    if (count == 5) {
      if (p >= len || in[p] != ':') { *fail_pos = p; return 0; }
      p++;
    }
    if (p + 2 > len || in[p] < '0' || in[p] > '9' ||
        in[p + 1] < '0' || in[p + 1] > '9') {
      *fail_pos = p; return 0;
    }
    sec = (in[p] - '0') * 10 + (in[p + 1] - '0');
    p += 2;
    if (sec > 59) { *fail_pos = p; return 0; }
  }
  *pos = p;
  *out = sign * (h * 3600 + m * 60 + sec);
  return 1;
}

static int64_t sdf_parse_impl(DfState *s, int64_t text, int32_t start,
                              int32_t *out_index, int32_t *out_error) {
  if (text == 0) jc_throw_null();
  jc_string *in_s = as_str(text);
  const uint16_t *in = in_s->chars;
  int len = in_s->length;
  if (start < 0) start = 0;
  if (start > len) { *out_index = start; *out_error = start; return 0; }
  int pos = start;
  jc_string *pat = as_str(s->pattern);
  const uint16_t *p = pat->chars;
  int plen = pat->length;
  int year = 1970, month = 1, day = 1, hour = 0, minute = 0, second = 0, ms = 0;
  int has_month = 0, has_day = 0, has_doy = 0, doy = 0;
  int has_ampm = 0, pm = 0, has_comp_year = 0, comp_year = 0;
  int has_offset = 0;
  int32_t tz_offset = 0;
  int failed = 0;
  int fail_pos = pos;
  for (int i = 0; i < plen && !failed; i++) {
    uint16_t c = p[i];
    if (c == '\'') {
      i++;
      if (i < plen && p[i] == '\'') {
        if (pos < len && in[pos] == '\'') pos++;
        else { failed = 1; fail_pos = pos; }
        continue;
      }
      while (i < plen && p[i] != '\'') {
        if (pos < len && in[pos] == p[i]) pos++;
        else { failed = 1; fail_pos = pos; break; }
        i++;
      }
      continue;
    }
    if (!isalpha((unsigned char)c)) {
      if (pos < len && in[pos] == c) pos++;
      else { failed = 1; fail_pos = pos; }
      continue;
    }
    int count = 1;
    while (i + count < plen && p[i + count] == c) count++;
    int v = 0;
    switch ((char)c) {
      case 'G': {
        int q = pos;
        int matched = 0;
        for (int e = 1; e >= 0 && !matched; e--) {
          int qq = pos;
          if (u16_match_str(in, len, &qq, jc_dfs_era(sdf_symbols(s), e), 1)) { pos = qq; matched = 1; }
        }
        if (!matched) {
          int qq = pos;
          if (u16_match_cstr(in, len, &qq, "AD", 1) || u16_match_cstr(in, len, &qq, "BC", 1)) {
            pos = qq; matched = 1;
          }
        }
        if (!matched) { failed = 1; fail_pos = q; }
        break;
      }
      case 'y':
      case 'Y': {
        int maxd = count == 1 ? 4 : count;
        if (!read_u16_digits(in, len, &pos, 1, maxd, &v)) { failed = 1; fail_pos = pos; break; }
        if (count == 2) { has_comp_year = 1; comp_year = v; }
        else year = v;
        break;
      }
      case 'M':
      case 'L': {
        if (count >= 3) {
          if (!match_month_name(s, in, len, &pos, &month)) { failed = 1; fail_pos = pos; }
          else has_month = 1;
        } else {
          int maxd = count == 1 ? 2 : count;
          if (!read_u16_digits(in, len, &pos, 1, maxd, &v)) { failed = 1; fail_pos = pos; break; }
          month = v; has_month = 1;
        }
        break;
      }
      case 'd': {
        int maxd = count == 1 ? 2 : count;
        if (!read_u16_digits(in, len, &pos, 1, maxd, &v)) { failed = 1; fail_pos = pos; break; }
        day = v; has_day = 1;
        break;
      }
      case 'D': {
        int maxd = count == 1 ? 3 : count;
        if (!read_u16_digits(in, len, &pos, 1, maxd, &v)) { failed = 1; fail_pos = pos; break; }
        doy = v; has_doy = 1;
        break;
      }
      case 'E': {
        if (count >= 4) {
          if (!match_weekday_name(s, in, len, &pos)) { failed = 1; fail_pos = pos; }
        } else {
          if (!match_weekday_name(s, in, len, &pos)) { failed = 1; fail_pos = pos; }
        }
        break;
      }
      case 'F':
      case 'w':
      case 'W':
      case 'u': {
        int maxd = count == 1 ? 3 : count;
        if (!read_u16_digits(in, len, &pos, 1, maxd, &v)) { failed = 1; fail_pos = pos; }
        break;
      }
      case 'a': {
        if (!match_ampm(s, in, len, &pos, &pm)) { failed = 1; fail_pos = pos; }
        else has_ampm = 1;
        break;
      }
      case 'H':
      case 'k':
      case 'K':
      case 'h': {
        int maxd = count == 1 ? 2 : count;
        if (!read_u16_digits(in, len, &pos, 1, maxd, &v)) { failed = 1; fail_pos = pos; break; }
        if (c == 'k') hour = v == 24 ? 0 : v;
        else if (c == 'K') hour = v % 12;
        else if (c == 'h') hour = v % 12;
        else hour = v;
        break;
      }
      case 'm': {
        int maxd = count == 1 ? 2 : count;
        if (!read_u16_digits(in, len, &pos, 1, maxd, &v)) { failed = 1; fail_pos = pos; break; }
        minute = v;
        break;
      }
      case 's': {
        int maxd = count == 1 ? 2 : count;
        if (!read_u16_digits(in, len, &pos, 1, maxd, &v)) { failed = 1; fail_pos = pos; break; }
        second = v;
        break;
      }
      case 'S': {
        int maxd = count;
        int got = 0;
        long sv = 0;
        while (pos < len && got < maxd && in[pos] >= '0' && in[pos] <= '9') {
          sv = sv * 10 + (in[pos] - '0');
          pos++;
          got++;
        }
        if (got == 0) { failed = 1; fail_pos = pos; break; }
        int msv = (int)sv;
        if (got < 3) {
          for (int k = got; k < 3; k++) msv *= 10;
        } else if (got > 3) {
          for (int k = 3; k < got; k++) msv /= 10;
        }
        ms = msv;
        break;
      }
      case 'z': {
        int q = pos;
        if (u16_match_cstr(in, len, &q, "GMT", 1) || u16_match_cstr(in, len, &q, "UTC", 1)) {
          int q2 = q;
          int32_t off2 = 0;
          if (parse_tz_offset_value(in, len, &q, &off2)) {
            has_offset = 1; tz_offset = off2; pos = q;
          } else {
            pos = q; has_offset = 1; tz_offset = 0;
          }
          (void)q2;
        } else {
          char abbr[32];
          int n = 0;
          while (pos < len && n < 31) {
            uint16_t ch = in[pos];
            if (ch < 128 && isalpha((unsigned char)ch)) { abbr[n++] = (char)ch; pos++; }
            else break;
          }
          abbr[n] = '\0';
          if (n == 0) {
            int32_t off2 = 0;
            if (parse_tz_offset_value(in, len, &pos, &off2)) {
              has_offset = 1; tz_offset = off2;
            } else { failed = 1; fail_pos = q; }
          } else {
            int32_t off2 = 0;
            if (tz_abbr_offset(abbr, &off2)) { has_offset = 1; tz_offset = off2; }
            /* Unknown names are consumed and ignored, using the formatter zone. */
          }
        }
        break;
      }
      case 'Z': {
        int q = pos;
        if (u16_match_cstr(in, len, &q, "GMT", 1)) {
          if (q >= len || (in[q] != '+' && in[q] != '-')) {
            pos = q; has_offset = 1; tz_offset = 0;
          } else {
            int32_t off2 = 0; int fp = q;
            if (parse_tz_iso_value(in, len, &q, 3, &off2, &fp)) {
              pos = q; has_offset = 1; tz_offset = off2;
            } else { failed = 1; fail_pos = fp; }
          }
        } else if (pos < len && (in[pos] == '+' || in[pos] == '-')) {
          int32_t off2 = 0; int fp = pos;
          if (parse_tz_iso_value(in, len, &pos, 2, &off2, &fp)) {
            has_offset = 1; tz_offset = off2;
          } else { failed = 1; fail_pos = fp; }
        } else {
          failed = 1; fail_pos = pos;
        }
        break;
      }
      case 'X':
      case 'x': {
        if (pos < len && in[pos] == 'Z' && c == 'X') {
          pos++;
          has_offset = 1; tz_offset = 0;
        } else {
          int cnt = count;
          if (cnt < 1) cnt = 1;
          if (cnt > 5) cnt = 5;
          int32_t off2 = 0; int fp = pos;
          if (parse_tz_iso_value(in, len, &pos, cnt, &off2, &fp)) {
            has_offset = 1; tz_offset = off2;
          } else { failed = 1; fail_pos = fp; }
        }
        break;
      }
      default: {
        for (int k = 0; k < count; k++) {
          if (pos < len && in[pos] == c) pos++;
          else { failed = 1; fail_pos = pos; break; }
        }
        break;
      }
    }
    i += count - 1;
  }
  if (failed) {
    *out_index = start;
    *out_error = fail_pos;
    return 0;
  }
  if (has_doy && !has_month && !has_day) {
    int remaining = doy;
    int m = 1;
    while (m <= 12 && remaining > month_len(year, m)) {
      remaining -= month_len(year, m);
      m++;
    }
    if (m > 12) m = 12;
    if (remaining < 1) remaining = 1;
    month = m;
    day = remaining;
  }
  if (has_comp_year) {
    int64_t startms = s->two_digit_start;
    if (startms == 0) startms = jc_system_currentTimeMillis() - (int64_t)80 * 365 * 24 * 3600 * 1000LL;
    int sy, smo, sd, sh, smi, ss, sms, swd, syd, sisdst;
    int32_t soff = 0, sdst = 0;
    jc_tz_civil_from_millis(startms, "UTC", &sy, &smo, &sd, &sh, &smi, &ss, &sms,
                            &swd, &syd, &sisdst, &soff, &sdst);
    int century = (sy / 100) * 100;
    int y = century + comp_year;
    while (y < sy) y += 100;
    while (y >= sy + 100) y -= 100;
    year = y;
  }
  if (has_ampm) {
    if (pm && hour < 12) hour += 12;
    else if (!pm && hour == 12) hour = 0;
  }
  if (!s->lenient) {
    if (month < 1 || month > 12 || day < 1 || day > month_len(year, month) ||
        hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 59 ||
        ms < 0 || ms > 999) {
      *out_index = start;
      *out_error = pos;
      return 0;
    }
  } else {
    while (month > 12) { month -= 12; year++; }
    while (month < 1) { month += 12; year--; }
    while (day < 1) {
      month--;
      if (month < 1) { month = 12; year--; }
      day += month_len(year, month);
    }
    while (day > month_len(year, month)) {
      day -= month_len(year, month);
      month++;
      if (month > 12) { month = 1; year++; }
    }
    hour = ((hour % 24) + 24) % 24;
    minute = ((minute % 60) + 60) % 60;
    second = ((second % 60) + 60) % 60;
  }
  int64_t millis;
  if (has_offset) {
    millis = jc_tz_millis_from_civil(year, month, day, hour, minute, second, ms, "UTC") -
             (int64_t)tz_offset * 1000;
  } else {
    int64_t zone = s->timezone;
    if (zone == 0 && s->calendar != 0) zone = jc_calendar_getTimeZone(s->calendar);
    if (zone == 0) zone = jc_timezone_getDefault();
    char *zid = to_utf8(jc_timezone_getID(zone));
    millis = jc_tz_millis_from_civil(year, month, day, hour, minute, second, ms, zid);
  }
  jc_class *dk = jc_class_for_name("java/util/Date");
  int64_t dobj = (int64_t)(intptr_t)jc_alloc(dk);
  *(int64_t *)((char *)(intptr_t)dobj + 8) = millis;
  *out_index = pos;
  *out_error = -1;
  return dobj;
}

int64_t jc_sdf_parse_pp(int64_t o, int64_t text, int64_t ppObj) {
  DfState *s = df_of(o);
  int32_t start = ppObj != 0 ? pp_of(ppObj)->index : 0;
  int32_t end = start, err = -1;
  int64_t r = sdf_parse_impl(s, text, start, &end, &err);
  if (ppObj != 0) {
    jc_pp *pp = pp_of(ppObj);
    pp->index = end;
    if (r != 0) pp->error_index = -1;
    else pp->error_index = err;
  }
  return r;
}
int64_t jc_sdf_parse(int64_t o, int64_t text) {
  if (text == 0) jc_throw_null();
  DfState *s = df_of(o);
  int32_t end = 0, err = 0;
  int64_t r = sdf_parse_impl(s, text, 0, &end, &err);
  if (r == 0) {
    char msg[512];
    char *u = to_utf8(text);
    snprintf(msg, sizeof msg, "Unparseable date: \"%s\"", u ? u : "");
    throw_parse_exception(text, err, msg);
  }
  return r;
}
int64_t jc_sdf_parse_obj_pp(int64_t o, int64_t text, int64_t ppObj) {
  return jc_sdf_parse_pp(o, text, ppObj);
}
int64_t jc_sdf_parse_obj_str(int64_t o, int64_t text) { return jc_sdf_parse(o, text); }

int64_t jc_sdf_clone(int64_t o) {
  DfState *s = df_of(o);
  jc_class *k = jc_class_for_name("java/text/SimpleDateFormat");
  int64_t r = (int64_t)(intptr_t)jc_alloc(k);
  DfState *n = (DfState *)GC_MALLOC(sizeof(DfState));
  *n = *s;
  *(DfState **)((char *)(intptr_t)r + 8) = n;
  return r;
}
int32_t jc_sdf_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  DfState *x = df_of(a), *y = df_of(b);
  return jc_str_equals(x->pattern, y->pattern) && x->lenient == y->lenient &&
         x->timezone == y->timezone;
}
int32_t jc_sdf_hashCode(int64_t o) {
  DfState *s = df_of(o);
  return jc_str_hashCode(s->pattern) ^ (s->lenient ? 1231 : 1237);
}

/* --------------------------------------------------------- MessageFormat */

typedef struct {
  int64_t pattern;
  int64_t locale;
  int64_t *fmt_by_arg;
  int32_t n_by_arg, cap_by_arg;
  int64_t *fmt_order;
  int32_t n_order, cap_order;
} MfState;

typedef struct {
  int64_t arr;      /* Java Object[] or 0 */
  int64_t single;   /* single argument when arr == 0 */
  int32_t count;    /* element count when arr != 0, else 1 */
} ArgsView;

static MfState *mf_of(int64_t o) {
  if (o == 0) jc_throw_null();
  MfState *s = *(MfState **)((char *)(intptr_t)o + 8);
  if (s == NULL) jc_throw_null();
  return s;
}

static void mf_state_init(MfState *s, int64_t pattern, int64_t locale) {
  memset(s, 0, sizeof *s);
  s->pattern = pattern;
  s->locale = locale ? locale : jc_locale_getDefault();
}

static void mf_clear_formats(MfState *s) {
  s->n_by_arg = 0;
  s->n_order = 0;
}

static void mf_set_arg_format(MfState *s, int32_t idx, int64_t fmt) {
  if (idx < 0) return;
  if (idx >= s->cap_by_arg) {
    int32_t ncap = s->cap_by_arg ? s->cap_by_arg * 2 : 8;
    while (ncap <= idx) ncap *= 2;
    int64_t *na = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)ncap);
    if (s->fmt_by_arg && s->n_by_arg > 0)
      memcpy(na, s->fmt_by_arg, sizeof(int64_t) * (size_t)s->cap_by_arg);
    s->fmt_by_arg = na;
    s->cap_by_arg = ncap;
  }
  for (int32_t i = s->n_by_arg; i <= idx && i < s->cap_by_arg; i++) s->fmt_by_arg[i] = 0;
  s->fmt_by_arg[idx] = fmt;
  if (idx + 1 > s->n_by_arg) s->n_by_arg = idx + 1;
}

static void mf_set_order_format(MfState *s, int32_t idx, int64_t fmt) {
  if (idx < 0) return;
  if (idx >= s->cap_order) {
    int32_t ncap = s->cap_order ? s->cap_order * 2 : 8;
    while (ncap <= idx) ncap *= 2;
    int64_t *na = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)ncap);
    if (s->fmt_order && s->n_order > 0)
      memcpy(na, s->fmt_order, sizeof(int64_t) * (size_t)s->cap_order);
    s->fmt_order = na;
    s->cap_order = ncap;
  }
  for (int32_t i = s->n_order; i <= idx && i < s->cap_order; i++) s->fmt_order[i] = 0;
  s->fmt_order[idx] = fmt;
  if (idx + 1 > s->n_order) s->n_order = idx + 1;
}

static int64_t mf_arg_at(ArgsView *v, int32_t idx) {
  if (v->arr != 0) {
    if (idx < 0 || idx >= v->count) return 0;
    return ((int64_t *)((jc_array *)(intptr_t)v->arr)->data)[idx];
  }
  return idx == 0 ? v->single : 0;
}

static int32_t mf_arg_count_from(int64_t obj, ArgsView *v) {
  v->arr = 0;
  v->single = obj;
  v->count = 1;
  if (obj != 0) {
    jc_class *k = jc_class_of(obj);
    if (k && k->kind == JC_KIND_ARRAY) {
      jc_array *a = (jc_array *)(intptr_t)obj;
      v->arr = obj;
      v->count = a->length;
    }
  }
  return v->count;
}

void jc_mf_init(int64_t o, int64_t pattern) {
  if (pattern == 0) jc_throw_null();
  MfState *s = (MfState *)GC_MALLOC(sizeof(MfState));
  mf_state_init(s, pattern, jc_locale_getDefault());
  *(MfState **)((char *)(intptr_t)o + 8) = s;
}
void jc_mf_init_locale(int64_t o, int64_t pattern, int64_t locale) {
  if (pattern == 0) jc_throw_null();
  MfState *s = (MfState *)GC_MALLOC(sizeof(MfState));
  mf_state_init(s, pattern, locale ? locale : jc_locale_getDefault());
  *(MfState **)((char *)(intptr_t)o + 8) = s;
}
void jc_mf_setLocale(int64_t o, int64_t locale) {
  if (locale == 0) jc_throw_null();
  mf_of(o)->locale = locale;
}
int64_t jc_mf_getLocale(int64_t o) { return mf_of(o)->locale; }
void jc_mf_applyPattern(int64_t o, int64_t pattern) {
  if (pattern == 0) jc_throw_null();
  MfState *s = mf_of(o);
  s->pattern = pattern;
  mf_clear_formats(s);
}
typedef struct {
  int32_t argidx;
  int32_t has_comma;
  char type[64];
  char style[512];
} MfElem;

static int mf_find_match(const uint16_t *pat, int plen, int open);
static int mf_scan_elements(MfState *s, MfElem *elems, int cap);
static int64_t mf_make_elem_format(MfState *s, MfElem *e);

static void mf_spec_for_format(int64_t fmt, Buf *b) {
  if (fmt == 0) return;
  if (family_is(fmt, "java/text/ChoiceFormat")) {
    buf_cstr(b, "choice,");
    buf_str(b, jc_cf_toPattern(fmt));
    return;
  }
  if (family_is(fmt, "java/text/NumberFormat")) {
    buf_cstr(b, "number");
    if (family_is(fmt, "java/text/DecimalFormat")) {
      buf_cstr(b, ",");
      buf_str(b, jc_df_toPattern(fmt));
    }
    return;
  }
  if (family_is(fmt, "java/text/DateFormat")) {
    buf_cstr(b, "date,");
    buf_str(b, jc_sdf_toPattern(fmt));
    return;
  }
}

static void mf_copy_literal_fixed(const uint16_t *p, int from, int to, Buf *out) {
  int quoted = 0;
  for (int i = from; i < to; i++) {
    uint16_t c = p[i];
    if (c == '{') {
      if (!quoted) { buf_cstr(out, "'"); quoted = 1; }
      buf_bytes(out, "{" , 1);
    } else if (c == '\'') {
      buf_cstr(out, "''");
    } else {
      if (quoted) { buf_cstr(out, "'"); quoted = 0; }
      char tmp[4];
      int n = utf8_cp(c, tmp);
      buf_bytes(out, tmp, (size_t)n);
    }
  }
  if (quoted) buf_cstr(out, "'");
}

static int64_t lower_ascii(const char *s) {
  size_t n = strlen(s);
  char *b = (char *)GC_MALLOC(n + 1);
  for (size_t i = 0; i < n; i++) b[i] = (char)tolower((unsigned char)s[i]);
  b[n] = '\0';
  return str_new(b, (int32_t)n);
}

static int ascii_ieq(const char *a, const char *b) {
  while (*a && *b) {
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    a++; b++;
  }
  return *a == '\0' && *b == '\0';
}

static int64_t mf_toPattern_rebuilt(MfState *s) {
  jc_string *pat = as_str(s->pattern);
  const uint16_t *p = pat->chars;
  int plen = pat->length;
  Buf out; buf_init(&out);
  MfElem elems[128];
  int elem_count = mf_scan_elements(s, elems, 128);
  if (elem_count > 128) elem_count = 128;
  int elem = 0;
  int last_lit = 0;
  for (int i = 0; i < plen;) {
    uint16_t c = p[i];
    if (c == '\'') {
      if (i + 1 < plen && p[i + 1] == '\'') { i += 2; continue; }
      i++;
      continue;
    }
    if (c != '{') { i++; continue; }
    int close = mf_find_match(p, plen, i);
    if (close < 0) { i++; continue; }
    mf_copy_literal_fixed(p, last_lit, i, &out);
    int slen = close - i - 1;
    char *spec = (char *)GC_MALLOC((size_t)slen * 3 + 1);
    size_t sn = 0;
    for (int k = i + 1; k < close; k++) {
      char tmp[4];
      int n = utf8_cp(p[k], tmp);
      memcpy(spec + sn, tmp, (size_t)n);
      sn += (size_t)n;
    }
    spec[sn] = '\0';
    int argidx = atoi(spec);
    int64_t custom = 0;
    if (elem < s->n_order && s->fmt_order && s->fmt_order[elem] != 0) custom = s->fmt_order[elem];
    else if (argidx >= 0 && argidx < s->n_by_arg && s->fmt_by_arg && s->fmt_by_arg[argidx] != 0)
      custom = s->fmt_by_arg[argidx];
    MfElem *el = elem < elem_count ? &elems[elem] : NULL;
    elem++;

    int handled = 0;
    if (custom != 0) {
      int64_t fmt = custom;
      buf_cstr(&out, "{");
      buf_i64(&out, argidx);
      buf_cstr(&out, ",");
      if (family_is(fmt, "java/text/NumberFormat") ||
          family_is(fmt, "java/text/DateFormat")) {
        mf_spec_for_format(fmt, &out);
      } else {
        buf_cstr(&out, "number");
      }
      buf_cstr(&out, "}");
      handled = 1;
    } else if (el != NULL) {
      if (!el->has_comma || el->type[0] == '\0') {
        buf_cstr(&out, "{");
        buf_i64(&out, argidx);
        buf_cstr(&out, "}");
        handled = 1;
      } else if (ascii_ieq(el->type, "number")) {
        const char *style = el->style;
        if (style[0] == '\0' || ascii_ieq(style, "integer") ||
            ascii_ieq(style, "currency") || ascii_ieq(style, "percent")) {
          buf_cstr(&out, "{");
          buf_i64(&out, argidx);
          buf_cstr(&out, ",number");
          if (style[0] != '\0') { buf_cstr(&out, ","); buf_str(&out, lower_ascii(style)); }
          buf_cstr(&out, "}");
          handled = 1;
        }
      } else if (ascii_ieq(el->type, "date") || ascii_ieq(el->type, "time")) {
        const char *style = el->style;
        int is_date = ascii_ieq(el->type, "date");
        if (style[0] == '\0' || ascii_ieq(style, "medium")) {
          buf_cstr(&out, "{");
          buf_i64(&out, argidx);
          buf_cstr(&out, is_date ? ",date}" : ",time}");
          handled = 1;
        } else if (ascii_ieq(style, "short") || ascii_ieq(style, "long") ||
                   ascii_ieq(style, "full")) {
          buf_cstr(&out, "{");
          buf_i64(&out, argidx);
          buf_cstr(&out, is_date ? ",date," : ",time,");
          buf_str(&out, lower_ascii(style));
          buf_cstr(&out, "}");
          handled = 1;
        }
      }
      if (!handled) {
        int64_t fmt = mf_make_elem_format(s, el);
        if (fmt != 0) {
          buf_cstr(&out, "{");
          buf_i64(&out, argidx);
          if (family_is(fmt, "java/text/ChoiceFormat")) {
            buf_cstr(&out, ",choice,");
            buf_str(&out, jc_cf_toPattern(fmt));
          } else if (family_is(fmt, "java/text/NumberFormat")) {
            buf_cstr(&out, ",number,");
            buf_str(&out, jc_df_toPattern(fmt));
          } else if (family_is(fmt, "java/text/DateFormat")) {
            buf_cstr(&out, ",date,");
            buf_str(&out, jc_sdf_toPattern(fmt));
          } else {
            buf_cstr(&out, ",number");
          }
          buf_cstr(&out, "}");
          handled = 1;
        }
      }
    }
    if (!handled) {
      for (int k = i; k <= close; k++) {
        char tmp[4];
        int n = utf8_cp(p[k], tmp);
        buf_bytes(&out, tmp, (size_t)n);
      }
    }
    last_lit = close + 1;
    i = close + 1;
  }
  mf_copy_literal_fixed(p, last_lit, plen, &out);
  return buf_string(&out);
}

int64_t jc_mf_toPattern(int64_t o) { return mf_toPattern_rebuilt(mf_of(o)); }

void jc_mf_setFormatsByArgumentIndex(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  MfState *s = mf_of(o);
  jc_array *a = (jc_array *)(intptr_t)arr;
  s->n_by_arg = 0;
  for (int32_t i = 0; i < a->length; i++) {
    mf_set_arg_format(s, i, ((int64_t *)a->data)[i]);
  }
}
static void trim_ascii(char *s);
static int64_t mf_number_format_for(int64_t locale, const char *style, int32_t kind);
static int date_style_code(const char *style, int *out_style, int *is_pattern);

static int mf_scan_elements(MfState *s, MfElem *elems, int cap) {
  jc_string *pat = as_str(s->pattern);
  const uint16_t *p = pat->chars;
  int plen = pat->length;
  int n = 0;
  int q = 0;
  for (int i = 0; i < plen;) {
    uint16_t c = p[i];
    if (c == '\'') {
      if (i + 1 < plen && p[i + 1] == '\'') { i += 2; continue; }
      q = !q; i++; continue;
    }
    if (q || c != '{') { i++; continue; }
    int close = mf_find_match(p, plen, i);
    if (close < 0) break;
    int slen = close - i - 1;
    char *spec = (char *)GC_MALLOC((size_t)slen * 3 + 1);
    size_t sn = 0;
    for (int k = i + 1; k < close; k++) {
      char tmp[4];
      int nb = utf8_cp(p[k], tmp);
      memcpy(spec + sn, tmp, (size_t)nb);
      sn += (size_t)nb;
    }
    spec[sn] = '\0';
    if (n < cap) {
      MfElem *e = &elems[n];
      memset(e, 0, sizeof *e);
      e->argidx = atoi(spec);
      char *comma1 = strchr(spec, ',');
      if (comma1) {
        e->has_comma = 1;
        char *comma2 = strchr(comma1 + 1, ',');
        if (comma2) {
          size_t tn = (size_t)(comma2 - comma1 - 1);
          if (tn >= sizeof e->type) tn = sizeof e->type - 1;
          memcpy(e->type, comma1 + 1, tn);
          e->type[tn] = '\0';
          copy_cstr(e->style, sizeof e->style, comma2 + 1);
        } else {
          copy_cstr(e->type, sizeof e->type, comma1 + 1);
        }
        trim_ascii(e->type);
        trim_ascii(e->style);
      }
    }
    n++;
    i = close + 1;
  }
  return n;
}

static int64_t mf_make_elem_format(MfState *s, MfElem *e) {
  if (!e->has_comma || e->type[0] == '\0') return 0;
  if (strcmp(e->type, "number") == 0) {
    int nkind = 0;
    const char *style = NULL;
    if (strcmp(e->style, "integer") == 0) nkind = 1;
    else if (strcmp(e->style, "currency") == 0) nkind = 2;
    else if (strcmp(e->style, "percent") == 0) nkind = 3;
    else if (e->style[0]) style = e->style;
    return mf_number_format_for(s->locale, style, nkind);
  }
  if (strcmp(e->type, "date") == 0 || strcmp(e->type, "time") == 0) {
    int kind = strcmp(e->type, "date") == 0 ? 0 : 1;
    int style_code = 2, is_pat = 0;
    date_style_code(e->style, &style_code, &is_pat);
    if (is_pat) return new_sdf_object(str_cstr(e->style), s->locale, 0);
    return sdf_factory(kind, style_code, 0, s->locale);
  }
  if (strcmp(e->type, "choice") == 0) {
    jc_class *k = jc_class_for_name("java/text/ChoiceFormat");
    int64_t co = (int64_t)(intptr_t)jc_alloc(k);
    jc_cf_init_pattern(co, str_cstr(e->style));
    return co;
  }
  return 0;
}

int64_t jc_mf_getFormats(int64_t o) {
  MfState *s = mf_of(o);
  MfElem elems[128];
  int n = mf_scan_elements(s, elems, 128);
  if (n > 128) n = 128;
  int total = n > s->n_order ? n : s->n_order;
  jc_class *ak = jc_class_for_name("[Ljava/text/Format;");
  int64_t arr = (int64_t)(intptr_t)jc_newarray(ak, total, 8);
  jc_array *a = (jc_array *)(intptr_t)arr;
  for (int i = 0; i < total; i++) {
    int64_t fmt = 0;
    if (i < s->n_order && s->fmt_order && s->fmt_order[i] != 0) fmt = s->fmt_order[i];
    else if (i < n) {
      int arg = elems[i].argidx;
      if (arg >= 0 && arg < s->n_by_arg && s->fmt_by_arg && s->fmt_by_arg[arg] != 0)
        fmt = s->fmt_by_arg[arg];
      else fmt = mf_make_elem_format(s, &elems[i]);
    }
    ((int64_t *)a->data)[i] = fmt;
  }
  return arr;
}
int64_t jc_mf_getFormatsByArgumentIndex(int64_t o) {
  MfState *s = mf_of(o);
  MfElem elems[128];
  int n = mf_scan_elements(s, elems, 128);
  int max_arg = s->n_by_arg - 1;
  for (int i = 0; i < n && i < 128; i++)
    if (elems[i].argidx > max_arg) max_arg = elems[i].argidx;
  int len = max_arg + 1;
  if (len < 0) len = 0;
  jc_class *ak = jc_class_for_name("[Ljava/text/Format;");
  int64_t arr = (int64_t)(intptr_t)jc_newarray(ak, len, 8);
  jc_array *a = (jc_array *)(intptr_t)arr;
  for (int idx = 0; idx < len; idx++) ((int64_t *)a->data)[idx] = 0;
  for (int i = 0; i < n && i < 128; i++) {
    int arg = elems[i].argidx;
    if (arg < 0 || arg >= len) continue;
    int64_t fmt = 0;
    if (i < s->n_order && s->fmt_order && s->fmt_order[i] != 0) fmt = s->fmt_order[i];
    else if (arg < s->n_by_arg && s->fmt_by_arg && s->fmt_by_arg[arg] != 0) fmt = s->fmt_by_arg[arg];
    else fmt = mf_make_elem_format(s, &elems[i]);
    ((int64_t *)a->data)[arg] = fmt;
  }
  for (int idx = 0; idx < s->n_by_arg && idx < len; idx++) {
    if (s->fmt_by_arg && s->fmt_by_arg[idx] != 0) ((int64_t *)a->data)[idx] = s->fmt_by_arg[idx];
  }
  return arr;
}

void jc_mf_setFormats(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  MfState *s = mf_of(o);
  jc_array *a = (jc_array *)(intptr_t)arr;
  s->n_order = 0;
  for (int32_t i = 0; i < a->length; i++) mf_set_order_format(s, i, ((int64_t *)a->data)[i]);
}

void jc_mf_setFormatByArgumentIndex(int64_t o, int32_t idx, int64_t fmt) {
  mf_set_arg_format(mf_of(o), idx, fmt);
}
void jc_mf_setFormat(int64_t o, int32_t idx, int64_t fmt) {
  mf_set_order_format(mf_of(o), idx, fmt);
}

/* Scan a MessageFormat argument spec, handling nested braces in choice
   subformats and quote escaping. */
static int mf_find_match(const uint16_t *pat, int plen, int open) {
  int depth = 1;
  int q = 0;
  for (int i = open + 1; i < plen; i++) {
    uint16_t c = pat[i];
    if (c == '\'') {
      if (i + 1 < plen && pat[i + 1] == '\'') { i++; continue; }
      q = !q;
      continue;
    }
    if (q) continue;
    if (c == '{') depth++;
    else if (c == '}') {
      depth--;
      if (depth == 0) return i;
    }
  }
  return -1;
}

static int64_t mf_subformat(int64_t fmt, int64_t arg, Buf *out, Segs *segs) {
  if (fmt == 0) return 0;
  if (family_is(fmt, "java/text/NumberFormat")) {
    nf_format_obj_to_buf(fmt, arg, out, segs);
    return 1;
  }
  if (family_is(fmt, "java/text/DateFormat")) {
    if (arg == 0) jc_throw_null();
    int64_t millis;
    jc_class *k = jc_class_of(arg);
    if (k && k->name && strcmp(k->name, "java/util/Date") == 0)
      millis = *(int64_t *)((char *)(intptr_t)arg + 8);
    else millis = jc_number_long(arg);
    sdf_format_core(df_of(fmt), millis, out, segs);
    return 1;
  }
  if (family_is(fmt, "java/text/MessageFormat")) {
    /* Nested MessageFormat with a single argument. */
    ArgsView v;
    v.arr = 0; v.single = arg; v.count = 1;
    extern void mf_format_impl(MfState *s, ArgsView *v, Buf *out, Segs *segs, int64_t fpObj);
    mf_format_impl(mf_of(fmt), &v, out, segs, 0);
    return 1;
  }
  return 0;
}

static int64_t mf_number_format_for(int64_t locale, const char *style, int32_t kind) {
  if (style != NULL && style[0]) {
    return new_decimal_format_with(str_cstr(style), locale, 0, NF_DECIMAL);
  }
  if (kind == 1) return nf_factory(1, locale);
  if (kind == 2) return nf_factory(2, locale);
  if (kind == 3) return nf_factory(3, locale);
  return nf_factory(0, locale);
}

static int date_style_code(const char *style, int *out_style, int *is_pattern) {
  *is_pattern = 0;
  if (style == NULL || style[0] == '\0') { *out_style = 2; return 1; }
  if (strcmp(style, "short") == 0) { *out_style = 3; return 1; }
  if (strcmp(style, "medium") == 0) { *out_style = 2; return 1; }
  if (strcmp(style, "long") == 0) { *out_style = 1; return 1; }
  if (strcmp(style, "full") == 0) { *out_style = 0; return 1; }
  *is_pattern = 1;
  return 1;
}

static void trim_ascii(char *s) {
  size_t n = strlen(s);
  size_t a = 0;
  while (a < n && isspace((unsigned char)s[a])) a++;
  while (n > a && isspace((unsigned char)s[n - 1])) n--;
  if (a > 0) memmove(s, s + a, n - a);
  s[n - a] = '\0';
}

static int mf_choice_select(const char *style, double v, char *out, size_t cap) {
  double *limits = NULL;
  int64_t *choices = NULL;
  int32_t n = 0;
  choice_split_pattern(style, &limits, &choices, &n);
  if (n <= 0) { out[0] = '\0'; return 0; }
  int idx = 0;
  for (int i = 0; i < n; i++) {
    if (v >= limits[i]) idx = i;
    else break;
  }
  char *u = to_utf8(choices[idx]);
  copy_cstr(out, cap, u ? u : "");
  return 1;
}

void mf_format_impl(MfState *s, ArgsView *args, Buf *out, Segs *segs, int64_t fpObj) {
  (void)fpObj;
  jc_string *pat = as_str(s->pattern);
  const uint16_t *p = pat->chars;
  int plen = pat->length;
  int order_idx = 0;
  int q = 0;
  int i = 0;
  while (i < plen) {
    uint16_t c = p[i];
    if (c == '\'') {
      if (i + 1 < plen && p[i + 1] == '\'') {
        buf_bytes(out, "'", 1);
        i += 2;
        continue;
      }
      q = !q;
      i++;
      continue;
    }
    if (q) {
      char tmp[4];
      int n = utf8_cp(c, tmp);
      buf_bytes(out, tmp, (size_t)n);
      i++;
      continue;
    }
    if (c != '{') {
      char tmp[4];
      int n = utf8_cp(c, tmp);
      buf_bytes(out, tmp, (size_t)n);
      i++;
      continue;
    }
    int close = mf_find_match(p, plen, i);
    if (close < 0) {
      buf_bytes(out, "{", 1);
      i++;
      continue;
    }
    /* Parse spec text into UTF-8. */
    int slen = close - i - 1;
    char *spec = (char *)GC_MALLOC((size_t)slen * 3 + 1);
    size_t sn = 0;
    for (int k = i + 1; k < close; k++) {
      char tmp[4];
      int n = utf8_cp(p[k], tmp);
      memcpy(spec + sn, tmp, (size_t)n);
      sn += (size_t)n;
    }
    spec[sn] = '\0';
    char *comma1 = strchr(spec, ',');
    char *comma2 = NULL;
    if (comma1) comma2 = strchr(comma1 + 1, ',');
    int argidx = atoi(spec);
    char typebuf[64], stylebuf[512];
    typebuf[0] = stylebuf[0] = '\0';
    if (comma1) {
      if (comma2) {
        size_t tn = (size_t)(comma2 - comma1 - 1);
        if (tn >= sizeof typebuf) tn = sizeof typebuf - 1;
        memcpy(typebuf, comma1 + 1, tn);
        typebuf[tn] = '\0';
        copy_cstr(stylebuf, sizeof stylebuf, comma2 + 1);
      } else {
        copy_cstr(typebuf, sizeof typebuf, comma1 + 1);
      }
      trim_ascii(typebuf);
      trim_ascii(stylebuf);
    }
    int64_t custom = 0;
    if (argidx >= 0 && argidx < s->n_by_arg && s->fmt_by_arg)
      custom = s->fmt_by_arg[argidx];
    if (custom == 0 && order_idx < s->n_order && s->fmt_order)
      custom = s->fmt_order[order_idx];
    order_idx++;

    int64_t arg = mf_arg_at(args, argidx);
    int32_t arg_start = out->u16;
    if (custom != 0) {
      if (!mf_subformat(custom, arg, out, segs)) {
        int64_t str = jc_obj_toString(arg);
        buf_str(out, str);
      }
    } else if (typebuf[0] == '\0') {
      buf_str(out, jc_obj_toString(arg));
    } else if (strcmp(typebuf, "number") == 0) {
      int nkind = 0;
      const char *style = NULL;
      if (strcmp(stylebuf, "integer") == 0) nkind = 1;
      else if (strcmp(stylebuf, "currency") == 0) nkind = 2;
      else if (strcmp(stylebuf, "percent") == 0) nkind = 3;
      else if (stylebuf[0]) style = stylebuf;
      int64_t fmt = mf_number_format_for(s->locale, style, nkind);
      nf_format_obj_to_buf(fmt, arg, out, segs);
    } else if (strcmp(typebuf, "date") == 0 || strcmp(typebuf, "time") == 0) {
      int kind = strcmp(typebuf, "date") == 0 ? 0 : 1;
      int style_code = 2, is_pat = 0;
      date_style_code(stylebuf, &style_code, &is_pat);
      int64_t fmt;
      if (is_pat) fmt = new_sdf_object(str_cstr(stylebuf), s->locale, 0);
      else fmt = sdf_factory(kind, style_code, 0, s->locale);
      int64_t millis;
      if (arg == 0) jc_throw_null();
      jc_class *k = jc_class_of(arg);
      if (k && k->name && strcmp(k->name, "java/util/Date") == 0)
        millis = *(int64_t *)((char *)(intptr_t)arg + 8);
      else millis = jc_number_long(arg);
      sdf_format_core(df_of(fmt), millis, out, segs);
    } else if (strcmp(typebuf, "choice") == 0) {
      if (arg == 0) jc_throw_null();
      double v = decode_double_bits(jc_number_double(arg));
      char chosen[512];
      if (mf_choice_select(stylebuf, v, chosen, sizeof chosen)) {
        char *chosen_u = chosen;
        /* Recursively format the chosen clause as a MessageFormat pattern. */
        int64_t patstr = str_cstr(chosen_u);
        jc_class *mk = jc_class_for_name("java/text/MessageFormat");
        int64_t tmp = (int64_t)(intptr_t)jc_alloc(mk);
        MfState *ts = (MfState *)GC_MALLOC(sizeof(MfState));
        mf_state_init(ts, patstr, s->locale);
        *(MfState **)((char *)(intptr_t)tmp + 8) = ts;
        /* Share custom formats by argument index with the parent. */
        for (int32_t k = 0; k < s->n_by_arg; k++) mf_set_arg_format(ts, k, s->fmt_by_arg[k]);
        mf_format_impl(ts, args, out, segs, 0);
      } else {
        throw_iae("Invalid choice format");
      }
    } else {
      throw_iae("Unsupported MessageFormat type");
    }
    if (segs != NULL) {
      int64_t attr = jc_attr_const(45);
      int64_t val = jc_box(jc_class_for_name("java/lang/Integer"), argidx);
      segs_add(segs, arg_start, out->u16, attr, val);
    }
    i = close + 1;
  }
}

static int64_t mf_format_view(int64_t o, ArgsView *args, int64_t sb, int64_t fpObj) {
  MfState *s = mf_of(o);
  Buf b; buf_init(&b);
  Segs segs; memset(&segs, 0, sizeof segs);
  mf_format_impl(s, args, &b, fpObj != 0 ? &segs : NULL, fpObj);
  if (fpObj != 0) {
    jc_fp *fp = fp_of(fpObj);
    for (int32_t i = 0; i < segs.n && !fp->set; i++) {
      fp_mark(fp, segs.v[i].attr, -1, segs.v[i].start, segs.v[i].end);
    }
  }
  return buf_to_sb(&b, sb);
}

int64_t jc_mf_format_array_sb(int64_t o, int64_t arr, int64_t sb, int64_t fp) {
  if (arr == 0) jc_throw_null();
  ArgsView v;
  mf_arg_count_from(arr, &v);
  return mf_format_view(o, &v, sb, fp);
}
int64_t jc_mf_format_obj_sb(int64_t o, int64_t obj, int64_t sb, int64_t fp) {
  if (obj == 0) jc_throw_null();
  jc_class *k = jc_class_of(obj);
  if (k == NULL || k->kind != JC_KIND_ARRAY) jc_throw_classcast();
  ArgsView v;
  mf_arg_count_from(obj, &v);
  return mf_format_view(o, &v, sb, fp);
}
int64_t jc_mf_format_obj_str(int64_t o, int64_t obj) {
  if (obj == 0) jc_throw_null();
  jc_class *k = jc_class_of(obj);
  if (k == NULL || k->kind != JC_KIND_ARRAY) jc_throw_classcast();
  ArgsView v;
  mf_arg_count_from(obj, &v);
  MfState *s = mf_of(o);
  Buf b; buf_init(&b);
  mf_format_impl(s, &v, &b, NULL, 0);
  return buf_string(&b);
}
int64_t jc_mf_format_static(int64_t pattern, int64_t arr) {
  if (pattern == 0) jc_throw_null();
  jc_class *mk = jc_class_for_name("java/text/MessageFormat");
  int64_t mo = (int64_t)(intptr_t)jc_alloc(mk);
  jc_mf_init(mo, pattern);
  return jc_mf_format_obj_str(mo, arr);
}
int64_t jc_mf_formatToCharacterIterator(int64_t o, int64_t obj) {
  MfState *s = mf_of(o);
  if (obj == 0) jc_throw_null();
  jc_class *k = jc_class_of(obj);
  if (k == NULL || k->kind != JC_KIND_ARRAY) jc_throw_classcast();
  ArgsView v;
  mf_arg_count_from(obj, &v);
  Buf b; buf_init(&b);
  Segs segs; memset(&segs, 0, sizeof segs);
  mf_format_impl(s, &v, &b, &segs, 0);
  return attr_iter_from_segments(buf_string(&b), &segs);
}
/* ------------------------------------------------ MessageFormat parsing */

typedef struct {
  int64_t *vals;
  int32_t n, cap;
} ParsedArgs;

static void parsed_init(ParsedArgs *r) { r->vals = NULL; r->n = 0; r->cap = 0; }
static void parsed_set(ParsedArgs *r, int32_t idx, int64_t v) {
  if (idx < 0) return;
  if (idx >= r->cap) {
    int32_t ncap = r->cap ? r->cap * 2 : 4;
    while (ncap <= idx) ncap *= 2;
    int64_t *nv = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)ncap);
    for (int32_t i = 0; i < ncap; i++) nv[i] = 0;
    if (r->vals) memcpy(nv, r->vals, sizeof(int64_t) * (size_t)r->cap);
    r->vals = nv;
    r->cap = ncap;
  }
  r->vals[idx] = v;
  if (idx + 1 > r->n) r->n = idx + 1;
}
static int64_t parsed_to_array(ParsedArgs *r) {
  jc_class *ak = jc_class_for_name("[Ljava/lang/Object;");
  int64_t arr = (int64_t)(intptr_t)jc_newarray(ak, r->n, 8);
  jc_array *a = (jc_array *)(intptr_t)arr;
  for (int32_t i = 0; i < r->n; i++) ((int64_t *)a->data)[i] = r->vals ? r->vals[i] : 0;
  return arr;
}

static int64_t mf_literal_substring(jc_string *in, int32_t from, int32_t to) {
  int32_t n = to - from;
  if (n < 0) n = 0;
  int64_t sb = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/lang/StringBuilder"));
  jc_sb_init(sb);
  for (int32_t i = from; i < to; i++) jc_sb_append_char(sb, (int32_t)in->chars[i]);
  return jc_sb_to_string(sb);
}

static int match_input_literal(jc_string *in, int32_t *pos, int64_t patch, int ci) {
  if (*pos >= in->length) return 0;
  uint16_t a = in->chars[*pos];
  uint16_t b = patch;
  if (ci) { a = (uint16_t)u16_fold(a); b = (uint16_t)u16_fold(b); }
  if (a != b) return 0;
  (*pos)++;
  return 1;
}

static int mf_parse_pattern_impl(MfState *s, int64_t text, int32_t start,
                                 ParsedArgs *out, int32_t *out_pos, int32_t *out_err) {
  if (text == 0) jc_throw_null();
  jc_string *in = as_str(text);
  jc_string *pat = as_str(s->pattern);
  const uint16_t *p = pat->chars;
  int plen = pat->length;
  int pos = start;
  int q = 0;
  int elem_order = 0;
  for (int pi = 0; pi < plen;) {
    uint16_t c = p[pi];
    if (c == '\'') {
      if (pi + 1 < plen && p[pi + 1] == '\'') {
        if (!match_input_literal(in, &pos, '\'', 0)) { *out_pos = start; *out_err = pos; return 0; }
        pi += 2;
        continue;
      }
      q = !q;
      pi++;
      continue;
    }
    if (q) {
      if (!match_input_literal(in, &pos, c, 0)) { *out_pos = start; *out_err = pos; return 0; }
      pi++;
      continue;
    }
    if (c != '{') {
      if (!match_input_literal(in, &pos, c, 0)) { *out_pos = start; *out_err = pos; return 0; }
      pi++;
      continue;
    }
    int close = mf_find_match(p, plen, pi);
    if (close < 0) { *out_pos = start; *out_err = pos; return 0; }
    int slen = close - pi - 1;
    char *spec = (char *)GC_MALLOC((size_t)slen * 3 + 1);
    size_t sn = 0;
    for (int k = pi + 1; k < close; k++) {
      char tmp[4];
      int n = utf8_cp(p[k], tmp);
      memcpy(spec + sn, tmp, (size_t)n);
      sn += (size_t)n;
    }
    spec[sn] = '\0';
    char *comma1 = strchr(spec, ',');
    char *comma2 = comma1 ? strchr(comma1 + 1, ',') : NULL;
    int argidx = atoi(spec);
    char typebuf[64], stylebuf[512];
    typebuf[0] = stylebuf[0] = '\0';
    if (comma1) {
      if (comma2) {
        size_t tn = (size_t)(comma2 - comma1 - 1);
        if (tn >= sizeof typebuf) tn = sizeof typebuf - 1;
        memcpy(typebuf, comma1 + 1, tn);
        typebuf[tn] = '\0';
        copy_cstr(stylebuf, sizeof stylebuf, comma2 + 1);
      } else {
        copy_cstr(typebuf, sizeof typebuf, comma1 + 1);
      }
      trim_ascii(typebuf);
      trim_ascii(stylebuf);
    }
    int64_t custom = 0;
    if (argidx >= 0 && argidx < s->n_by_arg && s->fmt_by_arg)
      custom = s->fmt_by_arg[argidx];
    if (custom == 0 && elem_order < s->n_order && s->fmt_order)
      custom = s->fmt_order[elem_order];
    elem_order++;

    int64_t value = 0;
    if (custom != 0) {
      if (family_is(custom, "java/text/NumberFormat")) {
        int32_t end = pos, err = -1;
        int32_t sub_start = pos;
        value = nf_parse_dispatch(custom, text, pos, &end, &err);
        if (value == 0 || err >= 0) { *out_pos = start; *out_err = sub_start; return 0; }
        pos = end;
      } else if (family_is(custom, "java/text/DateFormat")) {
        int32_t end = pos, err = -1;
        int32_t sub_start = pos;
        value = sdf_parse_impl(df_of(custom), text, pos, &end, &err);
        if (value == 0) { *out_pos = start; *out_err = sub_start; return 0; }
        pos = end;
      } else {
        *out_pos = start; *out_err = pos; return 0;
      }
    } else if (typebuf[0] == '\0') {
      /* Default format: capture up to the next literal pattern run. */
      int next = close + 1;
      if (next >= plen) {
        value = mf_literal_substring(in, pos, in->length);
        pos = in->length;
      } else {
        /* Find literal delimiter following the argument. */
        char delim[512];
        size_t dn = 0;
        int k = next;
        while (k < plen) {
          uint16_t pc = p[k];
          if (pc == '\'') {
            if (k + 1 < plen && p[k + 1] == '\'') {
              if (dn + 1 < sizeof delim) delim[dn++] = '\'';
              k += 2;
              continue;
            }
            k++;
            break;
          }
          if (pc == '{') break;
          char tmp[4];
          int nb = utf8_cp(pc, tmp);
          for (int z = 0; z < nb; z++) if (dn + 1 < sizeof delim) delim[dn++] = tmp[z];
          k++;
        }
        delim[dn] = '\0';
        if (dn == 0) {
          /* Adjacent argument: consume one character as a best effort. */
          int end = pos + 1;
          if (end > in->length) end = in->length;
          value = mf_literal_substring(in, pos, end);
          pos = end;
        } else {
          size_t found = (size_t)pos;
          int ok = 0;
          for (; found + dn <= (size_t)in->length; found++) {
            int same = 1;
            for (size_t x = 0; x < dn; x++) {
              if (in->chars[found + x] != (unsigned char)delim[x]) { same = 0; break; }
            }
            if (same) { ok = 1; break; }
          }
          if (!ok) { *out_pos = start; *out_err = pos; return 0; }
          value = mf_literal_substring(in, pos, (int32_t)found);
          pos = (int32_t)found;
        }
      }
    } else if (strcmp(typebuf, "number") == 0) {
      int nkind = 0;
      const char *style = NULL;
      if (strcmp(stylebuf, "integer") == 0) nkind = 1;
      else if (strcmp(stylebuf, "currency") == 0) nkind = 2;
      else if (strcmp(stylebuf, "percent") == 0) nkind = 3;
      else if (stylebuf[0]) style = stylebuf;
      int64_t fmt = mf_number_format_for(s->locale, style, nkind);
      int32_t end = pos, err = -1;
      int32_t sub_start = pos;
      value = nf_parse_dispatch(fmt, text, pos, &end, &err);
      if (value == 0 || err >= 0) { *out_pos = start; *out_err = sub_start; return 0; }
      pos = end;
    } else if (strcmp(typebuf, "date") == 0 || strcmp(typebuf, "time") == 0) {
      int kind = strcmp(typebuf, "date") == 0 ? 0 : 1;
      int style_code = 2, is_pat = 0;
      date_style_code(stylebuf, &style_code, &is_pat);
      int64_t fmt = is_pat ? new_sdf_object(str_cstr(stylebuf), s->locale, 0)
                           : sdf_factory(kind, style_code, 0, s->locale);
      int32_t end = pos, err = -1;
      int32_t sub_start = pos;
      value = sdf_parse_impl(df_of(fmt), text, pos, &end, &err);
      if (value == 0) { *out_pos = start; *out_err = sub_start; return 0; }
      pos = end;
    } else if (strcmp(typebuf, "choice") == 0) {
      /* Try each clause as a MessageFormat pattern; fall back to literal match. */
      double *limits = NULL; int64_t *choices = NULL; int32_t n = 0;
      choice_split_pattern(stylebuf, &limits, &choices, &n);
      int matched = 0;
      for (int ci = 0; ci < n && !matched; ci++) {
        char *clause = to_utf8(choices[ci]);
        if (clause[0] == '\0') {
          value = jc_box(jc_class_for_name("java/lang/Double"),
                         encode_double_bits(limits[ci]));
          matched = 1;
          break;
        }
        if ((size_t)pos < (size_t)in->length) {
          /* Literal prefix match. */
          size_t clen = strlen(clause);
          int lit_ok = 1;
          /* For clauses with placeholders, recursively parse them. */
          if (strchr(clause, '{') != NULL) {
            jc_class *mk = jc_class_for_name("java/text/MessageFormat");
            int64_t tmp = (int64_t)(intptr_t)jc_alloc(mk);
            MfState *ts = (MfState *)GC_MALLOC(sizeof(MfState));
            mf_state_init(ts, str_cstr(clause), s->locale);
            *(MfState **)((char *)(intptr_t)tmp + 8) = ts;
            ParsedArgs sub; parsed_init(&sub);
            int32_t end = pos, err = -1;
            if (mf_parse_pattern_impl(ts, text, pos, &sub, &end, &err)) {
              pos = end;
              value = jc_box(jc_class_for_name("java/lang/Double"),
                             encode_double_bits(limits[ci]));
              if (sub.n > 0) value = sub.vals[0];
              matched = 1;
            }
          } else {
            int p2 = pos;
            if ((size_t)(p2 + (int)clen) <= (size_t)in->length) {
              for (size_t k = 0; k < clen; k++) {
                if (in->chars[p2 + (int)k] != (unsigned char)clause[k]) { lit_ok = 0; break; }
              }
              if (lit_ok) {
                pos = p2 + (int)clen;
                value = jc_box(jc_class_for_name("java/lang/Double"),
                               encode_double_bits(limits[ci]));
                matched = 1;
              }
            }
          }
        }
      }
      if (!matched) { *out_pos = start; *out_err = pos; return 0; }
    } else {
      *out_pos = start; *out_err = pos; return 0;
    }
    parsed_set(out, argidx, value);
    pi = close + 1;
  }
  *out_pos = pos;
  *out_err = -1;
  return 1;
}

int64_t jc_mf_parse_array_pp(int64_t o, int64_t text, int64_t ppObj) {
  MfState *s = mf_of(o);
  int32_t start = ppObj != 0 ? pp_of(ppObj)->index : 0;
  ParsedArgs r; parsed_init(&r);
  int32_t end = start, err = -1;
  int ok = mf_parse_pattern_impl(s, text, start, &r, &end, &err);
  if (ppObj != 0) {
    jc_pp *p = pp_of(ppObj);
    p->index = ok ? end : start;
    p->error_index = ok ? -1 : err;
  }
  if (!ok) return 0;
  return parsed_to_array(&r);
}
int64_t jc_mf_parse_array_str(int64_t o, int64_t text) {
  if (text == 0) jc_throw_null();
  ParsedArgs r; parsed_init(&r);
  int32_t end = 0, err = -1;
  if (!mf_parse_pattern_impl(mf_of(o), text, 0, &r, &end, &err)) {
    throw_parse_exception(text, 0, "MessageFormat parse error!");
  }
  return parsed_to_array(&r);
}
int64_t jc_mf_parse_obj_pp(int64_t o, int64_t text, int64_t ppObj) {
  int64_t arr = jc_mf_parse_array_pp(o, text, ppObj);
  if (arr == 0) return 0;
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (a->length == 0) return 0;
  if (a->length == 1) return ((int64_t *)a->data)[0];
  return arr;
}
int64_t jc_mf_parse_obj_str(int64_t o, int64_t text) {
  int64_t arr = jc_mf_parse_array_str(o, text);
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (a->length == 0) return 0;
  if (a->length == 1) return ((int64_t *)a->data)[0];
  return arr;
}

int64_t jc_mf_clone(int64_t o) {
  MfState *s = mf_of(o);
  jc_class *k = jc_class_for_name("java/text/MessageFormat");
  int64_t r = (int64_t)(intptr_t)jc_alloc(k);
  MfState *n = (MfState *)GC_MALLOC(sizeof(MfState));
  *n = *s;
  if (s->n_by_arg > 0) {
    n->fmt_by_arg = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)s->n_by_arg);
    memcpy(n->fmt_by_arg, s->fmt_by_arg, sizeof(int64_t) * (size_t)s->n_by_arg);
  }
  if (s->n_order > 0) {
    n->fmt_order = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)s->n_order);
    memcpy(n->fmt_order, s->fmt_order, sizeof(int64_t) * (size_t)s->n_order);
  }
  *(MfState **)((char *)(intptr_t)r + 8) = n;
  return r;
}
int32_t jc_mf_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  MfState *x = mf_of(a), *y = mf_of(b);
  return jc_str_equals(x->pattern, y->pattern) && x->locale == y->locale;
}
int32_t jc_mf_hashCode(int64_t o) {
  MfState *s = mf_of(o);
  return jc_str_hashCode(s->pattern) ^ (int32_t)((uint64_t)s->locale >> 4);
}

/* ------------------------------------------------ public Choice parse API */

int64_t jc_cf_parse_pp(int64_t o, int64_t text, int64_t ppObj) {
  return choice_parse_pp(o, text, ppObj);
}
int64_t jc_cf_parse_str(int64_t o, int64_t text) {
  if (text == 0) jc_throw_null();
  int32_t end = 0, err = 0;
  int64_t r = choice_parse_impl(nf_of(o), text, 0, &end, &err);
  if (r == 0 || err >= 0) {
    char msg[512];
    char *u = to_utf8(text);
    snprintf(msg, sizeof msg, "Unparseable number: \"%s\"", u ? u : "");
    throw_parse_exception(text, err, msg);
  }
  return r;
}
int64_t jc_cf_parse_obj_pp(int64_t o, int64_t text, int64_t ppObj) {
  return jc_cf_parse_pp(o, text, ppObj);
}
int64_t jc_cf_parse_obj_str(int64_t o, int64_t text) { return jc_cf_parse_str(o, text); }
int64_t jc_cf_clone(int64_t o) { return jc_nf_clone(o); }
int32_t jc_cf_equals(int64_t a, int64_t b) { return jc_nf_equals(a, b); }
int32_t jc_cf_hashCode(int64_t o) { return jc_nf_hashCode(o); }

/* --------------------------------------------- Format base class dispatch */

int64_t jc_format_obj_string(int64_t o, int64_t obj) {
  if (o == 0) jc_throw_null();
  if (family_is(o, "java/text/MessageFormat")) return jc_mf_format_obj_str(o, obj);
  if (family_is(o, "java/text/NumberFormat")) return jc_nf_format_obj_str(o, obj);
  if (family_is(o, "java/text/DateFormat")) return jc_sdf_format_obj(o, obj);
  return jc_obj_toString(obj);
}

int64_t jc_format_obj_sb(int64_t o, int64_t obj, int64_t sb, int64_t fp) {
  if (o == 0) jc_throw_null();
  if (family_is(o, "java/text/MessageFormat")) return jc_mf_format_obj_sb(o, obj, sb, fp);
  if (family_is(o, "java/text/NumberFormat")) return jc_nf_format_obj_sb(o, obj, sb, fp);
  if (family_is(o, "java/text/DateFormat")) return jc_sdf_format_obj_sb(o, obj, sb, fp);
  buf_put_str(sb, jc_obj_toString(obj));
  return sb;
}

int64_t jc_format_parse_object_pp(int64_t o, int64_t text, int64_t pp) {
  if (o == 0) jc_throw_null();
  if (family_is(o, "java/text/MessageFormat")) return jc_mf_parse_obj_pp(o, text, pp);
  if (family_is(o, "java/text/NumberFormat")) return jc_nf_parse_obj_pp(o, text, pp);
  if (family_is(o, "java/text/DateFormat")) return jc_sdf_parse_obj_pp(o, text, pp);
  return 0;
}

int64_t jc_format_parse_object_str(int64_t o, int64_t text) {
  if (o == 0) jc_throw_null();
  if (family_is(o, "java/text/MessageFormat")) return jc_mf_parse_obj_str(o, text);
  if (family_is(o, "java/text/NumberFormat")) return jc_nf_parse_obj_str(o, text);
  if (family_is(o, "java/text/DateFormat")) return jc_sdf_parse_obj_str(o, text);
  return 0;
}

int64_t jc_format_to_attr_iter(int64_t o, int64_t obj) {
  if (o == 0) jc_throw_null();
  if (family_is(o, "java/text/MessageFormat")) return jc_mf_formatToCharacterIterator(o, obj);
  if (family_is(o, "java/text/NumberFormat")) return jc_nf_formatToCharacterIterator(o, obj);
  if (family_is(o, "java/text/DateFormat")) return jc_sdf_formatToCharacterIterator(o, obj);
  return 0;
}

int64_t jc_format_clone(int64_t o) {
  if (o == 0) jc_throw_null();
  if (family_is(o, "java/text/MessageFormat")) return jc_mf_clone(o);
  if (family_is(o, "java/text/NumberFormat")) return jc_nf_clone(o);
  if (family_is(o, "java/text/DateFormat")) return jc_sdf_clone(o);
  return 0;
}

int32_t jc_format_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  if (family_is(a, "java/text/MessageFormat")) return jc_mf_equals(a, b);
  if (family_is(a, "java/text/NumberFormat")) return jc_nf_equals(a, b);
  if (family_is(a, "java/text/DateFormat")) return jc_sdf_equals(a, b);
  return 0;
}

int32_t jc_format_hashCode(int64_t o) {
  if (o == 0) return 0;
  if (family_is(o, "java/text/MessageFormat")) return jc_mf_hashCode(o);
  if (family_is(o, "java/text/NumberFormat")) return jc_nf_hashCode(o);
  if (family_is(o, "java/text/DateFormat")) return jc_sdf_hashCode(o);
  return (int32_t)((uint64_t)o >> 4);
}

/* ---------------------------------------------- factory/runtime wrappers */

void jc_sdf_init_default(int64_t o) {
  jc_sdf_init_locale(o, str_cstr("M/d/yy, h:mm\xE2\x80\xAF" "a"), jc_locale_getDefault());
}
int64_t jc_nf_get_kind(int32_t kind) { return nf_factory(kind, 0); }
int64_t jc_nf_get_locale(int64_t locale, int32_t kind) { return nf_factory(kind, locale); }
int64_t jc_sdf_get_noargs(int32_t kind, int32_t s1, int32_t s2) {
  return sdf_factory(kind, s1, s2, 0);
}
int64_t jc_sdf_get_style(int32_t style, int32_t kind) {
  return sdf_factory(kind, style, 0, 0);
}
int64_t jc_sdf_get_styles(int32_t d, int32_t t, int32_t kind) {
  return sdf_factory(kind, d, t, 0);
}
int64_t jc_sdf_get_locale_default(int64_t locale, int32_t kind) {
  return sdf_factory(kind, -1, -1, locale);
}
int64_t jc_sdf_get_locale_style(int32_t style, int64_t locale, int32_t kind) {
  return sdf_factory(kind, style, 0, locale);
}
int64_t jc_sdf_get_locale_styles(int32_t d, int32_t t, int64_t locale, int32_t kind) {
  return sdf_factory(kind, d, t, locale);
}
void jc_datefield_init(int64_t o, int64_t name, int32_t cal) {
  jc_attr_init(o, name);
  attr_of(o)->cal_field = cal;
}

static void as_copy_from_iter(int64_t o, int64_t iter, int32_t start, int32_t end, int64_t attrs) {
  AttrIter *it = attriter_of(iter);
  AttrStr *src = it->s;
  int64_t textobj = it->text;
  jc_string *ts = as_str(textobj);
  if (start < 0) start = 0;
  if (end > ts->length) end = ts->length;
  if (start > end) throw_iae("invalid AttributedString range");
  int64_t sb = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/lang/StringBuilder"));
  jc_sb_init(sb);
  for (int32_t i = start; i < end; i++) jc_sb_append_char(sb, (int32_t)ts->chars[i]);
  int64_t text = jc_sb_to_string(sb);
  attrstr_init_state(o, text);
  if (src == NULL) return;
  AttrStr *dst = attrstr_of(o);
  for (int32_t i = 0; i < src->count; i++) {
    AttrSpan *sp = &src->spans[i];
    int32_t s0 = sp->start, e0 = sp->end;
    if (e0 <= start || s0 >= end) continue;
    if (s0 < start) s0 = start;
    if (e0 > end) e0 = end;
    if (s0 >= e0) continue;
    if (attrs != 0) {
      jc_array *a = (jc_array *)(intptr_t)attrs;
      int allowed = 0;
      for (int32_t j = 0; j < a->length; j++) {
        int64_t ak = ((int64_t *)a->data)[j];
        if (ak == 0) continue;
        if (attr_equal(sp->key, ak)) { allowed = 1; break; }
      }
      if (!allowed) continue;
    }
    attrstr_add_span(dst, sp->key, sp->value, s0 - start, e0 - start);
  }
}

void jc_as_init_iter(int64_t o, int64_t iter) {
  AttrIter *it = attriter_of(iter);
  as_copy_from_iter(o, iter, it->begin, it->end, 0);
}

void jc_as_init_iter_range(int64_t o, int64_t iter, int32_t start, int32_t end) {
  as_copy_from_iter(o, iter, start, end, 0);
}

void jc_as_init_iter_filtered(int64_t o, int64_t iter, int32_t start, int32_t end, int64_t attrs) {
  as_copy_from_iter(o, iter, start, end, attrs);
}

int64_t jc_attriter_previous_fixed(int64_t o) {
  AttrIter *it = attriter_of(o);
  if (it->index <= it->begin) return 65535;
  it->index--;
  return (int32_t)iter_char_at(it, it->index);
}
