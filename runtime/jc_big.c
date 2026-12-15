/* Minimal BigInteger/BigDecimal: decimal digit strings, enough for JSON and
   similar libraries (parse, bitLength, int/long/double conversion, compare). */
#include "jc.h"
#include "jc_big.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  int sign; /* -1, 0, 1 */
  int n;
  unsigned char *d; /* most significant first */
} JcBig;

typedef struct {
  JcBig *m;
  int scale; /* value = m * 10^-scale */
} JcBigDec;

static JcBig *big_new(int sign, unsigned char *d, int n) {
  JcBig *b = (JcBig *)GC_MALLOC(sizeof(JcBig));
  int lead = 0;
  while (lead < n - 1 && d[lead] == 0) lead++;
  b->n = n - lead;
  b->d = (unsigned char *)GC_MALLOC((size_t)b->n);
  memcpy(b->d, d + lead, (size_t)b->n);
  b->sign = sign;
  for (int i = 0; i < b->n; i++) {
    if (b->d[i] != 0) {
      b->sign = sign;
      return b;
    }
  }
  b->sign = 0;
  return b;
}

static JcBig *big_from_string(int64_t str) {
  if (str == 0) jc_throw_null();
  jc_string *s = (jc_string *)(intptr_t)str;
  int i = 0, sign = 1;
  if (i < s->length && (s->chars[i] == '+' || s->chars[i] == '-')) {
    if (s->chars[i] == '-') sign = -1;
    i++;
  }
  if (i >= s->length) jc_throw_class(jc_class_for_name("java/lang/NumberFormatException"), "empty");
  unsigned char *d = (unsigned char *)GC_MALLOC((size_t)(s->length - i + 1));
  int n = 0;
  for (; i < s->length; i++) {
    uint32_t c = s->chars[i];
    if (c < '0' || c > '9') jc_throw_class(jc_class_for_name("java/lang/NumberFormatException"), "bad digit");
    d[n++] = (unsigned char)(c - '0');
  }
  return big_new(sign, d, n);
}

static JcBig *big_from_long(int64_t v) {
  uint64_t u = v < 0 ? (uint64_t)(-v) : (uint64_t)v;
  unsigned char d[24];
  int n = 0;
  if (u == 0) d[n++] = 0;
  while (u > 0) {
    d[n++] = (unsigned char)(u % 10);
    u /= 10;
  }
  unsigned char *out = (unsigned char *)GC_MALLOC((size_t)n);
  for (int i = 0; i < n; i++) out[i] = d[n - 1 - i];
  return big_new(v < 0 ? -1 : 1, out, n);
}

static JcBig *big_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(JcBig **)((char *)(intptr_t)o + 8);
}

static JcBigDec *dec_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(JcBigDec **)((char *)(intptr_t)o + 8);
}

static int64_t wrap(int64_t o, JcBig *b) {
  *(void **)((char *)(intptr_t)o + 8) = b;
  return o;
}

static int64_t make_big(JcBig *b) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/math/BigInteger"));
  return wrap((int64_t)(intptr_t)o, b);
}

static int64_t make_dec(JcBigDec *d) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/math/BigDecimal"));
  return wrap((int64_t)(intptr_t)o, (JcBig *)d);
}

void jc_bigint_init(int64_t self, int64_t s) {
  if (self == 0) jc_throw_null();
  *(void **)((char *)(intptr_t)self + 8) = big_from_string(s);
}
int64_t jc_bigint_valueOf(int64_t v) { return make_big(big_from_long(v)); }
int64_t jc_bigint_zero(void) { return make_big(big_from_long(0)); }
int64_t jc_bigint_one(void) { return make_big(big_from_long(1)); }
int64_t jc_bigint_ten(void) { return make_big(big_from_long(10)); }

int32_t jc_bigint_bitLength(int64_t o) {
  JcBig *b = big_of(o);
  if (b->sign == 0) return 0;
  int n = b->n;
  unsigned char *tmp = (unsigned char *)GC_MALLOC((size_t)n);
  memcpy(tmp, b->d, (size_t)n);
  int bits = 0;
  for (;;) {
    int i = 0;
    while (i < n && tmp[i] == 0) i++;
    if (i == n) break;
    int rem = 0;
    for (int j = i; j < n; j++) {
      int cur = rem * 10 + tmp[j];
      tmp[j] = (unsigned char)(cur / 2);
      rem = cur % 2;
    }
    bits++;
  }
  return bits;
}

