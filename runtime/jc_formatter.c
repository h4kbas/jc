/* Complete java.util.Formatter engine: conversions, argument indexes,
   flags, width/precision, %t date/time, BigInteger/BigDecimal and CLDR
   locale-aware grouping, decimal separators and localized digits. */
#include "jc.h"
#include "jc_big.h"

#include <ctype.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* --------------------------------------------------------------- helpers */

static jc_class *fmt_class_of(int64_t o) { return o == 0 ? NULL : jc_class_of(o); }

static int fmt_class_is(int64_t o, const char *name) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  for (; k != NULL; k = k->super) {
    if (strcmp(k->name, name) == 0) return 1;
  }
  return 0;
}

static const char *fmt_class_name(int64_t o) {
  jc_class *k = fmt_class_of(o);
  return k != NULL ? k->name : "null";
}

static char *fmt_str_ascii(int64_t s) {
  if (s == 0) return NULL;
  jc_string *str = (jc_string *)(intptr_t)s;
  char *out = (char *)GC_MALLOC((size_t)str->length + 1);
  for (int32_t i = 0; i < str->length; i++) {
    uint16_t c = str->chars[i];
    out[i] = c < 128 ? (char)c : '?';
  }
  out[str->length] = '\0';
  return out;
}

static int64_t fmt_cstr(const char *s) { return jc_string_from_utf8(s, (int32_t)strlen(s)); }

/* Throw helper: all formatter exception classes are builtin classes loaded
   by the formatter intrinsics. */
static void fmt_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/IllegalArgumentException");
  jc_throw_class(k, msg);
}

static void fmt_throw_npe(void) { jc_throw_null(); }

static void fmt_throw_conversion(char conv, int64_t arg) {
  char msg[160];
  const char *name = "null";
  char dotted[128];
  if (arg != 0) {
    jc_class *k = jc_class_of(arg);
    if (k != NULL && k->name != NULL) {
      name = k->name;
      size_t j = 0;
      for (size_t i = 0; k->name[i] && j + 1 < sizeof dotted; i++)
        dotted[j++] = k->name[i] == '/' ? '.' : k->name[i];
      dotted[j] = '\0';
      name = dotted;
    }
  }
  snprintf(msg, sizeof msg, "%c != %s", conv, name);
  fmt_throw("java/util/IllegalFormatConversionException", msg);
}

static void fmt_throw_unknown(const char *conv) {
  char msg[96];
  snprintf(msg, sizeof msg, "Conversion = '%s'", conv);
  fmt_throw("java/util/UnknownFormatConversionException", msg);
}

static void fmt_throw_missing_arg(const char *spec) {
  char msg[160];
  snprintf(msg, sizeof msg, "Format specifier '%s'", spec);
  fmt_throw("java/util/MissingFormatArgumentException", msg);
}

static void fmt_throw_missing_width(const char *spec) {
  char msg[160];
  snprintf(msg, sizeof msg, "%s", spec);
  fmt_throw("java/util/MissingFormatWidthException", msg);
}

static void fmt_throw_precision(int prec) {
  char msg[32];
  snprintf(msg, sizeof msg, "%d", prec);
  fmt_throw("java/util/IllegalFormatPrecisionException", msg);
}

static void fmt_throw_width(int width) {
  char msg[32];
  snprintf(msg, sizeof msg, "%d", width);
  fmt_throw("java/util/IllegalFormatWidthException", msg);
}

static void fmt_throw_flags(const char *flags, char conv, const char *cls) {
  char msg[160];
  if (cls != NULL && (strcmp(cls, "java/util/IllegalFormatFlagsException") == 0 ||
                      strcmp(cls, "java/util/DuplicateFormatFlagsException") == 0))
    snprintf(msg, sizeof msg, "Flags = '%s'", flags);
  else
    snprintf(msg, sizeof msg, "Conversion = %c, Flags = %s", conv, flags);
  fmt_throw(cls != NULL ? cls : "java/util/FormatFlagsConversionMismatchException", msg);
}

static int code_point_valid(int32_t cp) { return cp >= 0 && cp <= 0x10FFFF; }

static void fmt_throw_codepoint(int32_t cp) {
  char msg[64];
  snprintf(msg, sizeof msg, "Code point = 0x%x", (unsigned)cp);
  fmt_throw("java/util/IllegalFormatCodePointException", msg);
}

/* ----------------------------------------------------------- UTF-16 buffer */

typedef struct {
  uint16_t *p;
  int32_t len, cap;
} WBuf;

static void wb_init(WBuf *b) {
  b->cap = 32;
  b->p = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)b->cap);
  b->len = 0;
  b->p[0] = 0;
}

static void wb_reserve(WBuf *b, int32_t extra) {
  if (b->len + extra + 1 <= b->cap) return;
  int32_t cap = b->cap > 0 ? b->cap : 32;
  while (cap < b->len + extra + 1) cap *= 2;
  uint16_t *np = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)cap);
  if (b->len > 0) memcpy(np, b->p, sizeof(uint16_t) * (size_t)b->len);
  b->p = np;
  b->cap = cap;
}

static void wb_put(WBuf *b, uint16_t c) {
  wb_reserve(b, 1);
  b->p[b->len++] = c;
  b->p[b->len] = 0;
}

static void wb_put_cp(WBuf *b, int32_t cp) {
  if (cp < 0) cp = '?';
  if (cp <= 0xFFFF) {
    wb_put(b, (uint16_t)cp);
  } else if (cp <= 0x10FFFF) {
    cp -= 0x10000;
    wb_put(b, (uint16_t)(0xD800 + (cp >> 10)));
    wb_put(b, (uint16_t)(0xDC00 + (cp & 0x3FF)));
  } else {
    wb_put(b, '?');
  }
}

static void wb_ascii_n(WBuf *b, const char *s, int32_t n) {
  if (n < 0) n = (int32_t)strlen(s);
  wb_reserve(b, n);
  for (int32_t i = 0; i < n; i++) b->p[b->len++] = (uint16_t)(unsigned char)s[i];
  b->p[b->len] = 0;
}

static void wb_ascii(WBuf *b, const char *s) { wb_ascii_n(b, s, -1); }

static void wb_utf8(WBuf *b, const char *s) {
  if (s == NULL) return;
  size_t i = 0, n = strlen(s);
  while (i < n) {
    unsigned char c = (unsigned char)s[i++];
    int32_t cp = c;
    if (c >= 0xF0 && i + 2 < n) {
      cp = ((c & 0x07) << 18) | (((unsigned char)s[i] & 0x3F) << 12) |
           (((unsigned char)s[i + 1] & 0x3F) << 6) | ((unsigned char)s[i + 2] & 0x3F);
      i += 3;
    } else if (c >= 0xE0 && i + 1 < n) {
      cp = ((c & 0x0F) << 12) | (((unsigned char)s[i] & 0x3F) << 6) |
           ((unsigned char)s[i + 1] & 0x3F);
      i += 2;
    } else if (c >= 0xC0 && i < n) {
      cp = ((c & 0x1F) << 6) | ((unsigned char)s[i] & 0x3F);
      i++;
    }
    wb_put_cp(b, cp);
  }
}

static void wb_str(WBuf *b, int64_t s) {
  if (s == 0) return;
  jc_string *str = (jc_string *)(intptr_t)s;
  wb_reserve(b, str->length);
  if (str->length > 0)
    memcpy(b->p + b->len, str->chars, sizeof(uint16_t) * (size_t)str->length);
  b->len += str->length;
  b->p[b->len] = 0;
}

static int64_t wb_to_string(WBuf *b) {
  jc_string *str = (jc_string *)GC_MALLOC(sizeof(jc_string));
  str->klass = jc_class_for_name("java/lang/String");
  str->length = b->len;
  str->hash = 0;
  str->chars = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(b->len + 1));
  if (b->len > 0) memcpy(str->chars, b->p, sizeof(uint16_t) * (size_t)b->len);
  str->chars[b->len] = 0;
  return (int64_t)(intptr_t)str;
}

/* ------------------------------------------------------------ locale data */

typedef struct {
  int32_t zero_digit;
  int32_t group_sep;
  int32_t decimal_sep;
} FmtSym;

static void fmt_symbols(int64_t loc, FmtSym *s) {
  int64_t dfs = jc_decfs_getInstance_locale(loc == 0 ? jc_locale_getDefault() : loc);
  s->zero_digit = jc_decfs_getZeroDigit(dfs);
  s->group_sep = jc_decfs_getGroupingSeparator(dfs);
  s->decimal_sep = jc_decfs_getDecimalSeparator(dfs);
}

static int32_t loc_digit(const FmtSym *s, int d, int localize) {
  return localize ? s->zero_digit + d : '0' + d;
}

/* ---------------------------------------------------------- decimal model */

typedef struct {
  int neg;
  int zero;
  int keep_neg_zero; /* preserve '-' when a double/float rounds to zero */
  char *digits;      /* significant ASCII digits, no leading/trailing zeros */
  int nd;
  long long exp10;   /* value = first_digit * 10^exp10 */
} Dec;

static Dec dec_zero(int neg, int keep_neg) {
  Dec d;
  d.neg = neg;
  d.zero = 1;
  d.keep_neg_zero = keep_neg;
  d.digits = (char *)GC_MALLOC(2);
  d.digits[0] = '0';
  d.digits[1] = 0;
  d.nd = 1;
  d.exp10 = 0;
  return d;
}

static Dec dec_parse_ascii(const char *s, int keep_neg_zero) {
  int p = 0, neg = 0;
  if (s[p] == '-' || s[p] == '+') {
    neg = s[p] == '-';
    p++;
  }
  size_t cap = strlen(s) + 2;
  char *tmp = (char *)GC_MALLOC(cap);
  int nd = 0, seen_dot = 0, int_count = 0;
  long long exp_adj = 0;
  for (; s[p] != '\0'; p++) {
    char c = s[p];
    if (c >= '0' && c <= '9') {
      tmp[nd++] = c;
      if (!seen_dot) int_count++;
    } else if (c == '.' && !seen_dot) {
      seen_dot = 1;
    } else if ((c == 'e' || c == 'E') && nd > 0) {
      p++;
      int esign = 1;
      if (s[p] == '+' || s[p] == '-') {
        if (s[p] == '-') esign = -1;
        p++;
      }
      long long ev = 0;
      while (s[p] >= '0' && s[p] <= '9') {
        if (ev < 100000000LL) ev = ev * 10 + (s[p] - '0');
        p++;
      }
      exp_adj = esign < 0 ? -ev : ev;
      break;
    } else {
      break;
    }
  }
  int first = 0;
  while (first < nd && tmp[first] == '0') first++;
  if (first >= nd) return dec_zero(neg, keep_neg_zero);
  int last = nd - 1;
  while (last > first && tmp[last] == '0') last--;
  int sn = last - first + 1;
  Dec d;
  d.neg = neg;
  d.zero = 0;
  d.keep_neg_zero = keep_neg_zero;
  d.digits = (char *)GC_MALLOC((size_t)sn + 1);
  memcpy(d.digits, tmp + first, (size_t)sn);
  d.digits[sn] = 0;
  d.nd = sn;
  d.exp10 = (long long)int_count + exp_adj - first - 1;
  return d;
}