static uint64_t big_mod64(JcBig *b) {
  uint64_t acc = 0;
  for (int i = 0; i < b->n; i++) acc = acc * 10 + b->d[i];
  return acc;
}

int32_t jc_bigint_intValue(int64_t o) {
  JcBig *b = big_of(o);
  uint64_t v = big_mod64(b);
  if (b->sign < 0) v = (uint64_t)(-(int64_t)v);
  return (int32_t)v;
}

int64_t jc_bigint_longValue(int64_t o) {
  JcBig *b = big_of(o);
  uint64_t v = big_mod64(b);
  if (b->sign < 0) v = (uint64_t)(-(int64_t)v);
  return (int64_t)v;
}

static int64_t big_to_string(JcBig *b) {
  if (b->sign == 0) return jc_string_from_utf8("0", 1);
  char *buf = (char *)GC_MALLOC((size_t)b->n + 2);
  int p = 0;
  if (b->sign < 0) buf[p++] = '-';
  for (int i = 0; i < b->n; i++) buf[p++] = (char)('0' + b->d[i]);
  return jc_string_from_utf8(buf, p);
}

int64_t jc_bigint_toString(int64_t o) { return big_to_string(big_of(o)); }

/* ------------------------------------------------------------ BigDecimal */

void jc_bigdec_init(int64_t self, int64_t str) {
  if (self == 0 || str == 0) jc_throw_null();
  jc_string *s = (jc_string *)(intptr_t)str;
  int i = 0, sign = 1;
  if (i < s->length && (s->chars[i] == '+' || s->chars[i] == '-')) {
    if (s->chars[i] == '-') sign = -1;
    i++;
  }
  unsigned char *d = (unsigned char *)GC_MALLOC((size_t)s->length + 1);
  int n = 0, frac = 0, scale = 0, exp = 0, esign = 1, seenDot = 0, seenDigit = 0;
  for (; i < s->length; i++) {
    uint32_t c = s->chars[i];
    if (c >= '0' && c <= '9') {
      d[n++] = (unsigned char)(c - '0');
      if (seenDot) frac++;
      seenDigit = 1;
    } else if (c == '.' && !seenDot) {
      seenDot = 1;
    } else if (c == 'e' || c == 'E') {
      i++;
      if (i < s->length && (s->chars[i] == '+' || s->chars[i] == '-')) {
        if (s->chars[i] == '-') esign = -1;
        i++;
      }
      for (; i < s->length; i++) {
        uint32_t e = s->chars[i];
        if (e < '0' || e > '9') jc_throw_class(jc_class_for_name("java/lang/NumberFormatException"), "bad exponent");
        exp = exp * 10 + (int)(e - '0');
      }
      break;
    } else {
      jc_throw_class(jc_class_for_name("java/lang/NumberFormatException"), "bad number");
    }
  }
  if (!seenDigit) jc_throw_class(jc_class_for_name("java/lang/NumberFormatException"), "empty");
  scale = frac - esign * exp;
  JcBig *m = big_new(sign, d, n);
  JcBigDec *dec = (JcBigDec *)GC_MALLOC(sizeof(JcBigDec));
  dec->m = m;
  dec->scale = scale;
  *(void **)((char *)(intptr_t)self + 8) = (JcBig *)dec;
}

static int64_t dec_from_long(int64_t v) {
  JcBigDec *d = (JcBigDec *)GC_MALLOC(sizeof(JcBigDec));
  d->m = big_from_long(v);
  d->scale = 0;
  return make_dec(d);
}

int64_t jc_bigdec_zero(void) { return dec_from_long(0); }
int64_t jc_bigdec_one(void) { return dec_from_long(1); }
int64_t jc_bigdec_ten(void) { return dec_from_long(10); }

int64_t jc_bigdec_toString(int64_t o) {
  JcBigDec *d = dec_of(o);
  JcBig *m = d->m;
  if (m->sign == 0) {
    if (d->scale <= 0) return jc_string_from_utf8("0", 1);
    char *z = (char *)GC_MALLOC((size_t)d->scale + 3);
    z[0] = '0';
    z[1] = '.';
    for (int i = 0; i < d->scale; i++) z[2 + i] = '0';
    return jc_string_from_utf8(z, d->scale + 2);
  }
  int n = m->n;
  int adj = -d->scale + (n - 1);
  char buf[1024];
  int p = 0;
  if (m->sign < 0) buf[p++] = '-';
  if (d->scale >= 0 && adj >= -6) {
    if (d->scale == 0) {
      for (int i = 0; i < n; i++) buf[p++] = (char)('0' + m->d[i]);
    } else if (n > d->scale) {
      for (int i = 0; i < n - d->scale; i++) buf[p++] = (char)('0' + m->d[i]);
      buf[p++] = '.';
      for (int i = n - d->scale; i < n; i++) buf[p++] = (char)('0' + m->d[i]);
    } else {
      buf[p++] = '0';
      buf[p++] = '.';
      for (int i = 0; i < d->scale - n; i++) buf[p++] = '0';
      for (int i = 0; i < n; i++) buf[p++] = (char)('0' + m->d[i]);
    }
  } else {
    buf[p++] = (char)('0' + m->d[0]);
    if (n > 1) {
      buf[p++] = '.';
      for (int i = 1; i < n; i++) buf[p++] = (char)('0' + m->d[i]);
    }
    buf[p++] = 'E';
    if (adj >= 0) buf[p++] = '+';
    p += snprintf(buf + p, sizeof buf - (size_t)p, "%d", adj);
  }
  return jc_string_from_utf8(buf, p);
}

static int cmp_digits(const unsigned char *a, int an, const unsigned char *b, int bn) {
  int i = 0, j = 0;
  while (i < an - 1 && a[i] == 0) i++;
  while (j < bn - 1 && b[j] == 0) j++;
  int la = an - i, lb = bn - j;
  if (la != lb) return la < lb ? -1 : 1;
  for (int k = 0; k < la; k++) {
    if (a[i + k] != b[j + k]) return a[i + k] < b[j + k] ? -1 : 1;
  }
  return 0;
}

int32_t jc_bigdec_compareTo(int64_t o, int64_t other) {
  JcBigDec *x = dec_of(o);
  JcBigDec *y = dec_of(other);
  int sa = x->m->sign, sb = y->m->sign;
  if (sa != sb) return sa < sb ? -1 : 1;
  if (sa == 0) return 0;
  int scale = x->scale > y->scale ? x->scale : y->scale;
  int an = x->m->n + (scale - x->scale);
  int bn = y->m->n + (scale - y->scale);
  unsigned char *a = (unsigned char *)GC_MALLOC((size_t)an);
  unsigned char *b = (unsigned char *)GC_MALLOC((size_t)bn);
  memcpy(a, x->m->d, (size_t)x->m->n);
  memset(a + x->m->n, 0, (size_t)(an - x->m->n));
  memcpy(b, y->m->d, (size_t)y->m->n);
  memset(b + y->m->n, 0, (size_t)(bn - y->m->n));
  int c = cmp_digits(a, an, b, bn);
  return sa < 0 ? -c : c;
}

int64_t jc_bigdec_toBigInteger(int64_t o) {
  JcBigDec *d = dec_of(o);
  JcBig *m = d->m;
  if (m->sign == 0) return jc_bigint_zero();
  if (d->scale <= 0) {
    unsigned char *out = (unsigned char *)GC_MALLOC((size_t)(m->n - d->scale));
    memcpy(out, m->d, (size_t)m->n);
    memset(out + m->n, 0, (size_t)(-d->scale));
    return make_big(big_new(m->sign, out, m->n - d->scale));
  }
  if (d->scale >= m->n) return jc_bigint_zero();
  int n = m->n - d->scale;
  unsigned char *out = (unsigned char *)GC_MALLOC((size_t)n);
  memcpy(out, m->d, (size_t)n);
  return make_big(big_new(m->sign, out, n));
}