static Dec dec_copy(const Dec *src) {
  Dec d = *src;
  d.digits = (char *)GC_MALLOC((size_t)(src->nd > 0 ? src->nd : 1) + 1);
  if (src->nd > 0) memcpy(d.digits, src->digits, (size_t)src->nd);
  else d.digits[0] = '0';
  d.digits[src->nd > 0 ? src->nd : 0] = 0;
  return d;
}

static void dec_make_zero(Dec *d) {
  if (!d->keep_neg_zero) d->neg = 0;
  d->zero = 1;
  d->digits = (char *)GC_MALLOC(2);
  d->digits[0] = '0';
  d->digits[1] = 0;
  d->nd = 1;
  d->exp10 = 0;
}

/* Round to at most sig significant digits (sig >= 1), HALF_UP. */
static void dec_round_sig(Dec *d, int sig) {
  if (sig < 1) sig = 1;
  if (d->zero) return;
  if (d->nd <= sig) return;
  char *out = (char *)GC_MALLOC((size_t)sig + 1);
  memcpy(out, d->digits, (size_t)sig);
  int round = d->digits[sig] >= '5';
  if (round) {
    int i = sig - 1;
    for (; i >= 0; i--) {
      if (out[i] < '9') { out[i]++; break; }
      out[i] = '0';
    }
    if (i < 0) {
      out[0] = '1';
      for (int j = 1; j < sig; j++) out[j] = '0';
      d->exp10++;
    }
  }
  out[sig] = 0;
  d->digits = out;
  d->nd = sig;
}

/* Round to frac fractional digits, HALF_UP. */
static Dec dec_round_fixed(const Dec *src, int frac) {
  Dec r = dec_copy(src);
  if (r.zero) return r;
  long long sig = r.exp10 + 1 + (long long)frac;
  if (sig < 0) {
    dec_make_zero(&r);
    return r;
  }
  if (sig == 0) {
    if (r.digits[0] >= '5') {
      r.zero = 0;
      r.digits = (char *)GC_MALLOC(2);
      r.digits[0] = '1';
      r.digits[1] = 0;
      r.nd = 1;
      r.exp10 = -frac;
    } else {
      dec_make_zero(&r);
    }
    return r;
  }
  if (sig < r.nd) dec_round_sig(&r, (int)sig);
  return r;
}

static void wb_ascii_digit_localized(WBuf *b, const char *s, int n, const FmtSym *sym, int localize) {
  for (int i = 0; i < n; i++) {
    char c = s[i];
    if (c >= '0' && c <= '9') wb_put_cp(b, loc_digit(sym, c - '0', localize));
    else wb_put_cp(b, (unsigned char)c);
  }
}

static void render_fixed_rounded(WBuf *b, const Dec *r, int prec, int alt, int grouping,
                                 int localize, const FmtSym *sym) {
  long long int_len_ll = r->zero ? 1 : (r->exp10 >= 0 ? r->exp10 + 1 : 1);
  if (int_len_ll < 1) int_len_ll = 1;
  if (int_len_ll > 200000) int_len_ll = 200000;
  int64_t int_len = (int64_t)int_len_ll;
  for (int64_t pos = 0; pos < int_len; pos++) {
    if (grouping && pos > 0 && ((int_len - pos) % 3 == 0)) wb_put_cp(b, sym->group_sep);
    char c = '0';
    if (!r->zero) {
      if (r->exp10 >= 0) {
        if (pos < r->nd) c = r->digits[pos];
      } else if (pos == int_len - 1) {
        c = '0';
      }
    }
    wb_put_cp(b, loc_digit(sym, c - '0', localize));
  }
  if (prec > 0 || alt) wb_put_cp(b, sym->decimal_sep);
  for (int j = 1; j <= prec; j++) {
    char c = '0';
    if (!r->zero) {
      long long idx = r->exp10 + j;
      if (idx >= 0 && idx < r->nd) c = r->digits[idx];
    }
    wb_put_cp(b, loc_digit(sym, c - '0', localize));
  }
}

static void render_sci_rounded(WBuf *b, const Dec *r, int prec_after, int alt,
                               int localize, const FmtSym *sym, char echar) {
  char c0 = r->zero ? '0' : (r->nd > 0 ? r->digits[0] : '0');
  wb_put_cp(b, loc_digit(sym, c0 - '0', localize));
  if (prec_after > 0 || alt) wb_put_cp(b, sym->decimal_sep);
  for (int j = 1; j <= prec_after; j++) {
    char c = '0';
    if (!r->zero && j < r->nd) c = r->digits[j];
    wb_put_cp(b, loc_digit(sym, c - '0', localize));
  }
  wb_put(b, (uint16_t)(unsigned char)echar);
  long long e = r->zero ? 0 : r->exp10;
  if (e < 0) {
    wb_put(b, '-');
    e = -e;
  } else {
    wb_put(b, '+');
  }
  char eb[32];
  snprintf(eb, sizeof eb, "%02lld", e);
  wb_ascii_digit_localized(b, eb, (int)strlen(eb), sym, localize);
}

/* ------------------------------------------------------- Formatter object */

typedef struct {
  int64_t out;
  int64_t locale;
  int64_t io_exc;
  int32_t closed;
  int32_t owned;
} JcUtilFormatter;

static JcUtilFormatter *jfmt_state(int64_t o) {
  if (o == 0) jc_throw_null();
  JcUtilFormatter *st = *(JcUtilFormatter **)((char *)(intptr_t)o + 8);
  if (st == NULL) {
    st = (JcUtilFormatter *)GC_MALLOC(sizeof(JcUtilFormatter));
    st->out = jc_sb_new();
    st->locale = jc_locale_getDefault();
    st->io_exc = 0;
    st->closed = 0;
    st->owned = 0;
    *(JcUtilFormatter **)((char *)(intptr_t)o + 8) = st;
  }
  return st;
}

static void jfmt_ensure_open(JcUtilFormatter *st) {
  if (st->closed) fmt_throw("java/util/FormatterClosedException", NULL);
}

static int write_out_appendable(int64_t out, int64_t s);

static int64_t alloc_formatter(int64_t out, int64_t loc) {
  jc_class *k = jc_class_for_name("java/util/Formatter");
  if (k == NULL) jc_throw_null();
  jc_object *o = (jc_object *)jc_alloc(k);
  int64_t obj = (int64_t)(intptr_t)o;
  JcUtilFormatter *st = (JcUtilFormatter *)GC_MALLOC(sizeof(JcUtilFormatter));
  st->out = out != 0 ? out : jc_sb_new();
  st->locale = loc != 0 ? loc : jc_locale_getDefault();
  st->io_exc = 0;
  st->closed = 0;
  st->owned = 0;
  *(JcUtilFormatter **)((char *)(intptr_t)obj + 8) = st;
  return obj;
}

static int is_writer_like(int64_t o) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  if (k == NULL || k->name == NULL) return 0;
  if (strcmp(k->name, "java/io/PrintStream") == 0) return 1;
  if (strcmp(k->name, "java/io/Console") == 0) return 1;
  for (; k != NULL; k = k->super) {
    if (strcmp(k->name, "java/io/Writer") == 0) return 1;
  }
  return 0;
}

static void writer_like_close(int64_t o) {
  if (is_writer_like(o)) {
    jc_writer_close(o);
    return;
  }
  jc_class *iface = jc_class_for_name("java/io/Closeable");
  if (iface != NULL) {
    void *fn = jc_itab_lookup_opt(jc_class_of(o), iface, "close", "()V");
    if (fn != NULL) {
      ((void (*)(int64_t))fn)(o);
      return;
    }
  }
  jc_class *ci = jc_class_for_name("jc/FileCloseable");
  (void)ci;
}

static int write_out_appendable(int64_t out, int64_t s) {
  if (out == 0) return 0;
  jc_class *k = jc_class_of(out);
  const char *n = k != NULL ? k->name : "";
  if (strcmp(n, "java/lang/StringBuilder") == 0 || strcmp(n, "java/lang/StringBuffer") == 0) {
    jc_sb_append_str(out, s);
    return 1;
  }
  if (is_writer_like(out)) {
    jc_writer_write_str(out, s);
    return 1;
  }
  jc_class *iface = jc_class_for_name("java/lang/Appendable");
  if (iface != NULL) {
    void *fn = jc_itab_lookup_opt(k, iface, "append", "(Ljava/lang/CharSequence;)Ljava/lang/Appendable;");
    if (fn != NULL) {
      int64_t (*append_fn)(int64_t, int64_t) = (int64_t (*)(int64_t, int64_t))fn;
      append_fn(out, s);
      return 1;
    }
  }
  /* Fallback for appendable builtins without an iface map. */
  if (strcmp(n, "java/io/ByteArrayOutputStream") == 0) {
    jc_writer_write_str(out, s);
    return 1;
  }
  return 0;
}

static void formatter_emit(JcUtilFormatter *st, WBuf *b) {
  if (b->len == 0) return;
  int64_t s = wb_to_string(b);
  write_out_appendable(st->out, s);
}

static void formatter_emit_ascii(JcUtilFormatter *st, const char *s) {
  WBuf b;
  wb_init(&b);
  wb_utf8(&b, s);
  formatter_emit(st, &b);
}

/* ----------------------------------------------------------- format engine */

enum {
  FL_LEFT = 1 << 0,
  FL_ZERO = 1 << 1,
  FL_PLUS = 1 << 2,
  FL_SPACE = 1 << 3,
  FL_ALT = 1 << 4,
  FL_COMMA = 1 << 5,
  FL_PAREN = 1 << 6,
  FL_PREV = 1 << 7
};

typedef struct {
  int set;
  int width;
  int precision; /* -1 when absent */
  int left, zero, plus, space, alt, comma, paren, prev;
} SpecFlags;

static int spec_flags_allowed(int fl, int allowed) { return (fl & ~allowed) == 0; }

static int spec_flags_bits(const SpecFlags *sf) {
  return (sf->left ? FL_LEFT : 0) | (sf->zero ? FL_ZERO : 0) |
         (sf->plus ? FL_PLUS : 0) | (sf->space ? FL_SPACE : 0) |
         (sf->alt ? FL_ALT : 0) | (sf->comma ? FL_COMMA : 0) |
         (sf->paren ? FL_PAREN : 0) | (sf->prev ? FL_PREV : 0);
}