int64_t jc_bigdec_double(int64_t o) {
  int64_t s = jc_bigdec_toString(o);
  jc_string *str = (jc_string *)(intptr_t)s;
  char buf[512];
  int n = str->length < 511 ? str->length : 511;
  for (int i = 0; i < n; i++) buf[i] = (char)(str->chars[i] < 128 ? str->chars[i] : '?');
  buf[n] = 0;
  double d = strtod(buf, NULL);
  int64_t out;
  memcpy(&out, &d, 8);
  return out;
}

int64_t jc_bigdec_double_of(int64_t o) { return jc_bigdec_double(o); }
int64_t jc_big_to_string_of(int64_t o) { return jc_bigint_toString(o); }
int64_t jc_bigdec_to_string_of(int64_t o) { return jc_bigdec_toString(o); }

int64_t jc_sb_to_string_of(int64_t o) { return jc_sb_to_string(o); }

int64_t jc_writer_to_string_of(int64_t o) { return jc_writer_to_string(o); }

/* ------------------------------------------- arithmetic (W4 big numbers) */

static int mag_cmp(const unsigned char *a, int an, const unsigned char *b, int bn) {
  if (an != bn) return an < bn ? -1 : 1;
  for (int i = 0; i < an; i++) {
    if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
  }
  return 0;
}

/* mag_add returns a newly allocated most-significant-first digit array. */
static unsigned char *mag_add(const unsigned char *a, int an, const unsigned char *b, int bn, int *outn) {
  int cap = (an > bn ? an : bn) + 1;
  unsigned char *out = (unsigned char *)GC_MALLOC((size_t)cap);
  int i = an - 1, j = bn - 1, k = cap - 1, carry = 0;
  while (i >= 0 || j >= 0 || carry) {
    int s = carry;
    if (i >= 0) s += a[i--];
    if (j >= 0) s += b[j--];
    out[k--] = (unsigned char)(s % 10);
    carry = s / 10;
  }
  *outn = cap - 1 - k;
  return out + k + 1 - (*outn == 0 ? 0 : 0);
}

/* mag_sub computes |a| - |b| for |a| >= |b|. */
static unsigned char *mag_sub(const unsigned char *a, int an, const unsigned char *b, int bn, int *outn) {
  unsigned char *out = (unsigned char *)GC_MALLOC((size_t)an);
  int i = an - 1, j = bn - 1, k = an - 1, borrow = 0;
  while (i >= 0) {
    int s = a[i] - borrow - (j >= 0 ? b[j--] : 0);
    if (s < 0) {
      s += 10;
      borrow = 1;
    } else {
      borrow = 0;
    }
    out[k--] = (unsigned char)s;
    i--;
  }
  int lead = 0;
  while (lead < an - 1 && out[lead] == 0) lead++;
  *outn = an - lead;
  return out + lead;
}

static unsigned char *mag_mul(const unsigned char *a, int an, const unsigned char *b, int bn, int *outn) {
  int cap = an + bn;
  int *acc = (int *)GC_MALLOC(sizeof(int) * (size_t)cap);
  for (int i = an - 1; i >= 0; i--) {
    for (int j = bn - 1; j >= 0; j--) {
      int k = i + j + 1;
      int v = acc[k] + a[i] * b[j];
      acc[k] = v % 10;
      acc[k - 1] += v / 10;
    }
  }
  int lead = 0;
  while (lead < cap - 1 && acc[lead] == 0) lead++;
  int n = cap - lead;
  unsigned char *out = (unsigned char *)GC_MALLOC((size_t)n);
  for (int i = 0; i < n; i++) out[i] = (unsigned char)acc[lead + i];
  *outn = n;
  return out;
}

/* mag_scale10 multiplies by 10^k. */
static unsigned char *mag_scale10(const unsigned char *a, int an, int k, int *outn) {
  if (k <= 0) {
    unsigned char *copy = (unsigned char *)GC_MALLOC((size_t)an);
    memcpy(copy, a, (size_t)an);
    *outn = an;
    return copy;
  }
  if (an == 1 && a[0] == 0) {
    unsigned char *z = (unsigned char *)GC_MALLOC(1);
    z[0] = 0;
    *outn = 1;
    return z;
  }
  unsigned char *out = (unsigned char *)GC_MALLOC((size_t)(an + k));
  memcpy(out, a, (size_t)an);
  memset(out + an, 0, (size_t)k);
  *outn = an + k;
  return out;
}

/* mag_divmod runs long division over decimal digits. */
static void mag_divmod(const unsigned char *a, int an, const unsigned char *b, int bn,
                       unsigned char **qout, int *qn, unsigned char **rout, int *rn) {
  unsigned char *q = (unsigned char *)GC_MALLOC((size_t)(an > 0 ? an : 1));
  unsigned char *rem = (unsigned char *)GC_MALLOC((size_t)(bn + an + 2));
  int remn = 0;
  int qi = 0;
  for (int i = 0; i < an; i++) {
    if (remn == 0) {
      rem[0] = a[i];
      remn = a[i] != 0 ? 1 : 0;
    } else {
      rem[remn++] = a[i];
    }
    int d = 0;
    while (remn > 0 && mag_cmp(rem, remn, b, bn) >= 0) {
      int n;
      unsigned char *sub = mag_sub(rem, remn, b, bn, &n);
      memcpy(rem, sub, (size_t)n);
      remn = (n == 1 && sub[0] == 0) ? 0 : n;
      d++;
    }
    q[qi++] = (unsigned char)d;
  }
  int lead = 0;
  while (lead < qi - 1 && q[lead] == 0) lead++;
  *qout = q + lead;
  *qn = qi - lead;
  if (remn == 0) {
    rem[0] = 0;
    remn = 1;
  }
  *rout = rem;
  *rn = remn;
}

static JcBig *big_make(int sign, unsigned char *d, int n) {
  return big_new(sign == 0 ? 0 : sign, d, n);
}

static JcBig *big_abs_of(JcBig *b) {
  JcBig *r = (JcBig *)GC_MALLOC(sizeof(JcBig));
  r->sign = b->sign < 0 ? 1 : b->sign;
  r->n = b->n;
  r->d = b->d;
  return r;
}

static JcBig *big_neg_of(JcBig *b) {
  JcBig *r = big_abs_of(b);
  r->sign = -b->sign;
  return r;
}

static JcBig *big_zero_make(void) {
  unsigned char *z = (unsigned char *)GC_MALLOC(1);
  z[0] = 0;
  return big_new(0, z, 1);
}

static JcBig *big_add_signed(JcBig *a, JcBig *b) {
  if (a->sign == 0) return b;
  if (b->sign == 0) return a;
  int n;
  if (a->sign == b->sign) {
    unsigned char *d = mag_add(a->d, a->n, b->d, b->n, &n);
    return big_make(a->sign, d, n);
  }
  int c = mag_cmp(a->d, a->n, b->d, b->n);
  if (c == 0) return big_zero_make();
  if (c > 0) {
    unsigned char *d = mag_sub(a->d, a->n, b->d, b->n, &n);
    return big_make(a->sign, d, n);
  }
  unsigned char *d = mag_sub(b->d, b->n, a->d, a->n, &n);
  return big_make(b->sign, d, n);
}

static JcBig *big_mul_signed(JcBig *a, JcBig *b) {
  if (a->sign == 0 || b->sign == 0) return big_zero_make();
  int n;
  unsigned char *d = mag_mul(a->d, a->n, b->d, b->n, &n);
  return big_make(a->sign * b->sign, d, n);
}

static JcBig *big_divmod_signed(JcBig *a, JcBig *b, JcBig **rem) {
  if (b->sign == 0) {
    jc_throw_class(jc_class_for_name("java/lang/ArithmeticException"), "BigInteger divide by zero");
  }
  unsigned char *q;
  unsigned char *r;
  int qn, rn;
  mag_divmod(a->d, a->n, b->d, b->n, &q, &qn, &r, &rn);
  JcBig *quot = big_make(a->sign * b->sign, q, qn);
  if (rem != NULL) *rem = big_make(a->sign, r, rn);
  return quot;
}

int64_t jc_bigint_add(int64_t o, int64_t other) {
  return make_big(big_add_signed(big_of(o), big_of(other)));
}

int64_t jc_bigint_subtract(int64_t o, int64_t other) {
  return make_big(big_add_signed(big_of(o), big_neg_of(big_of(other))));
}