static void flag_string(int fl, char *out, size_t cap) {
  size_t n = 0;
  if (fl & FL_LEFT) { if (n + 1 < cap) out[n++] = '-'; }
  if (fl & FL_ZERO) { if (n + 1 < cap) out[n++] = '0'; }
  if (fl & FL_PLUS) { if (n + 1 < cap) out[n++] = '+'; }
  if (fl & FL_SPACE) { if (n + 1 < cap) out[n++] = ' '; }
  if (fl & FL_ALT) { if (n + 1 < cap) out[n++] = '#'; }
  if (fl & FL_COMMA) { if (n + 1 < cap) out[n++] = ','; }
  if (fl & FL_PAREN) { if (n + 1 < cap) out[n++] = '('; }
  if (fl & FL_PREV) { if (n + 1 < cap) out[n++] = '<'; }
  out[n] = '\0';
}

static void throw_flag_mismatch(SpecFlags *sf, char conv, const char *cls) {
  char fbuf[16];
  flag_string(spec_flags_bits(sf), fbuf, sizeof fbuf);
  fmt_throw_flags(fbuf, conv, cls);
}

static int parse_flags(const jc_string *f, int32_t *ip, SpecFlags *sf, const char *spec_start, int32_t spec_start_idx) {
  (void)spec_start;
  (void)spec_start_idx;
  memset(sf, 0, sizeof *sf);
  sf->precision = -1;
  int seen = 0;
  int32_t i = *ip;
  while (i < f->length) {
    uint16_t c = f->chars[i];
    int bit = 0;
    switch (c) {
      case '-': bit = FL_LEFT; break;
      case '0': bit = FL_ZERO; break;
      case '+': bit = FL_PLUS; break;
      case ' ': bit = FL_SPACE; break;
      case '#': bit = FL_ALT; break;
      case ',': bit = FL_COMMA; break;
      case '(': bit = FL_PAREN; break;
      case '<': bit = FL_PREV; break;
      default: bit = 0; break;
    }
    if (bit == 0) break;
    if (seen & bit) {
      char fbuf[8];
      fbuf[0] = (char)c;
      fbuf[1] = 0;
      char msg[64];
      snprintf(msg, sizeof msg, "Flags = '%s'", fbuf);
      fmt_throw("java/util/DuplicateFormatFlagsException", msg);
    }
    seen |= bit;
    switch (bit) {
      case FL_LEFT: sf->left = 1; break;
      case FL_ZERO: sf->zero = 1; break;
      case FL_PLUS: sf->plus = 1; break;
      case FL_SPACE: sf->space = 1; break;
      case FL_ALT: sf->alt = 1; break;
      case FL_COMMA: sf->comma = 1; break;
      case FL_PAREN: sf->paren = 1; break;
      case FL_PREV: sf->prev = 1; break;
    }
    i++;
  }
  *ip = i;
  if (sf->left && sf->zero) {
    fmt_throw("java/util/IllegalFormatFlagsException", "Flags = '-0'");
  }
  if (sf->plus && sf->space) {
    char msg[64];
    snprintf(msg, sizeof msg, "Flags = '+ '");
    fmt_throw("java/util/IllegalFormatFlagsException", msg);
  }
  return seen;
}

static void validate_conversion(char conv, char suffix, SpecFlags *sf,
                                int width, int precision, const char *specbuf) {
  int fl = spec_flags_bits(sf);
  int allowed = 0;
  int allows_prec = 1;
  switch (conv) {
    case 'b': case 'B': case 'h': case 'H':
      allowed = FL_LEFT | FL_PREV;
      break;
    case 'c': case 'C':
      allowed = FL_LEFT | FL_PREV;
      allows_prec = 0;
      break;
    case 's': case 'S':
      /* '#' is accepted only for Formattable arguments; that is checked
         after the argument is resolved. */
      allowed = FL_LEFT | FL_PREV | FL_ALT;
      break;
    case 'd': case 'i':
      allowed = FL_LEFT | FL_ZERO | FL_PLUS | FL_SPACE | FL_COMMA | FL_PAREN | FL_PREV;
      allows_prec = 0;
      break;
    case 'o': case 'x': case 'X':
      allowed = FL_LEFT | FL_ZERO | FL_ALT | FL_PREV;
      allows_prec = 0;
      break;
    case 'f': case 'F':
      allowed = FL_LEFT | FL_ZERO | FL_PLUS | FL_SPACE | FL_ALT | FL_COMMA | FL_PAREN | FL_PREV;
      break;
    case 'e': case 'E':
      allowed = FL_LEFT | FL_ZERO | FL_PLUS | FL_SPACE | FL_ALT | FL_PAREN | FL_PREV;
      break;
    case 'g': case 'G':
      allowed = FL_LEFT | FL_ZERO | FL_PLUS | FL_SPACE | FL_COMMA | FL_PAREN | FL_PREV;
      break;
    case 'a': case 'A':
      allowed = FL_LEFT | FL_ZERO | FL_PLUS | FL_SPACE | FL_ALT | FL_PREV;
      break;
    case 't': case 'T':
      allowed = FL_LEFT | FL_PREV;
      allows_prec = 0;
      break;
    default:
      return;
  }
  if (!spec_flags_allowed(fl, allowed)) {
    char fconv = (conv == 't' || conv == 'T') ? suffix : (char)tolower((unsigned char)conv);
    throw_flag_mismatch(sf, fconv, NULL);
  }
  if (!allows_prec && precision >= 0) fmt_throw_precision(precision);
  if ((sf->left || sf->zero) && width == 0) fmt_throw_missing_width(specbuf);
}

/* Emit structured numeric result with sign/prefix/suffix and padding. */
static void emit_numeric(WBuf *out, WBuf *body, const char *sign, const char *prefix,
                         const char *suffix, int width, int left, int zero_flag,
                         int pad_localized, const FmtSym *sym) {
  int32_t sl = (int32_t)strlen(sign), pl = (int32_t)strlen(prefix), ul = (int32_t)strlen(suffix);
  int32_t total = sl + pl + body->len + ul;
  int32_t pad = width > total ? width - total : 0;
  struct { const char *s; int32_t n; } parts[3] = {{sign, sl}, {prefix, pl}, {suffix, ul}};
  if (left) {
    wb_ascii_n(out, parts[0].s, parts[0].n);
    wb_ascii_n(out, parts[1].s, parts[1].n);
    wb_reserve(out, body->len);
    if (body->len > 0) memcpy(out->p + out->len, body->p, sizeof(uint16_t) * (size_t)body->len);
    out->len += body->len;
    wb_ascii_n(out, parts[2].s, parts[2].n);
    for (int32_t i = 0; i < pad; i++) wb_put(out, ' ');
  } else if (zero_flag && pad > 0) {
    wb_ascii_n(out, parts[0].s, parts[0].n);
    wb_ascii_n(out, parts[1].s, parts[1].n);
    int32_t zc = pad_localized ? sym->zero_digit : '0';
    for (int32_t i = 0; i < pad; i++) wb_put_cp(out, zc);
    wb_reserve(out, body->len);
    if (body->len > 0) memcpy(out->p + out->len, body->p, sizeof(uint16_t) * (size_t)body->len);
    out->len += body->len;
    wb_ascii_n(out, parts[2].s, parts[2].n);
  } else {
    for (int32_t i = 0; i < pad; i++) wb_put(out, ' ');
    wb_ascii_n(out, parts[0].s, parts[0].n);
    wb_ascii_n(out, parts[1].s, parts[1].n);
    wb_reserve(out, body->len);
    if (body->len > 0) memcpy(out->p + out->len, body->p, sizeof(uint16_t) * (size_t)body->len);
    out->len += body->len;
    wb_ascii_n(out, parts[2].s, parts[2].n);
  }
}

static void emit_simple(WBuf *out, WBuf *body, int width, int left) {
  int32_t pad = width > body->len ? width - body->len : 0;
  if (left) {
    wb_reserve(out, body->len);
    if (body->len > 0) memcpy(out->p + out->len, body->p, sizeof(uint16_t) * (size_t)body->len);
    out->len += body->len;
    for (int32_t i = 0; i < pad; i++) wb_put(out, ' ');
  } else {
    for (int32_t i = 0; i < pad; i++) wb_put(out, ' ');
    wb_reserve(out, body->len);
    if (body->len > 0) memcpy(out->p + out->len, body->p, sizeof(uint16_t) * (size_t)body->len);
    out->len += body->len;
  }
}

static int arg_is_null(int64_t a) { return a == 0; }
static int arg_is_class(int64_t a, const char *name) {
  return a != 0 && strcmp(fmt_class_name(a), name) == 0;
}

static int arg_is_integral(int64_t a) {
  if (a == 0) return 0;
  const char *n = fmt_class_name(a);
  return strcmp(n, "java/lang/Byte") == 0 || strcmp(n, "java/lang/Short") == 0 ||
         strcmp(n, "java/lang/Integer") == 0 || strcmp(n, "java/lang/Long") == 0 ||
         strcmp(n, "java/math/BigInteger") == 0;
}

static int arg_is_primitive_integral(int64_t a) {
  if (a == 0) return 0;
  const char *n = fmt_class_name(a);
  return strcmp(n, "java/lang/Byte") == 0 || strcmp(n, "java/lang/Short") == 0 ||
         strcmp(n, "java/lang/Integer") == 0 || strcmp(n, "java/lang/Long") == 0;
}

static int arg_is_float(int64_t a) {
  if (a == 0) return 0;
  const char *n = fmt_class_name(a);
  return strcmp(n, "java/lang/Float") == 0 || strcmp(n, "java/lang/Double") == 0;
}

static int arg_is_bigdec(int64_t a) { return arg_is_class(a, "java/math/BigDecimal"); }

/* append signed decimal digits with grouping/localization, without sign */
static void format_integer_digits(WBuf *body, const char *mag, int grouping, int localize,
                                  const FmtSym *sym) {
  int n = (int)strlen(mag);
  for (int i = 0; i < n; i++) {
    if (grouping && i > 0 && ((n - i) % 3 == 0)) wb_put_cp(body, sym->group_sep);
    wb_put_cp(body, loc_digit(sym, mag[i] - '0', localize));
  }
}

static void format_u64_base(WBuf *body, uint64_t v, int base, int upper) {
  char buf[80];
  int i = 0;
  if (v == 0) buf[i++] = '0';
  while (v > 0) {
    int d = (int)(v % (uint64_t)base);
    char c = d < 10 ? (char)('0' + d) : (char)((upper ? 'A' : 'a') + d - 10);
    buf[i++] = c;
    v /= (uint64_t)base;
  }
  for (int j = i - 1; j >= 0; j--) wb_put(body, (uint16_t)(unsigned char)buf[j]);
}

static int is_formattable(int64_t arg) {
  if (arg == 0) return 0;
  jc_class *iface = jc_class_for_name("java/util/Formattable");
  if (iface == NULL) return 0;
  return jc_itab_lookup_opt(jc_class_of(arg), iface, "formatTo",
                            "(Ljava/util/Formatter;III)V") != NULL;
}