int64_t jc_bigint_multiply(int64_t o, int64_t other) {
  return make_big(big_mul_signed(big_of(o), big_of(other)));
}

int64_t jc_bigint_divide(int64_t o, int64_t other) {
  JcBig *rem = NULL;
  return make_big(big_divmod_signed(big_of(o), big_of(other), &rem));
}

int32_t jc_bigint_compareTo(int64_t o, int64_t other) {
  JcBig *a = big_of(o);
  JcBig *b = big_of(other);
  if (a->sign != b->sign) return a->sign < b->sign ? -1 : 1;
  int c = mag_cmp(a->d, a->n, b->d, b->n);
  return a->sign >= 0 ? c : -c;
}

int64_t jc_bigint_mod(int64_t o, int64_t other) {
  JcBig *b = big_of(other);
  if (b->sign == 0) {
    jc_throw_class(jc_class_for_name("java/lang/ArithmeticException"), "BigInteger divide by zero");
  }
  JcBig *rem = NULL;
  big_divmod_signed(big_of(o), b, &rem);
  if (rem->sign != 0 && rem->sign != b->sign) {
    rem = big_add_signed(rem, b);
  }
  return make_big(rem);
}

int64_t jc_bigint_remainder(int64_t o, int64_t other) {
  JcBig *rem = NULL;
  big_divmod_signed(big_of(o), big_of(other), &rem);
  return make_big(rem);
}

int64_t jc_bigint_negate(int64_t o) { return make_big(big_neg_of(big_of(o))); }
int64_t jc_bigint_abs(int64_t o) { return make_big(big_abs_of(big_of(o))); }
int32_t jc_bigint_signum(int64_t o) { return big_of(o)->sign; }

/* ------------------------------------------------------- BigDecimal math */

static int32_t dec_compare(JcBigDec *a, JcBigDec *b) {
  int scale = a->scale > b->scale ? a->scale : b->scale;
  int an, bn;
  unsigned char *ad = mag_scale10(a->m->d, a->m->n, scale - a->scale, &an);
  unsigned char *bd = mag_scale10(b->m->d, b->m->n, scale - b->scale, &bn);
  JcBig x = {a->m->sign, an, ad};
  JcBig y = {b->m->sign, bn, bd};
  if (x.sign != y.sign) return x.sign < y.sign ? -1 : 1;
  int c = mag_cmp(x.d, x.n, y.d, y.n);
  return x.sign >= 0 ? c : -c;
}

static int64_t dec_wrap(JcBig *m, int scale) {
  JcBigDec *d = (JcBigDec *)GC_MALLOC(sizeof(JcBigDec));
  d->m = m;
  d->scale = scale;
  return make_dec(d);
}

static int64_t dec_align_add(JcBigDec *a, JcBigDec *b, int negateB) {
  int scale = a->scale > b->scale ? a->scale : b->scale;
  int an, bn;
  unsigned char *ad = mag_scale10(a->m->d, a->m->n, scale - a->scale, &an);
  unsigned char *bd = mag_scale10(b->m->d, b->m->n, scale - b->scale, &bn);
  JcBig x = {a->m->sign, an, ad};
  JcBig y = {b->m->sign, bn, bd};
  if (negateB) y.sign = -y.sign;
  return dec_wrap(big_add_signed(&x, &y), scale);
}

int64_t jc_bigdec_add(int64_t o, int64_t other) { return dec_align_add(dec_of(o), dec_of(other), 0); }
int64_t jc_bigdec_subtract(int64_t o, int64_t other) { return dec_align_add(dec_of(o), dec_of(other), 1); }

int64_t jc_bigdec_multiply(int64_t o, int64_t other) {
  JcBigDec *a = dec_of(o);
  JcBigDec *b = dec_of(other);
  return dec_wrap(big_mul_signed(a->m, b->m), a->scale + b->scale);
}

int64_t jc_bigdec_negate(int64_t o) {
  JcBigDec *a = dec_of(o);
  return dec_wrap(big_neg_of(a->m), a->scale);
}

int64_t jc_bigdec_abs(int64_t o) {
  JcBigDec *a = dec_of(o);
  return dec_wrap(big_abs_of(a->m), a->scale);
}