static void call_formattable(int64_t formatter, int64_t arg, int flags, int width, int prec) {
  jc_class *iface = jc_class_for_name("java/util/Formattable");
  void *fn = jc_itab_lookup_opt(jc_class_of(arg), iface, "formatTo",
                                "(Ljava/util/Formatter;III)V");
  if (fn != NULL) {
    int64_t (*f)(int64_t, int64_t, int64_t, int64_t, int64_t) =
        (int64_t (*)(int64_t, int64_t, int64_t, int64_t, int64_t))fn;
    f(arg, formatter, flags, width, prec);
  }
}

static int hex_float_body(WBuf *body, int is_float, uint64_t bits, int has_prec, int prec,
                          int upper, char *prefix_out);

static void format_float_arg(WBuf *out, int64_t arg, char conv, SpecFlags *sf, int width,
                             int precision, const FmtSym *sym) {
  (void)precision;
  int upper = conv == 'E' || conv == 'G' || conv == 'A';
  char convl = (char)tolower((unsigned char)conv);
  int is_float = arg_is_class(arg, "java/lang/Float");
  int is_double = arg_is_class(arg, "java/lang/Double");
  int is_big = arg_is_bigdec(arg);
  if (!is_float && !is_double && !is_big) fmt_throw_conversion(convl, arg);
  if (convl == 'a' && is_big) fmt_throw_conversion(convl, arg);

  int neg = 0, special_nan = 0, special_inf = 0;
  Dec d;
  memset(&d, 0, sizeof d);
  if (!is_big) {
    uint64_t rawbits = (uint64_t)jc_unbox(arg);
    if (is_float) {
      uint32_t fb = (uint32_t)rawbits;
      float fv;
      memcpy(&fv, &fb, 4);
      neg = signbit(fv) ? 1 : 0;
      if (isnan(fv)) special_nan = 1;
      else if (isinf(fv)) special_inf = 1;
      else {
        int64_t sstr = jc_float_to_string((int64_t)fb);
        d = dec_parse_ascii(fmt_str_ascii(sstr), 1);
        neg = d.neg;
      }
    } else {
      double dv;
      memcpy(&dv, &rawbits, 8);
      neg = signbit(dv) ? 1 : 0;
      if (isnan(dv)) special_nan = 1;
      else if (isinf(dv)) special_inf = 1;
      else {
        int64_t sstr = jc_double_to_string((int64_t)rawbits);
        d = dec_parse_ascii(fmt_str_ascii(sstr), 1);
        neg = d.neg;
      }
    }
  } else {
    int64_t sstr = jc_bigdec_toString(arg);
    d = dec_parse_ascii(fmt_str_ascii(sstr), 0);
    neg = d.neg;
  }

  WBuf body;
  wb_init(&body);
  if (special_nan) {
    body.len = 0;
    wb_ascii(&body, upper ? "NAN" : "NaN");
  } else if (special_inf) {
    int paren = sf->paren && neg;
    const char *inf = upper ? "INFINITY" : "Infinity";
    WBuf tmp;
    wb_init(&tmp);
    wb_utf8(&tmp, inf);
    emit_numeric(out, &tmp, paren ? "(" : (neg ? "-" : (sf->plus ? "+" : (sf->space ? " " : ""))),
                 "", paren ? ")" : "", width, sf->left, 0, 0, sym);
    return;
  } else if (convl == 'a') {
    char hex_prefix[4] = "";
    if (!hex_float_body(&body, is_float, (uint64_t)jc_unbox(arg), sf->precision >= 0,
                        sf->precision >= 0 ? sf->precision : 0, upper, hex_prefix)) {
      return;
    }
    const char *sign = "";
    if (neg) sign = "-";
    else if (sf->plus) sign = "+";
    else if (sf->space) sign = " ";
    emit_numeric(out, &body, sign, hex_prefix, "", width, sf->left, sf->zero, 0, sym);
    return;
  } else if (convl == 'f') {
    int p = sf->precision >= 0 ? sf->precision : 6;
    Dec r = dec_round_fixed(&d, p);
    render_fixed_rounded(&body, &r, p, sf->alt, sf->comma, 1, sym);
    neg = r.neg;
  } else if (convl == 'e') {
    int p = sf->precision >= 0 ? sf->precision : 6;
    int sig = p + 1;
    if (!d.zero && d.nd > sig) dec_round_sig(&d, sig);
    render_sci_rounded(&body, &d, p, sf->alt, 1, sym, upper ? 'E' : 'e');
    neg = d.neg;
  } else if (convl == 'g') {
    int p = sf->precision < 0 ? 6 : (sf->precision == 0 ? 1 : sf->precision);
    if (!d.zero && d.nd > p) dec_round_sig(&d, p);
    long long exp = d.zero ? 0 : d.exp10;
    if (exp < -4 || exp >= p) {
      render_sci_rounded(&body, &d, p - 1, 0, 1, sym, upper ? 'E' : 'e');
    } else {
      int frac = (int)(p - (exp + 1));
      if (frac < 0) frac = 0;
      Dec rr = d;
      render_fixed_rounded(&body, &rr, frac, 0, sf->comma, 1, sym);
    }
    neg = d.neg;
  }

  const char *sign = "";
  const char *suffix = "";
  if (!special_nan) {
    if (neg) {
      if (sf->paren && convl != 'a') {
        sign = "(";
        suffix = ")";
      } else {
        sign = "-";
      }
    } else if (sf->plus) {
      sign = "+";
    } else if (sf->space) {
      sign = " ";
    }
  }
  int zero_flag = sf->zero && !special_nan && !special_inf;
  emit_numeric(out, &body, sign, "", suffix, width, sf->left, zero_flag, 1, sym);
}

static int hex_float_body(WBuf *body, int is_float, uint64_t bits, int has_prec, int prec,
                          int upper, char *prefix_out) {
  int cap_prec = has_prec ? (prec <= 0 ? 1 : prec) : 20;
  if (cap_prec < 20) cap_prec = 20;
  char *nib = (char *)GC_MALLOC((size_t)cap_prec + 2);
  int n = is_float ? 6 : 13;
  int leading = 1;
  int exp = 0;
  if (is_float) {
    uint32_t u = (uint32_t)bits;
    float fv;
    memcpy(&fv, &u, 4);
    if (isnan(fv)) { wb_ascii(body, upper ? "NAN" : "NaN"); return 1; }
    if (isinf(fv)) { wb_ascii(body, upper ? "INFINITY" : "Infinity"); return 1; }
    int expf = (int)((u >> 23) & 0xFF);
    uint32_t frac = u & 0x7FFFFF;
    if (expf == 0 && frac == 0) {
      prefix_out[0] = '0'; prefix_out[1] = upper ? 'X' : 'x'; prefix_out[2] = 0;
      int p = has_prec ? (prec <= 0 ? 1 : prec) : 1;
      if (p > cap_prec) p = cap_prec;
      wb_put(body, '0');
      wb_put(body, '.');
      for (int i = 0; i < p; i++) wb_put(body, '0');
      wb_put(body, (uint16_t)(upper ? 'P' : 'p'));
      wb_put(body, '0');
      return 1;
    }
    uint32_t sig;
    if (expf == 0) {
      sig = frac;
      exp = -126;
      while (sig && !(sig & (1U << 23))) { sig <<= 1; exp--; }
    } else {
      sig = frac | (1U << 23);
      exp = expf - 127;
    }
    leading = (int)((sig >> 23) & 1);
    uint32_t fracbits = (sig & ((1U << 23) - 1)) << 1;
    for (int i = 0; i < 6; i++) {
      int v = (int)((fracbits >> (20 - 4 * i)) & 0xF);
      nib[i] = (char)(v < 10 ? '0' + v : (upper ? 'A' : 'a') + v - 10);
    }
  } else {
    uint64_t u = bits;
    double dv;
    memcpy(&dv, &u, 8);
    if (isnan(dv)) { wb_ascii(body, upper ? "NAN" : "NaN"); return 1; }
    if (isinf(dv)) { wb_ascii(body, upper ? "INFINITY" : "Infinity"); return 1; }
    int expf = (int)((u >> 52) & 0x7FF);
    uint64_t frac = u & ((1ULL << 52) - 1);
    if (expf == 0 && frac == 0) {
      prefix_out[0] = '0'; prefix_out[1] = upper ? 'X' : 'x'; prefix_out[2] = 0;
      int p = has_prec ? (prec <= 0 ? 1 : prec) : 1;
      if (p > cap_prec) p = cap_prec;
      wb_put(body, '0');
      wb_put(body, '.');
      for (int i = 0; i < p; i++) wb_put(body, '0');
      wb_put(body, (uint16_t)(upper ? 'P' : 'p'));
      wb_put(body, '0');
      return 1;
    }
    uint64_t sig;
    if (expf == 0) {
      sig = frac;
      exp = -1022;
      while (sig && !(sig & (1ULL << 52))) { sig <<= 1; exp--; }
    } else {
      sig = frac | (1ULL << 52);
      exp = expf - 1023;
    }
    leading = (int)((sig >> 52) & 1);
    uint64_t fracbits = sig & ((1ULL << 52) - 1);
    for (int i = 0; i < 13; i++) {
      int v = (int)((fracbits >> (48 - 4 * i)) & 0xF);
      nib[i] = (char)(v < 10 ? '0' + v : (upper ? 'A' : 'a') + v - 10);
    }
  }
  if (has_prec) {
    int p = prec <= 0 ? 1 : prec;
    if (p < n) {
      int round = nib[p] >= '8';
      n = p;
      if (round) {
        int i = n - 1;
        for (; i >= 0; i--) {
          int v = nib[i] <= '9' ? nib[i] - '0' : nib[i] - (upper ? 'A' : 'a') + 10;
          if (v < 15) {
            v++;
            nib[i] = (char)(v < 10 ? '0' + v : (upper ? 'A' : 'a') + v - 10);
            break;
          }
          nib[i] = '0';
        }
        if (i < 0) {
          leading++;
          if (leading >= 2) { leading = 1; exp++; }
        }
      }
    } else if (p > n) {
      for (int i = n; i < p && i < cap_prec; i++) nib[i] = '0';
      n = p > cap_prec ? cap_prec : p;
    }
  } else {
    while (n > 1 && nib[n - 1] == '0') n--;
  }
  prefix_out[0] = '0'; prefix_out[1] = upper ? 'X' : 'x'; prefix_out[2] = 0;
  wb_put(body, (uint16_t)('0' + leading));
  wb_put(body, '.');
  for (int i = 0; i < n; i++) wb_put(body, (uint16_t)(unsigned char)nib[i]);
  wb_put(body, (uint16_t)(upper ? 'P' : 'p'));
  if (exp < 0) { wb_put(body, '-'); exp = -exp; }
  char eb[32];
  snprintf(eb, sizeof eb, "%d", exp);
  wb_ascii(body, eb);
  return 1;
}

/* ---------------------------------------------------------------- date %t */

static void append_unsigned_localized(WBuf *b, unsigned long long v, int min_digits,
                                       const FmtSym *sym) {
  char buf[64];
  snprintf(buf, sizeof buf, "%0*llu", min_digits, v);
  wb_ascii_digit_localized(b, buf, (int)strlen(buf), sym, 1);
}