int32_t jc_bigdec_signum(int64_t o) { return dec_of(o)->m->sign; }
int32_t jc_bigdec_scale(int64_t o) { return dec_of(o)->scale; }

static JcBig *mag_ten_pow(int k) {
  int n = k + 1;
  unsigned char *d = (unsigned char *)GC_MALLOC((size_t)n);
  d[0] = 1;
  memset(d + 1, 0, (size_t)k);
  return big_new(1, d, n);
}

/* dec_round rounds m * 10^-scale to targetScale using the JDK mode ids. */
static int64_t dec_round(int64_t self, JcBig *m, int scale, int targetScale, int mode) {
  if (scale <= targetScale) {
    int n;
    unsigned char *d = mag_scale10(m->d, m->n, targetScale - scale, &n);
    return dec_wrap(big_make(m->sign, d, n), targetScale);
  }
  int diff = scale - targetScale;
  JcBig *div = mag_ten_pow(diff);
  JcBig *rem = NULL;
  JcBig q;
  {
    unsigned char *qd;
    unsigned char *rd;
    int qn, rn;
    mag_divmod(m->d, m->n, div->d, div->n, &qd, &qn, &rd, &rn);
    q.sign = m->sign;
    q.n = qn;
    q.d = qd;
    rem = big_make(m->sign, rd, rn);
  }
  int32_t rsign = rem->sign;
  int32_t qsign = q.sign;
  int inc = 0;
  if (rsign != 0) {
    switch (mode) {
      case 7: /* UNNECESSARY */
        jc_throw_class(jc_class_for_name("java/lang/ArithmeticException"), "Rounding necessary");
        break;
      case 0: /* UP */
        inc = 1;
        break;
      case 1: /* DOWN */
        inc = 0;
        break;
      case 2: /* CEILING */
        inc = qsign > 0 || (qsign == 0 && m->sign > 0);
        break;
      case 3: /* FLOOR */
        inc = qsign < 0 || (qsign == 0 && m->sign < 0);
        break;
      default: {
        JcBig *half = mag_ten_pow(diff - 1);
        unsigned char *h5 = (unsigned char *)GC_MALLOC((size_t)(diff > 0 ? diff : 1));
        h5[0] = 5;
        if (diff > 1) memset(h5 + 1, 0, (size_t)(diff - 1));
        JcBig five = {1, diff, h5};
        (void)half;
        int c = mag_cmp(rem->d, rem->n, five.d, five.n);
        if (mode == 4) {
          inc = c >= 0;
        } else if (mode == 5) {
          inc = c > 0;
        } else { /* HALF_EVEN */
          if (c > 0) {
            inc = 1;
          } else if (c == 0) {
            inc = q.n > 0 && (q.d[q.n - 1] % 2) == 1;
          }
        }
        break;
      }
    }
  }
  if (inc) {
    /* Rounding away from zero: negative values get one more unit of
     * magnitude, not one less. */
    JcBig *one = big_from_long(m->sign < 0 ? -1 : 1);
    q = *big_add_signed(&q, one);
  }
  return dec_wrap(big_make(q.sign, q.d, q.n), targetScale);
}

int64_t jc_bigdec_setScale(int64_t o, int32_t targetScale) {
  JcBigDec *a = dec_of(o);
  return dec_round(o, a->m, a->scale, targetScale, 7);
}

int64_t jc_bigdec_setScale_mode(int64_t o, int32_t targetScale, int32_t mode) {
  JcBigDec *a = dec_of(o);
  return dec_round(o, a->m, a->scale, targetScale, mode);
}

int64_t jc_bigdec_divide(int64_t o, int64_t other, int32_t targetScale, int32_t mode) {
  JcBigDec *a = dec_of(o);
  JcBigDec *b = dec_of(other);
  if (b->m->sign == 0) {
    jc_throw_class(jc_class_for_name("java/lang/ArithmeticException"), "Division by zero");
  }
  /* scale the numerator so the quotient carries one guard digit beyond the
   * requested scale, then round that digit away. */
  int numShift = targetScale + b->scale - a->scale + 1;
  int n;
  JcBig *num = big_make(a->m->sign, a->m->d, a->m->n);
  JcBig *den = big_make(b->m->sign, b->m->d, b->m->n);
  if (numShift > 0) {
    unsigned char *d = mag_scale10(a->m->d, a->m->n, numShift, &n);
    num = big_make(a->m->sign, d, n);
  } else if (numShift < 0) {
    unsigned char *d = mag_scale10(b->m->d, b->m->n, -numShift, &n);
    den = big_make(b->m->sign, d, n);
  }
  JcBig *q = big_divmod_signed(num, den, NULL);
  return dec_round(o, q, (a->scale - b->scale) + numShift, targetScale, mode);
}

int64_t jc_bigdec_divide_exact(int64_t o, int64_t other) {
  JcBigDec *a = dec_of(o);
  JcBigDec *b = dec_of(other);
  if (b->m->sign == 0) {
    jc_throw_class(jc_class_for_name("java/lang/ArithmeticException"), "Division by zero");
  }
  int scale = a->scale - b->scale;
  JcBig *rem = NULL;
  JcBig *digits = big_divmod_signed(a->m, b->m, &rem);
  JcBig *ten = big_from_long(10);
  /* Long division: append digits until the remainder vanishes. */
  while (rem->sign != 0) {
    if (scale > 200) {
      jc_throw_class(jc_class_for_name("java/lang/ArithmeticException"),
                     "Non-terminating decimal expansion; no exact representable decimal result.");
    }
    JcBig *shifted = big_mul_signed(rem, ten);
    JcBig *digit;
    JcBig *next = NULL;
    digit = big_divmod_signed(shifted, b->m, &next);
    JcBig *scaled = big_mul_signed(digits, ten);
    digits = big_add_signed(scaled, digit);
    rem = next;
    scale++;
  }
  return dec_wrap(digits, scale);
}

void jc_bigdec_set_long(int64_t self, int64_t v) {
  if (self == 0) jc_throw_null();
  JcBigDec *d = (JcBigDec *)GC_MALLOC(sizeof(JcBigDec));
  d->m = big_from_long(v);
  d->scale = 0;
  *(void **)((char *)(intptr_t)self + 8) = (JcBig *)d;
}

int64_t jc_bigdec_divide_mode(int64_t o, int64_t other, int32_t mode) {
  return jc_bigdec_divide(o, other, dec_of(o)->scale, mode);
}

int64_t jc_bigdec_valueOf(long long v) { return dec_from_long((int64_t)v); }

int64_t jc_bigdec_valueOf_double(int64_t bits) {
  double d;
  memcpy(&d, &bits, sizeof d);
  char buf[64];
  snprintf(buf, sizeof buf, "%.17g", d);
  int64_t s = jc_string_from_utf8(buf, (int32_t)strlen(buf));
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/math/BigDecimal"));
  jc_bigdec_init((int64_t)(intptr_t)o, s);
  return (int64_t)(intptr_t)o;
}

int32_t jc_bigdec_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (o == 0 || other == 0) return 0;
  jc_object *x = (jc_object *)(intptr_t)o;
  jc_object *y = (jc_object *)(intptr_t)other;
  if (strcmp(x->klass->name, "java/math/BigDecimal") != 0 ||
      strcmp(y->klass->name, "java/math/BigDecimal") != 0) {
    return 0;
  }
  JcBigDec *a = dec_of(o);
  JcBigDec *b = dec_of(other);
  return a->scale == b->scale && dec_compare(a, b) == 0;
}

int32_t jc_bigdec_hashCode(int64_t o) {
  JcBigDec *a = dec_of(o);
  uint32_t h = 0;
  for (int i = 0; i < a->m->n; i++) h = h * 31 + a->m->d[i];
  if (a->m->sign < 0) h = 0u - h;
  return (int32_t)(31u * h + (uint32_t)a->scale);
}

int64_t jc_bigdec_toBigInteger_exact(int64_t o) { return jc_bigdec_toBigInteger(o); }

int64_t jc_bigdec_longValue(int64_t o) { return jc_bigint_longValue(jc_bigdec_toBigInteger(o)); }
int32_t jc_bigdec_intValue(int64_t o) { return jc_bigint_intValue(jc_bigdec_toBigInteger(o)); }