static void append_signed_localized(WBuf *b, long long v, const FmtSym *sym) {
  char buf[64];
  snprintf(buf, sizeof buf, "%lld", v);
  if (buf[0] == '-') {
    wb_put(b, '-');
    wb_ascii_digit_localized(b, buf + 1, (int)strlen(buf) - 1, sym, 1);
  } else {
    wb_ascii_digit_localized(b, buf, (int)strlen(buf), sym, 1);
  }
}

typedef struct {
  int has_date, has_time, has_zone, has_epoch, has_subsec;
  int y, mo, d, h, mi, sec, ms, nano, wday, yday, off;
  long long millis;
  char id[128];
  char abbr[64];
} DateInfo;

static int date_suffix_need(char suffix) {
  switch (suffix) {
    case 'B': case 'b': case 'h': case 'A': case 'a':
    case 'C': case 'Y': case 'y': case 'j': case 'm': case 'd': case 'e':
    case 'D': case 'F':
      return 1;
    case 'H': case 'I': case 'k': case 'l': case 'M': case 'S':
    case 'p': case 'R': case 'T': case 'r':
      return 2;
    case 'L': case 'N':
      return 16;
    case 'z': case 'Z':
      return 4;
    case 's': case 'Q':
      return 8;
    case 'c':
      return 1 | 2 | 4;
    default:
      return 0;
  }
}

static int write_date_info(WBuf *body, const DateInfo *di, int64_t locale,
                           char suffix, const FmtSym *sym) {
  int y = di->y, mo = di->mo, d = di->d, h = di->h, mi = di->mi, sec = di->sec;
  int ms = di->ms, nano = di->nano, wday = di->wday, yday = di->yday;
  int h12 = h % 12;
  if (h12 == 0) h12 = 12;
  switch (suffix) {
    case 'H': append_unsigned_localized(body, (unsigned)h, 2, sym); return 1;
    case 'I': append_unsigned_localized(body, (unsigned)h12, 2, sym); return 1;
    case 'k': append_unsigned_localized(body, (unsigned)h, 1, sym); return 1;
    case 'l': append_unsigned_localized(body, (unsigned)h12, 1, sym); return 1;
    case 'M': append_unsigned_localized(body, (unsigned)mi, 2, sym); return 1;
    case 'S': append_unsigned_localized(body, (unsigned)sec, 2, sym); return 1;
    case 'L': append_unsigned_localized(body, (unsigned)ms, 3, sym); return 1;
    case 'N': append_unsigned_localized(body, (unsigned long long)nano, 9, sym); return 1;
    case 'p': {
      int64_t ap = jc_cldr_ampm(locale, h >= 12 ? 1 : 0);
      int64_t low = jc_str_toLowerCase_locale(ap, locale);
      wb_str(body, low);
      return 1;
    }
    case 'z': {
      int32_t o = di->off;
      wb_put(body, o >= 0 ? '+' : '-');
      if (o < 0) o = -o;
      append_unsigned_localized(body, (unsigned long long)(o / 3600), 2, sym);
      append_unsigned_localized(body, (unsigned long long)((o % 3600) / 60), 2, sym);
      return 1;
    }
    case 'Z': wb_utf8(body, di->abbr); return 1;
    case 's': append_signed_localized(body, di->millis / 1000, sym); return 1;
    case 'Q': append_signed_localized(body, di->millis, sym); return 1;
    case 'B': wb_str(body, jc_cldr_month_name(locale, mo - 1, 2)); return 1;
    case 'b': case 'h': wb_str(body, jc_cldr_month_name(locale, mo - 1, 1)); return 1;
    case 'A': wb_str(body, jc_cldr_weekday_name(locale, wday, 2)); return 1;
    case 'a': wb_str(body, jc_cldr_weekday_name(locale, wday, 1)); return 1;
    case 'C': append_unsigned_localized(body, (unsigned long long)((y >= 0 ? y : -y) / 100), 2, sym); return 1;
    case 'Y': append_unsigned_localized(body, (unsigned long long)(y >= 0 ? y : -y), 4, sym); return 1;
    case 'y': append_unsigned_localized(body, (unsigned long long)((y >= 0 ? y : -y) % 100), 2, sym); return 1;
    case 'j': append_unsigned_localized(body, (unsigned long long)yday, 3, sym); return 1;
    case 'm': append_unsigned_localized(body, (unsigned long long)mo, 2, sym); return 1;
    case 'd': append_unsigned_localized(body, (unsigned long long)d, 2, sym); return 1;
    case 'e': append_unsigned_localized(body, (unsigned long long)d, 1, sym); return 1;
    case 'R':
      append_unsigned_localized(body, (unsigned)h, 2, sym);
      wb_put(body, ':');
      append_unsigned_localized(body, (unsigned)mi, 2, sym);
      return 1;
    case 'T':
      append_unsigned_localized(body, (unsigned)h, 2, sym);
      wb_put(body, ':');
      append_unsigned_localized(body, (unsigned)mi, 2, sym);
      wb_put(body, ':');
      append_unsigned_localized(body, (unsigned)sec, 2, sym);
      return 1;
    case 'r':
      append_unsigned_localized(body, (unsigned)h12, 2, sym);
      wb_put(body, ':');
      append_unsigned_localized(body, (unsigned)mi, 2, sym);
      wb_put(body, ':');
      append_unsigned_localized(body, (unsigned)sec, 2, sym);
      wb_put(body, ' ');
      wb_str(body, jc_cldr_ampm(locale, h >= 12 ? 1 : 0));
      return 1;
    case 'D':
      append_unsigned_localized(body, (unsigned long long)mo, 2, sym);
      wb_put(body, '/');
      append_unsigned_localized(body, (unsigned long long)d, 2, sym);
      wb_put(body, '/');
      append_unsigned_localized(body, (unsigned long long)((y >= 0 ? y : -y) % 100), 2, sym);
      return 1;
    case 'F':
      append_unsigned_localized(body, (unsigned long long)(y >= 0 ? y : -y), 4, sym);
      wb_put(body, '-');
      append_unsigned_localized(body, (unsigned long long)mo, 2, sym);
      wb_put(body, '-');
      append_unsigned_localized(body, (unsigned long long)d, 2, sym);
      return 1;
    case 'c':
      wb_str(body, jc_cldr_weekday_name(locale, wday, 1));
      wb_put(body, ' ');
      wb_str(body, jc_cldr_month_name(locale, mo - 1, 1));
      wb_put(body, ' ');
      append_unsigned_localized(body, (unsigned long long)d, 2, sym);
      wb_put(body, ' ');
      append_unsigned_localized(body, (unsigned)h, 2, sym);
      wb_put(body, ':');
      append_unsigned_localized(body, (unsigned)mi, 2, sym);
      wb_put(body, ':');
      append_unsigned_localized(body, (unsigned)sec, 2, sym);
      wb_put(body, ' ');
      wb_utf8(body, di->abbr);
      wb_put(body, ' ');
      append_unsigned_localized(body, (unsigned long long)(y >= 0 ? y : -y), 4, sym);
      return 1;
    default:
      return 0;
  }
}

static int write_date_fields(WBuf *body, int64_t millis, int64_t zone, int64_t locale,
                             char suffix, const FmtSym *sym) {
  DateInfo di;
  memset(&di, 0, sizeof di);
  di.has_date = di.has_time = di.has_zone = di.has_epoch = 1;
  di.millis = millis;
  int64_t zid_obj = jc_timezone_getID(zone);
  char *id = fmt_str_ascii(zid_obj);
  snprintf(di.id, sizeof di.id, "%s", id ? id : "UTC");
  int isdst = 0, dst = 0;
  int32_t off = 0;
  jc_tz_civil_from_millis(millis, di.id, &di.y, &di.mo, &di.d, &di.h, &di.mi,
                          &di.sec, &di.ms, &di.wday, &di.yday, &isdst, &off, &dst);
  di.nano = di.ms * 1000000;
  di.off = off;
  jc_tz_abbr_for_id(di.id, millis, di.abbr, sizeof di.abbr);
  return write_date_info(body, &di, locale, suffix, sym);
}

static int temporal_info(int64_t arg, DateInfo *di) {
  const char *n = fmt_class_name(arg);
  memset(di, 0, sizeof *di);
  if (strcmp(n, "java/time/LocalDate") == 0) {
    di->has_date = 1;
    di->y = jc_localdate_getYear(arg);
    di->mo = jc_localdate_getMonthValue(arg);
    di->d = jc_localdate_getDayOfMonth(arg);
    di->yday = jc_localdate_getDayOfYear(arg);
    di->wday = (jc_localdate_getDayOfWeek(arg) + 1) % 7;
    return 1;
  }
  if (strcmp(n, "java/time/LocalTime") == 0) {
    di->has_time = 1;
    di->has_subsec = 1;
    di->h = jc_localtime_getHour(arg);
    di->mi = jc_localtime_getMinute(arg);
    di->sec = jc_localtime_getSecond(arg);
    di->nano = jc_localtime_getNano(arg);
    di->ms = di->nano / 1000000;
    return 1;
  }
  if (strcmp(n, "java/time/LocalDateTime") == 0) {
    di->has_date = di->has_time = di->has_subsec = 1;
    int64_t date = jc_localdatetime_toLocalDate(arg);
    di->y = jc_localdate_getYear(date);
    di->mo = jc_localdate_getMonthValue(date);
    di->d = jc_localdate_getDayOfMonth(date);
    di->yday = jc_localdate_getDayOfYear(date);
    di->wday = (jc_localdatetime_getDayOfWeek(arg) + 1) % 7;
    di->h = jc_localdatetime_getHour(arg);
    di->mi = jc_localdatetime_getMinute(arg);
    di->sec = jc_localdatetime_getSecond(arg);
    di->nano = jc_localdatetime_getNano(arg);
    di->ms = di->nano / 1000000;
    return 1;
  }
  if (strcmp(n, "java/time/ZonedDateTime") == 0) {
    di->has_date = di->has_time = di->has_zone = di->has_epoch = di->has_subsec = 1;
    int64_t date = jc_zoned_to_local_date(arg);
    int64_t time = jc_zoned_to_local_time(arg);
    di->y = jc_localdate_getYear(date);
    di->mo = jc_localdate_getMonthValue(date);
    di->d = jc_localdate_getDayOfMonth(date);
    di->yday = jc_localdate_getDayOfYear(date);
    di->wday = (jc_localdate_getDayOfWeek(date) + 1) % 7;
    di->h = jc_localtime_getHour(time);
    di->mi = jc_localtime_getMinute(time);
    di->sec = jc_localtime_getSecond(time);
    di->nano = jc_localtime_getNano(time);
    di->ms = di->nano / 1000000;
    int64_t offobj = jc_zoned_get_offset(arg);
    di->off = jc_zone_get_offset(offobj);
    int64_t epochSec = jc_zoned_to_epoch_second(arg);
    di->millis = (long long)epochSec * 1000 + di->ms;
    int64_t zone = jc_zoned_get_zone(arg);
    int64_t idobj = jc_zone_get_id(zone);
    char *id = fmt_str_ascii(idobj);
    snprintf(di->id, sizeof di->id, "%s", id ? id : "UTC");
    char zbuf[32];
    int32_t o = di->off;
    char sign = o < 0 ? '-' : '+';
    if (o < 0) o = -o;
    snprintf(zbuf, sizeof zbuf, "GMT%c%02d:%02d", sign, o / 3600, (o % 3600) / 60);
    const char *ab = zbuf;
    if (strcmp(di->id, "UTC") == 0 || strcmp(di->id, "Z") == 0) ab = "UTC";
    snprintf(di->abbr, sizeof di->abbr, "%s", ab);
    return 1;
  }
  if (strcmp(n, "java/time/Instant") == 0) {
    di->has_epoch = 1;
    di->has_subsec = 1;
    long long sec = jc_instant_getEpochSecond(arg);
    di->nano = jc_instant_getNano(arg);
    di->ms = di->nano / 1000000;
    di->millis = sec * 1000 + di->ms;
    return 1;
  }
  return 0;
}

static int date_suffix_valid(char c) {
  return strchr("HIklMSLNpzZsQBbhAaCYyjmdeRTrDFc", c) != NULL;
}

/* ---------------------------------------------------------- core formatting */

static void format_core(int64_t formatter, int64_t out, int64_t loc, int64_t fmt, int64_t args) {
  if (fmt == 0) fmt_throw_npe();
  if (loc == 0) loc = jc_locale_getDefault();
  jc_string *f = (jc_string *)(intptr_t)fmt;
  jc_array *argv = args == 0 ? NULL : (jc_array *)(intptr_t)args;
  int64_t *vals = argv == NULL ? NULL : (int64_t *)argv->data;
  int32_t argc = argv == NULL ? 0 : argv->length;
  FmtSym sym;
  fmt_symbols(loc, &sym);

  JcUtilFormatter *base_st = *(JcUtilFormatter **)((char *)(intptr_t)formatter + 8);
  int32_t ordinary_index = 0;
  int32_t last_used = -1;
  int32_t i = 0;
  while (i < f->length) {
    uint16_t ch = f->chars[i];
    if (ch != '%') {
      WBuf lit;
      wb_init(&lit);
      int32_t start = i;
      while (i < f->length && f->chars[i] != '%') i++;
      for (int32_t k = start; k < i; k++) wb_put(&lit, f->chars[k]);
      formatter_emit(base_st, &lit);
      continue;
    }
    int32_t spec_start = i;
    i++; /* skip % */
    if (i >= f->length) {
      fmt_throw_unknown("%");
    }
    /* optional explicit argument index digits$ */
    int32_t arg_index = -1;
    int has_explicit = 0;
    if (f->chars[i] >= '0' && f->chars[i] <= '9') {
      int32_t j = i;
      long long idx = 0;
      int overflow = 0;
      while (j < f->length && f->chars[j] >= '0' && f->chars[j] <= '9') {
        idx = idx * 10 + (f->chars[j] - '0');
        if (idx > INT_MAX) { overflow = 1; idx = INT_MAX; }
        j++;
      }
      if (j < f->length && f->chars[j] == '$') {
        has_explicit = 1;
        if (overflow || idx < 1) {
          char msg[96];
          snprintf(msg, sizeof msg, "Illegal format argument index = %lld", idx);
          fmt_throw("java/util/IllegalFormatArgumentIndexException", msg);
        }
        arg_index = (int32_t)idx - 1;
        i = j + 1;
      }
    }
    SpecFlags sf;
    parse_flags(f, &i, &sf, NULL, 0);
    int width = 0;
    int width_overflow = 0;
    while (i < f->length && f->chars[i] >= '0' && f->chars[i] <= '9') {
      int digit = f->chars[i] - '0';
      if (!width_overflow) {
        if (width > (INT_MAX - digit) / 10) width_overflow = 1;
        else width = width * 10 + digit;
      }
      i++;
    }
    if (width_overflow) fmt_throw_width(INT_MIN);
    int precision = -1;
    if (i < f->length && f->chars[i] == '.') {
      int32_t j = i + 1;
      if (j < f->length && f->chars[j] >= '0' && f->chars[j] <= '9') {
        precision = 0;
        int prec_overflow = 0;
        while (j < f->length && f->chars[j] >= '0' && f->chars[j] <= '9') {
          int digit = f->chars[j] - '0';
          if (!prec_overflow) {
            if (precision > (INT_MAX - digit) / 10) prec_overflow = 1;
            else precision = precision * 10 + digit;
          }
          j++;
        }
        if (prec_overflow) fmt_throw_precision(INT_MIN);
        i = j;
      }
      /* if no digit follows '.', leave it as the conversion character */
    }
    sf.precision = precision;
    if (i >= f->length) fmt_throw_unknown("%");
    char conv = (char)f->chars[i];
    i++;
    char suffix = 0;
    if (conv == 't' || conv == 'T') {
      if (i >= f->length) {
        char bad[4] = {conv, 0, 0, 0};
        fmt_throw_unknown(bad);
      }
      suffix = (char)f->chars[i];
      i++;
      if (!date_suffix_valid(suffix)) {
        char bad[4] = {conv, suffix, 0, 0};
        fmt_throw_unknown(bad);
      }
    }
    int spec_end = i;
    /* specifier text for missing-arg/width errors */
    char specbuf[160];
    int32_t sn = spec_end - spec_start;
    if (sn > (int32_t)sizeof(specbuf) - 1) sn = (int32_t)sizeof(specbuf) - 1;
    for (int32_t k = 0; k < sn; k++) {
      uint16_t c = f->chars[spec_start + k];
      specbuf[k] = c < 128 ? (char)c : '?';
    }
    specbuf[sn] = '\0';

    /* Validate the conversion before resolving a possibly missing argument. */
    if (conv != '%' && conv != 'n' && conv != 't' && conv != 'T' &&
        !strchr("bBsShHcCdioxXfFeEgGaA", conv)) {
      fmt_throw_unknown((char[]){conv, 0});
    }
    /* Resolve argument index for consuming conversions. */
    int consumes = 1;
    if (conv == '%' || conv == 'n') consumes = 0;

    if (consumes) {
      validate_conversion(conv, suffix, &sf, width, precision, specbuf);
    }

    int32_t idx = -1;
    if (consumes) {
      if (sf.prev) {
        if (last_used < 0) fmt_throw_missing_arg(specbuf);
        idx = last_used;
      } else if (has_explicit) {
        idx = arg_index;
      } else {
        idx = ordinary_index++;
      }
      if (idx < 0 || idx >= argc) {
        if (idx < 0) fmt_throw_unknown("%");
        fmt_throw_missing_arg(specbuf);
      }
      last_used = idx;
    }

    /* No-arg conversions. */
    if (conv == 'n') {
      if (sf.left || sf.zero || sf.plus || sf.space || sf.alt || sf.comma || sf.paren || sf.prev) {
        if (sf.zero) {
          char msg[64];
          snprintf(msg, sizeof msg, "Flags = '0'");
          fmt_throw("java/util/IllegalFormatFlagsException", msg);
        }
        throw_flag_mismatch(&sf, (char)tolower((unsigned char)conv), NULL);
      }
      if (width > 0) fmt_throw_width(width);
      if (precision >= 0) fmt_throw_precision(precision);
      JcUtilFormatter *st = *(JcUtilFormatter **)((char *)(intptr_t)formatter + 8);
      formatter_emit_ascii(st, "\n");
      continue;
    }
    if (conv == '%') {
      if (precision >= 0) fmt_throw_precision(precision);
      if (sf.zero || sf.plus || sf.space || sf.alt || sf.comma || sf.paren || sf.prev) {
        char fbuf[16], full[64];
        flag_string((sf.left ? FL_LEFT : 0) | (sf.zero ? FL_ZERO : 0) |
                        (sf.plus ? FL_PLUS : 0) | (sf.space ? FL_SPACE : 0) |
                        (sf.alt ? FL_ALT : 0) | (sf.comma ? FL_COMMA : 0) |
                        (sf.paren ? FL_PAREN : 0) | (sf.prev ? FL_PREV : 0),
                    fbuf, sizeof fbuf);
        snprintf(full, sizeof full, "Flags = '%s'", fbuf);
        fmt_throw("java/util/IllegalFormatFlagsException", full);
      }
      WBuf outb;
      wb_init(&outb);
      WBuf body;
      wb_init(&body);
      wb_put(&body, '%');
      emit_simple(&outb, &body, width, sf.left);
      formatter_emit(base_st, &outb);
      continue;
    }

    int64_t arg = vals[idx];
    WBuf outb;
    wb_init(&outb);

    if (arg_is_null(arg)) {
      /* Java prints "null" for null arguments of every conversion except b/B. */
      if ((conv == 's' || conv == 'S') && sf.alt) throw_flag_mismatch(&sf, (char)tolower((unsigned char)conv), NULL);
      WBuf body;
      wb_init(&body);
      wb_ascii(&body, (conv == 'b' || conv == 'B') ? "false" : "null");
      if (precision >= 0 && precision < body.len) body.len = precision;
      if (conv == 'S' || conv == 'B' || conv == 'H' || conv == 'C' || conv == 'T') {
        int64_t s = jc_str_toUpperCase_locale(wb_to_string(&body), loc);
        body.len = 0;
        wb_str(&body, s);
      }
      emit_simple(&outb, &body, width, sf.left);
      formatter_emit(base_st, &outb);
      continue;
    }

    if (conv == 'b' || conv == 'B') {
      if (!spec_flags_allowed((sf.left ? FL_LEFT : 0) | (sf.zero ? FL_ZERO : 0) |
                                  (sf.plus ? FL_PLUS : 0) | (sf.space ? FL_SPACE : 0) |
                                  (sf.alt ? FL_ALT : 0) | (sf.comma ? FL_COMMA : 0) |
                                  (sf.paren ? FL_PAREN : 0) | (sf.prev ? FL_PREV : 0),
                              FL_LEFT | FL_PREV)) {
        throw_flag_mismatch(&sf, (char)tolower((unsigned char)conv), NULL);
      }
      int val = 1;
      if (arg_is_class(arg, "java/lang/Boolean")) val = jc_unbox(arg) != 0;
      WBuf body;
      wb_init(&body);
      wb_ascii(&body, val ? "true" : "false");
      if (precision >= 0 && precision < body.len) body.len = precision;
      if (conv == 'B') {
        int64_t s = jc_str_toUpperCase_locale(wb_to_string(&body), loc);
        body.len = 0;
        wb_str(&body, s);
      }
      emit_simple(&outb, &body, width, sf.left);
      formatter_emit(base_st, &outb);
      continue;
    }

    if (conv == 'h' || conv == 'H') {
      if (!spec_flags_allowed((sf.left ? FL_LEFT : 0) | (sf.zero ? FL_ZERO : 0) |
                                  (sf.plus ? FL_PLUS : 0) | (sf.space ? FL_SPACE : 0) |
                                  (sf.alt ? FL_ALT : 0) | (sf.comma ? FL_COMMA : 0) |
                                  (sf.paren ? FL_PAREN : 0) | (sf.prev ? FL_PREV : 0),
                              FL_LEFT | FL_PREV)) {
        throw_flag_mismatch(&sf, (char)tolower((unsigned char)conv), NULL);
      }
      unsigned int h = (unsigned int)jc_obj_hashCode(arg);
      char hb[32];
      snprintf(hb, sizeof hb, "%x", h);
      WBuf body;
      wb_init(&body);
      wb_ascii(&body, hb);
      if (precision >= 0 && precision < body.len) body.len = precision;
      if (conv == 'H') {
        int64_t s = jc_str_toUpperCase_locale(wb_to_string(&body), loc);
        body.len = 0;
        wb_str(&body, s);
      }
      emit_simple(&outb, &body, width, sf.left);
      formatter_emit(base_st, &outb);
      continue;
    }

    if (conv == 's' || conv == 'S') {
      int is_fmt = is_formattable(arg);
      int flagsbits = (sf.left ? FL_LEFT : 0) | (sf.zero ? FL_ZERO : 0) |
                      (sf.plus ? FL_PLUS : 0) | (sf.space ? FL_SPACE : 0) |
                      (sf.alt ? FL_ALT : 0) | (sf.comma ? FL_COMMA : 0) |
                      (sf.paren ? FL_PAREN : 0) | (sf.prev ? FL_PREV : 0);
      int allowed = FL_LEFT | FL_PREV | (is_fmt ? FL_ALT : 0);
      if (!spec_flags_allowed(flagsbits, allowed)) throw_flag_mismatch(&sf, (char)tolower((unsigned char)conv), NULL);
      if (is_fmt) {
        int fflags = (sf.left ? 1 : 0) | ((conv == 'S') ? 2 : 0) | (sf.alt ? 4 : 0);
        int fwidth = width > 0 ? width : -1;
        int fprec = precision >= 0 ? precision : -1;
        call_formattable(formatter, arg, fflags, fwidth, fprec);
        continue;
      }
      int64_t s = jc_obj_toString(arg);
      jc_string *str = (jc_string *)(intptr_t)s;
      int32_t n = str->length;
      if (precision >= 0 && precision < n) n = precision;
      if (n != str->length) s = jc_str_substring(s, 0, n);
      if (conv == 'S') s = jc_str_toUpperCase_locale(s, loc);
      WBuf body;
      wb_init(&body);
      wb_str(&body, s);
      emit_simple(&outb, &body, width, sf.left);
      formatter_emit(base_st, &outb);
      continue;
    }

    if (conv == 'c' || conv == 'C') {
      if (!spec_flags_allowed((sf.left ? FL_LEFT : 0) | (sf.zero ? FL_ZERO : 0) |
                                  (sf.plus ? FL_PLUS : 0) | (sf.space ? FL_SPACE : 0) |
                                  (sf.alt ? FL_ALT : 0) | (sf.comma ? FL_COMMA : 0) |
                                  (sf.paren ? FL_PAREN : 0) | (sf.prev ? FL_PREV : 0),
                              FL_LEFT | FL_PREV)) {
        throw_flag_mismatch(&sf, (char)tolower((unsigned char)conv), NULL);
      }
      if (precision >= 0) fmt_throw_precision(precision);
      const char *n = fmt_class_name(arg);
      int32_t cp = 0;
      if (strcmp(n, "java/lang/Character") == 0 || strcmp(n, "java/lang/Byte") == 0 ||
          strcmp(n, "java/lang/Short") == 0 || strcmp(n, "java/lang/Integer") == 0) {
        cp = (int32_t)jc_unbox(arg);
        if (strcmp(n, "java/lang/Character") == 0) cp &= 0xFFFF;
        if (strcmp(n, "java/lang/Byte") == 0) cp = (int32_t)(int8_t)cp;
        if (strcmp(n, "java/lang/Short") == 0) cp = (int32_t)(int16_t)cp;
      } else {
        fmt_throw_conversion((char)tolower((unsigned char)conv), arg);
      }
      if (!code_point_valid(cp)) fmt_throw_codepoint(cp);
      WBuf body;
      wb_init(&body);
      if (conv == 'C') {
        if (cp <= 0xFFFF) {
          int32_t uc = jc_char_toUpperCase(cp);
          wb_put_cp(&body, uc);
        } else {
          WBuf tmp;
          wb_init(&tmp);
          wb_put_cp(&tmp, cp);
          int64_t s = jc_str_toUpperCase_locale(wb_to_string(&tmp), loc);
          wb_str(&body, s);
        }
      } else {
        wb_put_cp(&body, cp);
      }
      emit_simple(&outb, &body, width, sf.left);
      formatter_emit(base_st, &outb);
      continue;
    }

    if (conv == 'd' || conv == 'i' || conv == 'o' || conv == 'x' || conv == 'X') {
      int is_dec = conv == 'd' || conv == 'i';
      int flagsbits = (sf.left ? FL_LEFT : 0) | (sf.zero ? FL_ZERO : 0) |
                      (sf.plus ? FL_PLUS : 0) | (sf.space ? FL_SPACE : 0) |
                      (sf.alt ? FL_ALT : 0) | (sf.comma ? FL_COMMA : 0) |
                      (sf.paren ? FL_PAREN : 0) | (sf.prev ? FL_PREV : 0);
      int allowed = is_dec ? (FL_LEFT | FL_ZERO | FL_PLUS | FL_SPACE | FL_COMMA | FL_PAREN | FL_PREV)
                           : (FL_LEFT | FL_ZERO | FL_ALT | FL_PREV);
      if (!spec_flags_allowed(flagsbits, allowed)) throw_flag_mismatch(&sf, (char)tolower((unsigned char)conv), NULL);
      if (precision >= 0) fmt_throw_precision(precision);
      if (sf.zero && width == 0) fmt_throw_missing_width(specbuf);
      if (!arg_is_integral(arg)) fmt_throw_conversion((char)tolower((unsigned char)conv), arg);
      WBuf body;
      wb_init(&body);
      int neg = 0;
      if (is_dec) {
        if (arg_is_class(arg, "java/math/BigInteger")) {
          int64_t s = jc_bigint_toString(arg);
          char *cs = fmt_str_ascii(s);
          const char *mag = cs;
          if (cs[0] == '-') { neg = 1; mag = cs + 1; }
          format_integer_digits(&body, mag, sf.comma, 1, &sym);
        } else {
          int64_t v = jc_unbox(arg);
          neg = v < 0;
          unsigned long long mag = neg ? (unsigned long long)(-(v + 1)) + 1ULL : (unsigned long long)v;
          char mb[32];
          snprintf(mb, sizeof mb, "%llu", mag);
          format_integer_digits(&body, mb, sf.comma, 1, &sym);
        }
        const char *sign = neg ? (sf.paren ? "(" : "-") : (sf.plus ? "+" : (sf.space ? " " : ""));
        const char *suffix = neg && sf.paren ? ")" : "";
        emit_numeric(&outb, &body, sign, "", suffix, width, sf.left, sf.zero, 1, &sym);
      } else {
        int base = conv == 'o' ? 8 : 16;
        int upper = conv == 'X';
        const char *prefix = "";
        const char *sign = "";
        if (arg_is_class(arg, "java/math/BigInteger")) {
          int64_t s = jc_bigint_toString_radix(arg, base);
          char *cs = fmt_str_ascii(s);
          const char *mag = cs;
          if (cs[0] == '-') { sign = "-"; mag = cs + 1; }
          if (upper) {
            int n = (int)strlen(mag);
            for (int k = 0; k < n; k++)
              if (mag[k] >= 'a' && mag[k] <= 'f') ((char *)mag)[k] = (char)(mag[k] - 'a' + 'A');
          }
          if (sf.alt) prefix = base == 16 ? (upper ? "0X" : "0x") : "0";
          wb_ascii(&body, mag);
          emit_numeric(&outb, &body, sign, prefix, "", width, sf.left, sf.zero, 0, &sym);
        } else {
          int64_t v = jc_unbox(arg);
          uint64_t u;
          const char *n = fmt_class_name(arg);
          if (strcmp(n, "java/lang/Byte") == 0) u = (uint64_t)(uint8_t)v;
          else if (strcmp(n, "java/lang/Short") == 0) u = (uint64_t)(uint16_t)v;
          else if (strcmp(n, "java/lang/Integer") == 0) u = (uint64_t)(uint32_t)v;
          else u = (uint64_t)v;
          if (sf.alt) prefix = base == 16 ? (upper ? "0X" : "0x") : "0";
          format_u64_base(&body, u, base, upper);
          emit_numeric(&outb, &body, "", prefix, "", width, sf.left, sf.zero, 0, &sym);
        }
      }
      formatter_emit(base_st, &outb);
      continue;
    }

    if (conv == 'f' || conv == 'F' || conv == 'e' || conv == 'E' || conv == 'g' || conv == 'G' ||
        conv == 'a' || conv == 'A') {
      int flagsbits = (sf.left ? FL_LEFT : 0) | (sf.zero ? FL_ZERO : 0) |
                      (sf.plus ? FL_PLUS : 0) | (sf.space ? FL_SPACE : 0) |
                      (sf.alt ? FL_ALT : 0) | (sf.comma ? FL_COMMA : 0) |
                      (sf.paren ? FL_PAREN : 0) | (sf.prev ? FL_PREV : 0);
      int allowed = 0;
      if (conv == 'f' || conv == 'F')
        allowed = FL_LEFT | FL_ZERO | FL_PLUS | FL_SPACE | FL_ALT | FL_COMMA | FL_PAREN | FL_PREV;
      else if (conv == 'e' || conv == 'E')
        allowed = FL_LEFT | FL_ZERO | FL_PLUS | FL_SPACE | FL_ALT | FL_PAREN | FL_PREV;
      else if (conv == 'g' || conv == 'G')
        allowed = FL_LEFT | FL_ZERO | FL_PLUS | FL_SPACE | FL_COMMA | FL_PAREN | FL_PREV;
      else
        allowed = FL_LEFT | FL_ZERO | FL_PLUS | FL_SPACE | FL_ALT | FL_PREV;
      if (!spec_flags_allowed(flagsbits, allowed)) throw_flag_mismatch(&sf, (char)tolower((unsigned char)conv), NULL);
      if (sf.zero && width == 0) fmt_throw_missing_width(specbuf);
      if (!arg_is_float(arg) && !arg_is_bigdec(arg)) fmt_throw_conversion((char)tolower((unsigned char)conv), arg);
      format_float_arg(&outb, arg, conv, &sf, width, precision, &sym);
      formatter_emit(base_st, &outb);
      continue;
    }

    if (conv == 't' || conv == 'T') {
      int flagsbits = (sf.left ? FL_LEFT : 0) | (sf.zero ? FL_ZERO : 0) |
                      (sf.plus ? FL_PLUS : 0) | (sf.space ? FL_SPACE : 0) |
                      (sf.alt ? FL_ALT : 0) | (sf.comma ? FL_COMMA : 0) |
                      (sf.paren ? FL_PAREN : 0) | (sf.prev ? FL_PREV : 0);
      if (!spec_flags_allowed(flagsbits, FL_LEFT | FL_PREV)) throw_flag_mismatch(&sf, suffix, NULL);
      if (precision >= 0) fmt_throw_precision(precision);
      WBuf body;
      wb_init(&body);
      const char *cn = fmt_class_name(arg);
      DateInfo tinfo;
      int has_tinfo = temporal_info(arg, &tinfo);
      if (has_tinfo) {
        int need = date_suffix_need(suffix);
        int have = (tinfo.has_date ? 1 : 0) | (tinfo.has_time ? 2 : 0) |
                   (tinfo.has_zone ? 4 : 0) | (tinfo.has_epoch ? 8 : 0) |
                   (tinfo.has_subsec ? 16 : 0);
        if ((need & ~have) != 0) {
          char missing = suffix;
          if (suffix == 'c') {
            if (!tinfo.has_date) missing = 'a';
            else if (!tinfo.has_time) missing = 'H';
            else if (!tinfo.has_zone) missing = 'Z';
          } else if (suffix == 'T' || suffix == 'R') {
            missing = 'H';
          } else if (suffix == 'r') {
            missing = 'I';
          } else if (suffix == 'D') {
            missing = 'm';
          } else if (suffix == 'F') {
            missing = 'Y';
          }
          fmt_throw_conversion(missing, arg);
        }
        if (!write_date_info(&body, &tinfo, loc, suffix, &sym)) {
          char bad[4] = {conv, suffix, 0};
          fmt_throw_unknown(bad);
        }
      } else {
        int64_t millis = 0;
        int64_t zone = jc_timezone_getDefault();
        if (strcmp(cn, "java/lang/Long") == 0) {
          millis = jc_unbox(arg);
        } else if (fmt_class_is(arg, "java/util/Date")) {
          millis = jc_date_getTime(arg);
        } else if (fmt_class_is(arg, "java/util/Calendar")) {
          millis = jc_calendar_getTimeInMillis(arg);
          zone = jc_calendar_getTimeZone(arg);
        } else {
          fmt_throw_conversion(suffix, arg);
        }
        if (!write_date_fields(&body, millis, zone, loc, suffix, &sym)) {
          char bad[4] = {conv, suffix, 0};
          fmt_throw_unknown(bad);
        }
      }
      if (conv == 'T') {
        int64_t s = jc_str_toUpperCase_locale(wb_to_string(&body), loc);
        body.len = 0;
        wb_str(&body, s);
      }
      emit_simple(&outb, &body, width, sf.left);
      formatter_emit(base_st, &outb);
      continue;
    }

    fmt_throw_unknown((char[]){conv, 0});
  }
}

/* --------------------------------------------------------- Formatter API */

void jc_jfmt_init(int64_t o) {
  JcUtilFormatter *st = jfmt_state(o);
  st->out = jc_sb_new();
  st->locale = jc_locale_getDefault();
  st->closed = 0;
}

void jc_jfmt_init_out(int64_t o, int64_t out) {
  if (out == 0) out = jc_sb_new();
  JcUtilFormatter *st = jfmt_state(o);
  st->out = out;
  st->locale = jc_locale_getDefault();
  st->closed = 0;
}

void jc_jfmt_init_locale(int64_t o, int64_t loc) {
  if (loc == 0) fmt_throw_npe();
  JcUtilFormatter *st = jfmt_state(o);
  st->out = jc_sb_new();
  st->locale = loc;
  st->closed = 0;
}

void jc_jfmt_init_out_locale(int64_t o, int64_t out, int64_t loc) {
  if (loc == 0) fmt_throw_npe();
  if (out == 0) out = jc_sb_new();
  JcUtilFormatter *st = jfmt_state(o);
  st->out = out;
  st->locale = loc;
  st->closed = 0;
}

static int64_t new_file_writer(void) {
  jc_class *k = jc_class_for_name("java/io/FileWriter");
  if (k == NULL) jc_throw_null();
  return (int64_t)(intptr_t)jc_alloc(k);
}

static int64_t new_output_writer(void) {
  jc_class *k = jc_class_for_name("java/io/OutputStreamWriter");
  if (k == NULL) jc_throw_null();
  return (int64_t)(intptr_t)jc_alloc(k);
}

static void set_formatter_out(int64_t o, int64_t out, int64_t loc) {
  if (loc == 0) fmt_throw_npe();
  JcUtilFormatter *st = jfmt_state(o);
  st->out = out;
  st->locale = loc;
  st->closed = 0;
}

void jc_jfmt_init_file(int64_t o, int64_t path) {
  if (path == 0) fmt_throw_npe();
  int64_t w = new_file_writer();
  jc_writer_file_init(w, path, 0);
  set_formatter_out(o, w, jc_locale_getDefault());
}

void jc_jfmt_init_file_name(int64_t o, int64_t path, int64_t csn) {
  if (path == 0 || csn == 0) fmt_throw_npe();
  int64_t w = new_file_writer();
  jc_writer_file_init_name(w, path, 0, csn);
  set_formatter_out(o, w, jc_locale_getDefault());
}

void jc_jfmt_init_file_name_locale(int64_t o, int64_t path, int64_t csn, int64_t loc) {
  if (path == 0 || csn == 0 || loc == 0) fmt_throw_npe();
  int64_t w = new_file_writer();
  jc_writer_file_init_name(w, path, 0, csn);
  set_formatter_out(o, w, loc);
}

void jc_jfmt_init_file_obj(int64_t o, int64_t file) {
  if (file == 0) fmt_throw_npe();
  int64_t w = new_file_writer();
  jc_writer_file_init_obj(w, file, 0);
  set_formatter_out(o, w, jc_locale_getDefault());
}

void jc_jfmt_init_file_obj_name(int64_t o, int64_t file, int64_t csn) {
  if (file == 0 || csn == 0) fmt_throw_npe();
  int64_t w = new_file_writer();
  jc_writer_file_init_name(w, jc_file_getPath(file), 0, csn);
  set_formatter_out(o, w, jc_locale_getDefault());
}

void jc_jfmt_init_file_obj_name_locale(int64_t o, int64_t file, int64_t csn, int64_t loc) {
  if (file == 0 || csn == 0 || loc == 0) fmt_throw_npe();
  int64_t w = new_file_writer();
  jc_writer_file_init_name(w, jc_file_getPath(file), 0, csn);
  set_formatter_out(o, w, loc);
}

void jc_jfmt_init_file_cs_locale(int64_t o, int64_t path, int64_t cs, int64_t loc) {
  if (path == 0 || cs == 0 || loc == 0) fmt_throw_npe();
  int64_t w = new_file_writer();
  jc_writer_file_init_cs(w, path, cs, 0);
  set_formatter_out(o, w, loc);
}

void jc_jfmt_init_file_obj_cs_locale(int64_t o, int64_t file, int64_t cs, int64_t loc) {
  if (file == 0 || cs == 0 || loc == 0) fmt_throw_npe();
  int64_t w = new_file_writer();
  jc_writer_file_init_obj_cs(w, file, cs, 0);
  set_formatter_out(o, w, loc);
}

void jc_jfmt_init_stream(int64_t o, int64_t stream) {
  if (stream == 0) fmt_throw_npe();
  int64_t w = new_output_writer();
  jc_writer_stream_init(w, stream);
  set_formatter_out(o, w, jc_locale_getDefault());
}

void jc_jfmt_init_stream_name(int64_t o, int64_t stream, int64_t csn) {
  if (stream == 0 || csn == 0) fmt_throw_npe();
  int64_t w = new_output_writer();
  jc_writer_stream_init_name(w, stream, csn);
  set_formatter_out(o, w, jc_locale_getDefault());
}

void jc_jfmt_init_stream_name_locale(int64_t o, int64_t stream, int64_t csn, int64_t loc) {
  if (stream == 0 || csn == 0 || loc == 0) fmt_throw_npe();
  int64_t w = new_output_writer();
  jc_writer_stream_init_name(w, stream, csn);
  set_formatter_out(o, w, loc);
}

void jc_jfmt_init_stream_cs_locale(int64_t o, int64_t stream, int64_t cs, int64_t loc) {
  if (stream == 0 || cs == 0 || loc == 0) fmt_throw_npe();
  int64_t w = new_output_writer();
  jc_writer_stream_init_cs(w, stream, cs);
  set_formatter_out(o, w, loc);
}

int64_t jc_jfmt_locale(int64_t o) { return jfmt_state(o)->locale; }
int64_t jc_jfmt_out(int64_t o) { return jfmt_state(o)->out; }
int64_t jc_jfmt_toString(int64_t o) {
  JcUtilFormatter *st = jfmt_state(o);
  return jc_obj_toString(st->out);
}
int64_t jc_jfmt_ioException(int64_t o) { return jfmt_state(o)->io_exc; }

void jc_jfmt_flush(int64_t o) {
  JcUtilFormatter *st = jfmt_state(o);
  jfmt_ensure_open(st);
  if (is_writer_like(st->out)) {
    jc_writer_flush(st->out);
    return;
  }
  jc_class *iface = jc_class_for_name("java/io/Flushable");
  if (iface != NULL && st->out != 0) {
    void *fn = jc_itab_lookup_opt(jc_class_of(st->out), iface, "flush", "()V");
    if (fn != NULL) ((void (*)(int64_t))fn)(st->out);
  }
}

void jc_jfmt_close(int64_t o) {
  JcUtilFormatter *st = jfmt_state(o);
  jfmt_ensure_open(st);
  st->closed = 1;
  if (st->out != 0) writer_like_close(st->out);
}

void jc_jfmt_format(int64_t o, int64_t fmt, int64_t args) {
  JcUtilFormatter *st = jfmt_state(o);
  jfmt_ensure_open(st);
  format_core(o, st->out, st->locale, fmt, args);
}

void jc_jfmt_format_locale(int64_t o, int64_t loc, int64_t fmt, int64_t args) {
  JcUtilFormatter *st = jfmt_state(o);
  jfmt_ensure_open(st);
  if (loc == 0) loc = jc_locale_getDefault();
  format_core(o, st->out, loc, fmt, args);
}

int64_t jc_fmt_to_string(int64_t loc, int64_t fmt, int64_t args) {
  if (loc == 0) loc = jc_locale_getDefault();
  int64_t f = alloc_formatter(jc_sb_new(), loc);
  jc_jfmt_format(f, fmt, args);
  JcUtilFormatter *st = jfmt_state(f);
  return jc_obj_toString(st->out);
}
